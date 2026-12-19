/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "can.h"
#include "tim.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "bsp_can.h"
#include "bsp_log.h"
#include "bsp_tick.h"
#include "bsp_uart.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
/* Keep the direct TXD/RXD test off while a motor is on the bus. */
#define CAN_TRX_LOOP_TEST 0

static bsp_err_e log_sink_uart(const char *data, uint16_t len)
{
    return bsp_uart_send(BSP_UART_1, (const uint8_t *)data, len, 100u);
}

/*
 * Diagnostic only: drive the transceiver TXD pin as a GPIO and read RXD
 * through the same transceiver. This bypasses the CAN controller and tests
 * TJA1044 power / TXD / RXD / MCU pin path. All CAN ports must be empty.
 */
#if CAN_TRX_LOOP_TEST
static void can_trx_loop_test(const char *name, GPIO_TypeDef *port,
                              uint16_t tx_pin, uint16_t rx_pin, uint32_t af)
{
    GPIO_InitTypeDef gpio = {0};
    volatile uint32_t d;
    uint32_t tx_low;
    uint32_t rx_low;
    uint32_t tx_high;
    uint32_t rx_high;

    gpio.Pin = tx_pin;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    HAL_GPIO_Init(port, &gpio);

    HAL_GPIO_WritePin(port, tx_pin, GPIO_PIN_RESET);
    /*
     * Keep the pulse well below the TJA1044 TXD dominant time-out
     * (min 0.8 ms). At 168 MHz this loop is only tens of microseconds.
     */
    for (d = 0u; d < 1000u; d++) { }
    tx_low = (HAL_GPIO_ReadPin(port, tx_pin) == GPIO_PIN_SET) ? 1u : 0u;
    rx_low = (HAL_GPIO_ReadPin(port, rx_pin) == GPIO_PIN_SET) ? 1u : 0u;

    HAL_GPIO_WritePin(port, tx_pin, GPIO_PIN_SET);
    for (d = 0u; d < 1000u; d++) { }
    tx_high = (HAL_GPIO_ReadPin(port, tx_pin) == GPIO_PIN_SET) ? 1u : 0u;
    rx_high = (HAL_GPIO_ReadPin(port, rx_pin) == GPIO_PIN_SET) ? 1u : 0u;

    gpio.Pin = tx_pin | rx_pin;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = af;
    HAL_GPIO_Init(port, &gpio);

    (void)bsp_log_write(BSP_LOG_INFO, "CAN",
                        "%s trx loop TXD0->RXD%lu/TX%lu TXD1->RXD%lu/TX%lu",
                        name, (unsigned long)rx_low, (unsigned long)tx_low,
                        (unsigned long)rx_high, (unsigned long)tx_high);
}
#endif

/* 当前测试端口：CAN1（PD0/PD1，C 板 CAN1 2-pin 口） */
#define CAN_TEST_PORT     BSP_CAN_1
#define CAN_TEST_INSTANCE CAN1

/* ---- CAN 环回自检（验收用，验收后可删） ---- */
volatile uint32_t g_can_stage;
volatile int      g_can_selftest = -1;
volatile uint32_t g_can_irq_count;
volatile uint32_t g_can_rx_id;
volatile uint32_t g_can_rx_dlc;
volatile uint8_t  g_can_rx_data[8];

/* ---- GM6020 反馈只收测试（临时；验收后迁入 Modules） ---- */
#define GM6020_FB_ID_BASE 0x204u
#define GM6020_FB_ID_MAX  0x20Bu

volatile uint32_t g_motor_frames;
volatile uint32_t g_motor_last_id;
volatile uint8_t  g_motor_last_data[8];

static void can_on_rx(bsp_can_port_e port, const bsp_can_frame_t *frame)
{
    uint8_t i;

    if (port != CAN_TEST_PORT || frame == 0) { return; }

    g_can_irq_count++;
    g_can_rx_id  = frame->id;
    g_can_rx_dlc = frame->dlc;
    for (i = 0u; i < 8u; i++) {
        g_can_rx_data[i] = frame->data[i];
    }

    if (frame->id >= GM6020_FB_ID_BASE && frame->id <= GM6020_FB_ID_MAX) {
        g_motor_frames++;
        g_motor_last_id = frame->id;
        for (i = 0u; i < 8u; i++) {
            g_motor_last_data[i] = frame->data[i];
        }
    }
}

static int can_loopback_selftest(void)
{
    const bsp_can_cfg_t cfg = { 1000000u, 0u, 0u, BSP_CAN_MODE_LOOPBACK };
    bsp_can_frame_t tx;
    uint32_t t0;
    uint8_t i;

    g_can_irq_count = 0u;
    g_can_rx_id  = 0u;
    g_can_rx_dlc = 0u;
    for (i = 0u; i < 8u; i++) { g_can_rx_data[i] = 0u; }

    tx.id  = 0x123u;
    tx.ide = 0u;
    tx.rtr = 0u;
    tx.dlc = 8u;
    for (i = 0u; i < 8u; i++) { tx.data[i] = (uint8_t)(0x11u * (i + 1u)); }

    g_can_stage = 1u;
    if (bsp_can_init(CAN_TEST_PORT, &cfg) != BSP_OK) { return 1; }

    g_can_stage = 2u;
    if (bsp_can_send(CAN_TEST_PORT, &tx, 50u) != BSP_OK) { return 2; }

    g_can_stage = 3u;
    t0 = bsp_tick_ms();
    while ((bsp_tick_ms() - t0) < 50u) {
        if (g_can_irq_count > 0u) { break; }
    }
    if (g_can_irq_count == 0u) { return 3; }
    if (g_can_rx_id != tx.id)  { return 4; }
    if (g_can_rx_dlc != tx.dlc) { return 5; }
    for (i = 0u; i < 8u; i++) {
        if (g_can_rx_data[i] != tx.data[i]) { return 6; }
    }

    g_can_stage = 4u;
    return 0;
}
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_USART6_UART_Init();
  MX_TIM6_Init();
  MX_CAN1_Init();
  MX_CAN2_Init();
  /* USER CODE BEGIN 2 */
  {
    const bsp_uart_cfg_t uart_cfg = { 115200u };

    if (bsp_uart_init(BSP_UART_1, &uart_cfg) != BSP_OK) { Error_Handler(); }
    if (bsp_tick_init() != BSP_OK) { Error_Handler(); }
    if (bsp_log_init(log_sink_uart, BSP_LOG_INFO) != BSP_OK) { Error_Handler(); }

    (void)bsp_log_write(BSP_LOG_INFO, "BOOT", "boot v2 cboard");

    (void)bsp_log_write(BSP_LOG_INFO, "CAN", "test port CAN1 (PD0/PD1)");
    (void)bsp_log_write(BSP_LOG_INFO, "CAN", "rx idle CAN1_RX=%u CAN2_RX=%u",
                        (unsigned)((GPIOD->IDR & GPIO_PIN_0) ? 1u : 0u),
                        (unsigned)((GPIOB->IDR & GPIO_PIN_5) ? 1u : 0u));
    (void)bsp_log_write(BSP_LOG_INFO, "CAN", "PCLK1=%lu Hz",
                        (unsigned long)HAL_RCC_GetPCLK1Freq());
#if CAN_TRX_LOOP_TEST
    (void)bsp_log_write(BSP_LOG_INFO, "CAN", "trx loop test (all CAN ports empty)");
    can_trx_loop_test("CAN1", GPIOD, GPIO_PIN_1, GPIO_PIN_0, GPIO_AF9_CAN1);
    can_trx_loop_test("CAN2", GPIOB, GPIO_PIN_6, GPIO_PIN_5, GPIO_AF9_CAN2);
#endif
    (void)bsp_can_register_rx_cb(CAN_TEST_PORT, can_on_rx);
    g_can_selftest = can_loopback_selftest();
    if (g_can_selftest == 0) {
      (void)bsp_log_write(BSP_LOG_INFO, "CAN", "loopback ok id=0x123");
    } else {
      (void)bsp_log_write(BSP_LOG_ERROR, "CAN", "loopback FAIL code=%d", g_can_selftest);
    }

    {
      const bsp_can_cfg_t can_cfg = { 1000000u, 0u, 0u, BSP_CAN_MODE_NORMAL };

      if (bsp_can_init(CAN_TEST_PORT, &can_cfg) != BSP_OK) {
        (void)bsp_log_write(BSP_LOG_ERROR, "CAN", "normal init failed");
      } else {
        (void)bsp_log_write(BSP_LOG_INFO, "CAN", "normal ready 1Mbps");
        (void)bsp_log_write(BSP_LOG_INFO, "CAN", "check BTR=0x%08lX MCR=0x%08lX",
                            (unsigned long)CAN_TEST_INSTANCE->BTR,
                            (unsigned long)CAN_TEST_INSTANCE->MCR);
        (void)bsp_log_write(BSP_LOG_INFO, "GM6020", "waiting feedback 0x204+ID");

        /*
         * Diagnostic only: send one zero-voltage frame (ID 1..4 => 0x1FF,
         * all channels 0) and report the TX status. Zero command = no torque.
         */
        {
          bsp_can_frame_t zero;
          uint32_t t0;
          uint8_t i;

          zero.id = 0x1FFu;
          zero.ide = 0u;
          zero.rtr = 0u;
          zero.dlc = 8u;
          for (i = 0u; i < 8u; i++) { zero.data[i] = 0u; }

          if (bsp_can_send(CAN_TEST_PORT, &zero, 50u) == BSP_OK) {
            t0 = bsp_tick_ms();
            while ((bsp_tick_ms() - t0) < 2u) { }
            (void)bsp_log_write(BSP_LOG_INFO, "CAN",
                                "tx0 id=0x1FF TSR=0x%08lX ESR=0x%08lX",
                                (unsigned long)CAN_TEST_INSTANCE->TSR,
                                (unsigned long)CAN_TEST_INSTANCE->ESR);
          } else {
            (void)bsp_log_write(BSP_LOG_ERROR, "CAN", "tx0 send failed");
          }
        }
      }
    }
  }
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    {
      static uint32_t last_ms;
      uint32_t now_ms = bsp_tick_ms();

      if ((now_ms - last_ms) >= 1000u) {
        last_ms = now_ms;
        (void)bsp_log_write(BSP_LOG_INFO, "TICK", "tick");
      }
    }
    {
      static uint32_t last_print_ms;
      uint32_t now_ms = bsp_tick_ms();

      if ((now_ms - last_print_ms) >= 200u) {
        uint32_t id;
        uint32_t count;
        uint8_t data[8];
        uint8_t i;

        last_print_ms = now_ms;

        __disable_irq();
        id = g_motor_last_id;
        count = g_motor_frames;
        for (i = 0u; i < 8u; i++) { data[i] = g_motor_last_data[i]; }
        __enable_irq();

        if (count > 0u && id >= GM6020_FB_ID_BASE && id <= GM6020_FB_ID_MAX) {
          uint16_t angle = (uint16_t)(((uint16_t)data[0] << 8) | data[1]);
          int16_t speed = (int16_t)(((uint16_t)data[2] << 8) | data[3]);
          int16_t current = (int16_t)(((uint16_t)data[4] << 8) | data[5]);

          (void)bsp_log_write(BSP_LOG_INFO, "GM6020",
                              "id=0x%03lX ang=%u spd=%d cur=%d temp=%u n=%lu",
                              (unsigned long)id, (unsigned)angle,
                              (int)speed, (int)current,
                              (unsigned)data[6], (unsigned long)count);
        }
      }
    }
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 12;
  RCC_OscInitStruct.PLL.PLLN = 336;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 4;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
