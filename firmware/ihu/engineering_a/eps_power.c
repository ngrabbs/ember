/* Offline D08 policy. Only the test harness links this translation unit. */
#include "traffic.h"
#ifndef D08_POWER_SIM
#error "Host simulation only"
#endif

static bool within(d08_range range, int32_t value)
{
    return range.low < range.high && value >= range.low && value <= range.high;
}

static d08_reason start_checks(const d08_health *h, const d08_release *a)
{
    if (!a->rbf_run || !a->rails_ok || !a->build_ok || !a->discharged ||
        !a->off_time || !a->no_backfeed) return D08_OPERATOR;
    if (a->mode != SOURCE_EXTERNAL && a->mode != SOURCE_BATTERY_IDLE) return D08_CHARGER;
    bool idle = a->mode == SOURCE_BATTERY_IDLE;
    switch (d08_sensor_hold(h, idle)) {
    case SENSOR_OK: break;
    case SENSOR_CONTROL: return D08_SESSION;
    case SENSOR_INPUT: return D08_FAULT;
    case SENSOR_PACK: return D08_PACK;
    default: return D08_CHARGER;
    }
    const d08_limits *l = &a->limits;
    const d08_pack *g = &h->gauge;
    if (!within(l->pack_mv, g->pack_mv) || !within(l->net_ma, g->net_ma)) return D08_LIMITS;
    for (unsigned i = 0; i < 2; ++i)
        if (!within(l->group_mv, g->group_mv[i]) || !within(l->ts_dC, g->ts_dC[i]))
            return D08_LIMITS;
    d08_readings r;
    if (!idle && (!d08_convert(h, &r) ||
        !within(l->vin_mv, r.vin_mv) || !within(l->vout_mv, r.vout_mv) ||
        !within(l->vbat_mv, r.vbat_mv) || !within(l->iin_ua, r.iin_ua) ||
        !within(l->ibat_ua, r.ibat_ua) || !within(l->die_mc, r.die_mc))) return D08_LIMITS;
    return D08_OK;
}

static bool controller(const d08_health *h)
{
    return d08_live(h) && h->controller.quality == D08_VALID && !h->can_state;
}

void d08_lost(d12 *s)
{
    d08_power *p = &s->power;
    p->baseline = p->synced = false;
    p->cycle = p->stop_request = 0;
    if (s->power_event.outcome == RUNNING) {
        s->power_event.outcome = UNKNOWN;
        p->uncertain = true;
    }
}

/* Check the current A1 itself. The health decoder deliberately preserves
 * earlier sensor values on a conflicting repeat or regressed sequence.
 * An aged conversion alone is not evidence of a fault. */
static bool cycle_intact(const d08_power *p, const d08_health *h, const uint8_t *report)
{
    const unsigned good = PB15_ON | SRC_HIGH | ALERT_HIGH | BMS_HIGH;
    return p->cycle && h->bus_off == p->cycle_bus_off && (h->flags & good) == good &&
           (report[22] != D08_VALID || report[7]) &&
           /* U7 battery, safety, permanent fault and operation status */
           !ul_u16(report + 42) && !ul_u32(report + 44) &&
           !ul_u32(report + 48) && !ul_u32(report + 52) &&
           /* U6 limit, charger state and charge status alerts */
           !ul_u16(report + 70) && !ul_u16(report + 72) && !ul_u16(report + 74);
}

void d08_observe(d12 *s, const uint8_t report[D08_SIZE])
{
    d08_power *p = &s->power;
    if (!controller(&s->eps)) {
        d08_lost(s);
        return;
    }
    /* Two observations, including after reconnect. A1 has already passed
     * d08_new_report. A conflicting command state destroys cycle evidence. */
    p->synced = p->baseline;
    p->baseline = true;
    if (!cycle_intact(p, &s->eps, report))
        p->cycle = p->stop_request = 0;
}

static d08_reason check(const d12 *s, const ea_node *n, uint8_t target,
                        const d08_release *a, uint32_t now)
{
    const d08_power *p = &s->power;
    const d12_peer *peer = &s->peer[EPS];
    if (!ea_primary(n) || !n->revision || n->revision > EA_REV_MAX ||
        (n->boot & 0x7ffu) >= EA_SLOTS - EA_HEADER_WORDS ||
        n->boot != s->origin || a->primary_boot != s->origin ||
        (n->boot >> 12) != n->revision || ((n->boot >> 11) & 1) != n->primary - 1u)
        return D08_AUTHORITY;
    if (p->uncertain) return D08_UNCERTAIN;
    d08_health h = s->eps;
    d08_age(&h, now);
    if (!p->synced || !peer->session || !peer->fresh || peer->needs_probe ||
        !controller(&h) || !a->eps_boot || a->eps_boot != peer->inventory.boot ||
        ul_u32(h.identity + 24) != a->eps_boot || a->health_request != peer->latest.request ||
        peer->latest.type != EPS_REPORT || peer->latest.boot != a->eps_boot ||
        n->pending || s->discovery_tx) return D08_SESSION;
    if (!a->reviewed || !a->local_clear || a->target != target ||
        a->cycle != p->cycle || a->stop_request != p->stop_request) return D08_OPERATOR;
    if (target > D08_ON || !!(h.flags & PB15_ON) == target) return D08_STATE;
    if (target == D08_ON) {
        if (p->cycle || s->stopping || n->payload_ready || s->stop.outcome != EMPTY)
            return D08_STATE;
        return start_checks(&h, a);
    }

    const d12_event *e = &s->stop;
    if (!s->stopping || !n->payload_ready || !p->stop_request ||
        !cycle_intact(p, &h, peer->latest.data) ||
        e->outcome != REPORTED || !e->simulated || e->request != p->stop_request ||
        e->boot != s->peer[PAYLOAD].inventory.boot || !s->peer[PAYLOAD].session ||
        e->reply.type != STOP_SAVED || e->reply.request != e->request || e->reply.boot != e->boot ||
        !d07_reply(e->reply.data, e->reply.size, e->boot, true, true) ||
        !p->cut_delay_ms || now - e->reply.stamp < p->cut_delay_ms)
        return D08_SHUTDOWN;
    return D08_OK;
}

d08_reason d08_request(d12 *s, const ea_node *n, uint8_t target,
                       const d08_release *a, uint32_t now)
{
    d08_power *p = &s->power;
    if (!a || a->ticket <= p->ticket) return D08_OPERATOR;
    p->ticket = a->ticket; /* even an inhibited attempt consumes its release */
    d12_transaction *t = &s->tx[EPS];
    if (p->uncertain) return D08_UNCERTAIN;
    if (t->phase != FREE || s->power_event.outcome != EMPTY || s->sequence == UINT32_MAX)
        return D08_BUSY;
    d08_reason reason = check(s, n, target, a, now);
    if (reason != D08_OK) return reason;
    p->target = target;
    p->sequence = s->eps.controller.sequence;
    p->release = *a;
    ul_packet packet = {.version = UL_VERSION, .sender = s->origin, .origin = s->origin,
                        .request = ++s->sequence, .type = EPS_SWITCH, .size = D08_SWITCH_SIZE};
    d08_encode_switch(packet.payload, target, a->eps_boot, p->sequence);
    *t = (d12_transaction){.type = EPS_SWITCH, .request = packet.request, .boot = a->eps_boot,
                           .phase = SENDING, .release = now, .next_tx = now, .simulated = true};
    t->length = (uint8_t)ul_encode(&packet, t->wire);
    s->power_event = (d12_event){.outcome = RUNNING, .request = packet.request, .submitted = now,
                                 .boot = t->boot, .simulated = true};
    return D08_OK;
}

bool d08_admissible(const d12 *s, const ea_node *n, uint32_t now)
{
    const d08_power *p = &s->power;
    return s->power_event.outcome == RUNNING && s->tx[EPS].simulated &&
           p->sequence == s->eps.controller.sequence &&
           check(s, n, p->target, &p->release, now) == D08_OK;
}

void d08_complete(d12 *s, const ul_packet *reply, uint32_t now)
{
    d08_power *p = &s->power;
    d12_event *e = &s->power_event;
    bool applied = reply->type == EPS_SWITCH_REPLY && reply->payload[1] == D08_APPLIED;
    e->outcome = applied ? REPORTED : REJECTED;
    e->reply = (d12_sample){.type = reply->type, .boot = reply->sender, .request = reply->request,
                            .stamp = now, .size = (uint8_t)reply->size};
    memcpy(e->reply.data, reply->payload, reply->size);
    if (applied) s->stats[EPS].complete++;
    else s->stats[EPS].rejected++;
    p->stop_request = 0;
    p->cycle = applied && p->target == D08_ON ? e->request : 0;
    if (p->cycle) p->cycle_bus_off = s->eps.bus_off;
    /* Await a new A1 before another decision. A3 is historical evidence. */
    p->synced = false;
}

bool d08_recorded(d12 *s, uint32_t request)
{
    if (!request || s->power_event.request != request || s->power_event.outcome < REPORTED)
        return false;
    /* UNKNOWN also suspends EPS. Reconcile by discovery/HELLO/ID and
     * advancing A1 first. A high command cannot recreate a lost cycle. */
    if (s->power.uncertain && !s->power.synced) return false;
    s->power.uncertain = false;
    s->power_event = (d12_event){0};
    return true;
}
