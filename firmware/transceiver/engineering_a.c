/* Y24 ground profile. No RF transmitter, profile restore, reverse CAN or
 * USB command parser. GP10 and GP16 are never asserted in this image. */
#include <stdio.h>
#include "pico/stdlib.h"
#include "pico/rand.h"
#include "hardware/adc.h"
#include "hardware/dma.h"
#include "hardware/i2c.h"
#include "hardware/spi.h"
#include "build_identity.h"
#include "d09_peer.h"
#include "y24_gpio.h"
#include "y24_can.h"
#include "y24_clock.h"
#include "rx_clock.h"
#include "rx_decode.h"

#if !TRANSCEIVER_ENGINEERING_A || TRANSCEIVER_UHF_STARTUP || TRANSCEIVER_RX_ADC_CAPTURE
#error "D09 requires the dedicated receive-only profile"
#endif

static d09_peer radio;
static d09_report *const health = &radio.report;
static int channel;
static uint16_t samples[32768];
static bool capturing;
static uint64_t next_check, capture_end, decode_end;
static uint32_t ms(void) { return (uint32_t)(time_us_64() / 1000); }

static void stop_capture(void)
{
    if (!capturing) return;
    adc_run(false);
    dma_channel_abort((unsigned)channel);
    adc_fifo_drain();
    capturing = false;
}

static void fault(d09_fault code)
{
    /* A clock fault stays latched even if the fallback power-down succeeds. */
    gpio_put(3, true);
    bool verified = rx_stop();
    stop_capture();
    if (!health->fault) health->fault = code;
    if (!verified || code == D09_MUTE_FAILED || health->mode == D09_UNVERIFIED) {
        health->mode = D09_UNVERIFIED;
        health->enable = 0; /* unknown, interpret mode before register data */
    } else {
        health->mode = D09_FAULT;
        health->enable = 0xff;
    }
    health->checks &= ~D09_CLOCK;
    printf("D09 fault=%u mute_unverified=%u TX inhibited\n", health->fault,
           health->mode == D09_UNVERIFIED);
}

static bool clock_ok(uint8_t expected)
{
    uint8_t tx, rx;
    return clock_read(3, &health->enable) && health->enable == expected &&
           clock_read(16, &tx) && tx == 0x80 && clock_read(17, &rx) && rx == 0x4d &&
           clock_read(0, &health->status) && !(health->status & 0xa8);
}

static bool pins_ok(void)
{
    health->checks &= ~(D09_B_STANDBY | D09_TX_LOW | D09_DATA_LOW);
    if (gpio_get(3)) health->checks |= D09_B_STANDBY;
    if (!gpio_get(10)) health->checks |= D09_TX_LOW;
    if (!gpio_get(16)) health->checks |= D09_DATA_LOW;
    return (health->checks & 0xe0) == 0xe0;
}

/* Fault shutdown powers down all three drivers. The prepared RX profile
 * has a different CLK1 setting and must never be restored here. */
static bool shutdown_ok(void)
{
    uint8_t value;
    if (!clock_read(3, &value) || value != 0xff) return false;
    for (unsigned reg = 16; reg <= 18; ++reg)
        if (!clock_read(reg, &value) || value != 0x80) return false;
    return clock_read(0, &health->status);
}

/* Only a complete, successfully answered health transaction can advance
 * to RX. A lost session disables all outputs before starting over. */
static void synchronize_rx(void)
{
    if (health->fault) {
        if (!pins_ok() && health->mode != D09_UNVERIFIED) fault(D09_MUTE_FAILED);
        return;
    }
    if (!pins_ok()) {
        fault(D09_PIN_FAILED);
        return;
    }
    if (radio.phase != D09_LIVE && health->mode == D09_RX) {
        gpio_put(11, false);
        stop_capture();
        if (!disable_clocks()) fault(D09_MUTE_FAILED);
        else {
            health->enable = 0xff;
            health->mode = D09_MUTED;
        }
    } else if (radio.phase == D09_LIVE && health->mode == D09_MUTED) {
        if (health->checks != D09_READY || !clock_ok(0xff) ||
            !clock_write(3, 0xfd, true) || !clock_ok(0xfd)) {
            fault(D09_CLOCK_FAILED);
            return;
        }
        gpio_put(11, true);
        health->mode = D09_RX;
    }
}

static bool can_open(void)
{
    unsigned attempts;
    uint8_t last[4];
    if (!wait_can_ready(&attempts, last) || !independent_registers() ||
        loopback(14, 0xa1) || loopback(15, 0xb2)) return false;
    health->checks |= D09_CAN_B;
    /* D03 control versus trial. Both loopbacks use the bench control. */
    const uint8_t cnf[] = {
#if D09_CAN_COMPARISON
        0x40, 0xae, 0x81
#else
        0, 0xf0, 0x86
#endif
    };
    for (unsigned i = 0; i < 3; i++) {
        can_write(14, 0x2a - i, cnf[i]);
        health->cnf[i] = can_read(14, 0x2a - i);
        if (health->cnf[i] != cnf[i]) return false;
    }
    /* Both buffers accept only the two standard request identifiers.
     * Mask all SID bits and match IDE, leave data-byte masking off. */
    const uint8_t base[] = {0, 4, 8, 16, 20, 24, 32, 36};
    for (unsigned i = 0; i < sizeof(base); i++) {
        uint16_t id = i & 1 ? CF_IHU_ID : DR_QUERY_ID;
        can_write(14, base[i], i < 6 ? id >> 3 : 0xff);
        can_write(14, base[i] + 1, i < 6 ? (uint8_t)(id << 5) : 0xe8);
        can_write(14, base[i] + 2, 0);
        can_write(14, base[i] + 3, 0);
    }
    can_write(14, 0x60, 4); /* Rollover enabled. */
    can_write(14, 0x70, 0);
    can_write(14, 0x2c, 0);
    can_write(14, 0x2d, 0);
    for (unsigned reg = 0x30; reg <= 0x50; reg += 16) {
        can_write(14, reg, 0);
        if (can_read(14, reg) & 8) return false;
    }
    if (!can_mode(14, 0) || can_read(14, 0x0f) != 8) return false;
    health->checks |= D09_CAN_A;
    gpio_put(2, false);
    return true;
}

static void receive(unsigned buffer)
{
    uint8_t tx[15] = {3, buffer ? 0x71 : 0x61}, rx[15];
    gpio_put(14, false);
    sleep_us(2);
    int n = spi_write_read_blocking(spi0, tx, rx, sizeof(tx));
    sleep_us(2);
    gpio_put(14, true);
    can_modify(0x2c, 1u << buffer, 0);
    const uint8_t *d = rx + 2;
    if (n != 15 || (d[1] & 0x18) || (d[4] & 0x40) || (d[4] & 15) > 8) {
        ++health->rejected;
        radio.reader.active = false;
        return;
    }
    cf_frame f = {.id = (uint16_t)((d[0] << 3) | (d[1] >> 5)), .size = d[4] & 15};
    memcpy(f.data, d + 5, f.size);
    d09_receive(&radio, &f, ms());
    synchronize_rx();
}

/* Called from the foreground and between chunks of the bounded decoder. */
static bool service(void)
{
    d09_expire(&radio, ms());
    synchronize_rx();
    if (time_us_64() >= next_check) {
        next_check = time_us_64() + 20000;
        health->tec = can_read(14, 0x1c);
        health->rec = can_read(14, 0x1d);
        if (health->fault) {
            /* Preserve the original cause and latch any loss of mute
             * verification, even if retrying the shutdown succeeds. */
            if (!shutdown_ok() && health->mode != D09_UNVERIFIED) fault(D09_MUTE_FAILED);
        } else if (!clock_ok(health->mode == D09_RX ? 0xfd : 0xff))
            fault(health->mode == D09_RX ? D09_CLOCK_FAILED : D09_MUTE_FAILED);
    }
    health->eflg = can_read(14, 0x2d);
    if (gpio_get(2) || (can_read(14, 0x0e) & 0xe0) ||
        can_read(14, 0x0f) != 8 || (health->eflg & 0xe0)) {
        gpio_put(2, true);
        d09_forget(&radio);
        health->checks &= ~D09_CAN_A;
        if (!health->fault) fault(D09_CAN_FAILED);
        return false;
    }
    if (health->eflg && !health->fault) fault(D09_CAN_FAILED);
    uint8_t flags = can_read(14, 0x2c);
    for (unsigned b = 0; b < 2; b++)
        if (flags & (1u << b)) receive(b);
    cf_frame f;
    uint64_t epoch = time_us_64() / 1000;
    uint32_t now = (uint32_t)epoch;
    if (d09_next(&radio, now, &f)) {
        uint32_t budget = D09_SHORT_MS - (now - radio.start);
        if (radio.phase) {
            uint32_t left = D09_LOSS_MS - (now - radio.renewed);
            if (left < budget) budget = left;
        }
        uint64_t deadline = (epoch + budget) * 1000;
        can_tx_result result = can_transmit(&f, deadline);
        /* Both failures discard the exchange and revoke RX. An ordinary
         * arbitration loss allows recovery by a fresh operator probe. */
        d09_sent(&radio, ms(), result == CAN_TX_SENT);
        if (result == CAN_TX_FAILED && !health->fault) fault(D09_CAN_FAILED);
    }
    synchronize_rx();
    return health->mode == D09_RX && time_us_64() < decode_end;
}

static void listen(void)
{
    if (!capturing) {
        adc_fifo_drain();
        adc_hw->fcs |= ADC_FCS_OVER_BITS;
        dma_channel_config config = dma_channel_get_default_config(channel);
        channel_config_set_transfer_data_size(&config, DMA_SIZE_16);
        channel_config_set_read_increment(&config, false);
        channel_config_set_write_increment(&config, true);
        channel_config_set_dreq(&config, DREQ_ADC);
        dma_channel_configure(channel, &config, samples, &adc_hw->fifo, 32768, true);
        capture_end = time_us_64() + 4200000;
        capturing = true;
        adc_run(true);
    } else if (!dma_channel_is_busy(channel)) {
        stop_capture();
        /* FIFO bit 15 belongs to the captured conversion. A FIFO overrun
         * after the DMA count reaches zero can affect only trailing data.
         * Scan the entire window even if the decoder would stop at a clip. */
        for (size_t i = 0; i < sizeof(samples) / sizeof(samples[0]); ++i) {
            if (samples[i] & ADC_FIFO_ERR_BITS) {
                fault(D09_ADC_FAILED);
                return;
            }
        }
        ++health->windows;
        rd_result result = {0};
        decode_end = time_us_64() + 500000;
        /* Count a CRC-valid DBPSK envelope only. Never dispatch its bytes. */
        if (rd_decode_impl(samples, 32768, &result, service, false) && health->mode == D09_RX)
            ++health->decoded;
    } else if ((adc_hw->fcs & ADC_FCS_OVER_BITS) || time_us_64() >= capture_end) {
        fault(D09_ADC_FAILED);
    }
}

static bool startup(void)
{
    output(10, false);
    output(16, false);
    output(11, false);
    output(2, true);
    output(3, true);
    output(8, false);
    output(9, false);
    output(14, true);
    output(15, true);
    output(6, false);
    output(7, false);
    output(12, true);
    gpio_init(4);
    gpio_init(18);
    gpio_init(19);
    i2c_init(i2c0, 100000);
    gpio_set_function(20, GPIO_FUNC_I2C);
    gpio_set_function(21, GPIO_FUNC_I2C);
    bool muted = rx_stop();
    health->checks = D09_INHIBIT;
    stdio_init_all();
    radio.boot = get_rand_32();
    if (!muted) fault(D09_MUTE_FAILED);
    else if (!rx_start(true)) fault(D09_CLOCK_FAILED);
    else if (!clock_ok(0xff)) fault(D09_MUTE_FAILED);
    else health->checks |= D09_CLOCK;
    adc_init();
    adc_gpio_init(27);
    adc_select_input(1);
    adc_fifo_setup(true, true, 1, true, false);
    adc_set_clkdiv(5999.0f);
    channel = dma_claim_unused_channel(false);
    if (channel < 0) fault(D09_ADC_FAILED);
    else health->checks |= D09_ADC;
    spi_init(spi0, 1000000);
    spi_set_format(spi0, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    gpio_set_function(4, GPIO_FUNC_SPI);
    gpio_set_function(6, GPIO_FUNC_SPI);
    gpio_set_function(7, GPIO_FUNC_SPI);
    if (!radio.boot || !can_open()) {
        fault(D09_CAN_FAILED);
        gpio_put(8, false);
        gpio_put(9, false);
        return false;
    }
    printf("D09 Y24 RX only, boot=%lu git=%s revision=%u primary=%c LO=435MHz ADC=8k "
           "CNF=%02x,%02x,%02x TX inhibited\n", (unsigned long)radio.boot, FW_GIT,
           D09_REVISION, D09_PRIMARY_B ? 'B' : 'A', health->cnf[0], health->cnf[1], health->cnf[2]);
    return true;
}

int main(void)
{
    if (!startup()) for (;;) tight_loop_contents();
    for (;;) {
        service();
        if (health->mode == D09_RX) listen();
    }
}
