#include "responder.h"

/* Synthetic ground vector from firmware/eps/bench.py. No physical I/O.
 * Keep independent conversion counters even if a health poll is skipped. */
void bq_health(uint8_t p[D08_SIZE], uint16_t sequence, uint32_t now)
{
    memset(p, 0, D08_SIZE);
    p[0] = D08_VERSION;
    p[1] = D08_REV_B;
    p[2] = D08_VALID << 2;
    p[3] = SRC_HIGH | ALERT_HIGH | BMS_HIGH | PD3_RELEASED |
           CHARGER_PEC_OK | PACK_COMMISSIONED | PACK_AWAKE; /* PB15 low */
    p[7] = 1; /* simulated gauge discharge bit only */
    ul_p32(p + 8, now);
    ul_p16(p + 18, sequence);
    p[22] = p[23] = D08_VALID;

    ul_p16(p + 24, now / 1000);
    ul_p16(p + 26, now % 1000);
    ul_p16(p + 30, 7700);
    ul_p16(p + 32, 3840);
    ul_p16(p + 34, 3860);
    ul_p16(p + 36, (uint16_t)-321);
    ul_p16(p + 38, 242);
    ul_p16(p + 40, 253);

    ul_p16(p + 56, now / 5000);
    ul_p16(p + 58, now % 5000);
    /* U6 raw registers VBAT through TELEMETRY_STATUS in D08 wire order. */
    static const uint16_t raw[] = {20000, 6000, 4700, (uint16_t)-1000, 1000,
                                   13500, 0x1234, 0x0302, 1};
    for (unsigned i = 0; i < sizeof(raw) / sizeof(*raw); i++)
        ul_p16(p + 78 + 2 * i, raw[i]);
}
