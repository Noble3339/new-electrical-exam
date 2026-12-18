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

## 待定（按顺序）

- 目录名、文件前缀、命名规范。
- 测试计划与各阶段验收。
