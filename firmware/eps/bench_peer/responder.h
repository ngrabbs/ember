#pragma once
#include "device_registry.h"
#include "../../ihu/engineering_a/eps_health.h"

#if defined(D08_POWER_SIM) || defined(TRANSCEIVER_UHF_STARTUP)
#error BQ-02 is a standalone read-only fixture
#endif
#if BQ02_REVISION < 1 || BQ02_REVISION > 0xffffe
#error Invalid D04 assignment revision
#endif

enum { BQ_QUERY = 0xa0, BQ_REPORT = 0xa1, BQ_LIMIT_MS = 250, BQ_PACE_MS = 2 };
/* Allow D12's third 1 Hz poll its full response budget. D08 sample ages
 * are evaluated independently by the primary. */
enum { BQ_HELLO_MS = 3000, BQ_SESSION_MS = 3 * 1000 + BQ_LIMIT_MS };
typedef enum { SAFE, ACK_ONLY, EPS_READ_ONLY } bq_mode;
typedef enum { IDLE, PROBED, GREETED, IDENTIFIED } bq_phase;
typedef enum { NO_FAULT, SETUP, CONTROLLER, OVERFLOW, TX_FAILED, DEADLINE, USB_LOST, PINS } bq_fault;

typedef struct {
    uint32_t boot, origin, request, renewed, probed, start, last_sent;
    uint16_t nonce, sequence;
    bq_mode mode;
    bq_phase phase;
    bq_fault fault;
    bool allow_hello, omit_hello, cached, pacing, discovery, pending, duplicate;
    cf_reader reader;
    cf_frame inventory;
    ul_packet last;
    uint8_t wire[UL_WIRE_MAX], reply_type;
    /* Header, one error byte, CRC, COBS code and delimiter. */
    uint8_t error_wire[UL_HEADER + 1 + 4];
    size_t length, saved;
    unsigned index;
    uint32_t rejected, omitted, reports, repeats, expired, failures;
} bq_peer;

void bq_health(uint8_t body[D08_SIZE], uint16_t sequence, uint32_t now);
void bq_stop(bq_peer *s, bq_fault fault);
bool bq_arm(bq_peer *s, bq_mode mode);
void bq_expire(bq_peer *s, uint32_t now);
void bq_receive(bq_peer *s, const cf_frame *f, uint32_t now);
bool bq_next(bq_peer *s, cf_frame *f, uint32_t now);
void bq_sent(bq_peer *s, uint32_t now, bool success);
