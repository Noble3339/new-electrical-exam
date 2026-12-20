# 接口说明

> 本文是框架对外接口的参考：全局约定、错误码、各总线接口、模块接口、Applications 入口，以及每种传输方式的适用场景。
> 实现细节和引脚参数见 [architecture.md](architecture.md) 与 [hardware.md](hardware.md)。

## 1. 全局约定

1. **逻辑端口**：所有外设用 `BSP_xxx_1 / BSP_xxx_2 ...` 枚举表示逻辑端口，业务代码不出现 `huart1`、`hcan1`、`hi2c2`、`hspi2` 等 HAL 句柄。换 MCU 时只改 `BSP/Driver/<mcu>/` 的映射和 CubeMX MSP。
2. **返回值**：初始化和 I/O 操作统一返回 `bsp_err_e`；纯查询函数（如 `bsp_tick_ms`、`mod_gm6020_online`、`mod_gm6020_frames`）返回对应数值类型。
3. **参数检查**：C 的枚举不阻止越界值，驱动运行时检查端口/模式/地址/长度；空指针、`len == 0`、非法模式返回 `BSP_ERR_PARAM`。
4. **未初始化**：需要先初始化的操作返回 `BSP_ERR_STATE`（例如未 `bsp_uart_init` 就发送）。
5. **在途操作**：同一端口（UART 为每个方向）同一时刻只允许一个 IT/DMA 传输；再次发起返回 `BSP_ERR_BUSY`。
6. **回调上下文**：`*_it` / `*_dma` 的完成回调在中断上下文执行；回调里不要阻塞、不要打日志、不要动态分配。回调参数里的 `result` 为 `BSP_OK` 或错误码。
7. **缓冲区生命周期**：IT/DMA 传输的缓冲区必须在回调执行前保持有效（建议静态/全局缓冲），不能在传输中途复用同一块内存。
8. **不做静默失败**：底层 HAL 的 `HAL_BUSY / HAL_TIMEOUT / 其他错误` 映射为 `BSP_ERR_BUSY / BSP_ERR_TIMEOUT / BSP_ERR_IO`；I2C 地址无 ACK 为 `BSP_ERR_NODEV`；数据校验失败为 `BSP_ERR_CHECK`。日志 sink 的错误向调用方返回；应用层把 `bsp_log_write()` 的失败累计到 `app_log_errors()`。

### 错误码

```c
typedef enum {
    BSP_OK          =  0,
    BSP_ERR_PARAM   = -1,
    BSP_ERR_STATE   = -2,
    BSP_ERR_TIMEOUT = -3,
    BSP_ERR_BUSY    = -4,
    BSP_ERR_IO      = -5,
    BSP_ERR_NODEV   = -6,
    BSP_ERR_CHECK   = -7
} bsp_err_e;
```

`const char *bsp_err_str(bsp_err_e err);` — 永不返回 NULL；未知值返回 `"UNKNOWN"`。`BSP_ERR_CHECK` 表示数据校验失败（帧格式 / 范围 / CRC），字符串为 `"CHECK"`。

### 端口映射（当前两块板）

| 逻辑端口 | C 板（STM32F407IGH6） | C8T6（STM32F103C8T6） |
|---|---|---|
| `BSP_UART_1` | USART6（PG14 TX / PG9 RX，日志口） | USART1（PA9 TX / PA10 RX，日志口） |
| `BSP_UART_2` | USART1（PA9 TX / PB7 RX） | 未实现（F1 最小移植只做 UART1） |
| `BSP_CAN_1` / `BSP_CAN_2` | CAN1（PD0/PD1）/ CAN2（PB5/PB6） | 未实现 |
| `BSP_I2C_1` | I2C2（PF0 SDA / PF1 SCL） | 未实现 |
| `BSP_SPI_1` | SPI2（PB12 CS / PB13 SCK / PB14 MISO / PB15 MOSI） | 未实现 |
| tick 时基 | TIM6（`htim6`） | TIM4（`htim4`） |

---

## 2. BSP 时基、日志与通用校验

### 2.1 `bsp_tick.h`

```c
bsp_err_e bsp_tick_init(void);   /* 启动 1 ms 定时器中断 */
uint32_t  bsp_tick_ms(void);     /* 上电后的毫秒数，2^32 ms ≈ 49.7 天自然回绕 */
```

- 实现：F4 用 TIM6 更新中断，F1 用 TIM4；`HAL_TIM_PeriodElapsedCallback` 只服务对应定时器。
- 比较时间请用 `(now_ms - start_ms) >= period_ms`，不要用 `now_ms > last_ms`，避免回绕时卡死。
- 不提供微秒接口；当前应用没有需要。

### 2.2 `bsp_log.h`

```c
typedef enum {
    BSP_LOG_ERROR = 0, BSP_LOG_WARN = 1, BSP_LOG_INFO = 2,
    BSP_LOG_DEBUG = 3, BSP_LOG_NONE = 4
} bsp_log_level_e;

typedef bsp_err_e (*bsp_log_sink_t)(const char *data, uint16_t len);

bsp_err_e bsp_log_init(bsp_log_sink_t sink, bsp_log_level_e level);
bsp_err_e bsp_log_set_level(bsp_log_level_e level);
bsp_err_e bsp_log_write(bsp_log_level_e level, const char *tag,
                        const char *fmt, ...);
```

- 输出 `[E|W|I|D][TAG] 内容\r\n`；128 B 静态缓冲；超长截断，保持 NUL 结尾。
- `BSP_LOG_NONE` 关闭输出；级别低于当前设置的消息被过滤并返回 `BSP_OK`。
- `NULL` sink / 非法级别 / 空 tag / 空 fmt → `BSP_ERR_PARAM`；未初始化调用 → `BSP_ERR_STATE`；sink 返回的错误原样返回。
- `bsp_log_set_level()` 对非法级别返回 `BSP_ERR_PARAM`（不再静默忽略）；应用层 `APP_LOG` 记录每次写失败，`app_log_errors()` 可查询累计次数。
- 截断不是错误：兼容旧 MSVCRT / MinGW 的 `snprintf` / `vsnprintf` 在截断时返回 -1；只要缓冲已写满就发送截断文本并保证 NUL 结尾，只有未写满 / 空输出才返回 `BSP_ERR_IO`（`test_bsp_log_trunc` 覆盖）。
- **不可重入**：静态格式化缓冲，不能在 ISR 中与主循环同时调用（当前所有日志调用都在主循环）。板上的 sink 是 `bsp_uart_send(BSP_UART_1, ...)`（阻塞）。

### 2.3 `bsp_check.h`（通用数据校验）

```c
/* CRC-16/CCITT-FALSE：poly 0x1021, init 0xFFFF, 不反转、无最终异或 */
bsp_err_e bsp_crc16(const uint8_t *data, uint16_t len, uint16_t *crc);

/* 帧尾最后 2 字节为前面数据的大端 CRC16；不匹配返回 BSP_ERR_CHECK */
bsp_err_e bsp_check_crc16(const uint8_t *data, uint16_t len);
```

- `bsp_crc16()`：`crc` 为空或 `data == NULL && len > 0` → `BSP_ERR_PARAM`；`len == 0` 合法，结果为 `0xFFFF`。
- `bsp_check_crc16()`：`data` 为空或 `len < 2` → `BSP_ERR_PARAM`；CRC 不匹配 → `BSP_ERR_CHECK`；匹配 → `BSP_OK`。
- 用途：带 CRC 的设备协议 / 帧校验；GM6020 与 SSD1306 本身没有 CRC，采用 Module 结构校验（见第 7 节），SPI 回环演示用本接口做 CRC16 校验。

---

## 3. UART（`bsp_uart.h`）

### 接口

```c
typedef enum { BSP_UART_1 = 0, BSP_UART_2, BSP_UART_MAX } bsp_uart_port_e;
typedef struct { uint32_t baudrate; } bsp_uart_cfg_t;
typedef void (*bsp_uart_done_cb_t)(bsp_uart_port_e port, bsp_err_e result);

bsp_err_e bsp_uart_init(bsp_uart_port_e port, const bsp_uart_cfg_t *cfg);
bsp_err_e bsp_uart_deinit(bsp_uart_port_e port);

/* 阻塞 */
bsp_err_e bsp_uart_send(bsp_uart_port_e port, const uint8_t *buf,
                        uint16_t len, uint32_t timeout_ms);
bsp_err_e bsp_uart_receive(bsp_uart_port_e port, uint8_t *buf,
                           uint16_t len, uint32_t timeout_ms);

/* 中断：立即返回 */
bsp_err_e bsp_uart_send_it(bsp_uart_port_e port, const uint8_t *buf,
                           uint16_t len, bsp_uart_done_cb_t cb);
bsp_err_e bsp_uart_receive_it(bsp_uart_port_e port, uint8_t *buf,
                              uint16_t len, bsp_uart_done_cb_t cb);

/* DMA：立即返回，回调语义同中断 */
bsp_err_e bsp_uart_send_dma(bsp_uart_port_e port, const uint8_t *buf,
                            uint16_t len, bsp_uart_done_cb_t cb);
bsp_err_e bsp_uart_receive_dma(bsp_uart_port_e port, uint8_t *buf,
                               uint16_t len, bsp_uart_done_cb_t cb);
```

### 行为

- 固定 8N1、无硬件流控、TX/RX 双向；只配置波特率。
- 发送和接收各自维护 `busy` 与回调槽；一个方向在途时再次发起该方向返回 `BSP_ERR_BUSY`。
- 回调 `cb` 可以为 0；回调后 `busy` 清零，回调里可以立即发起下一次传输（UART2 回显就是这么做的）。
- 错误回调只通知 HAL 已经结束的方向（RX 错误不会把在途 TX 误判完成；2026-12-20 自检修复）。
- 当前 UART1 用来做日志（阻塞 sink）；UART2 的演示用 DMA 回显。

### 三种方式的适用场景

| 方式 | 适用场景 | 代价 / 注意 |
|---|---|---|
| **阻塞** `send/receive` | 启动 banner、日志、初始化阶段短命令、简单 bring-up；需要确定性的立即完成 | 调用期间 CPU 不能做别的事；必须带超时；不适合大块/高速数据 |
| **中断** `*_it` | 小字节流、交互式回显、控制命令；不想占用 DMA 流，或数据量很小 | 每字节中断，CPU 开销随波特率/数据量增长；缓冲区必须活到回调 |
| **DMA** `*_dma` | 大块数据、高速通信、不希望 CPU 逐字节介入（例如上位机链路） | 需要 DMA stream/channel 资源和静态缓冲；回调时序要处理，不能提前复用缓冲 |

当前实现/验证记录：UART2 中断回显通过（2026-12-20，随后按学长要求改为 DMA）；UART2 DMA 回显通过（15:14）；UART1 日志保持阻塞。

### UART2 DMA 回显示意

```mermaid
sequenceDiagram
    participant APP as Applications
    participant BSP as bsp_uart_f4
    participant HAL as HAL USART1 + DMA
    participant TTL as USB-TTL（UART2）
    APP->>BSP: bsp_uart_send_dma(banner, banner_cb)
    BSP->>HAL: HAL_UART_Transmit_DMA（DMA2 Stream7）
    HAL-->>BSP: TxCpltCallback
    BSP-->>APP: banner_cb(BSP_UART_2, OK)
    APP->>BSP: bsp_uart_receive_dma(1 byte, rx_cb)
    BSP->>HAL: HAL_UART_Receive_DMA（DMA2 Stream2）
    TTL->>HAL: 键入一个字节
    HAL-->>BSP: RxCpltCallback
    BSP-->>APP: rx_cb(...)：入 64 B FIFO，启动下一次 RX DMA
    APP->>BSP: bsp_uart_send_dma(1 byte, tx_cb)（从 FIFO 取出）
    HAL-->>APP: tx_cb：清 busy，继续回显
```

---

## 4. CAN（`bsp_can.h`）

### 接口

```c
#define BSP_CAN_MAX_DLC 8u

typedef enum { BSP_CAN_1 = 0, BSP_CAN_2, BSP_CAN_MAX } bsp_can_port_e;
typedef enum { BSP_CAN_MODE_NORMAL = 0, BSP_CAN_MODE_LOOPBACK = 1 } bsp_can_mode_e;

typedef struct {
    uint32_t       bitrate;      /* 目前只支持 1000000 */
    uint32_t       filter_id;    /* 11 位标准 ID */
    uint32_t       filter_mask;  /* 1 = 比较该位，0 = 不比较 */
    bsp_can_mode_e mode;
} bsp_can_cfg_t;

typedef struct {
    uint32_t id;      /* 标准帧 11 位或扩展帧 29 位 */
    uint8_t  ide;     /* 0 标准，1 扩展 */
    uint8_t  rtr;     /* 0 数据，1 远程 */
    uint8_t  dlc;     /* 0..8 */
    uint8_t  data[BSP_CAN_MAX_DLC];
} bsp_can_frame_t;

typedef void (*bsp_can_rx_cb_t)(bsp_can_port_e port, const bsp_can_frame_t *frame);

bsp_err_e bsp_can_init(bsp_can_port_e port, const bsp_can_cfg_t *cfg);
bsp_err_e bsp_can_register_rx_cb(bsp_can_port_e port, bsp_can_rx_cb_t cb);
bsp_err_e bsp_can_send(bsp_can_port_e port, const bsp_can_frame_t *frame,
                       uint32_t timeout_ms);
bsp_err_e bsp_can_deinit(bsp_can_port_e port);
```

### 行为

- 只支持 **1 Mbps**（其他 bitrate 返回 `BSP_ERR_PARAM`）；NORMAL / LOOPBACK；标准/扩展帧、数据/远程帧；DLC 0..8；滤波器是 11 位掩码模式、FIFO0。
- `bsp_can_register_rx_cb` 可在初始化前调用；**每个端口同一时刻只有一个 RX 回调**（一个端口归一个模块）。
- RX 中断（FIFO0 pending）里取空 FIFO 并逐帧回调；回调中不做阻塞工作。
- `bsp_can_send` 先等空闲发送邮箱（可设超时），再把帧加入邮箱；**`BSP_OK` 表示已入队，不代表总线 ACK**。`timeout_ms = 0` 时不等待，无空闲邮箱返回 `BSP_ERR_BUSY`；超时返回 `BSP_ERR_TIMEOUT`。
- 初始化时会回读 BTR 的模式位和 MCR 的 INRQ，防止 loopback→normal 切换失败却报成功。
- 接收回调没有返回值；Module 收到不属于自己的 CAN ID 时忽略，属于自己但帧型 / DLC / 数据不合法的帧计入模块的拒绝计数并可查询（如 `mod_gm6020_rx_errors()`），不静默丢弃。

### 两种方式与适用场景

CAN 的封装是 **中断接收 + 发送阻塞等待邮箱（入队后由控制器异步发送）**：

| 方面 | 实现 | 适用场景 |
|---|---|---|
| 发送 | 等待空闲邮箱（`timeout_ms` 可设 0 为非阻塞尝试），`HAL_CAN_AddTxMessage` 入队 | 控制帧周期发送（GM6020 10 ms 一帧）；0 超时适合不能等待的业务 |
| 接收 | FIFO0 pending 中断 → BSP 分发 → 模块回调 | 电机 1 kHz 反馈、事件驱动的接收；保持低延迟 |

> 限制：当前没有注册 TX 完成中断回调，也没有 DMA 发送；如果以后需要“发送完成后再做下一步”，需要扩展 BSP 的发送回调。

> 初始化 / 反初始化失败处理：HAL 的 DeInit / Stop / DeactivateNotification 返回值都检查，失败返回 `BSP_ERR_IO` 且不把端口标记为已反初始化，便于上层重试或停机。

### GM6020 使用示例（模块层）

```c
const bsp_can_cfg_t cfg = { 1000000u, 0u, 0u, BSP_CAN_MODE_NORMAL };
bsp_can_init(BSP_CAN_1, &cfg);
mod_gm6020_init(BSP_CAN_1);

int32_t volts[MOD_GM6020_NUM] = {0};
volts[0] = 1000;                    /* 1 号电机给约 1 V */
mod_gm6020_send_voltages(volts, 5u); /* 0x1FF / 0x2FF 两帧；限幅 ±25000 */
/* 反馈由 RX 中断写入；主循环用 mod_gm6020_get_feedback / online / frames 读 */
```

---

## 5. I2C（`bsp_i2c.h`）

### 接口

```c
typedef enum { BSP_I2C_1 = 0, BSP_I2C_MAX } bsp_i2c_port_e;
typedef struct { uint32_t speed_hz; /* 只支持 100000 或 400000 */ } bsp_i2c_cfg_t;
typedef void (*bsp_i2c_done_cb_t)(bsp_i2c_port_e port, bsp_err_e result);

bsp_err_e bsp_i2c_init(bsp_i2c_port_e port, const bsp_i2c_cfg_t *cfg);
bsp_err_e bsp_i2c_deinit(bsp_i2c_port_e port);

/* 阻塞、裸字节 */
bsp_err_e bsp_i2c_write(bsp_i2c_port_e port, uint8_t dev_addr,
                        const uint8_t *data, uint16_t len, uint32_t timeout_ms);
bsp_err_e bsp_i2c_read(bsp_i2c_port_e port, uint8_t dev_addr,
                       uint8_t *data, uint16_t len, uint32_t timeout_ms);

/* 阻塞、寄存器地址（mem_addr_bytes 为 1 或 2） */
bsp_err_e bsp_i2c_mem_write(bsp_i2c_port_e port, uint8_t dev_addr,
                            uint16_t mem_addr, uint8_t mem_addr_bytes,
                            const uint8_t *data, uint16_t len, uint32_t timeout_ms);
bsp_err_e bsp_i2c_mem_read(bsp_i2c_port_e port, uint8_t dev_addr,
                           uint16_t mem_addr, uint8_t mem_addr_bytes,
                           uint8_t *data, uint16_t len, uint32_t timeout_ms);

/* 中断、寄存器地址 */
bsp_err_e bsp_i2c_mem_write_it(bsp_i2c_port_e port, uint8_t dev_addr,
                               uint16_t mem_addr, uint8_t mem_addr_bytes,
                               const uint8_t *data, uint16_t len,
                               bsp_i2c_done_cb_t cb);
bsp_err_e bsp_i2c_mem_read_it(bsp_i2c_port_e port, uint8_t dev_addr,
                              uint16_t mem_addr, uint8_t mem_addr_bytes,
                              uint8_t *data, uint16_t len,
                              bsp_i2c_done_cb_t cb);

/* 扫描 0x08..0x77 的 7 位地址；没有发现设备也返回 BSP_OK（found = 0） */
bsp_err_e bsp_i2c_scan(bsp_i2c_port_e port, uint8_t *addrs, uint8_t max,
                       uint8_t *found, uint32_t timeout_ms);
```

### 行为

- `dev_addr` 是 7 位地址（驱动左移补写/读位）；非法地址 > 0x7F 返回 `BSP_ERR_PARAM`。
- 地址无 ACK 映射为 `BSP_ERR_NODEV`（从 HAL 的 AF 错误位判断）；超时 / 忙 / 其他错误分别映射。
- IT 传输期间重复发起返回 `BSP_ERR_BUSY`；初始化/反初始化期间有在途传输会被拒绝。
- 没有 DMA 方式（当前满足 ≥2 种：阻塞 + 中断）。

### 两种方式的适用场景

| 方式 | 适用场景 | 注意 |
|---|---|---|
| **阻塞** `write/read/mem_*` | 初始化命令流、小寄存器配置、OLED 整屏 flush；调用方可以接受几十毫秒等待 | 阻塞期间 CPU 不处理别的任务；必须带超时 |
| **中断** `mem_*_it` | 较长的寄存器读写、希望主循环继续跑、或在主循环里发起后等回调置位 | 需要 `busy` 标志；回调上下文不能阻塞；当前 BSP 只对寄存器读写提供 IT，不提供裸字节 IT |

OLED 当前用阻塞 mem 写（初始化命令流与 1024 B framebuffer 分页刷新）；I2C 扫描在启动时用于确认 0x3C/0x3D。

---

## 6. SPI（`bsp_spi.h`）

### 接口

```c
typedef enum { BSP_SPI_1 = 0, BSP_SPI_MAX } bsp_spi_port_e;
typedef enum { BSP_SPI_MODE_0 = 0, BSP_SPI_MODE_1, BSP_SPI_MODE_2,
               BSP_SPI_MODE_3, BSP_SPI_MODE_MAX } bsp_spi_mode_e;
typedef enum { BSP_SPI_MSB_FIRST = 0, BSP_SPI_LSB_FIRST,
               BSP_SPI_BIT_ORDER_MAX } bsp_spi_bit_order_e;

typedef struct {
    uint32_t            clock_hz;   /* 请求的 SCLK；取不超过它的最接近分频 */
    bsp_spi_mode_e      mode;
    bsp_spi_bit_order_e bit_order;
} bsp_spi_cfg_t;

typedef void (*bsp_spi_done_cb_t)(bsp_spi_port_e port, bsp_err_e result);

bsp_err_e bsp_spi_init(bsp_spi_port_e port, const bsp_spi_cfg_t *cfg);
bsp_err_e bsp_spi_deinit(bsp_spi_port_e port);

/* 软件片选：select 拉低，deselect 拉高；transfer 不自动控制 CS */
bsp_err_e bsp_spi_select(bsp_spi_port_e port);
bsp_err_e bsp_spi_deselect(bsp_spi_port_e port);

bsp_err_e bsp_spi_transfer(bsp_spi_port_e port, const uint8_t *tx,
                           uint8_t *rx, uint16_t len, uint32_t timeout_ms);
bsp_err_e bsp_spi_transfer_it(bsp_spi_port_e port, const uint8_t *tx,
                              uint8_t *rx, uint16_t len, bsp_spi_done_cb_t cb);
```

### 行为

- 8-bit 全双工主模式，模式 0–3 与 MSB/LSB 可选；`clock_hz` 取不高于请求值的最近分频（PCLK1 / 2..256）。
- **CS 由调用方控制**：`bsp_spi_select` 拉低 PB12，`bsp_spi_deselect` 拉高；多段事务可以在一次 CS 内连续多次 transfer。
- `tx` / `rx` 至少一个非空：`tx == 0` 接收（2-line 主模式下 HAL 会用 `rx` 缓冲当前内容作为 dummy 发出去；需要 0xFF dummy 时请自己传填满 0xFF 的 tx）；`rx == 0` 只发丢弃。
- 中断完成回调由 HAL 的 Tx / Rx / TxRx 三个完成回调统一转发；同一端口一次只允许一个在途传输。
- 初始化失败/参数错误/忙/超时/IO 错误均返回明确错误码；HAL 的 SPI 错误回调统一映射为 `BSP_ERR_IO`。

### 两种方式与适用场景

| 方式 | 适用场景 | 限制 |
|---|---|---|
| **阻塞** `bsp_spi_transfer` | 初始化寄存器读写、小数据量、短事务 | 调用期间 CPU 阻塞；必须给超时 |
| **中断** `bsp_spi_transfer_it` | 需要主循环继续运行时发起短事务；数据量不大 | 每字节中断；缓冲要活到回调 |
| DMA | 大块数据/高速传输 | **本轮未实现**：D-035 时受 MDK-Lite 32 KB 限制去掉；C 板改用 MicroLIB 后已有约 3.5 KB 余量，后续可补（见 [testing.md](testing.md)） |

> 现有演示：`BSP_SPI_1`、模式 0、1,312,500 Hz、8 字节数据 + 2 字节 CRC16（共 10 字节），每 1 s 交替阻塞 / 中断回环；短接 U17 pin5(MOSI) 与 pin7(MISO) 后用 `bsp_check_crc16` 校验，期望 `[I][SPI] blocking loopback PASS (CRC16 ok)` / `[I][SPI] IT loopback PASS (CRC16 ok)`；未短接时提示 `CHECK failed`。本帧改动后待上板复核。

---

## 7. Modules

### 7.1 GM6020（`mod_gm6020.h` + `mod_gm6020_proto.h`）

```c
#define MOD_GM6020_NUM 7u
bsp_err_e mod_gm6020_init(bsp_can_port_e port);
bsp_err_e mod_gm6020_send_voltages(const int32_t volts[MOD_GM6020_NUM],
                                   uint32_t timeout_ms);
bsp_err_e mod_gm6020_get_feedback(uint8_t id, gm6020_fb_t *out);
int       mod_gm6020_online(uint8_t id);
uint32_t  mod_gm6020_frames(uint8_t id);
uint32_t  mod_gm6020_rx_errors(void);
```

- 协议（只依赖 `bsp_err.h`，不依赖总线 / HAL）：控制帧 0x1FF（电机 1–4）/ 0x2FF（电机 5–7），每槽 2 字节大端有符号电压，限幅 ±25000；反馈 ID 0x204 + ID（有效 0x205..0x20B，1 kHz），角度 0..8191、转速 rpm、电流 raw、温度 °C、DATA[7] 必须为 0。
- 数据校验：`gm6020_unpack_feedback()` 返回 `bsp_err_e`；NULL → `BSP_ERR_PARAM`；角度 > 8191 或 DATA[7] != 0 → `BSP_ERR_CHECK`。
- 模块侧：`init` 绑定一个 CAN 端口并注册 RX 回调；收到反馈 ID 时先要求标准数据帧、DLC=8，再做协议校验；不合法的帧计入 `mod_gm6020_rx_errors()`；反馈在中断里只更新最新一帧，用 seqlock 让主循环读到一致快照；没收到过反馈时 `get_feedback` 返回 `BSP_ERR_STATE`，`online` 可用于门控（小电压测试先等反馈才发帧）。
- 一个 CAN 端口同一时刻只能绑定一个模块（BSP 每端口一个 RX 回调）。

### 7.2 OLED（`mod_oled.h`）

```c
bsp_err_e mod_oled_init(bsp_i2c_port_e port, uint8_t addr); /* 7 位地址 */
bsp_err_e mod_oled_clear(void);
bsp_err_e mod_oled_draw_text(uint8_t page, uint8_t col, const char *text);
bsp_err_e mod_oled_flush(void);
```

- SSD1306 兼容 128×64，页寻址（每页 8 像素），5×7 字体（6 像素字符宽），1024 B 静态 framebuffer；
- `draw_text` 只写入缓冲；`flush` 阻塞发送整屏；`page` 0..7、`col` 0..127 越界返回 `BSP_ERR_PARAM`；
- 字号、坐标、清屏与参数检查由 host 单测覆盖；当前工程未启用 SH1106 的列偏移（如需 `MOD_OLED_COL_OFFSET=2`，未验证）。

---

## 8. Applications

```c
bsp_err_e app_init(void);
void      app_loop(void);
uint32_t  app_log_errors(void);
```

- `app_init()` 完成 UART1 / tick / log、CAN1 + GM6020、I2C2 + OLED、UART2 DMA 回显、SPI 回环的初始化；UART1/tick/log 失败返回错误（main 进 `Error_Handler()`），CAN/OLED/UART2/SPI 失败只记日志、不致命。
- `app_loop()` 是裸机表驱动调度：每个任务 `{period_ms, last_ms, run}`，每次进入前重新读 `bsp_tick_ms()`，到期就更新 `last_ms` 并执行；不是抢占式调度，任务函数要尽快返回。
- `app_init()` 对 UART1 / tick / log 返回各自的 `bsp_err_e`，不再统一改成 `BSP_ERR_IO`；其余外设失败记录日志，OLED 更新、UART2 DMA、SPI 回调 / 取消片选的返回值都检查。
- `app_log_errors()` 返回自启动以来 `bsp_log_write()` 失败的次数；`app_task_tick` 在计数变化时打印 `[W][LOG] write failures=N`；`app_task_gm6020` 在拒绝帧计数变化时打印 `[W][GM6020] rejected frames=N`。
- 任务表与默认周期见 [architecture.md](architecture.md#73-applications-周期任务)；`MOTOR_TEST_ENABLE` 宏在 `Applications/app_main.c` 顶部，默认 0。

---

## 9. 接口示例索引

| 场景 | 位置 |
|---|---|
| UART2 DMA 回显 + FIFO | `Applications/app_main.c`（`uart2_*`） |
| OLED 初始化与刷新 | `Applications/app_main.c`（`oled_demo_*`） |
| CAN + GM6020 反馈打印 | `Applications/app_main.c`（`app_task_gm6020`）、`Modules/mod_gm6020.*` |
| GM6020 小电压演示 | `Applications/app_main.c`（`motor_test_service`，默认关闭） |
| SPI 回环演示 | `Applications/app_main.c`（`spi_demo_*`、`app_task_spi`；8 数据字节 + 2 字节 CRC16） |
| 启动顺序 | `project/cboard/Core/Src/main.c`、`Applications/app_main.c`（`app_init`） |

> 所有 `*_it` / `*_dma` 回调都在中断上下文；不要在回调里调用 `bsp_log_*`、阻塞 UART 或 `mod_oled_flush` 之类会长时间占用 CPU 的函数。
