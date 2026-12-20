# RM 2027 电控考核 · 任务 01 Frameworks（重写版）

> 开始：2026-12-18 ｜ 状态：裸机框架完成（UART / I2C / CAN / SPI + Applications）
> 目标：只打任务 01（Frameworks），打到优秀。
> 提交（修订版 2026-12-20）：GitHub 仓库（完整 commit 记录）+ `docs/` 开发文档（架构图 / 目录说明 /
> 接口说明 / 移植步骤）+ `ai-sessions/` 对话记录；在考核仓库 Issue 模板中提交（**无视频要求**）。

## 目标板

- **STM32F103C8T6**：主线第一块板，先跑通最小链路。
- **RoboMaster 开发板 C 型（STM32F407IGH6）**：第二块板，做考核要求 5 的“另一块不同型号 STM32”最小移植；以后调靶车也要用它。
- 两块板是 **F1 → F4 跨系列**，不是同系列换型号，移植工作量要按跨系列算。

## 推进顺序（2026-12-18 定）

1. C8T6：时钟 → 1ms tick → UART 日志 → 统一错误码（最小链路）；
2. 立刻做 C 板最小移植：UART + 一个定时器（验证考核要求 5）；
3. 再补全 CAN、I2C、SPI、测试、文档；FreeRTOS 按修订版不再是任务 01 硬性要求。

另开一条 **大疆 C 板学习支线**（见 `rm-2027\学习笔记\02-大疆C板学习.md`），并行熟悉板子与为调靶车做准备。

## 当前进度（更新至 2026-12-20）

- C8T6 CubeMX 工程：`project/c8t6`（HSE 8MHz → 72MHz；USART1 PA9/PA10 115200；TIM4 1ms + NVIC）
- `bsp_err`、`bsp_log` 已用 PC 单测；`bsp_tick` / `bsp_uart` / `bsp_log` 的 F1 接入工程，Keil 编译 **0 Error / 0 Warning**
- bring-up 代码：`main.c` USER CODE 用 `bsp_log_write` 输出 `[I][BOOT] boot v2`，主循环约每 1 秒输出 `[I][TICK] tick`
- 已实测（COM17，115200 8N1）：RST 后输出 `[I][BOOT] boot v2`，之后每秒一行 `[I][TICK] tick`
- 大疆 C 板最小移植工程：`project/cboard`（STM32F407IGH6；HSE 12 MHz → 168 MHz，PLLM=12；USART6 壳丝印 UART1
  3-pin PG14/PG9，115200；TIM6 1 ms，PSC=83/ARR=999）
- F4 驱动：`bsp_tick_f4.c` / `bsp_uart_f4.c`，接口不变（`BSP_UART_1` → `huart6`）；
  bring-up 已上板验证：`[I][BOOT] boot v2 cboard` + 每秒 `[I][TICK] tick`；Keil **0 Error / 0 Warning**
- **2026-12-19 更新**：UART1 的 1.25 mm 线已接上，`USART6_TX` 已从 PC6 改回 **PG14**（D-012）；
  当前为 UART1 标准配置，串口已确认正常（D-014）
- **2026-12-19 修正**：C 板 HSE 是 **12 MHz**（PLLM=12），不是 8 MHz；旧配置实际 252 MHz、UART 1.5 倍乱码（D-013）
- C 板 C2/C3 口述验收通过（2026-12-19）：时钟链、APB1/TIM6、PSC/ARR、`BSP_UART_1→huart6`、F1/F4 驱动差异
- **2026-12-19 方向调整**：按学长建议，FreeRTOS 暂缓；main 回到裸机版（`7c63067`）；
  RTOS F1/F2 实验保留在分支 `experiment/freertos-f1-f2`。先完成裸机框架（CAN / I2C / UART 等）
- **2026-12-19 CAN 收口**：CAN1 + GM6020 链路已通（原因是接线）；临时诊断清掉；GM6020 进
  `Modules/mod_gm6020.*`（纯协议 + 总线封装，PC 单测过）；`main.c` 小电压测试
  （先收到 1 号反馈，再 1 s 零电压 → 1000 ×300 ms ×3，10 ms 一帧）**上板通过**（第 1–3 次脉冲 + done
  正常）；测试已默认关闭（`MOTOR_TEST_ENABLE 0`，改 1 可重跑）（D-027）
- **2026-12-20 I2C**：BSP I2C（阻塞 + 中断 + 扫描）+ OLED（SSD1306 128×64）演示已加入；
  C 板用户 I2C = I2C2（PF0 = SDA / PF1 = SCL；8-pin U17 pin6 / 8 / 4 / 2）；Keil 0/0；
  **0.96 寸 OLED 上板通过（2026-12-20）**（D-029）
- **2026-12-20 UART**：UART BSP 加 `BSP_UART_2`（C 板 UART2 = USART1，PA9/PB7）、阻塞收 + 中断收发；
  main 做 UART2 回显；按学长要求追加 **DMA 收发**，UART2 演示改为全 DMA；Keil 加 `-Os` 压到
  32 KB 限制内；**UART2 DMA 上板通过（2026-12-20）**（D-030 / D-031）
- **2026-12-20 Applications**：新增 `Applications/app_main.c/h`；`main.c` 只留 CubeMX 初始化 +
  `app_init()` / `app_loop()`；表驱动裸机调度（tick 1 s、GM6020 反馈 200 ms、OLED 1 s、UART2 统计 1 s、
  6020 小电压测试可选 10 ms）；**Applications 主循环上板通过（2026-12-20）**（D-032）
- **2026-12-20 代码自检**：分层 / 并发 / 资源 / 双板构建 / host 单测全审；修复 UART 错误回调、
  调度器逐任务采样、日志 level 校验；C 板镜像 29932 B、C8T6 12.8 KB，双板 Keil 0/0（D-033）
- **2026-12-20 修订版考核题**：任务 01 新增 **SPI**；工程要求 4 项（**FreeRTOS 不再要求**）；
  提交改为 **GitHub Issue**（`docs/` + `ai-sessions/`，**无视频 / 无邮箱**）；任务 02 改为 BMI088；SPI 待做（D-034）。
- **2026-12-20 SPI**：新增 `bsp_spi`（C 板用户 SPI2：PB12=CS、PB13=SCK、PB14=MISO、PB15=MOSI），
  支持**阻塞 + 中断**；`Applications` 加 8 字节回环演示（短接 PB14–PB15）；由于 MDK-Lite 32 KB 限制，
  SPI DMA 暂不实现；镜像 32560 B（`-Oz`），C 板 Keil 0/0（D-035）
- **下一步（修订版）**：上板验收 SPI → `Docs/` 改 `docs/`、Session 放 `ai-sessions/`
  → 架构图 / 目录说明 / 接口说明 / 移植步骤 / 测试报告 → 推 GitHub 并按考核仓库 Issue 模板提交

## 六层架构（2026-12-18 定）

```
Applications  →  Modules  →  BSP-Interface  →  BSP-Driver  →  Port  →  HAL/LL/CMSIS
```

依赖只许向下。换芯片时希望只改 Driver / Port，接口以上不动。

> 本仓库中 Port 适配由 `BSP/Driver/stm32f4xx|stm32f1xx/` 内的逻辑口→句柄映射（`handle_of`）与
> CubeMX MSP 的引脚 / 时钟配置承担；换板时改这些映射，接口及以上不动。

## 目录结构

```
Applications/   业务：初始化顺序、裸机任务表
Modules/        设备模块：GM6020、OLED
BSP/Interface/  硬件无关接口（无 HAL）
BSP/Driver/     stm32f1xx / stm32f4xx 驱动
project/        CubeMX 工程（c8t6 / cboard）
Tests/host/     PC 端单测
Docs/           决策记录、代码自检、AI Session 记录
```

## 文档

- [Docs/decisions.md](Docs/decisions.md)：架构与推进决策记录（ADR）
- [Docs/code-review-2026-12-20.md](Docs/code-review-2026-12-20.md)：代码自检报告（通过项 / 修复 / 遗留）
- `Docs/ai-sessions/`：与 AI Agent 的会话记录（考核提交物之一）

## 验证

- PC 端单测：在 `Tests\host` 下运行
  `powershell -ExecutionPolicy Bypass -File .\build.ps1`
  （编译选项 `-std=c99 -Wall -Wextra -Werror -pedantic`）

## 参考

- 旧框架 `..\rm-framework-2027`：**只作参考（思路与坑），不作为提交版，不整段搬代码。**
- 旧框架的 CAN 环回记录：`..\学习笔记\01-CAN环回自检记录.md`
