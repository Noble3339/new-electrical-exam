#include "bsp_can.h"
#include "can.h"

#define CAN_BITRATE_1M   1000000u
#define CAN_STD_ID_MAX   0x7FFu
#define CAN_EXT_ID_MAX   0x1FFFFFFFu

static uint8_t         s_can_inited[BSP_CAN_MAX];
static bsp_can_rx_cb_t s_rx_cb[BSP_CAN_MAX];

static CAN_HandleTypeDef *can_handle_of(bsp_can_port_e port)
{
    switch (port) {
    case BSP_CAN_1: return &hcan1;
    case BSP_CAN_2: return &hcan2;
    default:        return 0;
    }
}

static bsp_err_e map_hal(HAL_StatusTypeDef st)
{
    if (st == HAL_OK)      { return BSP_OK; }
    if (st == HAL_BUSY)    { return BSP_ERR_BUSY; }
    if (st == HAL_TIMEOUT) { return BSP_ERR_TIMEOUT; }
    return BSP_ERR_IO;
}

static void fill_filter(CAN_FilterTypeDef *f, const bsp_can_cfg_t *cfg,
                        uint32_t bank)
{
    uint32_t id   = cfg->filter_id & CAN_STD_ID_MAX;
    uint32_t mask = cfg->filter_mask & CAN_STD_ID_MAX;

    f->FilterBank           = bank;
    f->FilterMode           = CAN_FILTERMODE_IDMASK;
    f->FilterScale          = CAN_FILTERSCALE_32BIT;
    f->FilterIdHigh         = (uint32_t)(id << 5);
    f->FilterIdLow          = 0u;
    f->FilterMaskIdHigh     = (uint32_t)(mask << 5);
    f->FilterMaskIdLow      = 0u;
    f->FilterFIFOAssignment = CAN_RX_FIFO0;
    f->FilterActivation     = ENABLE;
    f->SlaveStartFilterBank = 14u;
}

bsp_err_e bsp_can_init(bsp_can_port_e port, const bsp_can_cfg_t *cfg)
{
    CAN_HandleTypeDef *h;
    CAN_FilterTypeDef  f;

    if ((unsigned)port >= (unsigned)BSP_CAN_MAX) { return BSP_ERR_PARAM; }
    if (cfg == 0)                                  { return BSP_ERR_PARAM; }
    if (cfg->bitrate != CAN_BITRATE_1M)            { return BSP_ERR_PARAM; }
    if (cfg->mode != BSP_CAN_MODE_NORMAL &&
        cfg->mode != BSP_CAN_MODE_LOOPBACK)        { return BSP_ERR_PARAM; }
    if (cfg->filter_id > CAN_STD_ID_MAX ||
        cfg->filter_mask > CAN_STD_ID_MAX)         { return BSP_ERR_PARAM; }

    h = can_handle_of(port);
    if (h == 0) { return BSP_ERR_PARAM; }

    if (s_can_inited[port] != 0u) {
        if (HAL_CAN_DeactivateNotification(h, CAN_IT_RX_FIFO0_MSG_PENDING) != HAL_OK) {
            return BSP_ERR_IO;
        }
        if (HAL_CAN_Stop(h) != HAL_OK) {
            return BSP_ERR_IO;
        }
        s_can_inited[port] = 0u;
    }

    /* APB1 = 42 MHz, 14 tq per bit -> 1 Mbps (sample point (1 + 11) / 14 = 85.7%). */
    h->Init.Prescaler          = 3u;
    h->Init.Mode               = (cfg->mode == BSP_CAN_MODE_LOOPBACK)
                                 ? CAN_MODE_LOOPBACK : CAN_MODE_NORMAL;
    h->Init.SyncJumpWidth      = CAN_SJW_1TQ;
    h->Init.TimeSeg1           = CAN_BS1_11TQ;
    h->Init.TimeSeg2           = CAN_BS2_2TQ;
    h->Init.TimeTriggeredMode  = DISABLE;
    h->Init.AutoBusOff         = ENABLE;
    h->Init.AutoWakeUp         = DISABLE;
    h->Init.AutoRetransmission = ENABLE;
    h->Init.ReceiveFifoLocked  = DISABLE;
    h->Init.TransmitFifoPriority = DISABLE;

    if (HAL_CAN_Init(h) != HAL_OK) { return BSP_ERR_IO; }

    /*
     * HAL_CAN_Init writes Init.Mode into BTR. Read it back so a failed
     * loopback -> normal switch cannot be reported as "ready".
     */
    {
        uint32_t mode_bits = h->Instance->BTR & (CAN_BTR_LBKM | CAN_BTR_SILM);

        if (cfg->mode == BSP_CAN_MODE_LOOPBACK) {
            if ((mode_bits & CAN_BTR_LBKM) == 0u) { return BSP_ERR_IO; }
        } else {
            if (mode_bits != 0u) { return BSP_ERR_IO; }
        }
    }

    /* CAN1 uses bank 0; CAN2 uses bank 14 (CAN2SB = 14). */
    fill_filter(&f, cfg, (port == BSP_CAN_2) ? 14u : 0u);
    if (HAL_CAN_ConfigFilter(h, &f) != HAL_OK) { return BSP_ERR_IO; }

    if (HAL_CAN_Start(h) != HAL_OK) { return BSP_ERR_IO; }
    if ((h->Instance->MCR & CAN_MCR_INRQ) != 0u) { return BSP_ERR_IO; }

    if (HAL_CAN_ActivateNotification(h, CAN_IT_RX_FIFO0_MSG_PENDING) != HAL_OK) {
        if (HAL_CAN_Stop(h) != HAL_OK) {
            return BSP_ERR_IO;
        }
        return BSP_ERR_IO;
    }

    s_can_inited[port] = 1u;
    return BSP_OK;
}

bsp_err_e bsp_can_register_rx_cb(bsp_can_port_e port, bsp_can_rx_cb_t cb)
{
    if ((unsigned)port >= (unsigned)BSP_CAN_MAX) { return BSP_ERR_PARAM; }
    s_rx_cb[port] = cb;
    return BSP_OK;
}

bsp_err_e bsp_can_send(bsp_can_port_e port, const bsp_can_frame_t *frame,
                       uint32_t timeout_ms)
{
    CAN_HandleTypeDef   *h;
    CAN_TxHeaderTypeDef  tx;
    uint32_t             mailbox = 0u;
    uint32_t             start_ms;
    uint8_t              data[BSP_CAN_MAX_DLC];
    uint8_t              i;
    HAL_StatusTypeDef    st;

    if ((unsigned)port >= (unsigned)BSP_CAN_MAX) { return BSP_ERR_PARAM; }
    if (frame == 0)                                { return BSP_ERR_PARAM; }
    if (frame->dlc > BSP_CAN_MAX_DLC)              { return BSP_ERR_PARAM; }
    if (frame->ide > 1u || frame->rtr > 1u)        { return BSP_ERR_PARAM; }
    if ((frame->ide == 0u && frame->id > CAN_STD_ID_MAX) ||
        (frame->ide != 0u && frame->id > CAN_EXT_ID_MAX)) {
        return BSP_ERR_PARAM;
    }
    if (s_can_inited[port] == 0u)                  { return BSP_ERR_STATE; }

    h = can_handle_of(port);
    if (h == 0) { return BSP_ERR_PARAM; }

    start_ms = HAL_GetTick();
    while (HAL_CAN_GetTxMailboxesFreeLevel(h) == 0u) {
        if (timeout_ms == 0u) { return BSP_ERR_BUSY; }
        if ((HAL_GetTick() - start_ms) >= timeout_ms) { return BSP_ERR_TIMEOUT; }
    }

    tx.StdId = 0u;
    tx.ExtId = 0u;
    tx.IDE   = CAN_ID_STD;
    if (frame->ide != 0u) {
        tx.ExtId = frame->id;
        tx.IDE   = CAN_ID_EXT;
    } else {
        tx.StdId = (uint32_t)frame->id;
    }
    tx.RTR                = (frame->rtr != 0u) ? CAN_RTR_REMOTE : CAN_RTR_DATA;
    tx.DLC                = (uint32_t)frame->dlc;
    tx.TransmitGlobalTime = DISABLE;

    for (i = 0u; i < BSP_CAN_MAX_DLC; i++) {
        data[i] = frame->data[i];
    }

    st = HAL_CAN_AddTxMessage(h, &tx, data, &mailbox);
    return map_hal(st);
}

bsp_err_e bsp_can_deinit(bsp_can_port_e port)
{
    CAN_HandleTypeDef *h;

    if ((unsigned)port >= (unsigned)BSP_CAN_MAX) { return BSP_ERR_PARAM; }
    if (s_can_inited[port] == 0u)                  { return BSP_ERR_STATE; }

    h = can_handle_of(port);
    if (h == 0) { return BSP_ERR_PARAM; }

    if (HAL_CAN_DeactivateNotification(h, CAN_IT_RX_FIFO0_MSG_PENDING) != HAL_OK) {
        return BSP_ERR_IO;
    }
    if (HAL_CAN_DeInit(h) != HAL_OK) { return BSP_ERR_IO; }

    s_can_inited[port] = 0u;
    return BSP_OK;
}

void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
    bsp_can_frame_t    frame;
    CAN_RxHeaderTypeDef rx;
    uint8_t            i;
    bsp_can_port_e     port;

    if (hcan == &hcan1)      { port = BSP_CAN_1; }
    else if (hcan == &hcan2) { port = BSP_CAN_2; }
    else                     { return; }

    while (HAL_CAN_GetRxFifoFillLevel(hcan, CAN_RX_FIFO0) > 0u) {
        for (i = 0u; i < BSP_CAN_MAX_DLC; i++) {
            frame.data[i] = 0u;
        }
        if (HAL_CAN_GetRxMessage(hcan, CAN_RX_FIFO0, &rx, frame.data) != HAL_OK) {
            break;
        }

        if (rx.IDE == CAN_ID_EXT) {
            frame.id  = rx.ExtId;
            frame.ide = 1u;
        } else {
            frame.id  = rx.StdId;
            frame.ide = 0u;
        }
        frame.rtr = (rx.RTR == CAN_RTR_REMOTE) ? 1u : 0u;
        frame.dlc = (uint8_t)rx.DLC;

        if (s_rx_cb[port] != 0) {
            s_rx_cb[port](port, &frame);
        }
    }
}
