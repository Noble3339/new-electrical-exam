#ifndef MOD_GM6020_H
#define MOD_GM6020_H

#include <stdint.h>
#include "bsp_err.h"
#include "bsp_can.h"
#include "mod_gm6020_proto.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MOD_GM6020_NUM 7u

/*
 * Bind the module to one CAN port and register its RX callback.
 * Call after bsp_can_init(). The BSP keeps one RX callback per port, so one
 * module owns a port at a time.
 */
bsp_err_e mod_gm6020_init(bsp_can_port_e port);

/*
 * Send the voltage command of all seven motors. volts[0..3] go in the 0x1FF
 * frame and volts[4..6] in the 0x2FF frame (last slot sent as 0). Values are
 * clamped by the protocol packer. Returns the first send error.
 */
bsp_err_e mod_gm6020_send_voltages(const int32_t volts[MOD_GM6020_NUM],
                                   uint32_t timeout_ms);

/*
 * Copy the last feedback frame of motor id (1..7). Returns BSP_ERR_STATE
 * while no frame has arrived yet, so the caller can poll without blocking.
 */
bsp_err_e mod_gm6020_get_feedback(uint8_t id, gm6020_fb_t *out);

/* 1 if at least one feedback frame has arrived for id (1..7), else 0. */
int mod_gm6020_online(uint8_t id);

/* Number of feedback frames received for id (1..7) since boot. */
uint32_t mod_gm6020_frames(uint8_t id);

/*
 * Number of CAN frames rejected by the module since boot: either malformed
 * for a GM6020 feedback ID (not a standard 8-byte data frame) or failing
 * protocol validation (BSP_ERR_CHECK).
 */
uint32_t mod_gm6020_rx_errors(void);

#ifdef __cplusplus
}
#endif

#endif /* MOD_GM6020_H */
