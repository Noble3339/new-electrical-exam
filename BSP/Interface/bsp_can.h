#ifndef BSP_CAN_H
#define BSP_CAN_H

#include <stdint.h>
#include "bsp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BSP_CAN_MAX_DLC 8u

typedef enum {
    BSP_CAN_1 = 0,
    BSP_CAN_2,
    BSP_CAN_MAX
} bsp_can_port_e;

typedef enum {
    BSP_CAN_MODE_NORMAL   = 0,
    BSP_CAN_MODE_LOOPBACK = 1
} bsp_can_mode_e;

typedef struct {
    uint32_t       bitrate;      /* only 1000000 is supported in this version */
    uint32_t       filter_id;    /* 11-bit standard ID */
    uint32_t       filter_mask;  /* 1 = compare this bit, 0 = accept all */
    bsp_can_mode_e mode;
} bsp_can_cfg_t;

typedef struct {
    uint32_t id;                 /* 11-bit standard or 29-bit extended */
    uint8_t  ide;                /* 0 = standard frame, 1 = extended frame */
    uint8_t  rtr;                /* 0 = data frame, 1 = remote frame */
    uint8_t  dlc;                /* 0..8 */
    uint8_t  data[BSP_CAN_MAX_DLC];
} bsp_can_frame_t;

/* Called from the CAN RX interrupt. Keep it short and never block. */
typedef void (*bsp_can_rx_cb_t)(bsp_can_port_e port,
                                const bsp_can_frame_t *frame);

/* Initialize, or reconfigure an already initialized controller (stops it first). */
bsp_err_e bsp_can_init(bsp_can_port_e port, const bsp_can_cfg_t *cfg);

/* Register the RX callback; pass 0 to clear it. May be called before init. */
bsp_err_e bsp_can_register_rx_cb(bsp_can_port_e port, bsp_can_rx_cb_t cb);

/*
 * Wait up to timeout_ms for a free TX mailbox, then queue one frame.
 * BSP_OK means the frame is queued in a mailbox, not that the bus ACKed it.
 * timeout_ms == 0 means do not wait: BSP_ERR_BUSY if no mailbox is free.
 */
bsp_err_e bsp_can_send(bsp_can_port_e port, const bsp_can_frame_t *frame,
                       uint32_t timeout_ms);

bsp_err_e bsp_can_deinit(bsp_can_port_e port);

#ifdef __cplusplus
}
#endif

#endif /* BSP_CAN_H */
