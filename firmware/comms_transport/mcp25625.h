#ifndef EMBER_MCP25625_H
#define EMBER_MCP25625_H
#include "can_fragment.h"
typedef struct {
    bool ready, pending, strict_tx;
    uint8_t overflow_flags;
    uint32_t sent_at, tx_ok, tx_fail, tx_timeout, tx_late, rx, rx_bad, rx_overflow;
} mcp_state;
bool mcp_init(mcp_state *s);
/* Optional two-ID standard filter profile. Starts in configuration with
 * STBY asserted. Release standby only after verifying normal/one-shot.
 * Require observed completion before 50 ms. tx_late is part of tx_timeout. */
typedef struct { uint8_t cnf[3]; uint16_t ids[2]; } mcp_profile;
bool mcp_init_filtered(mcp_state *s, const mcp_profile *profile);
enum { MCP_STBY_HIGH = 1, MCP_RESET_HIGH = 2 };
uint8_t mcp_pin_levels(void);
void mcp_hold_reset(void);
bool mcp_standby(bool high);
bool mcp_mode(mcp_state *s,uint8_t mode);
/* Nonblocking mode request; caller bounds readback with its own deadline. */
bool mcp_mode_begin(mcp_state *s,uint8_t mode);
bool mcp_send(mcp_state *s,const cf_frame *frame);
void mcp_poll_tx(mcp_state *s,uint32_t now);
bool mcp_receive(mcp_state *s,cf_frame *frame);
uint8_t mcp_register(uint8_t reg);
#endif
