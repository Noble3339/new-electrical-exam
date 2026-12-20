#include <stdio.h>
#include <string.h>

#include "mod_oled.h"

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

/* Capture every transfer the OLED module would send over I2C. */
#define MAX_WRITES  32
#define MAX_LEN     256

static uint8_t  g_buf[MAX_WRITES][MAX_LEN];
static uint16_t g_len[MAX_WRITES];
static int      g_writes;

bsp_err_e bsp_i2c_write(bsp_i2c_port_e port, uint8_t dev_addr,
                        const uint8_t *data, uint16_t len, uint32_t timeout_ms)
{
    (void)port;
    (void)dev_addr;
    (void)timeout_ms;

    if (data == 0 || len > MAX_LEN || g_writes >= MAX_WRITES) {
        return BSP_ERR_PARAM;
    }
    memcpy(g_buf[g_writes], data, len);
    g_len[g_writes] = len;
    g_writes++;
    return BSP_OK;
}

int main(void)
{
    static const uint8_t font_a[5] = {0x7Eu, 0x11u, 0x11u, 0x11u, 0x7Eu};
    static const uint8_t font_b[5] = {0x7Fu, 0x49u, 0x49u, 0x49u, 0x36u};
    int i;

    /* Init sends one command stream: control 0x00, 0xAE ... 0xAF. */
    g_writes = 0;
    CHECK(mod_oled_init(BSP_I2C_1, 0x3Cu) == BSP_OK, "init ok");
    CHECK(g_writes == 1, "init sends one transaction");
    CHECK(g_len[0] > 2u && g_buf[0][0] == 0x00u && g_buf[0][1] == 0xAEu,
          "init stream starts 00 AE");
    CHECK(g_buf[0][g_len[0] - 1u] == 0xAFu, "init stream ends AF");

    CHECK(mod_oled_clear() == BSP_OK, "clear ok");
    CHECK(mod_oled_draw_text(0u, 0u, "AB") == BSP_OK, "draw AB");

    g_writes = 0;
    CHECK(mod_oled_flush() == BSP_OK, "flush ok");
    CHECK(g_writes == 16, "flush = 8 pages x (cmds + data)");

    /* Write 0: page 0 command (00 B0 00 10); write 1: page 0 data (40 ...). */
    CHECK(g_len[0] == 4u && g_buf[0][0] == 0x00u && g_buf[0][1] == 0xB0u &&
          g_buf[0][2] == 0x00u && g_buf[0][3] == 0x10u, "page 0 set-window command");
    CHECK(g_len[1] == 129u && g_buf[1][0] == 0x40u, "page 0 data starts 40");
    CHECK(memcmp(&g_buf[1][1], font_a, 5u) == 0, "page 0 col 0 = A");
    CHECK(g_buf[1][6] == 0x00u && memcmp(&g_buf[1][7], font_b, 5u) == 0,
          "page 0 col 6 = B");

    /* Clear then flush: every data page must be zero. */
    CHECK(mod_oled_clear() == BSP_OK, "clear again");
    g_writes = 0;
    (void)mod_oled_flush();
    {
        int cleared = 1;
        for (i = 1; i < 16; i += 2) {
            int j;
            if (g_buf[i][0] != 0x40u || g_len[i] != 129u) { cleared = 0; }
            for (j = 1; j < 129; j++) {
                if (g_buf[i][j] != 0u) { cleared = 0; }
            }
        }
        CHECK(cleared, "cleared pages are all zero");
    }

    /* Parameter checks. */
    CHECK(mod_oled_draw_text(8u, 0u, "X") == BSP_ERR_PARAM, "page 8 rejected");
    CHECK(mod_oled_draw_text(0u, 0u, 0) == BSP_ERR_PARAM, "NULL text rejected");
    CHECK(mod_oled_draw_text(0u, 128u, "X") == BSP_ERR_PARAM, "col 128 rejected");
    CHECK(mod_oled_init(BSP_I2C_MAX, 0x3Cu) == BSP_ERR_PARAM, "bad port rejected");

    if (g_fail != 0) {
        printf("%d test(s) failed\n", g_fail);
        return 1;
    }
    printf("all tests passed\n");
    return 0;
}
