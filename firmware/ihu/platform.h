#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef IHU_STM32
#include "stm32_board.h"
#else
#include "pico/stdlib.h"
#include "pico/stdio_usb.h"
#include "pico/unique_id.h"
#include "pico/rand.h"
#define IHU_DEVICE_ID_SIZE (2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1)
static inline uint32_t ihu_milliseconds(void) { return to_ms_since_boot(get_absolute_time()); }
static inline uint32_t ihu_boot_id(void) { return get_rand_32(); }
static inline void ihu_device_id(char *id, size_t size) { pico_get_unique_board_id_string(id, size); }
static inline bool ihu_console_connected(void) { return stdio_usb_connected(); }
#endif
