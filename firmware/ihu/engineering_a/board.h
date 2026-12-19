#pragma once
#include "authority.h"

void ea_hold_tx(void);
void ea_board_start(ea_node *node);
void ea_poll(ea_node *node, uint32_t now);
bool ea_send_probe(ea_node *node, uint8_t peer, uint32_t now);
