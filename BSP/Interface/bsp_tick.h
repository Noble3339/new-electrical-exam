#ifndef BSP_TICK_H
#define BSP_TICK_H

#include <stdint.h>
#include "bsp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Initialize the 1 ms time base. */
bsp_err_e bsp_tick_init(void);

/* Milliseconds since boot. Wraps naturally at 2^32 ms (~49.7 days). */
uint32_t bsp_tick_ms(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_TICK_H */
