/* Host-only capture checks. Use the exact validators linked by the IHU.
 * No board driver, simulated power implementation or live STOP support. */
#include "traffic.h"

_Static_assert(!D07_LIVE_STOP, "qualification is simulation only");

int check_radio(const uint8_t *p, size_t size)
{
    return d09_valid(p, size) && p[2] <= D09_RX;
}

/* -1 invalid, 0 display only, 1 eligible for simulated STOP. */
int check_payload(const uint8_t *p, size_t size, uint32_t boot)
{
    d07_health h = {.identified = true};
    if (size != sizeof(h.body) || p[0] != D07_LAYOUT || !d07_valid(p, size, boot)) return -1;
    memcpy(h.body, p, size);
    return d07_can_stop(&h);
}

size_t eps_bytes(void) { return sizeof(d08_health); }

/* Each analyzer owns a separate opaque state. Neither SOF time is the
 * actual validation time. This screens observable age violations only. */
int check_eps(void *state, const uint8_t *p, size_t size, int new_identity,
              uint32_t release, uint32_t now, uint32_t *out)
{
    d08_health h;
    memcpy(&h, state, sizeof(h));
    if (!d08_valid(p, size)) return -1;
    h.identified = true;
    if (new_identity) h.rebaseline = h.received;
    if (!d08_new_report(&h, p)) return -2;
    uint32_t pack = h.pack_conflicts, adc = h.adc_conflicts;
    d08_accept(&h, p, release, now);
    memcpy(state, &h, sizeof(h));
    out[0] = h.controller.quality;
    out[1] = h.pack.quality;
    out[2] = h.charger.quality;
    out[3] = h.pack_conflicts != pack;
    out[4] = h.adc_conflicts != adc;
    out[5] = h.pack.age_ms;
    out[6] = h.charger.age_ms;
    return h.poll_ok;
}
