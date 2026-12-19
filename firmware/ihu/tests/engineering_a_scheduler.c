/* Exercise the Engineering A entry point and tasks. Replace board I/O only. */
#include "board.h"
#include "stm32_board.h"
#include "FreeRTOS.h"
#include "task.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>

static bool held, started, monitor, stall;
static unsigned sent, feeds, holds;
static d12 scheduler;
static const char *input = "probe eps\n"; /* buffered before assignment check */
static char capture[16384];
static size_t used;

void ea_hold_tx(void) { held = true; holds++; }
void ihu_board_init(void)
{
    assert(held);
    monitor = getenv("EA_TEST_MONITOR") != NULL;
    stall = getenv("EA_TEST_STALL") != NULL;
}
void ihu_watchdog_start(void) { started = true; }
void ihu_watchdog_feed(void) { feeds++; }
uint32_t ihu_milliseconds(void) { return (uint32_t)xTaskGetTickCount(); }
uint32_t ihu_reset_reason(void) { return 42; }
uint32_t ihu_console_losses(void) { return 0; }
_Noreturn void ihu_board_reset(uint32_t reason)
{
    assert(stall && holds >= 2 && reason == 0x49485506u && feeds);
    _Exit(106);
}

void ihu_device_id(char *id, size_t size) { snprintf(id, size, "0123456789abcdeffedcba98"); }

void ea_board_start(ea_node *n)
{
    assert(held && started);
    *n = (ea_node){.state = monitor ? EA_MONITOR : EA_SAFE, .position = monitor ? 2 : 1,
                   .primary = 1, .assembly = 42, .revision = 1, .boot = monitor ? 0x1800 : 0x1000};
    d12_init(&scheduler, n, ihu_milliseconds());
}

int ihu_console_read(void) { return *input ? (unsigned char)*input++ : -1; }
size_t ihu_console_write(const char *data, size_t size)
{
    if (stall) vTaskDelay(pdMS_TO_TICKS(1500));
    if (size > 32) size = 32;
    assert(size + used < sizeof(capture));
    memcpy(capture + used, data, size);
    used += size;
    capture[used] = 0;
    return size;
}

bool ea_send_probe(ea_node *n, uint8_t peer, uint32_t now)
{
    return d12_probe(&scheduler, n, peer, now);
}

void ea_payload(ea_node *n, bool ready) { d12_payload_ready(&scheduler, n, ready); }
void ea_snapshot(ea_report *report) { report->queued = scheduler.probe; }

static bool transmit(const ea_node *n, d12_route r, const cf_frame *f)
{
    assert(!monitor && ea_allowed(n, f) && r == DISCOVERY && f->data[1] == 2 && f->id == 0x700);
    assert(ihu_milliseconds() >= 750);
    sent++;
    return true;
}

void ea_poll(ea_node *n, uint32_t now)
{
    static unsigned phase;
    if (scheduler.discovery_tx) d12_confirm(&scheduler, n, DISCOVERY, now, true);
    d12_tick(&scheduler, n, now, transmit);
    assert(n->state == (monitor ? EA_MONITOR : EA_SAFE));
    if (!phase && now >= 50) {
        assert(!sent && !*input);
        input = "can normal\nrole primary\nuhf heartbeat\nprobe eps\t\n"
                "abcdefghijklmnopqrstuvwxyzprobe eps\noutput uhf_telem on\n";
        phase++;
    } else if (phase == 1 && now >= 150) {
        assert(!sent && !*input);
        input = "probe radio\r\nprobe eps\n";
        phase++;
    } else if (phase == 2 && now >= 1900) {
        assert(!stall && !*input && feeds >= 10 && !n->pending);
        assert(sent == (monitor ? 0u : 1u));
        assert(strstr(capture, "D12 stop") && strstr(capture, "D12 discovery"));
        assert(strstr(capture, monitor ? "state=MONITOR" : "state=SAFE"));
        assert(strstr(capture, "reset=0000002a") && strstr(capture, "git=1234567"));
        _Exit(0);
    }
}
