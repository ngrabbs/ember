#include "mcp25625.h"
#include "stm32_board.h"
#include "stm32g0xx_hal.h"

/* Implement the existing IHU CAN worker contract on FDCAN1.
 * The compatibility status fields reflect FDCAN mode and errors. */
enum { MODE_NORMAL = 0u, MODE_LOOPBACK = 0x40u, MODE_CONFIG = 0x80u };
static FDCAN_HandleTypeDef controller;
static uint8_t mode = MODE_CONFIG;
static uint32_t tx_request;

bool mcp_mode_begin(mcp_state *state, uint8_t requested)
{
    if (state->pending ||
        (requested != MODE_NORMAL && requested != MODE_LOOPBACK && requested != MODE_CONFIG)) return false;
    if (mode != MODE_CONFIG && HAL_FDCAN_Stop(&controller) != HAL_OK) {
        state->ready = false;
        return false;
    }

    mode = MODE_CONFIG;
    controller.Init.Mode = requested == MODE_LOOPBACK ? FDCAN_MODE_INTERNAL_LOOPBACK : FDCAN_MODE_NORMAL;
    state->ready = HAL_FDCAN_Init(&controller) == HAL_OK &&
        HAL_FDCAN_ConfigGlobalFilter(&controller, FDCAN_ACCEPT_IN_RX_FIFO0, FDCAN_REJECT,
                                     FDCAN_REJECT_REMOTE, FDCAN_REJECT_REMOTE) == HAL_OK;
    if (state->ready && requested != MODE_CONFIG)
        state->ready = HAL_FDCAN_Start(&controller) == HAL_OK;
    if (state->ready) mode = requested;
    return state->ready;
}

bool mcp_mode(mcp_state *state, uint8_t requested) { return mcp_mode_begin(state, requested); }

bool mcp_init(mcp_state *state)
{
    memset(state, 0, sizeof(*state));
    RCC->IOPENR |= RCC_IOPENR_GPIOAEN;
    RCC->APBENR2 |= RCC_APBENR2_SYSCFGEN;
    (void)RCC->IOPENR;
    SYSCFG->CFGR1 &= ~(SYSCFG_CFGR1_PA11_RMP | SYSCFG_CFGR1_PA12_RMP);
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~((15u << 12) | (15u << 16))) |
                    (3u << 12) | (3u << 16);
    GPIOA->OSPEEDR |= (2u << 22) | (2u << 24);
    GPIOA->MODER = (GPIOA->MODER & ~((3u << 22) | (3u << 24))) |
                   (2u << 22) | (2u << 24);
    RCC->CCIPR2 &= ~RCC_CCIPR2_FDCANSEL;
    RCC->APBENR1 |= RCC_APBENR1_FDCANEN;
    (void)RCC->APBENR1;
    controller.Instance = FDCAN1;
    controller.Init = (FDCAN_InitTypeDef){
        .ClockDivider = FDCAN_CLOCK_DIV1,
        .FrameFormat = FDCAN_FRAME_CLASSIC,
        .AutoRetransmission = DISABLE,
        .TransmitPause = ENABLE,
        .NominalPrescaler = 2,
        .NominalSyncJumpWidth = 2,
        .NominalTimeSeg1 = 13,
        .NominalTimeSeg2 = 2,
        .DataPrescaler = 2,
        .DataSyncJumpWidth = 2,
        .DataTimeSeg1 = 13,
        .DataTimeSeg2 = 2,
        .TxFifoQueueMode = FDCAN_TX_FIFO_OPERATION,
    };
    return mcp_mode(state, MODE_CONFIG);
}

bool mcp_send(mcp_state *state, const cf_frame *frame)
{
    if (!state->ready || state->pending || mode == MODE_CONFIG ||
        frame->id > 0x7ffu || frame->size > 8u) return false;
    FDCAN_TxHeaderTypeDef header = {
        .Identifier = frame->id,
        .IdType = FDCAN_STANDARD_ID,
        .TxFrameType = FDCAN_DATA_FRAME,
        .DataLength = frame->size,
        .ErrorStateIndicator = FDCAN_ESI_ACTIVE,
        .BitRateSwitch = FDCAN_BRS_OFF,
        .FDFormat = FDCAN_CLASSIC_CAN,
        .TxEventFifoControl = FDCAN_NO_TX_EVENTS,
    };
    if (HAL_FDCAN_AddMessageToTxFifoQ(&controller, &header, frame->data) != HAL_OK) return false;
    tx_request = HAL_FDCAN_GetLatestTxFifoQRequestBuffer(&controller);
    state->sent_at = ihu_milliseconds();
    state->pending = true;
    return true;
}

void mcp_poll_tx(mcp_state *state, uint32_t now)
{
    if (!state->pending) return;
    if (!(FDCAN1->TXBRP & tx_request)) {
        if (FDCAN1->TXBTO & tx_request) ++state->tx_ok;
        else ++state->tx_fail;
    } else if (now - state->sent_at >= 50u) {
        (void)HAL_FDCAN_AbortTxRequest(&controller, tx_request);
        ++state->tx_timeout;
    } else return;
    state->pending = false;
}

bool mcp_receive(mcp_state *state, cf_frame *frame)
{
    if (FDCAN1->IR & FDCAN_IR_RF0L) {
        FDCAN1->IR = FDCAN_IR_RF0L;
        ++state->rx_overflow;
    }
    if (!HAL_FDCAN_GetRxFifoFillLevel(&controller, FDCAN_RX_FIFO0)) return false;
    FDCAN_RxHeaderTypeDef header;
    uint8_t data[64];
    if (HAL_FDCAN_GetRxMessage(&controller, FDCAN_RX_FIFO0, &header, data) != HAL_OK) return false;
    ++state->rx;
    if (header.IdType != FDCAN_STANDARD_ID || header.RxFrameType != FDCAN_DATA_FRAME ||
        header.FDFormat != FDCAN_CLASSIC_CAN || header.DataLength > 8u) {
        ++state->rx_bad;
        return false;
    }
    frame->id = (uint16_t)header.Identifier;
    frame->size = (uint8_t)header.DataLength;
    memcpy(frame->data, data, frame->size);
    return true;
}

uint8_t mcp_register(uint8_t address)
{
    switch (address) {
    case 0x0e: return (FDCAN1->PSR & FDCAN_PSR_BO) ? MODE_CONFIG : mode;
    case 0x2a: case 0x29: case 0x28: return 0; /* MCP25625 timing registers do not exist on FDCAN. */
    case 0x1c: return FDCAN1->ECR & 255u;
    case 0x1d: return (FDCAN1->ECR >> 8) & 127u;
    case 0x2d: {
        uint32_t status = FDCAN1->PSR;
        return ((status & FDCAN_PSR_BO) ? 0x20u : 0u) |
               ((status & FDCAN_PSR_EP) ? 0x18u : 0u) |
               ((status & FDCAN_PSR_EW) ? 1u : 0u);
    }
    default: return 0xff;
    }
}
