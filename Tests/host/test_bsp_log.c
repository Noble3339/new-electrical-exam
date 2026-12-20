#include <stdio.h>
#include <string.h>

#include "bsp_log.h"

static char g_out[512];
static size_t g_out_len;
static int g_fail;

static bsp_err_e capture_sink(const char *data, uint16_t len)
{
    if (data == 0) { return BSP_ERR_PARAM; }
    if (g_out_len + (size_t)len >= sizeof(g_out)) { return BSP_ERR_IO; }

    memcpy(g_out + g_out_len, data, len);
    g_out_len += (size_t)len;
    g_out[g_out_len] = '\0';
    return BSP_OK;
}

static bsp_err_e fail_sink(const char *data, uint16_t len)
{
    (void)data;
    (void)len;
    return BSP_ERR_TIMEOUT;
}

static void reset_out(void)
{
    g_out_len = 0u;
    g_out[0] = '\0';
}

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
    bsp_err_e e;

    reset_out();
    e = bsp_log_write(BSP_LOG_INFO, "TEST", "before init");
    CHECK(e == BSP_ERR_STATE, "write before init returns STATE");

    CHECK(bsp_log_init(NULL, BSP_LOG_INFO) == BSP_ERR_PARAM,
          "init with NULL sink rejected");
    CHECK(bsp_log_init(capture_sink, (bsp_log_level_e)99) == BSP_ERR_PARAM,
          "init with invalid level rejected");
    CHECK(bsp_log_init(capture_sink, BSP_LOG_INFO) == BSP_OK,
          "init with sink + INFO");

    reset_out();
    e = bsp_log_write(BSP_LOG_INFO, "TEST", "hello %d", 42);
    CHECK(e == BSP_OK, "INFO write returns OK");
    CHECK(strcmp(g_out, "[I][TEST] hello 42\r\n") == 0,
          "output format is [I][TEST] hello 42\\r\\n");

    reset_out();
    e = bsp_log_write(BSP_LOG_DEBUG, "TEST", "hidden");
    CHECK(e == BSP_OK && g_out_len == 0u, "DEBUG suppressed at INFO");

    reset_out();
    e = bsp_log_write(BSP_LOG_WARN, "TEST", "warn");
    CHECK(e == BSP_OK && strcmp(g_out, "[W][TEST] warn\r\n") == 0,
          "WARN passes at INFO");

    reset_out();
    CHECK(bsp_log_write(BSP_LOG_INFO, NULL, "x") == BSP_ERR_PARAM,
          "NULL tag rejected");
    CHECK(bsp_log_write(BSP_LOG_INFO, "TEST", NULL) == BSP_ERR_PARAM,
          "NULL fmt rejected");
    CHECK(bsp_log_write((bsp_log_level_e)99, "TEST", "x") == BSP_ERR_PARAM,
          "invalid message level rejected");
    CHECK(bsp_log_write((bsp_log_level_e)-1, "TEST", "x") == BSP_ERR_PARAM,
          "negative message level rejected");
    CHECK(bsp_log_write(BSP_LOG_NONE, "TEST", "x") == BSP_ERR_PARAM,
          "NONE is not a message level");

    CHECK(bsp_log_set_level(BSP_LOG_WARN) == BSP_OK, "set_level(WARN) accepted");
    reset_out();
    e = bsp_log_write(BSP_LOG_INFO, "TEST", "filtered");
    CHECK(e == BSP_OK && g_out_len == 0u, "set_level(WARN) filters INFO");

    CHECK(bsp_log_set_level(BSP_LOG_DEBUG) == BSP_OK, "set_level(DEBUG) accepted");
    reset_out();
    e = bsp_log_write(BSP_LOG_DEBUG, "T", "dbg");
    CHECK(e == BSP_OK && strcmp(g_out, "[D][T] dbg\r\n") == 0,
          "DEBUG passes when level is DEBUG");

    CHECK(bsp_log_set_level(BSP_LOG_INFO) == BSP_OK, "set_level(INFO) accepted");
    CHECK(bsp_log_set_level((bsp_log_level_e)99) == BSP_ERR_PARAM,
          "set_level(invalid) rejected");
    reset_out();
    e = bsp_log_write(BSP_LOG_INFO, "LONG", "%0500d", 7);
    CHECK(e == BSP_OK, "long message still sent");
    CHECK(g_out_len <= (size_t)BSP_LOG_BUF_SIZE - 1u,
          "long message truncated to buffer size");
    CHECK(strlen(g_out) == g_out_len, "truncated output is NUL-terminated");

    CHECK(bsp_log_init(fail_sink, BSP_LOG_INFO) == BSP_OK,
          "init with failing sink");
    e = bsp_log_write(BSP_LOG_INFO, "TEST", "x");
    CHECK(e == BSP_ERR_TIMEOUT, "sink error is propagated");
    CHECK(bsp_log_init(capture_sink, BSP_LOG_INFO) == BSP_OK,
          "re-init with capture sink");
    CHECK(bsp_log_init(NULL, BSP_LOG_INFO) == BSP_ERR_PARAM,
          "NULL sink rejected after init");

    CHECK(bsp_log_set_level(BSP_LOG_NONE) == BSP_OK, "set_level(NONE) accepted");
    reset_out();
    e = bsp_log_write(BSP_LOG_ERROR, "TEST", "suppressed");
    CHECK(e == BSP_OK && g_out_len == 0u, "NONE suppresses all messages");

    if (g_fail != 0) {
        printf("%d test(s) failed\n", g_fail);
        return 1;
    }

    printf("all tests passed\n");
    return 0;
}
