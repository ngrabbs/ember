#include "board.h"
#include "stm32_board.h"
#include "stm32g0xx_hal.h"

static FDCAN_HandleTypeDef can;
static d12 traffic;
static d12_rx rx;
static uint32_t mailbox[ROUTES];
static uint32_t cancelling;
static bool driver_fault;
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
    NVIC_DisableIRQ(TIM16_FDCAN_IT0_IRQn);
    d12_fault(&traffic);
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
    rx = (d12_rx){0};
    memset(mailbox, 0, sizeof(mailbox));
    cancelling = 0;
    driver_fault = false;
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
        .TxFifoQueueMode = FDCAN_TX_QUEUE_OPERATION, .StdFiltersNbr = 1,
    };
    FDCAN_FilterTypeDef stop = {
        .IdType = FDCAN_STANDARD_ID, .FilterIndex = 0, .FilterType = FDCAN_FILTER_MASK,
        .FilterConfig = FDCAN_FILTER_TO_RXFIFO1, .FilterID1 = STOP_RX, .FilterID2 = 0x7ff,
    };
    if (HAL_FDCAN_Init(&can) != HAL_OK ||
        HAL_FDCAN_ConfigFilter(&can, &stop) != HAL_OK ||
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
    d12_init(&traffic, n, ihu_milliseconds());
    traffic.clock_ms = ihu_milliseconds;
    FDCAN1->IE = FDCAN_IE_RF0NE | FDCAN_IE_RF1NE;
    FDCAN1->ILE = FDCAN_ILE_EINT0;
    NVIC_SetPriority(TIM16_FDCAN_IT0_IRQn, 1);
    NVIC_EnableIRQ(TIM16_FDCAN_IT0_IRQn);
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
    uint32_t lost = FDCAN1->IR & (FDCAN_IR_RF0L | FDCAN_IR_RF1L);
    if (lost & FDCAN_IR_RF0L) traffic.stats[OTHER].dropped++;
    if (lost & FDCAN_IR_RF1L) traffic.stats[STOP].dropped++;
    if (!mode_ok(n) || (FDCAN1->CCCR & FDCAN_CCCR_INIT) ||
        (FDCAN1->PSR & FDCAN_PSR_BO) || lost) {
        traffic.stats[OTHER].errors++;
        silence(n, EA_BUS);
        return false;
    }
    return true;
}

bool ea_send_probe(ea_node *n, uint8_t peer, uint32_t now)
{
    return healthy(n) && d12_probe(&traffic, n, peer, now);
}

void ea_payload(ea_node *n, bool ready)
{
    if (!healthy(n) || !ea_primary(n)) return;
    if (!ready && (mailbox[PAYLOAD] || mailbox[STOP] ||
                   (n->pending == DR_PAYLOAD_NODE && mailbox[DISCOVERY]))) {
        silence(n, EA_BUS);
        return;
    }
    d12_payload_ready(&traffic, n, ready);
}

bool ea_stop(ea_node *n, bool live, uint32_t now)
{
    if (!healthy(n) || (live && !D07_LIVE_STOP) || live == d07_simulated(&traffic.payload))
        return false;
    return d12_stop(&traffic, n, now);
}

bool ea_recover(ea_node *n) { return healthy(n) && d12_recover(&traffic, n); }
d12_outcome ea_stop_state(void) { return traffic.stop.outcome; }

/* Keep the three-entry hardware FIFOs drained independently of the 1 ms
 * task tick. Only the interrupt produces RX items. No RTOS calls here. */
static void capture(uint32_t fifo)
{
    for (unsigned i = 0; i < 3 && HAL_FDCAN_GetRxFifoFillLevel(&can, fifo); ++i) {
        FDCAN_RxHeaderTypeDef h;
        uint8_t data[64];
        if (HAL_FDCAN_GetRxMessage(&can, fifo, &h, data) != HAL_OK) {
            rx.fault = true;
            return;
        }
        if (h.IdType != FDCAN_STANDARD_ID || h.RxFrameType != FDCAN_DATA_FRAME ||
            h.FDFormat != FDCAN_CLASSIC_CAN || h.BitRateSwitch != FDCAN_BRS_OFF ||
            h.DataLength > 8) continue;
        cf_frame f = {.id = (uint16_t)h.Identifier, .size = (uint8_t)h.DataLength};
        memcpy(f.data, data, f.size);
        d12_push(&rx, &f, ihu_milliseconds());
    }
}

void TIM16_FDCAN_IT0_IRQHandler(void)
{
    FDCAN1->IR = FDCAN_IR_RF0N | FDCAN_IR_RF1N;
    capture(FDCAN_RX_FIFO1);
    capture(FDCAN_RX_FIFO0);
}

static bool idle(void)
{
    return !FDCAN1->TXBRP && !(FDCAN1->RXF0S & FDCAN_RXF0S_F0FL) &&
           !(FDCAN1->RXF1S & FDCAN_RXF1S_F1FL) &&
           rx.control.head == rx.control.tail && rx.routine.head == rx.routine.tail &&
           (FDCAN1->PSR & FDCAN_PSR_ACT) == FDCAN_COM_STATE_IDLE;
}

static bool permitted(const ea_node *n, d12_route r, const cf_frame *f)
{
    if (r >= DISCOVERY) return r == DISCOVERY && ea_allowed(n, f);
    uint8_t type = traffic.tx[r].type;
    switch (r) {
    case STOP: return n->payload_ready && f->id == STOP_TX && type == STOP_REQUEST &&
                      traffic.stopping && traffic.stop.outcome == RUNNING &&
                      d07_can_stop(&traffic.payload);
    case EPS: return f->id == EPS_TX && (type == UL_HELLO || type == UL_FIRMWARE_INFO ||
                                         (type == EPS_HEALTH && traffic.eps.identified));
    case RADIO: return f->id == CF_IHU_ID && (type == UL_HELLO || type == UL_FIRMWARE_INFO ||
                                              (type == RADIO_HEALTH && traffic.radio.identified));
    case PAYLOAD: return n->payload_ready && f->id == CF_PAYLOAD_REQUEST_ID &&
                         (type == UL_HELLO || type == UL_FIRMWARE_INFO ||
                          (type == PL_STATUS && traffic.payload.identified));
    default: return false;
    }
}

static bool submit(const ea_node *n, d12_route r, const cf_frame *f)
{
    FDCAN_TxHeaderTypeDef header = {
        .Identifier = f->id, .IdType = FDCAN_STANDARD_ID, .TxFrameType = FDCAN_DATA_FRAME,
        .DataLength = f->size, .FDFormat = FDCAN_CLASSIC_CAN,
        .BitRateSwitch = FDCAN_BRS_OFF, .ErrorStateIndicator = FDCAN_ESI_ACTIVE,
        .TxEventFifoControl = FDCAN_NO_TX_EVENTS,
    };
    if (!ea_primary(n) || !permitted(n, r, f) || !mode_ok(n) || flash_fault() ||
        (FDCAN1->CCCR & FDCAN_CCCR_INIT) || (FDCAN1->PSR & FDCAN_PSR_BO) ||
        (FDCAN1->IR & (FDCAN_IR_RF0L | FDCAN_IR_RF1L)) || rx.fault) return false;
    /* Do not reuse an entry whose completion arrived after the TXBRP
     * snapshot. Collect its TXBTO/TXBCF evidence first. */
    uint32_t tracked = 0;
    for (unsigned i = STOP; i <= DISCOVERY; ++i) tracked |= mailbox[i];
    if (cancelling || tracked != FDCAN1->TXBRP || (FDCAN1->TXFQS & FDCAN_TXFQS_TFQF) ||
        (r == DISCOVERY && !idle()) || !d12_admissible(&traffic, n, r, ihu_milliseconds()))
        return false;
    if (HAL_FDCAN_AddMessageToTxFifoQ(&can, &header, f->data) != HAL_OK) {
        driver_fault = true;
        return false;
    }
    mailbox[r] = HAL_FDCAN_GetLatestTxFifoQRequestBuffer(&can);
    return true;
}

void ea_poll(ea_node *n, uint32_t now)
{
    if (!healthy(n)) return;
    d12_capture(&traffic, &rx);
    uint32_t observed = ihu_milliseconds();
    if ((int32_t)(observed - now) > 0) now = observed;
    uint32_t pending = FDCAN1->TXBRP;
    uint32_t errors = FDCAN1->IR & (FDCAN_IR_PEA | FDCAN_IR_PED);
    if (errors) {
        FDCAN1->IR = errors;
        if (errors & FDCAN_IR_PEA) d12_bus_error(&traffic, now);
        if (errors & FDCAN_IR_PED) d12_bus_error(&traffic, now);
    }
    for (unsigned r = STOP; r <= DISCOVERY; ++r) {
        if (!mailbox[r]) continue;
        if (pending & mailbox[r]) {
            if (r == DISCOVERY && (int32_t)(now - traffic.probe_end) >= 0) {
                traffic.stats[DISCOVERY].missed++;
                silence(n, EA_BUS);
                return;
            }
            if (r != DISCOVERY) {
                const d12_transaction *t = &traffic.tx[r];
                uint32_t age = now - t->submitted;
                /* The STM32 allowlist contains only short exchanges.
                 * Quarantine a slow entry until hardware resolves it. */
                if (age >= FRAME_MS + CANCEL_MS || now - t->release >= SHORT_MS) {
                    traffic.stats[r].missed++;
                    traffic.stats[r].timeout++;
                    silence(n, EA_BUS);
                    return;
                }
                if (age >= FRAME_MS && !(cancelling & mailbox[r])) {
                    if (HAL_FDCAN_AbortTxRequest(&can, mailbox[r]) != HAL_OK) {
                        silence(n, EA_CAN);
                        return;
                    }
                    cancelling |= mailbox[r];
                }
            }
            pending &= ~mailbox[r];
            continue;
        }
        /* DAR is set. A cleared pending bit alone can also mean lost
         * arbitration or an unacknowledged frame. Never replay it. */
        bool sent = (FDCAN1->TXBTO & mailbox[r]) != 0;
        if ((cancelling & mailbox[r]) && !sent && !(FDCAN1->TXBCF & mailbox[r])) {
            silence(n, EA_BUS);
            return;
        }
        cancelling &= ~mailbox[r];
        d12_confirm(&traffic, n, (d12_route)r, now, sent);
        mailbox[r] = 0;
    }
    if (pending || !d12_drain(&traffic, n, &rx, now)) {
        silence(n, EA_BUS);
        return;
    }
    if (cancelling) return; /* at most CANCEL_MS, RX continues */
    d12_tick(&traffic, n, now, submit);
    if (driver_fault) silence(n, EA_CAN);
    /* Never leave an expired fragment pending in hardware. */
    for (unsigned r = STOP; r < ROUTES; ++r) {
        if (mailbox[r] && (r == DISCOVERY ? !n->pending : !traffic.tx[r].pending_tx)) {
            silence(n, EA_BUS);
            return;
        }
    }
}

bool ea_health_selected(void)
{
    return traffic.peer[EPS].inventory.seen || traffic.peer[RADIO].inventory.seen ||
           traffic.peer[PAYLOAD].inventory.seen || traffic.stopping;
}

void ea_snapshot(ea_report *report)
{
    memcpy(report->stats, traffic.stats, sizeof(report->stats));
    for (unsigned r = EPS; r <= PAYLOAD; ++r) {
        const d12_peer *p = &traffic.peer[r];
        report->boots[r] = p->session ? p->inventory.boot : 0;
        report->samples[r] = p->latest.request;
        report->stamps[r] = p->latest.stamp;
        report->fresh[r] = p->fresh;
    }
    report->routine_peak = traffic.routine.peak;
    report->burst_peak = traffic.burst.peak;
    report->routine_excess = traffic.routine.excess;
    report->burst_excess = traffic.burst.excess;
    report->queued = traffic.probe;
    report->eps = traffic.eps;
    report->radio = traffic.radio;
    report->payload = traffic.payload;
    report->stop = traffic.stop;
}
