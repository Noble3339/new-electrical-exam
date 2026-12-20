#ifndef BSP_LOG_H
#define BSP_LOG_H

#include <stdint.h>
#include "bsp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BSP_LOG_BUF_SIZE 128u

/* bsp_log_write() formats into one static buffer: do not call it from an ISR
 * while the main context is logging. */

typedef enum {
    BSP_LOG_ERROR = 0,
    BSP_LOG_WARN  = 1,
    BSP_LOG_INFO  = 2,
    BSP_LOG_DEBUG = 3,
    BSP_LOG_NONE  = 4
} bsp_log_level_e;

/* Sink returns an error code so failures are not silently swallowed. */
typedef bsp_err_e (*bsp_log_sink_t)(const char *data, uint16_t len);

bsp_err_e bsp_log_init(bsp_log_sink_t sink, bsp_log_level_e level);
bsp_err_e bsp_log_set_level(bsp_log_level_e level);
/* Output is truncated to BSP_LOG_BUF_SIZE; truncation is not an error. */
bsp_err_e bsp_log_write(bsp_log_level_e level, const char *tag,
                        const char *fmt, ...);

#ifdef __cplusplus
}
#endif

#endif /* BSP_LOG_H */
