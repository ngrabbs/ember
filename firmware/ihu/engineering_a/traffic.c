#include "traffic.h"
#include <stdatomic.h>

static const uint16_t request_id[] = {STOP_TX, EPS_TX, CF_IHU_ID, CF_PAYLOAD_REQUEST_ID};
static const uint16_t reply_id[] = {STOP_RX, EPS_RX, CF_COMMS_ID, CF_PAYLOAD_REPLY_ID};
static const uint8_t polls[] = {0, EPS_HEALTH, RADIO_HEALTH, PL_STATUS};

static d12_route peer_route(uint8_t node)
{
    switch (node) {
    case 1: return EPS;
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

static void age(d12_window *w, uint32_t now, unsigned ms, unsigned capacity)
{
    while (w->count && now - w->times[w->head] >= ms) {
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

static void invalidate(d12 *s, d12_route r)
{
    if (r == PAYLOAD) finish(s, STOP);
    finish(s, r);
    d12_peer *p = &s->peer[r];
    p->session = false;
    if (p->inventory.seen) p->inventory.state = DR_STALE;
    p->latest = (d12_sample){0};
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
    if (!ea_primary(n) || n->boot != s->origin) return;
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
    case UL_HELLO: case PL_STATUS: case PL_FIRE_CHECK:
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
    if (!primary(s, n) || !n->payload_ready || s->stopping || event->outcome != EMPTY ||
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
    if (!job(s, n, STOP, &s->stop, now)) return false;
    s->stopping = true;
    s->probe = 0;
    /* Never send more fragments of a partially issued camera request.
     * A fully issued job can still report its result independently. */
    if (s->tx[PAYLOAD].phase == SENDING && !s->tx[PAYLOAD].pending_tx) finish(s, PAYLOAD);
    return true;
}

static bool expired(d12_route r, const d12_transaction *t, uint32_t now)
{
    if (t->phase == FREE || t->phase == WAIT_SAVED) return false;
    uint32_t elapsed = now - t->release;
    if (r == STOP && !t->index && elapsed > STOP_FIRST_MS) return true;
    return elapsed >= (t->type == PL_FIRE_CHECK ? CAMERA_MS : SHORT_MS);
}

static void timeout(d12 *s, d12_route r)
{
    s->stats[r].missed++;
    s->stats[r].timeout++;
    finish(s, r);
}

static void poll_peer(d12 *s, const ea_node *n, d12_route r, uint32_t now)
{
    d12_peer *p = &s->peer[r];
    dr_age(&p->inventory, now);
    if (!due(now, p->next_poll)) return;
    uint32_t release = p->next_poll;
    uint32_t slots = 1 + (now - release) / PERIOD_MS;
    p->next_poll += slots * PERIOD_MS;
    if (p->inventory.state != DR_ONLINE && !p->session) return;
    if (r == PAYLOAD && (!n->payload_ready || s->stopping)) return;
    s->stats[r].skipped += slots - 1;
    release += (slots - 1) * PERIOD_MS;
    if (now - release >= SHORT_MS || (n->pending && peer_route(n->pending) == r) ||
        !begin(s, r, p->session ? polls[r] : UL_HELLO, release))
        s->stats[r].skipped++;
}

static void discover(d12 *s, ea_node *n, uint32_t now, d12_send send)
{
    if (!due(now, s->slot)) return;
    if ((s->confirmed && now - s->last_discovery < 2000) ||
        !s->probe || loaded(s) || s->stopping || s->discovery_tx ||
        (s->probe == DR_PAYLOAD_NODE && !n->payload_ready) ||
        (n->received && now - n->last_rx < PACING_MS)) return;
    for (unsigned r = STOP; r < DISCOVERY; ++r)
        if (s->tx[r].phase != FREE) return;
    ea_node candidate = *n;
    cf_frame f;
    if (!ea_probe(&candidate, s->probe, now, &f) || !ea_allowed(&candidate, &f) ||
        !send(&candidate, DISCOVERY, &f)) return;
    *n = candidate;
    s->probe = 0;
    s->probe_end = s->slot + PROBE_WINDOW_MS;
    s->slot += PERIOD_MS;
    s->discovery_tx = true;
}

void d12_tick(d12 *s, ea_node *n, uint32_t now, d12_send send)
{
    if (n->pending && now - n->last_probe >= DR_TIMEOUT_MS) s->stats[DISCOVERY].timeout++;
    ea_expire(n, now);
    if (!primary(s, n)) {
        if (s->origin) d12_fault(s);
        return;
    }
    advance_slot(s, now);
    age(&s->routine, now, 1000, 186);
    age(&s->burst, now, 100, 75);
    bool occupied = s->discovery_tx;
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
            occupied |= t->pending_tx;
            poll_peer(s, n, (d12_route)r, now);
        }
    }
    /* One outstanding routine hardware entry. STOP has private capacity
     * and can preempt at every frame boundary, including arbitration delays. */
    for (unsigned r = STOP; r < DISCOVERY; ++r) {
        d12_transaction *t = &s->tx[r];
        if (r != STOP && occupied) return;
        if (t->phase != SENDING || t->pending_tx || !due(now, t->next_tx)) continue;
        cf_frame f = {0};
        if (cf_fragment(t->wire, t->length, request_id[r], (uint16_t)t->request, t->index, &f) &&
            send(n, (d12_route)r, &f)) t->pending_tx = true;
        return;
    }
    discover(s, n, now, send);
}

void d12_confirm(d12 *s, ea_node *n, d12_route r, uint32_t now, bool success)
{
    if (!primary(s, n) || r > DISCOVERY) return;
    d12_stats *stats = &s->stats[r];
    if (r == DISCOVERY) {
        if (!s->discovery_tx) return;
        s->discovery_tx = false;
        if (!success) {
            stats->errors++;
            n->pending = 0;
            return;
        }
        s->last_discovery = now;
        s->confirmed = true;
    } else {
        d12_transaction *t = &s->tx[r];
        if (!t->pending_tx) return;
        t->pending_tx = false;
        if (!success) {
            stats->errors++;
            finish(s, r);
            return;
        }
        if (expired(r, t, now)) {
            timeout(s, r);
            return;
        }
        if (r == STOP && !t->index) s->stop.first_tx = now;
        t->next_tx = now + PACING_MS;
        if (++t->index * CF_CHUNK >= t->length) t->phase = WAIT_REPLY;
        else if (r == PAYLOAD && s->stopping) finish(s, r);
    }
    stats->sent++;
    account(s, r, now);
}

static bool expected(const d12_transaction *t, const ul_packet *p)
{
    if (p->type == UL_ERROR) return p->size == 1 && p->payload[0];
    switch (t->type) {
    case UL_HELLO: return p->type == UL_HELLO_ACK && !p->size;
    case EPS_HEALTH: return p->type == EPS_REPORT && p->size == 96;
    case RADIO_HEALTH: return p->type == RADIO_REPORT && p->size == 32;
    case PL_STATUS: return p->type == PL_STATUS_ACK && pl_report_valid(p->payload, p->size, t->boot);
    case PL_FIRE_CHECK: return p->type == PL_FIRE_RESULT && pl_fire_valid(p->payload, p->size, t->boot);
    case STOP_REQUEST:
        return p->type == (t->phase == WAIT_REPLY ? STOP_ACCEPT : STOP_SAVED) && p->size == 8;
    default: return false;
    }
}

static void deliver(d12 *s, d12_route r, const ul_packet *p, uint32_t now)
{
    d12_transaction *t = &s->tx[r];
    d12_event *event = r == STOP ? &s->stop : t->type == PL_FIRE_CHECK ? &s->camera : NULL;
    d12_sample *out = event ? &event->reply : &s->peer[r].latest;
    if (p->type == UL_ERROR) {
        s->stats[r].rejected++;
        if (event) event->outcome = REJECTED;
        else {
            finish(s, r);
            return;
        }
    } else if (p->type == UL_HELLO_ACK) {
        s->peer[r].session = true;
    } else if (p->type == STOP_ACCEPT) {
        s->stop.outcome = ACCEPTED;
        s->stop.accepted = now;
        t->phase = WAIT_SAVED;
        return;
    } else if (event) {
        /* Only transport correlation. No qualified shutdown timer or power
         * action exists, even for a structurally valid final report. */
        event->outcome = REPORTED;
    }
    if (p->type != UL_HELLO_ACK) {
        *out = (d12_sample){.boot = p->sender, .request = p->request, .stamp = now,
                            .type = p->type, .size = (uint8_t)p->size};
        memcpy(out->data, p->payload, p->size);
    }
    if (p->type != UL_ERROR) s->stats[r].complete++;
    finish(s, r);
}

static void fragment(d12 *s, d12_route r, const d12_received *item, uint32_t now)
{
    const cf_frame *f = &item->frame;
    d12_transaction *t = &s->tx[r];
    d12_stats *stats = &s->stats[r];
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
    if (t->phase == SENDING || !due(item->arrival, t->release) || f->size < 5 ||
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
    if (p.version != UL_VERSION || p.size > BODY_LIMIT || p.origin != s->origin ||
        p.sender != t->boot || p.request != t->request || !expected(t, &p)) {
        if (t->phase == WAIT_SAVED && p.type == STOP_ACCEPT &&
            p.origin == s->origin && p.sender == t->boot && p.request == t->request)
            stats->duplicates++;
        else stats->invalid++;
        return;
    }
    deliver(s, r, &p, now);
}

static void receive(d12 *s, ea_node *n, const d12_received *item, uint32_t now)
{
    const cf_frame *f = &item->frame;
    d12_route r = incoming(f->id);
    account(s, r, now);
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
        fragment(s, r, item, now);
        return;
    }
    if (!pending || n->pending || !n->observation.seen) return;
    d12_route peer = peer_route(pending);
    if (peer == ROUTES || (peer == PAYLOAD && !n->payload_ready)) {
        s->stats[r].invalid++;
        return;
    }
    invalidate(s, peer);
    s->peer[peer].inventory = n->observation;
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

static void drain(d12 *s, ea_node *n, d12_ring *q, const d12_received *items,
                  unsigned capacity, uint32_t now)
{
    uint8_t stop = q->head;
    atomic_signal_fence(memory_order_acquire);
    while (q->tail != stop) {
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
    drain(s, n, &rx->control, rx->stop, CONTROL_FRAMES, now);
    drain(s, n, &rx->routine, rx->other, ROUTINE_FRAMES, now);
    return !rx->fault;
}
