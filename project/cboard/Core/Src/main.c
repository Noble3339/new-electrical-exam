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
#include "i2c.h"
#include "tim.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "bsp_can.h"
#include "bsp_i2c.h"
#include "bsp_log.h"
#include "bsp_tick.h"
#include "bsp_uart.h"
#include "mod_gm6020.h"
#include "mod_oled.h"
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
/*
 * GM6020 bring-up on CAN1: the main loop prints the latest feedback of
 * motors 1..7 every 200 ms. The small-voltage test is off by default now
 * that it has been accepted (2026-12-19); set MOTOR_TEST_ENABLE to 1 to run
 * it again:
 *   after a 1 s settle, command about 1 V for 300 ms three times, with 2 s
 *   of zero between pulses (motor fixed, hands clear).
 */
#define MOTOR_TEST_ENABLE     0

#if MOTOR_TEST_ENABLE
#define MOTOR_TEST_ID         1u
#define MOTOR_TEST_VOLTAGE    2000   /* millivolts: about 1 V */
#define MOTOR_TEST_PULSE_MS   3000u
#define MOTOR_TEST_REST_MS    2000u
#define MOTOR_TEST_SETTLE_MS  1000u
#define MOTOR_TEST_PULSES     1u
#define MOTOR_TEST_PERIOD_MS  10u

#if (MOTOR_TEST_ID < 1u) || (MOTOR_TEST_ID > MOD_GM6020_NUM)
#error "MOTOR_TEST_ID must be 1..7"
#endif

typedef enum {
    TEST_PHASE_IDLE = 0,
    TEST_PHASE_SETTLE,
    TEST_PHASE_PULSE,
    TEST_PHASE_REST,
    TEST_PHASE_DONE
} test_phase_e;

static uint8_t s_can_ready;
#endif /* MOTOR_TEST_ENABLE */

static bsp_err_e log_sink_uart(const char *data, uint16_t len)
{
    return bsp_uart_send(BSP_UART_1, (const uint8_t *)data, len, 100u);
}

#if MOTOR_TEST_ENABLE
static void motor_test_log_pulse_on(uint32_t index)
{
    (void)bsp_log_write(BSP_LOG_INFO, "TEST", "pulse %lu/%u ON v=%d",
                        (unsigned long)index, (unsigned)MOTOR_TEST_PULSES,
                        (int)MOTOR_TEST_VOLTAGE);
}

static void motor_test_service(void)
{
    static uint32_t     s_last_send_ms;
    static uint32_t     s_phase_start_ms;
    static test_phase_e s_phase = TEST_PHASE_IDLE;
    static uint32_t     s_pulses_started;
    static bsp_err_e    s_last_err = BSP_OK;
    int32_t             volts[MOD_GM6020_NUM];
    uint32_t            now_ms = bsp_tick_ms();
    uint8_t             i;
    bsp_err_e           ret;

    if (s_can_ready == 0u) { return; }
    /* Do not command the motor until its feedback proves it is on the bus. */
    if (mod_gm6020_online(MOTOR_TEST_ID) == 0) { return; }

    if (s_phase == TEST_PHASE_IDLE) {
        s_phase = TEST_PHASE_SETTLE;
        s_phase_start_ms = now_ms;
        (void)bsp_log_write(BSP_LOG_INFO, "TEST",
                            "GM6020 test id=%u v=%d pulse=%lu ms rest=%lu ms x%u, motor fixed",
                            (unsigned)MOTOR_TEST_ID, (int)MOTOR_TEST_VOLTAGE,
                            (unsigned long)MOTOR_TEST_PULSE_MS,
                            (unsigned long)MOTOR_TEST_REST_MS,
                            (unsigned)MOTOR_TEST_PULSES);
    }

    switch (s_phase) {
    case TEST_PHASE_SETTLE:
        if ((now_ms - s_phase_start_ms) >= MOTOR_TEST_SETTLE_MS) {
            s_phase = TEST_PHASE_PULSE;
            s_phase_start_ms = now_ms;
            s_pulses_started++;
            motor_test_log_pulse_on(s_pulses_started);
        }
        break;
    case TEST_PHASE_PULSE:
        if ((now_ms - s_phase_start_ms) >= MOTOR_TEST_PULSE_MS) {
            s_phase = TEST_PHASE_REST;
            s_phase_start_ms = now_ms;
            (void)bsp_log_write(BSP_LOG_INFO, "TEST", "pulse %lu OFF",
                                (unsigned long)s_pulses_started);
        }
        break;
    case TEST_PHASE_REST:
        if ((now_ms - s_phase_start_ms) >= MOTOR_TEST_REST_MS) {
            if (s_pulses_started >= MOTOR_TEST_PULSES) {
                s_phase = TEST_PHASE_DONE;
                (void)bsp_log_write(BSP_LOG_INFO, "TEST", "done, zero held");
            } else {
                s_phase = TEST_PHASE_PULSE;
                s_phase_start_ms = now_ms;
                s_pulses_started++;
                motor_test_log_pulse_on(s_pulses_started);
            }
        }
        break;
    case TEST_PHASE_DONE:
    default:
        break;
    }

    if ((now_ms - s_last_send_ms) < MOTOR_TEST_PERIOD_MS) { return; }
    s_last_send_ms = now_ms;

    for (i = 0u; i < MOD_GM6020_NUM; i++) { volts[i] = 0; }
    if (s_phase == TEST_PHASE_PULSE) {
        volts[MOTOR_TEST_ID - 1u] = MOTOR_TEST_VOLTAGE;
    }

    ret = mod_gm6020_send_voltages(volts, 5u);
    if (ret != s_last_err) {
        if (ret == BSP_OK) {
            (void)bsp_log_write(BSP_LOG_INFO, "TEST", "send ok");
        } else {
            (void)bsp_log_write(BSP_LOG_ERROR, "TEST", "send failed: %s",
                                bsp_err_str(ret));
        }
        s_last_err = ret;
    }
}
#endif /* MOTOR_TEST_ENABLE */

/* OLED demo on the C board user I2C port: BSP_I2C_1 -> I2C2 (PF0=SDA, PF1=SCL). */
static uint8_t s_oled_ready;

static void oled_demo_update(uint32_t seconds)
{
    char     text[8];
    uint8_t  i = (uint8_t)sizeof(text);
    uint32_t n = seconds;

    (void)mod_oled_clear();
    (void)mod_oled_draw_text(0u, 0u, "RM2027  OLED OK");
    (void)mod_oled_draw_text(2u, 0u, "C board  I2C2");
    (void)mod_oled_draw_text(4u, 0u, "400kHz  PF0/PF1");

    text[--i] = '\0';
    do {
        text[--i] = (char)('0' + (n % 10u));
        n /= 10u;
    } while (n != 0u && i > 0u);

    (void)mod_oled_draw_text(6u, 0u, "t=");
    (void)mod_oled_draw_text(6u, 18u, &text[i]);
    (void)mod_oled_flush();
}

static void oled_demo_init(void)
{
    const bsp_i2c_cfg_t cfg = { 400000u };
    uint8_t addrs[8];
    uint8_t found = 0u;
    uint8_t i;
    uint8_t addr = 0u;

    if (bsp_i2c_init(BSP_I2C_1, &cfg) != BSP_OK) {
        (void)bsp_log_write(BSP_LOG_ERROR, "I2C", "BSP_I2C_1 init failed");
        return;
    }
    (void)bsp_log_write(BSP_LOG_INFO, "I2C", "BSP_I2C_1 ready 400kHz (PF1=SCL PF0=SDA)");

    if (bsp_i2c_scan(BSP_I2C_1, addrs, (uint8_t)sizeof(addrs), &found, 2u) != BSP_OK) {
        (void)bsp_log_write(BSP_LOG_ERROR, "I2C", "scan failed");
        return;
    }
    if (found == 0u) {
        (void)bsp_log_write(BSP_LOG_WARN, "I2C", "scan: no device (check OLED wiring)");
        return;
    }
    for (i = 0u; i < found; i++) {
        (void)bsp_log_write(BSP_LOG_INFO, "I2C", "found 0x%02X", (unsigned)addrs[i]);
        if (addrs[i] == 0x3Cu) {
            addr = 0x3Cu;
        } else if (addrs[i] == 0x3Du && addr == 0u) {
            addr = 0x3Du;
        }
    }
    if (addr == 0u) {
        (void)bsp_log_write(BSP_LOG_WARN, "OLED", "no 0x3C/0x3D device");
        return;
    }
    if (mod_oled_init(BSP_I2C_1, addr) != BSP_OK) {
        (void)bsp_log_write(BSP_LOG_ERROR, "OLED", "init failed");
        return;
    }
    s_oled_ready = 1u;
    (void)bsp_log_write(BSP_LOG_INFO, "OLED", "SSD1306 128x64 at 0x%02X", (unsigned)addr);
    oled_demo_update(0u);
}

/* UART2 (USART1: PA9=TX, PB7=RX) DMA echo demo: type on the second COM port. */
#define UART2_ECHO_BUF_SIZE  64u

static volatile uint8_t  s_uart2_ready;
static volatile uint8_t  s_uart2_logged;
static uint8_t           s_uart2_rx_byte;
static uint8_t           s_uart2_tx_byte;
static uint8_t           s_uart2_fifo[UART2_ECHO_BUF_SIZE];
static volatile uint8_t  s_uart2_head;
static volatile uint8_t  s_uart2_tail;
static volatile uint8_t  s_uart2_tx_active;
static volatile uint32_t s_uart2_rx_count;
static volatile uint32_t s_uart2_tx_count;
static volatile uint32_t s_uart2_drop_count;
static char              s_uart2_banner[] = "\r\n[UART2] USART1 DMA echo ready, type something\r\n";

static void uart2_tx_cb(bsp_uart_port_e port, bsp_err_e result);

static void uart2_pump_tx(void)
{
    if (s_uart2_tx_active != 0u) { return; }
    if (s_uart2_head == s_uart2_tail) { return; }

    s_uart2_tx_byte = s_uart2_fifo[s_uart2_tail];
    s_uart2_tail = (uint8_t)((s_uart2_tail + 1u) & (UART2_ECHO_BUF_SIZE - 1u));
    s_uart2_tx_active = 1u;
    if (bsp_uart_send_dma(BSP_UART_2, &s_uart2_tx_byte, 1u, uart2_tx_cb) != BSP_OK) {
        s_uart2_tx_active = 0u;
        s_uart2_drop_count++;
    }
}

static void uart2_tx_cb(bsp_uart_port_e port, bsp_err_e result)
{
    (void)port;
    s_uart2_tx_active = 0u;
    if (result == BSP_OK) {
        s_uart2_tx_count++;
    } else {
        s_uart2_drop_count++;
    }
    uart2_pump_tx();
}

static void uart2_rx_cb(bsp_uart_port_e port, bsp_err_e result)
{
    uint8_t next;

    (void)port;
    if (result == BSP_OK) {
        s_uart2_rx_count++;
        next = (uint8_t)((s_uart2_head + 1u) & (UART2_ECHO_BUF_SIZE - 1u));
        if (next != s_uart2_tail) {
            s_uart2_fifo[s_uart2_head] = s_uart2_rx_byte;
            s_uart2_head = next;
            uart2_pump_tx();
        } else {
            s_uart2_drop_count++;
        }
    } else {
        s_uart2_drop_count++;
    }

    if (bsp_uart_receive_dma(BSP_UART_2, &s_uart2_rx_byte, 1u, uart2_rx_cb) != BSP_OK) {
        s_uart2_ready = 0u;
    }
}

static void uart2_banner_cb(bsp_uart_port_e port, bsp_err_e result)
{
    (void)port;
    (void)result;
    if (bsp_uart_receive_dma(BSP_UART_2, &s_uart2_rx_byte, 1u, uart2_rx_cb) == BSP_OK) {
        s_uart2_ready = 1u;
    } else {
        s_uart2_ready = 0u;
    }
}

static void uart2_demo_init(void)
{
    const bsp_uart_cfg_t cfg = { 115200u };

    s_uart2_ready = 0u;
    s_uart2_logged = 0u;
    s_uart2_head = 0u;
    s_uart2_tail = 0u;
    s_uart2_tx_active = 0u;
    s_uart2_rx_count = 0u;
    s_uart2_tx_count = 0u;
    s_uart2_drop_count = 0u;

    if (bsp_uart_init(BSP_UART_2, &cfg) != BSP_OK) {
        (void)bsp_log_write(BSP_LOG_ERROR, "UART", "BSP_UART_2 init failed");
        return;
    }
    (void)bsp_log_write(BSP_LOG_INFO, "UART", "BSP_UART_2 ready 115200 (USART1 PA9/PB7)");

    if (bsp_uart_send_dma(BSP_UART_2, (const uint8_t *)s_uart2_banner,
                          (uint16_t)(sizeof(s_uart2_banner) - 1u), uart2_banner_cb) != BSP_OK) {
        (void)bsp_log_write(BSP_LOG_ERROR, "UART", "UART2 banner DMA failed");
        return;
    }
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
  MX_USART1_UART_Init();
  MX_USART6_UART_Init();
  MX_TIM6_Init();
  MX_CAN1_Init();
  MX_CAN2_Init();
  MX_I2C2_Init();
  /* USER CODE BEGIN 2 */
  {
    const bsp_uart_cfg_t uart_cfg = { 115200u };
    const bsp_can_cfg_t  can_cfg  = { 1000000u, 0u, 0u, BSP_CAN_MODE_NORMAL };

    if (bsp_uart_init(BSP_UART_1, &uart_cfg) != BSP_OK) { Error_Handler(); }
    if (bsp_tick_init() != BSP_OK) { Error_Handler(); }
    if (bsp_log_init(log_sink_uart, BSP_LOG_INFO) != BSP_OK) { Error_Handler(); }

    (void)bsp_log_write(BSP_LOG_INFO, "BOOT", "boot v2 cboard");

    if (bsp_can_init(BSP_CAN_1, &can_cfg) != BSP_OK) {
      (void)bsp_log_write(BSP_LOG_ERROR, "CAN", "CAN1 init failed");
    } else if (mod_gm6020_init(BSP_CAN_1) != BSP_OK) {
      (void)bsp_log_write(BSP_LOG_ERROR, "GM6020", "module init failed");
    } else {
#if MOTOR_TEST_ENABLE
      s_can_ready = 1u;
#endif
      (void)bsp_log_write(BSP_LOG_INFO, "CAN", "CAN1 ready 1Mbps");
      (void)bsp_log_write(BSP_LOG_INFO, "GM6020", "waiting feedback 0x205..0x20B");
    }

    oled_demo_init();
    uart2_demo_init();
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
        uint8_t id;

        last_print_ms = now_ms;
        for (id = 1u; id <= MOD_GM6020_NUM; id++) {
          gm6020_fb_t fb;

          if (mod_gm6020_online(id) != 0 &&
              mod_gm6020_get_feedback(id, &fb) == BSP_OK) {
            (void)bsp_log_write(BSP_LOG_INFO, "GM6020",
                                "id=0x%03lX ang=%u spd=%d cur=%d temp=%d n=%lu",
                                (unsigned long)(GM6020_FB_ID_BASE + id),
                                (unsigned)fb.angle_raw,
                                (int)fb.speed_rpm, (int)fb.current_raw,
                                (int)fb.temp_c,
                                (unsigned long)mod_gm6020_frames(id));
          }
        }
      }
    }
    if (s_oled_ready != 0u) {
      static uint32_t last_oled_ms;
      static uint32_t oled_seconds;
      uint32_t now_ms = bsp_tick_ms();

      if ((now_ms - last_oled_ms) >= 1000u) {
        last_oled_ms = now_ms;
        oled_seconds++;
        oled_demo_update(oled_seconds);
      }
    }
    if (s_uart2_ready != 0u) {
      static uint32_t last_uart_ms;
      static uint32_t last_rx;
      static uint32_t last_tx;
      static uint32_t last_drop;
      uint32_t now_ms = bsp_tick_ms();

      if (s_uart2_logged == 0u) {
        s_uart2_logged = 1u;
        (void)bsp_log_write(BSP_LOG_INFO, "UART", "UART2 DMA echo on");
      }

      if ((now_ms - last_uart_ms) >= 1000u) {
        uint32_t rx = s_uart2_rx_count;
        uint32_t tx = s_uart2_tx_count;
        uint32_t drop = s_uart2_drop_count;

        last_uart_ms = now_ms;
        if (rx != last_rx || tx != last_tx || drop != last_drop) {
          last_rx = rx;
          last_tx = tx;
          last_drop = drop;
          (void)bsp_log_write(BSP_LOG_INFO, "UART", "uart2 rx=%lu tx=%lu drop=%lu",
                              (unsigned long)rx, (unsigned long)tx,
                              (unsigned long)drop);
        }
      }
    }
#if MOTOR_TEST_ENABLE
    motor_test_service();
#endif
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
