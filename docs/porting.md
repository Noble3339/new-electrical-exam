# 移植步骤（另一块不同型号 STM32）

> 目标：证明框架能换一块不同型号的 STM32，只改 **Driver / Port** 就能跑通串口和一个定时器。
> 本项目已经完成 **STM32F103C8T6（F1）** 与 **STM32F407IGH6（F4）** 两块板的移植，证据见第 5 节。

## 1. 移植原则

1. **接口不动**：`BSP/Interface/*.h`、`Modules/*.h`、`Applications/*.h` 不改签名、不改枚举含义。
2. **只改驱动/板级**：换 MCU 时新增或修改 `BSP/Driver/<mcu>/` 与 `project/<board>/` 的引脚、时钟、NVIC、DMA 配置。
3. **逻辑端口不变**：应用仍写 `BSP_UART_1`、`BSP_TICK`、`BSP_CAN_1` 等；驱动里用 `handle_of()` 把逻辑端口映射到本 MCU 的 HAL 句柄。
4. **向上只通过接口 / 回调**：驱动不反向调用 Applications；HAL 只出现在 Driver 和 project 胶水里。
5. **最小移植先于完整移植**：先通过“串口 + 定时器”，再逐个补 CAN/I2C/SPI/模块。

## 2. 换板时改什么、不改什么

| 内容 | 换 MCU 时 | 说明 |
|---|---|---|
| `BSP/Interface/*.h`、`bsp_err.c`、`bsp_log.c`、`bsp_check.c` | **不改** | 硬件无关合约 + 纯逻辑实现（错误码 / 日志 / CRC-16 校验） |
| `Modules/`、`Applications/` | **不改**（或只改板级演示） | 只依赖接口；换板不应改逻辑 |
| `BSP/Driver/<mcu>/bsp_xxx_*.c` | 新增/修改 | 唯一出现 HAL 的地方；映射逻辑端口→句柄、实现方式（阻塞/IT/DMA） |
| `project/<board>/Core`（CubeMX 生成） | 新增/修改 | 时钟、引脚、外设初始化、MSP、中断入口 |
| `project/<board>/MDK-ARM/*.uvprojx` | 新增/修改 | 加入驱动/模块/应用源文件和 include 路径 |
| `project/<board>/*.ioc` | 新增/修改 | 记录配置；注意手写配置（DMA、MSP）不会被 CubeMX 自动补全 |
| `Tests/host/` | 不改 | 纯逻辑（err/log/协议/渲染）与 MCU 无关 |

当前两套驱动的对应关系：

| 能力 | F4（C 板） | F1（C8T6） |
|---|---|---|
| tick 1 ms | `bsp_tick_f4.c`（TIM6） | `bsp_tick_f1.c`（TIM4） |
| UART 阻塞 | `bsp_uart_f4.c`（USART6 / USART1） | `bsp_uart_f1.c`（USART1） |
| UART IT / DMA | `bsp_uart_f4.c` | **未实现**（最小移植范围） |
| CAN | `bsp_can_f4.c`（CAN1 / CAN2） | 未实现 |
| I2C | `bsp_i2c_f4.c`（I2C2） | 未实现 |
| SPI | `bsp_spi_f4.c`（SPI2） | 未实现 |

> 最小移植的考核要求只覆盖“串口 + 一个定时器”，C8T6 的上述缺项不构成失败；如果要在 F1 上跑全量外设，按同样的接口实现补驱动即可。

## 3. 新板最小移植步骤（UART + 定时器）

### 3.1 建立工程

1. 在 CubeMX 选择目标 MCU，确认 **HSE/外部晶振频率** 与板子实际一致（本项目 C 板就因为沿用 8 MHz 而把 12 MHz 实际值配错，见第 4 节）。
2. 配置时钟树，记录 SYSCLK、AHB、APB1/APB2 频率；以后算 UART、CAN、SPI、定时器都靠它。
3. 配置一个 **1 ms 定时器**（基准定时器即可），使能更新中断与 NVIC。
4. 配置一个 **UART**（TX/RX，115200 8N1），使能对应 GPIO 复用与 NVIC（至少阻塞发送）；需要 IT/DMA 时再补 NVIC/DMA 请求。
5. 生成 MDK-ARM（Keil AC6）工程，保留 `Core/`、`Drivers/`、启动文件。

### 3.2 驱动

1. 在 `BSP/Driver/<mcu>/` 新建 `bsp_tick_<mcu>.c`：
   - 包含对应 CubeMX 的 `tim.h`（或其他外设头）；
   - `bsp_tick_init()` 启动定时器中断；`HAL_TIM_PeriodElapsedCallback` 只服务自己的定时器句柄，累加 `s_tick_ms`；
   - 对外只暴露 `bsp_tick.h` 的两个函数。
2. 在 `BSP/Driver/<mcu>/` 新建 `bsp_uart_<mcu>.c`：
   - `uart_handle_of()` 把 `BSP_UART_1` 映射到本板的 UART 句柄；
   - `bsp_uart_init` 填 `Init` 字段并 `HAL_UART_Init`；阻塞收发映射 `HAL_UART_Transmit/Receive`；
   - HAL 的 `HAL_BUSY/HAL_TIMEOUT/其他` 映射成 `BSP_ERR_BUSY/BSP_ERR_TIMEOUT/BSP_ERR_IO`。
3. 把接口头文件目录 `BSP/Interface`、对应驱动目录、`Modules`、`Applications` 加入 Keil 的 Include Path；把驱动 `.c` 加入工程（或 `Framework/BSP` 组）。

### 3.3 应用胶水（最小）

在 `Core/Src/main.c` 的 USER CODE 区（或你自己的 application）：

```c
const bsp_uart_cfg_t uart_cfg = { 115200u };

if (bsp_uart_init(BSP_UART_1, &uart_cfg) != BSP_OK) { Error_Handler(); }
if (bsp_tick_init() != BSP_OK) { Error_Handler(); }
if (bsp_log_init(log_sink_uart, BSP_LOG_INFO) != BSP_OK) { Error_Handler(); }

if (bsp_log_write(BSP_LOG_INFO, "BOOT", "boot v2 <board>") != BSP_OK) { Error_Handler(); }
```

主循环用 `bsp_tick_ms()` 每 1000 ms 打印一次 `[I][TICK] tick`。这就是 C8T6 的最小验证逻辑（详见 `project/c8t6/Core/Src/main.c`）。

### 3.4 验证清单（最小移植）

- [ ] Keil 全量重建 **0 Error / 0 Warning**；
- [ ] host tests 仍全过（接口和纯逻辑没被改坏）；
- [ ] 上板：串口 115200 8N1 收到 `[I][BOOT] boot v2 ...`，之后每秒 `[I][TICK] tick`；
- [ ] tick 周期正确（用串口行间隔或秒表粗验；有示波器可看调试引脚）；
- [ ] 接口头文件 `BSP/Interface/*.h` 没有任何改动（git diff 可证）。

出现串口乱码时，先查 **HSE 实际频率 / PLL 配置 / UART 复用引脚 / 共地**，不要先改代码；本项目 C 板的乱码根因就是 HSE 配错（第 4 节）。

## 4. 跨系列移植中容易踩的坑

1. **HSE 频率必须按板子实际晶振配置**：C8T6 = 8 MHz，C 板 = 12 MHz。C 板沿用 8 MHz 时 SYSCLK 变 252 MHz、UART 实际波特率 ≈ 172800，115200 终端看到乱码；`huart.Init.BaudRate` 仍显示 115200，光看结构体发现不了。
2. **APB 定时器时钟**：APB 分频系数不为 1 时，定时器时钟 = 2 × PCLK。C8T6：APB1 36 MHz → TIM 72 MHz（PSC=71/ARR=999 → 1 ms）；C 板：APB1 42 MHz → TIM 84 MHz（PSC=83/ARR=999 → 1 ms）。
3. **外设名 ≠ 丝印名**：C 板丝印 UART1 = MCU **USART6**、UART2 = **USART1**；CAN1 = PD0/PD1、CAN2 = PB5/PB6；I2C2 = PF0/PF1；SPI2 = PB12–PB15。
4. **中断向量名不同**：F4 是 TIM6_DAC_IRQn（TIM6）、I2C2_EV/ER_IRQn、SPI2_IRQn、CAN1_RX0/CAN2_RX0_IRQn、DMA2_Streamx_IRQn；F1 定时器/串口的 IRQn 与向量名不同。CubeMX 生成的向量名以启动文件为准。
5. **DMA 资源不同**：F4 的 DMA 按 stream + channel 组织；C 板 USART1（UART2）用 DMA2 Stream2（RX）/ Stream7（TX）Channel4；F1 的 DMA 按 channel 组织，STM32F103 的 USART1 映射要查对应参考手册。
6. **HAL 头文件/驱动包不同**：F1 用 `stm32f1xx_hal_*.c`，F4 用 `stm32f4xx_hal_*.c`；`HAL_SPI`、`HAL_I2C`、`HAL_CAN` 对应模块要在 `stm32f4xx_hal_conf.h` 打开并加入工程。
7. **回调函数是全局 weak 符号**：同一 MCU 上多个驱动不要都实现同一个 `HAL_*Callback` 并互相覆盖；当前驱动按句柄分派，`HAL_TIM_PeriodElapsedCallback` 只服务自己的定时器。
8. **HAL 回调的错误语义**：UART 错误回调可能在一侧出错时把另一侧也置为 READY（本项目已修成只通知 HAL 已结束的方向）；换 HAL 版本时要重新验证。
9. **CubeMX 重新生成**：`Core/` 的生成文件靠 USER CODE 标记保留手写内容；但 Keil 里手工加的 Framework 文件/include path 可能被覆盖，且 `cboard.ioc` 目前没有同步 USART1 的 DMA（手写在 `usart.c`）。**不要直接重新生成**；先补齐 ioc 并核对差异。
10. **Flash/RAM 限制**：C 板工程在 MDK-Lite 32 KB 限制下使用 `-Oz` + MicroLIB；D-038 后镜像 29,224 B，D-039 后 29,292 B，剩余约 3,476 B。新板若 Flash 更大，可换更合适的优化等级；若同样受限，必须做体积取舍（当前 SPI DMA 仍未实现）。
11. **I-Cache / DMA 一致性**：F7/H7 等带 cache 的系列如果后续移植，DMA 缓冲区需要按 cache 行处理（本项目 F1/F4 无此问题）。
12. **日志不可 ISR 重入**：移植后如果要在中断里打日志，需要先给日志加队列/互斥，或在驱动层只置标志，由主循环打印。

## 5. 已经完成的移植与证据

### 5.1 C8T6（STM32F103C8T6）最小移植

- 工程：`project/c8t6`（CubeMX + Keil），HSE 8 MHz → SYSCLK 72 MHz，APB1 36 MHz / APB2 72 MHz；
- 外设：USART1（PA9 TX / PA10 RX，115200 8N1）、TIM4（PSC=71、ARR=999，1 ms tick，NVIC 使能）、SWD；
- 驱动：`bsp_tick_f1.c`（TIM4）、`bsp_uart_f1.c`（`BSP_UART_1 → huart1`，阻塞）；
- `BSP/Interface/*.h` 未改；`Applications/` 不参与该工程（main 里最小启动 + 每秒 tick）；
- 构建：Keil ARMCLANG V6.24 **0 Error / 0 Warning**（Code=12868，RO=868，RW=16，ZI=1928）；
- 上板（COM17，115200 8N1）：`[I][BOOT] boot v2`，之后每秒 `[I][TICK] tick`；
- 验收：2026-12-18 上板通过；2026-12-19 口述验收（C8T6 8 MHz→72 MHz 时钟链、APB1 36 MHz、TIM4 1 ms、`BSP_UART_1→huart1`、F1/F4 驱动差异）。

### 5.2 大疆 C 板（STM32F407IGH6）完整移植

- 工程：`project/cboard`（CubeMX + Keil），HSE 12 MHz → SYSCLK 168 MHz，APB1 42 MHz / APB2 84 MHz；
- 外设：USART6（UART1）、USART1 + DMA（UART2）、TIM6、CAN1/CAN2、I2C2、SPI2、NVIC、DMA2 Stream2/7；
- 驱动：`BSP/Driver/stm32f4xx/` 下 tick / uart / can / i2c / spi 五个文件，全部实现接口；
- 应用：`Applications/app_main.c` 的 `app_init/app_loop`、表驱动任务；OLED / GM6020 / UART2 DMA / SPI 演示；
- 构建：Keil ARMCLANG V6.24 **0 Error / 0 Warning**（Code=27728，RO=1436，RW=128，ZI=3168；镜像 29,292 B，`-Oz` + MicroLIB）；
- 上板验收记录：UART1 boot/tick（2026-12-19 13:20）、CAN1 + GM6020（2026-12-19 20:47 起）、I2C OLED（2026-12-20 14:21）、UART2 IT/DMA（2026-12-20 15:14）、Applications 主循环（2026-12-20 15:28）、SPI2 回环（2026-12-20 通过）；详见 [testing.md](testing.md)；
- SPI：编译通过，回环演示（阻塞 / 中断）上板测试通过；纯跳线回环，无需外接 SPI 从机（U17 pin5–pin7）。

### 5.3 一页总结

> 换板只动了两处：`BSP/Driver/<mcu>/` 的驱动实现和 `project/<board>/` 的 CubeMX/Keil 配置。
> 应用层、模块层、接口头文件、PC 单测在两块板之间保持不变——这就是考核要求的“跨型号最小移植”。

## 6. 完整移植（在该板上补齐 CAN/I2C/SPI）的建议顺序

1. 先把 tick + UART 最小移植跑通并上板（第 3 节）。
2. 再逐条总线补驱动，每条按以下模板：
   - 在 `BSP/Interface/` 已有接口（不改）；
   - 在 `BSP/Driver/<mcu>/` 实现 `handle_of`、init/deinit、至少两种方式（阻塞 + IT 或 DMA）、HAL 错误映射；init / deinit 路径中 HAL 的 Stop / DeInit / Deactivate 返回值都要检查，失败返回错误且不要提前清除状态；
   - 在 CubeMX 配置引脚/时钟/NVIC/DMA，并在 `project/<board>/` 中把新源文件加入 Keil；
   - 应用层先做一个最小演示（回环 / 读寄存器 / 扫描），上板通过后再封装到 Modules。
3. 补模块时保持：
   - 纯协议/纯算法与总线分离（如 `mod_gm6020_proto.c` 只依赖 `bsp_err.h` 的错误码类型，不依赖总线 / HAL）；
   - 数据校验失败统一返回 `BSP_ERR_CHECK`；带 CRC 的协议用 `bsp_check_crc16()`，无 CRC 的设备做帧结构 / 范围校验；
   - 中断回调没有返回值时，把拒绝帧 / 校验失败计入可查询的计数器，并在应用层打印；
   - 一个端口同一时刻归属一个模块（CAN 每口一个 RX 回调）；
   - 中断里只做短工作，主循环做打印/状态机。
4. 最后补文档与测试：在 [testing.md](testing.md) 添加新板构建/上板记录，更新本文件的板级表格。
