#pragma once
#include "traffic.h"

typedef struct {
    d12_stats stats[ROUTES];
    uint32_t boots[ROUTES], samples[ROUTES], stamps[ROUTES];
    unsigned routine_peak, burst_peak;
    uint32_t routine_excess, burst_excess;
    uint8_t queued;
    bool fresh[ROUTES];
    d08_health eps;
    d09_health radio;
    d07_health payload;
    d12_event stop;
} ea_report;

bool ea_health_selected(void);
void ea_snapshot(ea_report *report);
void ea_payload(ea_node *node, bool ready);
bool ea_stop(ea_node *node, bool live, uint32_t now);
bool ea_recover(ea_node *node);
d12_outcome ea_stop_state(void);

void ea_hold_tx(void);
void ea_board_start(ea_node *node);
void ea_poll(ea_node *node, uint32_t now);
bool ea_send_probe(ea_node *node, uint8_t peer, uint32_t now);
