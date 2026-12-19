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

static const char *quality(d08_quality q)
{
    static const char *const names[] = {"unavailable", "valid", "unqualified", "stale", "read_error"};
    return names[q];
}

static void git_string(const uint8_t *id, char git[41])
{
    for (unsigned i = 0; i < 20; ++i) {
        static const char hex[] = "0123456789abcdef";
        git[2*i] = hex[id[4+i] >> 4];
        git[2*i+1] = hex[id[4+i] & 15];
    }
    git[40] = 0;
}

/* Format only the private queue copy, never the CAN owner's live state. */
static void eps_status(ea_report *report, char *text, size_t capacity)
{
    d08_health *h = &report->eps;
    if (!h->identified) {
        const char msg[] = "D08 EPS_REV_B identity=unavailable health=unavailable\r\n";
        output(msg, sizeof(msg) - 1, sizeof(msg));
        return;
    }
    const uint8_t *id = h->identity;
    char git[41];
    git_string(id, git);
    int size = snprintf(text, capacity, "D08 EPS_REV_B boot=%" PRIu32
        " fw=%u.%u.%u dirty=%u git=%s sample=%" PRIu32 "\r\n",
        ul_u32(id + 24), id[0], id[1], id[2], id[3], git, report->samples[EPS]);
    output(text, size, capacity);
    d08_age(h, ihu_milliseconds());
    if (!report->fresh[EPS] || !d08_live(h)) {
        report->fresh[EPS] = false;
        if (h->received)
            size = snprintf(text, capacity, "D08 live=0 health=historical age_ms=%" PRIu32 "\r\n",
                            h->health_age_ms);
        else size = snprintf(text, capacity, "D08 live=0 health=unavailable\r\n");
        output(text, size, capacity);
        return;
    }
    const d08_source *c = &h->controller;
    size = snprintf(text, capacity, "D08 live=1 age_ms=%" PRIu32 " controller=%s seq=%u"
        " ctrl_age_ms=%" PRIu32 " uptime_ms=%" PRIu32 " reset=%08" PRIx32
        " can=%u tec=%u rec=%u bus_off=%u last_result=%u\r\n",
        h->health_age_ms, quality(c->quality), c->sequence, c->age_ms, h->uptime, h->reset,
        h->can_state, h->tec, h->rec, h->bus_off, h->last_result);
    output(text, size, capacity);
    if (c->quality == D08_VALID) {
        unsigned f = h->flags;
        size = snprintf(text, capacity, "D08 PC15=%u src_fault=%u PA8=%u charger_alert=%u"
            " PD0=%u bms_fault=%u PB15_cmd=%u PD3_released=%u\r\n",
            !!(f & SRC_HIGH), !(f & SRC_HIGH), !!(f & ALERT_HIGH), !(f & ALERT_HIGH),
            !!(f & BMS_HIGH), !(f & BMS_HIGH), !!(f & PB15_ON), !!(f & PD3_RELEASED));
        output(text, size, capacity);
    }
    const char absent[] = "D08 unavailable=payload_readback,contact_currents,rails,rbf,panels,halt,soc\r\n";
    output(absent, sizeof(absent) - 1, sizeof(absent));

    if (h->pack_conflicts) {
        const d08_pack *g = &h->conflicting_gauge;
        size = snprintf(text, capacity, "D08 U7_conflicts=%" PRIu32 " last_seq=%u"
            " disputed_battery=%04x safety=%08" PRIx32 " pf=%08" PRIx32 " operation=%08" PRIx32 "\r\n",
            h->pack_conflicts, h->pack_conflict_seq, g->battery, g->safety, g->permanent, g->operation);
        output(text, size, capacity);
    }
    if (h->adc_conflicts) {
        size = snprintf(text, capacity, "D08 U6_conflicts=%" PRIu32 " last_seq=%u\r\n",
                        h->adc_conflicts, h->adc_conflict_seq);
        output(text, size, capacity);
    }
    const d08_source *s = &h->pack;
    size = snprintf(text, capacity, "D08 U7=%s seq=%u age_ms=%" PRIu32 " read_ms=%" PRIu32
        " commissioned=%u awake=%u\r\n", quality(s->quality), s->sequence,
        s->age_ms, s->read_age_ms, !!(h->flags & PACK_COMMISSIONED), !!(h->flags & PACK_AWAKE));
    output(text, size, capacity);
    if (s->quality == D08_VALID) {
        const d08_pack *g = &h->gauge;
        size = snprintf(text, capacity, "D08 pack_mv=%u group_mv=%u,%u net_ma=%d ts_dC=%d,%d"
            " battery=%04x safety=%08" PRIx32 " pf=%08" PRIx32 " operation=%08" PRIx32
            " discharge_allowed=%u\r\n", g->pack_mv, g->group_mv[0], g->group_mv[1],
            g->net_ma, g->ts_dC[0], g->ts_dC[1], g->battery, g->safety, g->permanent,
            g->operation, h->discharge_allowed);
        output(text, size, capacity);
    }
    s = &h->charger;
    const ltc4162_raw_t *r = &h->raw;
    size = snprintf(text, capacity, "D08 U6=%s seq=%u age_ms=%" PRIu32 " read_ms=%" PRIu32
        " pec=%u\r\n", quality(s->quality), s->sequence, s->age_ms,
        s->read_age_ms, h->charger_pec);
    output(text, size, capacity);
    if (h->status_valid) {
        size = snprintf(text, capacity, "D08 adc=%u chem_cells=%04x state=%04x status=%04x"
            " alerts=%04x,%04x,%04x sys=%04x config=%04x,%04x\r\n",
            r->telemetry_status & 1, r->chem_cells, r->charger_state, r->charge_status,
            r->limit_alerts, r->charger_state_alerts, r->charge_status_alerts,
            r->system_status, r->config_bits, r->charger_config_bits);
        output(text, size, capacity);
    }
    d08_readings v;
    if (d08_convert(h, &v)) {
        size = snprintf(text, capacity, "D08 vin_mv=%" PRId32 " vout_mv=%" PRId32
            " vbat_mv=%" PRId32 " iin_ua=%" PRId32 " ibat_ua=%" PRId32
            " die_mc=%" PRId32 " ntc_raw=%04x\r\n",
            v.vin_mv, v.vout_mv, v.vbat_mv, v.iin_ua, v.ibat_ua, v.die_mc, r->thermistor_voltage);
        output(text, size, capacity);
    }
}

static void radio_status(ea_report *report, char *text, size_t capacity)
{
    const d09_health *radio = &report->radio;
    if (!radio->identified) {
        const char msg[] = "D09 radio identity=unavailable health=unavailable\r\n";
        output(msg, sizeof(msg) - 1, sizeof(msg));
        return;
    }
    const uint8_t *id = radio->identity;
    char git[41];
    git_string(id, git);
    int size = snprintf(text, capacity, "D09 radio boot=%" PRIu32 " fw=%u.%u.%u dirty=%u git=%s\r\n",
                        ul_u32(id + 24), id[0], id[1], id[2], id[3], git);
    output(text, size, capacity);
    uint32_t age = ihu_milliseconds() - report->stamps[RADIO];
    if (!report->fresh[RADIO] || age >= D09_LOSS_MS) {
        report->fresh[RADIO] = false;
        size = snprintf(text, capacity, "D09 live=0 health=%s\r\n",
                        report->samples[RADIO] ? "historical" : "unavailable");
    } else {
        const uint8_t *p = radio->body;
        static const char *const modes[] = {"muted", "receive_only", "fault", "mute_unverified"};
        size = snprintf(text, capacity,
            "D09 live=1 age_ms=%" PRIu32 " Y24=%s fault=%u tx_inhibited=%u checks=%02x"
            " reg3=%02x clock=%02x uptime_ms=%" PRIu32 " cnf=%02x,%02x,%02x"
            " eflg=%02x tec=%u rec=%u rf_queue=%u windows=%u decoded=%" PRIu32
            " rejected=%" PRIu32 " dropped=%" PRIu32 "\r\n",
            age, modes[p[2]], p[29], !!(p[3] & D09_INHIBIT), p[3], p[4], p[5],
            ul_u32(p + 8), p[26], p[27], p[28], p[25], p[6], p[7], p[24],
            ul_u16(p + 30), ul_u32(p + 12), ul_u32(p + 16), ul_u32(p + 20));
    }
    output(text, size, capacity);
}

static void payload_status(ea_report *report, char *text, size_t capacity)
{
    const d12_event *e = &report->stop;
    static const char *const states[] = {
        "idle", "requested", "accepted", "saved_reported", "rejected", "unknown"
    };
    int size = snprintf(text, capacity,
        "D07 stop=%s simulated=%u shutdown=unconfirmed cut=disabled live_build=%u"
        " observe_ms=%u request=%" PRIu32 " peer=%" PRIu32 " submitted_ms=%" PRIu32
        " first_tx_ms=%" PRIu32 " accepted_ms=%" PRIu32 " final_ms=%" PRIu32
        " error=%u operator_review=%u\r\n",
        states[e->outcome], e->simulated, D07_LIVE_STOP, (unsigned)D07_FINAL_MS, e->request,
        e->boot, e->submitted, e->first_tx, e->accepted, e->outcome == REPORTED ? e->reply.stamp : 0,
        e->reply.type == UL_ERROR ? e->reply.data[0] : 0, e->outcome >= REPORTED);
    output(text, size, capacity);
    const d07_health *h = &report->payload;
    if (!h->identified) {
        const char msg[] = "D07 payload identity=unavailable health=unavailable\r\n";
        output(msg, sizeof(msg) - 1, sizeof(msg));
        return;
    }
    const uint8_t *id = h->identity, *p = h->body;
    char git[41];
    git_string(id, git);
    size = snprintf(text, capacity, "D07 payload boot=%" PRIu32 " fw=%u.%u.%u dirty=%u git=%s\r\n",
                    ul_u32(id + 24), id[0], id[1], id[2], id[3], git);
    output(text, size, capacity);
    uint32_t age = ihu_milliseconds() - report->stamps[PAYLOAD];
    if (!report->fresh[PAYLOAD] || age >= D07_STALE_MS || e->outcome != EMPTY) {
        report->fresh[PAYLOAD] = false;
        size = snprintf(text, capacity, "D07 live=0 health=%s\r\n",
                        report->samples[PAYLOAD] ? "historical" : "unavailable");
    } else if (p[0] == 1) {
        size = snprintf(text, capacity, "D07 live=1 layout=1 status_only=1 profile=%u"
                        " uptime_ms=%" PRIu32 " age_ms=%" PRIu32 "\r\n", p[3], ul_u32(p+8), age);
    } else {
        uint32_t flags = ul_u32(p+12);
        char temp[16] = "unavailable", space[16] = "unavailable";
        if (ul_u16(p+24) != 0x8000) snprintf(temp, sizeof(temp), "%d", (int16_t)ul_u16(p+24));
        if (ul_u32(p+16) != UINT32_MAX) snprintf(space, sizeof(space), "%" PRIu32, ul_u32(p+16));
        size = snprintf(text, capacity,
            "D07 live=1 layout=2 age_ms=%" PRIu32 " state=%u profile=%u uptime_ms=%" PRIu32
            " flags=%03x cameras=%u storage=%u worker=%u capture=%u writes=%u hot=%u"
            " verified_7W=%u simulated=%u stop_enabled=%u free_MiB=%s done=%" PRIu32
            " temp_dC=%s fault=%u\r\n", age, p[2], p[3], ul_u32(p+8), (unsigned)flags,
            !!(flags & D07_CAMERAS), !!(flags & D07_STORAGE), !!(flags & D07_WORKER),
            !!(flags & D07_CAPTURE), !!(flags & D07_WRITES), !!(flags & D07_HOT),
            !!(flags & D07_PROFILE_7W), d07_simulated(h), d07_can_stop(h), space,
            ul_u32(p+20), temp, ul_u16(p+26));
    }
    output(text, size, capacity);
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
        payload_status(&view.report, text, sizeof(text));
        eps_status(&view.report, text, sizeof(text));
        static const char *const holds[] = {
            "none_in_fixture", "controller", "fault_input", "pack", "charger_status",
            "charger_idle", "charger_adc"
        };
        size = snprintf(text, sizeof(text),
            "D08 switch=inhibited physical=read_only limits=unset cut_delay=unset sensor_hold=%s\r\n",
            report->fresh[EPS] ? holds[d08_sensor_hold(&report->eps, false)] : "session");
        output(text, size, sizeof(text));
        radio_status(&view.report, text, sizeof(text));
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
    uint32_t last_check = ihu_milliseconds(), last_health = last_check;
    char line[24];
    size_t used = 0;
    for (;;) {
        uint32_t now = ihu_milliseconds();
        ea_state previous = node.state;
        uint8_t pending = node.pending;
        uint8_t inventory = node.observation.state;
        uint32_t observed = node.observation.boot;
        d12_outcome stop = ea_stop_state();
        ea_poll(&node, now);
        if (stop != ea_stop_state()) publish(&node);
        if (ea_health_selected() && now - last_health >= PERIOD_MS) {
            last_health = now;
            publish(&node);
        }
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
                    if (!strcmp(line, "probe eps")) ea_send_probe(&node, DR_EPS_NODE, now);
                    if (!strcmp(line, "probe radio")) ea_send_probe(&node, DR_COMMS_NODE, now);
                    if (!strcmp(line, "payload ready")) ea_payload(&node, true);
                    if (!strcmp(line, "payload unready")) ea_payload(&node, false);
                    if (!strcmp(line, "probe payload")) ea_send_probe(&node, DR_PAYLOAD_NODE, now);
                    if (!strcmp(line, "payload stop")) ea_stop(&node, false, ihu_milliseconds());
                    if (!strcmp(line, "payload stop live")) ea_stop(&node, true, ihu_milliseconds());
                    if (!strcmp(line, "payload recover")) ea_recover(&node);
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
