#ifndef BSP_UART_H
#define BSP_UART_H

#include <stdint.h>
#include "bsp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BSP_UART_1 = 0,     /* C board silkscreen UART1: USART6 (PG14/PG9) */
    BSP_UART_2,         /* C board silkscreen UART2: USART1 (PA9/PB7) */
    BSP_UART_MAX
} bsp_uart_port_e;

typedef struct {
    uint32_t baudrate;
} bsp_uart_cfg_t;

/* Completion callback for the *_it functions; runs in interrupt context. */
typedef void (*bsp_uart_done_cb_t)(bsp_uart_port_e port, bsp_err_e result);

bsp_err_e bsp_uart_init(bsp_uart_port_e port, const bsp_uart_cfg_t *cfg);
bsp_err_e bsp_uart_deinit(bsp_uart_port_e port);

/* Blocking send / receive. */
bsp_err_e bsp_uart_send(bsp_uart_port_e port, const uint8_t *buf,
                        uint16_t len, uint32_t timeout_ms);
bsp_err_e bsp_uart_receive(bsp_uart_port_e port, uint8_t *buf,
                           uint16_t len, uint32_t timeout_ms);

/*
 * Interrupt-driven send / receive. They return immediately.
 * cb may be 0; the buffer must stay valid until the callback runs.
 */
bsp_err_e bsp_uart_send_it(bsp_uart_port_e port, const uint8_t *buf,
                           uint16_t len, bsp_uart_done_cb_t cb);
bsp_err_e bsp_uart_receive_it(bsp_uart_port_e port, uint8_t *buf,
                              uint16_t len, bsp_uart_done_cb_t cb);

/*
 * DMA-driven send / receive. Same callback semantics as the *_it functions;
 * the buffer must stay valid until the callback runs.
 */
bsp_err_e bsp_uart_send_dma(bsp_uart_port_e port, const uint8_t *buf,
                            uint16_t len, bsp_uart_done_cb_t cb);
bsp_err_e bsp_uart_receive_dma(bsp_uart_port_e port, uint8_t *buf,
                               uint16_t len, bsp_uart_done_cb_t cb);

#ifdef __cplusplus
}
#endif

#endif /* BSP_UART_H */
