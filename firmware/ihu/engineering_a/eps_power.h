#pragma once
#include "eps_switch.h"

#if !defined(D08_POWER_SIM) || defined(IHU_STM32) || defined(STM32G0B1xx) || D07_LIVE_STOP
#error "D08 simulated switching is restricted to the offline host with simulated D07"
#endif

typedef struct { int32_t low, high; } d08_range;
typedef struct {
    d08_range pack_mv, group_mv, net_ma, ts_dC;
    d08_range vin_mv, vout_mv, vbat_mv, iin_ua, ibat_ua, die_mc;
} d08_limits;

typedef enum { SOURCE_UNKNOWN, SOURCE_EXTERNAL, SOURCE_BATTERY_IDLE } d08_mode;
/* Injected by the host operator for one attempt only. Neither A1 nor the
 * carrier reports these external checks. There are no production defaults. */
typedef struct {
    uint32_t ticket, primary_boot, eps_boot, health_request;
    uint32_t cycle, stop_request;
    uint8_t target;
    bool reviewed, local_clear, rbf_run, rails_ok, build_ok, discharged, off_time, no_backfeed;
    d08_mode mode;
    d08_limits limits;
} d08_release;

typedef struct {
    uint32_t ticket, cycle, stop_request, last_payload_boot;
    uint32_t cut_delay_ms; /* zero disables OFF, set only by the host fixture */
    bool baseline, synced, uncertain;
    uint16_t sequence, cycle_bus_off;
    uint8_t target;
    d08_release release;
} d08_power;
