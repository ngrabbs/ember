#pragma once
#include "firmware_info_wire.h"
#include "../../shared/ltc4162_registers.h"

/* Bench layout only. Never a native POWER_STATUS record or a switch permit. */
enum { D08_SIZE = 96, D08_VERSION = 1, D08_REV_B = 2,
       EPS_STALE_MS = 3000, PACK_STALE_MS = 3000, CHARGER_STALE_MS = 6500 };
enum { SRC_HIGH = 1, ALERT_HIGH = 2, BMS_HIGH = 4, PB15_ON = 8,
       PD3_RELEASED = 16, CHARGER_PEC_OK = 32, PACK_COMMISSIONED = 64, PACK_AWAKE = 128 };
typedef enum { D08_UNAVAILABLE, D08_VALID, D08_UNQUALIFIED, D08_STALE, D08_READ_ERROR } d08_quality;

typedef struct {
    uint16_t sequence;
    uint32_t age_ms, read_age_ms;
    d08_quality quality;
} d08_source;

typedef struct {
    uint16_t pack_mv, group_mv[2], battery;
    int16_t net_ma, ts_dC[2];
    uint32_t safety, permanent, operation;
} d08_pack;

typedef struct {
    uint8_t identity[FI_SIZE]; /* immutable for this HELLO session */
    bool identified, received, poll_ok, rebaseline;
    uint32_t updated, health_age_ms;
    d08_source controller, pack, charger;
    uint8_t can_state, flags, last_result, tec, rec;
    bool discharge_allowed;
    uint16_t bus_off;
    uint32_t uptime, reset;
    d08_pack gauge;
    ltc4162_raw_t raw;
    bool status_valid, charger_pec;
    /* Compare wire bytes, independent of struct padding and host byte order. */
    uint8_t pack_bytes[26], adc_bytes[14];
    bool pack_recorded, adc_recorded;
    uint32_t pack_conflicts, adc_conflicts;
    uint16_t pack_conflict_seq, adc_conflict_seq;
    d08_pack conflicting_gauge;
} d08_health;

typedef struct {
    int32_t vin_mv, vout_mv, vbat_mv, iin_ua, ibat_ua, die_mc;
} d08_readings;

void d08_age(d08_health *h, uint32_t now);
bool d08_valid(const uint8_t *body, size_t size);
bool d08_new_report(const d08_health *h, const uint8_t *body);
void d08_accept(d08_health *h, const uint8_t *body, uint32_t release, uint32_t now);
bool d08_live(const d08_health *h);
bool d08_convert(const d08_health *h, d08_readings *out);

/* Diagnostic only. Passing these sensor checks cannot authorize a switch. */
typedef enum { SENSOR_OK, SENSOR_CONTROL, SENSOR_INPUT, SENSOR_PACK, SENSOR_CONFIG,
               SENSOR_IDLE, SENSOR_ADC } d08_hold;
d08_hold d08_sensor_hold(const d08_health *h, bool battery_idle);
