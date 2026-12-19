#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifndef IHU_ENGINEERING_A
#include "eps_diagnostics.h"
#endif

enum { IHU_DEVICE_ID_SIZE = 25 };

void ihu_board_init(void);
void ihu_board_led(bool on);
_Noreturn void ihu_board_reset(uint32_t reason);
uint32_t ihu_reset_reason(void);
uint32_t ihu_milliseconds(void);
void ihu_device_id(char *id, size_t size);
void ihu_watchdog_start(void);
void ihu_watchdog_feed(void);
static inline bool ihu_console_connected(void) { return true; }
int ihu_console_read(void);
size_t ihu_console_write(const char *data, size_t size);
#ifdef IHU_ENGINEERING_A
uint32_t ihu_console_losses(void);
#else
uint32_t ihu_boot_id(void);
void ihu_i2c_init(void);
enum eps_error ihu_i2c_read_register(uint8_t address, uint8_t reg, uint8_t *data, size_t size);
bool ihu_i2c_write(uint8_t address, uint8_t *data, size_t size);
bool ihu_i2c_receive(uint8_t address, uint8_t *data, size_t size);
#endif
