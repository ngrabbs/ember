#pragma once
#include "firmware_info_wire.h"

/* Provisional CAN A bench profile. No native downlink ID or RF command. */
enum {
    D09_QUERY = 0xa8, D09_REPLY = 0xa9, D09_SIZE = 32, D09_LAYOUT = 1, D09_Y24 = 24,
    D09_LOSS_MS = 3000, D09_SHORT_MS = 250,
    D09_INHIBIT = 1, D09_CAN_A = 2, D09_CAN_B = 4, D09_CLOCK = 8,
    D09_ADC = 16, D09_B_STANDBY = 32, D09_TX_LOW = 64, D09_DATA_LOW = 128,
    D09_READY = 255
};
typedef enum { D09_MUTED, D09_RX, D09_FAULT, D09_UNVERIFIED } d09_mode;
typedef enum { D09_OK, D09_MUTE_FAILED, D09_CLOCK_FAILED, D09_CAN_FAILED,
               D09_ADC_FAILED, D09_PIN_FAILED } d09_fault;

typedef struct {
    uint8_t mode, checks, enable, status, tec, rec, eflg, cnf[3], fault;
    uint32_t uptime, decoded, rejected, dropped;
    uint16_t windows;
} d09_report;

static inline void d09_encode(uint8_t *p, const d09_report *r)
{
    p[0] = D09_LAYOUT;
    p[1] = D09_Y24;
    p[2] = r->mode;
    p[3] = r->checks;
    p[4] = r->enable;
    p[5] = r->status;
    p[6] = r->tec;
    p[7] = r->rec;
    ul_p32(p + 8, r->uptime);
    ul_p32(p + 12, r->decoded);
    ul_p32(p + 16, r->rejected);
    ul_p32(p + 20, r->dropped);
    p[24] = 0; /* No RF queue in this build. */
    p[25] = r->eflg;
    memcpy(p + 26, r->cnf, 3);
    p[29] = r->fault;
    ul_p16(p + 30, r->windows);
}

static inline bool d09_valid(const uint8_t *p, size_t size)
{
    if (size != D09_SIZE || p[0] != D09_LAYOUT || p[1] != D09_Y24 ||
        !(p[3] & D09_INHIBIT) || p[24] || p[29] > D09_PIN_FAILED) return false;
    if (p[2] == D09_UNVERIFIED) return p[29] != D09_OK;
    if (p[2] == D09_FAULT) return p[29] != D09_OK && p[4] == 0xff;
    bool timing = (p[26] == 0 && p[27] == 0xf0 && p[28] == 0x86) ||
                  (p[26] == 0x40 && p[27] == 0xae && p[28] == 0x81);
    return timing && p[3] == D09_READY && !p[29] && !(p[5] & 0xa8) && !p[25] &&
           ((p[2] == D09_MUTED && p[4] == 0xff) || (p[2] == D09_RX && p[4] == 0xfd));
}

typedef struct {
    bool identified;
    uint8_t identity[FI_SIZE], body[D09_SIZE];
} d09_health;
