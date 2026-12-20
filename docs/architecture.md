# 架构与目录说明

> 适用：RM 2027 电控考核 · 任务 01 Frameworks（修订版，2026-12-20）。
> 本文给出架构图、目录说明、启动流程、并发/错误模型和关键参数；方案选择的完整过程见 [decisions.md](decisions.md)。

## 1. 目标与约束

修订版任务 01 的硬要求（依据 2026-12-20 收到的 4 页修订版考核题整理）：

1. 至少封装 **UART/USART、CAN、I2C、SPI**；
2. 对所购买的物资进行封装；
3. 模块化、高扩展性；
4. 使用 C 语言，按 **BSP / Module / Application** 分层；外设只通过统一接口暴露，业务代码不直接调用 HAL；
5. 每个外设封装至少支持阻塞、中断、DMA 三种方式中的两种，并在文档说明适用场景；
6. 统一错误码与日志接口；初始化失败、通信超时、数据校验失败必须有明确返回值，不允许静默失败；
7. 框架能在另一块不同型号 STM32 上完成最小移植（至少跑通串口与一个定时器）。

本项目用两块板验证跨系列移植：

| 板卡 | MCU | 定位 | 已实现 |
|---|---|---|---|
| C8T6 核心板 | STM32F103C8T6 | 最小移植证明板 | 1 ms tick、UART 阻塞收发、日志（最小链路） |
| RoboMaster 开发板 C 型 | STM32F407IGH6 | 主要开发/验收板 | tick、UART（阻塞/中断/DMA）、CAN、I2C、SPI、OLED、GM6020、Applications |

## 2. 架构图

![分层架构](architecture.svg)

Mermaid 版本（GitHub / 支持 Mermaid 的 Markdown 查看器可直接渲染）：

```mermaid
flowchart TB
    subgraph APP["Applications（应用层）"]
        A1["app_init() / app_loop()<br/>裸机表驱动周期任务"]
    end
    subgraph MOD["Modules（设备/模块层）"]
        M1["mod_gm6020 + mod_gm6020_proto<br/>GM6020 CAN 协议与反馈"]
        M2["mod_oled<br/>SSD1306 128x64 framebuffer"]
    end
    subgraph IF["BSP / Interface（硬件无关合约）"]
        I1["bsp_err / bsp_check / bsp_log / bsp_tick"]
        I2["bsp_uart / bsp_can / bsp_i2c / bsp_spi"]
    end
    subgraph DRV["BSP / Driver + Port（按 MCU 适配）"]
        D1["stm32f4xx：全量外设<br/>handle_of + CubeMX MSP"]
        D2["stm32f1xx：最小移植<br/>tick + UART 阻塞"]
    end
    subgraph HAL["HAL / LL / CMSIS"]
        H1["STM32 HAL、CMSIS、启动文件<br/>project/*/Core 胶水"]
    end
    APP --> MOD
    APP --> IF
    MOD --> IF
    IF --> DRV
    DRV --> HAL
    T["Tests/host（PC gcc）<br/>120 项断言"] -.-> IF
```

**依赖规则**：只允许向下调用。`Applications` 可直接调用 `Modules` 和 `BSP-Interface`；`Modules` 只依赖 `BSP-Interface`；`BSP-Interface` 是纯头文件合约，没有 HAL 依赖；`BSP-Driver` 是唯一调用 HAL 的层；`project/*/Core` 里的 CubeMX 生成代码属于板级胶水（Port/工程配置），不在业务层内。

验证方式（在仓库根目录执行，期望没有输出）：

```powershell
Get-ChildItem BSP\Interface,Modules,Applications -Recurse -File -Include *.c,*.h |
  Select-String -Pattern 'HAL_|stm32.*\.h|#include\s+"main\.h"'
```

> 说明：`BSP/Interface` 的 `bsp_log.c` / `bsp_err.c` / `bsp_check.c` 是接口的纯逻辑实现（可 PC 单测），其余接口只有 `.h` 声明；`Modules` 的 `mod_gm6020_proto.*` 只依赖 `bsp_err.h` 的错误码类型，不依赖总线 / HAL。

## 3. 目录说明

| 路径 | 内容 | 约束 / 备注 |
|---|---|---|
| `Applications/` | `app_main.c/.h`：初始化顺序、裸机表驱动调度、OLED/UART2/SPI/GM6020 演示 | 只调用 `Modules` / `BSP-Interface`；不出现 HAL |
| `BSP/Interface/` | `bsp_err`、`bsp_log`、`bsp_check`（含实现）；`bsp_tick`、`bsp_uart`、`bsp_can`、`bsp_i2c`、`bsp_spi` 的接口声明 | 硬件无关；所有端口用逻辑枚举 |
| `BSP/Driver/stm32f4xx/` | `bsp_tick_f4.c`、`bsp_uart_f4.c`、`bsp_can_f4.c`、`bsp_i2c_f4.c`、`bsp_spi_f4.c` | 唯一出现 HAL 的地方；逻辑端口→`huart/hcan/hi2c/hspi` 映射 |
| `BSP/Driver/stm32f1xx/` | `bsp_tick_f1.c`、`bsp_uart_f1.c` | 最小移植；TICK 用 TIM4、UART 用 USART1，仅实现 `BSP_UART_1` 阻塞接口 |
| `Modules/` | `mod_gm6020`（总线侧）、`mod_gm6020_proto`（纯协议）、`mod_oled`（SSD1306 I2C） | 设备/模块层；只依赖 BSP 接口 |
| `project/cboard/` | CubeMX + Keil 工程（`Core/`、`Drivers/`、`MDK-ARM/cboard.uvprojx`、`cboard.ioc`） | 完整外设：USART1/6、TIM6、CAN1/2、I2C2、SPI2、DMA；`-Oz`、`-DMOD_OLED_COL_OFFSET` 未定义 |
| `project/c8t6/` | CubeMX + Keil 工程（STM32F103C8T6） | 最小链路：USART1、TIM4 1 ms；main 自测 boot/tick |
| `Tests/host/` | `build.ps1` + 7 个 PC 单测（含 `bsp_check` CRC、GM6020 模块校验、旧 MSVCRT 截断回归） | `gcc -std=c99 -Wall -Wextra -Werror -pedantic` |
| `docs/` | 本目录：架构、接口、移植、测试、硬件、ADR、自检报告、提交检查表 | 见 [README.md](README.md) |
| `ai-sessions/` | AI 使用过程概述（按阶段记录解决/学习内容、产出与验证） | 考核提交物；见 [ai-sessions/README.md](../ai-sessions/README.md) |

目录树（截到第二层）：

```text
rm-framework-2027-v2/
├── Applications/                 # 业务层：app_init / app_loop、周期任务
├── Modules/                      # GM6020、OLED 设备模块
├── BSP/
│   ├── Interface/                # 硬件无关接口（bsp_*）
│   └── Driver/
│       ├── stm32f1xx/            # C8T6 最小驱动
│       └── stm32f4xx/            # C 板全量驱动
├── project/
│   ├── c8t6/                     # F103 工程
│   └── cboard/                   # F407 工程（CubeMX + Keil）
├── Tests/host/                   # PC 单测
├── docs/                         # 开发文档（本目录）
├── ai-sessions/                  # AI 使用过程概述
├── README.md
└── .gitignore
```

## 4. 启动流程

```
Reset → main()
  ├─ HAL_Init()
  ├─ SystemClock_Config()
  ├─ MX_GPIO_Init() / MX_USART1_UART_Init() / MX_USART6_UART_Init() / MX_TIM6_Init()
  ├─ MX_CAN1_Init() / MX_CAN2_Init() / MX_I2C2_Init() / MX_SPI2_Init()
  ├─ app_init()
  │    ├─ bsp_uart_init(BSP_UART_1, 115200) → bsp_tick_init() → bsp_log_init(UART1 sink)
  │    ├─ bsp_can_init(BSP_CAN_1, 1 Mbps Normal) → mod_gm6020_init(BSP_CAN_1)
  │    ├─ oled_demo_init()：BSP_I2C_1(400 kHz) → 扫描 0x3C/0x3D → mod_oled_init
  │    ├─ uart2_demo_init()：BSP_UART_2(USART1) DMA banner/回显
  │    ├─ spi_demo_init()：BSP_SPI_1(SPI2) 1.3125 MHz 回环
  │    └─ 任务表 last_ms 初始化
  └─ while (1) app_loop()
       └─ 每轮按任务表检查 (now_ms - last_ms) >= period_ms
```

应用层启动日志顺序（正常上板时可见）：`BOOT` → `CAN` → `GM6020` → `I2C`/`OLED` → `UART` → `SPI` → `APP`（实际顺序以 `app_init` 为准；CAN/OLED/UART2/SPI 初始化失败只记日志不致命，UART1/tick/log 失败返回错误由 `main` 调 `Error_Handler()`）。

## 5. 并发、中断与缓冲所有权

| 路径 | 中断上下文做什么 | 主循环做什么 | 保护方式 |
|---|---|---|---|
| UART2（USART1）DMA 回显 | HAL 完成回调 → BSP 回调 → 把收到的字节写入 64 B FIFO、启动下一字节 TX DMA | 每秒打印 `rx/tx/drop` 计数 | 忙标志 + `volatile` 计数 + 单生产者/单消费者 FIFO；ISR 不调用 `bsp_log` |
| CAN1 + GM6020 | RX0 中断取空 FIFO0 → BSP 分发 → 模块校验帧型 / DLC / 数据后只写最新反馈帧，畸形帧计入拒绝计数 | 每 200 ms 读快照并打印，拒绝计数变化时打印 | seqlock：先读序号，奇数重试；偶数读快照后再读序号，相等才返回；未收到时 `get_feedback` 返回 `BSP_ERR_STATE`；协议函数校验失败返回 `BSP_ERR_CHECK`，回调侧计入拒绝计数 |
| I2C OLED | IT 传输完成/错误回调 → BSP 通知调用方 | 渲染 framebuffer → 阻塞 `mod_oled_flush` | 每端口 `busy` 状态；重复发起返回 `BSP_ERR_BUSY` |
| SPI loopback | SPI2 IRQ → HAL 回调 → BSP 清 busy、调用户回调（回调里拉高 CS） | 每 1 s 交替发起阻塞 / 中断传输 8 字节数据 + 2 字节 CRC16，用 `bsp_check_crc16` 校验 | 每端口 `busy`；缓冲为静态数组；回调上下文不允许阻塞；校验失败返回 `BSP_ERR_CHECK` |
| tick | TIM 更新中断累加 `s_tick_ms`（`volatile`） | `bsp_tick_ms()` 读取 | 32 位自然回绕；时间比较用 `(now - start) >= ms` |

约定：

- **中断里不做阻塞 I/O、不打日志、不动态分配内存**；
- 所有 `*_it` / `*_dma` 传输的缓冲区必须在回调之前保持有效（推荐静态或全局缓冲区）；
- ISR 回调里的应用代码只置标志、搬运字节、启动下一次传输，主循环负责打印和状态机；
- 同一端口同一方向只允许一个在途传输，重复发起返回 `BSP_ERR_BUSY`。

## 6. 统一错误码与日志

错误码（[bsp_err.h](../BSP/Interface/bsp_err.h)）：

| 码 | 值 | 含义 |
|---|---|---|
| `BSP_OK` | 0 | 成功 |
| `BSP_ERR_PARAM` | -1 | 参数非法（空指针、长度 0、非法端口/模式等） |
| `BSP_ERR_STATE` | -2 | 状态错误（未初始化、尚未有反馈等） |
| `BSP_ERR_TIMEOUT` | -3 | 等待超时 |
| `BSP_ERR_BUSY` | -4 | 上一次操作仍在进行 |
| `BSP_ERR_IO` | -5 | 底层 I/O 失败（HAL 错误、回调错误等） |
| `BSP_ERR_NODEV` | -6 | 设备无应答（I2C NACK） |
| `BSP_ERR_CHECK` | -7 | 数据校验失败（协议帧结构、字段范围或 CRC 不匹配） |

`bsp_err_str()` 不返回 NULL，未知值返回 `"UNKNOWN"`。

日志接口（[bsp_log.h](../BSP/Interface/bsp_log.h)）：

- 可替换 sink：`bsp_err_e (*bsp_log_sink_t)(const char *data, uint16_t len)`；
- 级别：`ERROR / WARN / INFO / DEBUG / NONE`；
- 输出格式 `[E|W|I|D][TAG] 内容\r\n`，128 B 静态缓冲，超长截断并保证 NUL 结尾；
- sink 的错误原样返回；被过滤的消息返回 `BSP_OK`；
- `bsp_log_set_level()` 对非法级别返回 `BSP_ERR_PARAM`；应用层 `APP_LOG()` 检查每次 `bsp_log_write()` 的返回值，失败累计到 `app_log_errors()`，`app_task_tick` 发现计数变化时打印 `[W][LOG] write failures=N`；C8T6 最小 main 对日志失败调用 `Error_Handler()`；
- 截断：兼容旧 MSVCRT / MinGW 的 `snprintf` / `vsnprintf` 在截断时返回 -1（D-039）：只要确实写满剩余缓冲就继续发送截断文本，仍保证 NUL 结尾；空输出 / 未写满且返回负数才判为 `BSP_ERR_IO`；
- **限制**：`bsp_log_write()` 使用静态格式化缓冲，不可在 ISR 中与主循环同时调用（见头文件注释）；当前日志调用都在主循环。

数据校验链（`BSP_ERR_CHECK`）：

| 层 | 校验内容 | 失败返回 / 记录 |
|---|---|---|
| BSP / Interface | `bsp_check` 提供 CRC-16/CCITT-FALSE（`bsp_crc16` / `bsp_check_crc16`）；CRC 不匹配返回 `BSP_ERR_CHECK` | 调用方直接拿到错误码 |
| BSP / Driver | 参数、端口、长度、地址、状态、超时、NACK、HAL IO 检查 | `BSP_ERR_PARAM/STATE/TIMEOUT/BUSY/IO/NODEV` |
| Modules | GM6020 反馈必须是标准数据帧、DLC=8、ID 0x205..0x20B；角度 0..8191、DATA[7]=0；不相关 CAN ID 忽略，GM6020 畸形帧计入拒绝计数 | `BSP_ERR_CHECK`；`mod_gm6020_rx_errors()` |
| Applications | SPI 回环帧 CRC16 校验；OLED / UART / GM6020 的返回值都检查或计数 | `BSP_ERR_CHECK` / 日志与计数 |

> 说明：GM6020 与 SSD1306 协议本身不带 CRC，因此 Module 做的是结构 / 范围校验；带 CRC 的设备可直接用 `bsp_check_crc16`，把 `BSP_ERR_CHECK` 上抛。

## 7. 关键参数

### 7.1 时钟

| 项 | C8T6（STM32F103C8T6） | C 板（STM32F407IGH6） |
|---|---|---|
| HSE | 8 MHz | **12 MHz** |
| PLL | ×9 | PLLM=12, PLLN=336, PLLP=2（PLLQ=4，未用 USB） |
| SYSCLK | 72 MHz | 168 MHz |
| AHB / APB1 / APB2 | 72 / 36 / 72 MHz | 168 / 42 / 84 MHz |
| 1 ms tick | TIM4：PSC=71，ARR=999；APB1 定时器时钟 72 MHz | TIM6：PSC=83，ARR=999；APB1 定时器时钟 84 MHz |

> C 板 HSE 的 12 MHz 是修正后的值（见 [decisions.md](decisions.md) D-013）；如果沿用 C8T6 的 8 MHz 配置，SYSCLK 会变成 252 MHz、UART 波特率偏高 1.5 倍。

### 7.2 C 板外设配置（当前工程）

| 外设 | 引脚 / 资源 | 参数 |
|---|---|---|
| 日志 UART1（丝印 UART1）= USART6 | PG14=TX、PG9=RX | 115200 8N1，阻塞发送 |
| UART2（丝印 UART2）= USART1 | PA9=TX、PB7=RX；RX DMA2 Stream2、TX DMA2 Stream7（Ch4） | 115200 8N1，阻塞 / 中断 / DMA；应用用 DMA 回显 |
| CAN1 | PD0=RX、PD1=TX（AF9） | 1 Mbps，Prescaler=3，BS1=11 TQ，BS2=2 TQ，SJW=1 TQ（14 TQ，采样点 85.7%），FIFO0 中断（优先级 6），滤器 bank 0 |
| CAN2 | PB5=RX、PB6=TX（AF9） | 1 Mbps，同一时序；滤器 bank 14；驱动已实现，当前应用只用 CAN1 |
| I2C2 | PF0=SDA、PF1=SCL（AF4 OD，板载 2.2 kΩ 上拉到 3.3 V） | 400 kHz；阻塞 + 中断；地址 7 位（OLED 0x3C/0x3D） |
| SPI2 | PB12=CS（GPIO 输出，空闲高）、PB13=SCK、PB14=MISO、PB15=MOSI（AF5） | 请求 1,312,500 Hz（42 MHz ÷ 32 = 1.3125 MHz），模式 0，MSB first；阻塞 + 中断；无 DMA；8 字节数据 + 2 字节 CRC16 回环（旧 8 字节版已上板通过，新 CRC 帧待复核） |
| OLED | I2C2，0x3C / 0x3D | SSD1306 兼容 128×64，页寻址，5×7 字体，1024 B framebuffer |
| 电机 | CAN1，GM6020 ID 1..7 | 反馈 0x205..0x20B，1 kHz；电压指令限幅 ±25000（约 ±25 V；1000≈1 V） |

### 7.3 Applications 周期任务

| 任务 | 周期 | 说明 |
|---|---|---|
| `app_task_tick` | 1000 ms | `[I][TICK] tick` 心跳 |
| `app_task_gm6020` | 200 ms | 打印在线电机的角度/转速/电流/温度/帧数 |
| `app_task_oled` | 1000 ms | 刷新 `RM2027 OLED OK` 与秒数 |
| `app_task_uart2` | 1000 ms | UART2 回显计数变化时打印 `rx/tx/drop` |
| `app_task_spi` | 1000 ms | 阻塞 / 中断交替回环（8 数据 + 2 CRC16）；无跳线时提示 `CHECK` 失败 |
| `motor_test_service` | 10 ms（仅 `MOTOR_TEST_ENABLE=1`） | GM6020 小电压测试；默认关闭，详见 [testing.md](testing.md) |

默认 `MOTOR_TEST_ENABLE=0`，所以任务表为 5 项。`app_loop()` 每轮逐任务重新读 `bsp_tick_ms()`，长任务不会把后续任务整体后移（见 code-review 的修复记录）。

### 7.4 构建与体积（2026-12-20 实测）

| 工程 | 编译器 | 结果 | 体积（Code / RO / RW / ZI） | 备注 |
|---|---|---|---|---|
| C 板 | Keil ARMCLANG V6.24 | 0 Error / 0 Warning | 27728 / 1436 / 128 / 3168 B | 镜像 29,292 B < 32,768 B；`-Oz` + MicroLIB（`useUlib=1`） |
| C8T6 | Keil ARMCLANG V6.24 | 0 Error / 0 Warning | 12868 / 868 / 16 / 1928 B | 最小移植工程，标准 C 库 |
| host | gcc（C99 严格选项） | 7 个测试全过 | — | 120 项断言（9 + 9 + 28 + 8 + 28 + 20 + 18） |

> C 板使用 Keil MDK-Lite 评估版时受 32 KB 链接限制：此前为把 UART DMA 和 SPI 放进去，C 选项由 `-Os` 调为 `-Oz`，并放弃 SPI DMA（D-035）。加入 `BSP_ERR_CHECK` / CRC 校验 / 返回值检查后标准 C 库链接为 33,304 B 超限，改用 Keil **MicroLIB**（`useUlib=1`）后为 29,224 B；D-039 复测修复后为 29,292 B；SPI DMA 仍未实现（详见 [testing.md](testing.md) 问题记录与 [decisions.md](decisions.md) D-038 / D-039）。

## 8. 设计取舍摘要

| 选择 | 理由 | 记录 |
|---|---|---|
| 逻辑端口枚举 + 驱动 `handle_of` 映射 | 换板只改 Driver/Port，应用和接口不变 | D-001、D-002、D-007 |
| 统一 `bsp_err_e` | 类型清晰、可打印错误名、不静默失败 | D-004 |
| 可替换日志 sink | 日志与 UART 解耦，PC 可单测、后续可换输出 | D-009 |
| UART 先阻塞后逐层追加 IT/DMA | 不破坏已有签名；同一接口演进 | D-005、D-030、D-031 |
| GM6020 放 Modules、协议独立成纯函数文件 | 设备协议与总线操作归模块层；纯协议可 host 单测 | D-027 |
| OLED 用 I2C 帧缓冲 | 页面渲染与总线发送解耦；1024 B 静态内存可控 | D-029 |
| SPI 阻塞 + 中断，不上 DMA | 考核每外设 ≥2 种方式已满足（UART 三种）；D-035 时受 32 KB 限制去掉，本轮未扩展 | D-035、D-038 |
| 裸机表驱动调度 | 当前任务简单、可预测；FreeRTOS 不在修订版任务 01 硬要求中 | D-032、D-034 |
| 统一 `BSP_ERR_CHECK` + CRC-16 校验链 | 数据校验失败有明确错误码；协议结构校验与通用 CRC 分层 | D-038 |
| 改用 MicroLIB | 在 MDK-Lite 32 KB 下为错误码/校验/返回值检查腾出约 3.5 KB | D-038 |

## 9. 已知限制与后续

1. **Port 层未独立成目录**：逻辑端口到句柄的映射（`handle_of`）在 Driver 内，引脚/时钟/中断在 CubeMX MSP 中；答辩时需要能讲清这一层。后续可抽 `BSP/Port/`。
2. **F1 只做最小移植**：C8T6 只有 `bsp_tick` 与 `bsp_uart`（阻塞）；CAN/I2C/SPI 未在 F1 实现。考核只要求最小移植（串口 + 定时器），已满足。
3. **SPI 无 DMA**：当前 SPI 支持阻塞 + 中断；本轮未实现 DMA。此前受 32 KB 限制去掉；改用 MicroLIB 后镜像 29,292 B，已有约 3,476 B 余量，后续可按需按 UART 的 `_dma` 模式补。
4. **`cboard.ioc` 未完全同步**：USART1 的 DMA 仍手写在 `usart.c`；SPI2 已进 ioc（不含 DMA）；不要直接 CubeMX 重新生成，否则会丢手写配置与 Keil 文件。
5. **日志阻塞**：UART1 日志仍用阻塞发送，且格式化缓冲不可 ISR 重入；当前日志都在主循环，满足现状。
6. **大小余量**：C 板镜像 29,292 B（MicroLIB + `-Oz`），约 3,476 B 余量；MicroLIB 切换后的日志格式化输出需要上板复核。
7. **无 HIL 自动化**：当前验证是 PC 单测 + Keil 构建 + 上板手工验收（详见 [testing.md](testing.md)）。
8. **数据校验**：`BSP_ERR_CHECK` + `bsp_check` CRC-16 已提供；GM6020 在 Module 做帧型 / DLC / 角度 / 保留字节校验；SPI 演示在应用层做 CRC16 校验；OLED 当前没有读回 / 校验字段。带 CRC 的新设备可直接使用 `bsp_check_crc16()`。
9. **IT/DMA 传输的软件超时**：BSP 依赖 HAL 回调完成；若总线挂死，应用层需自己的超时策略（当前 SPI 演示有 50 ms 回调超时停止 demo；UART/CAN 目前依 HAL 错误回调）。

## 10. 工程化考量（补充视角）

这一节按题目前言提到的几个维度补充说明本框架的取舍；本任务的范围是框架（任务 01），不是完整整机产品，因此不包含正式 BOM、热设计、EMC 与机械集成。

| 维度 | 本框架的做法 | 取舍 / 后续 |
|---|---|---|
| 硬件选型 | 用 RoboMaster C 板的板载 CAN 收发器（TJA1044）、I2C 上拉与用户接口，不需要外接 CAN/串口扩展板；C8T6 只做最小移植验证 | 这是开发板方案，不等于最终机器人 BOM；量产要重新做器件选型、成本与货源评估 |
| 电源与信号完整性 | CAN 收发器用 5V、MCU 与 I2C/OLED 用 3.3V；UART 适配器只接 3.3V 电平并不接 VCC；CAN 共地、板载 120 Ω 与电机终端约 60 Ω；U17 上 I2C 与 SPI 共用接口但引脚分开 | 交接前确认 5V 轨；不要重复并终端电阻；SPI 回环只短接 MOSI/MISO；长线、EMC、保护器件没有做测试 |
| 接口与协议 | CAN 1 Mbps 采样点 85.7%（比默认更利于长线容错）；I2C 400 kHz；SPI 模式 0 / 1.3125 MHz；UART 115200；统一返回码 + HAL 错误映射；`BSP_ERR_CHECK` + CRC-16 校验链 | GM6020 / I2C OLED 协议本身不带 CRC，因此做帧结构 / 范围校验；带 CRC 的设备用 `bsp_check_crc16`；SPI 回环演示 CRC 帧 |
| 实时性与可靠性 | 1 ms 系统 tick；CAN 1 kHz 反馈用中断收、主循环 200 ms 读快照；UART2 DMA 减少 CPU 逐字节开销；静态内存、无动态分配；seqlock、忙标志、错误回调 | 没有看门狗/任务级监控；无 RTOS（修订版不要求）；IT/DMA 超时依赖 HAL 回调，应用层需要自己的恢复策略；阻塞日志会占用主循环时间 |
| 可调试性 | 统一日志 tag、错误码字符串、启动自检日志（I2C 扫描、OLED、SPI 回环结果）；Keil Watch + 串口；问题排查过程写进 ADR；PC 端 host 测试不依赖板子 | 无逻辑分析仪波形、无自动化 HIL；`bsp_log` 不能从 ISR 重入 |
| 可维护性 | 逻辑端口 + 接口/驱动分离；纯协议/渲染可单测；命名统一（`bsp_* / mod_* / app_* / test_*`）；决策与变更都有 ADR 和 commit；有移植指南；错误返回与校验链统一 | Port 层还没有独立目录；`cboard.ioc` 与手写 DMA 未完全同步；SPI DMA 仍未实现 |
| 成本 | 当前只用开发板既有外设 + 0.96 寸 OLED + 两根 USB-TTL，不额外增加总线收发器/桥片；U17 复用一个连接器 | 没有做正式 BOM/单价核算；`-Oz` + MicroLIB 与放弃 SPI DMA 是 MDK-Lite 32 KB 限制导致的设计约束；有正式 Keil 授权可以重新评估 |

对应产品开发周期：

- **定义**：题目要求 → 双板目标与范围（D-001 / D-002 / D-034）；
- **设计**：分层、接口、错误码、日志、驱动方式（D-004 ~ D-009、D-027、D-029、D-030）；
- **实现/测试**：模块与驱动代码、host 单测、上板验收（[testing.md](testing.md)）；
- **发布准备**：`docs/` 与 `ai-sessions/`、提交检查表（[submission.md](submission.md)）。
