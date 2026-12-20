#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "bsp_log.h"

static bsp_log_sink_t s_sink;
static bsp_log_level_e s_level = BSP_LOG_NONE;
static char s_buf[BSP_LOG_BUF_SIZE];

static char level_char(bsp_log_level_e level)
{
    switch (level) {
    case BSP_LOG_ERROR: return 'E';
    case BSP_LOG_WARN:  return 'W';
    case BSP_LOG_INFO:  return 'I';
    case BSP_LOG_DEBUG: return 'D';
    default:            return '?';
    }
}

bsp_err_e bsp_log_init(bsp_log_sink_t sink, bsp_log_level_e level)
{
    if (sink == 0) {
        return BSP_ERR_PARAM;
    }
    if ((unsigned)level > (unsigned)BSP_LOG_NONE) {
        return BSP_ERR_PARAM;
    }

    s_sink = sink;
    s_level = level;
    return BSP_OK;
}

bsp_err_e bsp_log_set_level(bsp_log_level_e level)
{
    if ((unsigned)level > (unsigned)BSP_LOG_NONE) {
        return BSP_ERR_PARAM;
    }
    s_level = level;
    return BSP_OK;
}

bsp_err_e bsp_log_write(bsp_log_level_e level, const char *tag,
                        const char *fmt, ...)
{
    int n;
    size_t used;
    va_list ap;

    if (s_sink == 0) {
        return BSP_ERR_STATE;
    }
    if ((unsigned)level > (unsigned)BSP_LOG_DEBUG || tag == 0 || fmt == 0) {
        return BSP_ERR_PARAM;
    }
    if (s_level == BSP_LOG_NONE || level > s_level) {
        return BSP_OK;
    }

    n = snprintf(s_buf, sizeof(s_buf), "[%c][%s] ", level_char(level), tag);
    if (n < 0) {
        return BSP_ERR_IO;
    }
    if ((size_t)n >= sizeof(s_buf)) {
        s_buf[sizeof(s_buf) - 1u] = '\0';
        return s_sink(s_buf, (uint16_t)strlen(s_buf));
    }

    used = (size_t)n;
    va_start(ap, fmt);
    n = vsnprintf(s_buf + used, sizeof(s_buf) - used, fmt, ap);
    va_end(ap);
    if (n < 0) {
        return BSP_ERR_IO;
    }

    used = strlen(s_buf);
    if (used + 2u < sizeof(s_buf)) {
        s_buf[used++] = '\r';
        s_buf[used++] = '\n';
        s_buf[used] = '\0';
    }

    return s_sink(s_buf, (uint16_t)strlen(s_buf));
}
