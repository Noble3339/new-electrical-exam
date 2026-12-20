#include <stdio.h>
#include <string.h>

#include "mod_gm6020.h"

static int g_fail;

#define CHECK(cond, msg) \
    do { \
        if (cond) { \
            printf("PASS: %s\n", msg); \
        } else { \
            printf("FAIL: %s\n", msg); \
            g_fail++; \
        } \
    } while (0)

static bsp_can_rx_cb_t s_rx_cb;
static bsp_can_frame_t s_last_frame;
static int             s_send_calls;

bsp_err_e bsp_can_register_rx_cb(bsp_can_port_e port, bsp_can_rx_cb_t cb)
{
    if (port != BSP_CAN_1) { return BSP_ERR_PARAM; }
    s_rx_cb = cb;
    return BSP_OK;
}

bsp_err_e bsp_can_send(bsp_can_port_e port, const bsp_can_frame_t *frame,
                       uint32_t timeout_ms)
{
    (void)port;
    (void)timeout_ms;
    if (frame == 0) { return BSP_ERR_PARAM; }
    s_last_frame = *frame;
    s_send_calls++;
    return BSP_OK;
}

static bsp_can_frame_t make_feedback(uint8_t motor, uint16_t angle)
{
    bsp_can_frame_t f;

    memset(&f, 0, sizeof(f));
    f.id      = 0x204u + (uint32_t)motor;
    f.ide     = 0u;
    f.rtr     = 0u;
    f.dlc     = 8u;
    f.data[0] = (uint8_t)(angle >> 8);
    f.data[1] = (uint8_t)(angle & 0xFFu);
    f.data[2] = 0x00u;
    f.data[3] = 0x64u;   /* 100 rpm */
    f.data[6] = 30u;     /* 30 C */
    f.data[7] = 0u;      /* null */
    return f;
}

int main(void)
{
    bsp_can_frame_t f;
    gm6020_fb_t     fb;
    int32_t         volts[MOD_GM6020_NUM] = {0};
    uint32_t        errors;

    CHECK(mod_gm6020_init((bsp_can_port_e)BSP_CAN_MAX) == BSP_ERR_PARAM,
          "init rejects bad port");
    CHECK(mod_gm6020_init(BSP_CAN_1) == BSP_OK, "init binds CAN1");
    CHECK(s_rx_cb != 0, "RX callback registered");
    CHECK(mod_gm6020_get_feedback(1u, &fb) == BSP_ERR_STATE,
          "no feedback before first frame");

    f = make_feedback(1u, 1000u);
    s_rx_cb(BSP_CAN_1, &f);
    CHECK(mod_gm6020_online(1u) == 1, "motor 1 online after valid frame");
    CHECK(mod_gm6020_frames(1u) == 1u, "valid frame counted");
    CHECK(mod_gm6020_rx_errors() == 0u, "no error after valid frame");
    CHECK(mod_gm6020_get_feedback(1u, &fb) == BSP_OK &&
          fb.angle_raw == 1000u && fb.speed_rpm == 100 && fb.temp_c == 30,
          "feedback snapshot matches payload");

    f.ide = 1u;
    s_rx_cb(BSP_CAN_1, &f);
    f.ide = 0u;
    CHECK(mod_gm6020_rx_errors() == 1u, "extended feedback ID rejected as CHECK");

    f.rtr = 1u;
    s_rx_cb(BSP_CAN_1, &f);
    f.rtr = 0u;
    CHECK(mod_gm6020_rx_errors() == 2u, "remote frame rejected as CHECK");

    f.dlc = 7u;
    s_rx_cb(BSP_CAN_1, &f);
    f.dlc = 8u;
    CHECK(mod_gm6020_rx_errors() == 3u, "short DLC rejected as CHECK");

    f.data[7] = 1u;
    s_rx_cb(BSP_CAN_1, &f);
    f.data[7] = 0u;
    CHECK(mod_gm6020_rx_errors() == 4u, "non-null reserved byte rejected as CHECK");

    f.data[0] = 0x20u;
    f.data[1] = 0x00u;
    s_rx_cb(BSP_CAN_1, &f);
    f.data[0] = 0x03u;
    f.data[1] = 0xE8u;
    CHECK(mod_gm6020_rx_errors() == 5u, "angle above 8191 rejected as CHECK");

    errors = mod_gm6020_rx_errors();
    f.id = 0x1FFu;   /* unrelated frame: ignored, not a validation error */
    s_rx_cb(BSP_CAN_1, &f);
    CHECK(mod_gm6020_rx_errors() == errors, "unrelated CAN ID ignored");
    CHECK(mod_gm6020_frames(1u) == 1u, "rejected frames keep old snapshot");

    volts[0] = 1000;
    s_send_calls = 0;
    CHECK(mod_gm6020_send_voltages(volts, 0u) == BSP_OK,
          "send_voltages returns OK");
    CHECK(s_send_calls == 2 && s_last_frame.id == 0x2FFu,
          "send_voltages sends 0x1FF and 0x2FF frames");
    CHECK(mod_gm6020_send_voltages(0, 0u) == BSP_ERR_PARAM,
          "send_voltages rejects NULL array");
    CHECK(mod_gm6020_get_feedback(0u, &fb) == BSP_ERR_PARAM,
          "get_feedback rejects ID 0");
    CHECK(mod_gm6020_get_feedback(8u, &fb) == BSP_ERR_PARAM,
          "get_feedback rejects ID 8");

    if (g_fail != 0) {
        printf("%d test(s) failed\n", g_fail);
        return 1;
    }
    printf("all tests passed\n");
    return 0;
}
