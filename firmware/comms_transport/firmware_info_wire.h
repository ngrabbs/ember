#pragma once
#include "uart_link.h"
/* Read-only identity, never opens an RF window. Version/SHA + boot + uptime. */
#define UL_FIRMWARE_INFO 0x18
#define UL_FIRMWARE_INFO_ACK 0x19
#define CF_MODEM_FIRMWARE 0x7c
#define CF_MODEM_FIRMWARE_ACK 0x7d
#define FI_SIZE 32u
static inline bool fi_valid(const uint8_t *p,size_t n) {
    return n==FI_SIZE && p[3]<=1 && ul_u32(p+24)!=0;
}
