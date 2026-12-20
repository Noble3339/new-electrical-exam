#include <stdio.h>

#include "mod_gm6020_proto.h"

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

int main(void)
{
    uint8_t data[8];
    uint8_t out[2];
    gm6020_fb_t fb;

    /* Voltage clamp: keep the command inside the 2023 manual range. */
    CHECK(gm6020_clamp_voltage(0) == 0, "clamp 0");
    CHECK(gm6020_clamp_voltage(1000) == 1000, "clamp 1000");
    CHECK(gm6020_clamp_voltage(25000) == 25000, "clamp +25000");
    CHECK(gm6020_clamp_voltage(30000) == 25000, "clamp +30000 -> +25000");
    CHECK(gm6020_clamp_voltage(-30000) == -25000, "clamp -30000 -> -25000");
    CHECK(gm6020_clamp_voltage(-1000) == -1000, "clamp -1000");

    /* Big-endian packing. */
    gm6020_pack_voltage(1000, out);
    CHECK(out[0] == 0x03u && out[1] == 0xE8u, "pack +1000 = 03 E8");
    gm6020_pack_voltage(-1000, out);
    CHECK(out[0] == 0xFCu && out[1] == 0x18u, "pack -1000 = FC 18");
    gm6020_pack_voltage(30000, out);
    CHECK(out[0] == 0x61u && out[1] == 0xA8u, "pack +30000 clamps to 61 A8");
    gm6020_pack_voltage(-30000, out);
    CHECK(out[0] == 0x9Eu && out[1] == 0x58u, "pack -30000 clamps to 9E 58");

    /* Feedback ID -> motor ID. */
    CHECK(gm6020_id_from_fb_id(0x205u) == 1u, "0x205 -> motor 1");
    CHECK(gm6020_id_from_fb_id(0x20Bu) == 7u, "0x20B -> motor 7");
    CHECK(gm6020_id_from_fb_id(0x204u) == 0u, "0x204 is not a feedback ID");
    CHECK(gm6020_id_from_fb_id(0x20Cu) == 0u, "0x20C is out of range");
    CHECK(gm6020_id_from_fb_id(0x1FFu) == 0u, "control ID is not feedback");

    /* Feedback unpack: angle, speed, current, temperature, big-endian. */
    data[0] = 0x12u; data[1] = 0x34u;   /* angle raw 0x1234 & 0x1FFF */
    data[2] = 0x01u; data[3] = 0xF4u;   /* speed 500 rpm */
    data[4] = 0xFFu; data[5] = 0x9Cu;   /* current -100 */
    data[6] = 0x28u; data[7] = 0x00u;   /* temperature 40 C */
    CHECK(gm6020_unpack_feedback(data, &fb) == BSP_OK, "unpack returns OK");
    CHECK(fb.angle_raw == 0x1234u, "angle 0x1234");
    CHECK(fb.speed_rpm == 500, "speed +500");
    CHECK(fb.current_raw == -100, "current -100");
    CHECK(fb.temp_c == 40, "temperature 40");

    data[0] = 0x1Fu; data[1] = 0xFFu;   /* angle 8191, largest valid value */
    data[2] = 0xFFu; data[3] = 0x38u;   /* speed -200 rpm */
    data[6] = 0xF6u;                     /* temperature -10 C */
    CHECK(gm6020_unpack_feedback(data, &fb) == BSP_OK, "unpack negative values");
    CHECK(fb.angle_raw == 0x1FFFu, "angle 8191 accepted");
    CHECK(fb.speed_rpm == -200, "speed -200");
    CHECK(fb.temp_c == -10, "temperature -10");

    data[0] = 0x20u; data[1] = 0x00u;   /* angle 8192, above the protocol range */
    CHECK(gm6020_unpack_feedback(data, &fb) == BSP_ERR_CHECK,
          "angle above 8191 rejected as CHECK");
    data[0] = 0x12u; data[1] = 0x34u;
    data[7] = 0x01u;                     /* DATA[7] must be null */
    CHECK(gm6020_unpack_feedback(data, &fb) == BSP_ERR_CHECK,
          "non-null reserved byte rejected as CHECK");

    CHECK(gm6020_unpack_feedback(data, 0) == BSP_ERR_PARAM, "unpack NULL out");
    CHECK(gm6020_unpack_feedback(0, &fb) == BSP_ERR_PARAM, "unpack NULL data");

    if (g_fail != 0) {
        printf("%d test(s) failed\n", g_fail);
        return 1;
    }
    printf("all tests passed\n");
    return 0;
}
