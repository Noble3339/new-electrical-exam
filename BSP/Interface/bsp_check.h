#ifndef BSP_CHECK_H
#define BSP_CHECK_H

#include <stdint.h>
#include "bsp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Generic data-validation helpers shared by Modules.
 * CRC-16/CCITT-FALSE: polynomial 0x1021, initial value 0xFFFF,
 * no input/output reflection and no final XOR.
 */

/*
 * Compute the CRC-16 of data[0..len-1].
 * Returns BSP_OK, or BSP_ERR_PARAM if crc is NULL or data is NULL with len > 0.
 * len == 0 is valid and yields the initial value 0xFFFF.
 */
bsp_err_e bsp_crc16(const uint8_t *data, uint16_t len, uint16_t *crc);

/*
 * Verify a frame whose last two bytes are the big-endian CRC-16 of the
 * preceding bytes: frame length len must be at least 2.
 * Returns BSP_OK on a match, BSP_ERR_CHECK on a mismatch and BSP_ERR_PARAM
 * for NULL data or len < 2.
 */
bsp_err_e bsp_check_crc16(const uint8_t *data, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif /* BSP_CHECK_H */
