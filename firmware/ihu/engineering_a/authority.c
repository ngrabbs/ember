#include "authority.h"

void ea_inhibit(ea_node *n, ea_fault reason)
{
    n->state = EA_SILENT;
    n->fault = reason;
    n->payload_ready = false;
    n->pending = 0;
    if (n->observation.seen) n->observation.state = DR_STALE;
}

static bool valid_uid(const uint8_t *uid)
{
    static const uint8_t zero[12] = {0};
    return memcmp(uid, zero, 12) && memcmp(uid, "\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff", 12);
}

/* The first five doublewords pin the assembly, position and both UIDs for
 * this journal. The remaining entries encode revision, primary and index,
 * each with its complement. The on-wire boot ID uses physical position. */
static bool reserve_boot(ea_node *n, const uint8_t *record, const volatile uint64_t *journal,
                         ea_append append)
{
    uint8_t initial[EA_RECORD_BYTES];
    bool empty = true;
    for (unsigned i = 0; i < EA_HEADER_WORDS; i++) {
        uint64_t word = journal[i];
        if (word != UINT64_MAX) empty = false;
        memcpy(initial + i * 8, &word, 8);
    }
    uint32_t previous = 0;
    unsigned primary = 0;
    if (!empty) {
        if (memcmp(initial, record, 5) || memcmp(initial + 10, record + 10, 28) ||
            ul_crc(initial, 38) != ul_u16(initial + 38)) return false;
        previous = ul_u32(initial + 6);
        primary = initial[5];
        if (!previous || previous > n->revision || (primary != 1 && primary != 2)) return false;
    }

    unsigned next = 0;
    for (unsigned i = EA_HEADER_WORDS; i < EA_SLOTS; ++i) {
        uint64_t word = journal[i];
        if (word == UINT64_MAX) continue;
        uint32_t entry = (uint32_t)word;
        uint32_t revision = entry >> 12;
        unsigned role = 1u + ((entry >> 11) & 1u);
        if (empty || i != EA_HEADER_WORDS + next || (entry & 0x7ffu) != next ||
            (uint32_t)(word >> 32) != ~entry || revision < previous || revision > n->revision ||
            (!next && revision != previous) || (revision == previous && role != primary))
            return false;
        previous = revision;
        primary = role;
        next++;
    }
    if ((!empty && !next) || (previous == n->revision && primary != n->primary) ||
        EA_HEADER_WORDS + next >= EA_SLOTS) return false;
    if (empty) {
        for (unsigned i = 0; i < EA_HEADER_WORDS; i++) {
            uint64_t word;
            memcpy(&word, record + i * 8, 8);
            if (word != UINT64_MAX && (!append(i, word) || journal[i] != word)) return false;
        }
    }
    uint32_t entry = (n->revision << 12) | ((n->primary - 1u) << 11) | next;
    uint64_t word = ((uint64_t)~entry << 32) | entry;
    unsigned slot = EA_HEADER_WORDS + next;
    if (!append(slot, word) || journal[slot] != word) return false;
    n->boot = (n->revision << 12) | ((n->position - 1u) << 11) | next;
    return true;
}

void ea_start(ea_node *n, const uint8_t r[EA_RECORD_BYTES], const uint32_t uid[3],
              const volatile uint64_t journal[EA_SLOTS], ea_append append)
{
    *n = (ea_node){.state = EA_SILENT, .fault = EA_RECORD};
    if (memcmp(r, "EIH2", 4) || ul_crc(r, 38) != ul_u16(r + 38) ||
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
    if (!reserve_boot(n, r, journal, append)) return;
    n->fault = EA_OK;
    n->state = n->position == n->primary ? EA_SAFE : EA_MONITOR;
}

bool ea_primary(const ea_node *n)
{
    return n->state == EA_SAFE && n->fault == EA_OK && n->boot &&
           (n->position == 1 || n->position == 2) && n->primary == n->position;
}

static bool inventory_peer(uint8_t peer)
{
    return peer == DR_EPS_NODE || peer == DR_COMMS_NODE || peer == DR_PAYLOAD_NODE;
}

/* Prepare a candidate. The scheduler commits it only on idle admission. */
bool ea_probe(ea_node *n, uint8_t peer, uint32_t now, cf_frame *frame)
{
    if (!ea_primary(n) || !inventory_peer(peer) || n->pending ||
        (peer == DR_PAYLOAD_NODE && !n->payload_ready) ||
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
    return ea_primary(n) && inventory_peer(n->pending) &&
           (n->pending != DR_PAYLOAD_NODE || n->payload_ready) &&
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
               frame->data[0] == DR_VERSION && inventory_peer(frame->data[1]) &&
               ul_u16(frame->data + 2)) {
        /* Unrelated bus traffic cannot refresh the last primary-like probe.
         * A matching boot prefix is not proof of the sender's identity. */
        uint32_t boot = ul_u32(frame->data + 4);
        uint16_t nonce = ul_u16(frame->data + 2);
        if ((boot >> 12) != n->revision || ((boot >> 11) & 1u) != n->primary - 1u ||
            (boot & 0x7ffu) >= EA_SLOTS - EA_HEADER_WORDS) return;
        if (n->observation.seen && (boot < n->observation.boot ||
            (boot == n->observation.boot && nonce <= n->observed_nonce))) return;
        n->observed_nonce = nonce;
        dr_seen(&n->observation, now, boot);
    }
}
