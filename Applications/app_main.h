#ifndef APP_MAIN_H
#define APP_MAIN_H

#include <stdint.h>
#include "bsp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Applications layer entry points (bare-metal).
 * app_init() performs the BSP / Module bring-up and prepares the periodic
 * tasks; app_loop() runs one pass of the bare-metal scheduler from while(1).
 */
bsp_err_e app_init(void);
void      app_loop(void);

/* Number of failed bsp_log_write() calls since boot. */
uint32_t  app_log_errors(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_MAIN_H */
