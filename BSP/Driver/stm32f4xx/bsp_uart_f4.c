#include "bsp_uart.h"
#include "usart.h"

static uint8_t            s_uart_inited[BSP_UART_MAX];
static uint8_t            s_tx_busy[BSP_UART_MAX];
static uint8_t            s_rx_busy[BSP_UART_MAX];
static bsp_uart_done_cb_t s_tx_cb[BSP_UART_MAX];
static bsp_uart_done_cb_t s_rx_cb[BSP_UART_MAX];

static UART_HandleTypeDef *uart_handle_of(bsp_uart_port_e port)
{
    switch (port) {
    case BSP_UART_1: return &huart6;   /* C board UART1 (3-pin), log port */
    case BSP_UART_2: return &huart1;   /* C board UART2 (4-pin): PA9=TX, PB7=RX */
    default:         return 0;
    }
}

static int port_of(UART_HandleTypeDef *h)
{
    if (h == &huart6) { return (int)BSP_UART_1; }
    if (h == &huart1) { return (int)BSP_UART_2; }
    return -1;
}

static bsp_err_e map_hal(HAL_StatusTypeDef st)
{
    if (st == HAL_OK)      { return BSP_OK; }
    if (st == HAL_BUSY)    { return BSP_ERR_BUSY; }
    if (st == HAL_TIMEOUT) { return BSP_ERR_TIMEOUT; }
    return BSP_ERR_IO;
}

bsp_err_e bsp_uart_init(bsp_uart_port_e port, const bsp_uart_cfg_t *cfg)
{
    UART_HandleTypeDef *h;

    if ((unsigned)port >= (unsigned)BSP_UART_MAX) { return BSP_ERR_PARAM; }
    if (cfg == 0 || cfg->baudrate == 0u)           { return BSP_ERR_PARAM; }
    if (s_tx_busy[port] != 0u || s_rx_busy[port] != 0u) { return BSP_ERR_BUSY; }

    h = uart_handle_of(port);
    if (h == 0) { return BSP_ERR_PARAM; }

    h->Init.BaudRate     = cfg->baudrate;
    h->Init.WordLength   = UART_WORDLENGTH_8B;
    h->Init.StopBits     = UART_STOPBITS_1;
    h->Init.Parity       = UART_PARITY_NONE;
    h->Init.Mode         = UART_MODE_TX_RX;
    h->Init.HwFlowCtl    = UART_HWCONTROL_NONE;
    h->Init.OverSampling = UART_OVERSAMPLING_16;

    if (HAL_UART_Init(h) != HAL_OK) {
        return BSP_ERR_IO;
    }

    s_uart_inited[port] = 1u;
    s_tx_busy[port]     = 0u;
    s_rx_busy[port]     = 0u;
    s_tx_cb[port]       = 0;
    s_rx_cb[port]       = 0;
    return BSP_OK;
}

bsp_err_e bsp_uart_send(bsp_uart_port_e port, const uint8_t *buf,
                        uint16_t len, uint32_t timeout_ms)
{
    UART_HandleTypeDef *h;

    if ((unsigned)port >= (unsigned)BSP_UART_MAX) { return BSP_ERR_PARAM; }
    if (buf == 0 || len == 0u)                     { return BSP_ERR_PARAM; }
    if (s_uart_inited[port] == 0u)                 { return BSP_ERR_STATE; }

    h = uart_handle_of(port);
    if (h == 0) { return BSP_ERR_PARAM; }

    return map_hal(HAL_UART_Transmit(h, (uint8_t *)buf, len, timeout_ms));
}

bsp_err_e bsp_uart_receive(bsp_uart_port_e port, uint8_t *buf,
                           uint16_t len, uint32_t timeout_ms)
{
    UART_HandleTypeDef *h;

    if ((unsigned)port >= (unsigned)BSP_UART_MAX) { return BSP_ERR_PARAM; }
    if (buf == 0 || len == 0u)                     { return BSP_ERR_PARAM; }
    if (s_uart_inited[port] == 0u)                 { return BSP_ERR_STATE; }

    h = uart_handle_of(port);
    if (h == 0) { return BSP_ERR_PARAM; }

    return map_hal(HAL_UART_Receive(h, buf, len, timeout_ms));
}

bsp_err_e bsp_uart_send_it(bsp_uart_port_e port, const uint8_t *buf,
                           uint16_t len, bsp_uart_done_cb_t cb)
{
    UART_HandleTypeDef *h;
    HAL_StatusTypeDef   st;

    if ((unsigned)port >= (unsigned)BSP_UART_MAX) { return BSP_ERR_PARAM; }
    if (buf == 0 || len == 0u)                     { return BSP_ERR_PARAM; }
    if (s_uart_inited[port] == 0u)                 { return BSP_ERR_STATE; }
    if (s_tx_busy[port] != 0u)                     { return BSP_ERR_BUSY; }

    h = uart_handle_of(port);
    if (h == 0) { return BSP_ERR_PARAM; }

    s_tx_busy[port] = 1u;
    s_tx_cb[port]   = cb;

    st = HAL_UART_Transmit_IT(h, (uint8_t *)buf, len);
    if (st != HAL_OK) {
        s_tx_busy[port] = 0u;
        s_tx_cb[port]   = 0;
        return map_hal(st);
    }
    return BSP_OK;
}

bsp_err_e bsp_uart_receive_it(bsp_uart_port_e port, uint8_t *buf,
                              uint16_t len, bsp_uart_done_cb_t cb)
{
    UART_HandleTypeDef *h;
    HAL_StatusTypeDef   st;

    if ((unsigned)port >= (unsigned)BSP_UART_MAX) { return BSP_ERR_PARAM; }
    if (buf == 0 || len == 0u)                     { return BSP_ERR_PARAM; }
    if (s_uart_inited[port] == 0u)                 { return BSP_ERR_STATE; }
    if (s_rx_busy[port] != 0u)                     { return BSP_ERR_BUSY; }

    h = uart_handle_of(port);
    if (h == 0) { return BSP_ERR_PARAM; }

    s_rx_busy[port] = 1u;
    s_rx_cb[port]   = cb;

    st = HAL_UART_Receive_IT(h, buf, len);
    if (st != HAL_OK) {
        s_rx_busy[port] = 0u;
        s_rx_cb[port]   = 0;
        return map_hal(st);
    }
    return BSP_OK;
}

bsp_err_e bsp_uart_send_dma(bsp_uart_port_e port, const uint8_t *buf,
                            uint16_t len, bsp_uart_done_cb_t cb)
{
    UART_HandleTypeDef *h;
    HAL_StatusTypeDef   st;

    if ((unsigned)port >= (unsigned)BSP_UART_MAX) { return BSP_ERR_PARAM; }
    if (buf == 0 || len == 0u)                     { return BSP_ERR_PARAM; }
    if (s_uart_inited[port] == 0u)                 { return BSP_ERR_STATE; }
    if (s_tx_busy[port] != 0u)                     { return BSP_ERR_BUSY; }

    h = uart_handle_of(port);
    if (h == 0) { return BSP_ERR_PARAM; }

    s_tx_busy[port] = 1u;
    s_tx_cb[port]   = cb;

    st = HAL_UART_Transmit_DMA(h, (uint8_t *)buf, len);
    if (st != HAL_OK) {
        s_tx_busy[port] = 0u;
        s_tx_cb[port]   = 0;
        return map_hal(st);
    }
    return BSP_OK;
}

bsp_err_e bsp_uart_receive_dma(bsp_uart_port_e port, uint8_t *buf,
                               uint16_t len, bsp_uart_done_cb_t cb)
{
    UART_HandleTypeDef *h;
    HAL_StatusTypeDef   st;

    if ((unsigned)port >= (unsigned)BSP_UART_MAX) { return BSP_ERR_PARAM; }
    if (buf == 0 || len == 0u)                     { return BSP_ERR_PARAM; }
    if (s_uart_inited[port] == 0u)                 { return BSP_ERR_STATE; }
    if (s_rx_busy[port] != 0u)                     { return BSP_ERR_BUSY; }

    h = uart_handle_of(port);
    if (h == 0) { return BSP_ERR_PARAM; }

    s_rx_busy[port] = 1u;
    s_rx_cb[port]   = cb;

    st = HAL_UART_Receive_DMA(h, buf, len);
    if (st != HAL_OK) {
        s_rx_busy[port] = 0u;
        s_rx_cb[port]   = 0;
        return map_hal(st);
    }
    return BSP_OK;
}

bsp_err_e bsp_uart_deinit(bsp_uart_port_e port)
{
    UART_HandleTypeDef *h;

    if ((unsigned)port >= (unsigned)BSP_UART_MAX) { return BSP_ERR_PARAM; }
    if (s_uart_inited[port] == 0u)                 { return BSP_ERR_STATE; }
    if (s_tx_busy[port] != 0u || s_rx_busy[port] != 0u) { return BSP_ERR_BUSY; }

    h = uart_handle_of(port);
    if (h == 0) { return BSP_ERR_PARAM; }

    if (HAL_UART_DeInit(h) != HAL_OK) {
        return BSP_ERR_IO;
    }

    s_uart_inited[port] = 0u;
    return BSP_OK;
}

static void tx_done(UART_HandleTypeDef *h, bsp_err_e result)
{
    int               p;
    bsp_uart_done_cb_t cb;

    p = port_of(h);
    if (p < 0) { return; }

    s_tx_busy[p] = 0u;
    cb = s_tx_cb[p];
    s_tx_cb[p] = 0;
    if (cb != 0) { cb((bsp_uart_port_e)p, result); }
}

static void rx_done(UART_HandleTypeDef *h, bsp_err_e result)
{
    int               p;
    bsp_uart_done_cb_t cb;

    p = port_of(h);
    if (p < 0) { return; }

    s_rx_busy[p] = 0u;
    cb = s_rx_cb[p];
    s_rx_cb[p] = 0;
    if (cb != 0) { cb((bsp_uart_port_e)p, result); }
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    tx_done(huart, BSP_OK);
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    rx_done(huart, BSP_OK);
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    int p = port_of(huart);

    if (p < 0) { return; }

    /*
     * HAL sets RxState / gState back to READY when the aborted direction is
     * finished. Only notify the direction that actually ended; an RX error
     * must not mark an in-flight TX as completed.
     */
    if (s_rx_busy[p] != 0u && huart->RxState == HAL_UART_STATE_READY) {
        rx_done(huart, BSP_ERR_IO);
    }
    if (s_tx_busy[p] != 0u && huart->gState == HAL_UART_STATE_READY) {
        tx_done(huart, BSP_ERR_IO);
    }
}
