#include "eps_health.h"
#include <string.h>

static uint32_t add_ms(uint32_t age, uint32_t elapsed)
{
    return age > UINT32_MAX - elapsed ? UINT32_MAX : age + elapsed;
}

static void age_source(d08_source *s, uint32_t elapsed, uint32_t limit)
{
    s->age_ms = add_ms(s->age_ms, elapsed);
    s->read_age_ms = add_ms(s->read_age_ms, elapsed);
    if (s->quality == D08_VALID && s->age_ms >= limit) s->quality = D08_STALE;
}

void d08_age(d08_health *h, uint32_t now)
{
    if (!h->received) return;
    uint32_t elapsed = now - h->updated;
    h->updated = now;
    h->health_age_ms = add_ms(h->health_age_ms, elapsed);
    age_source(&h->controller, elapsed, EPS_STALE_MS);
    age_source(&h->pack, elapsed, PACK_STALE_MS);
    age_source(&h->charger, elapsed, CHARGER_STALE_MS);
    if (h->charger.read_age_ms >= CHARGER_STALE_MS) h->status_valid = false;
}

bool d08_valid(const uint8_t *p, size_t size)
{
    return size == D08_SIZE && p[0] == D08_VERSION && p[1] == D08_REV_B &&
           (p[2] >> 2) <= D08_READ_ERROR && p[7] <= 1 &&
           p[22] <= D08_READ_ERROR && p[23] <= D08_READ_ERROR;
}

/* Modulo-65536 source counters are scoped to the EPS boot. */
static bool newer(uint16_t next, uint16_t last)
{
    uint16_t step = next - last;
    return step && step < 0x8000;
}

bool d08_new_report(const d08_health *h, const uint8_t *p)
{
    return h->identified && (!h->received || h->rebaseline ||
                             newer(ul_u16(p + 18), h->controller.sequence));
}

static uint32_t wire_age(uint16_t age, uint32_t transit)
{
    return age == UINT16_MAX ? UINT32_MAX : add_ms(age, transit);
}

/* Readback may be recent even if the actual conversion has not advanced.
 * Never credit an older sequence or revive degraded data on a reread. */
typedef enum { REGRESSED, REPEATED, ADVANCED } sample_order;

static sample_order sample(d08_source *s, bool seen, const uint8_t *p, d08_quality quality,
                           uint32_t transit, uint32_t limit)
{
    uint16_t seq = ul_u16(p);
    uint32_t age = wire_age(ul_u16(p + 2), transit);
    uint32_t read = wire_age(ul_u16(p + 4), transit);
    if (quality == D08_VALID && (age == UINT32_MAX || read == UINT32_MAX || read > age))
        quality = D08_UNQUALIFIED;
    if (seen && !newer(seq, s->sequence)) {
        if (seq != s->sequence) {
            s->quality = D08_UNQUALIFIED;
            return REGRESSED;
        }
        if (s->age_ms < age) s->age_ms = age;
        s->read_age_ms = read;
        if (quality != D08_VALID) s->quality = quality;
        age_source(s, 0, limit);
        return REPEATED;
    }
    *s = (d08_source){seq, age, read, quality};
    age_source(s, 0, limit);
    return ADVANCED;
}

static d08_pack unpack_gauge(const uint8_t *p)
{
    return (d08_pack){
        .pack_mv = ul_u16(p + 30), .group_mv = {ul_u16(p + 32), ul_u16(p + 34)},
        .net_ma = (int16_t)ul_u16(p + 36),
        .ts_dC = {(int16_t)ul_u16(p + 38), (int16_t)ul_u16(p + 40)},
        .battery = ul_u16(p + 42), .safety = ul_u32(p + 44),
        .permanent = ul_u32(p + 48), .operation = ul_u32(p + 52)
    };
}

static void accept_pack(d08_health *h, const uint8_t *p, bool seen, uint32_t transit)
{
    sample_order order = sample(&h->pack, seen, p + 24, p[22], transit, PACK_STALE_MS);
    if (order == REGRESSED) return;
    if (order == ADVANCED) {
        h->pack_recorded = p[22] == D08_VALID;
        memcpy(h->pack_bytes, p + 30, sizeof(h->pack_bytes));
        h->discharge_allowed = p[7] != 0;
        h->gauge = unpack_gauge(p);
    } else if (h->pack_recorded && p[22] == D08_VALID &&
               (h->discharge_allowed != (p[7] != 0) ||
                memcmp(h->pack_bytes, p + 30, sizeof(h->pack_bytes)))) {
        h->pack_conflicts++;
        h->pack_conflict_seq = h->pack.sequence;
        h->conflicting_gauge = unpack_gauge(p);
        h->pack.quality = D08_UNQUALIFIED;
    }
    const unsigned required = PD3_RELEASED | BMS_HIGH | PACK_COMMISSIONED | PACK_AWAKE;
    if (h->pack.quality == D08_VALID && (h->flags & required) != required)
        h->pack.quality = D08_UNQUALIFIED;
}

static void accept_charger(d08_health *h, const uint8_t *p, bool seen, uint32_t transit)
{
    sample_order order = sample(&h->charger, seen, p + 56, p[23], transit, CHARGER_STALE_MS);
    h->status_valid = false;
    if (order == REGRESSED) return;
    ltc4162_raw_t *r = &h->raw;
    bool pec = (h->flags & CHARGER_PEC_OK) != 0;
    h->charger_pec = pec;
    if (order == ADVANCED) {
        h->adc_recorded = p[23] == D08_VALID && pec;
        memcpy(h->adc_bytes, p + 78, sizeof(h->adc_bytes));
        r->vbat = ul_u16(p + 78);
        r->vin = ul_u16(p + 80);
        r->vout = ul_u16(p + 82);
        r->ibat = ul_u16(p + 84);
        r->iin = ul_u16(p + 86);
        r->die_temp = ul_u16(p + 88);
        r->thermistor_voltage = ul_u16(p + 90);
    } else if (h->adc_recorded && p[23] == D08_VALID && pec &&
               memcmp(h->adc_bytes, p + 78, sizeof(h->adc_bytes))) {
        h->adc_conflicts++;
        h->adc_conflict_seq = h->charger.sequence;
        h->charger.quality = D08_UNQUALIFIED;
    }
    /* Status is tied to this read, even when the ADC has not advanced. */
    if (!pec || p[23] == D08_READ_ERROR) {
        if (h->charger.quality == D08_VALID) h->charger.quality = D08_READ_ERROR;
        return;
    }
    h->status_valid = h->charger.read_age_ms < CHARGER_STALE_MS &&
                      h->charger.read_age_ms <= wire_age(ul_u16(p + 58), transit);
    r->config_bits = ul_u16(p + 62);
    r->charger_config_bits = ul_u16(p + 64);
    r->charger_state = ul_u16(p + 66);
    r->charge_status = ul_u16(p + 68);
    r->limit_alerts = ul_u16(p + 70);
    r->charger_state_alerts = ul_u16(p + 72);
    r->charge_status_alerts = ul_u16(p + 74);
    r->system_status = ul_u16(p + 76);
    r->chem_cells = ul_u16(p + 92);
    r->telemetry_status = ul_u16(p + 94);
    if (h->charger.quality == D08_VALID &&
        ((r->chem_cells & 0x0f0f) != 0x0302 || !(r->telemetry_status & 1)))
        h->charger.quality = D08_UNQUALIFIED;
}

void d08_accept(d08_health *h, const uint8_t *p, uint32_t release, uint32_t now)
{
    d08_age(h, now);
    /* Bound sample transit by the whole request, including validation.
     * The transport freshness clock itself starts only at receipt. */
    uint32_t transit = now - release;
    uint32_t age = wire_age(ul_u16(p + 20), transit);
    h->controller = (d08_source){ul_u16(p + 18), age, age, p[2] >> 2};
    if (age == UINT32_MAX && h->controller.quality == D08_VALID) h->controller.quality = D08_UNQUALIFIED;
    age_source(&h->controller, 0, EPS_STALE_MS);
    h->can_state = p[2] & 3;
    h->flags = p[3];
    h->last_result = p[4];
    h->tec = p[5];
    h->rec = p[6];
    h->uptime = ul_u32(p + 8);
    h->reset = ul_u32(p + 12);
    h->bus_off = ul_u16(p + 16);

    /* A new same-boot session needs two observations. Its first report
     * anchors all three counters without refreshing health or history. */
    bool seen = h->received && !h->rebaseline;
    accept_pack(h, p, seen, transit);
    accept_charger(h, p, seen, transit);
    if (h->rebaseline) {
        h->poll_ok = h->rebaseline = false;
        h->controller.quality = h->pack.quality = h->charger.quality = D08_UNQUALIFIED;
        return;
    }
    h->poll_ok = true;
    h->received = true;
    h->updated = now;
    h->health_age_ms = 0;
}

static int32_t rounded(int32_t n, int32_t d)
{
    return (n < 0 ? n - d / 2 : n + d / 2) / d;
}

bool d08_live(const d08_health *h)
{
    return h->identified && h->received && h->poll_ok && h->health_age_ms < EPS_STALE_MS;
}

bool d08_convert(const d08_health *h, d08_readings *out)
{
    if (!d08_live(h) || h->charger.quality != D08_VALID) return false;
    const ltc4162_raw_t *r = &h->raw;
    /* LTC4162-L40, two groups. Both 33 milliohm shunts use 1.466 uV/count.
     * The BQ gauge reports an independent, already calibrated net current. */
    *out = (d08_readings){
        .vin_mv = rounded((int16_t)r->vin * 1649, 1000),
        .vout_mv = rounded((int16_t)r->vout * 1653, 1000),
        .vbat_mv = rounded((int16_t)r->vbat * 3848, 10000),
        .iin_ua = rounded((int16_t)r->iin * 1466, 33),
        .ibat_ua = rounded((int16_t)r->ibat * 1466, 33),
        .die_mc = rounded((int16_t)r->die_temp * 43, 2) - 264400
    };
    return true;
}

d08_hold d08_sensor_hold(const d08_health *h, bool battery_idle)
{
    if (!d08_live(h) || h->controller.quality != D08_VALID || h->can_state)
        return SENSOR_CONTROL;
    const unsigned good = SRC_HIGH | ALERT_HIGH | BMS_HIGH;
    if ((h->flags & good) != good) return SENSOR_INPUT;
    const d08_pack *g = &h->gauge;
    /* Only the all-clear synthetic status vector is characterized. */
    if (h->pack.quality != D08_VALID || !h->discharge_allowed ||
        g->battery || g->safety || g->permanent || g->operation) return SENSOR_PACK;
    const ltc4162_raw_t *r = &h->raw;
    if (!h->status_valid || !h->charger_pec || r->chem_cells != 0x0302 ||
        r->config_bits || r->charger_config_bits || r->charger_state || r->charge_status ||
        r->limit_alerts || r->charger_state_alerts || r->charge_status_alerts ||
        r->system_status) return SENSOR_CONFIG;
    if (battery_idle) {
        if (h->charger.quality != D08_UNAVAILABLE || r->telemetry_status) return SENSOR_IDLE;
    } else if (h->charger.quality != D08_VALID || r->telemetry_status != 1) return SENSOR_ADC;
    return SENSOR_OK;
}
