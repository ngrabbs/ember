#include "stm32_board.h"
#include "stm32g0xx_hal.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <reent.h>
#include "FreeRTOS.h"
#include "task.h"

enum { CORE_HZ = 16000000u, UART_BAUD = 115200u, RX_SIZE = 128u, I2C_TIMEOUT_MS = 10u };
#ifdef IHU_ENGINEERING_A
static volatile uint8_t uart_rx[RX_SIZE];
static volatile uint32_t rx_losses;
uint32_t ihu_console_losses(void) { return rx_losses; }
#else
static uint8_t uart_rx[RX_SIZE];
#endif
static volatile uint8_t rx_head, rx_tail;
#ifndef IHU_ENGINEERING_A
static I2C_HandleTypeDef i2c;
#endif
static uint32_t reset_reason;
#ifndef IHU_ENGINEERING_A
static uint32_t boot_id;
#endif

static struct {
    uint32_t cookie, generation, panic;
} retention __attribute__((section(".noinit")));

void _init(void) {}

uint32_t ihu_milliseconds(void) { return TIM2->CNT; }
uint32_t HAL_GetTick(void) { return ihu_milliseconds(); }
#ifndef IHU_ENGINEERING_A
uint32_t ihu_boot_id(void) { return boot_id; }
#endif
uint32_t ihu_reset_reason(void) { return reset_reason; }

void ihu_device_id(char *id, size_t size)
{
    const uint32_t *uid = (const uint32_t *)UID_BASE;
    snprintf(id, size, "%08" PRIx32 "%08" PRIx32 "%08" PRIx32, uid[0], uid[1], uid[2]);
}

void ihu_board_init(void)
{
    RCC->APBENR1 |= RCC_APBENR1_TIM2EN | RCC_APBENR1_USART5EN;
    RCC->APBENR2 |= RCC_APBENR2_SYSCFGEN;
    RCC->IOPENR |= RCC_IOPENR_GPIODEN | RCC_IOPENR_GPIOBEN;
    (void)RCC->IOPENR;
    (void)RCC->APBENR1;

    DBG->APBFZ1 |= DBG_APB_FZ1_DBG_TIM2_STOP | DBG_APB_FZ1_DBG_IWDG_STOP;
    TIM2->PSC = CORE_HZ / 1000u - 1u;
    TIM2->ARR = UINT32_MAX;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->CR1 = TIM_CR1_CEN;

    GPIOB->BSRR = 1u << 25;
    GPIOB->MODER = (GPIOB->MODER & ~(3u << 18)) | (1u << 18);

    /* Release the UCPD dead-battery pull-down on PD2 before enabling UART. */
    SYSCFG->CFGR1 |= SYSCFG_CFGR1_UCPD1_STROBE | SYSCFG_CFGR1_UCPD2_STROBE;
    GPIOD->AFR[0] = (GPIOD->AFR[0] & ~(255u << 8)) | (0x33u << 8);
    GPIOD->PUPDR = (GPIOD->PUPDR & ~(15u << 4)) | (1u << 4);
    GPIOD->MODER = (GPIOD->MODER & ~(15u << 4)) | (10u << 4);
    USART5->BRR = (CORE_HZ + UART_BAUD / 2u) / UART_BAUD;
    USART5->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE_RXFNEIE;
    NVIC_SetPriority(USART3_4_5_6_LPUART1_IRQn, 2);
    NVIC_EnableIRQ(USART3_4_5_6_LPUART1_IRQn);

    uint32_t flags = RCC->CSR;
    if (retention.cookie != 0x49485542u || (flags & RCC_CSR_PWRRSTF)) {
        retention.cookie = 0x49485542u;
        retention.generation = 0;
        retention.panic = 0;
    }
    reset_reason = retention.panic ? retention.panic : flags;
    retention.panic = 0;
    RCC->CSR |= RCC_CSR_RMVF;

#ifndef IHU_ENGINEERING_A
    /* Standalone board only. Engineering A reserves a flash boot ID before CAN. */
    const uint32_t *uid = (const uint32_t *)UID_BASE;
    boot_id = uid[0] ^ uid[1] ^ uid[2] ^ (++retention.generation * 0x9e3779b9u);
    if (!boot_id) boot_id = 1;
#endif
}

void USART3_4_5_6_LPUART1_IRQHandler(void)
{
    uint32_t status = USART5->ISR;
#ifdef IHU_ENGINEERING_A
    /* Reserve the last free slot for a non-ASCII loss marker. A full
     * ring therefore already ends in a marker. Never splice the text
     * on either side of a lost byte into a valid probe. */
    uint32_t errors = status & (USART_ISR_FE | USART_ISR_NE | USART_ISR_ORE);
    /* Clear only faults observed in this snapshot. New faults still need
     * a loss marker on the next interrupt. ISR and ICR bits correspond. */
    USART5->ICR = errors & (USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF);
    if ((status & USART_ISR_RXNE_RXFNE) || errors) {
        uint8_t byte = (status & USART_ISR_RXNE_RXFNE) ? (uint8_t)USART5->RDR : 0;
        uint8_t next = (rx_head + 1u) % RX_SIZE;
        if (errors || next == rx_tail || (next + 1u) % RX_SIZE == rx_tail) {
            rx_losses++;
            byte = 0xff;
        }
        if (next != rx_tail) {
            uart_rx[rx_head] = byte;
            rx_head = next;
        }
    }
#else
    if (status & USART_ISR_RXNE_RXFNE) {
        uint8_t byte = (uint8_t)USART5->RDR;
        uint8_t next = (rx_head + 1u) % RX_SIZE;
        if (next != rx_tail && !(status & (USART_ISR_FE | USART_ISR_NE))) {
            uart_rx[rx_head] = byte;
            rx_head = next;
        }
    }
    USART5->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF;
#endif
}

int ihu_console_read(void)
{
    if (rx_tail == rx_head) return -1;
    uint8_t byte = uart_rx[rx_tail];
    rx_tail = (rx_tail + 1u) % RX_SIZE;
    return byte;
}

size_t ihu_console_write(const char *data, size_t size)
{
    size_t sent = 0;
    uint32_t deadline = ihu_milliseconds() + 8u;
    while (sent < size && (int32_t)(ihu_milliseconds() - deadline) < 0) {
        if (USART5->ISR & USART_ISR_TXE_TXFNF) USART5->TDR = (uint8_t)data[sent++];
    }
    return sent;
}

void ihu_board_led(bool on)
{
    GPIOB->BSRR = on ? (1u << 9) : (1u << 25);
}

void ihu_watchdog_start(void)
{
    IWDG->KR = 0xccccu;
    IWDG->KR = 0x5555u;
    IWDG->PR = 4u; /* 32 kHz nominal / 64. */
    IWDG->RLR = 1999u;
    uint32_t started = ihu_milliseconds();
    while (IWDG->SR && ihu_milliseconds() - started < 20u) {}
    ihu_watchdog_feed();
}

void ihu_watchdog_feed(void) { IWDG->KR = 0xaaaau; }

_Noreturn void ihu_board_reset(uint32_t reason)
{
    retention.panic = reason;
    __DSB();
    NVIC_SystemReset();
    for (;;) {}
}

#ifndef IHU_ENGINEERING_A
void ihu_i2c_init(void)
{
    RCC->IOPENR |= RCC_IOPENR_GPIOAEN | RCC_IOPENR_GPIOBEN;
    (void)RCC->IOPENR;
    GPIOA->OTYPER |= 1u << 10;
    GPIOA->PUPDR &= ~(3u << 20);
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~(15u << 8)) | (6u << 8);
    GPIOA->MODER = (GPIOA->MODER & ~(3u << 20)) | (2u << 20);
    GPIOB->OTYPER |= 1u << 8;
    GPIOB->PUPDR &= ~(3u << 16);
    GPIOB->AFR[1] = (GPIOB->AFR[1] & ~15u) | 6u;
    GPIOB->MODER = (GPIOB->MODER & ~(3u << 16)) | (2u << 16);
    RCC->CCIPR &= ~RCC_CCIPR_I2C1SEL;
    RCC->APBENR1 |= RCC_APBENR1_I2C1EN;
    (void)RCC->APBENR1;
    i2c.Instance = I2C1;
    i2c.Init.Timing = 0x00734553u; /* Standard-mode at 16 MHz with EPS pull-ups. */
    i2c.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    (void)HAL_I2C_Init(&i2c);
}

static enum eps_error i2c_result(HAL_StatusTypeDef result)
{
    if (result == HAL_OK) return EPS_OK;
    uint32_t error = HAL_I2C_GetError(&i2c);
    if (result == HAL_TIMEOUT || result == HAL_BUSY ||
        (error & HAL_I2C_ERROR_TIMEOUT) || (I2C1->ISR & I2C_ISR_BUSY)) {
        /* Recover the controller after late wiring or a missing bus. GPIO stays open drain. */
        (void)HAL_I2C_DeInit(&i2c);
        (void)HAL_I2C_Init(&i2c);
        return EPS_TIMEOUT;
    }
    return EPS_I2C_ERROR;
}

enum eps_error ihu_i2c_read_register(uint8_t address, uint8_t reg, uint8_t *data, size_t size)
{
    return i2c_result(HAL_I2C_Mem_Read(&i2c, address << 1, reg, I2C_MEMADD_SIZE_8BIT,
                                      data, size, I2C_TIMEOUT_MS));
}

bool ihu_i2c_write(uint8_t address, uint8_t *data, size_t size)
{
    return i2c_result(HAL_I2C_Master_Transmit(&i2c, address << 1, data, size, I2C_TIMEOUT_MS)) == EPS_OK;
}

bool ihu_i2c_receive(uint8_t address, uint8_t *data, size_t size)
{
    return i2c_result(HAL_I2C_Master_Receive(&i2c, address << 1, data, size, I2C_TIMEOUT_MS)) == EPS_OK;
}

#endif

/* Newlib's formatted input/output uses a small heap outside the RTOS stacks. */
extern char _heap_start, _heap_end;
void *_sbrk(ptrdiff_t increment)
{
    static char *next = &_heap_start;
    char *previous = next;
    if (increment < -(ptrdiff_t)((uintptr_t)next - (uintptr_t)&_heap_start) ||
        increment > (ptrdiff_t)((uintptr_t)&_heap_end - (uintptr_t)next)) {
        errno = ENOMEM;
        return (void *)-1;
    }
    next += increment;
    return previous;
}

void __malloc_lock(struct _reent *context)
{
    (void)context;
    vTaskSuspendAll();
}

void __malloc_unlock(struct _reent *context)
{
    (void)context;
    (void)xTaskResumeAll();
}
