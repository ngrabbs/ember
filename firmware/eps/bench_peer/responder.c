#include "build_identity.h"
#include "firmware_info.h"
#include "responder.h"

static void forget(bq_peer *s)
{
    /* Keep D04 boot, nonce and full request high-water marks across disarm. */
    s->phase = IDLE;
    s->allow_hello = s->cached = s->reader.active = false;
    s->discovery = s->pending = s->pacing = false;
    s->length = 0;
}

void bq_stop(bq_peer *s, bq_fault fault)
{
    forget(s);
    s->omit_hello = false;
    s->mode = SAFE;
    if (fault) {
        s->fault = fault;
        ++s->failures;
    }
}

bool bq_arm(bq_peer *s, bq_mode mode)
{
    if (!s->boot || s->mode != SAFE || (mode != ACK_ONLY && mode != EPS_READ_ONLY))
        return false;
    s->fault = NO_FAULT;
    s->mode = mode;
    return true;
}

void bq_expire(bq_peer *s, uint32_t now)
{
    if (s->pacing && now - s->last_sent >= BQ_PACE_MS) s->pacing = false;
    if (now - s->start >= BQ_LIMIT_MS) {
        if (s->length || s->discovery) {
            bq_stop(s, DEADLINE);
            return;
        }
        if (s->reader.active) {
            s->reader.active = false;
            ++s->expired;
        }
    }
    if (now - s->probed >= BQ_HELLO_MS) s->allow_hello = false;
    /* An admitted reply already has its own deadline. A fresh discovery
     * permits HELLO even if the old session expires during reassembly.
     * It cannot extend identity, health or the old duplicate cache. */
    if (s->length || s->discovery) return;
    if (s->phase >= GREETED && now - s->renewed >= BQ_SESSION_MS) {
        s->cached = false;
        s->phase = PROBED;
    }
    if (s->phase == PROBED && !s->allow_hello) {
        s->phase = IDLE;
        s->reader.active = false;
    }
}

static void discover(bq_peer *s, const cf_frame *f, uint32_t now)
{
    if (s->reader.active || !dr_respond(f, DR_EPS_NODE, s->boot, &s->inventory)) {
        ++s->rejected;
        return;
    }
    uint32_t origin = ul_u32(f->data + 4);
    uint16_t nonce = ul_u16(f->data + 2);
    /* A only. The last five journal slots are unavailable. This correlates
     * with provisioned bench identity, it does not authenticate a sender. */
    if ((origin >> 11) != (BQ02_REVISION << 1) || (origin & 0x7ff) >= 2043 ||
        origin < s->origin || (origin == s->origin && nonce <= s->nonce)) {
        ++s->rejected;
        return;
    }
    if (origin != s->origin) {
        forget(s);
        s->request = 0;
        s->origin = origin;
    }
    s->nonce = nonce;
    s->start = now;
    s->discovery = true;
}

static bool decode(const cf_reader *r, ul_packet *p, uint32_t now)
{
    if (r->used > 128 + UL_HEADER + 4) return false;
    ul_reader decoder = {0};
    for (size_t i = 0; i < r->used; ++i) {
        bool end = i + 1 == r->used;
        if ((r->wire[i] == 0) != end || ul_feed(&decoder, r->wire[i], now, p) != end)
            return false;
    }
    return p->version == UL_VERSION && p->size <= 128 && p->origin == p->sender &&
           (uint16_t)p->request == r->token;
}

static void respond(bq_peer *s, const ul_packet *p, uint32_t now)
{
    ul_packet out = {.version = UL_VERSION, .sender = s->boot,
                     .origin = s->origin, .request = p->request};
    if (p->type == UL_HELLO && !p->size && s->allow_hello) {
        s->allow_hello = false;
        if (s->omit_hello) {
            /* Consume exactly one HELLO while the controller continues to
             * acknowledge frames. Only another discovery can recover it. */
            s->omit_hello = false;
            s->request = p->request;
            ++s->omitted;
            forget(s);
            return;
        }
        out.type = UL_HELLO_ACK;
    } else if (s->phase < GREETED) {
        ++s->rejected;
        return;
    } else if (p->type == UL_FIRMWARE_INFO && !p->size && s->phase == GREETED) {
        out.type = UL_FIRMWARE_INFO_ACK;
        out.size = FI_SIZE;
        fi_payload(out.payload, s->boot, now);
    } else if (p->type == BQ_QUERY && s->phase == IDENTIFIED &&
               p->size == 4 && ul_u32(p->payload) == s->boot) {
        out.type = BQ_REPORT;
        out.size = D08_SIZE;
        bq_health(out.payload, s->sequence + 1, now);
    } else {
        ++s->rejected;
        out.type = UL_ERROR;
        out.size = 1;
        out.payload[0] = p->type == BQ_QUERY ? UL_ERR_REQUEST : UL_ERR_TYPE;
    }
    s->reply_type = out.type;
    if (out.type == UL_ERROR) {
        /* A rejection must not replace the previous accepted exchange. */
        s->length = ul_encode(&out, s->error_wire);
    } else {
        s->length = ul_encode(&out, s->wire);
        s->last = *p;
        s->cached = false;
    }
}

void bq_receive(bq_peer *s, const cf_frame *f, uint32_t now)
{
    bq_expire(s, now);
    if (s->mode != EPS_READ_ONLY) return;
    if (s->discovery || s->length || s->pacing) {
        ++s->rejected;
        return;
    }
    if (f->id == DR_QUERY_ID) {
        discover(s, f, now);
        return;
    }
    if (f->id != DR_EPS_REQUEST_ID || s->phase == IDLE) {
        ++s->rejected;
        return;
    }
    cf_reader *r = &s->reader;
    if (!r->active) s->start = now;
    if (!cf_feed(r, f, DR_EPS_REQUEST_ID, now)) {
        if (!r->active) ++s->rejected;
        return;
    }
    ul_packet p = {0};
    if (!decode(r, &p, now) || p.origin != s->origin) {
        ++s->rejected;
        return;
    }
    s->index = 0;
    s->duplicate = p.request <= s->request;
    if (s->duplicate) {
        if (!s->cached || p.request != s->request || p.type != s->last.type ||
            p.size != s->last.size || memcmp(p.payload, s->last.payload, p.size)) {
            ++s->rejected;
            return;
        }
        s->reply_type = 0; /* Reuse the accepted wire image, no state change. */
        s->length = s->saved;
    } else {
        respond(s, &p, now);
    }
    /* Reject an exchange that cannot possibly finish. Check again at every
     * hardware completion, including the final frame. No automatic retries. */
    if (s->length && now - s->start + ((s->length - 1) / CF_CHUNK) * BQ_PACE_MS
                     >= BQ_LIMIT_MS)
        bq_stop(s, DEADLINE);
}

bool bq_next(bq_peer *s, cf_frame *f, uint32_t now)
{
    bq_expire(s, now);
    if (s->mode != EPS_READ_ONLY || s->pending || s->pacing) return false;
    if (s->discovery) *f = s->inventory;
    else {
        const uint8_t *wire = s->reply_type == UL_ERROR ? s->error_wire : s->wire;
        if (!s->length || !cf_fragment(wire, s->length, DR_EPS_REPLY_ID,
                                      s->reader.token, s->index, f)) return false;
    }
    s->pending = true;
    return true;
}

void bq_sent(bq_peer *s, uint32_t now, bool success)
{
    bq_expire(s, now);
    if (!s->pending) return;
    if (!success) {
        bq_stop(s, TX_FAILED);
        return;
    }
    s->pending = false;
    s->pacing = true;
    s->last_sent = now;
    if (s->discovery) {
        s->discovery = false;
        s->probed = now;
        s->allow_hello = true;
        if (s->phase == IDLE) s->phase = PROBED;
        return;
    }
    if (++s->index * CF_CHUNK < s->length) return;
    if (s->reply_type != UL_ERROR) s->saved = s->length;
    s->length = 0;
    if (s->duplicate) {
        ++s->repeats;
        return;
    }
    if (s->reply_type == UL_ERROR) return;
    s->cached = true;
    s->request = s->last.request;
    s->renewed = s->start;
    if (s->reply_type == UL_HELLO_ACK) s->phase = GREETED;
    if (s->reply_type == UL_FIRMWARE_INFO_ACK) s->phase = IDENTIFIED;
    if (s->reply_type == BQ_REPORT) {
        ++s->reports;
        ++s->sequence;
    }
}
