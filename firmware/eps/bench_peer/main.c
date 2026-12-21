/* Dedicated BQ-02 RP2040 CAN Feather only. No generic transmit console. */
#include <inttypes.h>
#include <stdio.h>
#include "hardware/watchdog.h"
#include "pico/rand.h"
#include "pico/stdlib.h"
#include "pico/stdio_usb.h"
#include "build_identity.h"
#include "mcp25625.h"
#include "responder.h"

static bq_peer peer;
static mcp_state can;
static uint8_t tec, rec, eflg, intf, cnf[3], fault_pins;
static uint32_t bus_errors;
static bool watchdog_reset;
enum { MERRF = 0x80, ERRIF = 0x20, RX_OVERFLOW = 0xc0 };
static uint32_t challenge;
static uint64_t next_us;
static const mcp_profile profile = {
    .cnf = {0x40, 0xae, 0x81}, /* 16 MHz, 500 kbit/s, 87.5%, SJW 2 */
    .ids = {DR_QUERY_ID, DR_EPS_REQUEST_ID}
};

static uint32_t ms(void) { return (uint32_t)(time_us_64() / 1000); }

static void disarm(bq_fault fault)
{
    mcp_hold_reset();
    can.pending = can.ready = false;
    bq_stop(&peer, fault);
    challenge = 0;
}

/* Only the application can check the pad levels. Verify the interval
 * before startup separately on the isolated fixture. */
static bool check_pins(void)
{
    uint8_t expected = peer.mode == SAFE ? MCP_STBY_HIGH : MCP_RESET_HIGH;
    uint8_t actual = mcp_pin_levels();
    if (actual == expected) return true;
    challenge = 0;
    if (peer.fault == PINS) {
        mcp_hold_reset();
    } else {
        fault_pins = actual;
        disarm(PINS);
    }
    return false;
}

static bool controller_ok(void)
{
    tec = mcp_register(0x1c);
    rec = mcp_register(0x1d);
    eflg = mcp_register(0x2d);
    intf = mcp_register(0x2c);
    /* MERRF can precede every warning threshold. Keep the first snapshot
     * across reset. An overflow seen here never reaches mcp_receive. */
    if (eflg & RX_OVERFLOW) ++can.rx_overflow;
    if (eflg || (intf & (MERRF | ERRIF))) {
        ++bus_errors;
        return false;
    }
    for (unsigned i = 0; i < 3; ++i) cnf[i] = mcp_register(0x2a - i);
    return !memcmp(cnf, profile.cnf, sizeof(cnf)) && !(mcp_register(0x0e) & 0xe0) &&
           (mcp_register(0x0f) & 0xf8) == 8;
}

static void arm(bq_mode mode)
{
    if (peer.mode != SAFE || !check_pins()) return;
    challenge = 0;
    fault_pins = 0;
    tec = rec = eflg = intf = 0;
    memset(cnf, 0, sizeof(cnf));
    if (!mcp_init_filtered(&can, &profile) ||
        mcp_pin_levels() != (MCP_STBY_HIGH | MCP_RESET_HIGH) ||
        !mcp_mode(&can, 0) || !controller_ok() || !stdio_usb_connected() ||
        !bq_arm(&peer, mode)) {
        disarm(SETUP);
        return;
    }
    if (!mcp_standby(false)) {
        fault_pins = mcp_pin_levels();
        disarm(PINS);
        return;
    }
    check_pins();
}

static void service(void)
{
    cf_frame frame;
    if (!check_pins() || peer.mode == SAFE) return;
    if (!controller_ok()) {
        disarm(eflg & RX_OVERFLOW ? OVERFLOW : CONTROLLER);
        return;
    }
    bq_expire(&peer, ms());
    if (peer.mode == SAFE) {
        disarm(NO_FAULT);
        return;
    }
    if (can.pending) {
        uint32_t before = can.tx_ok;
        mcp_poll_tx(&can, ms());
        if (!can.pending) {
            next_us = time_us_64() + 2000;
            bq_sent(&peer, ms(), can.tx_ok != before);
            if (peer.mode == SAFE) {
                disarm(NO_FAULT);
                return;
            }
        }
    }
    bool received = mcp_receive(&can, &frame);
    if (can.rx_overflow || can.rx_bad) {
        /* A second EFLG read in the driver may catch a new overflow.
         * The driver already counted it and cleared its register bits. */
        if (can.rx_overflow) {
            eflg = can.overflow_flags;
            ++bus_errors;
        }
        disarm(can.rx_overflow ? OVERFLOW : CONTROLLER);
        return;
    }
    if (received) bq_receive(&peer, &frame, ms());
    if (time_us_64() >= next_us && bq_next(&peer, &frame, ms())) {
        if ((frame.id != DR_RESPONSE_BASE + DR_EPS_NODE && frame.id != DR_EPS_REPLY_ID) ||
            !mcp_send(&can, &frame)) disarm(TX_FAILED);
    }
    if (peer.mode == SAFE) disarm(NO_FAULT);
}

static void status(void)
{
    uint8_t pins = mcp_pin_levels();
    static const char *const modes[] = {"SAFE", "ACK_ONLY", "EPS_READ_ONLY"};
    static const char *const faults[] = {"none", "setup", "controller", "overflow",
                                         "tx_failed", "deadline", "usb_lost", "pins"};
    const char *mode = peer.mode == SAFE && pins != MCP_STBY_HIGH ?
                       "SAFE_UNVERIFIED" : modes[peer.mode];
    printf("SIMULATED EPS READ ONLY %s %s dirty=%u rev=%u A boot=%08" PRIx32
           " mode=%s fault=%s arm_code=%08" PRIx32 "\n",
           FW_VERSION, FW_GIT, FW_DIRTY, BQ02_REVISION, peer.boot,
           mode, faults[peer.fault], challenge);
    printf("STBY=%u RESET=%u fault_pins=%02x watchdog_reset=%u\n",
           !!(pins & MCP_STBY_HIGH), !!(pins & MCP_RESET_HIGH),
           fault_pins, watchdog_reset);
    printf("ms=%" PRIu32 " origin=%08" PRIx32 " phase=%u req=%" PRIu32
           " reports=%" PRIu32 " repeat=%" PRIu32 " reject=%" PRIu32
           " partial_timeout=%" PRIu32 " omit=%u omitted=%" PRIu32
           " faults=%" PRIu32 "\n", ms(), peer.origin, peer.phase, peer.request,
           peer.reports, peer.repeats, peer.rejected, peer.expired, peer.omit_hello,
           peer.omitted, peer.failures);
    printf("rx=%" PRIu32 " bad=%" PRIu32 " overflow=%" PRIu32 " tx=%" PRIu32
           " failed=%" PRIu32 " timeout=%" PRIu32 " late=%" PRIu32 " bus_errors=%" PRIu32
           " TEC=%u REC=%u EFLG=%02x CANINTF=%02x CNF=%02x/%02x/%02x\n",
           can.rx, can.rx_bad, can.rx_overflow, can.tx_ok, can.tx_fail, can.tx_timeout,
           can.tx_late, bus_errors, tec, rec, eflg, intf, cnf[0], cnf[1], cnf[2]);
}

static void command(const char *line)
{
    if (!strcmp(line, "safe")) disarm(NO_FAULT);
    else if (!check_pins()) {
        status();
        return;
    } else if (!strcmp(line, "omit-hello") && peer.mode == EPS_READ_ONLY &&
             peer.phase == IDLE && !peer.discovery) peer.omit_hello = true;
    else if (!strcmp(line, "status")) {
        /* Single-use operator interlock. An old buffered line cannot rearm
         * after a stop, fault or USB disconnect. */
        if (peer.mode == SAFE && !challenge) challenge = get_rand_32();
    } else {
        char ack[20], eps[20];
        snprintf(ack, sizeof(ack), "ack %08" PRIx32, challenge);
        snprintf(eps, sizeof(eps), "eps %08" PRIx32, challenge);
        if (challenge && peer.mode == SAFE && (!strcmp(line, ack) || !strcmp(line, eps)))
            arm(line[0] == 'a' ? ACK_ONLY : EPS_READ_ONLY);
        else printf("refused\n");
    }
    status();
}

static void poll_console(void)
{
    static char line[32];
    static unsigned used;
    static bool discard;
    if (!stdio_usb_connected()) {
        used = 0;
        discard = false;
        challenge = 0;
        if (peer.mode != SAFE) disarm(USB_LOST);
        return;
    }
    int c = getchar_timeout_us(0);
    if (c < 0) return;
    if (c == '\n' || c == '\r') {
        line[used] = 0;
        if (!discard && used) command(line);
        used = 0;
        discard = false;
    } else if (c < 32 || c > 126 || used >= sizeof(line) - 1) discard = true;
    else line[used++] = (char)c;
}

static void startup(void)
{
    mcp_hold_reset();
    check_pins();
    watchdog_reset = watchdog_caused_reboot();
    stdio_init_all();
    watchdog_enable(500, true);
    /* Random correlation ID as on Y24. Zero locks out arming. */
    peer.boot = get_rand_32();
}

int main(void)
{
    startup();
    while (true) {
        poll_console();
        uint32_t failures = peer.failures;
        service();
        if (peer.failures != failures) status();
        watchdog_update();
        tight_loop_contents();
    }
}
