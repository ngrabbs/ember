/* Run the actual Pico startup, service loop and decoder with stub peripherals. */
#include "pico/stdlib.h"
typedef unsigned dma_channel_config;
static struct { uint32_t fifo, fcs; } adc;
#define adc_hw (&adc)
#define ADC_FCS_OVER_BITS 1
#define ADC_FIFO_ERR_BITS 0x8000
#define DMA_SIZE_16 1
#define DREQ_ADC 36
static bool busy, running;
static void adc_run(bool on) { running = on; }
static void dma_channel_abort(unsigned c) { assert(!c); busy = false; }
static void adc_fifo_drain(void) {}
static void adc_set_clkdiv(float d) { assert(d == 5999); }
static int dma_claim_unused_channel(bool required) { assert(!required); return 0; }
static void adc_fifo_setup(bool a, bool b, unsigned n, bool err, bool shift)
{ assert(a && b && n == 1 && err && !shift); }
static dma_channel_config dma_channel_get_default_config(unsigned c) { assert(!c); return 0; }
static bool dma_channel_is_busy(unsigned c) { assert(!c); return busy; }
static void channel_config_set_transfer_data_size(unsigned *c, unsigned n) { assert(c && n == 1); }
static void channel_config_set_read_increment(unsigned *c, bool v) { assert(c && !v); }
static void channel_config_set_write_increment(unsigned *c, bool v) { assert(c && v); }
static void channel_config_set_dreq(unsigned *c, unsigned d) { assert(c && d == DREQ_ADC); }
static void dma_channel_configure(unsigned c, unsigned *cfg, void *dst, void *src, unsigned n, bool trigger)
{
    assert(!c && cfg && dst && src == &adc.fifo && n == 32768 && trigger);
    busy = true;
    adc.fcs = 0;
}

#define main pico_main
#include "engineering_a.c"
#undef main

static void reset(void)
{
    memset(regs, 0, sizeof(regs));
    memset(clock_regs, 0, sizeof(clock_regs));
    radio = (d09_peer){0};
    sim_us = next_check = decode_end = 0;
    capturing = busy = running = false;
    wire_count = enables = corrupt_enable = fail_at = call = 0;
    tx_status = fail_fragment = bad_pin = 0;
    alias_cs = false;
}

static void step(uint32_t at)
{
    sim_us = (uint64_t)at * 1000;
    service();
    assert(!levels[10] && !levels[16] && levels[3]);
}

static void frame(const cf_frame *f, uint32_t at)
{
    uint8_t *r = regs[0] + 0x61;
    r[0] = f->id >> 3;
    r[1] = (uint8_t)(f->id << 5);
    r[4] = f->size;
    memcpy(r + 5, f->data, f->size);
    regs[0][0x2c] |= 1;
    step(at);
}

static void probe(uint32_t boot, uint16_t nonce, uint32_t at)
{
    cf_frame f;
    assert(dr_request(2, nonce, boot, &f));
    frame(&f, at);
}

static void issue(uint8_t type, uint32_t request, uint32_t at, uint32_t boot)
{
    ul_packet p = {.type = type, .version = 1, .sender = 4096, .origin = 4096, .request = request};
    if (boot) { p.size = 4; ul_p32(p.payload, boot); }
    uint8_t wire[UL_WIRE_MAX];
    size_t n = ul_encode(&p, wire);
    cf_frame f;
    for (unsigned i = 0; cf_fragment(wire, n, CF_IHU_ID, request, i, &f); i++)
        frame(&f, at + i * 2);
    for (unsigned i = 13; i < 70; i++) step(at + i);
}

static ul_packet send_request(uint8_t type, uint32_t request, uint32_t at, uint32_t boot)
{
    unsigned before = wire_count;
    issue(type, request, at, boot);
    ul_packet out = {0};
    if (before == wire_count) return out;
    ul_reader r = {0};
    for (size_t i = 0; i < radio.saved_length; i++)
        assert(ul_feed(&r, radio.wire[i], at, &out) == (i + 1 == radio.saved_length));
    assert(out.request == request && out.sender == 12345 && out.origin == 4096);
    assert(wire_count - before == (radio.saved_length + 3) / 4);
    return out;
}

static void identify(void)
{
    assert(startup());
    step(0);
    assert(!enables && !levels[11]);
    if (!health->fault) assert(clock_regs[3] == 0xff);
    probe(0x1800, 1, 50); /* monitor */
    probe(0x2000, 1, 70); /* other assignment */
    assert(!wire_count && !radio.phase);
    probe(0x1000, 1, 750);
    assert(wire_count == 1 && radio.phase == D09_PROBED);
    assert(send_request(UL_HELLO, 1, 1250, 0).type == UL_HELLO_ACK);
    assert(send_request(D09_QUERY, 2, 1400, radio.boot).type == UL_ERROR);
    ul_packet id = send_request(UL_FIRMWARE_INFO, 3, 2250, 0);
    assert(id.type == UL_FIRMWARE_INFO_ACK && fi_valid(id.payload, id.size));
    assert(!send_request(D09_QUERY, 4, 2400, 99).type);
    assert(radio.request == 3);
    assert(!enables && !levels[11]);
}

static void live(void)
{
    reset();
    identify();
    ul_packet first = send_request(D09_QUERY, 5, 3250, radio.boot);
    assert(first.type == D09_REPLY && d09_valid(first.payload, first.size));
    assert(first.payload[2] == D09_MUTED && first.payload[4] == 0xff);
    assert(first.payload[26] == (D09_CAN_COMPARISON ? 0x40 : 0));
    assert(radio.phase == D09_LIVE && health->mode == D09_RX && enables == 1);
    assert(levels[11] && clock_regs[3] == 0xfd);
    ul_packet cached = send_request(D09_QUERY, 5, 3350, radio.boot);
    assert(!memcmp(cached.payload, first.payload, D09_SIZE) && radio.renewed == 3250);
    assert(!send_request(UL_HELLO, 5, 3450, 0).type && enables == 1);
}

/* Neither a partial request nor the last health fragment at the deadline
 * can promote a session. Cross the uint32_t millisecond wrap. */
static void deadlines(void)
{
    uint32_t start = UINT32_MAX - 125;
    ul_packet p = {.type = D09_QUERY, .version = 1, .origin = 4096,
                   .sender = 4096, .request = 1, .size = 4};
    ul_p32(p.payload, 42);
    uint8_t wire[UL_WIRE_MAX];
    size_t length = ul_encode(&p, wire);
    for (unsigned span = 249; span <= 251; ++span) {
        d09_peer trial = {.phase = D09_IDENTIFIED, .origin = 4096, .boot = 42, .renewed = start};
        cf_frame f;
        for (unsigned i = 0; cf_fragment(wire, length, CF_IHU_ID, 1, i, &f); ++i)
            d09_receive(&trial, &f, start + 2 * i);
        assert(trial.length && trial.phase == D09_IDENTIFIED);
        assert(cf_fragment(wire, length, CF_IHU_ID, 1, 0, &f));
        d09_receive(&trial, &f, start + 20);
        assert(trial.report.dropped == 1 && !trial.reader.active);
        for (unsigned i = 0; i < 14; ++i) {
            uint32_t at = start + 21 + 2 * i;
            assert(d09_next(&trial, at, &f));
            assert(f.id == CF_COMMS_ID && f.data[3] == i);
            d09_sent(&trial, i == 13 ? start + span : at, true);
            if (i < 13) assert(!d09_next(&trial, at + 1, &f));
        }
        assert(trial.phase == (span == 249 ? D09_LIVE : D09_IDLE));
    }
    d09_peer trial = {.phase = D09_IDENTIFIED, .origin = 4096, .boot = 42, .renewed = start};
    cf_frame f;
    for (unsigned i = 0; cf_fragment(wire, length, CF_IHU_ID, 1, i, &f); ++i)
        d09_receive(&trial, &f, start + (i == 6 ? 250 : 2 * i));
    assert(!trial.length && !trial.request && trial.phase == D09_IDENTIFIED);
    wire[length - 2] ^= 1;
    for (unsigned i = 0; cf_fragment(wire, length, CF_IHU_ID, 1, i, &f); ++i)
        d09_receive(&trial, &f, start + 300 + 2 * i);
    assert(!trial.length && !trial.request && trial.phase == D09_IDENTIFIED);
}

static void shutdown_readback(void)
{
    /* A successful fallback must not mask later loss of shutdown state. */
    const unsigned pins[] = {3, 10, 16};
    const uint8_t bits[] = {D09_B_STANDBY, D09_TX_LOW, D09_DATA_LOW};
    for (unsigned i = 0; i < 8; ++i) {
        live();
        clock_regs[0] = 0x20;
        step(4000);
        assert(health->mode == D09_FAULT && clock_regs[3] == 0xff);
        if (i == 0) clock_regs[3] = 0xfd;
        else if (i <= 3) clock_regs[15 + i] = 0x4d;
        else if (i == 4) fail_at = call + 1;
        else bad_pin = pins[i - 5];
        ul_packet h = send_request(D09_QUERY, 6, 4250, radio.boot);
        assert(h.type == D09_REPLY && d09_valid(h.payload, h.size));
        assert(h.payload[2] == D09_UNVERIFIED && h.payload[4] == 0);
        assert(h.payload[29] == D09_CLOCK_FAILED && (h.payload[3] & D09_INHIBIT));
        if (bad_pin) assert(!(h.payload[3] & bits[i - 5]));
        bad_pin = 0;
        step(4500);
        assert(health->mode == D09_UNVERIFIED && !levels[11] && enables == 1);
    }
}

static void adc_errors(void)
{
    const unsigned positions[] = {0, 16384, 32767};
    for (unsigned i = 0; i < 3; ++i) {
        live();
        listen();
        for (unsigned j = 0; j < 32768; ++j) samples[j] = 2048;
        samples[0] = 0; /* clipping must not hide a later conversion error */
        samples[positions[i]] |= ADC_FIFO_ERR_BITS;
        busy = false;
        listen();
        assert(!running && !capturing && !levels[11] && clock_regs[3] == 0xff);
        ul_packet h = send_request(D09_QUERY, 6, 4250, radio.boot);
        assert(d09_valid(h.payload, h.size) && h.payload[2] == D09_FAULT);
        assert(h.payload[29] == D09_ADC_FAILED && !health->windows && !health->decoded);
        assert(health->mode == D09_FAULT && enables == 1);
    }
    live();
    listen();
    memset(samples, 0, sizeof(samples)); /* clipped, no conversion errors */
    busy = false;
    adc.fcs |= ADC_FCS_OVER_BITS; /* extra samples after DMA */
    listen();
    assert(health->windows == 1 && !health->decoded && health->mode == D09_RX);
}

static void can_failures(void)
{
    const unsigned indices[] = {0, 7, 13};
    for (unsigned i = 0; i < 3; ++i) {
        live();
        unsigned before = wire_count, dropped = health->dropped;
        tx_status = i ? 0x60 : 0x20; /* MLOA with or without ABTF */
        fail_fragment = indices[i];
        issue(D09_QUERY, 6, 4250, radio.boot);
        assert(wire_count == before + indices[i] && health->dropped == dropped + 1);
        assert(!radio.phase && !radio.length && !health->fault && !levels[11]);
        assert(health->mode == D09_MUTED && clock_regs[3] == 0xff);
        tx_status = 0;
        assert(!send_request(D09_QUERY, 6, 4400, radio.boot).type);
        probe(4096, 2, 4750);
        assert(send_request(UL_HELLO, 7, 5250, 0).type == UL_HELLO_ACK);
        assert(send_request(UL_FIRMWARE_INFO, 8, 6250, 0).type == UL_FIRMWARE_INFO_ACK);
        assert(!levels[11] && enables == 1);
        assert(send_request(D09_QUERY, 9, 7250, radio.boot).payload[2] == D09_MUTED);
        assert(health->mode == D09_RX && levels[11] && enables == 2);
    }
    const uint8_t failures[] = {0x10, 0x40, 0x70, 8}; /* TXERR, abort, mixed, stuck */
    for (unsigned i = 0; i < sizeof(failures); ++i) {
        live();
        tx_status = failures[i];
        issue(D09_QUERY, 6, 4250, radio.boot);
        assert(health->fault == D09_CAN_FAILED && health->mode == D09_FAULT);
        assert(!radio.phase && !levels[11] && clock_regs[3] == 0xff);
        if (tx_status == 8) assert(levels[2] && !(health->checks & D09_CAN_A));
    }
}

static void wrong_target(void)
{
    live();
    ul_packet saved = send_request(D09_QUERY, 6, 4250, radio.boot);
    assert(saved.type == D09_REPLY && saved.payload[2] == D09_RX);
    assert(!send_request(D09_QUERY, UINT32_MAX, 4400, radio.boot + 1).type);
    assert(!send_request(D09_QUERY, 7, 4500, 0).type); /* missing target */
    assert(radio.request == 6 && radio.renewed == 4250);
    ul_packet dup = send_request(D09_QUERY, 6, 4600, radio.boot);
    assert(dup.type == D09_REPLY && !memcmp(dup.payload, saved.payload, D09_SIZE));
    assert(radio.renewed == 4250);
    assert(send_request(D09_QUERY, 7, 5250, radio.boot).type == D09_REPLY);
    assert(!send_request(D09_QUERY, UINT32_MAX, 6250, radio.boot + 1).type);
    step(8250);
    assert(!radio.phase && !levels[11]);
    probe(4096, 2, 8750);
    assert(send_request(UL_HELLO, 8, 9250, 0).type == UL_HELLO_ACK);
    assert(!levels[11]);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    deadlines();
    shutdown_readback();
    adc_errors();
    can_failures();
    wrong_target();
    puts("PASS D09 shutdown readback, ADC conversion flags, arbitration, hard CAN faults and wrong boot");
    live();
    listen();
    assert(capturing && running);
    FILE *file = fopen(argv[1], "r");
    assert(file);
    for (unsigned i = 0; i < 32768; i++) assert(fscanf(file, "%3hx", &samples[i]) == 1);
    fclose(file);
    busy = false;
    unsigned before = wire_count;
    listen();
    assert(!capturing && health->decoded == 1 && before == wire_count);
    ul_packet h = send_request(D09_QUERY, 6, 4250, radio.boot);
    assert(d09_valid(h.payload, h.size) && h.payload[2] == D09_RX && h.payload[4] == 0xfd);
    assert(ul_u32(h.payload + 12) == 1 && !h.payload[24]);
    assert(send_request(0x80, 7, 4500, radio.boot).type == UL_ERROR); /* CF_UHF_SEND */
    assert(send_request(0x84, 8, 4700, 0).type == UL_ERROR); /* RF identity */
    cf_frame legacy = {.id = 0x751, .size = 8}; /* BD_FIRE */
    frame(&legacy, 5000);
    assert(radio.renewed == 4250 && enables == 1);
    listen();
    step(7249);
    assert(levels[11] && capturing);
    step(7250);
    assert(!levels[11] && clock_regs[3] == 0xff && !capturing && !radio.phase);
    assert(!send_request(D09_QUERY, 9, 7400, radio.boot).type);
    probe(4096, 1, 7500);
    assert(!radio.phase); /* retired discovery nonce */
    probe(4096, 2, 7750);
    assert(!send_request(UL_HELLO, 1, 8000, 0).type);
    assert(send_request(UL_HELLO, 9, 8250, 0).type == UL_HELLO_ACK);
    assert(!levels[11]);

    live();
    probe(4097, 2, 3750);
    assert(!levels[11] && radio.phase == D09_PROBED && clock_regs[3] == 0xff);
    live();
    clock_regs[0] = 0x20; /* lost lock */
    step(4000);
    assert(health->mode == D09_FAULT && !levels[11] && clock_regs[3] == 0xff);
    h = send_request(D09_QUERY, 6, 4250, radio.boot);
    assert(d09_valid(h.payload, h.size) && h.payload[29] == D09_CLOCK_FAILED && enables == 1);
    live();
    regs[0][0x2d] = 0x20;
    step(3800);
    assert(levels[2] && !levels[11] && !radio.phase && health->fault == D09_CAN_FAILED);
    reset();
    corrupt_enable = 255;
    assert(startup());
    step(0);
    assert(health->mode == D09_UNVERIFIED && !enables);
    reset();
    identify();
    corrupt_enable = 253;
    send_request(D09_QUERY, 5, 3250, radio.boot);
    assert(health->mode == D09_FAULT && !levels[11] && enables == 1);
    reset();
    fail_at = 1;
    identify();
    h = send_request(D09_QUERY, 5, 3250, radio.boot);
    assert(d09_valid(h.payload, h.size) && h.payload[2] == D09_UNVERIFIED && !enables);
    live();
    listen();
    adc.fcs |= ADC_FCS_OVER_BITS;
    listen();
    assert(!running && health->fault == D09_ADC_FAILED && clock_regs[3] == 0xff);
    live();
    probe(0x2800, 2, 3750); /* different role and revision */
    assert(!levels[11] && radio.phase == D09_IDLE && clock_regs[3] == 0xff);
    reset();
    alias_cs = true;
    assert(!startup() && !levels[8] && !levels[9] && !enables);
    puts("PASS D09 muted boot, dual CAN, ownership, RX clock, recorded RX without reply, loss and faults");
}
