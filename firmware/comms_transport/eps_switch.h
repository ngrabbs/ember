#pragma once
#include "uart_link.h"

/* D08 provisional simulator bodies. A live endpoint must not accept layout 0x81. */
enum { D08_SWITCH_LAYOUT = 0x81, D08_SWITCH_SIZE = 8, D08_OFF = 0, D08_ON = 1 };
typedef enum {
    D08_OK, D08_AUTHORITY, D08_SESSION, D08_STATE, D08_OPERATOR, D08_FAULT,
    D08_PACK, D08_CHARGER, D08_LIMITS, D08_SHUTDOWN, D08_BUSY, D08_UNCERTAIN
} d08_reason;
enum { D08_APPLIED = 1, D08_DENIED = 2 };

static inline void d08_encode_switch(uint8_t *p, uint8_t target, uint32_t boot, uint16_t seq)
{
    p[0] = D08_SWITCH_LAYOUT;
    p[1] = target;
    ul_p32(p + 2, boot);
    ul_p16(p + 6, seq);
}

/* Reject a contradictory success, an unknown reason or the wrong observation.
 * Byte 3 is the commanded state at decision time. No voltage is measured. */
static inline bool d08_switch_reply(const uint8_t *p, size_t size, uint8_t target, uint16_t seq)
{
    if (size != D08_SWITCH_SIZE || p[0] != D08_SWITCH_LAYOUT || p[3] > D08_ON ||
        p[4] != target || ul_u16(p + 5) != seq || p[7]) return false;
    if (p[1] == D08_APPLIED) return !p[2] && p[3] == target;
    return p[1] == D08_DENIED && p[2] && p[2] <= D08_UNCERTAIN;
}
