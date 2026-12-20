#include "bsp_check.h"

static uint16_t crc16_update(uint16_t crc, const uint8_t *data, uint16_t len)
{
    uint8_t bit;

    while (len != 0u) {
        crc ^= (uint16_t)((uint16_t)(*data) << 8);
        data++;
        len--;
        for (bit = 0u; bit < 8u; bit++) {
            if ((crc & 0x8000u) != 0u) {
                crc = (uint16_t)((uint16_t)(crc << 1) ^ 0x1021u);
            } else {
                crc = (uint16_t)(crc << 1);
            }
        }
    }
    return crc;
}

bsp_err_e bsp_crc16(const uint8_t *data, uint16_t len, uint16_t *crc)
{
    if (crc == 0 || (data == 0 && len != 0u)) {
        return BSP_ERR_PARAM;
    }
    *crc = crc16_update(0xFFFFu, data, len);
    return BSP_OK;
}

bsp_err_e bsp_check_crc16(const uint8_t *data, uint16_t len)
{
    uint16_t  computed;
    uint16_t  stored;
    bsp_err_e ret;

    if (data == 0 || len < 2u) {
        return BSP_ERR_PARAM;
    }

    ret = bsp_crc16(data, (uint16_t)(len - 2u), &computed);
    if (ret != BSP_OK) {
        return ret;
    }
    stored = (uint16_t)((((uint16_t)data[len - 2u]) << 8) |
                        (uint16_t)data[len - 1u]);
    return (computed == stored) ? BSP_OK : BSP_ERR_CHECK;
}
