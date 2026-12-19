#include "board.h"
#include "stm32_board.h"
#include "stm32g0xx_hal.h"

static FDCAN_HandleTypeDef can;
extern const uint8_t _assignment[];
extern const volatile uint64_t _journal[];

void ea_hold_tx(void)
{
    RCC->IOPENR |= RCC_IOPENR_GPIOAEN | RCC_IOPENR_GPIOBEN;
    (void)RCC->IOPENR;
    /* Preload recessive before selecting GPIO output. Never mux PB1 to CAN B. */
    GPIOA->BSRR = 1u << 12;
    GPIOB->BSRR = 1u << 1;
    GPIOA->MODER = (GPIOA->MODER & ~(3u << 24)) | (1u << 24);
    GPIOB->MODER = (GPIOB->MODER & ~(3u << 2)) | (1u << 2);
}

static void silence(ea_node *n, ea_fault fault)
{
    ea_hold_tx();
    RCC->APBRSTR1 |= RCC_APBRSTR1_FDCANRST;
    ea_inhibit(n, fault);
}

static bool flash_fault(void)
{
    return (FLASH->ECCR & (FLASH_ECCR_ECCC | FLASH_ECCR_ECCD)) ||
           (FLASH->ECC2R & (FLASH_ECC2R_ECCC | FLASH_ECC2R_ECCD));
}

/* Never return to a failed flash read. Retain the lockout across warm
 * resets without programming flash or invoking the scheduler in NMI. */
#define EA_NMI_MAGIC 0x45414e40u
static volatile uint32_t ea_nmi_latch __attribute__((section(".noinit")));

void NMI_Handler(void)
{
    ea_hold_tx();
    RCC->APBRSTR1 |= RCC_APBRSTR1_FDCANRST;
    ea_nmi_latch = EA_NMI_MAGIC | ((FLASH->ECCR & FLASH_ECCR_ECCD) ? 1u : 0u) |
                   ((FLASH->ECC2R & FLASH_ECC2R_ECCD) ? 2u : 0u);
    ihu_board_reset(ea_nmi_latch);
}

static bool append(unsigned slot, uint64_t value)
{
    if (slot >= EA_SLOTS || _journal[slot] != UINT64_MAX || flash_fault()) return false;
    if (HAL_FLASH_Unlock() != HAL_OK) return false;
    HAL_StatusTypeDef result = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD,
                                                 (uint32_t)&_journal[slot], value);
    return HAL_FLASH_Lock() == HAL_OK && result == HAL_OK && !flash_fault();
}

static bool clock_ok(void)
{
    /* Check the clock tree. Oscillator accuracy still needs bench measurement. */
    return (RCC->CR & (RCC_CR_HSIRDY | RCC_CR_HSIDIV)) == RCC_CR_HSIRDY &&
           (RCC->CFGR & (RCC_CFGR_SWS | RCC_CFGR_HPRE | RCC_CFGR_PPRE)) == RCC_CFGR_SWS_HSISYS &&
           !(RCC->CCIPR2 & RCC_CCIPR2_FDCANSEL);
}

static bool mode_ok(const ea_node *n)
{
    const uint32_t mask = FDCAN_CCCR_MON | FDCAN_CCCR_DAR | FDCAN_CCCR_TEST |
                          FDCAN_CCCR_ASM | FDCAN_CCCR_FDOE | FDCAN_CCCR_BRSE;
    uint32_t expected = FDCAN_CCCR_DAR;
    if (n->state == EA_MONITOR && n->position != n->primary) expected |= FDCAN_CCCR_MON;
    else if (!ea_primary(n)) return false;
    /* 16 MHz / 2 / (1 + 13 + 2) = 500 kbit/s, sample at 87.5%, SJW 2. */
    const uint32_t timing = (1u << FDCAN_NBTP_NBRP_Pos) | (1u << FDCAN_NBTP_NSJW_Pos) |
                            (12u << FDCAN_NBTP_NTSEG1_Pos) | (1u << FDCAN_NBTP_NTSEG2_Pos);
    return n->fault == EA_OK && clock_ok() && FDCAN_CONFIG->CKDIV == FDCAN_CLOCK_DIV1 &&
           FDCAN1->NBTP == timing && (FDCAN1->CCCR & mask) == expected;
}

void ea_board_start(ea_node *n)
{
    ea_hold_tx();
    *n = (ea_node){0};
    if ((ea_nmi_latch & ~3u) == EA_NMI_MAGIC) {
        silence(n, EA_NMI);
        return;
    }
    if (flash_fault()) {
        silence(n, EA_ECC);
        return;
    }
    if (FLASH_SIZE != 512u * 1024u || !(FLASH->OPTR & FLASH_OPTR_nSWAP_BANK) ||
        (uintptr_t)_assignment != 0x0807b000u || (uintptr_t)_journal != 0x0807c000u) {
        silence(n, EA_JOURNAL);
        return;
    }
    RCC->CCIPR2 &= ~RCC_CCIPR2_FDCANSEL;
    if (!clock_ok()) {
        silence(n, EA_CLOCK);
        return;
    }
    ea_start(n, _assignment, (const uint32_t *)UID_BASE, _journal, append);
    if (flash_fault()) {
        silence(n, EA_ECC);
        return;
    }
    if (n->state == EA_SILENT) return;

    RCC->APBENR2 |= RCC_APBENR2_SYSCFGEN;
    (void)RCC->APBENR2;
    SYSCFG->CFGR1 &= ~(SYSCFG_CFGR1_PA11_RMP | SYSCFG_CFGR1_PA12_RMP);
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~(0xffu << 12)) | (0x33u << 12);
    GPIOA->OSPEEDR |= (2u << 22) | (2u << 24);
    GPIOA->MODER = (GPIOA->MODER & ~(3u << 22)) | (2u << 22);
    RCC->APBENR1 |= RCC_APBENR1_FDCANEN;
    (void)RCC->APBENR1;
    can.Instance = FDCAN1;
    can.Init = (FDCAN_InitTypeDef){
        .ClockDivider = FDCAN_CLOCK_DIV1, .FrameFormat = FDCAN_FRAME_CLASSIC,
        .Mode = ea_primary(n) ? FDCAN_MODE_NORMAL : FDCAN_MODE_BUS_MONITORING,
        .AutoRetransmission = DISABLE, .TransmitPause = ENABLE,
        .NominalPrescaler = 2, .NominalSyncJumpWidth = 2,
        .NominalTimeSeg1 = 13, .NominalTimeSeg2 = 2,
        .DataPrescaler = 2, .DataSyncJumpWidth = 2, .DataTimeSeg1 = 13, .DataTimeSeg2 = 2,
        .TxFifoQueueMode = FDCAN_TX_FIFO_OPERATION,
    };
    if (HAL_FDCAN_Init(&can) != HAL_OK ||
        HAL_FDCAN_ConfigGlobalFilter(&can, FDCAN_ACCEPT_IN_RX_FIFO0, FDCAN_REJECT,
                                      FDCAN_REJECT_REMOTE, FDCAN_REJECT_REMOTE) != HAL_OK ||
        !mode_ok(n) || HAL_FDCAN_Start(&can) != HAL_OK) {
        silence(n, EA_CAN);
        return;
    }
    uint32_t started = ihu_milliseconds();
    while ((FDCAN1->CCCR & FDCAN_CCCR_INIT) && ihu_milliseconds() - started < 10u) {}
    if (!mode_ok(n) || (FDCAN1->CCCR & FDCAN_CCCR_INIT) || FDCAN1->TXBRP ||
        (FDCAN1->PSR & FDCAN_PSR_BO)) {
        silence(n, EA_CAN);
        return;
    }
    /* Only a verified primary ever connects FDCAN1 to the transceiver TXD. */
    if (ea_primary(n)) GPIOA->MODER = (GPIOA->MODER & ~(3u << 24)) | (2u << 24);
}

static bool healthy(ea_node *n)
{
    if (n->state == EA_SILENT) return false;
    if (flash_fault()) {
        silence(n, EA_ECC);
        return false;
    }
    if (!mode_ok(n) || (FDCAN1->CCCR & FDCAN_CCCR_INIT) ||
        (FDCAN1->PSR & FDCAN_PSR_BO) || (FDCAN1->IR & FDCAN_IR_RF0L)) {
        silence(n, EA_BUS);
        return false;
    }
    return true;
}

bool ea_send_probe(ea_node *n, uint8_t peer, uint32_t now)
{
    cf_frame f;
    if (!healthy(n) || !ea_probe(n, peer, now, &f)) return false;
    FDCAN_TxHeaderTypeDef header = {
        .Identifier = f.id, .IdType = FDCAN_STANDARD_ID, .TxFrameType = FDCAN_DATA_FRAME,
        .DataLength = FDCAN_DLC_BYTES_8, .FDFormat = FDCAN_CLASSIC_CAN,
        .BitRateSwitch = FDCAN_BRS_OFF, .ErrorStateIndicator = FDCAN_ESI_ACTIVE,
        .TxEventFifoControl = FDCAN_NO_TX_EVENTS,
    };
    if (!ea_allowed(n, &f) || !mode_ok(n) ||
        HAL_FDCAN_AddMessageToTxFifoQ(&can, &header, f.data) != HAL_OK) {
        silence(n, EA_CAN);
        return false;
    }
    return true;
}

void ea_poll(ea_node *n, uint32_t now)
{
    if (!healthy(n)) return;
    /* A blocked hardware request must not outlive its application deadline. */
    if (FDCAN1->TXBRP && now - n->last_probe >= DR_TIMEOUT_MS) {
        silence(n, EA_BUS);
        return;
    }
    ea_expire(n, now);
    for (unsigned i = 0; i < 8 && HAL_FDCAN_GetRxFifoFillLevel(&can, FDCAN_RX_FIFO0); i++) {
        FDCAN_RxHeaderTypeDef h;
        uint8_t data[64];
        if (HAL_FDCAN_GetRxMessage(&can, FDCAN_RX_FIFO0, &h, data) != HAL_OK) {
            silence(n, EA_CAN);
            return;
        }
        if (h.IdType != FDCAN_STANDARD_ID || h.RxFrameType != FDCAN_DATA_FRAME ||
            h.FDFormat != FDCAN_CLASSIC_CAN || h.DataLength > 8) continue;
        cf_frame frame = {.id = (uint16_t)h.Identifier, .size = (uint8_t)h.DataLength};
        memcpy(frame.data, data, frame.size);
        ea_observe(n, &frame, now);
    }
}
