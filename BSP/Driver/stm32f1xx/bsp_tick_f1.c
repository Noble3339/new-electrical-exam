#include "bsp_tick.h"
#include "tim.h"

static volatile uint32_t s_tick_ms;

bsp_err_e bsp_tick_init(void)
{
    if (htim4.Instance == 0) {
        return BSP_ERR_STATE;
    }

    s_tick_ms = 0u;
    if (HAL_TIM_Base_Start_IT(&htim4) != HAL_OK) {
        return BSP_ERR_IO;
    }
    return BSP_OK;
}

uint32_t bsp_tick_ms(void)
{
    return s_tick_ms;
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim == &htim4) {
        s_tick_ms++;
    }
}
