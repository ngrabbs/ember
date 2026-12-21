#include "responder.h"

static bq_peer peer;

void reset_peer(void)
{
    peer = (bq_peer){.boot = 42};
    bq_arm(&peer, EPS_READ_ONLY);
}

void receive(unsigned id, const uint8_t *data, unsigned size, uint32_t now)
{
    cf_frame f = {.id = id, .size = size};
    if (size <= 8) memcpy(f.data, data, size);
    bq_receive(&peer, &f, now);
}

int next_frame(uint32_t now, uint8_t *data)
{
    cf_frame f;
    if (!bq_next(&peer, &f, now)) return 0;
    memcpy(data, f.data, f.size);
    return f.id << 8 | f.size;
}

void sent(uint32_t now, int ok) { bq_sent(&peer, now, ok); }
unsigned reports(void) { return peer.reports; }
unsigned stopped(void) { return peer.mode == SAFE; }
