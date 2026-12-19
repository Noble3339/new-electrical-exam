# 架构与推进决策记录（ADR）

> 决定人：开发者 ｜ 记录：AI 助手
> 原则：架构、接口、验收由开发者决定；AI 提供思路、选项、检验办法，并负责实现。

## D-001 分层：六层（2026-12-18，开发者定）

自顶向下：

1. Applications（业务层：初始化顺序、任务划分）
2. Modules（设备/模块层）
3. BSP-Interface（硬件无关接口，合约）
4. BSP-Driver（驱动实现，唯一允许出现 HAL 的地方）
5. Port（型号适配：引脚、时钟、定时器差异）
6. HAL / LL / CMSIS

- 依赖只许向下；下层不反向调用上层。
- 理由：考核要求 5 的跨型号移植；换芯片只动 Driver / Port，接口及以上不动。
- 验证方法：Interface 目录零 HAL 依赖（可用脚本扫描）；移植时只改 Driver / Port。

## D-002 双板与推进顺序（2026-12-18，开发者定）

- 当前两块板：**C8T6** + **大疆 C 板（STM32F407IGH6）**。
- 顺序（选 A）：
  1. 先在 C8T6 跑通最小链路：时钟 → 1ms tick → UART 日志 → 统一错误码；
  2. 立刻做 C 板最小移植：UART + 一个定时器（验证考核要求 5）；
  3. 再补全 CAN / I2C / FreeRTOS / 测试 / 文档 / 视频。
- 考核要求 5 是跨系列 F1 → F4 移植；同时意味着需要两套 Driver / Port。
- 另开一条“大疆 C 板学习”支线（不打断主线）：
  `rm-2027\学习笔记\02-大疆C板学习.md`。

## D-003 仓库与参考（2026-12-18，开发者定）

- 提交版框架**从零重写**，不用旧 `rm-framework-2027` 改出来的版本。
- 新目录：`rm-framework-2027-v2`；**本地 git 从第一天开始**；
  远端最后推 **Gitee 或 GitHub**（考核原文两者均可），不拖开发。
- 旧框架只作参考（思路与坑），不整段搬进新仓库。
- 提交四件套：Git 仓库（完整 commit）+ 开发文档 + 演示视频 + AI Session 记录。

## D-004 错误返回风格（2026-12-18，开发者选 A1）

- 所有 API 统一返回枚举 `bsp_err_e`（`BSP_OK = 0`，错误为负）。
- 初版错误码：`PARAM / STATE / TIMEOUT / BUSY / IO`。
- 提供 `const char *bsp_err_str(bsp_err_e err)`，永不返回 NULL；未知值返回 `"UNKNOWN"`。
- 验证：`Tests\host\test_bsp_err.c`，PC gcc 编译并运行，全通过。

## D-005 UART 第一版范围（2026-12-18，开发者选 B1）

- 第一版只做 **阻塞发送 + 超时**（`init` / `send` / `deinit`）。
- 中断 / DMA 之后再加，只追加 `_it` / `_dma` 函数，**不改已有接口签名**。

## D-006 时基接口（2026-12-18，开发者同意）

- `bsp_tick.h` 只暴露两个函数：
  `bsp_err_e bsp_tick_init(void);`、`uint32_t bsp_tick_ms(void);`
- 不暴露 `bsp_tick_inc()`（定时器中断内部实现细节）；暂不做微秒接口和 `bsp_tick_is_due()`。
- 时间比较用 `(now - start) >= ms`，`uint32_t` 自然回绕（约 49.7 天）。
- 实现放 BSP/Driver（C8T6 与 C 板各一套），接口不变。

## D-007 UART 接口（2026-12-18，开发者选 U1 + 枚举端口）

- 第一版：阻塞发送 + 超时（B1）。
- 端口参数类型：`bsp_uart_port_e` 枚举（`BSP_UART_1 = 0`，`BSP_UART_MAX`）。
- 配置结构体 `bsp_uart_cfg_t`（当前只有 `baudrate`），后续可加字段不改签名。
- 函数：
  `bsp_uart_init(bsp_uart_port_e, const bsp_uart_cfg_t *)`
  `bsp_uart_send(bsp_uart_port_e, const uint8_t *, uint16_t, uint32_t)`
  `bsp_uart_deinit(bsp_uart_port_e)`
- 运行时仍须做参数范围检查（C 的 enum 不拦越界值）。

## D-008 C8T6 最小工程（2026-12-18）

- CubeMX 工程：`project/c8t6`；MCU STM32F103C8Tx；HSE 8MHz → PLL×9 → 72MHz；
  APB1 36MHz、APB2 72MHz；SWD；USART1 PA9/PA10 115200；TIM4 PSC=71 / ARR=999、TIM4 NVIC 使能。
- `bsp_tick_f1.c`：`bsp_tick_init` 启动 TIM4 中断；`HAL_TIM_PeriodElapsedCallback` 只服务 TIM4，累加 `s_tick_ms`。
- `bsp_uart_f1.c`：`BSP_UART_1` → `huart1`，阻塞发送 + 超时；参数/状态检查按接口约定。
- Bring-up：`main.c` USER CODE 2 调 `bsp_uart_init` / `bsp_tick_init` 并发送 `boot v2`；主循环约每 1 秒发送 `tick`。
- 编译：Keil ARMCLANG V6.24 → **0 Error(s), 0 Warning(s)**。
- 仓库整理：裁剪 CMSIS 未用模块（Lib / DSP / NN / RTOS / Core 等）并只保留 F103xB 设备头，减小体积；
  CubeMX 重新生成可能把它们带回来。

## D-009 日志接口：L2 可替换 sink（2026-12-18，开发者选 L2）

- `bsp_log.h`：级别枚举 `BSP_LOG_ERROR/WARN/INFO/DEBUG/NONE`；
  `typedef bsp_err_e (*bsp_log_sink_t)(const char *data, uint16_t len);`
  `bsp_log_init(sink, level)`、`bsp_log_set_level(level)`、`bsp_log_write(level, tag, fmt, ...)`。
- 输出格式：`[E|W|I|D][TAG] 内容\r\n`；显式 `tag` 参数；第一版无时间戳；128 字节静态缓冲，超长截断且保持 NUL 结尾。
- 错误约定：NULL sink / 非法级别 / 空 tag / 空 fmt → `BSP_ERR_PARAM`；未 init 就写 → `BSP_ERR_STATE`；
  被过滤的消息返回 `BSP_OK`、不输出；sink 的错误原样返回；`NONE` 关闭全部输出。
- 选择理由：日志不依赖具体传输；主机测试用捕获 sink，板上用 UART sink；将来可换 SWO/DMA。
- 验证：`Tests\host\test_bsp_log.c`，gcc `-Wall -Wextra -Werror -pedantic` 全通过（0 error / 0 warning）。
- C8T6 bring-up 已改用日志：`log_sink_uart`（Applications/main.c）调用 `bsp_uart_send`；
  Keil 编译 0 Error / 0 Warning（Code 约 12.7KB）。

## D-010 大疆 C 板最小移植（2026-12-18，开发者定；时钟参数 2026-12-19 更正，见 D-013）

- 工程：`project/cboard`，CubeMX 无头生成；MCU **STM32F407IGH6**，F4 固件包 V1.28.3，
  工具链 MDK-ARM V5.32（Keil ARMCLANG V6.24），C99。
- 时钟：HSE 12 MHz → PLLM=12 / PLLN=336 / PLLP=2 → SYSCLK 168 MHz；AHB /1 = 168 MHz，
  APB1 /4 = 42 MHz，APB2 /2 = 84 MHz；Flash latency 5。
  - 注意：APB1 分频 ≠ 1 时，APB1 定时器时钟 = 2 × PCLK1 = 84 MHz；APB2 定时器时钟 = 168 MHz。
- UART：**USART6**（壳丝印 **UART1**，3-pin：GND/TXD/RXD；PG14=TX、PG9=RX），115200 8N1；
  `BSP_UART_1` → `huart6`。接口不变（D-005 / D-007）；换板只改 Driver / Port 映射。
- 定时器：**TIM6** 1 ms；PSC=83、ARR=999（84 MHz / (83+1) / (999+1) = 1 kHz）；TIM6_DAC_IRQn 使能。
  接口不变（D-006）；`HAL_TIM_PeriodElapsedCallback` 只累加 TIM6 的 `s_tick_ms`。
- 驱动：`BSP/Driver/stm32f4xx/bsp_tick_f4.c`、`BSP/Driver/stm32f4xx/bsp_uart_f4.c`；
  Keil 工程加入 `Framework/BSP` 组与 `BSP/Interface`、`BSP/Driver/stm32f4xx` 两个 include 路径。
- bring-up：`main.c` 调 `bsp_uart_init` / `bsp_tick_init` / `bsp_log_init`，输出 `[I][BOOT] boot v2 cboard`；
  主循环每约 1 s 输出 `[I][TICK] tick`。
- 编译：Keil ARMCLANG V6.24 → **0 Error(s), 0 Warning(s)**
  （Code=12950，RO-data=1002，RW-data=16，ZI-data=1928）。
- Drivers 已按 C8T6 的方式裁剪（只留 F4 HAL + CMSIS/Include + F407 设备头）；CubeMX 重新生成后会带回来，需再检查。
- 上板验收（待开发者）：C 板 24 V 供电；USB-TTL 3.3 V；接壳丝印 UART1（3-pin，GND/TXD/RXD）；
  板 TX→适配器 RX、板 RX→适配器 TX、GND 共地；115200 8N1；上电后应见 `boot v2 cboard`，之后每秒一行 `tick`。

## D-011 C 板串口临时方案：DAPLink 虚拟串口 + PC6（2026-12-18，bring-up 临时；2026-12-19 已结束，见 D-012）

- 背景：C 板外壳丝印 UART1 的 3-pin 是 1.25 mm 座子，暂时无法接 USB-TTL / DAPLink 虚拟串口。
  **DAPLink 的虚拟串口是 USB↔UART 桥，不是 SWD**；仍需把 VCP 的 RXD/TXD/GND 接到 C 板 UART。
- 可配置 I/O（PF0/PF1/PB12–PB15）没有 USART TX/RX 复用（PB12/13/14 只有 USART3_CK/CTS/RTS），
  不能配置成硬件 UART。
- 临时做法：**USART6_TX 由 PG14 改到 PC6（AF8）**，PC6 = PWM 24-pin 座子 **Pin-C5**（TIM8_CH1）；
  USART6_RX 仍为 PG9。接口 / 驱动 / 日志代码不变。
- 接线（只看日志）：DAPLink VCP **RXD ← Pin-C5**，**GND ↔ Pin-A1**；VCP 的 TXD 暂不接；
  B 行是 5V，不能接；115200 8N1。VCP 逻辑电平按 3.3V 用。
- 编译：Keil ARMCLANG V6.24 → **0 Error(s), 0 Warning(s)**（Code=13026）。
- 待 UART1 的 1.25 mm 线到位后把 TX 改回 PG14；PC6 同时是 TIM8_CH1，bring-up 期间不要使用该 PWM 通道。

## D-012 恢复 UART1 标准引脚（2026-12-19，开发者）

- UART1 的 1.25 mm 3-pin 线已接上 → 结束 D-011 的 PC6 临时方案。
- `USART6_TX` 从 PC6 改回 **PG14**；`USART6_RX` 仍为 PG9；`BSP_UART_1` → `huart6` 不变。
- 接线：外壳丝印 UART1（1=GND、2=TXD、3=RXD）接 DAPLink VCP / USB-TTL：
  板 TXD↔适配器 RXD、板 RXD↔适配器 TXD、GND 共地；115200 8N1；3.3V；不接 VCC。
- 编译：Keil ARMCLANG V6.24 → **0 Error(s), 0 Warning(s)**（Code=12950）。
- 待开发者：重烧 + 按 RST，确认 `[I][BOOT] boot v2 cboard` + 每秒 `[I][TICK] tick`。

## D-013 更正 C 板 HSE：12 MHz（2026-12-19）

- 串口乱码根因：C 板实际 HSE 是 **12 MHz**，此前沿用 C8T6 / rmc1 的 8 MHz 配置（`HSE_VALUE=8 MHz`、PLLM=8）。
  - 错误配置下实际 SYSCLK = 12/8 × 336/2 = **252 MHz**（超过 168 MHz 规格），APB2 = 126 MHz；
    USART6 实际波特率 = 115200 × 1.5 ≈ 172800，终端设 115200 看到乱码；TIM6 也快 1.5 倍。
  - `huart6.Init.BaudRate` 仍是 115200、HAL 仍按 8 MHz 算 BRR=0x2D9，所以只看这些值发现不了。
- 修正：`HSE_VALUE=12000000`，`PLLM=12`；PLLN=336、PLLP=2 → SYSCLK 168 MHz；
  APB1 42 MHz（定时器 84 MHz）、APB2 84 MHz（定时器 168 MHz）；Flash latency 5。
  - USART6 实际 115226（误差 0.023%），TIM6 1 ms。
- 同步修正 `D:\deepseek\rmc\rmc1` 的 HSE/PLLM（原同样为 8 MHz / PLLM=8）并重建 0 Error / 0 Warning；
  内部 CAN 环回看不出时钟错误，外发 CAN 波特率会同样偏 1.5 倍。
- 编译：`project/cboard` Keil ARMCLANG V6.24 全量重建 **0 Error / 0 Warning**（Code=12950）。
- 依据：openvela/NuttX 的 C 板 BSP（`STM32_BOARD_XTAL=12000000`、PLLM=12）与 aruw taproot 的 C 板配置（external 12 MHz crystal）。
- 注：PLLQ 当前仍为 4（未用 USB）；以后使用 USB OTG FS 时应改为 7（48 MHz）。
- 待开发者：重烧并看串口，预期 `[I][BOOT] boot v2 cboard` + 每秒 `[I][TICK] tick`。

## D-014 C 板最小移植上板验收通过（2026-12-19，开发者确认）

- 开发者重烧 `1c4027d` 后确认串口正常：`[I][BOOT] boot v2 cboard`，之后每秒 `[I][TICK] tick`。
- 验收项：USART6（壳丝印 UART1，PG14/PG9）115200 8N1；TIM6 1 ms；`BSP_UART_1` → `huart6`；
  接口 / BSP 驱动未改；Keil 0 Error / 0 Warning。
- 下一步：C2/C3 四题口述验收 → 主线下一模块（FreeRTOS / CAN / I2C 等）。

## D-015 C8T6 FreeRTOS F1 最小调度（2026-12-19，开发者选 A）

- 下一模块：先 **FreeRTOS 任务框架**（先 C8T6，再 C 板）；使用**原生 FreeRTOS API**，不用 CMSIS-RTOS 包装。
- 内核：FreeRTOS **V10.3.1**（F1 固件包），放在 `project/c8t6/Middlewares/Third_Party/FreeRTOS`；
  AC6 使用 **GCC/ARM_CM3 port**；`heap_4`（6 KB）；`configTICK_RATE_HZ = 1000`。
- 时基：**FreeRTOS 用 SysTick**；**HAL 1 ms tick 移到 TIM3**（`stm32f1xx_hal_timebase_tim.c`，TIM3 中断直接
  `HAL_IncTick`）；**`bsp_tick` 仍在 TIM4**。
  - `stm32f1xx_it.c` 删除 SVC / PendSV / SysTick 三个定义，由 `port.c` 通过 `FreeRTOSConfig.h` 的宏接管。
  - TIM3 优先级 `TICK_INT_PRIORITY=15`（只调 `HAL_IncTick`）；TIM4 优先级 0（只自增 tick，不调用 FreeRTOS API）。
- 应用层：`Applications/app_tasks.c/.h`；F1 只创建 `heartbeat` 任务（128 words、priority 1、1 s、`vTaskDelayUntil`），
  日志 `[I][TASK] heartbeat`；`main.c` 调 `app_tasks_start()`。
- 验证：Keil ARMCLANG V6.24 全量重建 **0 Error / 0 Warning**（Code=16348，RO-data=876，RW-data=20，ZI-data=8396）；
  map 确认 SVC/PendSV/SysTick 在 `port.o`、`HAL_InitTick` 来自 timebase、TIM3 与 TIM4 分离。
- 待开发者上板：串口应每秒 `[I][TASK] heartbeat`；Watch `uwTick` 与 `s_tick_ms` 应 1 s +1000。
  F2 再加 worker / logger / 队列 / 互斥量。
- 注意：C8T6 工程已手工接入 FreeRTOS / TIM3 时基；CubeMX 重新生成会覆盖，先读本记录。

## D-016 C8T6 FreeRTOS F1 上板验收通过（2026-12-19，开发者确认）

- 开发者确认串口每秒输出 `[I][TASK] heartbeat`，F1 最小调度通过。
- Watch：`uwTick = 0x1580`（HAL/TIM3），`s_tick_ms = 0x157E`（bsp_tick/TIM4，当前 build 地址 0x200002D4）；
  两者都在增长，相差约 2 ms，说明 TIM3 与 TIM4 两路时基都在跑；FreeRTOS SysTick 由 heartbeat 任务本身验证。
- `s_tick_ms` 是静态变量，Keil Watch 按名字会显示 cannot evaluate；用原始地址 `*(unsigned int*)0x200002D4` 读取。
- F1 通过；下一步 F2（worker / logger / 队列 / 互斥量）。

## D-017 C8T6 FreeRTOS F2 三任务骨架（2026-12-19）

- F2 运行结构：
  - `heartbeat`：1 s，栈 128 字，优先级 1；持 `log_mutex` 调 `bsp_log_write`，输出 `[I][TASK] heartbeat`。
  - `worker`：100 ms，栈 128 字，优先级 2；把 `uint32_t` 计数送进长度 8 的 `worker_queue`。
  - `logger`：阻塞在 `worker_queue`，栈 256 字，优先级 3；收到后持 `log_mutex` 输出 `[I][WORK] n=%lu`。
  - `log_mutex`（`xSemaphoreCreateMutex`）保护 `bsp_log` 的静态缓冲，heartbeat/logger 不能同时写日志。
  - 调试全局：`g_wm_heartbeat` / `g_wm_worker` / `g_wm_logger`，各任务用 `uxTaskGetStackHighWaterMark(NULL)` 更新（单位：字）。
- 编译：Keil ARMCLANG V6.24 → **0 Error / 0 Warning**（Code=20132，RO=876，RW=20，ZI=8420）。
- 待开发者上板：应看到每秒 `[I][TASK] heartbeat` + 每 100 ms `[I][WORK] n=0/1/2...`；Watch 三个 `g_wm_*` 应保持正数。
  - 说明：F2 是骨架演示，logger（3）> worker（2）> heartbeat（1）；正式控制任务接入后，control 应高于 logger，logger 可能改成低优先级异步日志。

## 待定（按顺序）

- 目录名、文件前缀、命名规范。
- 测试计划与各阶段验收。
