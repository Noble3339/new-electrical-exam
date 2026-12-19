#ifndef APP_TASKS_H
#define APP_TASKS_H

#include "bsp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Create the application tasks and start the FreeRTOS scheduler.
 * Normally does not return; returns an error code only if startup fails. */
bsp_err_e app_tasks_start(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_TASKS_H */
