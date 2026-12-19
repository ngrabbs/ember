#include "authority.h"

void ea_inhibit(ea_node *n, ea_fault reason)
{
    n->state = EA_SILENT;
    n->fault = reason;
    n->pending = 0;
    n->observation = (dr_status){0};
}

static bool valid_uid(const uint8_t *uid)
{
    static const uint8_t zero[12] = {0};
    return memcmp(uid, zero, 12) && memcmp(uid, "\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff", 12);
}

/* A slot is consumed exactly once. Never erase, wrap or repair in firmware.
 * A torn write, gap, rollback or exhausted journal needs local service. */
static bool reserve_boot(ea_node *n, const volatile uint64_t *journal, ea_append append)
{
    unsigned next = 0;
    uint32_t previous = 0;
    for (unsigned i = 0; i < EA_SLOTS; ++i) {
        uint64_t word = journal[i];
        if (word == UINT64_MAX) continue;
        uint32_t boot = (uint32_t)word;
        uint32_t revision = boot >> 12;
        if (i != next || (uint32_t)(word >> 32) != ~boot ||
            (boot & 0xfffu) != ((n->position - 1u) << 11 | i) ||
            !revision || revision < previous || revision > n->revision) return false;
        previous = revision;
        next++;
    }
    if (next == EA_SLOTS) return false;
    uint32_t boot = (n->revision << 12) | ((n->position - 1u) << 11) | next;
    uint64_t word = ((uint64_t)~boot << 32) | boot;
    if (!append(next, word) || journal[next] != word) return false;
    n->boot = boot;
    return true;
}

void ea_start(ea_node *n, const uint8_t r[EA_RECORD_BYTES], const uint32_t uid[3],
              const volatile uint64_t journal[EA_SLOTS], ea_append append)
{
    *n = (ea_node){.state = EA_SILENT, .fault = EA_RECORD};
    if (memcmp(r, "EIH1", 4) || ul_crc(r, 38) != ul_u16(r + 38) ||
        (r[4] != 1 && r[4] != 2) || (r[5] != 1 && r[5] != 2) ||
        !ul_u32(r + 6) || ul_u32(r + 6) > EA_REV_MAX || !ul_u32(r + 10) ||
        !valid_uid(r + 14) || !valid_uid(r + 26) || !memcmp(r + 14, r + 26, 12)) return;
    n->position = r[4];
    n->primary = r[5];
    n->revision = ul_u32(r + 6);
    n->assembly = ul_u32(r + 10);
    n->fault = EA_UID;
    const uint8_t *expected = r + (n->position == 1 ? 14 : 26);
    for (unsigned i = 0; i < 3; ++i)
        if (uid[i] != ul_u32(expected + i * 4)) return;
    n->fault = EA_JOURNAL;
    if (!reserve_boot(n, journal, append)) return;
    n->fault = EA_OK;
    n->state = n->position == n->primary ? EA_SAFE : EA_MONITOR;
}

bool ea_primary(const ea_node *n)
{
    return n->state == EA_SAFE && n->fault == EA_OK && n->boot &&
           (n->position == 1 || n->position == 2) && n->primary == n->position;
}

/* Only explicit inventory probes of EPS and radio are available in D04.
 * No automatic discovery, operational commands, peer permissions or retries. */
bool ea_probe(ea_node *n, uint8_t peer, uint32_t now, cf_frame *frame)
{
    if (!ea_primary(n) || (peer != 1 && peer != DR_COMMS_NODE) || n->pending ||
        n->nonce == UINT16_MAX || (n->nonce && now - n->last_probe < 2000u)) return false;
    n->last_probe = now;
    n->pending = peer;
    n->observation = (dr_status){0};
    /* Vary the first nonce across boots. The short echo is inventory only. */
    if (!n->nonce) n->nonce = (uint16_t)(((n->boot ^ (n->boot >> 16)) * 257u) % 32767u);
    return dr_request(peer, ++n->nonce, n->boot, frame);
}

bool ea_allowed(const ea_node *n, const cf_frame *frame)
{
    return ea_primary(n) && (n->pending == 1 || n->pending == DR_COMMS_NODE) &&
           frame->id == DR_QUERY_ID && frame->size == 8 &&
           frame->data[0] == DR_VERSION && frame->data[1] == n->pending &&
           n->nonce && ul_u16(frame->data + 2) == n->nonce && ul_u32(frame->data + 4) == n->boot;
}

void ea_expire(ea_node *n, uint32_t now)
{
    if (n->pending && now - n->last_probe >= DR_TIMEOUT_MS) n->pending = 0;
    dr_age(&n->observation, now);
}

void ea_observe(ea_node *n, const cf_frame *frame, uint32_t now)
{
    if (n->state == EA_SILENT) return;
    n->received++;
    n->last_id = frame->id;
    n->last_rx = now;
    ea_expire(n, now);
    if (ea_primary(n) && n->pending && dr_matches(frame, n->pending, n->nonce)) {
        dr_seen(&n->observation, now, ul_u32(frame->data + 4));
        n->pending = 0;
    } else if (n->state == EA_MONITOR && frame->id == DR_QUERY_ID && frame->size == 8 &&
               frame->data[0] == DR_VERSION && (frame->data[1] == 1 || frame->data[1] == DR_COMMS_NODE) &&
               ul_u16(frame->data + 2)) {
        /* Unrelated bus traffic cannot refresh the last primary-like probe.
         * A matching boot prefix is not proof of the sender's identity. */
        uint32_t boot = ul_u32(frame->data + 4);
        if ((boot >> 12) == n->revision && ((boot >> 11) & 1u) == n->primary - 1u)
            dr_seen(&n->observation, now, boot);
    }
}
