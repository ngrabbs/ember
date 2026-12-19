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
    if (r == EPS) s.eps.identified = true;
    if (r == RADIO) s.radio.identified = true;
    s.peer[r].fresh = true; /* fixture starts after a successful status exchange */
    if (r == PAYLOAD) {
        d12_payload_ready(&s, &n, true);
        s.payload.identified = true;
        s.payload.body[0] = D07_LAYOUT;
        s.payload.body[1] = 4;
        s.payload.body[2] = D07_IDLE;
        ul_p32(s.payload.body + 4, s.peer[r].inventory.boot);
        ul_p32(s.payload.body + 12, D07_SIMULATED | D07_STOP_CAPABLE | D07_WORKER | D07_STORAGE);
        s.peer[r].latest.stamp = s.slot - 750;
    }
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
        else assert(!p.size && (p.type == UL_HELLO || p.type == UL_FIRMWARE_INFO ||
                                p.type == PL_STATUS || p.type == PL_FIRE_CHECK));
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
    if (type == UL_FIRMWARE_INFO_ACK) {
        p.payload[0] = 1;
        ul_p32(p.payload + 24, t->boot);
    }
    if (type == RADIO_REPORT) {
        d09_report report = {.checks = D09_READY, .enable = 0xff, .cnf = {0, 0xf0, 0x86}};
        d09_encode(p.payload, &report);
    }
    if (type == EPS_REPORT) {
        p.payload[0] = D08_VERSION;
        p.payload[1] = D08_REV_B;
        p.payload[2] = D08_VALID << 2;
        ul_p16(p.payload + 18, (uint16_t)p.request);
    }
    if (type == STOP_ACCEPT || type == STOP_SAVED) {
        p.payload[0] = 1;
        p.payload[1] = D07_SIM_REPLY | (type == STOP_ACCEPT ? D07_CLOSED : 15);
        ul_p32(p.payload + 4, t->boot);
    }
    if (type == PL_STATUS_ACK) {
        p.payload[0] = D07_LAYOUT;
        p.payload[1] = 4;
        p.payload[2] = D07_IDLE;
        ul_p32(p.payload + 4, t->boot);
        ul_p32(p.payload + 8, p.request * 1000);
        ul_p32(p.payload + 12, D07_SIMULATED | D07_STOP_CAPABLE | D07_WORKER | D07_STORAGE);
    }
    if (type == PL_FIRE_RESULT) {
        p.payload[0] = 1;
        p.payload[1] = 0;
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
    assert(tick(2000) == EPS && s.tx[EPS].type == UL_FIRMWARE_INFO);
    for (unsigned i = 2001; i <= 2010; ++i) tick(i);
    ul_packet identity = response(EPS, UL_FIRMWARE_INFO_ACK, FI_SIZE);
    identity.payload[3] = 2;
    feed(EPS, &identity, 2012, 0);
    identity.payload[3] = 0;
    ul_p32(identity.payload + 24, 43);
    feed(EPS, &identity, 2013, 0);
    assert(!s.eps.identified && !s.peer[EPS].fresh);
    answer(EPS, UL_FIRMWARE_INFO_ACK, FI_SIZE, 2050);
    assert(s.eps.identified && !s.peer[EPS].fresh && !s.peer[EPS].latest.request);
    assert(!d12_probe(&s, &n, 2, 2750) && d12_probe(&s, &n, 1, 2751));
    assert(tick(2751) == DISCOVERY && n.pending);
    assert(dr_respond(&last, 1, 43, &f));
    d12_push(&rx, &f, 2752);
    tick(2752);
    assert(s.peer[EPS].inventory.boot == 43 && !s.peer[EPS].session && !s.eps.identified);
    assert(tick(3000) == EPS && s.tx[EPS].type == UL_HELLO);
    for (unsigned i = 3001; i <= 3010; ++i) tick(i);
    assert(s.tx[EPS].phase == WAIT_REPLY);
    /* A lost ACK also suspends the read-only target until a fresh probe. */
    assert(tick(3250) == ROUTES && s.peer[EPS].needs_probe);
    assert(tick(4000) == ROUTES && !s.peer[EPS].session);
    assert(d12_probe(&s, &n, 1, 4751) && tick(4751) == DISCOVERY);
    assert(dr_respond(&last, 1, 43, &f));
    d12_push(&rx, &f, 4752);
    tick(4752);
    for (unsigned i = 5000; i <= 5010; ++i) tick(i);
    assert(s.tx[EPS].type == UL_HELLO && s.tx[EPS].phase == WAIT_REPLY);
    answer(EPS, UL_HELLO_ACK, 0, 5011);
    assert(s.peer[EPS].session && !s.eps.identified && !s.peer[EPS].fresh);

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

static uint32_t clock_time, reads_left;
static uint32_t crossing(void)
{
    if (reads_left) {
        reads_left--;
        return clock_time - 1;
    }
    return clock_time;
}

static void clock_boundary(uint32_t deadline, unsigned before)
{
    clock_time = deadline;
    reads_left = before;
    s.clock_ms = crossing;
}

static void live_deadlines(void)
{
    /* A frame can arrive after the worker sampled its clock. The last
     * validation can also cross a deadline while decoding the envelope. */
    for (unsigned scenario = 0; scenario < 3; ++scenario) {
        uint32_t start = UINT32_MAX - 99;
        reset(start);
        connect(EPS);
        for (unsigned i = 0; i <= 12; ++i) tick(start + i);
        ul_packet p = response(EPS, EPS_REPORT, 96);
        uint8_t wire[UL_WIRE_MAX];
        size_t len = ul_encode(&p, wire);
        cf_frame f;
        for (unsigned i = 0; cf_fragment(wire, len, EPS_RX, (uint16_t)p.request, i, &f); ++i) {
            uint32_t arrival = start + 191 + i * 2;
            if (i == 29 && scenario == 1) ++arrival;
            d12_push(&rx, &f, arrival);
            if (i < 29) tick(arrival);
        }
        if (scenario == 2) clock_boundary(start + 250, 1);
        assert(d12_drain(&s, &n, &rx, start + 249));
        assert(s.stats[EPS].complete == (scenario == 0));
        assert(s.stats[EPS].missed == (scenario != 0));
        assert(s.peer[EPS].latest.stamp == (scenario == 0 ? start + 249 : 0));
    }

    for (unsigned reads = 1; reads <= 2; ++reads) {
        reset(0);
        assert(d12_probe(&s, &n, 1, 0));
        clock_boundary(800, reads);
        assert(tick(799) == ROUTES && !n.pending && !n.nonce);
    }

    reset(0);
    connect(PAYLOAD);
    assert(d12_stop(&s, &n, 0));
    clock_boundary(11, 1);
    assert(tick(10) == ROUTES && s.stop.outcome == UNKNOWN);
    reset(0);
    connect(PAYLOAD);
    assert(d12_camera(&s, &n, 0));
    for (unsigned i = 0; i <= 10; ++i) tick(i);
    clock_boundary(CAMERA_MS, 10);
    answer(PAYLOAD, PL_FIRE_RESULT, 16, CAMERA_MS - 1);
    assert(s.camera.outcome == UNKNOWN && s.stats[PAYLOAD].missed == 1);
}

static void rediscovery(void)
{
    /* The reply may arrive during STOP transmission, before acceptance,
     * after acceptance, or while draining a fully issued camera job. */
    for (unsigned scenario = 0; scenario < 6; ++scenario) {
        reset(0);
        connect(PAYLOAD);
        for (unsigned i = 500; i <= 510; ++i) tick(i);
        answer(PAYLOAD, PL_STATUS_ACK, PL_REPORT_SIZE, 520);
        assert(d12_probe(&s, &n, 4, 600) && tick(750) == DISCOVERY);
        cf_frame f;
        uint32_t boot = s.peer[PAYLOAD].inventory.boot;
        assert(dr_respond(&last, 4, boot + (scenario == 5), &f));
        if (scenario == 1) assert(d12_camera(&s, &n, 751));
        if (scenario >= 2) assert(d12_stop(&s, &n, 751));
        unsigned at = scenario == 2 ? 754 : 780;
        for (unsigned i = 751; i < at; ++i) tick(i);
        if (scenario >= 4) answer(STOP, STOP_ACCEPT, 8, 779);
        d12_push(&rx, &f, at);
        tick(at);
        if (scenario == 5) {
            assert(!s.peer[PAYLOAD].session && !s.peer[PAYLOAD].fresh);
            assert(s.stop.outcome == UNKNOWN && s.tx[STOP].phase == FREE);
            assert(!s.peer[PAYLOAD].latest.request && s.stopping);
            continue;
        }
        assert(s.peer[PAYLOAD].session && s.peer[PAYLOAD].latest.stamp == 520);
        assert(s.peer[PAYLOAD].inventory.last_seen == at);
        if (scenario == 1) {
            answer(PAYLOAD, PL_FIRE_RESULT, 16, 790);
            assert(s.camera.outcome == REPORTED);
        } else if (scenario >= 2) {
            for (unsigned i = at + 1; i < 790; ++i) tick(i);
            if (scenario < 4) answer(STOP, STOP_ACCEPT, 8, 790);
            assert(s.stop.outcome == ACCEPTED);
            answer(STOP, STOP_SAVED, 8, 810);
            assert(s.stop.outcome == REPORTED);
        }
    }
}

static void session_loss(void)
{
    reset(0);
    connect(PAYLOAD);
    for (unsigned i = 500; i <= 510; ++i) tick(i);
    ul_packet stale = response(PAYLOAD, UL_ERROR, 1);
    stale.payload[0] = UL_ERR_REQUEST;
    ++stale.sender;
    feed(PAYLOAD, &stale, 520, 0);
    answer(PAYLOAD, PL_STATUS_ACK, PL_REPORT_SIZE, 530);
    assert(s.peer[PAYLOAD].fresh); /* stray reply followed by the expected boot */
    for (unsigned i = 1500; i <= 1510; ++i) tick(i);
    stale.request = s.tx[PAYLOAD].request;
    feed(PAYLOAD, &stale, 1540, 0);
    feed(PAYLOAD, &stale, 1550, 0);
    assert(s.peer[PAYLOAD].session && s.tx[PAYLOAD].boot_conflict);
    tick(1750);
    assert(!s.peer[PAYLOAD].fresh && !s.peer[PAYLOAD].session);
    assert(s.peer[PAYLOAD].latest.stamp == 530 && s.peer[PAYLOAD].inventory.boot != stale.sender);
    assert(!d12_camera(&s, &n, 1750) && !d12_stop(&s, &n, 1750));
    assert(tick(2500) == ROUTES);
    assert(d12_probe(&s, &n, 4, 2600) && tick(2750) == DISCOVERY);
    cf_frame f;
    assert(dr_respond(&last, 4, stale.sender, &f));
    d12_push(&rx, &f, 2751);
    tick(2751);
    assert(!s.peer[PAYLOAD].session && !s.peer[PAYLOAD].latest.request);
    for (unsigned i = 3500; i <= 3510; ++i) tick(i);
    assert(s.tx[PAYLOAD].type == UL_HELLO);
    answer(PAYLOAD, UL_HELLO_ACK, 0, 3520);
    assert(s.peer[PAYLOAD].session && !d12_camera(&s, &n, 3521));
    for (unsigned i = 4500; i <= 4510; ++i) tick(i);
    assert(s.tx[PAYLOAD].type == UL_FIRMWARE_INFO);
    answer(PAYLOAD, UL_FIRMWARE_INFO_ACK, FI_SIZE, 4520);
    for (unsigned i = 5500; i <= 5510; ++i) tick(i);
    ul_packet retired = response(PAYLOAD, PL_STATUS_ACK, PL_REPORT_SIZE);
    ul_p32(retired.payload + 4, --retired.sender);
    feed(PAYLOAD, &retired, 5515, 0);
    assert(s.tx[PAYLOAD].boot_conflict);
    feed(PAYLOAD, &stale, 5516, 0);
    assert(!s.peer[PAYLOAD].fresh);
    answer(PAYLOAD, PL_STATUS_ACK, PL_REPORT_SIZE, 5520);
    assert(d12_camera(&s, &n, 5521) && s.camera.boot == stale.sender);

    reset(0);
    connect(PAYLOAD);
    connect(RADIO);
    for (unsigned i = 0; i <= 3750; ++i) {
        tick(i);
        if (i % 1000 == 300) answer(RADIO, RADIO_REPORT, 32, i);
        if (i == 750) assert(!d12_camera(&s, &n, i));
    }
    assert(s.stats[PAYLOAD].timeout == 3 && !s.peer[PAYLOAD].session);
    assert(s.peer[PAYLOAD].inventory.state == DR_ONLINE && s.peer[PAYLOAD].needs_probe);
    assert(s.peer[RADIO].fresh && s.stats[RADIO].complete == 4);
    assert(d12_probe(&s, &n, 4, 3750) && tick(3750) == DISCOVERY);
    assert(dr_respond(&last, 4, s.peer[PAYLOAD].inventory.boot, &f));
    d12_push(&rx, &f, 3751);
    tick(3751);
    assert(!s.peer[PAYLOAD].needs_probe && !s.peer[PAYLOAD].session);
    for (unsigned i = 3752; i <= 4510; ++i) tick(i);
    assert(s.tx[PAYLOAD].type == UL_HELLO);
    answer(PAYLOAD, UL_HELLO_ACK, 0, 4520);
    assert(s.peer[PAYLOAD].session && !s.peer[PAYLOAD].fresh);

    reset(0);
    connect(EPS);
    for (unsigned i = 0; i <= 12; ++i) tick(i);
    answer(EPS, EPS_REPORT, 96, 60);
    tick(3059);
    assert(s.peer[EPS].fresh);
    tick(3060);
    assert(!s.peer[EPS].fresh && s.peer[EPS].latest.stamp == 60);
}

static void mailbox_isolation(void)
{
    reset(0);
    connect(EPS);
    connect(RADIO);
    connect(PAYLOAD);
    for (unsigned i = 0; i < 990; ++i) {
        tick(i);
        if (i == 80) answer(EPS, EPS_REPORT, 96, i);
        if (i == 300) answer(RADIO, RADIO_REPORT, 32, i);
        if (i == 550) answer(PAYLOAD, PL_STATUS_ACK, 28, i);
    }
    delay = true;
    assert(d12_camera(&s, &n, 990) && tick(990) == PAYLOAD);
    assert(tick(1000) == EPS); /* an independent entry despite the camera */
    assert(d12_stop(&s, &n, 1001) && tick(1001) == STOP);
    d12_confirm(&s, &n, EPS, 1002, true);
    d12_confirm(&s, &n, STOP, 1002, true);
    delay = false;
    for (unsigned i = 1003; i <= 3500; ++i) {
        tick(i);
        if (i == 1030) answer(STOP, STOP_ACCEPT, 8, i);
        if (i == 1040) assert(s.camera.outcome == UNKNOWN && s.tx[PAYLOAD].phase == FREE);
        if (i % 1000 == 80) answer(EPS, EPS_REPORT, 96, i);
        if (i % 1000 == 300) answer(RADIO, RADIO_REPORT, 32, i);
    }
    assert(s.stats[PAYLOAD].missed == 1 && s.stats[PAYLOAD].sent == 6);
    assert(s.stats[EPS].complete == 4 && !s.stats[EPS].missed);
    assert(s.stats[RADIO].complete == 4 && !s.stats[RADIO].missed);
    assert(s.stop.outcome == ACCEPTED);
}

static void event_time_load(void)
{
    cf_frame f = {.id = 0x740}, control = {.id = STOP_RX};
    uint32_t start = UINT32_MAX - 50;
    reset(start);
    for (unsigned i = 0; i < 74; ++i) {
        d12_push(&rx, &f, start + i);
        tick(start + i);
    }
    d12_push(&rx, &f, start + 99);
    d12_push(&rx, &control, start + 100);
    tick(start + 100); /* STOP dispatched first but charged after older RX */
    assert(s.burst.peak == 75 && s.burst.excess == 2);
    assert(n.last_id == f.id && s.stats[STOP].received == 1);

    reset(0);
    for (unsigned i = 0; i < 186; ++i) {
        unsigned at = i == 185 ? 999 : i * 5;
        d12_push(&rx, &f, at);
        tick(i == 185 ? 1000 : at);
    }
    assert(s.routine.peak == 186 && s.routine.excess == 1 && s.routine.count == 185);

    reset(0);
    connect(EPS);
    delay = true;
    assert(tick(0) == EPS);
    cf_frame stray = {.id = EPS_RX};
    d12_push(&rx, &stray, FRAME_MS);
    assert(d12_drain(&s, &n, &rx, FRAME_MS) && s.tx[EPS].pending_tx);
    d12_confirm(&s, &n, EPS, 250, true);
    assert(s.stats[EPS].sent == 1 && s.stats[EPS].missed == 1);
    assert(s.routine.count == 2 && s.burst.count == 1 && s.tx[EPS].phase == FREE);
}

static ul_packet health_report(void)
{
    ul_packet pkt = response(EPS, EPS_REPORT, D08_SIZE);
    uint8_t *p = pkt.payload;
    p[3] = SRC_HIGH | ALERT_HIGH | BMS_HIGH | PD3_RELEASED | PACK_COMMISSIONED |
           PACK_AWAKE | CHARGER_PEC_OK;
    p[7] = 1;
    ul_p32(p + 8, 7654);
    ul_p32(p + 12, 0xf00d);
    p[22] = p[23] = D08_VALID;
    ul_p16(p + 24, UINT16_MAX);
    ul_p16(p + 30, 7700);
    ul_p16(p + 32, 3840);
    ul_p16(p + 34, 3860);
    ul_p16(p + 36, (uint16_t)-321);
    ul_p16(p + 38, (uint16_t)-51);
    ul_p16(p + 40, 256);
    ul_p32(p + 44, 0x80000200);
    ul_p32(p + 48, 0x01020304);
    ul_p32(p + 52, 0x08070605);
    ul_p16(p + 56, 42);
    ul_p16(p + 78, 20000);
    ul_p16(p + 84, (uint16_t)-1000);
    ul_p16(p + 86, 1000);
    ul_p16(p + 92, 0x0302);
    ul_p16(p + 94, 1);
    return pkt;
}

static void eps_integration(void)
{
    /* A failed identity exchange cannot fall through to a health poll. */
    reset(0);
    connect(EPS);
    s.eps.identified = s.peer[EPS].fresh = false;
    for (unsigned i = 0; i <= 10; ++i) tick(i);
    assert(s.tx[EPS].type == UL_FIRMWARE_INFO);
    tick(250);
    assert(!s.peer[EPS].session && s.peer[EPS].needs_probe && tick(1000) == ROUTES);

    reset(0);
    connect(EPS);
    for (unsigned i = 0; i <= 12; ++i) tick(i);
    ul_packet good = health_report();
    const unsigned invalid[] = {0, 1, 2, 7, 22, 23};
    for (unsigned i = 0; i < sizeof(invalid) / sizeof(*invalid); ++i) {
        ul_packet bad = good;
        bad.payload[invalid[i]] = 0xff;
        feed(EPS, &bad, 20 + i, 0);
        assert(!s.eps.received && !s.peer[EPS].latest.request);
    }
    ul_p16(good.payload + 18, UINT16_MAX);
    feed(EPS, &good, 80, 0);
    d08_health *h = &s.eps;
    assert(h->received && !h->health_age_ms && h->controller.age_ms == 80);
    assert(h->controller.quality == D08_VALID && h->reset == 0xf00d && h->uptime == 7654);
    assert(h->pack.age_ms == 80 && h->charger.age_ms == 80 && h->pack.quality == D08_VALID);
    assert(h->gauge.net_ma == -321 && h->gauge.ts_dC[0] == -51 && h->gauge.ts_dC[1] == 256);
    assert(h->gauge.safety == 0x80000200 && h->gauge.permanent == 0x01020304 &&
           h->gauge.operation == 0x08070605 && h->discharge_allowed);
    d08_readings v;
    assert(d08_convert(h, &v) && v.iin_ua == 44424 && v.ibat_ua == -44424 && v.vbat_mv == 7696);

    for (unsigned i = 1000; i <= 1012; ++i) tick(i);
    good.request = s.tx[EPS].request;
    feed(EPS, &good, 1040, 0); /* replay with new transaction ID */
    assert(h->health_age_ms == 932 && s.peer[EPS].latest.stamp == 80);
    ul_p16(good.payload + 18, 0); /* wrap in EPS report sequence */
    feed(EPS, &good, 1080, 0);
    assert(s.peer[EPS].latest.stamp == 1080 && !h->health_age_ms);
    assert(h->pack.age_ms == 1080 && h->charger.age_ms == 1080 && h->charger.read_age_ms == 80);

    /* Keep replying with the same two measurements and a fresh controller. */
    for (unsigned sec = 2; sec <= 6; ++sec) {
        unsigned at = sec * 1000;
        tick(at - 1);
        if (sec == 3) assert(h->pack.age_ms == 2999 && h->pack.quality == D08_VALID);
        for (unsigned i = at; i <= at + 12; ++i) tick(i);
        if (sec == 3) assert(h->pack.quality == D08_STALE);
        good.request = s.tx[EPS].request;
        ul_p16(good.payload + 18, sec - 1);
        feed(EPS, &good, at + 80, 0);
        assert(s.peer[EPS].fresh && h->controller.quality == D08_VALID);
        assert(h->charger.age_ms == at + 80 && h->charger.quality == D08_VALID);
    }
    tick(6499);
    assert(h->pack.quality == D08_STALE && d08_convert(h, &v));
    tick(6500);
    assert(h->charger.quality == D08_STALE && !d08_convert(h, &v));
    assert(s.peer[EPS].fresh && h->health_age_ms == 420);
    d12_fault(&s);
    assert(!h->received && !h->identified && !s.peer[EPS].fresh);
}

static void eps_degraded(void)
{
    reset(0);
    connect(EPS);
    ul_packet pkt = health_report();
    d08_health *h = &s.eps;
    uint8_t *p = pkt.payload;
    d08_readings v;
    uint32_t start = UINT32_MAX - 50;
    ul_p16(p + 26, 2919);
    ul_p16(p + 58, 6419);
    d08_accept(h, p, start, start + 80);
    assert(h->pack.age_ms == 2999 && h->pack.quality == D08_VALID);
    assert(h->charger.age_ms == 6499 && d08_convert(h, &v));
    d08_age(h, start + 81);
    assert(h->pack.quality == D08_STALE && h->charger.quality == D08_STALE);
    ul_p16(p + 26, 0);
    ul_p16(p + 58, 0);
    ul_p16(p + 24, 0);
    ul_p16(p + 56, 41); /* old conversion */
    d08_accept(h, p, start + 1000, start + 1080);
    assert(h->pack.quality == D08_VALID && h->pack.sequence == 0);
    assert(h->charger.quality == D08_UNQUALIFIED && h->charger.sequence == 42);

    for (unsigned test = 0; test < 12; ++test) {
        *h = (d08_health){.identified = true};
        pkt = health_report();
        switch (test) {
        case 0: p[3] &= ~CHARGER_PEC_OK; break;
        case 1: ul_p16(p + 92, 0x0303); break;
        case 2: ul_p16(p + 92, 0x0202); break;
        case 3: ul_p16(p + 94, 0); break;
        case 4: ul_p16(p + 58, UINT16_MAX); break;
        case 5: p[23] = D08_UNAVAILABLE; break;
        case 6: p[3] &= ~BMS_HIGH; break;
        case 7: p[3] &= ~PACK_AWAKE; break;
        case 8: p[3] &= ~PACK_COMMISSIONED; break;
        case 9: p[22] = D08_READ_ERROR; break;
        case 10: ul_p16(p + 28, 1); break; /* read older than measurement */
        case 11: p[3] &= ~(SRC_HIGH | ALERT_HIGH); p[3] |= PB15_ON; break;
        }
        d08_accept(h, p, 100, 160);
        assert(h->controller.quality == D08_VALID);
        assert(d08_convert(h, &v) == (test >= 6));
        assert((h->pack.quality == D08_VALID) == (test < 6 || test == 11));
        if (test == 0) assert(h->charger.quality == D08_READ_ERROR);
        if (test == 5) assert(h->charger.quality == D08_UNAVAILABLE);
        if (test == 11) assert((h->flags & (SRC_HIGH | ALERT_HIGH | PB15_ON)) == PB15_ON);
    }
    p[7] = 0; /* inconsistent discharge status with unchanged gauge sequence */
    d08_accept(h, p, 100, 160);
    assert(h->pack.quality == D08_UNQUALIFIED && h->charger.quality == D08_VALID);
    d08_age(h, 3159);
    assert(h->health_age_ms == 2999 && d08_convert(h, &v));
    d08_age(h, 3160);
    assert(h->health_age_ms == 3000 && !d08_convert(h, &v) && h->charger.quality == D08_VALID);
    d08_age(h, UINT32_MAX);
    d08_age(h, 200);
    assert(h->pack.age_ms == UINT32_MAX && h->charger.quality == D08_STALE);
}

static void eps_interface(void)
{
    reset(0);
    connect(EPS);
    ul_packet packet = health_report();
    uint8_t *p = packet.payload;
    d08_health *h = &s.eps;
    d08_readings v;
    for (unsigned sec = 0; sec <= 8; ++sec) {
        unsigned at = sec * 1000;
        for (unsigned i = at; i <= at + 12; ++i) tick(i);
        packet.sender = s.tx[EPS].boot;
        packet.request = s.tx[EPS].request;
        ul_p16(p + 18, sec);
        ul_p16(p + 24, sec == 6 ? 5 : sec);
        ul_p16(p + 56, sec / 5);
        if (sec == 1) p[3] &= ~PD3_RELEASED;
        if (sec == 3 || sec == 7) p[3] &= ~BMS_HIGH;
        if (sec == 4 || sec == 8) p[3] |= BMS_HIGH;
        if (sec == 6) p[3] |= PD3_RELEASED; /* old U7 sample */
        feed(EPS, &packet, at + 80, 0);
        assert(d08_live(h) && h->controller.quality == D08_VALID && d08_convert(h, &v));
        assert(h->pack.quality == (sec == 0 || sec == 8 ? D08_VALID : D08_UNQUALIFIED));
        assert(!(h->flags & PB15_ON) && !h->pack_conflicts);
    }
}

static void eps_immutable(void)
{
    /* Mutate every immutable byte in isolation, including the status words. */
    for (unsigned i = 7; i <= 91; ++i) {
        if (i != 7 && (i < 30 || (i > 55 && i < 78))) continue;
        bool pack = i < 56;
        d08_health h = {.identified = true};
        ul_packet pkt = health_report();
        uint8_t *p = pkt.payload;
        d08_accept(&h, p, 0, 80);
        p[i] ^= 1;
        d08_accept(&h, p, 1000, 1080);
        assert(h.pack_conflicts == pack && h.adc_conflicts == !pack);
        assert(h.pack.quality == (pack ? D08_UNQUALIFIED : D08_VALID));
        assert(h.charger.quality == (pack ? D08_VALID : D08_UNQUALIFIED));
        assert(h.pack.age_ms == 1080 && h.charger.age_ms == 1080);
        assert(h.gauge.safety == 0x80000200 && h.gauge.permanent == 0x01020304);
        assert(h.gauge.pack_mv == 7700 && (int16_t)h.raw.ibat == -1000);
        if (pack) {
            assert(h.pack_conflict_seq == UINT16_MAX);
            assert(h.conflicting_gauge.battery == ul_u16(p + 42));
            assert(h.conflicting_gauge.safety == ul_u32(p + 44));
            assert(h.conflicting_gauge.permanent == ul_u32(p + 48));
            assert(h.conflicting_gauge.operation == ul_u32(p + 52));
        } else assert(h.adc_conflict_seq == 42);
        p[i] ^= 1;
        d08_accept(&h, p, 2000, 2080);
        assert((pack ? h.pack.quality : h.charger.quality) == D08_UNQUALIFIED);
        ul_p16(p + 24, 0);
        ul_p16(p + 56, 43);
        d08_accept(&h, p, 3000, 3080);
        assert(h.pack.quality == D08_VALID && h.charger.quality == D08_VALID);
        assert(h.pack_conflicts == pack && h.adc_conflicts == !pack);
    }
}

static void eps_status_age(void)
{
    d08_health h = {.identified = true};
    ul_packet pkt = health_report();
    uint8_t *p = pkt.payload;
    d08_readings v;
    d08_accept(&h, p, 0, 80);
    ul_p16(p + 58, 150);
    ul_p16(p + 60, 20);
    ul_p16(p + 70, 0x8000);
    d08_accept(&h, p, 1000, 1080);
    assert(h.status_valid && h.raw.limit_alerts == 0x8000 && !h.adc_conflicts);
    assert(h.charger.read_age_ms == 100 && h.charger.age_ms == 1080 && d08_convert(&h, &v));
    ul_p16(p + 56, 41);
    ul_p16(p + 70, 0x1234);
    p[3] &= ~CHARGER_PEC_OK;
    d08_accept(&h, p, 2000, 2080);
    assert(!h.status_valid && !d08_convert(&h, &v) && h.charger.sequence == 42);
    assert(h.charger.read_age_ms == 1100 && h.raw.limit_alerts == 0x8000 && h.charger_pec);
    ul_p16(p + 56, 43);
    d08_accept(&h, p, 3000, 3080);
    assert(!h.charger_pec && !h.status_valid && h.charger.quality == D08_READ_ERROR);
    p[3] |= CHARGER_PEC_OK;
    ul_p16(p + 56, 44);
    ul_p16(p + 58, 6420);
    d08_accept(&h, p, 4000, 4080);
    assert(h.charger.quality == D08_STALE && h.charger.read_age_ms == 100);
    assert(h.status_valid && h.raw.limit_alerts == 0x1234 && !d08_convert(&h, &v));
    d08_age(&h, 10480);
    assert(!h.status_valid && h.charger.read_age_ms == CHARGER_STALE_MS);
    ul_p16(p + 56, 45);
    ul_p16(p + 58, 0);
    d08_accept(&h, p, 11000, 11080);
    assert(!h.status_valid && h.charger.quality == D08_UNQUALIFIED);
}

static void eps_reconnect(void)
{
    for (unsigned step = 32767; step <= 32769; ++step) {
        reset(0);
        connect(EPS);
        d08_health *h = &s.eps;
        for (unsigned i = 0; i <= 12; ++i) tick(i);
        ul_packet old = health_report(), pkt = old;
        feed(EPS, &old, 80, 0);
        uint8_t *p = pkt.payload;
        uint16_t ctrl = h->controller.sequence + step;
        uint16_t pack = h->pack.sequence + step;
        uint16_t adc = h->charger.sequence + step;
        ul_p16(p + 18, ctrl);
        ul_p16(p + 24, pack);
        ul_p16(p + 56, adc);
        assert(d08_new_report(h, p) == (step == 32767));
        d08_health copy = *h;
        d08_accept(&copy, p, 1000, 1080);
        assert((copy.pack.quality == D08_VALID) == (step == 32767));
        assert((copy.charger.quality == D08_VALID) == (step == 32767));
        d08_readings v;
        for (unsigned sec = 1; sec <= 3; ++sec) {
            for (unsigned i = 0; i <= 12; ++i) tick(1000 * sec + i);
            tick(1000 * sec + 250);
            assert(!s.peer[EPS].fresh && !d08_convert(h, &v));
        }
        assert(!h->identified && s.peer[EPS].needs_probe);
        unsigned base = step * 1000;
        tick(base - 500);
        assert(d12_probe(&s, &n, 1, base - 300) && tick(base - 250) == DISCOVERY);
        cf_frame ack;
        assert(dr_respond(&last, 1, old.sender, &ack));
        d12_push(&rx, &ack, base - 249);
        tick(base - 249);
        for (unsigned i = 0; i <= 10; ++i) tick(base + i);
        answer(EPS, UL_HELLO_ACK, 0, base + 60);
        for (unsigned i = 0; i <= 10; ++i) tick(base + 1000 + i);
        answer(EPS, UL_FIRMWARE_INFO_ACK, FI_SIZE, base + 1060);
        assert(h->identified && h->rebaseline && !d08_live(h));
        for (unsigned sec = 2; sec <= 4; ++sec) {
            unsigned at = base + sec * 1000;
            for (unsigned i = 0; i <= 12; ++i) tick(at + i);
            if (sec == 2) {
                feed(EPS, &old, at + 40, 0); /* retired request */
                assert(h->rebaseline && !s.peer[EPS].fresh);
            }
            pkt.request = s.tx[EPS].request;
            if (sec == 3) {
                feed(EPS, &pkt, at + 40, 0); /* controller has not advanced */
                assert(!d08_live(h) && !s.peer[EPS].fresh);
                ul_p16(p + 24, pack + 1);
            }
            if (sec == 4) ul_p16(p + 56, adc + 1);
            ul_p16(p + 18, ctrl + sec - 2);
            feed(EPS, &pkt, at + 80, 0);
            assert(!h->rebaseline && s.peer[EPS].fresh == (sec >= 3));
            assert(s.peer[EPS].latest.request == (sec == 2 ? old.request : pkt.request));
            assert((h->pack.quality == D08_VALID) == (sec >= 3));
            assert(d08_convert(h, &v) == (sec == 4));
        }
    }
}

/* Exercise both production codecs and state machines on one virtual bus. */
#define D09_REVISION 1
#define D09_PRIMARY_B 0
#define FW_MAJOR 0
#define FW_MINOR 41
#define FW_PATCH 0
#define FW_DIRTY 1
#define FW_GIT "00112233445566778899aabbccddeeff00112233"
#include "../../transceiver/d09_peer.h"

static void radio_hello_loss(void)
{
    /* Lose each ACK fragment in turn after the Pico has sent it, then
     * exercise explicit rejection and a failed local CAN submission. */
    enum { ACK_FRAMES = 6, REJECT = ACK_FRAMES, TX_FAIL };
    for (unsigned failure = 0; failure <= TX_FAIL; ++failure) {
        reset(0);
        d09_peer peer = {.boot = 42, .report = {.checks = D09_READY, .enable = 0xff,
                                                .cnf = {0, 0xf0, 0x86}}};
        assert(d12_probe(&s, &n, 2, 0));
        for (unsigned at = 0; at < 5350; ++at) {
            if (at == 1250 && failure == REJECT) peer.allow_hello = false;
            if (at == 2750) assert(d12_probe(&s, &n, 2, at));
            delay = at == 1250 && failure == TX_FAIL;
            d12_route r = tick(at);
            if (delay) {
                assert(r == RADIO);
                d12_confirm(&s, &n, RADIO, at, false);
            } else if (r != ROUTES) {
                assert(r == RADIO || r == DISCOVERY);
                d09_receive(&peer, &last, at);
            }
            cf_frame f;
            if (d09_next(&peer, at, &f)) {
                bool lose = at < 1500 && f.id == CF_COMMS_ID &&
                            failure < ACK_FRAMES && f.data[3] == failure;
                if (!lose) d12_push(&rx, &f, at + 1);
                d09_sent(&peer, at, true);
            }
            if (at >= 1500 && at < 2750) {
                assert(r == ROUTES && s.peer[RADIO].needs_probe);
                assert(!s.peer[RADIO].session && !s.radio.identified && !s.peer[RADIO].fresh);
            }
            if (at < 5250) assert(peer.phase != D09_LIVE);
        }
        assert(s.stats[RADIO].timeout == (failure < ACK_FRAMES));
        assert(s.stats[RADIO].rejected == (failure == REJECT));
        assert(s.peer[RADIO].fresh && s.radio.identified && peer.phase == D09_LIVE);
    }
}

static void radio_link(void)
{
    reset(0);
    d09_peer peer = {.boot = 42, .report = {.checks = D09_READY, .enable = 0xff,
                       .cnf = {0, 0xf0, 0x86}, .decoded = 7, .windows = 99}};
    assert(d12_probe(&s, &n, 2, 0));
    uint32_t prior = 0;
    unsigned frames = 0;
    for (unsigned at = 0; at < 4500; ++at) {
        d12_route route = tick(at);
        if (route != ROUTES) {
            assert(route == DISCOVERY || route == RADIO);
            d09_receive(&peer, &last, at);
        }
        cf_frame f;
        if (d09_next(&peer, at, &f)) {
            if (f.id == CF_COMMS_ID) {
                assert(at - prior >= 2);
                prior = at;
                frames++;
            } else assert(f.id == 0x702);
            d12_push(&rx, &f, at + 1);
            d09_sent(&peer, at, true);
            if (peer.phase == D09_LIVE) {
                peer.report.mode = D09_RX;
                peer.report.enable = 0xfd;
            }
        }
        if (at == 1300) assert(s.peer[RADIO].session && !s.radio.identified);
        if (at == 2300) assert(s.radio.identified && !s.peer[RADIO].fresh && !s.eps.identified);
        if (at == 3300) assert(s.peer[RADIO].fresh && s.radio.body[2] == D09_MUTED);
    }
    assert(frames == 6 + 14 + 2 * 14 && s.stats[RADIO].complete == 4);
    assert(ul_u32(s.radio.identity + 24) == 42 && s.radio.body[2] == D09_RX);
    assert(s.radio.body[4] == 0xfd && ul_u32(s.radio.body + 12) == 7);
    assert(ul_u16(s.radio.body + 30) == 99 && s.peer[RADIO].fresh);
    for (unsigned i = 5250; i <= 5262; ++i) tick(i);
    ul_packet pkt = response(RADIO, RADIO_REPORT, D09_SIZE);
    const unsigned fields[] = {0, 1, 2, 3, 4, 5, 24, 25, 26, 29};
    for (unsigned i = 0; i < sizeof(fields)/sizeof(*fields); i++) {
        ul_packet bad = pkt;
        bad.payload[fields[i]] ^= 0x80;
        feed(RADIO, &bad, 5270 + i, 0);
        assert(s.tx[RADIO].phase == WAIT_REPLY && s.radio.body[2] == D09_RX);
    }
    pkt.payload[3] &= ~D09_INHIBIT;
    feed(RADIO, &pkt, 5300, 0);
    tick(5500);
    assert(!s.peer[RADIO].fresh && s.peer[RADIO].session);
    for (unsigned i = 6250; i <= 8500; ++i) tick(i);
    assert(s.peer[RADIO].needs_probe && !s.radio.identified && !s.peer[RADIO].session);
    assert(d12_probe(&s, &n, 2, 8600) && tick(8750) == DISCOVERY);
    cf_frame reply;
    assert(dr_respond(&last, 2, 43, &reply));
    d12_push(&rx, &reply, 8751);
    tick(8751);
    assert(!s.peer[RADIO].latest.request && !s.radio.identity[1]);
    for (unsigned i = 9250; i <= 9260; ++i) tick(i);
    answer(RADIO, UL_HELLO_ACK, 0, 9280);
    for (unsigned i = 10250; i <= 10260; ++i) tick(i);
    ul_packet id = response(RADIO, UL_FIRMWARE_INFO_ACK, FI_SIZE);
    ul_p32(id.payload + 24, 42);
    feed(RADIO, &id, 10290, 0);
    tick(10500);
    assert(!s.radio.identified && s.peer[RADIO].needs_probe && !s.peer[RADIO].session);
    assert(!s.eps.received && !s.eps.identified);
}

static void queued_stop_replies(void)
{
    /* Separate ISR arrival time from task validation, also across TIM2 wrap. */
    for (unsigned scenario = 0; scenario < 5; ++scenario) {
        uint32_t start = scenario == 2 ? UINT32_MAX - 35 : 0;
        reset(start);
        connect(PAYLOAD);
        assert(d12_stop(&s, &n, start));
        for (unsigned i = 0; i < 16; ++i) tick(start + i);
        for (unsigned k = 0; k < 2; ++k) {
            bool saved = scenario == 3 ? k == 0 : k != 0;
            ul_packet p = response(STOP, saved ? STOP_SAVED : STOP_ACCEPT, D07_ACK_SIZE);
            uint8_t wire[UL_WIRE_MAX];
            size_t size = ul_encode(&p, wire);
            cf_frame f;
            for (unsigned i = 0; cf_fragment(wire, size, STOP_RX, (uint16_t)p.request, i, &f); ++i) {
                unsigned at = 20 + k * 16 + i * 2;
                d12_push(&rx, &f, start + at);
                if ((scenario == 1 || scenario == 2) && (at < 34 || at >= 38))
                    assert(d12_drain(&s, &n, &rx, start + at));
            }
        }
        assert(d12_drain(&s, &n, &rx, start + (scenario == 4 ? SHORT_MS : 52)));
        assert(!s.stats[STOP].dropped);
        if (scenario == 4) {
            assert(s.stop.outcome == UNKNOWN && !s.stop.accepted);
        } else if (scenario == 3) {
            assert(s.stop.outcome == ACCEPTED && s.stats[STOP].invalid);
            tick(s.stop.accepted + D07_FINAL_MS);
            assert(s.stop.outcome == UNKNOWN);
        } else {
            assert(s.stop.outcome == REPORTED && !s.stats[STOP].invalid);
            assert(s.stop.accepted == start + (scenario ? 38 : 52));
            assert(s.stop.reply.stamp == start + (scenario ? 50 : 52));
        }
    }
    puts("PASS D07 queued and split A5/A6, clock wrap, inverse order and late validation");
}

static void payload_stop(void)
{
    reset(0);
    connect(PAYLOAD);
    assert(!d12_stop(&s, &n, D07_STALE_MS));
    tick(D07_STALE_MS);
    assert(!s.peer[PAYLOAD].fresh);
    reset(0);
    connect(PAYLOAD);
    s.payload.body[0] = 1;
    assert(pl_report_valid(s.payload.body, PL_REPORT_SIZE, 0x2003) && !d12_stop(&s, &n, 1));
    s.payload.body[0] = D07_LAYOUT;
    s.payload.identified = false;
    assert(!d12_stop(&s, &n, 1));
    s.payload.identified = true;
    ul_p32(s.payload.body + 12, D07_SIMULATED);
    assert(!d12_stop(&s, &n, 2));
    for (unsigned i = 500; i < 512; ++i) tick(i);
    for (int i = 0; i < 8; ++i) {
        ul_packet p = response(PAYLOAD, PL_STATUS_ACK, PL_REPORT_SIZE);
        switch (i) {
        case 0: ++p.payload[1]; break;
        case 1: p.payload[2] = 7; break;
        case 2: ++p.payload[7]; break;
        case 3: p.payload[12] = 1; break;
        case 4: p.payload[15] |= D07_CAPTURE; break;
        case 5: p.payload[27] = 1; break;
        case 6: p.payload[14] &= ~1; break;
        case 7: --p.size; break;
        }
        feed(PAYLOAD, &p, 520 + i, 0);
        assert(!s.peer[PAYLOAD].latest.request);
    }
    answer(PAYLOAD, PL_STATUS_ACK, PL_REPORT_SIZE, 531);
    assert(s.peer[PAYLOAD].fresh && s.peer[PAYLOAD].latest.request);
    for (unsigned i = 1500; i < 1512; ++i) tick(i);
    ul_packet frozen = response(PAYLOAD, PL_STATUS_ACK, PL_REPORT_SIZE);
    memcpy(frozen.payload, s.payload.body, PL_REPORT_SIZE);
    feed(PAYLOAD, &frozen, 1520, 0);
    tick(1750);
    assert(!s.peer[PAYLOAD].fresh && !d12_stop(&s, &n, 1751));
    reset(0);
    connect(PAYLOAD);
    n.state = EA_MONITOR;
    assert(!d12_stop(&s, &n, 532));

    for (int scenario = 0; scenario < 6; ++scenario) {
        uint32_t start = UINT32_MAX - 100;
        reset(start);
        connect(PAYLOAD);
        assert(d12_stop(&s, &n, start));
        for (unsigned i = 0; i < 15; ++i) tick(start + i);
        ul_packet a = response(STOP, STOP_ACCEPT, 8), b = response(STOP, STOP_SAVED, 8);
        for (int phase = 0; phase <= 1; ++phase) {
            for (int i = 0; i < 10; ++i) {
                ul_packet p = phase ? b : a;
                switch (i) {
                case 0: ++p.sender; break;
                case 1: ++p.origin; break;
                case 2: p.request += 65536; break;
                case 3: p.payload[1] ^= D07_SIM_REPLY; break;
                case 4: p.payload[1] ^= D07_SYNCED; break;
                case 5: ++p.payload[0]; break;
                case 6: ++p.payload[2]; break;
                case 7: ++p.payload[7]; break;
                case 8: --p.size; break;
                case 9: ++p.version; break;
                }
                feed(STOP, &p, start + 20 + phase * 50 + i, 0);
                assert(s.stop.outcome == (phase ? ACCEPTED : RUNNING));
            }
            feed(STOP, &a, start + 40 + phase * 50, 0);
            assert(s.stop.outcome == ACCEPTED && s.stop.accepted == start + 40);
        }
        uint32_t deadline = start + 40 + D07_FINAL_MS;
        if (scenario == 0) {
            feed(STOP, &b, deadline - 1, 0);
            feed(STOP, &b, deadline, 0);
            assert(s.stop.outcome == REPORTED && s.stop.reply.stamp == deadline - 1);
        } else {
            if (scenario == 1) tick(deadline);
            if (scenario == 2) d12_payload_ready(&s, &n, false);
            if (scenario == 3) {
                ul_packet error = response(STOP, UL_ERROR, 1);
                error.payload[0] = 11;
                feed(STOP, &error, start + 99, 0);
                assert(s.stop.reply.data[0] == 11);
            }
            if (scenario == 4) {
                n.state = EA_MONITOR;
                tick(start + 95);
            }
            feed(STOP, &b, scenario == 5 ? deadline : deadline + 1, 0);
            assert(s.stop.outcome == UNKNOWN && s.stop.reply.type != STOP_SAVED);
        }
        d12_payload_ready(&s, &n, true);
        assert(!d12_stop(&s, &n, deadline + 2) && s.stopping);
        if (scenario == 4) {
            assert(!d12_recover(&s, &n));
            continue;
        }
        if (n.payload_ready) assert(!d12_recover(&s, &n));
        d12_payload_ready(&s, &n, false);
        assert(d12_recover(&s, &n));
        d12_payload_ready(&s, &n, true);
        assert(!s.stopping && !s.peer[PAYLOAD].session && !d12_stop(&s, &n, deadline + 3));
    }
    puts("PASS D07 freshness, authority, two-stage validation, wrap, errors and manual recovery");
}

int main(void)
{
    queued_stop_replies();
    payload_stop();
    radio_hello_loss();
    puts("PASS D09 lost HELLO acknowledgements, rejection, local TX failure and explicit recovery");
    radio_link();
    puts("PASS D09 paired IHU/Y24 discovery, identity, health, invalid reports and loss");
    eps_integration();
    eps_degraded();
    eps_interface();
    eps_immutable();
    eps_status_age();
    eps_reconnect();
    puts("PASS D08 isolate, conflicting repeats, status age and same-boot recovery");
    puts("PASS D08 identity, source independence, freshness, Rev B conversion and reset");
    live_deadlines();
    rediscovery();
    session_loss();
    mailbox_isolation();
    event_time_load();
    puts("PASS D12 clock boundaries, rediscovery, session recovery, stalled TX and rolling load");
    discovery();
    schedule();
    correlation();
    overlap();
    paced_replies();
    capacity();
    puts("PASS D12 sessions, idle discovery, 79-frame schedule, STOP under camera load, expiry and overload");
}
