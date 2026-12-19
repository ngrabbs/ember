#pragma once
#include "device_registry.h"
#include "firmware_info.h"
#include "radio_health.h"

/* Single CAN owner. The D04 boot prefix checks a provisioned bench role,
 * not sender authenticity. The journal permits 2048 - 5 boot slots. */
enum { D09_IDLE, D09_PROBED, D09_HELLO, D09_IDENTIFIED, D09_LIVE };
typedef struct {
    d09_report report;
    uint32_t boot, origin, request, renewed, start, next, probed;
    uint16_t nonce;
    unsigned phase, pending, index;
    bool discovery, cached, allow_hello;
    cf_reader reader;
    uint8_t wire[UL_WIRE_MAX];
    size_t length, saved_length;
    ul_packet last;
    cf_frame inventory;
} d09_peer;

static inline void d09_forget(d09_peer *s)
{
    s->phase = s->pending = D09_IDLE;
    s->reader.active = s->discovery = s->cached = s->allow_hello = false;
    s->length = 0;
    /* Keep the nonce and request high water marks for this IHU boot. */
}

static inline void d09_expire(d09_peer *s, uint32_t now)
{
    if (now - s->probed >= D09_LOSS_MS) s->allow_hello = false;
    if (s->phase && now - s->renewed >= D09_LOSS_MS) d09_forget(s);
    if ((s->reader.active || s->length || s->discovery) && now - s->start >= D09_SHORT_MS) {
        ++s->report.dropped;
        if (s->length || s->discovery) d09_forget(s);
        else s->reader.active = false;
    }
}

static inline bool d09_authorized(uint32_t origin)
{
    return (origin >> 12) == D09_REVISION && ((origin >> 11) & 1u) == D09_PRIMARY_B &&
           (origin & 0x7ffu) < 2043;
}

static inline void d09_probe(d09_peer *s, const cf_frame *f, uint32_t now)
{
    if (f->size != 8 || f->data[0] != DR_VERSION || !ul_u16(f->data + 2) ||
        !ul_u32(f->data + 4)) return;
    uint32_t origin = ul_u32(f->data + 4);
    if (origin != s->origin) {
        /* Even a probe to another node can signal a primary change. */
        d09_forget(s);
        if (!d09_authorized(origin) || origin < s->origin) return;
        s->origin = origin;
        s->nonce = 0;
        s->request = 0;
    }
    uint16_t nonce = ul_u16(f->data + 2);
    if (nonce <= s->nonce || s->length || s->reader.active || s->discovery ||
        !dr_respond(f, DR_COMMS_NODE, s->boot, &s->inventory)) return;
    s->nonce = nonce;
    s->start = now;
    s->discovery = true;
    /* Re-probing a healthy radio is inventory only. */
    s->pending = s->phase == D09_IDLE ? D09_PROBED : D09_IDLE;
}

static inline void d09_receive(d09_peer *s, const cf_frame *f, uint32_t now)
{
    d09_expire(s, now);
    if (f->id == DR_QUERY_ID) {
        d09_probe(s, f, now);
        return;
    }
    if (f->id != CF_IHU_ID) return;
    if (s->length || s->discovery || !s->phase) {
        ++s->report.dropped;
        return;
    }
    cf_reader *r = &s->reader;
    if (!r->active) s->start = now;
    if (!cf_feed(r, f, CF_IHU_ID, now)) {
        if (!r->active) ++s->report.rejected;
        return;
    }
    ul_reader decoder = {0};
    ul_packet in = {0};
    if (r->used > 128 + UL_HEADER + 4) goto reject;
    for (size_t i = 0; i < r->used; i++) {
        bool end = i + 1 == r->used;
        if ((r->wire[i] == 0) != end || ul_feed(&decoder, r->wire[i], now, &in) != end)
            goto reject;
    }
    if (in.version != UL_VERSION || in.size > 128 || in.origin != in.sender ||
        (uint16_t)in.request != r->token) goto reject;
    if (in.origin != s->origin) {
        d09_forget(s);
        goto reject;
    }
    /* Traffic for a different boot cannot retire a request, replace the
     * last reply, or renew the receive lease. */
    if (in.type == D09_QUERY && (in.size != 4 || ul_u32(in.payload) != s->boot))
        goto reject;
    s->pending = D09_IDLE;
    if (in.request <= s->request) {
        if (!s->cached || in.request != s->request || in.type != s->last.type ||
            in.size != s->last.size || memcmp(in.payload, s->last.payload, in.size)) goto reject;
        /* Repeat the exact bytes. Never renew a lease on a retry. */
        s->length = s->saved_length;
    } else {
        ul_packet out = {.version = UL_VERSION, .sender = s->boot, .origin = in.origin,
                         .request = in.request};
        if (in.type == UL_HELLO && !in.size && s->allow_hello) {
            /* A fresh HELLO after rediscovery also recovers a lost identity
             * reply. Revoke the old receive session before acknowledging. */
            s->allow_hello = false;
            s->phase = D09_PROBED;
            s->renewed = s->probed;
            out.type = UL_HELLO_ACK;
            s->pending = D09_HELLO;
        } else if (in.type == UL_FIRMWARE_INFO && !in.size && s->phase == D09_HELLO) {
            out.type = UL_FIRMWARE_INFO_ACK;
            out.size = FI_SIZE;
            fi_payload(out.payload, s->boot, now);
            s->pending = D09_IDENTIFIED;
        } else if (in.type == D09_QUERY && s->phase >= D09_IDENTIFIED) {
            s->report.uptime = now;
            out.type = D09_REPLY;
            out.size = D09_SIZE;
            d09_encode(out.payload, &s->report);
            s->pending = D09_LIVE;
        } else {
            ++s->report.rejected;
            out.type = UL_ERROR;
            out.size = 1;
            out.payload[0] = in.type == D09_QUERY ? UL_ERR_REQUEST : UL_ERR_TYPE;
        }
        s->request = in.request;
        s->last = in;
        s->cached = true;
        s->saved_length = s->length = ul_encode(&out, s->wire);
    }
    s->index = 0;
    s->next = now;
    return;
reject:
    ++s->report.rejected;
}

static inline bool d09_next(d09_peer *s, uint32_t now, cf_frame *f)
{
    d09_expire(s, now);
    if (s->discovery) {
        *f = s->inventory;
        return true;
    }
    return s->length && (int32_t)(now - s->next) >= 0 &&
           cf_fragment(s->wire, s->length, CF_COMMS_ID, (uint16_t)s->request, s->index, f);
}

static inline void d09_sent(d09_peer *s, uint32_t now, bool success)
{
    if (!success || now - s->start >= D09_SHORT_MS ||
        (s->phase && now - s->renewed >= D09_LOSS_MS)) {
        ++s->report.dropped;
        d09_forget(s);
        return;
    }
    if (!s->discovery && ++s->index * CF_CHUNK < s->length) {
        s->next = now + 2;
        return;
    }
    if (s->discovery) {
        s->allow_hello = true;
        s->probed = s->start;
    }
    s->discovery = false;
    s->length = 0;
    if (s->pending) {
        s->phase = s->pending;
        s->renewed = s->start;
        s->pending = D09_IDLE;
    }
}
