#include "main.h"

/* HAL 1 ms time base on TIM3.
 * SysTick is owned by FreeRTOS; bsp_tick (TIM4) is the framework time base. */
static TIM_HandleTypeDef s_hal_tim;

static uint32_t tim3_input_clock(void)
{
    uint32_t pclk1 = HAL_RCC_GetPCLK1Freq();

    if ((RCC->CFGR & RCC_CFGR_PPRE1) != RCC_CFGR_PPRE1_DIV1) {
        pclk1 *= 2u;
    }
    return pclk1;
}

HAL_StatusTypeDef HAL_InitTick(uint32_t TickPriority)
{
    __HAL_RCC_TIM3_CLK_ENABLE();

    s_hal_tim.Instance               = TIM3;
    s_hal_tim.Init.Prescaler         = (tim3_input_clock() / 1000000u) - 1u;
    s_hal_tim.Init.CounterMode       = TIM_COUNTERMODE_UP;
    s_hal_tim.Init.Period            = 999u;
    s_hal_tim.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    s_hal_tim.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;

    if (HAL_TIM_Base_Init(&s_hal_tim) != HAL_OK) {
        return HAL_ERROR;
    }

    HAL_NVIC_SetPriority(TIM3_IRQn, TickPriority, 0u);
    HAL_NVIC_EnableIRQ(TIM3_IRQn);

    if (HAL_TIM_Base_Start_IT(&s_hal_tim) != HAL_OK) {
        return HAL_ERROR;
    }

    uwTickPrio = TickPriority;
    return HAL_OK;
}

void TIM3_IRQHandler(void)
{
    if (__HAL_TIM_GET_FLAG(&s_hal_tim, TIM_FLAG_UPDATE) != RESET) {
        __HAL_TIM_CLEAR_IT(&s_hal_tim, TIM_IT_UPDATE);
        HAL_IncTick();
    }
}

void HAL_SuspendTick(void)
{
    (void)HAL_TIM_Base_Stop_IT(&s_hal_tim);
}

void HAL_ResumeTick(void)
{
    (void)HAL_TIM_Base_Start_IT(&s_hal_tim);
}
