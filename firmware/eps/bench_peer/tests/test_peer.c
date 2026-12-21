#include "pico_mock.h"
#define main feather_entry
#include "../main.c"
#undef main

uint32_t tick;
uint8_t regs[128], cursor, stuck;
bool pins[32], connected = true;
const char *input;

/* The unguarded Engineering A host harness exercises the real D12 scheduler. */
void sim_start(unsigned revision, unsigned primary);
int sim_probe(unsigned node, uint32_t now);
int sim_submit(uint32_t now, uint8_t *data);
void sim_confirm(uint32_t now, int ok);
void sim_receive(unsigned id, const uint8_t *data, unsigned size, uint32_t now);
int sim_fresh(unsigned route);
int sim_stats(unsigned route, uint32_t *out, unsigned count);

static void console(const char *text)
{
    input = text;
    while (*input) poll_console();
}

static void controls(void)
{
    mcp_hold_reset();
    assert(peer.mode == SAFE && pins[16] && !pins[18]);
    assert(!bq_arm(&peer, EPS_READ_ONLY));
    peer.boot = 42;
    console("eps\nstatus\neps 00000001garbage\n");
    assert(peer.mode == SAFE);
    console("ack 00000001\n");
    assert(peer.mode == ACK_ONLY && !pins[16] && pins[18]);
    assert(regs[0x2a] == 0x40 && regs[0x29] == 0xae && regs[0x28] == 0x81);
    assert(regs[0x0f] == 8 && regs[0x60] == 4 && !regs[0x70]);
    assert(regs[0x20] == 0xff && regs[0x21] == 0xe0 && regs[0x24] == 0xff);
    assert(regs[0] == 0xe0 && regs[4] == 0xd4 && regs[0x10] == 0xd4);
    cf_frame f;
    assert(dr_request(1, 1, 4096, &f));
    bq_receive(&peer, &f, 0);
    assert(!bq_next(&peer, &f, 0));
    console("safe\neps 00000001\n");
    assert(peer.mode == SAFE && pins[16] && !pins[18]);
    stuck = 0x29;
    arm(EPS_READ_ONLY);
    assert(peer.mode == SAFE && peer.fault == SETUP && pins[16] && !pins[18]);
    stuck = 0;
    console("status\neps 00000002\n");
    assert(peer.mode == EPS_READ_ONLY);
    connected = false;
    poll_console();
    assert(peer.mode == SAFE && peer.fault == USB_LOST && pins[16] && !pins[18]);
    connected = true;
    for (int bit = 5; bit <= 7; bit++) {
        arm(EPS_READ_ONLY);
        regs[0x2d] = 1u << bit;
        service();
        assert(peer.mode == SAFE && peer.fault == (bit == 5 ? CONTROLLER : OVERFLOW));
    }
    /* Reject extended, standard RTR and invalid DLC before reassembly. */
    for (int kind = 0; kind < 3; kind++) {
        arm(EPS_READ_ONLY);
        regs[0x2c] |= 1;
        regs[0x62] = kind == 0 ? 8 : (kind == 1 ? 16 : 0);
        regs[0x65] = kind == 2 ? 9 : 8;
        service();
        assert(peer.mode == SAFE && peer.fault == CONTROLLER && can.rx_bad == 1);
    }
    arm(EPS_READ_ONLY);
    regs[0x0f] &= ~8;
    service();
    assert(peer.mode == SAFE && peer.fault == CONTROLLER);
    arm(EPS_READ_ONLY);
    bq_receive(&peer, &f, 0);
    service();
    assert(can.pending);
    tick = 51;
    service();
    assert(peer.mode == SAFE && peer.fault == TX_FAILED && can.tx_timeout == 1);
    assert(pins[16] && !pins[18]);
    assert(mcp_init(&can)); /* Original Feather / Walter profile is unchanged. */
    assert(!pins[16] && regs[0x60] == 0x64 && regs[0x70] == 0x60);
    assert(!regs[0x2a] && regs[0x29] == 0xf0 && regs[0x28] == 0x86);
}

static uint32_t started, previous;
static void run_until(uint32_t end)
{
    for (; tick < end; ++tick) {
        uint8_t data[8];
        int frame = sim_submit(tick, data);
        assert(frame >= 0 && peer.mode != SAFE);
        if (frame) {
            unsigned id = frame >> 8;
            assert(id == 0x700 || id == 0x6a0);
            if (id == 0x6a0 && (data[0] & 1)) started = tick;
            regs[0x61] = id >> 3;
            regs[0x62] = id << 5;
            regs[0x65] = frame & 255;
            memcpy(regs + 0x66, data, frame & 255);
            regs[0x2c] |= 1;
            sim_confirm(tick, 1);
        }
        if (regs[0x30] & 8) {
            unsigned id = (regs[0x31] << 3) | (regs[0x32] >> 5);
            assert(id == 0x701 || id == 0x6a1);
            assert(tick >= previous + 2);
            previous = tick;
            if (id == 0x6a1) assert(tick - started < 250);
            sim_receive(id, regs + 0x36, regs[0x35], tick);
            regs[0x30] = 0;
            regs[0x2c] |= 4;
        }
        service();
    }
}

static void ack_only(void)
{
    tick = started = previous = 0;
    peer = (bq_peer){.boot = 42};
    arm(ACK_ONLY);
    sim_start(1, 1);
    assert(sim_probe(1, 0));
    run_until(3100);
    assert(peer.mode == ACK_ONLY && can.rx == 1 && !can.tx_ok && !can.pending);
    uint32_t counts[21];
    assert(sim_stats(4, counts, 21) && counts[6] == 1 && !sim_fresh(1));
    disarm(NO_FAULT);
    arm(EPS_READ_ONLY);
    assert(sim_probe(1, tick));
    run_until(6300);
    assert(peer.reports == 1 && sim_fresh(1));
}

static void scheduler(bool omit)
{
    tick = started = previous = 0;
    next_us = 0;
    peer = (bq_peer){.boot = 42};
    arm(EPS_READ_ONLY);
    sim_start(1, 1);
    if (omit) console("omit-hello\n");
    run_until(500);
    assert(!can.tx_ok && !can.rx && sim_probe(1, tick));
    run_until(3200);
    uint32_t counts[21];
    if (omit) {
        assert(peer.omitted == 1 && !peer.reports && !sim_fresh(1));
        assert(sim_stats(1, counts, 21) && counts[6] == 1 && can.tx_ok == 1);
        assert(sim_probe(1, tick));
        run_until(6300);
        assert(peer.reports == 1 && sim_fresh(1));
        return;
    }
    assert(peer.reports == 1 && sim_fresh(1));
    run_until(3603000);
    assert(sim_stats(1, counts, 21) && counts[0] == 3602);
    assert(counts[1] == 12 + 7 * 3600 && counts[2] == 20 + 30 * 3600);
    assert(!counts[3] && !counts[4] && !counts[5] && !counts[6] && !counts[7]);
    assert(peer.reports == 3600 && !peer.rejected && !peer.failures && sim_fresh(1));
    /* Simulate a changed fixture boot. Old requests cannot establish a session. */
    disarm(NO_FAULT);
    peer = (bq_peer){.boot = 43};
    arm(EPS_READ_ONLY);
    run_until(3606200);
    assert(!sim_fresh(1) && !can.tx_ok && sim_probe(1, tick));
    run_until(3609300);
    assert(sim_fresh(1) && peer.reports == 1);
}

int main(void)
{
    controls();
    ack_only();
    scheduler(true);
    scheduler(false);
    puts("PASS controls, fault shutdown, D12 recovery, 3600 simulated EPS polls and restart");
}
