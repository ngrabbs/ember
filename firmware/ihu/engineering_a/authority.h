#pragma once
#include "device_registry.h"

enum {
    EA_RECORD_BYTES = 40, EA_HEADER_WORDS = EA_RECORD_BYTES / 8,
    EA_SLOTS = 2048, EA_REV_MAX = 0xffffe
};
typedef enum { EA_SILENT, EA_MONITOR, EA_SAFE } ea_state;
typedef enum { EA_OK, EA_RECORD, EA_UID, EA_JOURNAL, EA_CLOCK, EA_CAN, EA_BUS, EA_ECC, EA_NMI } ea_fault;

typedef struct {
    ea_state state;
    ea_fault fault;
    uint8_t position, primary;
    uint32_t assembly, revision, boot;
    uint32_t last_probe, last_rx, received;
    dr_status observation;
    uint16_t nonce, last_id, observed_nonce;
    uint8_t pending;
    bool payload_ready;
} ea_node;

typedef bool (*ea_append)(unsigned index, uint64_t value);
void ea_start(ea_node *node, const uint8_t record[EA_RECORD_BYTES], const uint32_t uid[3],
              const volatile uint64_t journal[EA_SLOTS], ea_append append);
void ea_inhibit(ea_node *node, ea_fault reason);
bool ea_primary(const ea_node *node);
bool ea_probe(ea_node *node, uint8_t peer, uint32_t now, cf_frame *frame);
bool ea_allowed(const ea_node *node, const cf_frame *frame);
void ea_observe(ea_node *node, const cf_frame *frame, uint32_t now);
void ea_expire(ea_node *node, uint32_t now);
