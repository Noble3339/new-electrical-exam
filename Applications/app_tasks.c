#include "app_tasks.h"
#include "FreeRTOS.h"
#include "task.h"
#include "bsp_log.h"

#define APP_HEARTBEAT_PERIOD_MS 1000u
#define APP_HEARTBEAT_STACK     128u
#define APP_HEARTBEAT_PRIORITY  1u

static void heartbeat_task(void *argument)
{
    TickType_t last_wake = xTaskGetTickCount();

    (void)argument;
    for (;;) {
        (void)bsp_log_write(BSP_LOG_INFO, "TASK", "heartbeat");
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(APP_HEARTBEAT_PERIOD_MS));
    }
}

bsp_err_e app_tasks_start(void)
{
    BaseType_t created;

    created = xTaskCreate(heartbeat_task, "heartbeat", APP_HEARTBEAT_STACK,
                          NULL, APP_HEARTBEAT_PRIORITY, NULL);
    if (created != pdPASS) {
        return BSP_ERR_STATE;
    }

    vTaskStartScheduler();

    /* The scheduler should never return in this application. */
    return BSP_ERR_STATE;
}

void vApplicationMallocFailedHook(void)
{
    taskDISABLE_INTERRUPTS();
    for (;;) {
    }
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    (void)xTask;
    (void)pcTaskName;
    taskDISABLE_INTERRUPTS();
    for (;;) {
    }
}
