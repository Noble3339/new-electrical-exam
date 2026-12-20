#ifndef BSP_I2C_H
#define BSP_I2C_H

#include <stdint.h>
#include "bsp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BSP_I2C_1 = 0,      /* user I2C port: C board -> hardware I2C2, PF0=SDA / PF1=SCL */
    BSP_I2C_MAX
} bsp_i2c_port_e;

typedef struct {
    uint32_t speed_hz;  /* only 100000 or 400000 in this version */
} bsp_i2c_cfg_t;

/* Called from the I2C interrupt when a *_it transfer finishes. */
typedef void (*bsp_i2c_done_cb_t)(bsp_i2c_port_e port, bsp_err_e result);

bsp_err_e bsp_i2c_init(bsp_i2c_port_e port, const bsp_i2c_cfg_t *cfg);
bsp_err_e bsp_i2c_deinit(bsp_i2c_port_e port);

/* Blocking raw transfer: no register address, the first byte is data. */
bsp_err_e bsp_i2c_write(bsp_i2c_port_e port, uint8_t dev_addr,
                        const uint8_t *data, uint16_t len, uint32_t timeout_ms);
bsp_err_e bsp_i2c_read(bsp_i2c_port_e port, uint8_t dev_addr,
                       uint8_t *data, uint16_t len, uint32_t timeout_ms);

/* Blocking register transfer. mem_addr_bytes is 1 or 2. */
bsp_err_e bsp_i2c_mem_write(bsp_i2c_port_e port, uint8_t dev_addr,
                            uint16_t mem_addr, uint8_t mem_addr_bytes,
                            const uint8_t *data, uint16_t len, uint32_t timeout_ms);
bsp_err_e bsp_i2c_mem_read(bsp_i2c_port_e port, uint8_t dev_addr,
                           uint16_t mem_addr, uint8_t mem_addr_bytes,
                           uint8_t *data, uint16_t len, uint32_t timeout_ms);

/* Interrupt-driven register transfer. cb may be 0; it runs in interrupt context. */
bsp_err_e bsp_i2c_mem_write_it(bsp_i2c_port_e port, uint8_t dev_addr,
                               uint16_t mem_addr, uint8_t mem_addr_bytes,
                               const uint8_t *data, uint16_t len,
                               bsp_i2c_done_cb_t cb);
bsp_err_e bsp_i2c_mem_read_it(bsp_i2c_port_e port, uint8_t dev_addr,
                              uint16_t mem_addr, uint8_t mem_addr_bytes,
                              uint8_t *data, uint16_t len,
                              bsp_i2c_done_cb_t cb);

/*
 * Probe every 7-bit address 0x08..0x77 and list the ones that ACK.
 * Returns BSP_OK even when found == 0; parameters must be valid.
 */
bsp_err_e bsp_i2c_scan(bsp_i2c_port_e port, uint8_t *addrs, uint8_t max,
                       uint8_t *found, uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif

#endif /* BSP_I2C_H */
