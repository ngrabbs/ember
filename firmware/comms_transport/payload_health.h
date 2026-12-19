#pragma once
#include "payload_protocol.h"
#include "firmware_info_wire.h"

/* D07 ground-only extension. Keep the Pi v1 diagnostic codec unchanged. */
enum {
    D07_LAYOUT = 2, D07_STALE_MS = 3000, D07_ACK_SIZE = 8,
    D07_IDLE = 1, D07_BUSY, D07_STOPPING, D07_FAULT,
    D07_CAMERAS = 1, D07_STORAGE = 2, D07_WORKER = 4, D07_CAPTURE = 8,
    D07_WRITES = 16, D07_HOT = 32, D07_INHIBITED = 64, D07_PROFILE_7W = 128,
    D07_SIMULATED = 256, D07_STOP_CAPABLE = 512, D07_FLAGS = 1023,
    D07_CLOSED = 1, D07_DRAINED = 2, D07_SYNCED = 4, D07_OFF_NEXT = 8,
    D07_SIM_REPLY = 128
};
#ifndef D07_LIVE_STOP
#define D07_LIVE_STOP 0
#endif
#if D07_LIVE_STOP && !defined(D07_FINAL_MS)
#error "Live D07 requires an explicit bench observation budget"
#endif
#ifndef D07_FINAL_MS
#define D07_FINAL_MS 15000u /* Simulation budget only. Never a cut delay. */
#endif
_Static_assert(D07_FINAL_MS > 0 && D07_FINAL_MS <= 60000, "D07 observation bound");

typedef struct {
    bool identified;
    uint8_t identity[FI_SIZE], body[PL_REPORT_SIZE];
} d07_health;

static inline bool d07_valid(const uint8_t *p, size_t size, uint32_t boot)
{
    if (pl_report_valid(p, size, boot)) return true; /* v1 is display only */
    if (size != PL_REPORT_SIZE || p[0] != D07_LAYOUT || p[1] != 4 ||
        p[2] < D07_IDLE || p[2] > D07_FAULT || !boot || ul_u32(p + 4) != boot)
        return false;
    uint32_t flags = ul_u32(p + 12);
    /* The high boot bit is reserved for live peers because A4 carries
     * just the expected boot. A simulation can never address a live peer. */
    if (!!(flags & D07_SIMULATED) == !!(boot >> 31) ||
        (flags & ~D07_FLAGS) || ((flags & D07_CAPTURE) && !(flags & D07_CAMERAS)) ||
        ((flags & D07_STORAGE) && ul_u32(p + 16) == UINT32_MAX) ||
        ((flags & D07_HOT) && ul_u16(p + 24) == 0x8000)) return false;
    if (p[2] == D07_IDLE && (flags & (D07_CAPTURE | D07_WRITES))) return false;
    if ((p[2] == D07_STOPPING) != !!(flags & D07_INHIBITED)) return false;
    return (p[2] == D07_FAULT) == !!ul_u16(p + 26);
}

static inline bool d07_simulated(const d07_health *h)
{
    return (ul_u32(h->body + 12) & D07_SIMULATED) != 0;
}

static inline bool d07_can_stop(const d07_health *h)
{
    uint32_t flags = ul_u32(h->body + 12);
    const unsigned required = D07_STOP_CAPABLE | D07_WORKER | D07_STORAGE;
    return h->identified && h->body[0] == D07_LAYOUT &&
           (h->body[2] == D07_IDLE || h->body[2] == D07_BUSY) &&
           (flags & required) == required && !(flags & D07_INHIBITED) &&
           (d07_simulated(h) || (D07_LIVE_STOP && !h->identity[3] && (flags & D07_PROFILE_7W)));
}

static inline bool d07_reply(const uint8_t *p, size_t size, uint32_t boot, bool saved, bool sim)
{
    unsigned flags = D07_CLOSED | (sim ? D07_SIM_REPLY : 0);
    if (saved) flags |= D07_DRAINED | D07_SYNCED | D07_OFF_NEXT;
    return size == D07_ACK_SIZE && p[0] == 1 && p[1] == flags && !ul_u16(p + 2) &&
           boot && ul_u32(p + 4) == boot;
}
