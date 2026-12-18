#include "bsp_uart.h"
#include "usart.h"

static uint8_t s_uart_inited[BSP_UART_MAX];

static UART_HandleTypeDef *uart_handle_of(bsp_uart_port_e port)
{
    switch (port) {
    case BSP_UART_1: return &huart1;
    default:         return 0;
    }
}

bsp_err_e bsp_uart_init(bsp_uart_port_e port, const bsp_uart_cfg_t *cfg)
{
    UART_HandleTypeDef *h;

    if ((unsigned)port >= (unsigned)BSP_UART_MAX) { return BSP_ERR_PARAM; }
    if (cfg == 0 || cfg->baudrate == 0u)           { return BSP_ERR_PARAM; }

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
    return BSP_OK;
}

bsp_err_e bsp_uart_send(bsp_uart_port_e port, const uint8_t *buf,
                        uint16_t len, uint32_t timeout_ms)
{
    UART_HandleTypeDef *h;
    HAL_StatusTypeDef st;

    if ((unsigned)port >= (unsigned)BSP_UART_MAX) { return BSP_ERR_PARAM; }
    if (buf == 0 || len == 0u)                     { return BSP_ERR_PARAM; }
    if (s_uart_inited[port] == 0u)                 { return BSP_ERR_STATE; }

    h = uart_handle_of(port);
    if (h == 0) { return BSP_ERR_PARAM; }

    st = HAL_UART_Transmit(h, (uint8_t *)buf, len, timeout_ms);
    if (st == HAL_BUSY)    { return BSP_ERR_BUSY; }
    if (st == HAL_TIMEOUT) { return BSP_ERR_TIMEOUT; }
    if (st != HAL_OK)      { return BSP_ERR_IO; }
    return BSP_OK;
}

bsp_err_e bsp_uart_deinit(bsp_uart_port_e port)
{
    UART_HandleTypeDef *h;

    if ((unsigned)port >= (unsigned)BSP_UART_MAX) { return BSP_ERR_PARAM; }
    if (s_uart_inited[port] == 0u)                 { return BSP_ERR_STATE; }

    h = uart_handle_of(port);
    if (h == 0) { return BSP_ERR_PARAM; }

    if (HAL_UART_DeInit(h) != HAL_OK) {
        return BSP_ERR_IO;
    }

    s_uart_inited[port] = 0u;
    return BSP_OK;
}
