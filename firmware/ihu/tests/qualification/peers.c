/* In-memory D04 pair and the Y24 protocol owner. No peripheral drivers. */
#include "traffic.h"
#include "d09_peer.h"

void sim_bind(const ea_node *primary, uint32_t now);
static ea_node monitor;
static d09_peer radio;
static uint64_t *writing;

static bool append(unsigned i, uint64_t value)
{
    if (i >= EA_SLOTS || writing[i] != UINT64_MAX) return false;
    writing[i] = value;
    return true;
}

/* The Python owner keeps both flash journals across resets and transfers. */
int pair_boot(const uint8_t *record, const uint8_t *identity, uint64_t *journal,
              unsigned primary, uint32_t now)
{
    uint32_t uid[] = {ul_u32(identity), ul_u32(identity + 4), ul_u32(identity + 8)};
    ea_node node;
    writing = journal;
    ea_start(&node, record, uid, journal, append);
    writing = NULL;
    if (primary) sim_bind(&node, now);
    else monitor = node;
    return node.state;
}

int monitor_probe(uint32_t now)
{
    cf_frame f;
    ea_expire(&monitor, now);
    return ea_probe(&monitor, DR_EPS_NODE, now, &f);
}

unsigned monitor_boot_seen(void) { return monitor.observation.boot; }

void radio_reset(uint32_t boot)
{
    radio = (d09_peer){.boot = boot, .report = {
        .checks = D09_READY, .enable = 0xff, .cnf = {0, 0xf0, 0x86}}};
}

/* Only the radio register inputs are synthetic. Follow the protocol lease
 * rather than granting receive on discovery or before the final TX echo. */
int radio_live(void) { return radio.phase == D09_LIVE; }

void peers_receive(unsigned id, const uint8_t *data, unsigned size, uint32_t now,
                   int monitor_connected)
{
    cf_frame f = {.id = id, .size = size};
    if (size > sizeof(f.data)) return;
    memcpy(f.data, data, size);
    if (monitor_connected) ea_observe(&monitor, &f, now);
    d09_receive(&radio, &f, now);
}

int radio_next(uint32_t now, uint8_t *data)
{
    cf_frame f;
    d09_expire(&radio, now);
    radio.report.mode = radio_live() ? D09_RX : D09_MUTED;
    radio.report.enable = radio_live() ? 0xfd : 0xff;
    if (!d09_next(&radio, now, &f)) return 0;
    memcpy(data, f.data, f.size);
    return f.id << 8 | f.size;
}

void radio_confirm(uint32_t now, int ok) { d09_sent(&radio, now, ok); }
