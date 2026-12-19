#pragma once
#include "authority.h"
#include "eps_health.h"
#include "radio_health.h"
#include "payload_health.h"
#ifdef D08_POWER_SIM
#include "eps_power.h"
#endif

/* Ordered by service priority. Discovery is never fragmented. */
typedef enum { STOP, EPS, RADIO, PAYLOAD, DISCOVERY, OTHER, ROUTES } d12_route;
enum {
    STOP_TX = 0x690, STOP_RX = 0x691, EPS_TX = DR_EPS_REQUEST_ID, EPS_RX = DR_EPS_REPLY_ID,
    EPS_HEALTH = 0xa0, EPS_REPORT, EPS_SWITCH, EPS_SWITCH_REPLY,
    STOP_REQUEST, STOP_ACCEPT, STOP_SAVED, RADIO_HEALTH = D09_QUERY, RADIO_REPORT = D09_REPLY,
    BODY_LIMIT = 128, WIRE_LIMIT = BODY_LIMIT + UL_HEADER + 4,
    SHORT_MS = 250, CAMERA_MS = 12000, STOP_FIRST_MS = 10,
    PERIOD_MS = 1000, PACING_MS = 2, PROBE_WINDOW_MS = 50,
    FRAME_MS = 50, CANCEL_MS = 2, POLL_FAILURES = 3,
    CONTROL_FRAMES = 16, ROUTINE_FRAMES = 48
};

typedef struct {
    uint32_t sent, received, invalid, duplicates, dropped, busy, skipped;
    uint32_t timeout, missed, errors, rejected, complete;
    uint8_t high_water;
} d12_stats;

typedef struct {
    uint32_t boot, request, stamp;
    uint8_t type, size, data[BODY_LIMIT];
} d12_sample;

typedef enum { FREE, SENDING, WAIT_REPLY, WAIT_SAVED } d12_phase;
typedef struct {
    cf_reader reader;
    uint8_t wire[WIRE_LIMIT];
    uint8_t length, index, type;
    uint32_t release, request, boot, next_tx, submitted, accepted_at;
    d12_phase phase;
    bool pending_tx, boot_conflict, simulated;
} d12_transaction;

typedef enum { EMPTY, RUNNING, ACCEPTED, REPORTED, REJECTED, UNKNOWN } d12_outcome;
typedef struct {
    d12_outcome outcome;
    bool simulated;
    uint32_t request, boot, submitted, first_tx, accepted;
    d12_sample reply;
} d12_event;

typedef struct {
    dr_status inventory;
    bool session, fresh, needs_probe;
    uint8_t failures;
    uint32_t next_poll;
    d12_sample latest;
} d12_peer;

typedef struct {
    uint32_t times[186]; /* saturate at the first frame over the larger limit */
    unsigned count, head, peak;
    uint32_t excess;
} d12_window;

typedef struct {
    cf_frame frame;
    uint32_t arrival;
} d12_received;

/* Single producer (CAN interrupt), single consumer (CAN owner). */
typedef struct {
    volatile uint8_t head, tail, high_water;
    uint8_t limit; /* consumer snapshot, independent of the live ISR head */
    volatile uint32_t lost[ROUTES];
} d12_ring;
typedef struct {
    d12_ring control, routine;
    d12_received stop[CONTROL_FRAMES], other[ROUTINE_FRAMES];
    bool captured;
    volatile bool fault;
} d12_rx;

typedef struct {
    uint32_t (*clock_ms)(void); /* live time, or explicit timestamps in deterministic tests */
    d12_transaction tx[DISCOVERY];
    d12_peer peer[DISCOVERY]; /* STOP shares the payload session */
    d12_stats stats[ROUTES];
    d12_window routine, burst;
    d12_event stop, camera;
#ifdef D08_POWER_SIM
    d08_power power;
    d12_event power_event;
#endif
    d08_health eps;
    d09_health radio;
    d07_health payload;
    uint32_t origin, sequence, slot, last_discovery, probe_end;
    uint8_t probe;
    bool discovery_tx, confirmed, stopping;
} d12;

/* Driver returns true only after admission. A completion or loss must be
 * reported before another fragment on that route can be submitted. */
typedef bool (*d12_send)(const ea_node *, d12_route, const cf_frame *);
void d12_init(d12 *s, const ea_node *n, uint32_t now);
void d12_fault(d12 *s);
void d12_bus_error(d12 *s, uint32_t now);
void d12_payload_ready(d12 *s, ea_node *n, bool ready);
bool d12_probe(d12 *s, const ea_node *n, uint8_t node, uint32_t now);
void d12_tick(d12 *s, ea_node *n, uint32_t now, d12_send send);
void d12_confirm(d12 *s, ea_node *n, d12_route route, uint32_t now, bool success);
bool d12_admissible(const d12 *s, const ea_node *n, d12_route route, uint32_t now);
void d12_capture(d12 *s, d12_rx *rx);
void d12_push(d12_rx *rx, const cf_frame *frame, uint32_t arrival);
bool d12_drain(d12 *s, ea_node *n, d12_rx *rx, uint32_t now);

bool d12_stop(d12 *s, const ea_node *n, uint32_t now);
bool d12_recover(d12 *s, const ea_node *n);
/* Camera integration simulator only. Never admitted by the STM32. */
bool d12_camera(d12 *s, const ea_node *n, uint32_t now);
bool d12_camera_recorded(d12 *s, uint32_t request);

#ifdef D08_POWER_SIM
d08_reason d08_request(d12 *s, const ea_node *n, uint8_t target,
                       const d08_release *release, uint32_t now);
bool d08_recorded(d12 *s, uint32_t request);
bool d08_admissible(const d12 *s, const ea_node *n, uint32_t now);
void d08_observe(d12 *s, const uint8_t report[D08_SIZE]);
void d08_lost(d12 *s);
void d08_complete(d12 *s, const ul_packet *reply, uint32_t now);
#endif
