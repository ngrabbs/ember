/* Millisecond clock and synthetic CAN peers. Exercise the production
 * scheduler, codec and ISR rings without enabling any board command. */
#include "traffic.h"
#include <assert.h>
#include <stdio.h>

static d12 s;
static ea_node n;
static d12_rx rx;
static cf_frame last;
static d12_route sent;
static uint32_t now;
static bool blocked, delay;
static cf_reader reader[DISCOVERY];
static const uint16_t tx[] = {0x690, 0x6a0, 0x710, 0x740};
static const uint16_t reply[] = {0x691, 0x6a1, 0x711, 0x741};

static void reset(uint32_t start)
{
    n = (ea_node){.state = EA_SAFE, .position = 1, .primary = 1, .boot = 0x1000, .revision = 1};
    rx = (d12_rx){0};
    memset(reader, 0, sizeof(reader));
    blocked = delay = false;
    d12_init(&s, &n, start);
}

static void connect(d12_route r)
{
    dr_seen(&s.peer[r].inventory, 0, 0x2000 + r);
    s.peer[r].session = true;
    if (r == PAYLOAD) d12_payload_ready(&s, &n, true);
}

static bool transmit(const ea_node *node, d12_route r, const cf_frame *f)
{
    assert(ea_primary(node) && sent == ROUTES);
    if (blocked) return false;
    sent = r;
    last = *f;
    if (r == DISCOVERY) {
        assert(ea_allowed(node, f));
        return true;
    }
    d12_transaction *t = &s.tx[r];
    assert(f->id == tx[r] && f->size <= 8 && f->data[3] == t->index);
    assert(ul_u16(f->data + 1) == (uint16_t)t->request);
    if (t->index) assert(now - reader[r].last >= 2);
    if (cf_feed(&reader[r], f, tx[r], now)) {
        ul_packet p;
        ul_reader decoder = {0};
        for (size_t i = 0; i < reader[r].used; ++i)
            assert(ul_feed(&decoder, reader[r].wire[i], now, &p) == (i + 1 == reader[r].used));
        assert(p.sender == n.boot && p.origin == n.boot && p.request == t->request);
        assert(p.version == 1 && p.type == t->type && p.size <= BODY_LIMIT);
        if (p.type == EPS_HEALTH || p.type == RADIO_HEALTH || p.type == STOP_REQUEST)
            assert(p.size == 4 && ul_u32(p.payload) == t->boot);
        else assert(!p.size && (p.type == UL_HELLO || p.type == PL_STATUS || p.type == PL_FIRE_CHECK));
    }
    return true;
}

static d12_route tick(uint32_t at)
{
    now = at;
    sent = ROUTES;
    assert(d12_drain(&s, &n, &rx, now));
    d12_tick(&s, &n, now, transmit);
    if (!delay && sent != ROUTES) d12_confirm(&s, &n, sent, now, true);
    return sent;
}

static ul_packet response(d12_route r, uint8_t type, uint16_t size)
{
    const d12_transaction *t = &s.tx[r];
    ul_packet p = {.version = 1, .type = type, .origin = n.boot, .sender = t->boot,
                   .request = t->request, .size = size};
    if (type == PL_STATUS_ACK || type == PL_FIRE_RESULT) {
        p.payload[0] = 1;
        p.payload[1] = type == PL_STATUS_ACK ? 4 : 0;
        p.payload[2] = 1;
        ul_p32(p.payload + 4, t->boot);
        ul_p32(p.payload + 12, 1);
    }
    return p;
}

static void feed(d12_route r, const ul_packet *p, uint32_t at, int bad)
{
    uint8_t wire[UL_WIRE_MAX];
    size_t len = ul_encode(p, wire);
    assert(len);
    if (bad == 1) wire[len - 2] ^= 1;
    if (bad == 2) wire[4] = 0;
    cf_frame f;
    for (unsigned i = 0; cf_fragment(wire, len, reply[r], (uint16_t)p->request, i, &f); ++i) {
        if (!i && bad == 3) f.data[3]++;
        if (!i && bad == 4) f.size--;
        if (!i && bad == 5) f.data[1]++;
        if (!i && bad == 6) f.data[0] |= 4;
        if (bad == 7 && i == 2) continue;
        d12_push(&rx, &f, at);
    }
    assert(d12_drain(&s, &n, &rx, at));
}

static void answer(d12_route r, uint8_t type, unsigned size, uint32_t at)
{
    ul_packet p = response(r, type, size);
    feed(r, &p, at, 0);
}

static void discovery(void)
{
    reset(0);
    assert(!d12_probe(&s, &n, 3, 0) && !d12_probe(&s, &n, 4, 0));
    assert(d12_probe(&s, &n, 1, 0) && !d12_probe(&s, &n, 2, 0));
    assert(tick(749) == ROUTES);
    blocked = true;
    assert(tick(750) == ROUTES && !n.nonce && !n.pending);
    blocked = false;
    assert(tick(751) == DISCOVERY && n.pending == 1);
    cf_frame f;
    assert(dr_respond(&last, 1, 42, &f));
    f.data[3] ^= 1;
    d12_push(&rx, &f, 752);
    tick(752);
    assert(n.pending && !s.peer[EPS].inventory.seen);
    f.data[3] ^= 1;
    d12_push(&rx, &f, 753);
    tick(753);
    assert(!n.pending && !s.peer[EPS].session && s.peer[EPS].inventory.boot == 42);
    for (unsigned i = 1000; i <= 1010; ++i) tick(i);
    assert(s.tx[EPS].type == UL_HELLO && s.tx[EPS].phase == WAIT_REPLY);
    answer(EPS, UL_HELLO_ACK, 0, 1011);
    assert(s.peer[EPS].session && !s.peer[EPS].latest.request);
    assert(tick(2000) == EPS && s.tx[EPS].type == EPS_HEALTH);
    assert(!d12_probe(&s, &n, 2, 2750) && d12_probe(&s, &n, 1, 2751));
    assert(tick(2751) == DISCOVERY && n.pending);
    assert(dr_respond(&last, 1, 43, &f));
    d12_push(&rx, &f, 2752);
    tick(2752);
    assert(s.peer[EPS].inventory.boot == 43 && !s.peer[EPS].session);
    assert(tick(3000) == EPS && s.tx[EPS].type == UL_HELLO);

    reset(UINT32_MAX - 749);
    assert(d12_probe(&s, &n, 2, UINT32_MAX));
    assert(tick(0) == DISCOVERY);
    tick(1000);
    assert(!n.pending && s.stats[DISCOVERY].timeout == 1);
    assert(d12_probe(&s, &n, 2, 2000));
    blocked = true;
    tick(2000);
    blocked = false;
    assert(tick(2050) == ROUTES && !s.probe && s.stats[DISCOVERY].skipped == 1);
    assert(tick(3000) == ROUTES);

    reset(0);
    d12_payload_ready(&s, &n, true);
    assert(d12_probe(&s, &n, 4, 0));
    d12_payload_ready(&s, &n, false);
    assert(tick(750) == ROUTES);
    d12_payload_ready(&s, &n, true);
    assert(d12_probe(&s, &n, 4, 751) && tick(751) == DISCOVERY);
    assert(dr_respond(&last, 4, 55, &f));
    d12_payload_ready(&s, &n, false);
    d12_push(&rx, &f, 752);
    tick(752);
    assert(!n.pending && !s.peer[PAYLOAD].inventory.seen);

    reset(0);
    n.state = EA_MONITOR;
    n.position = 2;
    d12_payload_ready(&s, &n, true);
    assert(!n.payload_ready && !d12_probe(&s, &n, 1, 0));
    assert(!d12_camera(&s, &n, 0) && !d12_stop(&s, &n, 0));
    assert(tick(750) == ROUTES);
}

static void schedule(void)
{
    reset(0);
    connect(EPS);
    connect(RADIO);
    connect(PAYLOAD);
    assert(d12_probe(&s, &n, 2, 0));
    for (unsigned i = 0; i < 1000; ++i) {
        d12_route r = tick(i);
        if (i == 0) assert(r == EPS && s.tx[r].type == 0xa0);
        if (i == 250) assert(r == RADIO && s.tx[r].type == 0xa8);
        if (i == 500) assert(r == PAYLOAD && s.tx[r].type == 0x94);
        if (i == 750) {
            assert(r == DISCOVERY);
            cf_frame f;
            assert(dr_respond(&last, 2, 42, &f));
            d12_push(&rx, &f, 751);
        }
        if (i == 80) answer(EPS, EPS_REPORT, 96, i);
        if (i == 300) answer(RADIO, RADIO_REPORT, 32, i);
        if (i == 550) answer(PAYLOAD, PL_STATUS_ACK, 28, i);
    }
    assert(s.stats[EPS].sent == 7 && s.stats[EPS].received == 30);
    assert(s.stats[RADIO].sent == 7 && s.stats[RADIO].received == 14);
    assert(s.stats[PAYLOAD].sent == 6 && s.stats[PAYLOAD].received == 13);
    assert(s.routine.peak == 79 && s.burst.peak == 37);
    assert(s.peer[EPS].latest.stamp == 80 && s.peer[PAYLOAD].latest.stamp == 550);
    assert(tick(4050) == EPS && s.tx[EPS].release == 4000 && s.stats[EPS].skipped == 3);
    assert(tick(4051) == ROUTES && tick(4052) == EPS);
    assert(tick(4250) == RADIO && s.stats[EPS].missed == 1);

    reset(UINT32_MAX - 5);
    connect(EPS);
    delay = true;
    assert(tick(UINT32_MAX - 5) == EPS && tick(10) == ROUTES);
    d12_confirm(&s, &n, EPS, 10, true);
    assert(tick(11) == ROUTES && tick(12) == EPS);
    d12_confirm(&s, &n, EPS, 13, false);
    assert(s.stats[EPS].errors == 1 && tick(14) == ROUTES);
    s.sequence = UINT32_MAX;
    assert(tick(994) == ROUTES && s.sequence == UINT32_MAX);
}

static void correlation(void)
{
    reset(0);
    connect(EPS);
    for (unsigned i = 0; i <= 12; ++i) tick(i);
    ul_packet good = response(EPS, EPS_REPORT, 96);
    for (int i = 1; i <= 7; ++i) feed(EPS, &good, 12 + i, i);
    feed(RADIO, &good, 20, 0);
    for (unsigned i = 0; i < 7; ++i) {
        ul_packet p = good;
        switch (i) {
        case 0: p.sender++; break;
        case 1: p.origin++; break;
        case 2: p.request += 65536; break;
        case 3: p.version++; break;
        case 4: p.type = EPS_SWITCH_REPLY; break;
        case 5: p.size = 95; break;
        case 6: p.size = 129; break;
        }
        feed(EPS, &p, 21 + i, 0);
    }
    assert(s.tx[EPS].phase == WAIT_REPLY && !s.peer[EPS].latest.request && s.stats[EPS].invalid);
    feed(EPS, &good, 249, 0);
    feed(EPS, &good, 250, 0);
    assert(s.peer[EPS].latest.stamp == 249 && s.stats[EPS].complete == 1 && s.stats[EPS].duplicates == 1);
    for (unsigned i = 1000; i <= 1012; ++i) tick(i);
    answer(EPS, EPS_REPORT, 96, 1250);
    assert(s.stats[EPS].timeout == 1 && s.peer[EPS].latest.stamp == 249);
    for (unsigned i = 2000; i <= 2012; ++i) tick(i);
    ul_packet busy = response(EPS, UL_ERROR, 1);
    busy.payload[0] = CF_BUSY;
    feed(EPS, &busy, 2020, 0);
    assert(s.stats[EPS].rejected == 1 && s.stats[EPS].complete == 1);
}

static void overlap(void)
{
    reset(0);
    connect(EPS);
    connect(RADIO);
    connect(PAYLOAD);
    assert(d12_camera(&s, &n, 0) && !d12_camera(&s, &n, 1));
    assert(d12_probe(&s, &n, 1, 0));
    for (unsigned i = 0; i < 12000; ++i) {
        if (i == 11004) {
            assert(d12_stop(&s, &n, i) && !d12_stop(&s, &n, i));
            assert(!d12_camera(&s, &n, i) && !d12_probe(&s, &n, 1, i));
        }
        d12_route r = tick(i);
        if (i == 11004) assert(r == STOP);
        if (i % 1000 == 80) answer(EPS, EPS_REPORT, 96, i);
        if (i % 1000 == 300) answer(RADIO, RADIO_REPORT, 32, i);
        if (i == 11030) answer(STOP, STOP_SAVED, 8, i); /* out of order */
        if (i == 11040) {
            assert(s.stop.outcome == RUNNING);
            answer(STOP, STOP_ACCEPT, 8, i);
            assert(s.stop.outcome == ACCEPTED);
        }
        if (i == 11050) answer(STOP, STOP_ACCEPT, 8, i);
        if (i == 11990) answer(PAYLOAD, PL_FIRE_RESULT, 16, i);
        if (i == 11999) answer(STOP, STOP_SAVED, 8, i);
    }
    assert(s.stop.accepted == 11040 && s.stop.first_tx == 11004 && s.stop.outcome == REPORTED);
    assert(s.stats[STOP].duplicates == 1 && s.camera.outcome == REPORTED && s.stopping);
    assert(s.stats[EPS].complete == 12 && s.stats[RADIO].complete == 12);
    assert(s.stats[PAYLOAD].sent == 6 && !s.stats[DISCOVERY].sent);
    for (unsigned r = STOP; r < ROUTES; ++r)
        assert(!s.stats[r].dropped && !s.stats[r].missed);
    assert(!s.routine.excess && !s.burst.excess);

    reset(0);
    connect(PAYLOAD);
    assert(d12_camera(&s, &n, 0));
    for (unsigned i = 0; i <= 10; ++i) tick(i);
    uint8_t wire[UL_WIRE_MAX];
    ul_packet p = response(PAYLOAD, PL_FIRE_RESULT, 16);
    size_t len = ul_encode(&p, wire);
    cf_frame f;
    assert(cf_fragment(wire, len, 0x741, (uint16_t)p.request, 0, &f));
    d12_push(&rx, &f, 100);
    tick(100);
    assert(s.tx[PAYLOAD].reader.active);
    tick(600);
    assert(!s.tx[PAYLOAD].reader.active && s.stats[PAYLOAD].timeout == 1);
    tick(12000);
    assert(s.camera.outcome == UNKNOWN && s.stats[PAYLOAD].missed == 1);
    assert(!d12_camera(&s, &n, 12001)); /* retained event */

    reset(0);
    connect(PAYLOAD);
    assert(d12_stop(&s, &n, 0));
    assert(tick(11) == ROUTES && s.stop.outcome == UNKNOWN && s.stats[STOP].missed == 1);
    reset(0);
    connect(PAYLOAD);
    assert(d12_stop(&s, &n, 0));
    for (unsigned i = 0; i <= 12; ++i) tick(i);
    answer(STOP, STOP_ACCEPT, 8, 250);
    assert(s.stop.outcome == UNKNOWN && s.stats[STOP].missed == 1);
}

static void paced_replies(void)
{
    /* Two different reply IDs progress together. A delayed EPS mailbox
     * must not occupy the control slot or postpone the STOP worker. */
    reset(0);
    connect(EPS);
    connect(PAYLOAD);
    delay = true;
    assert(tick(0) == EPS);
    assert(d12_stop(&s, &n, 1));
    assert(tick(1) == STOP);
    d12_confirm(&s, &n, STOP, 2, true);
    d12_confirm(&s, &n, EPS, 3, true);
    delay = false;
    for (unsigned i = 3; i < 30; ++i) tick(i);
    ul_packet a = response(EPS, EPS_REPORT, 96), b = response(STOP, STOP_ACCEPT, 8);
    uint8_t health[UL_WIRE_MAX], accept[UL_WIRE_MAX];
    size_t ha = ul_encode(&a, health), sb = ul_encode(&b, accept);
    assert(ha == 118 && sb == 30);
    for (unsigned i = 0; i < 30; ++i) {
        cf_frame f;
        uint32_t at = 30 + 2 * i;
        assert(cf_fragment(health, ha, EPS_RX, (uint16_t)a.request, i, &f));
        d12_push(&rx, &f, at);
        if (cf_fragment(accept, sb, STOP_RX, (uint16_t)b.request, i, &f)) d12_push(&rx, &f, at);
        tick(at);
    }
    assert(s.stop.accepted == 44 && s.stop.first_tx == 2 && s.peer[EPS].latest.stamp == 88);
    assert(s.stats[EPS].complete == 1 && s.stats[STOP].received == 8);
    ea_inhibit(&n, EA_BUS);
    tick(89);
    assert(s.stop.outcome == UNKNOWN && !s.origin);

    reset(0);
    connect(PAYLOAD);
    assert(d12_camera(&s, &n, 0));
    assert(!d12_camera_recorded(&s, s.camera.request));
    for (unsigned i = 0; i <= 10; ++i) tick(i);
    answer(PAYLOAD, PL_FIRE_RESULT, 16, 11);
    assert(!d12_camera(&s, &n, 12) && !d12_camera_recorded(&s, s.camera.request + 1));
    assert(d12_camera_recorded(&s, s.camera.request) && d12_camera(&s, &n, 13));
    assert(tick(13) == PAYLOAD);
    assert(d12_stop(&s, &n, 14) && tick(14) == STOP);
    assert(s.camera.outcome == UNKNOWN && s.tx[PAYLOAD].phase == FREE);
}

static void capacity(void)
{
    reset(0);
    connect(PAYLOAD);
    const cf_frame ordinary = {.id = 0x720}, control = {.id = 0x691};
    for (unsigned batch = 0; batch < 10; ++batch) {
        for (unsigned i = 0; i < 48; ++i) d12_push(&rx, &ordinary, batch);
        assert(d12_drain(&s, &n, &rx, batch));
    }
    assert(n.received == 480 && s.routine.peak == 186 && s.burst.peak == 75);
    assert(s.routine.excess == 295 && s.burst.excess == 406);
    assert(!d12_camera(&s, &n, 10) && d12_stop(&s, &n, 10));
    assert(tick(10) == STOP); /* no load throttle on STOP */
    for (unsigned i = 0; i < 48; ++i) d12_push(&rx, &ordinary, 11);
    for (unsigned i = 0; i < 16; ++i) d12_push(&rx, &control, 11);
    assert(!rx.fault && rx.control.high_water == 16 && rx.routine.high_water == 48);
    d12_push(&rx, &control, 11);
    d12_push(&rx, &ordinary, 11);
    assert(!d12_drain(&s, &n, &rx, 11));
    assert(s.stats[STOP].dropped == 1 && s.stats[OTHER].dropped == 1);
    assert(!s.origin && s.stop.outcome == UNKNOWN && !s.peer[PAYLOAD].session);

    reset(0);
    connect(PAYLOAD);
    assert(d12_camera(&s, &n, 0));
    tick(0);
    ea_inhibit(&n, EA_BUS);
    assert(tick(1) == ROUTES && !s.origin && s.camera.outcome == UNKNOWN);
    assert(!s.peer[PAYLOAD].session && !s.tx[PAYLOAD].reader.active);

    reset(0);
    assert(d12_probe(&s, &n, 1, 0));
    for (unsigned i = 0; i < 185; ++i) {
        d12_push(&rx, &ordinary, i);
        tick(i);
    }
    assert(tick(750) == ROUTES && tick(800) == ROUTES && s.stats[DISCOVERY].skipped == 1);
    assert(tick(1184) == ROUTES && !s.routine.count && !s.burst.count);
    d12_bus_error(&s, 1184);
    assert(s.stats[OTHER].errors == 1 && s.routine.count == 1 && s.burst.count == 1);
    assert(d12_probe(&s, &n, 2, 1185) && tick(1750) == DISCOVERY);
}

int main(void)
{
    discovery();
    schedule();
    correlation();
    overlap();
    paced_replies();
    capacity();
    puts("PASS D12 sessions, idle discovery, 79-frame schedule, STOP under camera load, expiry and overload");
}
