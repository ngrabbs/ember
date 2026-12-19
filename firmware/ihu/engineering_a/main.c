#include "board.h"
#include "stm32_board.h"
#include "build_identity.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include <stdio.h>
#include <inttypes.h>

/* Only the CAN owner touches the controller or the live authority state.
 * UART backpressure can delay a diagnostic snapshot, never the CAN worker. */
static StaticQueue_t snapshot_control;
typedef struct { ea_node node; ea_report report; } snapshot;
static uint8_t snapshot_data[sizeof(snapshot)];
static QueueHandle_t snapshots;
static StaticTask_t can_task, console_task;
static TaskHandle_t can_handle;
static StackType_t can_stack[1280], console_stack[1280];
static volatile uint32_t idle_progress, console_progress;

void ihu_runtime_panic(unsigned reason)
{
    ea_hold_tx();
    ihu_board_reset(0x49485500u | reason);
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    ihu_runtime_panic(2);
}

void vApplicationIdleHook(void) { idle_progress = ihu_milliseconds(); }

static void output(const char *text, int size, size_t capacity)
{
    if (size <= 0 || (size_t)size >= capacity) return;
    for (size_t pos = 0; pos < (size_t)size;) {
        size_t written = ihu_console_write(text + pos, (size_t)size - pos);
        if (!written) break;
        console_progress = ihu_milliseconds();
        pos += written;
        vTaskDelay(1);
    }
}

static void diagnostics(void *arg)
{
    (void)arg;
    char uid[IHU_DEVICE_ID_SIZE];
    ihu_device_id(uid, sizeof(uid));
    for (;;) {
        snapshot view;
        console_progress = ihu_milliseconds();
        if (xQueueReceive(snapshots, &view, pdMS_TO_TICKS(50)) != pdPASS) continue;
        const ea_node n = view.node;
        const ea_report *report = &view.report;
        static const char *const states[] = {"SILENT", "MONITOR", "SAFE"};
        static const char *const faults[] = {
            "none", "record", "uid", "journal", "clock", "can", "bus", "ecc", "nmi"
        };
        char text[512];
        uint32_t age = ihu_milliseconds() - n.last_rx;
        int size = snprintf(text, sizeof(text),
            "D04 uid=%s assembly=%" PRIu32 " revision=%" PRIu32 " node=%u primary=%u "
            "state=%s fault=%s boot=%" PRIu32 " reset=%08" PRIx32 " fw=%s git=%s dirty=%u "
            "rx=%" PRIu32 " last_id=%03x rx_age_ms=%" PRIu32 " "
            "nonce=%u pending=%u inventory=%s observed_boot=%" PRIu32
            " seen_ms=%" PRIu32 " observed_nonce=%u uart_losses=%" PRIu32 " stack_free_words=%u/%u\r\n",
            uid, n.assembly, n.revision, n.position, n.primary, states[n.state], faults[n.fault],
            n.boot, ihu_reset_reason(), FW_VERSION, FW_GIT, FW_DIRTY,
            n.received, n.last_id, age, n.nonce, n.pending, dr_states[n.observation.state],
            n.observation.boot, n.observation.last_seen, n.observed_nonce, ihu_console_losses(),
            (unsigned)uxTaskGetStackHighWaterMark(can_handle),
            (unsigned)uxTaskGetStackHighWaterMark(NULL));
        output(text, size, sizeof(text));
        size = snprintf(text, sizeof(text),
            "D12 queued=%u ready=%u peak_1s=%u peak_100ms=%u excess=%" PRIu32 "/%" PRIu32 "\r\n",
            report->queued, n.payload_ready, report->routine_peak, report->burst_peak,
            report->routine_excess, report->burst_excess);
        output(text, size, sizeof(text));
        static const char *const routes[] = {"stop", "eps", "radio", "payload", "discovery", "other"};
        for (unsigned r = STOP; r < ROUTES; ++r) {
            const d12_stats *st = &report->stats[r];
            size = snprintf(text, sizeof(text),
                "D12 %s boot=%" PRIu32 " sample=%" PRIu32 " at_ms=%" PRIu32 " fresh=%u"
                " tx=%" PRIu32 " rx=%" PRIu32 " high=%u drops=%" PRIu32 " bad=%" PRIu32
                " dup=%" PRIu32 " busy=%" PRIu32 " skip=%" PRIu32 " timeout=%" PRIu32
                " missed=%" PRIu32 " errors=%" PRIu32 " reject=%" PRIu32 " ok=%" PRIu32 "\r\n",
                routes[r], report->boots[r], report->samples[r], report->stamps[r], report->fresh[r],
                st->sent, st->received, st->high_water, st->dropped, st->invalid, st->duplicates,
                st->busy, st->skipped, st->timeout, st->missed, st->errors, st->rejected, st->complete);
            output(text, size, sizeof(text));
        }
    }
}

static void publish(const ea_node *node)
{
    snapshot view = {.node = *node};
    ea_snapshot(&view.report);
    if (xQueueOverwrite(snapshots, &view) != pdPASS) ihu_runtime_panic(1);
}

static void service(void *arg)
{
    (void)arg;
    ea_node node;
    ea_board_start(&node);
    /* Discard input received while validating the assignment. */
    bool discard = false;
    int byte;
    while ((byte = ihu_console_read()) >= 0) discard = byte != '\r' && byte != '\n';
    publish(&node);
    uint32_t last_check = ihu_milliseconds();
    char line[24];
    size_t used = 0;
    for (;;) {
        uint32_t now = ihu_milliseconds();
        ea_state previous = node.state;
        uint8_t pending = node.pending;
        uint8_t inventory = node.observation.state;
        uint32_t observed = node.observation.boot;
        ea_poll(&node, now);
        if (previous != node.state || pending != node.pending || inventory != node.observation.state ||
            observed != node.observation.boot) publish(&node);
        /* No command can set a role, set normal mode or submit arbitrary frames.
         * Any other line (including a legacy command) only requests status. */
        for (unsigned i = 0; i < 16; i++) {
            int c = ihu_console_read();
            if (c < 0) break;
            if (c == '\n' || c == '\r') {
                if (!discard && used) {
                    line[used] = '\0';
                    if (!strcmp(line, "probe eps")) ea_send_probe(&node, 1, now);
                    if (!strcmp(line, "probe radio")) ea_send_probe(&node, DR_COMMS_NODE, now);
                    if (!strcmp(line, "payload ready")) ea_payload(&node, true);
                    if (!strcmp(line, "payload unready")) ea_payload(&node, false);
                    if (!strcmp(line, "probe payload")) ea_send_probe(&node, DR_PAYLOAD_NODE, now);
                }
                if (discard || used) publish(&node);
                used = 0;
                discard = false;
            } else if (c < 32 || c > 126 || used == sizeof(line) - 1) {
                discard = true;
            } else if (!discard) {
                line[used++] = (char)c;
            }
        }
        if (now - last_check >= 100) {
            /* CAN task progress is implicit here. Peers need not be online. */
            if (now - idle_progress > 500 || now - console_progress > 500) ihu_runtime_panic(6);
            ihu_watchdog_feed();
            last_check = now;
        }
        vTaskDelay(1);
    }
}

int main(void)
{
    ea_hold_tx();
    ihu_board_init();
    ihu_watchdog_start();
    snapshots = xQueueCreateStatic(1, sizeof(snapshot), snapshot_data, &snapshot_control);
    configASSERT(snapshots);
    can_handle = xTaskCreateStatic(service, "can", 1280, NULL, 4, can_stack, &can_task);
    configASSERT(can_handle);
    if (!xTaskCreateStatic(diagnostics, "uart", 1280, NULL, 2, console_stack, &console_task))
        ihu_runtime_panic(1);
    vTaskStartScheduler();
    ihu_runtime_panic(7);
}
