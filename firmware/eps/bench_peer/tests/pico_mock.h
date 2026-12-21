#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <assert.h>

/* Host-only SPI/register model. Simulated timing and ACK, no peripheral I/O. */
extern uint32_t tick;
extern uint8_t regs[128], cursor, stuck, stuck_pin, overflow_after_check;
extern bool pins[32], connected, mock_watchdog;
extern const char *input;
enum { GPIO_OUT, GPIO_IN, GPIO_FUNC_SPI, GPIO_FUNC_SIO, SPI_CPOL_0, SPI_CPHA_0,
       SPI_MSB_FIRST, spi1 };
#define gpio_init(n) ((void)0)
#define gpio_set_dir(n,d) ((void)0)
#define gpio_set_function(n,f) ((void)0)
#define gpio_pull_up(n) ((void)0)
#define gpio_put(n,v) (pins[n]=(v))
#define gpio_get(n) (pins[n] ^ (stuck_pin == (n)))
#define spi_init(...) ((void)0)
#define spi_set_format(...) ((void)0)
#define stdio_init_all() ((void)0)
#define tight_loop_contents() ((void)0)
#define watchdog_caused_reboot() mock_watchdog
#define watchdog_enable(...) ((void)0)
#define watchdog_update() ((void)0)
#define sleep_ms(n) ((void)0)
#define sleep_us(n) ((void)0)
#define time_us_64() ((uint64_t)tick * 1000)
#define get_absolute_time() tick
#define to_ms_since_boot(t) (t)
#define stdio_usb_connected() connected
#define getchar_timeout_us(t) (*input ? *input++ : -1)
static inline uint32_t get_rand_32(void) { static uint32_t serial; return ++serial; }

static inline void spi_write_blocking(int bus, const uint8_t *data, size_t n)
{
    assert(bus == spi1 && !pins[19]);
    static bool writing;
    if (writing) {
        memcpy(regs + cursor, data, n);
        if (cursor == 0x0f) regs[0x0e] = data[0] & 0xe0;
        writing = false;
    } else if (data[0] == 0xc0) {
        memset(regs, 0, sizeof(regs));
        regs[0x0e] = 0x80;
    } else if (data[0] == 3) cursor = data[1];
    else if (data[0] == 2) {
        assert(n == 2);
        cursor = data[1];
        writing = true;
    } else if (data[0] == 5) {
        regs[data[1]] = (regs[data[1]] & ~data[2]) | (data[2] & data[3]);
    } else {
        assert(data[0] == 0x81 && !pins[16] && pins[18] && !(regs[0x30] & 8));
        regs[0x30] |= 8;
    }
}
static inline void spi_read_blocking(int bus, int fill, uint8_t *out, size_t n)
{
    assert(bus == spi1 && !fill && !pins[19]);
    memcpy(out, regs + cursor, n);
    if (stuck && cursor == stuck) out[0] ^= 1;
    if (cursor == 0x2d && overflow_after_check) {
        regs[0x2d] = overflow_after_check;
        overflow_after_check = 0;
    }
}
