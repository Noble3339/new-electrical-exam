#ifndef BSP_UART_H
#define BSP_UART_H

#include <stdint.h>
#include "bsp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BSP_UART_1 = 0,
    BSP_UART_MAX
} bsp_uart_port_e;

typedef struct {
    uint32_t baudrate;
} bsp_uart_cfg_t;

bsp_err_e bsp_uart_init(bsp_uart_port_e port, const bsp_uart_cfg_t *cfg);
bsp_err_e bsp_uart_send(bsp_uart_port_e port, const uint8_t *buf,
                        uint16_t len, uint32_t timeout_ms);
bsp_err_e bsp_uart_deinit(bsp_uart_port_e port);

#ifdef __cplusplus
}
#endif

#endif /* BSP_UART_H */
