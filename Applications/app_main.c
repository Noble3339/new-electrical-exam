#include "app_main.h"

#include "bsp_check.h"
#include "bsp_can.h"
#include "bsp_i2c.h"
#include "bsp_log.h"
#include "bsp_spi.h"
#include "bsp_tick.h"
#include "bsp_uart.h"
#include "mod_gm6020.h"
#include "mod_oled.h"

/*
 * Application log wrapper. bsp_log_write() returns sink/parameter errors;
 * record them in a counter instead of discarding the return value.
 */
static volatile uint32_t s_log_errors;

static void app_log_result(bsp_err_e err)
{
    if (err != BSP_OK) {
        s_log_errors++;
    }
}

#define APP_LOG(level, tag, ...) \
    app_log_result(bsp_log_write((level), (tag), __VA_ARGS__))

uint32_t app_log_errors(void)
{
    return s_log_errors;
}

/* ------------------------------------------------------------------------- */
/* GM6020 bring-up test (off by default)                                      */
/* ------------------------------------------------------------------------- */
/*
 * The small-voltage test was accepted on 2026-12-19. It is off by default;
 * set MOTOR_TEST_ENABLE to 1 to run it again. Current values: 2000 mV (2 V)
 * for 3000 ms, once, after a 1 s settle. The motor must be fixed, hands clear.
 */
#define MOTOR_TEST_ENABLE     0

#if MOTOR_TEST_ENABLE
#define MOTOR_TEST_ID         1u
#define MOTOR_TEST_VOLTAGE    2000   /* millivolts: 2 V */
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
    APP_LOG(BSP_LOG_INFO, "TEST", "pulse %lu/%u ON v=%d",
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
        APP_LOG(BSP_LOG_INFO, "TEST",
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
            APP_LOG(BSP_LOG_INFO, "TEST", "pulse %lu OFF",
                                (unsigned long)s_pulses_started);
        }
        break;
    case TEST_PHASE_REST:
        if ((now_ms - s_phase_start_ms) >= MOTOR_TEST_REST_MS) {
            if (s_pulses_started >= MOTOR_TEST_PULSES) {
                s_phase = TEST_PHASE_DONE;
                APP_LOG(BSP_LOG_INFO, "TEST", "done, zero held");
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
            APP_LOG(BSP_LOG_INFO, "TEST", "send ok");
        } else {
            APP_LOG(BSP_LOG_ERROR, "TEST", "send failed: %s",
                                bsp_err_str(ret));
        }
        s_last_err = ret;
    }
}
#endif /* MOTOR_TEST_ENABLE */

/* ------------------------------------------------------------------------- */
/* OLED demo: BSP_I2C_1 -> I2C2 (PF0=SDA, PF1=SCL)                            */
/* ------------------------------------------------------------------------- */
static uint8_t s_oled_ready;

static bsp_err_e oled_demo_update(uint32_t seconds)
{
    char     text[8];
    uint8_t  i = (uint8_t)sizeof(text);
    uint32_t n = seconds;
    bsp_err_e ret;

    ret = mod_oled_clear();
    if (ret != BSP_OK) { return ret; }
    ret = mod_oled_draw_text(0u, 0u, "RM2027  OLED OK");
    if (ret != BSP_OK) { return ret; }
    ret = mod_oled_draw_text(2u, 0u, "C board  I2C2");
    if (ret != BSP_OK) { return ret; }
    ret = mod_oled_draw_text(4u, 0u, "400kHz  PF0/PF1");
    if (ret != BSP_OK) { return ret; }

    text[--i] = '\0';
    do {
        text[--i] = (char)('0' + (n % 10u));
        n /= 10u;
    } while (n != 0u && i > 0u);

    ret = mod_oled_draw_text(6u, 0u, "t=");
    if (ret != BSP_OK) { return ret; }
    ret = mod_oled_draw_text(6u, 18u, &text[i]);
    if (ret != BSP_OK) { return ret; }
    return mod_oled_flush();
}

static void oled_demo_init(void)
{
    const bsp_i2c_cfg_t cfg = { 400000u };
    uint8_t addrs[8];
    uint8_t found = 0u;
    uint8_t i;
    uint8_t addr = 0u;
    bsp_err_e ret;

    if (bsp_i2c_init(BSP_I2C_1, &cfg) != BSP_OK) {
        APP_LOG(BSP_LOG_ERROR, "I2C", "BSP_I2C_1 init failed");
        return;
    }
    APP_LOG(BSP_LOG_INFO, "I2C", "BSP_I2C_1 ready 400kHz (PF1=SCL PF0=SDA)");

    if (bsp_i2c_scan(BSP_I2C_1, addrs, (uint8_t)sizeof(addrs), &found, 2u) != BSP_OK) {
        APP_LOG(BSP_LOG_ERROR, "I2C", "scan failed");
        return;
    }
    if (found == 0u) {
        APP_LOG(BSP_LOG_WARN, "I2C", "scan: no device (check OLED wiring)");
        return;
    }
    for (i = 0u; i < found; i++) {
        APP_LOG(BSP_LOG_INFO, "I2C", "found 0x%02X", (unsigned)addrs[i]);
        if (addrs[i] == 0x3Cu) {
            addr = 0x3Cu;
        } else if (addrs[i] == 0x3Du && addr == 0u) {
            addr = 0x3Du;
        }
    }
    if (addr == 0u) {
        APP_LOG(BSP_LOG_WARN, "OLED", "no 0x3C/0x3D device");
        return;
    }
    if (mod_oled_init(BSP_I2C_1, addr) != BSP_OK) {
        APP_LOG(BSP_LOG_ERROR, "OLED", "init failed");
        return;
    }
    s_oled_ready = 1u;
    APP_LOG(BSP_LOG_INFO, "OLED", "SSD1306 128x64 at 0x%02X", (unsigned)addr);
    ret = oled_demo_update(0u);
    if (ret != BSP_OK) {
        APP_LOG(BSP_LOG_ERROR, "OLED", "first flush failed: %s", bsp_err_str(ret));
    }
}

/* ------------------------------------------------------------------------- */
/* UART2 (USART1: PA9=TX, PB7=RX) DMA echo demo                               */
/* ------------------------------------------------------------------------- */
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
    if (result != BSP_OK) {
        s_uart2_drop_count++;
        s_uart2_ready = 0u;
        return;
    }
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
        APP_LOG(BSP_LOG_ERROR, "UART", "BSP_UART_2 init failed");
        return;
    }
    APP_LOG(BSP_LOG_INFO, "UART", "BSP_UART_2 ready 115200 (USART1 PA9/PB7)");

    if (bsp_uart_send_dma(BSP_UART_2, (const uint8_t *)s_uart2_banner,
                          (uint16_t)(sizeof(s_uart2_banner) - 1u), uart2_banner_cb) != BSP_OK) {
        APP_LOG(BSP_LOG_ERROR, "UART", "UART2 banner DMA failed");
        return;
    }
}

/* ------------------------------------------------------------------------- */
/* SPI loopback demo: BSP_SPI_1 -> SPI2 (PB14=MISO, PB15=MOSI)               */
/* Short U17 pin7 (MISO) to U17 pin5 (MOSI) to run the loopback test.        */
/* ------------------------------------------------------------------------- */
#define SPI_DEMO_DATA_LEN   8u
#define SPI_DEMO_LEN        (SPI_DEMO_DATA_LEN + 2u)   /* data + trailing CRC16 */
#define SPI_DEMO_TIMEOUT_MS 50u

static uint8_t            s_spi_ready;
static uint8_t            s_spi_mode;      /* 0 = blocking, 1 = IT */
static uint8_t            s_spi_async_busy;
static volatile uint8_t   s_spi_async_done;
static volatile bsp_err_e s_spi_async_result;
static uint32_t           s_spi_async_start_ms;
static const uint8_t      s_spi_tx[SPI_DEMO_LEN] = {
    0xA5u, 0x5Au, 0x00u, 0xFFu, 0x12u, 0x34u, 0x56u, 0x78u,
    0x08u, 0x33u   /* CRC-16/CCITT-FALSE of the 8 data bytes, big-endian */
};
static uint8_t            s_spi_rx[SPI_DEMO_LEN];

static void spi_done_cb(bsp_spi_port_e port, bsp_err_e result)
{
    bsp_err_e deselect;

    deselect = bsp_spi_deselect(port);
    s_spi_async_result = (deselect != BSP_OK) ? deselect : result;
    s_spi_async_done = 1u;
}

static bsp_err_e spi_loopback_check(void)
{
    return bsp_check_crc16(s_spi_rx, (uint16_t)SPI_DEMO_LEN);
}

static void spi_log_result(const char *mode, bsp_err_e result)
{
    bsp_err_e check = result;

    if (check == BSP_OK) {
        check = spi_loopback_check();
    }
    if (check == BSP_OK) {
        APP_LOG(BSP_LOG_INFO, "SPI", "%s loopback PASS (CRC16 ok)", mode);
    } else if (check == BSP_ERR_CHECK) {
        APP_LOG(BSP_LOG_WARN, "SPI",
                "%s loopback CHECK failed rx[0]=0x%02X (short PB14-PB15)",
                mode, (unsigned)s_spi_rx[0]);
    } else {
        APP_LOG(BSP_LOG_ERROR, "SPI", "%s failed: %s",
                mode, bsp_err_str(check));
    }
}

static void spi_demo_init(void)
{
    const bsp_spi_cfg_t cfg = { 1312500u, BSP_SPI_MODE_0, BSP_SPI_MSB_FIRST };

    s_spi_ready = 0u;
    s_spi_mode = 0u;
    s_spi_async_busy = 0u;
    s_spi_async_done = 0u;
    if (bsp_spi_init(BSP_SPI_1, &cfg) != BSP_OK) {
        APP_LOG(BSP_LOG_ERROR, "SPI", "BSP_SPI_1 init failed");
        return;
    }
    s_spi_ready = 1u;
    APP_LOG(BSP_LOG_INFO, "SPI",
                        "BSP_SPI_1 ready mode0 1.3125MHz (PB13 SCK PB14 MISO PB15 MOSI PB12 CS)");
}

static void app_task_spi(void)
{
    uint32_t    now_ms = bsp_tick_ms();
    const char *mode_name;
    bsp_err_e   ret;
    bsp_err_e   cs_ret;
    uint8_t     i;

    if (s_spi_ready == 0u) { return; }

    if (s_spi_async_busy != 0u) {
        if (s_spi_async_done == 0u) {
            if ((now_ms - s_spi_async_start_ms) >= SPI_DEMO_TIMEOUT_MS) {
                if (bsp_spi_deselect(BSP_SPI_1) != BSP_OK) {
                    APP_LOG(BSP_LOG_ERROR, "SPI", "CS deselect failed");
                }
                APP_LOG(BSP_LOG_ERROR, "SPI", "callback timeout, demo stopped");
                s_spi_async_busy = 0u;
                s_spi_ready = 0u;
            }
            return;
        }
        s_spi_async_busy = 0u;
        s_spi_async_done = 0u;
        mode_name = "IT";
        spi_log_result(mode_name, s_spi_async_result);
        s_spi_mode = (uint8_t)((s_spi_mode + 1u) % 2u);
        return;
    }

    for (i = 0u; i < SPI_DEMO_LEN; i++) { s_spi_rx[i] = 0u; }
    if (bsp_spi_select(BSP_SPI_1) != BSP_OK) {
        APP_LOG(BSP_LOG_ERROR, "SPI", "CS select failed, demo stopped");
        s_spi_ready = 0u;
        return;
    }

    if (s_spi_mode == 0u) {
        ret = bsp_spi_transfer(BSP_SPI_1, s_spi_tx, s_spi_rx,
                               (uint16_t)SPI_DEMO_LEN, SPI_DEMO_TIMEOUT_MS);
        cs_ret = bsp_spi_deselect(BSP_SPI_1);
        if (ret == BSP_OK && cs_ret != BSP_OK) {
            ret = cs_ret;
        }
        spi_log_result("blocking", ret);
        s_spi_mode = 1u;
        return;
    }

    mode_name = "IT";
    s_spi_async_done = 0u;
    s_spi_async_busy = 1u;
    s_spi_async_start_ms = now_ms;
    ret = bsp_spi_transfer_it(BSP_SPI_1, s_spi_tx, s_spi_rx,
                              (uint16_t)SPI_DEMO_LEN, spi_done_cb);
    if (ret != BSP_OK) {
        s_spi_async_busy = 0u;
        s_spi_async_done = 0u;
        if (bsp_spi_deselect(BSP_SPI_1) != BSP_OK) {
            APP_LOG(BSP_LOG_ERROR, "SPI", "CS deselect failed");
        }
        spi_log_result(mode_name, ret);
        s_spi_mode = (uint8_t)((s_spi_mode + 1u) % 2u);
    }
}

/* ------------------------------------------------------------------------- */
/* Bare-metal periodic task table                                             */
/* ------------------------------------------------------------------------- */
typedef struct {
    uint32_t period_ms;
    uint32_t last_ms;
    void (*run)(void);
} app_task_t;

static void app_task_tick(void)
{
    static uint32_t last_log_errors;
    uint32_t errors = s_log_errors;

    if (errors != last_log_errors) {
        last_log_errors = errors;
        APP_LOG(BSP_LOG_WARN, "LOG", "write failures=%lu",
                (unsigned long)errors);
    }
    APP_LOG(BSP_LOG_INFO, "TICK", "tick");
}

static void app_task_gm6020(void)
{
    static uint32_t last_rx_errors;
    uint32_t rx_errors;
    uint8_t id;

    rx_errors = mod_gm6020_rx_errors();
    if (rx_errors != last_rx_errors) {
        last_rx_errors = rx_errors;
        APP_LOG(BSP_LOG_WARN, "GM6020", "rejected frames=%lu",
                (unsigned long)rx_errors);
    }

    for (id = 1u; id <= MOD_GM6020_NUM; id++) {
        gm6020_fb_t fb;

        if (mod_gm6020_online(id) != 0 &&
            mod_gm6020_get_feedback(id, &fb) == BSP_OK) {
            APP_LOG(BSP_LOG_INFO, "GM6020",
                                "id=0x%03lX ang=%u spd=%d cur=%d temp=%d n=%lu",
                                (unsigned long)(GM6020_FB_ID_BASE + id),
                                (unsigned)fb.angle_raw,
                                (int)fb.speed_rpm, (int)fb.current_raw,
                                (int)fb.temp_c,
                                (unsigned long)mod_gm6020_frames(id));
        }
    }
}

static void app_task_oled(void)
{
    static uint32_t seconds;
    static bsp_err_e last_err = BSP_OK;
    bsp_err_e ret;

    if (s_oled_ready == 0u) { return; }
    seconds++;
    ret = oled_demo_update(seconds);
    if (ret != last_err) {
        if (ret == BSP_OK) {
            APP_LOG(BSP_LOG_INFO, "OLED", "flush recovered");
        } else {
            APP_LOG(BSP_LOG_ERROR, "OLED", "flush failed: %s", bsp_err_str(ret));
        }
        last_err = ret;
    }
}

static void app_task_uart2(void)
{
    static uint32_t last_rx;
    static uint32_t last_tx;
    static uint32_t last_drop;
    uint32_t rx;
    uint32_t tx;
    uint32_t drop;

    if (s_uart2_ready == 0u) { return; }

    if (s_uart2_logged == 0u) {
        s_uart2_logged = 1u;
        APP_LOG(BSP_LOG_INFO, "UART", "UART2 DMA echo on");
    }

    rx = s_uart2_rx_count;
    tx = s_uart2_tx_count;
    drop = s_uart2_drop_count;
    if (rx != last_rx || tx != last_tx || drop != last_drop) {
        last_rx = rx;
        last_tx = tx;
        last_drop = drop;
        APP_LOG(BSP_LOG_INFO, "UART", "uart2 rx=%lu tx=%lu drop=%lu",
                            (unsigned long)rx, (unsigned long)tx,
                            (unsigned long)drop);
    }
}

static app_task_t s_tasks[] = {
    { 1000u, 0u, app_task_tick },
    { 200u,  0u, app_task_gm6020 },
    { 1000u, 0u, app_task_oled },
    { 1000u, 0u, app_task_uart2 },
    { 1000u, 0u, app_task_spi },
#if MOTOR_TEST_ENABLE
    { MOTOR_TEST_PERIOD_MS, 0u, motor_test_service },
#endif
};

#define APP_TASK_COUNT ((uint8_t)(sizeof(s_tasks) / sizeof(s_tasks[0])))

bsp_err_e app_init(void)
{
    const bsp_uart_cfg_t uart_cfg = { 115200u };
    const bsp_can_cfg_t  can_cfg  = { 1000000u, 0u, 0u, BSP_CAN_MODE_NORMAL };
    bsp_err_e ret;
    uint8_t i;

    ret = bsp_uart_init(BSP_UART_1, &uart_cfg);
    if (ret != BSP_OK) { return ret; }
    ret = bsp_tick_init();
    if (ret != BSP_OK) { return ret; }
    ret = bsp_log_init(log_sink_uart, BSP_LOG_INFO);
    if (ret != BSP_OK) { return ret; }

    APP_LOG(BSP_LOG_INFO, "BOOT", "boot v2 cboard");

    if (bsp_can_init(BSP_CAN_1, &can_cfg) != BSP_OK) {
        APP_LOG(BSP_LOG_ERROR, "CAN", "CAN1 init failed");
    } else if (mod_gm6020_init(BSP_CAN_1) != BSP_OK) {
        APP_LOG(BSP_LOG_ERROR, "GM6020", "module init failed");
    } else {
#if MOTOR_TEST_ENABLE
        s_can_ready = 1u;
#endif
        APP_LOG(BSP_LOG_INFO, "CAN", "CAN1 ready 1Mbps");
        APP_LOG(BSP_LOG_INFO, "GM6020", "waiting feedback 0x205..0x20B");
    }

    oled_demo_init();
    uart2_demo_init();
    spi_demo_init();

    for (i = 0u; i < APP_TASK_COUNT; i++) {
        s_tasks[i].last_ms = bsp_tick_ms();
    }
    APP_LOG(BSP_LOG_INFO, "APP", "bare-metal loop started (%u tasks)",
                        (unsigned)APP_TASK_COUNT);
    return BSP_OK;
}

void app_loop(void)
{
    uint8_t i;

    /* One pass of the bare-metal scheduler; not preemptive. */
    for (i = 0u; i < APP_TASK_COUNT; i++) {
        uint32_t now_ms = bsp_tick_ms();

        if ((now_ms - s_tasks[i].last_ms) >= s_tasks[i].period_ms) {
            s_tasks[i].last_ms = now_ms;
            s_tasks[i].run();
        }
    }
}
