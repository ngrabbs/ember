/* Synthetic UART/operator and CAN adapter. No peripheral or device handles. */
#include "traffic.h"
#include <assert.h>

static d12 s;
static ea_node n;
static d12_rx rx;
static cf_frame sent;
static d12_route route;
static uint32_t ticket;

void sim_bind(const ea_node *primary, uint32_t now)
{
    n = *primary;
    rx = (d12_rx){0};
    ticket = 0;
    d12_init(&s, &n, now);
}

void sim_start(unsigned revision, unsigned primary)
{
    ea_node node = {.state = EA_SAFE, .position = primary, .primary = primary, .revision = revision,
                    .assembly = 42, .boot = revision << 12 | (primary - 1) << 11};
    sim_bind(&node, 0);
}

static bool send_frame(const ea_node *node, d12_route r, const cf_frame *f)
{
    assert(ea_primary(node) && route == ROUTES);
    assert(f->id == EPS_TX || f->id == STOP_TX || f->id == CF_PAYLOAD_REQUEST_ID ||
           f->id == CF_IHU_ID || f->id == DR_QUERY_ID);
    sent = *f;
    route = r;
    return true;
}

void sim_receive(unsigned id, const uint8_t *data, unsigned size, uint32_t now)
{
    cf_frame f = {.id = id, .size = size};
    assert(size <= 8);
    memcpy(f.data, data, size);
    d12_push(&rx, &f, now);
}

int sim_submit(uint32_t now, uint8_t *data)
{
    route = ROUTES;
    if (!d12_drain(&s, &n, &rx, now)) return -1;
    d12_tick(&s, &n, now, send_frame);
    if (route == ROUTES) return 0;
    memcpy(data, sent.data, sent.size);
    return sent.id << 8 | sent.size;
}

/* The shared-bus fixture resolves arbitration before it confirms a frame. */
void sim_confirm(uint32_t now, int sent_ok) { d12_confirm(&s, &n, route, now, sent_ok); }

int sim_tick(uint32_t now, uint8_t *data)
{
    int frame = sim_submit(now, data);
    if (frame > 0) sim_confirm(now, 1);
    return frame;
}

void sim_bus_off(void)
{
    ea_inhibit(&n, EA_BUS);
    d12_fault(&s);
}

int sim_stats(unsigned r, uint32_t *out, unsigned count)
{
    assert(r < ROUTES);
    const d12_stats *a = &s.stats[r];
    uint32_t fields[] = {a->complete, a->sent, a->received, a->invalid, a->dropped, a->missed,
                         a->timeout, a->errors, a->high_water, a->rejected, a->duplicates,
                         s.routine.peak, s.burst.peak, s.stop.submitted, s.stop.accepted,
                         s.stop.first_tx, n.state, n.boot, s.origin, a->busy, a->skipped};
    if (count != sizeof(fields)/sizeof(fields[0])) return 0;
    memcpy(out, fields, sizeof(fields));
    return 1;
}

int sim_fresh(unsigned r)
{
    assert(r >= EPS && r <= PAYLOAD);
    return s.peer[r].fresh && s.peer[r].session && !s.peer[r].needs_probe;
}

int sim_probe(unsigned peer, uint32_t now) { return d12_probe(&s, &n, peer, now); }
int sim_stop(uint32_t now) { return d12_stop(&s, &n, now); }
int sim_stop_state(void) { return s.stop.outcome; }
int sim_saved_at(void) { return s.stop.reply.stamp; }
int sim_stop_id(void) { return s.stop.request; }
int sim_recover(void) { return d12_recover(&s, &n); }
void sim_ready(int ready) { d12_payload_ready(&s, &n, ready); }
void sim_monitor(void) { n.state = EA_MONITOR; }
void sim_fault(void) { d12_fault(&s); }

#ifdef D08_POWER_SIM
int sim_state(void) { return s.power_event.outcome; }
int sim_request(void) { return s.power_event.request; }
int sim_record(void) { return d08_recorded(&s, s.power_event.request); }
int sim_reason(void) { return s.power_event.reply.data[2]; }
void sim_delay(unsigned delay) { s.power.cut_delay_ms = delay; }

/* Deliberately narrow synthetic windows around the existing test vector.
 * None of these numbers are electrical limits. */
static d08_release release(void)
{
    return (d08_release){
        .ticket = ++ticket, .primary_boot = n.boot, .eps_boot = s.peer[EPS].inventory.boot,
        .health_request = s.peer[EPS].latest.request,
        .cycle = s.power.cycle, .stop_request = s.power.stop_request, .target = D08_ON,
        .reviewed = true, .local_clear = true, .rbf_run = true, .rails_ok = true,
        .build_ok = true, .discharged = true, .off_time = true, .no_backfeed = true,
        .mode = SOURCE_EXTERNAL,
        .limits = {{7699, 7701}, {3839, 3861}, {-322, -320}, {241, 254},
                   {9893, 9895}, {7768, 7770}, {7695, 7697}, {44423, 44425},
                   {-44425, -44423}, {25849, 25851}}
    };
}

int sim_command(unsigned target, uint32_t now, unsigned mode)
{
    d08_release a = release();
    a.mode = mode;
    a.target = target;
    return d08_request(&s, &n, target, &a, now);
}

#endif

#ifdef CHECK_GATES
int main(void)
{
    sim_start(1, 1);
    d12_peer *p = &s.peer[EPS];
    dr_seen(&p->inventory, 0, 42);
    p->session = p->fresh = true;
    p->latest = (d12_sample){.type = EPS_REPORT, .request = 3, .boot = 42};
    s.eps.identified = true;
    ul_p32(s.eps.identity + 24, 42);
    uint8_t health[96] = {1, 2, 4, 0xf7, 0, 0, 0, 1};
    health[22] = health[23] = 1;
    const uint16_t pack[] = {7700, 3840, 3860, (uint16_t)-321, 242, 253};
    const uint16_t adc[] = {20000, 6000, 4700, (uint16_t)-1000, 1000, 13500};
    for (int i = 0; i < 6; ++i) {
        ul_p16(health + 30 + i*2, pack[i]);
        ul_p16(health + 78 + i*2, adc[i]);
    }
    ul_p16(health + 92, 0x302);
    ul_p16(health + 94, 1);
    uint32_t t = UINT32_MAX - 20;
    d08_accept(&s.eps, health, t, t);
    d08_observe(&s, health);
    assert(sim_command(1, t, 1) == D08_SESSION);
    health[19]++;
    d08_accept(&s.eps, health, t, t);
    d08_observe(&s, health);

    d08_release a = release();
    bool *gates[] = {&a.reviewed, &a.local_clear, &a.rbf_run, &a.rails_ok, &a.build_ok,
                     &a.discharged, &a.off_time, &a.no_backfeed};
    for (unsigned i = 0; i < sizeof(gates)/sizeof(*gates); ++i) {
        a = release();
        *gates[i] = false;
        assert(d08_request(&s, &n, D08_ON, &a, t) == D08_OPERATOR);
        *gates[i] = true;
        assert(d08_request(&s, &n, D08_ON, &a, t) == D08_OPERATOR);
    }
    a = release();
    a.target = D08_OFF;
    assert(d08_request(&s, &n, D08_ON, &a, t) == D08_OPERATOR);
    a = release();
    a.limits = (d08_limits){0};
    assert(d08_request(&s, &n, D08_ON, &a, t) == D08_LIMITS);
    a = release();
    a.health_request++;
    assert(d08_request(&s, &n, D08_ON, &a, t) == D08_SESSION);
    assert(sim_command(1, t + 3000, 1) == D08_SESSION);
    s.eps.pack.age_ms = 3000;
    assert(sim_command(1, t, 1) == D08_PACK);
    s.eps.pack.age_ms = 0;
    s.eps.charger.age_ms = 6500;
    assert(sim_command(1, t, 1) == D08_CHARGER);
    s.eps.charger.age_ms = 6499;
    assert(sim_command(1, t, 1) == D08_OK);
    uint8_t data[8];
    assert(sim_tick(t, data) > 0);
    assert(!sim_tick(t + 2, data)); /* expired during fragmentation */
    assert(sim_state() == UNKNOWN && !sim_record() && s.peer[EPS].needs_probe);
    assert(sim_command(1, t + 3, 1) == D08_UNCERTAIN);
    assert(!sim_tick(t + 1000, data)); /* no retry through tick rollover */
    return 0;
}
#endif

/* During steady polling the endurance runner may jump to the next release
 * only when there are no transactions or queued frames left to service. */
int sim_idle(void)
{
    if (n.pending || s.probe || s.discovery_tx || s.stopping ||
        rx.control.head != rx.control.tail || rx.routine.head != rx.routine.tail) return 0;
    for (unsigned r = STOP; r < DISCOVERY; ++r)
        if (s.tx[r].phase != FREE) return 0;
    return 1;
}
