#include "app_tasks.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include "bsp_log.h"

#define APP_HEARTBEAT_PERIOD_MS 1000u
#define APP_HEARTBEAT_STACK     128u
#define APP_HEARTBEAT_PRIORITY  1u

#define APP_WORKER_PERIOD_MS    100u
#define APP_WORKER_STACK        128u
#define APP_WORKER_PRIORITY     2u

#define APP_LOGGER_STACK        256u
#define APP_LOGGER_PRIORITY     3u

#define APP_WORKER_QUEUE_LEN    8u

static QueueHandle_t s_worker_queue;
static SemaphoreHandle_t s_log_mutex;

/* 供 Keil Watch 观察的栈高水位（单位：字）。 */
volatile uint32_t g_wm_heartbeat;
volatile uint32_t g_wm_worker;
volatile uint32_t g_wm_logger;

static void heartbeat_task(void *argument)
{
    TickType_t last_wake = xTaskGetTickCount();

    (void)argument;
    for (;;) {
        if (xSemaphoreTake(s_log_mutex, portMAX_DELAY) == pdTRUE) {
            (void)bsp_log_write(BSP_LOG_INFO, "TASK", "heartbeat");
            xSemaphoreGive(s_log_mutex);
        }
        g_wm_heartbeat = (uint32_t)uxTaskGetStackHighWaterMark(NULL);
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(APP_HEARTBEAT_PERIOD_MS));
    }
}

static void worker_task(void *argument)
{
    TickType_t last_wake = xTaskGetTickCount();
    uint32_t count = 0u;

    (void)argument;
    for (;;) {
        (void)xQueueSend(s_worker_queue, &count, 0u);
        count++;
        g_wm_worker = (uint32_t)uxTaskGetStackHighWaterMark(NULL);
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(APP_WORKER_PERIOD_MS));
    }
}

static void logger_task(void *argument)
{
    uint32_t value;

    (void)argument;
    for (;;) {
        if (xQueueReceive(s_worker_queue, &value, portMAX_DELAY) == pdTRUE) {
            if (xSemaphoreTake(s_log_mutex, portMAX_DELAY) == pdTRUE) {
                (void)bsp_log_write(BSP_LOG_INFO, "WORK", "n=%lu",
                                    (unsigned long)value);
                xSemaphoreGive(s_log_mutex);
            }
            g_wm_logger = (uint32_t)uxTaskGetStackHighWaterMark(NULL);
        }
    }
}

bsp_err_e app_tasks_start(void)
{
    BaseType_t created;

    s_worker_queue = xQueueCreate(APP_WORKER_QUEUE_LEN, sizeof(uint32_t));
    s_log_mutex = xSemaphoreCreateMutex();
    if (s_worker_queue == NULL || s_log_mutex == NULL) {
        return BSP_ERR_STATE;
    }

    created = xTaskCreate(heartbeat_task, "heartbeat", APP_HEARTBEAT_STACK,
                          NULL, APP_HEARTBEAT_PRIORITY, NULL);
    if (created != pdPASS) {
        return BSP_ERR_STATE;
    }

    created = xTaskCreate(worker_task, "worker", APP_WORKER_STACK,
                          NULL, APP_WORKER_PRIORITY, NULL);
    if (created != pdPASS) {
        return BSP_ERR_STATE;
    }

    created = xTaskCreate(logger_task, "logger", APP_LOGGER_STACK,
                          NULL, APP_LOGGER_PRIORITY, NULL);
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
