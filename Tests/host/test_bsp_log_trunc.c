#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/*
 * Regression test for older MSVCRT / MinGW C libraries whose snprintf and
 * vsnprintf return -1 on truncation. Capture the real formatter first, then
 * redirect the calls inside bsp_log.c to these wrappers.
 */
static int real_vsnprintf(char *buf, size_t size, const char *fmt, va_list ap)
{
    return vsnprintf(buf, size, fmt, ap);
}

static int fake_vsnprintf(char *buf, size_t size, const char *fmt, va_list ap)
{
    va_list copy;
    int n;

    va_copy(copy, ap);
    n = real_vsnprintf(buf, size, fmt, copy);
    va_end(copy);
    if (n >= 0 && (size_t)n >= size) {
        if (size > 0u) {
            buf[size - 1u] = '\0';
        }
        return -1;
    }
    return n;
}

static int fake_snprintf(char *buf, size_t size, const char *fmt, ...)
{
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = fake_vsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return n;
}

#define vsnprintf fake_vsnprintf
#define snprintf  fake_snprintf

#include "../../BSP/Interface/bsp_log.c"

static char   g_out[512];
static size_t g_out_len;
static int    g_fail;

static bsp_err_e capture_sink(const char *data, uint16_t len)
{
    if (data == 0) { return BSP_ERR_PARAM; }
    if (g_out_len + (size_t)len >= sizeof(g_out)) { return BSP_ERR_IO; }

    memcpy(g_out + g_out_len, data, len);
    g_out_len += (size_t)len;
    g_out[g_out_len] = '\0';
    return BSP_OK;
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
    char      long_tag[200];
    bsp_err_e e;

    CHECK(bsp_log_init(capture_sink, BSP_LOG_INFO) == BSP_OK,
          "init capture sink");

    reset_out();
    e = bsp_log_write(BSP_LOG_INFO, "LONG", "%0300d", 7);
    CHECK(e == BSP_OK, "negative vsnprintf on truncation is not IO");
    CHECK(g_out_len == (size_t)BSP_LOG_BUF_SIZE - 1u,
          "truncated log is still sent");
    CHECK(strlen(g_out) == g_out_len, "truncated output is NUL-terminated");
    CHECK(strncmp(g_out, "[I][LONG] ", 10u) == 0, "prefix survives truncation");

    reset_out();
    e = bsp_log_write(BSP_LOG_INFO, "T", "ok %d", 5);
    CHECK(e == BSP_OK && strcmp(g_out, "[I][T] ok 5\r\n") == 0,
          "short message format unchanged");

    memset(long_tag, 'T', sizeof(long_tag) - 1u);
    long_tag[sizeof(long_tag) - 1u] = '\0';
    reset_out();
    e = bsp_log_write(BSP_LOG_INFO, long_tag, "x");
    CHECK(e == BSP_OK, "negative snprintf on prefix truncation is not IO");
    CHECK(g_out_len == (size_t)BSP_LOG_BUF_SIZE - 1u,
          "truncated prefix is still sent");

    if (g_fail != 0) {
        printf("%d test(s) failed\n", g_fail);
        return 1;
    }
    printf("all tests passed\n");
    return 0;
}
