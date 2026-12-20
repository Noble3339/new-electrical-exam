#include <stdio.h>
#include <string.h>

#include "bsp_check.h"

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
    static const uint8_t text[9] = {
        '1', '2', '3', '4', '5', '6', '7', '8', '9'
    };
    uint8_t  frame[11];
    uint16_t crc;

    CHECK(bsp_crc16(text, 9u, &crc) == BSP_OK && crc == 0x29B1u,
          "CRC-16/CCITT-FALSE of 123456789 = 0x29B1");
    CHECK(bsp_crc16(0, 0u, &crc) == BSP_OK && crc == 0xFFFFu,
          "CRC of empty input = 0xFFFF");
    CHECK(bsp_crc16(text, 9u, 0) == BSP_ERR_PARAM, "NULL output rejected");
    CHECK(bsp_crc16(0, 1u, &crc) == BSP_ERR_PARAM, "NULL data with length rejected");

    memcpy(frame, text, 9u);
    frame[9] = 0x29u;
    frame[10] = 0xB1u;
    CHECK(bsp_check_crc16(frame, 11u) == BSP_OK, "valid frame passes CRC");

    frame[4] ^= 0xFFu;
    CHECK(bsp_check_crc16(frame, 11u) == BSP_ERR_CHECK,
          "corrupted payload returns CHECK");
    frame[4] ^= 0xFFu;

    frame[10] ^= 0x01u;
    CHECK(bsp_check_crc16(frame, 11u) == BSP_ERR_CHECK,
          "corrupted CRC returns CHECK");
    frame[10] ^= 0x01u;

    CHECK(bsp_check_crc16(0, 11u) == BSP_ERR_PARAM, "NULL frame rejected");
    CHECK(bsp_check_crc16(frame, 1u) == BSP_ERR_PARAM, "short frame rejected");

    if (g_fail != 0) {
        printf("%d test(s) failed\n", g_fail);
        return 1;
    }
    printf("all tests passed\n");
    return 0;
}
