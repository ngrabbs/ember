#pragma once
static uint8_t can_read(unsigned cs, uint8_t reg) {
    uint8_t tx[] = {0x03, reg, 0}, rx[3] = {0};
    gpio_put(cs, false);
    sleep_us(2);
    spi_write_read_blocking(spi0, tx, rx, 3);
    sleep_us(2);
    gpio_put(cs, true);
    return rx[2];
}

static bool configuration_mode(uint8_t stat, uint8_t ctrl) {
    return (stat & 0xe0) == 0x80 && (ctrl & 0xe0) == 0x80;
}

static void can_write(unsigned cs, uint8_t reg, uint8_t value) {
    uint8_t tx[] = {0x02, reg, value}, rx[3];
    gpio_put(cs, false);
    sleep_us(2);
    spi_write_read_blocking(spi0, tx, rx, 3);
    sleep_us(2);
    gpio_put(cs, true);
}

static bool can_mode(unsigned cs, uint8_t mode) {
    /* Mode selection used by bounded tests. One-shot on, CAN CLKOUT off. */
    if (mode != 0x80 && mode != 0x40 && mode != 0x60 && mode != 0) return false;
    can_write(cs, 0x0f, mode | 0x08);
    for (unsigned n = 0; n < 100; ++n) {
        if ((can_read(cs, 0x0e) & 0xe0) == mode &&
            (can_read(cs, 0x0f) & 0xe0) == mode) return true;
        sleep_ms(1);
    }
    return false;
}

static bool independent_registers(void) {
    if (!configuration_mode(can_read(14, 0x0e), can_read(14, 0x0f)) ||
        !configuration_mode(can_read(15, 0x0e), can_read(15, 0x0f))) return false;
    /* TXB0D0 is inactive data RAM; no TXREQ is set by this test. */
    uint8_t a = can_read(14, 0x36), b = can_read(15, 0x36);
    can_write(14, 0x36, 0x55); can_write(15, 0x36, 0xaa);
    bool ok = can_read(14, 0x36) == 0x55 && can_read(15, 0x36) == 0xaa;
    can_write(14, 0x36, 0xaa); can_write(15, 0x36, 0x55);
    ok &= can_read(14, 0x36) == 0xaa && can_read(15, 0x36) == 0x55;
    can_write(14, 0x36, a); can_write(15, 0x36, b);
    return ok && can_read(14, 0x36) == a && can_read(15, 0x36) == b;
}

/* Return a stage code: 0 pass, 1 config, 2 loopback mode, 3 timeout,
 * 4 frame mismatch, 5 return-to-config. Caller holds reset on any failure. */
static uint8_t loop_received[2][13];
static unsigned loopback(unsigned cs, uint8_t tag) {
    if (!can_mode(cs, 0x80)) return 1;
    can_write(cs, 0x2a, 0); can_write(cs, 0x29, 0xf0); can_write(cs, 0x28, 0x86);
    can_write(cs, 0x2b, 0); /* Interrupts disabled; poll flags. */
    can_write(cs, 0x2c, 0);
    can_write(cs, 0x60, 0x60); can_write(cs, 0x70, 0x60); /* Accept all. */
    can_write(cs, 0x30, 0);
    /* Standard ID 0x321, DLC 8, distinguishable payload for each controller. */
    uint8_t frame[] = {0x64, 0x20, 0, 0, 8, tag, 0, 0xff, 0x55, 0xaa, 0x12, 0x34, 0x78};
    for (unsigned i = 0; i < sizeof(frame); ++i) can_write(cs, 0x31+i, frame[i]);
    if (!can_mode(cs, 0x40)) return 2;
    /* TXREQ only after confirmed internal loopback; STBY stays asserted. */
    can_write(cs, 0x30, 0x08);
    unsigned n;
    for (n = 0; n < 100; ++n) {
        if ((can_read(cs, 0x2c) & 0x05) == 0x05 && !(can_read(cs, 0x30) & 8)) break;
        sleep_ms(1);
    }
    if (n == 100) return 3;
    uint8_t *received = loop_received[cs == 14 ? 0 : 1];
    for (unsigned i = 0; i < sizeof(frame); ++i) {
        received[i] = can_read(cs, 0x61+i);
    }
    /* Standard data frame: EID bytes and SIDL EID bits are not meaningful. */
    bool match = received[0] == frame[0] && (received[1] & 0xf8) == frame[1]
                 && (received[4] & 0x4f) == 8;
    for (unsigned i = 5; i < sizeof(frame); ++i) match &= received[i] == frame[i];
    if (!match) return 4;
    can_write(cs, 0x2c, 0);
    if (!can_mode(cs, 0x80)) return 5;
    return 0;
}

static void can_modify(uint8_t reg, uint8_t mask, uint8_t value) {
    uint8_t tx[] = {5, reg, mask, value}, rx[4];
    gpio_put(14, false); sleep_us(2);
    spi_write_read_blocking(spi0, tx, rx, 4);
    sleep_us(2); gpio_put(14, true);
}

#if TRANSCEIVER_ENGINEERING_A
typedef enum { CAN_TX_FAILED = false, CAN_TX_SENT = true, CAN_TX_LOST } can_tx_result;
static can_tx_result can_transmit(const cf_frame *f,uint64_t deadline) {
#else
static bool can_send_frame(const cf_frame *f,uint64_t deadline) {
#endif
    if(time_us_64()>=deadline || (can_read(14,0x0e)&0xe0)!=0)return false;
    can_write(14,0x30,0);can_modify(0x2c,4,0);
    uint8_t header[]={(uint8_t)(f->id>>3),(uint8_t)(f->id<<5),0,0,f->size};
    for(unsigned i=0;i<5;i++)can_write(14,0x31+i,header[i]);
    for(unsigned i=0;i<f->size;i++)can_write(14,0x36+i,f->data[i]);
#if TRANSCEIVER_ENGINEERING_A
    if (time_us_64() >= deadline) return CAN_TX_FAILED;
#endif
    can_write(14,0x30,8);
    for(unsigned poll=0;poll<50 && time_us_64()<deadline;poll++) {
        uint8_t ctrl=can_read(14,0x30);
        if (!(ctrl & 8)) {
#if TRANSCEIVER_ENGINEERING_A
            /* A higher priority ID can win in one-shot mode. ABTF may
             * accompany MLOA. Never relax TXERR or controller faults. */
            if ((ctrl & 0x30) == 0x20 && !can_read(14, 0x2d) &&
                !(can_read(14, 0x0e) & 0xe0) && can_read(14, 0x0f) == 8)
                return CAN_TX_LOST;
#endif
            return !(ctrl & 0x70) && (can_read(14,0x2c)&4);
        }
        sleep_ms(1);
    }
    can_write(14,0x30,0);
#if TRANSCEIVER_ENGINEERING_A
    /* Isolate an outstanding request if the abort cannot be confirmed. */
    if (can_read(14, 0x30) & 8) gpio_put(2, true);
#endif
    return false;
}

/* Readiness means responsive CAN configuration registers, not a rail measurement.
 * Twenty attempts give roughly five seconds for power/oscillator settling.
 * No bus participation is enabled here. Exhaustion leaves both resets low. */
static bool wait_can_ready(unsigned *attempts, uint8_t last[4]) {
    gpio_put(2, true); gpio_put(3, true);
    gpio_put(14, true); gpio_put(15, true);
    for (*attempts = 1; *attempts <= 20; ++*attempts) {
        gpio_put(8, false); gpio_put(9, false);
        sleep_ms(10);
#if !TRANSCEIVER_ENGINEERING_A
        (void)disable_clocks();
#endif
        gpio_put(8, true); gpio_put(9, true);
        sleep_ms(20);
        bool ready = true;
        for (unsigned sample = 0; sample < 2; ++sample) {
            last[0] = can_read(14, 0x0e); last[1] = can_read(14, 0x0f);
            last[2] = can_read(15, 0x0e); last[3] = can_read(15, 0x0f);
            ready &= configuration_mode(last[0], last[1]) && configuration_mode(last[2], last[3]);
            if (sample == 0) sleep_ms(20);
        }
        if (ready) return true;
        gpio_put(8, false); gpio_put(9, false);
        if (*attempts < 20) sleep_ms(200);
    }
    *attempts = 20;
    return false;
}
