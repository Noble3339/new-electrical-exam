# RM 2027 电控考核 · 任务 01 Frameworks（重写版）

> 开始：2026-12-18 ｜ 状态：任务 01 框架完成（UART / CAN / I2C / SPI + Modules + Applications），开发文档与 AI 使用记录已整理；2026-12-20 按评审反馈补齐错误码与数据校验（D-038）
> 目标：暂时只打任务 01（Frameworks）；任务 02 不启动。
> 提交（修订版 2026-12-20）：GitHub 仓库（完整 commit 记录）+ `docs/` 开发文档（架构图 / 目录说明 / 接口说明 / 移植步骤）+ `ai-sessions/` AI 使用过程概述；在考核仓库 Issue 模板中提交（**无视频要求**）。

## 目标板

- **STM32F103C8T6**：最小移植证明板（USART1 + TIM4 1 ms，最小链路）。
- **RoboMaster 开发板 C 型（STM32F407IGH6）**：主开发板，完整外设与模块/应用层。
- 两块板是 **F1 → F4 跨系列**，不是同系列换型号；移植按跨系列处理。

## 推进顺序（2026-12-18 定）

1. C8T6：时钟 → 1ms tick → UART 日志 → 统一错误码（最小链路）；
2. C 板最小移植：UART + 一个定时器（验证考核要求 5）；
3. 再补全 CAN、I2C、SPI、测试、文档；FreeRTOS 按修订版不再是任务 01 硬性要求。

另开一条 **大疆 C 板学习支线**（见 `rm-2027\学习笔记\02-大疆C板学习.md`）。

## 当前进度（更新至 2026-12-20）

- C8T6 CubeMX 工程：`project/c8t6`（HSE 8MHz → 72MHz；USART1 PA9/PA10 115200；TIM4 1ms）
- `bsp_err` / `bsp_check` / `bsp_log` / `mod_gm6020_proto` / `mod_gm6020` / `mod_oled` 有 PC 端单测，**7 个套件、120 项断言全过**；F1 最小链路已上板（COM17：`[I][BOOT] boot v2` + 每秒 `[I][TICK] tick`）
- 大疆 C 板最小移植：`project/cboard`（STM32F407IGH6；HSE **12 MHz** → 168 MHz，USART6=丝印 UART1 日志，TIM6 1 ms）；2026-12-19 13:20 上板验收
- **CAN + GM6020**：C 板 CAN1（PD0/PD1，1 Mbps）+ 中断接收；GM6020 封装为 `Modules/mod_gm6020.*` + 纯协议 `mod_gm6020_proto.*`；
  反馈 0x205..0x20B（1 kHz）；1 V / 300 ms ×3 小电压测试上板通过，测试默认关闭（`MOTOR_TEST_ENABLE=0`）
- **I2C + OLED**：用户 I2C = I2C2（PF0=SDA / PF1=SCL，U17 pin6/8/4/2）；`bsp_i2c`（阻塞 + 中断 + 扫描）+ 0.96 寸 SSD1306 OLED 模块；2026-12-20 14:21 上板通过
- **UART**：UART1/USART6 日志阻塞；UART2/USART1 支持中断与 DMA；UART2 DMA 回显 2026-12-20 15:14 上板通过 → 阻塞 / 中断 / DMA 三种方式齐全
- **Applications**：`Applications/app_main.c/h`；`main.c` 只留 CubeMX 初始化 + `app_init()` / `app_loop()`；表驱动裸机任务（tick 1 s、GM6020 200 ms、OLED 1 s、UART2 统计 1 s、SPI 1 s、小电压测试默认关闭）；2026-12-20 15:28 上板通过
- **SPI**：C 板用户 SPI = SPI2（PB12=CS、PB13=SCK、PB14=MISO、PB15=MOSI）；`bsp_spi` 支持**阻塞 + 中断**；`Applications` 有 8 字节数据 + 2 字节 CRC16 回环演示（短接 U17 pin5–pin7）；旧 8 字节回环测试已通过，新 CRC 帧待上板复核
- **代码自检**：分层 / 并发 / 资源 / 双板构建 / host 单测全审；报告在 [`docs/code-review-2026-12-20.md`](docs/code-review-2026-12-20.md)
- **文档与 AI 使用记录**：`docs/` 已补齐架构图 / 目录 / 接口 / 移植 / 测试 / 硬件 / ADR；`ai-sessions/` 移到仓库根目录（按阶段的过程概述）
- **错误码与数据校验（D-038）**：新增 `BSP_ERR_CHECK` 与 `bsp_check` CRC-16/CCITT-FALSE；GM6020 反馈做帧型 / DLC / 角度 / 保留字节校验并计数；应用层检查日志 / OLED / UART2 / SPI 返回值，反初始化返回值全部检查
- **复测修复（D-039）**：兼容旧 MSVCRT / MinGW 在截断时 `vsnprintf` 返回 -1；修复 GM6020 seqlock 首次读到奇数序号时使用未初始化 `s2` 的问题
- 构建（最终）：C 板 Keil 0 Error / 0 Warning（Code=27728，RO=1436，RW=128，ZI=3168；镜像 29,292 B，`-Oz` + MicroLIB）；C8T6 0/0（Code=12868）→ 见 [`docs/testing.md`](docs/testing.md)

## 六层架构

```
Applications  →  Modules  →  BSP-Interface  →  BSP-Driver  →  Port  →  HAL/LL/CMSIS
```

依赖只许向下。换芯片时只改 Driver / Port，接口及以上不动。Port 当前由 Driver 内的 `handle_of()` 与 CubeMX MSP 承担（尚未独立成目录）。

> 架构图（SVG）：[`docs/architecture.svg`](docs/architecture.svg)；说明：[`docs/architecture.md`](docs/architecture.md)。

## 目录结构

```text
Applications/   业务：初始化顺序、裸机任务表、演示
Modules/        设备模块：GM6020（含纯协议）、OLED
BSP/Interface/  硬件无关接口（bsp_*）
BSP/Driver/     stm32f1xx / stm32f4xx 驱动
project/        CubeMX 工程（c8t6 / cboard）
Tests/host/     PC 端单测（build.ps1 + 7 个测试）
docs/           开发文档（架构 / 接口 / 移植 / 测试 / 硬件 / ADR / 自检 / 提交检查）
ai-sessions/    AI 使用过程概述（按阶段，Markdown）
```

## 文档

- [`docs/README.md`](docs/README.md)：文档索引 + 修订版考核要求对照
- [`docs/architecture.md`](docs/architecture.md)：架构、目录、启动/并发/错误、关键参数
- [`docs/interfaces.md`](docs/interfaces.md)：BSP / Modules / Applications 接口与方式适用场景
- [`docs/porting.md`](docs/porting.md)：移植步骤、跨系列坑点、C8T6 / C 板证据
- [`docs/testing.md`](docs/testing.md)：测试数据、上板验收、问题记录
- [`docs/hardware.md`](docs/hardware.md)：引脚/接线/测试安全
- [`docs/decisions.md`](docs/decisions.md)：架构与推进决策（ADR）
- [`docs/submission.md`](docs/submission.md)：提交检查表与 Issue 草稿
- [`ai-sessions/README.md`](ai-sessions/README.md)：AI 使用过程概述（解决/学习了什么、产出与验证）

## 验证

- PC 端单测：在 `Tests\host` 下运行
  `powershell -ExecutionPolicy Bypass -File .\build.ps1`
  （编译选项 `-std=c99 -Wall -Wextra -Werror -pedantic`）
- Keil：C 板 `project/cboard/MDK-ARM/cboard.uvprojx`；C8T6 `project/c8t6/MDK-ARM/c8t6.uvprojx`
- 上板日志与验收数据：[`docs/testing.md`](docs/testing.md)

## 已知限制

- SPI DMA 未实现（本轮不扩展；C 板改用 MicroLIB 后镜像 29,292 B，约 3,476 B 余量，后续可按需补）；
- 本轮改动未重新上板：MicroLIB 日志、SPI 10 字节 CRC 帧、GM6020 结构校验需开发者上板复核；
- `cboard.ioc` 中 USART1 DMA 未同步（手写在 `usart.c`），不要直接 CubeMX 重新生成；
- F1 只做最小移植（UART + tick），CAN/I2C/SPI 仅 F4 实现；
- 无自动化 HIL；日志不可 ISR 重入、UART1 日志阻塞。
- 详见 [`docs/architecture.md`](docs/architecture.md) 第 9 节与 [`docs/testing.md`](docs/testing.md) 第 7 节。

## 参考

- 旧框架 `..\rm-framework-2027`：**只作参考（思路与坑），不作为提交版，不整段搬代码。**
- 旧框架的 CAN 环回记录：`..\学习笔记\01-CAN环回自检记录.md`
- 大疆 C 板学习笔记：`..\学习笔记\02-大疆C板学习.md`
