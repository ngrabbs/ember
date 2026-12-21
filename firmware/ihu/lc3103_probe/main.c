/* Isolated BQ-02 stimulus only. No scheduler, stack, sensor or radio application. */
#include "config.h"
#include "probe.h"
#include "stm32g0xx_hal.h"
#include <inttypes.h>
#include <stdio.h>

#define LINE_ERRORS (USART_ISR_FE | USART_ISR_NE | USART_ISR_ORE | USART_ISR_PE)
#define LINE_BUSY (LINE_ERRORS | USART_ISR_RXNE_RXFNE)
#define RX_COUNT (FDCAN1->RXF0S & FDCAN_RXF0S_F0FL)
#define BAD_PSR (FDCAN_PSR_BO | FDCAN_PSR_EP | FDCAN_PSR_EW)
#define BAD_IR (FDCAN_IR_RF0L | FDCAN_IR_RF0F | FDCAN_IR_RF1N | FDCAN_IR_RF1L | \
                FDCAN_IR_MRAF | FDCAN_IR_TOO | FDCAN_IR_ELO | FDCAN_IR_EP | \
                FDCAN_IR_EW | FDCAN_IR_BO | FDCAN_IR_WDI | FDCAN_IR_PED | FDCAN_IR_ARA)

static probe source;
static uint32_t reset_flags;
static FDCAN_HandleTypeDef can;
typedef struct {
    uint32_t ir, psr, ecr;
} diagnostics;

static struct {
    diagnostics first, tx, end;
    bool fault_seen, tx_sampled;
    uint32_t nbtp, cccr, requested, pending, sent, cancelled;
    uint32_t start, elapsed, tx_us, peer_boot;
    bool submitted, ack;
} evidence;

void _init(void) {}
static uint32_t now(void) { return TIM2->CNT; }
uint32_t HAL_GetTick(void) { return now() / 1000u; }

static void silent(void)
{
    RCC->IOPENR |= RCC_IOPENR_GPIOAEN | RCC_IOPENR_GPIOBEN;
    (void)RCC->IOPENR;
    /* Preload recessive before switching either TX pin to GPIO. */
    GPIOA->BSRR = 1u << 12;
    GPIOB->BSRR = 1u << 1;
    GPIOA->MODER = (GPIOA->MODER & ~(3u << 24)) | (1u << 24);
    GPIOB->MODER = (GPIOB->MODER & ~(3u << 2)) | (1u << 2);
    RCC->APBRSTR1 |= RCC_APBRSTR1_FDCANRST;
    (void)RCC->APBRSTR1;
}

enum {
    PA12_MODE = 1, PA12_LOW = 2, PB1_MODE = 4, PB1_LOW = 8, CAN_RELEASED = 16
};
static unsigned idle_fault;

static bool idle_ok(void)
{
    unsigned fault = 0;
    if (((GPIOA->MODER >> 24) & 3u) != 1) fault |= PA12_MODE;
    if (!(GPIOA->IDR & (1u << 12))) fault |= PA12_LOW;
    if (((GPIOB->MODER >> 2) & 3u) != 1) fault |= PB1_MODE;
    if (!(GPIOB->IDR & (1u << 1))) fault |= PB1_LOW;
    if (!(RCC->APBRSTR1 & RCC_APBRSTR1_FDCANRST)) fault |= CAN_RELEASED;
    if (!fault) return true;
    if (!idle_fault) idle_fault = fault;
    silent();
    source.locked = true;
    source.code = 0;
    return false;
}

void HardFault_Handler(void)
{
    silent();
    NVIC_SystemReset();
}

void NMI_Handler(void) { HardFault_Handler(); }

static bool correct_board(void)
{
    const uint32_t expected[] = SOURCE_UID;
    const volatile uint32_t *actual = (const volatile uint32_t *)UID_BASE;
    return actual[0] == expected[0] && actual[1] == expected[1] && actual[2] == expected[2];
}

static bool clock_ok(void)
{
    return (RCC->CR & (RCC_CR_HSIRDY | RCC_CR_HSIDIV)) == RCC_CR_HSIRDY &&
           (RCC->CFGR & (RCC_CFGR_SWS | RCC_CFGR_HPRE | RCC_CFGR_PPRE)) == RCC_CFGR_SWS_HSISYS &&
           !(RCC->CCIPR2 & RCC_CCIPR2_FDCANSEL);
}

void source_init(void)
{
    silent();
    reset_flags = RCC->CSR;
    RCC->CSR |= RCC_CSR_RMVF;
    RCC->CCIPR2 &= ~RCC_CCIPR2_FDCANSEL;
    RCC->IOPENR |= RCC_IOPENR_GPIODEN;
    RCC->APBENR2 |= RCC_APBENR2_SYSCFGEN;
    RCC->APBENR1 |= RCC_APBENR1_TIM2EN | RCC_APBENR1_USART5EN | RCC_APBENR1_FDCANEN;
    (void)RCC->APBENR1;
    TIM2->PSC = 15; /* 1 MHz, unsigned intervals, wrap at about 71 minutes. */
    TIM2->ARR = UINT32_MAX;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->CR1 = TIM_CR1_CEN;
    SYSCFG->CFGR1 &= ~(SYSCFG_CFGR1_PA11_RMP | SYSCFG_CFGR1_PA12_RMP);
    SYSCFG->CFGR1 |= SYSCFG_CFGR1_UCPD1_STROBE | SYSCFG_CFGR1_UCPD2_STROBE;
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~(0xffu << 12)) | (0x33u << 12);
    GPIOA->OSPEEDR |= (2u << 22) | (2u << 24);
    GPIOA->MODER = (GPIOA->MODER & ~(3u << 22)) | (2u << 22);
    GPIOD->AFR[0] = (GPIOD->AFR[0] & ~(255u << 8)) | (0x33u << 8);
    GPIOD->PUPDR = (GPIOD->PUPDR & ~(15u << 4)) | (1u << 4);
    GPIOD->MODER = (GPIOD->MODER & ~(15u << 4)) | (10u << 4);
    USART5->BRR = 139;
    USART5->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;
    /* Never feed inside a shot or freeze the watchdog under debug. */
    IWDG->KR = 0xccccu;
    IWDG->KR = 0x5555u;
    IWDG->PR = 4u;
    IWDG->RLR = 499u; /* nominal 1 s */
    uint32_t start = now();
    while (IWDG->SR && now() - start < 20000u) {}
    IWDG->KR = 0xaaaau;
    source = (probe){.locked = !correct_board() || !clock_ok() || IWDG->SR};
    if (idle_ok() && !source.locked) source.boot = reserve_boot();
    if (!source.boot) source.locked = true;
    source.last = now();
    source.cooling = true;
    idle_ok();
}

/* RM0444 §36. Normal Classical CAN, disabled automatic retransmission (DAR).
 * PCLK 16 MHz, divider 1, prescaler 2, 1+13+2 TQ, SJW 2. */
static bool profile_ok(void)
{
    const uint32_t timing = (1u << FDCAN_NBTP_NBRP_Pos) | (1u << FDCAN_NBTP_NSJW_Pos) |
                            (12u << FDCAN_NBTP_NTSEG1_Pos) | (1u << FDCAN_NBTP_NTSEG2_Pos);
    const uint32_t mask = FDCAN_CCCR_INIT | FDCAN_CCCR_MON | FDCAN_CCCR_ASM | FDCAN_CCCR_DAR |
                          FDCAN_CCCR_TEST | FDCAN_CCCR_FDOE | FDCAN_CCCR_BRSE;
    return clock_ok() && FDCAN_CONFIG->CKDIV == FDCAN_CLOCK_DIV1 &&
           FDCAN1->NBTP == timing && (FDCAN1->CCCR & mask) == FDCAN_CCCR_DAR;
}

/* PSR reads reset LEC. ECR reads clear CEL. Retain the first indication
 * even if it appears during synchronization or a later sample is clean. */
static diagnostics read_diagnostics(void)
{
    diagnostics d;
    d.ir = FDCAN1->IR;
    d.ecr = FDCAN1->ECR;
    d.psr = FDCAN1->PSR;
    uint32_t lec = d.psr & FDCAN_PSR_LEC;
    if (!evidence.fault_seen && ((d.ir & (BAD_IR | FDCAN_IR_PEA)) || d.ecr ||
        (d.psr & BAD_PSR) || (lec && lec != FDCAN_PSR_LEC))) {
        evidence.first = d;
        evidence.fault_seen = true;
    }
    return d;
}

static bool start(void)
{
    if (!idle_ok() || !correct_board() || !clock_ok()) return false;
    RCC->APBRSTR1 &= ~RCC_APBRSTR1_FDCANRST;
    (void)RCC->APBRSTR1;
    can = (FDCAN_HandleTypeDef){.Instance = FDCAN1, .Init = {
        .ClockDivider = FDCAN_CLOCK_DIV1, .FrameFormat = FDCAN_FRAME_CLASSIC,
        .Mode = FDCAN_MODE_NORMAL, .AutoRetransmission = DISABLE,
        .NominalPrescaler = 2, .NominalSyncJumpWidth = 2,
        .NominalTimeSeg1 = 13, .NominalTimeSeg2 = 2,
        .DataPrescaler = 2, .DataSyncJumpWidth = 2,
        .DataTimeSeg1 = 13, .DataTimeSeg2 = 2,
        .TxFifoQueueMode = FDCAN_TX_FIFO_OPERATION
    }};
    /* Capture even unexpected IDs and remote frames to invalidate the run. */
    if (HAL_FDCAN_Init(&can) != HAL_OK ||
        HAL_FDCAN_ConfigGlobalFilter(&can, FDCAN_ACCEPT_IN_RX_FIFO0, FDCAN_ACCEPT_IN_RX_FIFO0,
                                     FDCAN_FILTER_REMOTE, FDCAN_FILTER_REMOTE) != HAL_OK ||
        HAL_FDCAN_Start(&can) != HAL_OK) return false;
    uint32_t began = now();
    while (FDCAN1->CCCR & FDCAN_CCCR_INIT)
        if (now() - began >= 2000u) return false;
    if (!profile_ok()) return false;
    /* Leave TX disconnected while synchronizing. Require a quiet interval. */
    uint32_t quiet = now();
    do {
        diagnostics d = read_diagnostics();
        if (d.ir || evidence.fault_seen || FDCAN1->TXBRP || RX_COUNT ||
            (USART5->ISR & LINE_BUSY) || now() - began >= 2000u) return false;
        if ((d.psr & FDCAN_PSR_ACT) != FDCAN_COM_STATE_IDLE) quiet = now();
    } while (now() - quiet < 100u);
    return profile_ok() && !FDCAN1->IR && !RX_COUNT && !FDCAN1->TXBRP &&
           !FDCAN1->TXBTO && !FDCAN1->TXBCF;
}

static bool reply(void)
{
    uint8_t data[64];
    FDCAN_RxHeaderTypeDef h;
    if (RX_COUNT != 1 || HAL_FDCAN_GetRxMessage(&can, FDCAN_RX_FIFO0, &h, data) != HAL_OK ||
        h.IdType != FDCAN_STANDARD_ID || h.RxFrameType != FDCAN_DATA_FRAME ||
        h.FDFormat != FDCAN_CLASSIC_CAN || h.BitRateSwitch != FDCAN_BRS_OFF ||
        h.DataLength != FDCAN_DLC_BYTES_8) return false;
    cf_frame f = {.id = h.Identifier, .size = 8};
    memcpy(f.data, data, 8);
    if (!valid_reply(&source, &f)) return false;
    evidence.peer_boot = ul_u32(data + 4);
    return true;
}

static void snapshot(void)
{
    evidence.pending = FDCAN1->TXBRP;
    evidence.sent = FDCAN1->TXBTO;
    evidence.cancelled = FDCAN1->TXBCF;
    evidence.end = read_diagnostics();
    evidence.cccr = FDCAN1->CCCR;
    evidence.nbtp = FDCAN1->NBTP;
    evidence.elapsed = now() - evidence.start;
}

typedef enum {
    SHOT_NONE, SHOT_ACK, SHOT_NO_ACK, SHOT_ACK_REPLY, SHOT_ACK_NO_REPLY,
    SHOT_SETUP, SHOT_UART, SHOT_SUBMIT, SHOT_TX_TIMEOUT, SHOT_INTERRUPTED,
    SHOT_TX_FAULT, SHOT_TX_UNCONFIRMED, SHOT_EARLY_RX, SHOT_RX_FAULT, SHOT_BAD_REPLY, SHOT_INHIBIT
} outcome;

static const char *const labels[] = {
    "NONE", "ACK", "NO_ACK", "ACK_REPLY", "ACK_NO_REPLY",
    "SETUP", "UART", "SUBMIT", "TX_TIMEOUT", "INTERRUPTED",
    "TX_FAULT", "TX_UNCONFIRMED", "EARLY_RX", "RX_FAULT", "BAD_REPLY", "INHIBIT"
};
static outcome result;

static bool received(void)
{
    return (FDCAN1->IR & FDCAN_IR_RF0N) || RX_COUNT;
}

/* Freshly reset, error-active controller. Exactly one ACK error adds
 * eight transmit errors and one logged event, with no receive errors. */
static bool isolated_ack_error(void)
{
    const uint32_t one = (1u << FDCAN_ECR_CEL_Pos) | (8u << FDCAN_ECR_TEC_Pos);
    diagnostics tx = evidence.tx;
    return !evidence.sent && evidence.cancelled == evidence.requested &&
           (tx.ir & FDCAN_IR_PEA) && (tx.psr & FDCAN_PSR_LEC) == FDCAN_PROTOCOL_ERROR_ACK &&
           tx.ecr == one;
}

static outcome attempt(void)
{
    if (!start()) return SHOT_SETUP;
    FDCAN_TxHeaderTypeDef h = {
        .Identifier = source.frame.id, .IdType = FDCAN_STANDARD_ID,
        .TxFrameType = FDCAN_DATA_FRAME, .DataLength = FDCAN_DLC_BYTES_8,
        .FDFormat = FDCAN_CLASSIC_CAN, .BitRateSwitch = FDCAN_BRS_OFF,
        .ErrorStateIndicator = FDCAN_ESI_ACTIVE, .TxEventFifoControl = FDCAN_NO_TX_EVENTS
    };
    if (USART5->ISR & LINE_BUSY) return SHOT_UART;
    GPIOA->MODER = (GPIOA->MODER & ~(3u << 24)) | (2u << 24);
    evidence.start = now();
    if (!profile_ok() || FDCAN1->IR || RX_COUNT ||
        HAL_FDCAN_AddMessageToTxFifoQ(&can, &h, source.frame.data) != HAL_OK) return SHOT_SUBMIT;
    evidence.submitted = true;
    evidence.requested = HAL_FDCAN_GetLatestTxFifoQRequestBuffer(&can);
    __DSB();
    while (FDCAN1->TXBRP) {
        if (received()) return SHOT_EARLY_RX;
        if (now() - evidence.start >= TX_US) return SHOT_TX_TIMEOUT;
        if ((USART5->ISR & LINE_BUSY) || !profile_ok() || (FDCAN1->IR & BAD_IR))
            return SHOT_INTERRUPTED;
    }
    snapshot();
    evidence.tx = evidence.end;
    evidence.tx_sampled = true;
    evidence.tx_us = evidence.elapsed;
    if (evidence.tx_us >= TX_US) return SHOT_TX_TIMEOUT;
    if (!profile_ok() || !evidence.requested || evidence.pending || (evidence.tx.ir & BAD_IR) ||
        (evidence.tx.psr & BAD_PSR) || (USART5->ISR & LINE_BUSY)) return SHOT_TX_FAULT;
    /* A reply present on our first observation of completed TX has
     * ambiguous ordering. Require a clean TX boundary before accepting RX. */
    if (received()) return SHOT_EARLY_RX;
    if (isolated_ack_error()) return SHOT_NO_ACK;
    if (evidence.sent != evidence.requested || evidence.cancelled || evidence.fault_seen)
        return SHOT_TX_UNCONFIRMED;
    evidence.ack = true;
    if (source.frame.id == PULSE_ID) return SHOT_ACK;
    /* Stay active to acknowledge the Feather's reply. No second submission. */
    for (;;) {
        if (!profile_ok() || (FDCAN1->IR & (BAD_IR | FDCAN_IR_PEA)) ||
            (USART5->ISR & LINE_BUSY)) return SHOT_RX_FAULT;
        if (RX_COUNT) {
            if (!reply() || RX_COUNT || now() - evidence.start >= REPLY_US) return SHOT_BAD_REPLY;
            return SHOT_ACK_REPLY;
        }
        if (now() - evidence.start >= REPLY_US) return SHOT_ACK_NO_REPLY;
    }
}

static void shoot(void)
{
    memset(&evidence, 0, sizeof evidence);
    evidence.start = now();
    result = attempt();
    snapshot();
    /* CEL and LEC were consumed by the TX sample. Only the original
     * TEC may remain. Late errors or traffic invalidate a negative test. */
    if (result == SHOT_NO_ACK &&
        (evidence.end.ir != evidence.tx.ir || evidence.end.ecr != 8u ||
         (evidence.end.psr & (BAD_PSR | FDCAN_PSR_LEC)) != FDCAN_PSR_LEC ||
         evidence.pending || evidence.sent || evidence.cancelled != evidence.requested ||
         received() || (USART5->ISR & LINE_BUSY) || !profile_ok())) result = SHOT_TX_UNCONFIRMED;
    if (evidence.ack && result != SHOT_BAD_REPLY &&
        (evidence.fault_seen || RX_COUNT || (result != SHOT_ACK_REPLY && received()) ||
         (USART5->ISR & LINE_BUSY) || !profile_ok())) result = SHOT_RX_FAULT;
    silent(); /* Detach TX before resetting even a stuck pending mailbox. */
    if (!idle_ok()) result = SHOT_INHIBIT;
    source.last = now();
    if (result != SHOT_ACK && result != SHOT_ACK_REPLY &&
        result != SHOT_ACK_NO_REPLY && result != SHOT_NO_ACK) source.locked = true;
}

static void output(const char *s)
{
    while (*s) {
        while (!(USART5->ISR & USART_ISR_TXE_TXFNF)) {}
        USART5->TDR = (uint8_t)*s++;
    }
}

static void report(void)
{
    char line[320];
    idle_ok();
    snprintf(line, sizeof line,
        "BQ02 LC3103 ONLY %s dirty=%u rev=%u uid_match=%u reset=%08" PRIx32
        " %s code=%08" PRIx32 " source_boot=%04x idle_fault=%02x seq=%u id=%03x last_result=%s\r\n",
        SOURCE_GIT, SOURCE_DIRTY, BQ02_REVISION, correct_board(), reset_flags,
        source.locked ? "LOCKED" : "SAFE", source.code, source.boot, idle_fault, source.sequence,
        source.frame.id, labels[result]);
    output(line);
    if (!result) return;
    snprintf(line, sizeof line,
        "submitted=%u ack_seen=%u peer=%08" PRIx32 " start_us=%" PRIu32
        " tx_us=%" PRIu32 " elapsed_us=%" PRIu32 " CCCR=%08" PRIx32 " NBTP=%08" PRIx32
        " request=%" PRIu32 " TXBRP=%" PRIu32 " TXBTO=%" PRIu32 " TXBCF=%" PRIu32
        " IR=%08" PRIx32 " PSR=%08" PRIx32 " ECR=%08" PRIx32 "\r\n",
        evidence.submitted, evidence.ack, evidence.peer_boot, evidence.start,
        evidence.tx_us, evidence.elapsed, evidence.cccr, evidence.nbtp, evidence.requested,
        evidence.pending, evidence.sent, evidence.cancelled,
        evidence.end.ir, evidence.end.psr, evidence.end.ecr);
    output(line);
    snprintf(line, sizeof line,
        "tx_sampled=%u tx_IR=%08" PRIx32 " tx_PSR=%08" PRIx32 " tx_ECR=%08" PRIx32
        " error_seen=%u first_IR=%08" PRIx32 " first_PSR=%08" PRIx32 " first_ECR=%08" PRIx32 "\r\n",
        evidence.tx_sampled, evidence.tx.ir, evidence.tx.psr, evidence.tx.ecr,
        evidence.fault_seen, evidence.first.ir, evidence.first.psr, evidence.first.ecr);
    output(line);
}

void source_poll(void)
{
    idle_ok();
    expire(&source, now());
    uint32_t status = USART5->ISR;
    if (!(status & LINE_BUSY)) return;
    int c = (status & USART_ISR_RXNE_RXFNE) ? (int)USART5->RDR : -1;
    uint32_t errors = (status | USART5->ISR) & LINE_ERRORS;
    if (errors) {
        USART5->ICR = errors;
        c = -1;
    }
    if (c == '\n') idle_ok();
    action a = feed(&source, c, now());
    if (a == MORE) return;
    if (a == SHOOT) shoot();
    if (a == REFUSED) output("refused\r\n");
    report();
}

int main(void)
{
    source_init();
    for (;;) {
        IWDG->KR = 0xaaaau;
        source_poll();
    }
}
