#ifndef BSP_SPI_H
#define BSP_SPI_H

#include <stdint.h>
#include "bsp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    /* C board user SPI port: hardware SPI2, PB12=CS, PB13=SCK, PB14=MISO, PB15=MOSI */
    BSP_SPI_1 = 0,
    BSP_SPI_MAX
} bsp_spi_port_e;

/* Standard SPI clock mode: (CPOL, CPHA). */
typedef enum {
    BSP_SPI_MODE_0 = 0,     /* CPOL=0, CPHA=0: sample on first clock edge */
    BSP_SPI_MODE_1,         /* CPOL=0, CPHA=1: sample on second clock edge */
    BSP_SPI_MODE_2,         /* CPOL=1, CPHA=0: sample on first clock edge */
    BSP_SPI_MODE_3,         /* CPOL=1, CPHA=1: sample on second clock edge */
    BSP_SPI_MODE_MAX
} bsp_spi_mode_e;

typedef enum {
    BSP_SPI_MSB_FIRST = 0,
    BSP_SPI_LSB_FIRST,
    BSP_SPI_BIT_ORDER_MAX
} bsp_spi_bit_order_e;

typedef struct {
    /*
     * Requested SCK rate in Hz. The driver picks the closest standard
     * prescaler (PCLK1 / 2 .. PCLK1 / 256) that does NOT exceed clock_hz.
     * The actual rate can therefore be lower than requested.
     */
    uint32_t            clock_hz;
    bsp_spi_mode_e      mode;
    bsp_spi_bit_order_e bit_order;
} bsp_spi_cfg_t;

/* Completion callback for *_it / *_dma; runs in interrupt context. */
typedef void (*bsp_spi_done_cb_t)(bsp_spi_port_e port, bsp_err_e result);

/* Initialize or reconfigure a port; the CS pin is left deselected (high). */
bsp_err_e bsp_spi_init(bsp_spi_port_e port, const bsp_spi_cfg_t *cfg);
bsp_err_e bsp_spi_deinit(bsp_spi_port_e port);

/*
 * Chip-select helpers for the port's CS pin. select() drives CS low,
 * deselect() drives CS high. Transfers do not touch CS, so a multi-part
 * transaction can keep CS asserted across several transfer calls.
 */
bsp_err_e bsp_spi_select(bsp_spi_port_e port);
bsp_err_e bsp_spi_deselect(bsp_spi_port_e port);

/*
 * Blocking full-duplex transfer, 8 bits per frame.
 * At least one of tx / rx must be non-NULL.
 *   tx == 0: receive-only; the HAL clocks the bus by sending the current
 *            contents of rx as dummy TX data. Pass a tx buffer filled with
 *            0xFF if the device needs that dummy value.
 *   rx == 0: transmit-only; received bytes are discarded.
 */
bsp_err_e bsp_spi_transfer(bsp_spi_port_e port, const uint8_t *tx,
                           uint8_t *rx, uint16_t len, uint32_t timeout_ms);

/*
 * Interrupt-driven transfer. Returns immediately.
 * cb may be 0; the buffers must stay valid until cb runs.
 * Only one transfer per port may be in progress.
 */
bsp_err_e bsp_spi_transfer_it(bsp_spi_port_e port, const uint8_t *tx,
                              uint8_t *rx, uint16_t len, bsp_spi_done_cb_t cb);

#ifdef __cplusplus
}
#endif

#endif /* BSP_SPI_H */
