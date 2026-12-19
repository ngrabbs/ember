#include "traffic.h"
#include <stdatomic.h>

static const uint16_t request_id[] = {STOP_TX, EPS_TX, CF_IHU_ID, CF_PAYLOAD_REQUEST_ID};
static const uint16_t reply_id[] = {STOP_RX, EPS_RX, CF_COMMS_ID, CF_PAYLOAD_REPLY_ID};
static const uint8_t polls[] = {0, EPS_HEALTH, RADIO_HEALTH, PL_STATUS};

static d12_route peer_route(uint8_t node)
{
    switch (node) {
    case DR_EPS_NODE: return EPS;
    case DR_COMMS_NODE: return RADIO;
    case DR_PAYLOAD_NODE: return PAYLOAD;
    default: return ROUTES;
    }
}

static d12_route incoming(uint16_t id)
{
    for (unsigned i = 0; i < DISCOVERY; ++i)
        if (reply_id[i] == id) return (d12_route)i;
    if (id == DR_QUERY_ID || id == 0x701 || id == 0x702 || id == 0x704) return DISCOVERY;
    return OTHER; /* include unrelated traffic in bus load, never dispatch */
}

static bool due(uint32_t now, uint32_t release)
{
    return (int32_t)(now - release) >= 0;
}

/* The CAN worker can be interrupted between sampling TIM2 and handling
 * a frame. Never assign a validation time earlier than its RX timestamp. */
static uint32_t current(const d12 *s, uint32_t floor)
{
    uint32_t live = s->clock_ms ? s->clock_ms() : floor;
    return due(live, floor) ? live : floor;
}

static void age(d12_window *w, uint32_t now, unsigned ms, unsigned capacity)
{
    while (w->count && due(now, w->times[w->head] + ms)) {
        w->head = (w->head + 1) % capacity;
        w->count--;
    }
}

static void record(d12_window *w, uint32_t now, unsigned ms, unsigned capacity)
{
    age(w, now, ms, capacity);
    if (w->count == capacity) {
        w->head = (w->head + 1) % capacity;
        w->count--;
    }
    w->times[(w->head + w->count++) % capacity] = now;
    if (w->count > w->peak) w->peak = w->count;
    if (w->count == capacity) w->excess++;
}

static void account(d12 *s, d12_route r, uint32_t now)
{
    record(&s->burst, now, 100, 75);
    if (r != STOP) record(&s->routine, now, 1000, 186);
}

void d12_bus_error(d12 *s, uint32_t now)
{
    /* Charge each observed protocol-error indication conservatively.
     * Multiple errors can coalesce in IR. Qualify with an external trace. */
    s->stats[OTHER].errors++;
    account(s, OTHER, now);
}

static bool loaded(const d12 *s)
{
    return s->routine.count >= 185 || s->burst.count >= 74;
}

void d12_init(d12 *s, const ea_node *n, uint32_t now)
{
    *s = (d12){.origin = n->boot, .slot = now + 750};
    for (unsigned r = EPS; r <= PAYLOAD; ++r)
        s->peer[r].next_poll = now + (r - EPS) * 250;
}

static void finish(d12 *s, d12_route r)
{
    d12_transaction *t = &s->tx[r];
    if (r == STOP && (s->stop.outcome == RUNNING || s->stop.outcome == ACCEPTED))
        s->stop.outcome = UNKNOWN;
    if (r == PAYLOAD && s->camera.outcome == RUNNING) s->camera.outcome = UNKNOWN;
    *t = (d12_transaction){0};
}

static void suspend_peer(d12 *s, d12_route r)
{
#ifdef D08_POWER_SIM
    if (r == EPS) d08_lost(s);
    if (r == PAYLOAD && s->power.stop_request)
        s->power.cycle = s->power.stop_request = 0;
#endif
    if (r == PAYLOAD) {
        finish(s, STOP);
        s->payload.identified = false;
    }
    if (r == RADIO) s->radio.identified = false;
    if (r == EPS) s->eps.identified = s->eps.poll_ok = false;
    finish(s, r);
    d12_peer *p = &s->peer[r];
    p->session = false;
    p->fresh = false;
    p->needs_probe = true;
}

/* A sample is historical evidence. It must never grant permission after
 * loss, nor make the next session fresh before its first valid report. */
static void invalidate(d12 *s, d12_route r)
{
    suspend_peer(s, r);
    s->peer[r].latest = (d12_sample){0};
    if (r == EPS) s->eps = (d08_health){0};
    if (r == RADIO) s->radio = (d09_health){0};
    if (r == PAYLOAD) s->payload = (d07_health){0};
}

static void fail_transaction(d12 *s, d12_route r)
{
    const d12_transaction *t = &s->tx[r];
#ifdef D08_POWER_SIM
    if (r == EPS && t->type == EPS_SWITCH) {
        suspend_peer(s, EPS); /* unknown outcome, force read-only reconciliation */
        return;
    }
    if (r == EPS && t->type == EPS_HEALTH) d08_lost(s);
#endif
    if (((r == RADIO || r == PAYLOAD) && t->type == UL_HELLO) ||
        t->type == UL_FIRMWARE_INFO) {
        /* The peer may have consumed its one HELLO even if we missed
         * the ACK. Require explicit discovery before starting over. */
        suspend_peer(s, r);
        return;
    }
    if (r != STOP && t->type == polls[r]) {
        d12_peer *p = &s->peer[r];
        p->fresh = false;
        if (r == EPS) s->eps.poll_ok = false;
        if (t->boot_conflict || ++p->failures >= POLL_FAILURES) {
            suspend_peer(s, r);
            return;
        }
    }
    finish(s, r);
}

void d12_fault(d12 *s)
{
    for (unsigned r = EPS; r <= PAYLOAD; ++r) invalidate(s, (d12_route)r);
    s->probe = 0;
    s->discovery_tx = false;
    s->origin = 0; /* only a new startup can bind a scheduler again */
}

void d12_payload_ready(d12 *s, ea_node *n, bool ready)
{
    if (!ea_primary(n) || n->boot != s->origin || (ready && s->stopping)) return;
    n->payload_ready = ready;
    if (!ready && n->pending == DR_PAYLOAD_NODE) n->pending = 0;
    if (!ready) {
        if (s->probe == DR_PAYLOAD_NODE) s->probe = 0;
        invalidate(s, PAYLOAD);
    }
}

static bool primary(const d12 *s, const ea_node *n)
{
    return ea_primary(n) && s->origin == n->boot;
}

static void advance_slot(d12 *s, uint32_t now)
{
    if (!due(now, s->slot + PROBE_WINDOW_MS)) return;
    uint32_t elapsed = 1 + (now - s->slot - PROBE_WINDOW_MS) / PERIOD_MS;
    s->slot += elapsed * PERIOD_MS;
    if (s->probe) s->stats[DISCOVERY].skipped++;
    s->probe = 0;
}

bool d12_probe(d12 *s, const ea_node *n, uint8_t node, uint32_t now)
{
    advance_slot(s, now);
    if (!primary(s, n) || peer_route(node) == ROUTES || s->probe || s->stopping ||
        (node == DR_PAYLOAD_NODE && !n->payload_ready) || n->pending || s->discovery_tx ||
        n->nonce == UINT16_MAX || (n->nonce && now - n->last_probe < 2000)) {
        s->stats[DISCOVERY].busy++;
        return false;
    }
    s->probe = node;
    return true;
}

static bool begin(d12 *s, d12_route r, uint8_t type, uint32_t release)
{
    d12_transaction *t = &s->tx[r];
    const d12_peer *p = &s->peer[r == STOP ? PAYLOAD : r];
    if (t->phase != FREE || !p->inventory.boot || s->sequence == UINT32_MAX ||
        (!p->session && type != UL_HELLO)) return false;

    ul_packet packet = {.version = UL_VERSION, .sender = s->origin, .origin = s->origin,
                        .request = ++s->sequence, .type = type};
    switch (type) {
    case EPS_HEALTH: case RADIO_HEALTH: case STOP_REQUEST:
        packet.size = 4;
        ul_p32(packet.payload, p->inventory.boot);
        break;
    case UL_HELLO: case UL_FIRMWARE_INFO: case PL_STATUS: case PL_FIRE_CHECK:
        break;
    default: return false; /* includes EPS switch and RF requests */
    }
    *t = (d12_transaction){.type = type, .request = packet.request, .boot = p->inventory.boot,
                           .phase = SENDING, .release = release, .next_tx = release};
    t->length = (uint8_t)ul_encode(&packet, t->wire);
    return true;
}

static bool job(d12 *s, const ea_node *n, d12_route r, d12_event *event, uint32_t now)
{
    const d12_peer *p = &s->peer[PAYLOAD];
    /* The host camera stress fixture occupies the routine channel for
     * up to 12 s. No camera request is admitted on the board. */
    bool stress = r == STOP && s->camera.outcome == RUNNING && d07_simulated(&s->payload) &&
                  s->tx[PAYLOAD].type == PL_FIRE_CHECK && s->camera.boot == p->inventory.boot;
    if (!primary(s, n) || !n->payload_ready ||
        (!stress && (!p->fresh || now - p->latest.stamp >= D07_STALE_MS)) ||
        s->stopping || event->outcome != EMPTY ||
        (r != STOP && loaded(s)) ||
        !begin(s, r, r == STOP ? STOP_REQUEST : PL_FIRE_CHECK, now)) {
        s->stats[r].busy++;
        return false;
    }
    *event = (d12_event){.outcome = RUNNING, .request = s->sequence,
                         .submitted = now, .boot = s->tx[r].boot};
    return true;
}

bool d12_camera(d12 *s, const ea_node *n, uint32_t now)
{
    return job(s, n, PAYLOAD, &s->camera, now);
}

bool d12_camera_recorded(d12 *s, uint32_t request)
{
    if (!request || request != s->camera.request || s->camera.outcome == RUNNING) return false;
    s->camera = (d12_event){0};
    return true;
}

bool d12_stop(d12 *s, const ea_node *n, uint32_t now)
{
    if (!d07_can_stop(&s->payload) ||
        ul_u32(s->payload.body + 4) != s->peer[PAYLOAD].inventory.boot) return false;
    if (!job(s, n, STOP, &s->stop, now)) return false;
    s->stop.simulated = s->tx[STOP].simulated = d07_simulated(&s->payload);
#ifdef D08_POWER_SIM
    /* A retained STOP from another power cycle must never authorize OFF. */
    if (s->power.cycle && s->power.synced && s->stop.simulated &&
        s->stop.boot != s->power.last_payload_boot && (s->eps.flags & PB15_ON)) {
        s->power.stop_request = s->stop.request;
        s->power.last_payload_boot = s->stop.boot;
    }
#endif
    s->stopping = true;
    s->probe = 0;
    /* Never send more fragments of a partially issued camera request.
     * A fully issued job can still report its result independently. */
    d12_transaction *t = &s->tx[PAYLOAD];
    if (!t->pending_tx && (t->phase == SENDING || t->type == PL_STATUS)) finish(s, PAYLOAD);
    return true;
}

bool d12_recover(d12 *s, const ea_node *n)
{
    if (!primary(s, n) || n->payload_ready || !s->stopping || s->tx[STOP].phase != FREE ||
        s->stop.outcome < REPORTED) return false;
    s->stopping = false;
    s->stop = (d12_event){0};
    return true; /* Still unready. Discovery, identity and health must start over. */
}

static bool expired(d12_route r, const d12_transaction *t, uint32_t now)
{
    if (t->phase == FREE) return false;
    uint32_t elapsed = now - t->release;
    if (t->phase == WAIT_SAVED) return now - t->accepted_at >= D07_FINAL_MS;
    if (t->pending_tx && now - t->submitted >= FRAME_MS) return true;
    if (r == STOP && !t->index && elapsed > STOP_FIRST_MS) return true;
    return elapsed >= (t->type == PL_FIRE_CHECK ? CAMERA_MS : SHORT_MS);
}

static void timeout(d12 *s, d12_route r)
{
    s->stats[r].missed++;
    s->stats[r].timeout++;
    fail_transaction(s, r);
}

static void poll_peer(d12 *s, const ea_node *n, d12_route r, uint32_t now)
{
    d12_peer *p = &s->peer[r];
    dr_age(&p->inventory, now);
    if (r == EPS) {
        d08_age(&s->eps, now);
        if (s->eps.health_age_ms >= EPS_STALE_MS) p->fresh = false;
#ifdef D08_POWER_SIM
        if (s->power.baseline && (!d08_live(&s->eps) || s->eps.controller.quality != D08_VALID)) {
            if (s->tx[EPS].type == EPS_SWITCH) suspend_peer(s, EPS);
            else d08_lost(s);
        }
#endif
    }
    if (r == RADIO && p->fresh && now - p->latest.stamp >= D09_LOSS_MS) p->fresh = false;
    if (r == PAYLOAD && p->fresh && now - p->latest.stamp >= D07_STALE_MS) p->fresh = false;
    if (!due(now, p->next_poll)) return;
    uint32_t release = p->next_poll;
    uint32_t slots = 1 + (now - release) / PERIOD_MS;
    p->next_poll += slots * PERIOD_MS;
    if (p->needs_probe || (p->inventory.state != DR_ONLINE && !p->session)) return;
    if (r == PAYLOAD && (!n->payload_ready || s->stopping)) return;
    s->stats[r].skipped += slots - 1;
    release += (slots - 1) * PERIOD_MS;
    uint8_t next = p->session ? polls[r] : UL_HELLO;
    if (p->session && ((r == EPS && !s->eps.identified) || (r == RADIO && !s->radio.identified) ||
                       (r == PAYLOAD && !s->payload.identified)))
        next = UL_FIRMWARE_INFO;
    if (now - release >= SHORT_MS || (n->pending && peer_route(n->pending) == r) ||
        !begin(s, r, next, release))
        s->stats[r].skipped++;
}

bool d12_admissible(const d12 *s, const ea_node *n, d12_route r, uint32_t now)
{
    if (!primary(s, n)) return false;
    if (r == DISCOVERY)
        return now - s->slot < PROBE_WINDOW_MS && !s->stopping &&
               (s->probe != DR_PAYLOAD_NODE || n->payload_ready);
    if (r >= DISCOVERY) return false;
    const d12_transaction *t = &s->tx[r];
    const d12_peer *p = &s->peer[r == STOP ? PAYLOAD : r];
    if ((r == PAYLOAD || r == STOP) && !n->payload_ready) return false;
    if (r == PAYLOAD && s->stopping) return false;
    if (r == PAYLOAD && t->type == PL_STATUS && !s->payload.identified) return false;
    if (r == STOP && (!s->stopping || !d07_can_stop(&s->payload) ||
                      t->simulated != d07_simulated(&s->payload))) return false;
    if (r == EPS && t->type == EPS_HEALTH && !s->eps.identified) return false;
    if (t->type == EPS_SWITCH) {
#ifdef D08_POWER_SIM
        if (r != EPS || !d08_admissible(s, n, now)) return false;
#else
        return false;
#endif
    }
    if (r == RADIO && t->type == RADIO_HEALTH && !s->radio.identified) return false;
    return t->phase == SENDING && !t->pending_tx && !expired(r, t, now) &&
           t->boot == p->inventory.boot && (p->session || t->type == UL_HELLO);
}

static void discover(d12 *s, ea_node *n, uint32_t now, d12_send send)
{
    now = current(s, now);
    if (!d12_admissible(s, n, DISCOVERY, now)) return;
    if ((s->confirmed && now - s->last_discovery < 2000) ||
        !s->probe || loaded(s) || s->stopping || s->discovery_tx ||
        (s->probe == DR_PAYLOAD_NODE && !n->payload_ready) ||
        (n->received && now - n->last_rx < PACING_MS)) return;
    for (unsigned r = STOP; r < DISCOVERY; ++r)
        if (s->tx[r].phase != FREE) return;
    ea_node candidate = *n;
    cf_frame f;
    if (!ea_probe(&candidate, s->probe, now, &f) || !ea_allowed(&candidate, &f) ||
        !d12_admissible(s, &candidate, DISCOVERY, current(s, now)) ||
        !send(&candidate, DISCOVERY, &f)) return;
    *n = candidate;
    s->probe = 0;
    s->probe_end = s->slot + PROBE_WINDOW_MS;
    s->slot += PERIOD_MS;
    s->discovery_tx = true;
}

void d12_tick(d12 *s, ea_node *n, uint32_t now, d12_send send)
{
    now = current(s, now);
    if (n->pending && now - n->last_probe >= DR_TIMEOUT_MS) s->stats[DISCOVERY].timeout++;
    ea_expire(n, now);
    if (!primary(s, n)) {
        if (s->origin) d12_fault(s);
        return;
    }
    advance_slot(s, now);
    age(&s->routine, now, 1000, 186);
    age(&s->burst, now, 100, 75);
    for (unsigned r = STOP; r < DISCOVERY; ++r) {
        d12_transaction *t = &s->tx[r];
        if (expired(r, t, now)) {
            bool stuck = t->pending_tx;
            timeout(s, (d12_route)r);
            if (stuck) return; /* board owner must inhibit before any further submission */
        }
        if (t->reader.active && due(now, t->reader.last + CF_GAP_MS)) {
            cf_expire(&t->reader, now);
            s->stats[r].timeout++;
        }
        if (r != STOP) {
            poll_peer(s, n, (d12_route)r, now);
        }
    }
    /* Three identifier-priority hardware entries. STOP and EPS each
     * have one, radio and routine payload share the third. Discovery
     * requires a completely idle controller. */
    bool shared_busy = s->tx[RADIO].pending_tx || s->tx[PAYLOAD].pending_tx;
    for (unsigned r = STOP; r < DISCOVERY; ++r) {
        d12_transaction *t = &s->tx[r];
        if (r != STOP && s->discovery_tx) return;
        if (r >= RADIO && shared_busy) return;
        if (t->phase != SENDING || t->pending_tx || !due(now, t->next_tx)) continue;
        cf_frame f = {0};
        if (!cf_fragment(t->wire, t->length, request_id[r], (uint16_t)t->request, t->index, &f))
            return;
        uint32_t at = current(s, now);
        if (expired(r, t, at)) {
            timeout(s, r);
            return;
        }
        if (!d12_admissible(s, n, (d12_route)r, at)) {
#ifdef D08_POWER_SIM
            /* Do not wait for a switch inhibit to clear mid-packet. */
            if (t->type == EPS_SWITCH) fail_transaction(s, EPS);
#endif
            return;
        }
        if (send(n, (d12_route)r, &f)) {
            t->submitted = at;
            t->pending_tx = true;
        }
        return;
    }
    discover(s, n, now, send);
}

void d12_confirm(d12 *s, ea_node *n, d12_route r, uint32_t now, bool success)
{
    if (!primary(s, n) || r > DISCOVERY) return;
    d12_stats *stats = &s->stats[r];
    d12_transaction *t = r == DISCOVERY ? NULL : &s->tx[r];
    if (t ? !t->pending_tx : !s->discovery_tx) return;
    now = current(s, now);
    /* Count observed bus use even when the transaction can no longer
     * succeed. A lost arbitration or cancelled request is not a sent frame. */
    if (success) {
        stats->sent++;
        account(s, r, now);
    } else stats->errors++;
    if (!t) {
        s->discovery_tx = false;
        if (success) {
            s->last_discovery = now;
            s->confirmed = true;
        }
        if (!success) n->pending = 0;
        return;
    }
    if (expired(r, t, now)) {
        timeout(s, r);
        return;
    }
    if (!success) {
        fail_transaction(s, r);
        return;
    }
    t->pending_tx = false;
    if (r == STOP && !t->index) s->stop.first_tx = now;
    t->next_tx = now + PACING_MS;
    if (++t->index * CF_CHUNK >= t->length) t->phase = WAIT_REPLY;
    if (r == PAYLOAD && s->stopping && (t->phase == SENDING || t->type == PL_STATUS))
        finish(s, r);
}

static bool expected(const d12_transaction *t, const ul_packet *p)
{
    if (p->type == UL_ERROR) return p->size == 1 && p->payload[0];
    switch (t->type) {
    case UL_HELLO: return p->type == UL_HELLO_ACK && !p->size;
    case UL_FIRMWARE_INFO:
        return p->type == UL_FIRMWARE_INFO_ACK && fi_valid(p->payload, p->size) &&
               ul_u32(p->payload + 24) == p->sender;
    case EPS_HEALTH: return p->type == EPS_REPORT && d08_valid(p->payload, p->size);
    case RADIO_HEALTH: return p->type == RADIO_REPORT && d09_valid(p->payload, p->size);
    case PL_STATUS: return p->type == PL_STATUS_ACK && d07_valid(p->payload, p->size, p->sender);
    case PL_FIRE_CHECK: return p->type == PL_FIRE_RESULT && pl_fire_valid(p->payload, p->size, t->boot);
    case STOP_REQUEST:
        return p->type == (t->phase == WAIT_REPLY ? STOP_ACCEPT : STOP_SAVED) &&
               d07_reply(p->payload, p->size, p->sender, t->phase == WAIT_SAVED, t->simulated);
    default: return false;
    }
}

static void deliver(d12 *s, d12_route r, const ul_packet *p, uint32_t now)
{
    d12_transaction *t = &s->tx[r];
    d12_event *event = r == STOP ? &s->stop : t->type == PL_FIRE_CHECK ? &s->camera : NULL;
    d12_sample *out = event ? &event->reply : &s->peer[r].latest;
#ifdef D08_POWER_SIM
    if (t->type == EPS_SWITCH) {
        d08_complete(s, p, now);
        finish(s, EPS);
        return;
    }
#endif
    if (p->type == UL_ERROR) {
        s->stats[r].rejected++;
        if (event) event->outcome = t->phase == WAIT_SAVED ? UNKNOWN : REJECTED;
        else {
            fail_transaction(s, r);
            return;
        }
    } else if (p->type == UL_HELLO_ACK) {
        s->peer[r].session = true;
        s->peer[r].failures = 0;
        s->peer[r].fresh = false;
    } else if (p->type == UL_FIRMWARE_INFO_ACK) {
        if (r == PAYLOAD) {
            memcpy(s->payload.identity, p->payload, FI_SIZE);
            s->payload.identified = true;
        } else if (r == RADIO) {
            memcpy(s->radio.identity, p->payload, FI_SIZE);
            s->radio.identified = true;
        } else {
            memcpy(s->eps.identity, p->payload, FI_SIZE);
            s->eps.identified = true;
            s->eps.rebaseline = s->eps.received;
        }
    } else if (p->type == STOP_ACCEPT) {
        s->stop.outcome = ACCEPTED;
        /* FIFO order establishes A5 before A6. Both may already be queued
         * when A5 is validated, so keep the original RX admission boundary. */
        s->stop.accepted = t->accepted_at = now;
        t->phase = WAIT_SAVED;
        return;
    } else if (event) {
        /* Only transport correlation. No qualified shutdown timer or power
         * action exists, even for a structurally valid final report. */
        event->outcome = REPORTED;
    }
    if (p->type == PL_STATUS_ACK) memcpy(s->payload.body, p->payload, PL_REPORT_SIZE);
    if (p->type == RADIO_REPORT) memcpy(s->radio.body, p->payload, D09_SIZE);
    if (p->type == EPS_REPORT) {
        d08_accept(&s->eps, p->payload, t->release, now);
#ifdef D08_POWER_SIM
        d08_observe(s);
#endif
        if (!s->eps.poll_ok) {
            /* Keep the previous session's raw sample as historical only. */
            s->stats[r].complete++;
            finish(s, r);
            return;
        }
    }
    if (p->type != UL_HELLO_ACK && p->type != UL_FIRMWARE_INFO_ACK) {
        *out = (d12_sample){.boot = p->sender, .request = p->request, .stamp = now,
                            .type = p->type, .size = (uint8_t)p->size};
        memcpy(out->data, p->payload, p->size);
        if (!event) {
            s->peer[r].fresh = true;
            s->peer[r].failures = 0;
        }
    }
    if (p->type != UL_ERROR) s->stats[r].complete++;
    finish(s, r);
}

static void fragment(d12 *s, const ea_node *n, d12_route r, const d12_received *item, uint32_t now)
{
    const cf_frame *f = &item->frame;
    d12_transaction *t = &s->tx[r];
    d12_stats *stats = &s->stats[r];
    /* A late RX cannot retire a hardware entry awaiting cancellation.
     * Only the TX owner can decide whether that frame actually went out. */
    if (t->phase == SENDING) {
        stats->invalid++;
        return;
    }
    if (expired(r, t, now)) timeout(s, r);
    if (t->phase == FREE) {
        /* Count a repeated start once, never once per fragment. */
        if (f->size >= 5 && (f->data[0] & 1)) {
            uint32_t previous = r == STOP ? s->stop.request : s->peer[r].latest.request;
            uint16_t token = ul_u16(f->data + 1);
            if ((previous && (uint16_t)previous == token) ||
                (r == PAYLOAD && s->camera.request && (uint16_t)s->camera.request == token))
                stats->duplicates++;
            else stats->invalid++;
        }
        return;
    }
    if (!due(item->arrival, t->release) || f->size < 5 ||
        ul_u16(f->data + 1) != (uint16_t)t->request) {
        stats->invalid++;
        return;
    }
    cf_reader *reader = &t->reader;
    uint32_t errors = reader->errors, gaps = reader->timeouts;
    bool complete = cf_feed(reader, f, reply_id[r], item->arrival);
    stats->invalid += reader->errors - errors;
    stats->timeout += reader->timeouts - gaps;
    if (reader->used > WIRE_LIMIT) {
        *reader = (cf_reader){0};
        stats->invalid++;
        return;
    }
    if (!complete) return;
    ul_reader decoder = {0};
    ul_packet p;
    /* Exactly one COBS envelope, delimiter only in the last position. */
    for (size_t i = 0; i < reader->used; ++i) {
        bool last = i + 1 == reader->used;
        if ((reader->wire[i] == 0) != last ||
            ul_feed(&decoder, reader->wire[i], now, &p) != last) {
            stats->invalid++;
            return;
        }
    }
    bool matched = p.version == UL_VERSION && p.size <= BODY_LIMIT &&
                   p.origin == s->origin && p.request == t->request;
    bool valid = matched && p.sender && expected(t, &p);
#ifdef D08_POWER_SIM
    if (matched && t->type == EPS_SWITCH) {
        /* Only a specific BUSY proves refusal. A generic link error can
         * leave the operation unresolved, just like a lost A3. */
        valid = p.sender && ((p.type == EPS_SWITCH_REPLY &&
                d08_switch_reply(p.payload, p.size, s->power.target, s->power.sequence)) ||
                (p.type == UL_ERROR && p.size == 1 && p.payload[0] == CF_BUSY));
    }
    if (matched && r == EPS && p.sender && p.sender != t->boot) {
        suspend_peer(s, EPS);
        stats->invalid++;
        return;
    }
#endif
    if (!valid || p.sender != t->boot) {
        /* A stray packet cannot replace a boot or terminate the current
         * request. A matching good response can still win until expiry. */
        if (valid && p.sender != t->boot && r != STOP && t->type == polls[r])
            t->boot_conflict = true;
        if (matched && t->phase == WAIT_SAVED && p.type == STOP_ACCEPT && p.sender == t->boot &&
            d07_reply(p.payload, p.size, t->boot, false, t->simulated))
            stats->duplicates++;
        else stats->invalid++;
        return;
    }
    if (p.type == PL_STATUS_ACK && s->peer[PAYLOAD].latest.boot == p.sender &&
        s->payload.body[0] == D07_LAYOUT &&
        (p.payload[0] != D07_LAYOUT ||
         (int32_t)(ul_u32(p.payload + 8) - ul_u32(s->payload.body + 8)) <= 0)) {
        /* A frozen report or same-boot downgrade cannot refresh the session. */
        stats->invalid++;
        return;
    }
    if (p.type == EPS_REPORT && !d08_new_report(&s->eps, p.payload)) {
        stats->invalid++;
        return;
    }
    uint32_t validated = current(s, now);
    if (expired(r, t, validated)) timeout(s, r);
    else if (primary(s, n) && ((r != STOP && r != PAYLOAD) || n->payload_ready))
        deliver(s, r, &p, validated);
}

static void receive(d12 *s, ea_node *n, const d12_received *item, uint32_t now)
{
    const cf_frame *f = &item->frame;
    d12_route r = incoming(f->id);
    now = current(s, due(item->arrival, now) ? item->arrival : now);
    s->stats[r].received++;
    uint8_t pending = n->pending;
    if (pending && dr_matches(f, pending, n->nonce) &&
        (s->discovery_tx || !due(item->arrival, n->last_probe))) {
        s->stats[DISCOVERY].invalid++;
        return;
    }
    ea_observe(n, f, now);
    if (!primary(s, n)) return;
    if (pending && !n->pending && !n->observation.seen) s->stats[DISCOVERY].timeout++;
    if (r == OTHER) return;
    if (r != DISCOVERY) {
        fragment(s, n, r, item, now);
        return;
    }
    if (!pending || n->pending || !n->observation.seen) return;
    d12_route peer = peer_route(pending);
    if (peer == ROUTES || (peer == PAYLOAD && !n->payload_ready)) {
        s->stats[r].invalid++;
        return;
    }
    /* An in-flight probe may complete after a higher-priority job starts.
     * Only a boot change invalidates that work. Inventory alone never
     * restores a suspended session or refreshes a report. */
    if (s->peer[peer].inventory.boot != n->observation.boot) invalidate(s, peer);
    s->peer[peer].inventory = n->observation;
    s->peer[peer].needs_probe = false;
    s->stats[r].complete++;
}

/* Aligned byte indices each have one writer. Compiler fences publish the
 * complete element before head and release it only after the consumer copy.
 * Both run on the same Cortex-M0+ core, using ordinary internal SRAM. */
void d12_push(d12_rx *rx, const cf_frame *f, uint32_t arrival)
{
    bool control = f->id == STOP_RX;
    d12_ring *q = control ? &rx->control : &rx->routine;
    unsigned capacity = control ? CONTROL_FRAMES : ROUTINE_FRAMES;
    d12_received *items = control ? rx->stop : rx->other;
    uint8_t head = q->head;
    unsigned used = (head + 2 * capacity - q->tail) % (2 * capacity);
    if (used >= capacity) {
        q->lost[incoming(f->id)]++;
        rx->fault = true;
        return;
    }
    atomic_signal_fence(memory_order_acquire);
    items[head % capacity] = (d12_received){.frame = *f, .arrival = arrival};
    if (used + 1 > q->high_water) q->high_water = (uint8_t)(used + 1);
    atomic_signal_fence(memory_order_release);
    q->head = (uint8_t)((head + 1) % (2 * capacity));
}

/* Merge the two FIFO timelines for accounting only. Take one bounded
 * snapshot before charging poll-time TX completions and errors. Dispatch
 * still drains every captured STOP frame before routine work. */
void d12_capture(d12 *s, d12_rx *rx)
{
    d12_ring *control = &rx->control, *routine = &rx->routine;
    control->limit = control->head;
    routine->limit = routine->head;
    atomic_signal_fence(memory_order_acquire);
    unsigned c = control->tail, r = routine->tail;
    while (c != control->limit || r != routine->limit) {
        const d12_received *a = &rx->stop[c % CONTROL_FRAMES];
        const d12_received *b = &rx->other[r % ROUTINE_FRAMES];
        if (r == routine->limit || (c != control->limit && due(b->arrival, a->arrival))) {
            account(s, STOP, a->arrival);
            c = (c + 1) % (2 * CONTROL_FRAMES);
        } else {
            account(s, OTHER, b->arrival);
            r = (r + 1) % (2 * ROUTINE_FRAMES);
        }
    }
    rx->captured = true;
}

static void drain(d12 *s, ea_node *n, d12_ring *q, const d12_received *items,
                  unsigned capacity, uint32_t now)
{
    while (q->tail != q->limit) {
        uint8_t tail = q->tail;
        d12_received item = items[tail % capacity];
        atomic_signal_fence(memory_order_release);
        q->tail = (uint8_t)((tail + 1) % (2 * capacity));
        receive(s, n, &item, now);
    }
}

bool d12_drain(d12 *s, ea_node *n, d12_rx *rx, uint32_t now)
{
    for (unsigned r = STOP; r < ROUTES; ++r) {
        d12_ring *q = r == STOP ? &rx->control : &rx->routine;
        s->stats[r].high_water = q->high_water;
        s->stats[r].dropped = q->lost[r];
    }
    if (rx->fault) {
        d12_fault(s);
        return false;
    }
    if (!rx->captured) d12_capture(s, rx);
    rx->captured = false;
    drain(s, n, &rx->control, rx->stop, CONTROL_FRAMES, now);
    drain(s, n, &rx->routine, rx->other, ROUTINE_FRAMES, now);
    return !rx->fault;
}
