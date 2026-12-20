#ifndef MOD_GM6020_PROTO_H
#define MOD_GM6020_PROTO_H

#include <stdint.h>
#include "bsp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * RoboMaster GM6020 protocol helpers. Pure functions: no HAL or bus; only the
 * shared error type from bsp_err.h is used for validation results.
 *
 * Control frame (standard ID, 8 data bytes):
 *   0x1FF controls motors 1..4, 0x2FF controls motors 5..7.
 *   Every motor gets 2 bytes, big-endian signed voltage command.
 *   The 2023 manual gives -25000..25000 (older manuals -30000..30000);
 *   we clamp to -25000..25000 so one command is valid on every version.
 *   The unit is millivolts, so 1000 is about 1 V.
 *
 * Feedback frame (standard ID 0x204 + motor ID, 0x205..0x20B, 1 kHz):
 *   data[0..1] mechanical angle 0..8191 (13 bits)
 *   data[2..3] speed, rpm (signed)
 *   data[4..5] current, raw value (signed)
 *   data[6]    temperature, degrees C (signed)
 *   data[7]    reserved
 */

#define GM6020_VOLTAGE_MAX   25000
#define GM6020_VOLTAGE_MIN   (-25000)

#define GM6020_CTRL_ID_1_4   0x1FFu
#define GM6020_CTRL_ID_5_7   0x2FFu
#define GM6020_FB_ID_BASE    0x204u
#define GM6020_ID_MAX        7u

typedef struct {
    uint16_t angle_raw;     /* 0..8191, mechanical angle */
    int16_t  speed_rpm;     /* rpm */
    int16_t  current_raw;   /* raw current feedback */
    int8_t   temp_c;        /* temperature, degrees C */
} gm6020_fb_t;

/* Clamp a voltage command to the GM6020 range. */
int16_t gm6020_clamp_voltage(int32_t voltage);

/* Store a voltage command as 2 big-endian bytes (clamped first). */
void gm6020_pack_voltage(int32_t voltage, uint8_t out[2]);

/* Feedback ID 0x205..0x20B -> motor ID 1..7; anything else -> 0. */
uint8_t gm6020_id_from_fb_id(uint32_t can_id);

/*
 * Decode an 8-byte feedback payload.
 * Returns BSP_ERR_PARAM on NULL arguments, BSP_ERR_CHECK when the frame does
 * not follow the protocol format (angle above 8191 or DATA[7] not null),
 * and BSP_OK on success.
 */
bsp_err_e gm6020_unpack_feedback(const uint8_t data[8], gm6020_fb_t *out);

#ifdef __cplusplus
}
#endif

#endif /* MOD_GM6020_PROTO_H */
