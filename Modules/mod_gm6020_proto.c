#include "mod_gm6020_proto.h"

int16_t gm6020_clamp_voltage(int32_t voltage)
{
    if (voltage > GM6020_VOLTAGE_MAX) { return (int16_t)GM6020_VOLTAGE_MAX; }
    if (voltage < GM6020_VOLTAGE_MIN) { return (int16_t)GM6020_VOLTAGE_MIN; }
    return (int16_t)voltage;
}

void gm6020_pack_voltage(int32_t voltage, uint8_t out[2])
{
    int16_t v;

    if (out == 0) { return; }

    v = gm6020_clamp_voltage(voltage);
    /* Big-endian. Shift the unsigned copy, never a negative signed value. */
    out[0] = (uint8_t)(((uint16_t)v >> 8) & 0xFFu);
    out[1] = (uint8_t)((uint16_t)v & 0xFFu);
}

static uint16_t be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

uint8_t gm6020_id_from_fb_id(uint32_t can_id)
{
    if (can_id > GM6020_FB_ID_BASE &&
        can_id <= (GM6020_FB_ID_BASE + GM6020_ID_MAX)) {
        return (uint8_t)(can_id - GM6020_FB_ID_BASE);
    }
    return 0u;
}

bsp_err_e gm6020_unpack_feedback(const uint8_t data[8], gm6020_fb_t *out)
{
    uint16_t angle;

    if (data == 0 || out == 0) { return BSP_ERR_PARAM; }

    angle = be16(&data[0]);
    if (angle > 8191u || data[7] != 0u) {
        return BSP_ERR_CHECK;
    }

    out->angle_raw   = angle;
    out->speed_rpm   = (int16_t)be16(&data[2]);
    out->current_raw = (int16_t)be16(&data[4]);
    out->temp_c      = (int8_t)data[6];

    return BSP_OK;
}
