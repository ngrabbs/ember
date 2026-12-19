/* Receive-only bench window; AN619 rev0.8, 25MHz reference.
 * PLLA = 25*(34+4/5) = 870MHz, MS1 /6 =145MHz; tripler ->435MHz.
 * RX_ACTIVE is an indicator. TX_ACTIVE=0 selects RX and mutes the TX path.
 * No packet parsing or command dispatch. No automatic retry. */
#pragma once
#include "rx_clock.h"
static bool rx_window(bool lo, bool (*capture)(void)) {
    bool ok=false;
    uint8_t status=0xff;
    if(!rx_start(lo))goto cleanup;
    uint64_t start = time_us_64(), end = start + 10000000;
    bool captured = false;
    ok = true;
    while (time_us_64() < end) {
        uint8_t enabled;
        if (getchar_timeout_us(0) >= 0 ||
            !clock_read(3, &enabled) || enabled != (lo ? 0xfd : 0xff) ||
            (lo && (!clock_read(0, &status) || (status & 0xa8)))) {ok=false; break;}
        if (!captured && time_us_64()-start >= 1000000) {
            captured=true;
            if (!capture()) {ok=false; break;}
        }
        sleep_ms(10);
    }
    ok = ok && captured;
cleanup:
    {
        bool stopped = rx_stop();
        printf("[rx_test] lo=%u complete=%u shutdown_verified=%u status=%02X TX=0 RX=0\n",
               lo, ok, stopped, status);
        return ok && stopped;
    }
}
