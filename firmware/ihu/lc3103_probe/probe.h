#pragma once
#include "device_registry.h"

#if BQ02_REVISION < 1 || BQ02_REVISION > 1048574
#error Invalid Feather revision
#endif
#if defined(D08_POWER_SIM) || defined(IHU_ENGINEERING_A) || defined(IHU_UHF_STARTUP) || defined(TRANSCEIVER_UHF_STARTUP)
#error Standalone BQ-02 source only
#endif

enum { PULSE_ID = 0x310, CODE_US = 30000000, GAP_US = 2000000,
       TX_US = 50000, REPLY_US = 250000 };
typedef enum { MORE, REFUSED, SHOW, SHOOT } action;
typedef struct {
    char line[32];
    unsigned used;
    bool discard, cr, cooling, locked;
    uint32_t code, issued, last, expected_boot;
    uint16_t boot, serial, sequence;
    cf_frame frame;
} probe;

void expire(probe *p, uint32_t now);
action feed(probe *p, int c, uint32_t now);
bool valid_reply(const probe *p, const cf_frame *reply);
uint16_t reserve_boot(void);
