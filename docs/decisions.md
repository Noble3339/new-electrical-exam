# 架构与推进决策记录（ADR）

> 决定人：开发者 ｜ 记录：AI 助手
> 原则：架构、接口、验收由开发者决定；AI 提供思路、选项、检验办法，并负责实现。
>
> 注：2026-12-20 修订版考核改为 GitHub Issue + `docs/` + `ai-sessions/`，不再要求视频/邮箱提交（见 D-034）；
> 早期记录中的“四件套 / 视频 / 邮箱”属于历史方案，以修订版及之后记录为准。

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

- 开发者重烧 `7934e44` 后确认串口正常：`[I][BOOT] boot v2 cboard`，之后每秒 `[I][TICK] tick`。
- 验收项：USART6（壳丝印 UART1，PG14/PG9）115200 8N1；TIM6 1 ms；`BSP_UART_1` → `huart6`；
  接口 / BSP 驱动未改；Keil 0 Error / 0 Warning。
- 下一步：C2/C3 四题口述验收 → 主线下一模块（FreeRTOS / CAN / I2C 等）。

## D-018 C 板 CAN 第一版（2026-12-19，开发者批准“按建议来”）

- 范围：只做 C 板 CAN1（PD0=RX / PD1=TX，AF9）；APB1 42 MHz；1 Mbps
  （Prescaler 3、BS1=11 TQ、BS2=2 TQ、SJW=1 TQ → 14 TQ = 1 µs，采样点 85.7%）。
  CAN2 / 发送 IT/DMA / C8T6 CAN / 电机协议解析均未做。
- 接口（`BSP/Interface/bsp_can.h`）：端口枚举 `bsp_can_port_e`（`BSP_CAN_1`）；
  `bsp_can_cfg_t` = bitrate + filter_id + filter_mask + mode（NORMAL / LOOPBACK）；
  `bsp_can_frame_t` = id / ide / rtr / dlc / data[8]；
  `bsp_can_rx_cb_t(port, frame)` 在 RX0 中断上下文调用；
  函数 `bsp_can_init` / `bsp_can_register_rx_cb` / `bsp_can_send` / `bsp_can_deinit`。
- 行为约定：第一版只支持 1 Mbps，其它返回 `BSP_ERR_PARAM`；
  滤波只配置标准 11 位 ID（掩码模式，ID / 掩码可全 0 = 全收）；帧支持标准/扩展、数据/远程；
  `bsp_can_send` 等空闲发送邮箱，入队即返回 `BSP_OK`（不代表总线已 ACK）；
  `timeout_ms = 0` 不等待，满邮箱返回 `BSP_ERR_BUSY`；超时 `BSP_ERR_TIMEOUT`；
  未初始化返回 `BSP_ERR_STATE`；再次 `bsp_can_init` 会先 Stop 再按新 cfg 重配（切模式用）。
- 驱动（`BSP/Driver/stm32f4xx/bsp_can_f4.c`）：`BSP_CAN_1 → hcan1`；
  `HAL_CAN_RxFifo0MsgPendingCallback` 取空 FIFO0 后逐帧调用注册回调；HAL 仅出现在 Driver。
- C 板工程：`cboard.ioc` 增加 CAN1 + NVIC CAN1_RX0（优先级 6）；`Core/Src/can.c` / `can.h` 由 CubeMX 生成；
  `stm32f4xx_hal_conf.h` 打开 `HAL_CAN_MODULE_ENABLED`；`stm32f4xx_it.c` 加 `CAN1_RX0_IRQHandler`；
  Keil 工程加入 `can.c`、`stm32f4xx_hal_can.c`、`bsp_can_f4.c`。
- 验收（自检）：上电 `MX_CAN1_Init` → `bsp_can_init(LOOPBACK)` → 发标准帧 ID=0x123、DLC=8、
  数据 0x11..0x88 → RX0 中断回调收回 → 比对 → 串口打 `[I][CAN] loopback ok id=0x123`；
  然后重新 init 为 Normal，打 `[I][CAN] normal ready 1Mbps`。
  Watch：`g_can_stage = 4`、`g_can_selftest = 0`、`g_can_irq_count >= 1`（全局 volatile，Keil 可按名看）。
- 编译：Keil ARMCLANG V6.24 全量重建 **0 Error / 0 Warning**
  （Code=16414，RO=1006，RW=20，ZI=2004）。
- 待开发者：烧录 + 按 RST，确认上述串口日志和 Watch。
- 提醒：CubeMX 重新生成会带回未裁剪的 Drivers，且可能覆盖 uvprojx 中手工加的 BSP 组 / include 路径
  （CAN1 配置在 ioc 里，不会丢）。自检后的 Normal 只收不发；总线上无第二个节点 ACK 时不要外发帧
  （会重传直到 bus-off，ABOM 会自动恢复）。
- 上板验收（2026-12-19，开发者确认）：烧录后串口出现 `[I][CAN] loopback ok id=0x123`；
  C 板 CAN 环回 + RX0 中断接收通过。

## D-019 GM6020 只收反馈验证（2026-12-19，临时）

- 电机：RoboMaster GM6020（额定 24 V，CAN 1 Mbps；拨码 1–3 = ID（1–7），第 4 位 = 120Ω 终端电阻）。
  反馈帧 ID = 0x204 + ID（ID=1 → 0x205），8 字节大端：角度 0..8191、转速 rpm、电流、温度；
  控制帧电压 0x1FF（ID 1–4）/ 0x2FF（ID 5–7），电流 0x1FE / 0x2FE（本阶段不发控制帧）。
  电压给定范围：2023 版官方说明 ±25000，旧版手册 ±30000；首次控制时先给小值、短脉冲。
- 目标：先验证 Normal 模式 + RX0 中断 + GM6020 反馈解析；只收不发。
- 临时代码在 `project/cboard/Core/Src/main.c`：RX 回调捕获 0x204..0x20B 帧；
  主循环每 200 ms 打印 `[I][GM6020] id=0x205 ang=.. spd=.. cur=.. temp=.. n=..`；
  Watch 变量 `g_motor_frames` / `g_motor_last_id`。正式模块放 `Modules` 还是保留在应用层，
  待开发者验收后定。
- 编译：Keil ARMCLANG V6.24 全量重建 **0 Error / 0 Warning**（Code=16726，RO=1062，RW=20，ZI=2020）。
- 待开发者：烧录 + 电机 24 V 上电（ID=1、终端电阻约 60Ω）→ 串口应每 200 ms 出现反馈日志；
  若无：查 24V、CAN1（红 CANH 黑 CANL）、ID 拨码、终端电阻、是否接在 CAN1 而非 CAN2。

## D-020 CAN 接收自检（2026-12-19，开发者要求自检代码）

- 背景：环回通过、GM6020 绿灯 1/s（ID=1）、但 Normal 模式零帧；排查代码路径。
- 自检结论：loopback 与 Normal 的接口 / 滤波 / RX0 中断 / 回调路径相同；唯一差别是 BTR 的
  LBKM / SILM 模式位与外部物理层。`HAL_CAN_Init` 把 `Init.Mode` 写入 BTR；
  `bsp_can_init` 每次设置 `Init.Mode` 后调用 `HAL_CAN_Init`，Normal 应清 LBKM。
- 防御性改动（`BSP/Driver/stm32f4xx/bsp_can_f4.c`）：
  - `HAL_CAN_Init` 后回读 BTR 的 LBKM / SILM：Normal 必须为 0、LOOPBACK 必须置 LBKM，否则返回 `BSP_ERR_IO`；
  - `HAL_CAN_Start` 后回读 MCR 的 INRQ 必须为 0（确认已退出初始化模式）。
- 诊断输出（`main.c`）：Normal 初始化成功后打印 `[I][CAN] check BTR=0x........ MCR=0x........`；
  期望 BTR = 0x001A0002、MCR = 0x00000040。
- 编译：Keil ARMCLANG V6.24 全量重建 **0 Error / 0 Warning**
  （Code=16810，RO=1090，RW=20，ZI=2020）。
- 待开发者：烧录后把 `check BTR/MCR` 那行发我；若 BTR=0x401A0002 则仍是 loopback（另查）；
  若 BTR=0x001A0002 则模式已确认 Normal，问题集中在物理层 / 供电。
- 上板确认（2026-12-19，开发者）：日志为 `check BTR=0x001A0002 MCR=0x00010040`。
  BTR 无 LBKM/SILM、MCR 的 INRQ=0（0x00010000 是 DBF，属正常）→ **模式确认 Normal，代码侧排除**。
  换另一台 GM6020 现象相同（需确认新电机也拨了 ID=1、SW4 ON）→ 电机暂不能作为唯一怀疑对象；
  下一步查 C 板 CAN 收发器供电（5V）、共地、CAN1 接线与终端电阻。

## D-021 C 板 CAN 硬件核对（2026-12-19，据官方原理图）

- 核对 `RoboMaster 开发板C型原理图`：
  - CAN1：U14 **TJA1044GTK/3**；TXD = PD1（CAN1_TX，串 R66 12Ω）、RXD = PD0（CAN1_RX，串 R95 33Ω）；
    VCC = **VCC_5V**、VIO = VCC_3V3、**STB 直接接地**（始终 Normal）；
    CANH/CANL 之间**板上已有 R91 120Ω**，另有 R92/R94 0Ω 串联。
  - CAN2：U15 TJA1044GTK/3 相同，STB 接地，板载 R102 120Ω。
  - MCU PD0 = CAN1_RX、PD1 = CAN1_TX，与本工程 ioc 一致。
- 终端电阻更正：C 板 CAN1 已自带一个 120Ω；电机 SW4 ON 后总线约 60Ω。
  若量到 120Ω，是电机 SW4 没开，**不要**再在板端并电阻（之前的“板端补一个 120Ω”说法作废）。
- 供电关键：U14 的 VCC 是 5V；板子只靠 SWD 3.3V 时 MCU 能跑，但 5V 轨可能没起来，CAN 收发器不工作。
  必须以 24V 输入（8–28V）或 USB 供电，并量 5V 口对 GND 确认 5V。

## D-022 CAN 零电压 TX/ACK 诊断（2026-12-19，诊断用）

- 背景：模式确认 Normal、电机绿灯 1/s、换电机仍无反馈；为区分“总线物理层不通”与“电机/反馈问题”，
  在 Normal 初始化后发一帧全 0 的电压控制帧：标准帧 ID=0x1FF、DLC=8、DATA 全 0
  （ID 1–4 槽位，零电压 = 零转矩，电机不驱动）。
- 发送后等 2 ms 读 `CAN1->TSR` / `CAN1->ESR` 并打印
  `[I][CAN] tx0 id=0x1FF TSR=0x........ ESR=0x........`。
- 判据：
  - 总线正常（电机 ACK）：TSR 的 TXOK0=1（bit0）、TME0=1（bit26），典型 TSR=0x1C000001；
    ESR 的 TEC/REC=0。
  - 无 ACK / 物理不通：TXOK0=0、TME0=0（帧仍挂起重传），ESR 的 TEC 上升；
    若收发器无供电/总线被拉死，可能进入 error passive / bus-off。
  - 若 TXOK0=1 但电机仍无反馈 → 物理链路基本排除，问题在电机是否发反馈或反馈接收侧。
- 安全：零电压帧不驱动电机；这是诊断代码，定位后删除。
- 编译：Keil ARMCLANG V6.24 全量重建 **0 Error / 0 Warning**
  （Code=16922，RO=1142，RW=20，ZI=2020）。
- 待开发者：烧录后把 `[I][CAN] tx0 ...` 那行发我。
- 上板结果（开发者，15:52）：`TSR=0x19000008 ESR=0x00100050` →
  TERR0=1、TXOK0=0、TME0=0（mailbox0 仍在重传）；ESR LEC=5（**bit-dominant error**）、
  TEC=16、REC=0、error active。说明**物理层有总线错误，不只是“没 ACK”**。
- 下一步隔离：拔掉电机 CAN 信号线（保留板载 120Ω）后复位，再看 tx0：
  - 仅板正常应得到 **LEC=3（ACK error）**（没有其他节点回 ACK，属正常）；
  - 若仅板仍是 LEC=5 → 板侧收发器 / RX / 5V 供电问题；
  - 若仅板 LEC=3、接电机才 LEC=5 → 电机 / 线束导致总线显性冲突（查 CANH/CANL 极性、短线、电机收发器）。
- 单板隔离结果（开发者，16:06）：拔掉电机 CAN 线后复位，tx0 仍是
  `TSR=0x19000008 ESR=0x00100050`（同样 LEC=5）→ **问题在 C 板自身 CAN 物理层，不是电机/线束**。
  正常单板无第二节点时应是 LEC=3（ACK error）；LEC=5 说明 RX 侧一直读到显性，
  优先查 TJA1044 供电（VCC_5V）与 U14 周边（RX 引脚、R95、引脚复用）。

## D-023 CAN2 对照测试（2026-12-19，开发者要求）

- 目的：CAN1 单板 tx0 仍 LEC=5，判断是 U14/CAN1 这一路还是板级 5V/公共问题。
- 硬件（官方原理图）：CAN2 = U15 TJA1044GTK/3，STB 接地；MCU **PB5 = CAN2_RX、PB6 = CAN2_TX（AF9）**；
  CAN2 4-pin 口（J20/J21）：**pin1 = 5V、pin2 = GND、pin3 = CAN2_H、pin4 = CAN2_L**；
  板上 R102 120Ω；VCC = VCC_5V、VIO = VCC_3V3。
- 固件：
  - `bsp_can` 新增 `BSP_CAN_2`；CAN1 用 filter bank 0、CAN2 用 filter bank 14（CAN2SB=14）；
    HAL RX 回调按 hcan1 / hcan2 分派到对应端口；
  - `cboard.ioc` 增加 CAN2（PB5/PB6、1 Mbps、CAN2_RX0 中断优先级 6）；`can.c/can.h` 重新生成，
    `stm32f4xx_it.c` 增加 `CAN2_RX0_IRQHandler`，`main.c` 增加 `MX_CAN2_Init()`；
  - 当前验收测试端口切到 **BSP_CAN_2**：环回自检、Normal、GM6020 捕获、tx0 全 0 帧全部走 CAN2；
    日志增加 `[I][CAN] test port CAN2 (PB5/PB6)`。
- 编译：Keil ARMCLANG V6.24 全量重建 **0 Error / 0 Warning**
  （Code=17198，RO=1166，RW=20，ZI=2068）。
- 待开发者：把电机 CAN 线改接到 CAN2 4-pin（红 → pin3 CAN2_H、黑 → pin4 CAN2_L、pin2 GND 接电机电源负极；
  **pin1 5V 不要接电机 CAN 线**），烧录后看：
  - CAN2 接电机时 tx0 出现 TXOK（或没接电机时 LEC=3）→ CAN2 通路可用，CAN1 的 U14/PD0 一路可疑；
  - CAN2 仍 LEC=5 → 公共问题（VCC_5V / 板级）；CAN2 也绕不过去。
- 注意：CAN1/CAN2 共用 VCC_5V 与 CAN1 时钟；只靠 SWD 3.3V 时两个收发器都不工作。

## D-024 切回 CAN1 + RX 空闲电平诊断（2026-12-19）

- 开发者反馈 CAN2 仍不行、无变化；决定**测试端口切回 CAN1**（CAN2 驱动与 CubeMX 配置保留，以后可再对照）。
- 主测试路径（loopback / Normal / GM6020 / tx0）已改回 `BSP_CAN_1`；日志：
  `[I][CAN] test port CAN1 (PD0/PD1)`。
- 新增 RX 空闲电平诊断（启动 CAN 之前、CAN 初始化后，总线空闲时读取）：
  - 读 `GPIOD->IDR` bit0（PD0=CAN1_RX）与 `GPIOB->IDR` bit5（PB5=CAN2_RX）；
  - 打印 `[I][CAN] rx idle CAN1_RX=x CAN2_RX=y`；
  - 收发器供电正常、总线空闲时两者应为 **1（隐性命电平）**；若为 0，说明 RX 被拉低 /
    收发器没工作 / 总线不空闲。拔掉电机线后读最能说明问题。
- 代码状态：CAN1/CAN2 都在 bsp_can 中；主测试用 CAN1。
- 编译：Keil ARMCLANG V6.24 全量重建 **0 Error / 0 Warning**
  （Code=17242，RO=1198，RW=20，ZI=2068）。
- 客观证据提醒：单板（无电机）tx0 仍为 `ESR=0x00100050`（LEC=5），这只能由板侧/收发器/
  供电/RX 路径解释；若开发者确认硬件没问题，请给出 CAN2 口 **pin1(5V) 对 pin2(GND)** 的实测值，
  并让 rx idle 诊断跑一次，用两个数把结论钉死。
- RX idle 实测（开发者，16:22 后）：`CAN1_RX=1 CAN2_RX=1`（采样瞬间空闲为隐性高）。
  这只说明当时 RXD 为高，不证明 `VCC_5V` 有电，也不等于总线上没有其他节点活动。
  仍需一次**全 CAN 口拔空**的同一次运行：`rx idle` + `tx0`；若 tx0 变 LEC=3，
  板侧收发器可判正常，问题来自总线上的电机/线/其他节点。
- tx0 最新结果（开发者，16:35 截图）：`TSR=0x19000008 ESR=0x5F000055`
  → REC=0x5F（95）、TEC=0、LEC=5、BOFF=1、EWGF=1 → CAN 控制器进入 **bus-off**
  （ABOM 会自动恢复）；这不是单纯的 ACK error。

## D-025 CAN 收发器 GPIO 环回诊断（2026-12-19）

- 目的：绕过 CAN 控制器和位时序，直接测 TJA1044 + MCU 引脚路径。
- 做法（启动 CAN 之前，所有 CAN 口必须拔空）：
  - CAN1_TX=PD1 暂设 GPIO 输出，拉低（显性）/拉高（隐性），读 CAN1_RX=PD0；
  - CAN2_TX=PB6 / CAN2_RX=PB5 同样；
  - 打印 `[I][CAN] CAN1 trx loop TXD0->RXD0 TXD1->RXD1`（期望 0 / 1），CAN2 同；
  - 测试后恢复 AF9，再继续 loopback / Normal / tx0。
- 判读：`TXD0->RXD0, TXD1->RXD1` 复现 → 收发器供电、TXD/RXD、MCU 引脚基本正常；
  若 RXD 不跟随 → 收发器供电 / STB / 引脚 / 板级问题。
- 同时打印 `[I][CAN] PCLK1=%lu Hz`（期望 42000000；BTR=0x001A0002 → 1Mbps）。
- 编译：Keil ARMCLANG V6.24 全量重建 **0 Error / 0 Warning**
  （Code=17698，RO=1254，RW=20，ZI=2068）。
- 待开发者：全 CAN 口拔空 → 烧录 → 发 PCLK1、两条 trx loop、rx idle、tx0 日志。
- 上板结果（开发者，16:35 截图，全 CAN 口拔空）：
  - PCLK1 行被串口截断（只显示 `[I] 00 Hz`），暂未确认该数值；BTR 仍为 0x001A0002。
  - **CAN1 trx loop：TXD0->RXD1、TXD1->RXD1**；**CAN2 trx loop：同样 TXD0->RXD1、TXD1->RXD1**
    → TXD 拉低时 RXD 仍为高，**两颗 TJA1044 都没有驱动/接收响应**。
  - `tx0`：`TSR=0x19000008 ESR=0x77000055` → REC=0x77（119）、TEC=0、LEC=5、BOFF=1、EWGF=1
    → 控制器仍进入 bus-off。
  - trx loop 已绕过 CAN 控制器，因此可以排除代码/位时序；问题指向 TJA1044 这一级的
    **VCC_5V、STB、TXD/RXD 路径、MCU 引脚或板级**。
  - 下一步只差两个静态电压：CAN2 口 pin1(5V)-pin2(GND)，以及 U14/U15 pin8 STB（应为 0V）；
    并确认板子的 VCC_5V 是否真的由 24V 输入/USB 供电，而不是只靠 SWD 3.3V。
- 复测修订（2026-12-19，开发者提供 GM6020 手册并确认 5V 正常）：
  - 手册核对：CAN 1Mbps；控制帧 0x1FF（ID 1–4）/ 0x2FF（ID 5–7）；反馈 ID 0x204+ID、1kHz；
    电机按控制信号自动切换 CAN/PWM 模式 → 协议侧设置无问题。
  - 原 trx loop 用 10000 次循环，考虑 TJA1044 TXD dominant timeout（最小 0.8ms）可能太接近，
    可能造成误判；改为 1000 次循环（几十 µs），并回读 TX 引脚电平。
  - 新日志格式：`CAN1 trx loop TXD0->RXD0/TX0 TXD1->RXD1/TX1`（TX 应跟随设置，RXD 应跟随 TX）。
  - 编译：Keil ARMCLANG V6.24 全量重建 **0 Error / 0 Warning**
    （Code=17754，RO=1254，RW=20，ZI=2068）。
  - 待开发者：全 CAN 口拔空复测并回传两条 trx loop；若 RXD 仍不跟随，量 U14/U15 pin8 STB 是否 0V。
- 复测结果（开发者，17:10）：
  - 短脉冲 trx loop 通过：`CAN1 trx loop TXD0->RXD0/TX0 TXD1->RXD1/TX1`，CAN2 相同
    → TJA1044、5V 供电、TXD/RXD 与 MCU 引脚正常。**上次长脉冲失败是测试误判**；
    此前“板侧收发器不工作”的结论撤回，开发者的判断正确。
  - 全 CAN 口拔空时 tx0：`TSR=0x19000008 ESR=0x00480030` → REC=0、TEC=0x48（72）、LEC=3（ACK error）、
    EWGF/EPVF/BOFF=0。单板无第二节点时这正是**预期的无 ACK 状态**，证明 CAN1 控制器与收发器正常。
- 为下一步接电机测试，用 `CAN_TRX_LOOP_TEST 0` 关闭直接拉 TXD 的测试（避免给电机送非帧脉冲）；
  tx0 全 0 帧保留。编译：Keil ARMCLANG V6.24 全量重建 **0 Error / 0 Warning**
  （Code=17266，RO=1214，RW=20，ZI=2068）。
- 下一步：接回电机（ID=1、SW4 ON、24V、共地、CAN1_H/L 正确）并烧录，观察：
  - tx0 变为成功（TXOK0=1、ESR LEC=0、TEC=0，TSR 典型 0x1C000003）并出现 GM6020 反馈 → 链路恢复；
  - tx0 仍 LEC=3（无 ACK）→ 查 CAN1_H/L 极性（原理图 CAN1 2-pin：pin1=CAN1_L、pin2=CAN1_H；
    电机红=H、黑=L）与电机 CAN 口/供电；
  - tx0 变 LEC=5 → 总线存在冲突/极性错误，优先查 H/L。
- 接电机结果（开发者，17:13）：
  - tx0：`TSR=0x19000008 ESR=0x2A000055` → REC=0x2A（42）、TEC=0、LEC=5（bit error）、BOFF=1 → **bus-off**。
  - 对比：全 CAN 口空（只有板子）时 `ESR=0x00480030` = LEC=3 / TEC=72 / 无 BOFF（正常无 ACK）；
    接上电机后才变 LEC=5 / bus-off。
  - 结论：**板子侧 CAN 正常，接上电机/CAN 线后总线出现位错误**；问题在电机连接侧（H/L 极性、共地、
    电缆/端口、终端）或电机 CAN 收发状态，不在板子的控制器/位时序/驱动。
  - 下一步：断电核对 C 板 CAN1_H（原理图 pin2）→ 电机红线（CAN_H）、CAN1_L（pin1）→ 电机黑线（CAN_L）；
    板子 GND ↔ 电机 24V 负极；确认用的是 2-pin CAN 线（红/黑），不是 3-pin PWM 线（白/灰/黑）；
    确认总线上没有第二个节点/电机；断电测 CANH-CANL ≈ 60Ω（电机 SW4 ON + 板载 R91）。

## D-026 CAN1 + GM6020 链路验收通过（2026-12-19，开发者确认）

- 开发者确认：**链路通了，原因是 CAN 接线问题**（具体是 H/L 极性、共地还是线材，待开发者补充）。
- 与之前证据一致：板子单接时 tx0 为 LEC=3/TEC 上升（正常无 ACK）；接电机后出现 LEC=5/bus-off，
  是电机/线束把总线带错；修复接线后正常。
- 结论：CAN1 控制器、TJA1044、时钟/位时序、驱动代码均无问题；此前板侧怀疑撤回。
- 待补：`tx0` 成功日志（TXOK0=1、ESR LEC=0/TEC=0）与 `[I][GM6020] id=0x205 ...` 截图；
  具体接线问题描述。
- 后续建议：清理临时诊断（启动 loopback、tx0、PCLK1/rx idle、CAN2 对照），
  把 GM6020 反馈解析从 `main.c` 挪到 `Modules`（位置待开发者定），再试小电压帧控制。

## D-027 CAN 收口：清诊断 + GM6020 进 Modules + 小电压测试（2026-12-19，开发者定）

- 开发者定的三件事：① 清启动 loopback / tx0 / PCLK1 / rx idle / CAN2 对照等临时诊断；
  ② GM6020 反馈解析挪出 `main.c`，放 Modules 还是 Applications 由AI 助手定；③ 小电压帧测试电机。
- 位置决定：**放 Modules**（不是 Applications）。GM6020 是设备协议与总线操作，属 Modules；
  Applications 只做初始化顺序与业务循环。模块只依赖 `bsp_can.h` / `bsp_err.h`，不碰 HAL。
- 新增：
  - `Modules/mod_gm6020_proto.h/.c`：纯协议（不依赖 BSP）：电压限幅 ±25000（2023 手册；旧手册 ±30000）、
    大端打包、反馈拆包、反馈 ID 0x205..0x20B → 电机号 1..7。
  - `Modules/mod_gm6020.h/.c`：`mod_gm6020_init(port)`、`mod_gm6020_send_voltages(volts[7], timeout_ms)`、
    `mod_gm6020_get_feedback(id, &fb)`、`mod_gm6020_online(id)`、`mod_gm6020_frames(id)`；
    反馈在 RX 中断里只写最新值，用序号（seqlock）保证主循环读到完整一帧；未收到过返回 `BSP_ERR_STATE`。
    BSP 每口只有一个 RX 回调，一个口同一时刻归一个模块。
  - `Tests/host/test_mod_gm6020_proto.c`：26 项断言（限幅 / 打包 / ID / 拆包 / 负值 / 空指针），并入 `build.ps1`。
- main.c 收口：
  - 删除：启动 loopback 自检、tx0 诊断、PCLK1 / rx idle / BTR / MCR 日志、CAN2 对照、trx-loop 函数、
    `CAN_TRX_LOOP_TEST`、`g_can_*` / `g_motor_*` 临时 Watch 变量；保留每秒 tick 心跳。
  - 保留：`BSP_CAN_2` 映射与 CubeMX 的 `MX_CAN2_Init()`（为后续双口预留；无启动日志、无对照测试）。
  - 现在 main 只做：UART / tick / log → CAN1 Normal → `mod_gm6020_init` → 每 200 ms 打印 1..7 号反馈。
  - 修正：反馈 ID 只认 0x205..0x20B（临时解析曾把 0x204 也当有效）。
- 小电压测试（`main.c` 的 `motor_test_service`）：
  - 门控：先收到 1 号电机反馈才发任何控制帧；没反馈就停在 waiting，避免往坏总线发帧。
  - 时序：在线后先 1 s 零电压 → **1000（约 1 V）300 ms ×3 次**，脉冲间 2 s 零电压；控制帧 10 ms 一帧
    （100 Hz）；除脉冲外全 0；结束继续发 0。
  - 安全：**电机固定、手离远、24 V 稳定、随时可断电**；给定值按 ±25000 限幅。
  - 验收：串口 `[I][TEST] GM6020 test ...` → `pulse 1/3 ON v=1000` → `pulse 1 OFF` → … →
    `done, zero held`；`[I][GM6020] id=0x205 ... n=` 持续增长，脉冲期间 `spd/cur` 有变化；
    若电机不动但反馈正常，下一步再试 3000（3 V），不要直接上大电压。
- 编译：Keil ARMCLANG V6.24 全量重建 **0 Error / 0 Warning**（Code=18274，RO=1206，RW=16，ZI=2160）；
  PC host tests 全通过。代码 commit `494e368`。
- 待开发者：烧录 + 固定电机 + 24 V，回传 TEST / GM6020 日志（或截图）与电机是否动作。
- 上板结果（开发者，2026-12-19 21:01，COM17 截图）：
  - 截图含两次启动：上半段是上一次启动的尾部（`pulse 1/3 ON` 后复位），下半段是重启后的前 1 次脉冲。
  - 重启日志：`boot v2 cboard` → `CAN1 ready 1Mbps` → `waiting feedback 0x205..0x20B` →
    `GM6020 test ...`；先有反馈（从 n=200 起）才开测 → **在线门控生效**。
  - 反馈 `n` 每 200 ms 增加 200（200 → … → 2001）→ **1 kHz 反馈确认**。
  - 第 1 次脉冲：`pulse 1/3 ON v=1000` 时 `ang 2835→2952`、`spd=6`、`cur=558`；
    `pulse 1 OFF` 后 `ang=3061`、`spd=0`、`cur=136~143` → **电机对 1 V 有响应，小电压测试有效**。
  - 待补：第 2/3 次脉冲与 `done, zero held`；OFF 后静止时 `cur≈136~143`（偏置/残余？）待完整日志确认。
- 验收通过（开发者，2026-12-19 21:0x）：第 2/3 次脉冲与 `done, zero held` 均正常出现，小电压测试通过。
- 开发者观察：**每次 RST 电机都会挪一下然后停止**。原因：测试代码仍在 main 中，每次复位都会重跑
  （1 s 零电压 → 3 次 1 V 脉冲 → 保持 0），属测试固件的预期行为，不是 CAN 异常。
  处理：测试通过后默认关闭（`MOTOR_TEST_ENABLE 0`，代码保留在 main 内，改 1 可重跑），
  避免后续 I2C 等工作时每次复位都推一下电机；commit `5806bcc`。
  关闭态 Keil **0 Error / 0 Warning**（Code=17018，RO=1062，RW=16，ZI=2144）；
  打开态（临时改 1）也 0/0（Code=18274）。
  - 待确认：烧录关闭态后按 RST，电机应不再动；若仍动，说明另有原因（ESC / 复位引脚状态）再查。
  - 确认（开发者，2026-12-19 21:08）：关闭态烧录后按 RST，电机不再动 → **CAN 收口彻底完成**。

## D-028 I2C 阶段范围（2026-12-19，开发者定）

- 从机：**OLED**。
- 深度：**能调**——看得懂、改得动驱动和配置；不要求从零默写。
- 目的：**服务考核框架的 BSP I2C 接口**（OLED 做演示/验证从机，不是业务）。
- 下次开始：C 板 I2C BSP（Interface → F4 Driver → OLED 演示）；I2C 引脚 / CubeMX 配置待查。
- 本次只定范围；今天到此为止（21:12）。

## D-029 I2C BSP + OLED 演示（2026-12-20，按 D-028 范围）

- 范围（D-028）：从机 OLED；深度能调；目的服务 BSP。
- 硬件（C 板原理图 V1.0）：
  - 用户 I2C = 硬件 **I2C2**，**PF0 = SDA / PF1 = SCL**（经 R76 / R75 12 Ω 到 8-pin 用户接口 U17 的 pin8 / pin6）。
  - U17（JCX09-A-2-4，2×4 牛角）：**pin2 = GND、pin4 = VCC_3V3、pin6 = I2C2_SCL、pin8 = I2C2_SDA**；
    pin1 / 3 / 5 / 7 是 SPI2（CS / CLK / MOSI / MISO），别接错。
  - 板载 I2C2 上拉 R126 / R127 2.2 kΩ 到 **3.3 V**（R209 0 Ω 已贴、R210 去 5 V 为 NC）→ 3.3 V OLED 可直接接。
- 接口（`BSP/Interface/bsp_i2c.h`）：
  - 端口 `bsp_i2c_port_e`：`BSP_I2C_1` 是逻辑口 → C 板 `hi2c2`（换板只改 Driver / Port，接口不动）。
  - `bsp_i2c_cfg_t{ speed_hz }`（100 k / 400 k）；`bsp_i2c_init / deinit`；
    阻塞：`bsp_i2c_write / read`（裸字节）、`bsp_i2c_mem_write / read`（寄存器，1 / 2 字节地址）；
    中断：`bsp_i2c_mem_write_it / mem_read_it(..., cb)`；`bsp_i2c_scan`。
  - 错误码新增 `BSP_ERR_NODEV`（地址无 ACK）；`bsp_err_str` 返回 `"NODEV"`。
- 驱动（`BSP/Driver/stm32f4xx/bsp_i2c_f4.c`）：`BSP_I2C_1 → hi2c2`，HAL 只出现在 Driver；
  `HAL_I2C_MemTxCpltCallback / MemRxCpltCallback / ErrorCallback` 转成 `cb(port, bsp_err_e)`；
  IT 期间重复发起返回 `BSP_ERR_BUSY`。
- 工程：新增 `i2c.c / i2c.h`（`MX_I2C2_Init` + `HAL_I2C_MspInit`：PF0 / PF1 AF4_OD、GPIOF / I2C2 时钟、
  NVIC I2C2_EV / ER = 5）；`stm32f4xx_it.c` 加 `I2C2_EV / ER_IRQHandler`；
  `stm32f4xx_hal_conf.h` 打开 `HAL_I2C_MODULE_ENABLED`；Keil 加 `i2c.c`、`stm32f4xx_hal_i2c.c`、
  `bsp_i2c_f4.c`、`mod_oled.c`；`cboard.ioc` 加 I2C2（400 kHz）+ PF0 / PF1 + NVIC。
- OLED 模块（`Modules/mod_oled.*`）：SSD1306 兼容 128×64；I2C 地址 0x3C / 0x3D（main 扫描后选择）；
  页寻址（不发 0x20 命令）；5×7 字体（0x20..0x7E）；1024 B framebuffer；
  `init / clear / draw_text(page, col, text) / flush`。
  - 若 1.3 寸 SH1106 画面左移 2 列，需 `MOD_OLED_COL_OFFSET=2`（未验证）。
- main 演示：启动 → I2C 400 kHz → 扫描并打印地址 → OLED init；屏幕显示
  `RM2027 OLED OK / C board I2C2 / 400kHz PF0/PF1 / t=秒数`，每秒刷新；CAN 反馈仍 200 ms 打印。
- 验证：主机单测 `test_mod_oled`（初始化命令流、页窗命令、A/B 字形位置、清屏、参数检查）全过；
  `test_bsp_err` 加 NODEV。Keil ARMCLANG V6.24 全量重建 **0 Error / 0 Warning**
  （Code=26634，RO=1746，RW=16，ZI=3272）。
- 保留开发者昨晚的 6020 转速测试参数（2000 mV / 3000 ms / 1 次，`MOTOR_TEST_ENABLE` 仍 0）。
- 待开发者：确认 OLED 型号 / 地址；按 U17 pin6 / 8 / 4 / 2 接线；烧录后看串口 `[I][I2C]` 扫描与
  `[I][OLED]` 日志、屏幕文字是否变化；回传结果。
- 屏的选择（开发者 2026-12-20 照片）：用 **0.96 寸 IIC OLED**（SSD1306 兼容 128×64；
  4-pin GND / VCC / SCL / SDA，地址 0x3C/0x3D）。另一块是 **淘晶驰 TJC1060X570_011C_I
  7.0 寸 USART HMI 串口屏**（1024×600 IPS TFT、电容触摸、串口/USART，不是 OLED 也不是 I2C），
  本次不用，留作以后 UART 显示 / 上位机屏幕。
- **上板验收通过（开发者，2026-12-20 14:21）：0.96 寸 IIC OLED 上板成功，屏幕显示正常 →
  I2C / OLED 验收通过**。

## D-030 UART 第二种方式：UART2 / USART1 中断收发（2026-12-20，开发者定用 UART2）

- 背景：考核要求 3 每个外设至少两种方式；UART 第一版只有阻塞发送（D-005）。
  开发者接上第二只 USB-TTL，决定用 C 板 **UART2** 做第二种方式（先做中断 IT，DMA 后续可选），
  UART1 / USART6 继续做日志口，互不干扰。
- 硬件（原理图核对）：C 板丝印 UART2（4-pin 1.25 mm，J30）→ MCU **USART1**：
  **PA9 = USART1_TX（J30 pin2）**、**PB7 = USART1_RX（J30 pin1）**；
  J30 pin3 = GND、pin4 = VCC_5V。接法：板 J30 pin2(TX) → 适配器 RX、板 pin1(RX) → 适配器 TX、GND 共地；
  3.3 V 适配器不要接 pin4 的 5 V。与 CAN2（PB5/PB6）、I2C2（PF0/PF1）无冲突。
- 接口（`BSP/Interface/bsp_uart.h`）：
  - 端口枚举加 `BSP_UART_2`（逻辑口；C 板 `BSP_UART_1 → huart6`、`BSP_UART_2 → huart1`）。
  - 追加（不改旧签名）：`bsp_uart_receive`（阻塞收）、`bsp_uart_send_it`、`bsp_uart_receive_it`；
    回调 `bsp_uart_done_cb_t(port, bsp_err_e)` 在中断上下文调用；缓冲在回调前必须有效。
  - 驱动（`bsp_uart_f4.c`）：每端口 tx_busy / rx_busy / 两个回调；`HAL_UART_TxCpltCallback` /
    `RxCpltCallback` / `ErrorCallback` 按句柄分发到对应端口；IT 期间重复发起返回 `BSP_ERR_BUSY`。
- 工程：`usart.c / usart.h` 加 `huart1`、`MX_USART1_UART_Init` 与 MSP（PA9 / PB7 AF7、USART1 时钟、NVIC=5）；
  `stm32f4xx_it.c / .h` 加 `USART1_IRQHandler`；main 调 `MX_USART1_UART_Init`；`cboard.ioc` 加 USART1 + PA9 / PB7。
- 演示（`main.c`）：`uart2_demo_init` → 115200，阻塞发一条 `[UART2] USART1 IT echo ready...` banner；
  启动 1 字节 `bsp_uart_receive_it`；RX 回调写入 64 B FIFO，TX 空闲时用 `bsp_uart_send_it` 逐字节回显；
  每秒有变化时在日志口打 `[I][UART] uart2 rx=.. tx=.. drop=..`。OLED / CAN 逻辑不变。
- 编译：Keil ARMCLANG V6.24 全量重建 **0 Error / 0 Warning**（Code=30282，RO=1946，RW=16，ZI=3464）；
  PC host tests 全过。代码 commit `2b3e227`。
- 待开发者：第二只 USB-TTL 接 J30（见上），第二个 COM 口 115200 8N1；RST 后应看到 UART2 banner；
  键入字符应原样回显，同时日志口出现 `[I][UART] uart2 rx=.. tx=.. drop=0`；回传结果。
- 若 UART2 无输出：查 COM 口 / 波特率 / 共地 / TX-RX 是否交叉（板 TX → 适配器 RX）；5 V 脚不要接。

## D-031 UART 加 DMA：UART2 回显改 DMA 收发（2026-12-20，学长要求）

- 触发：学长观摩后认为「阻塞太简单」，要求把阻塞换成 DMA。
- 决定：UART BSP 追加 `bsp_uart_send_dma` / `bsp_uart_receive_dma`（与 `_it` 同类回调，共享忙标志与回调槽）；
  **UART2 / USART1 的回显演示改为全 DMA**：banner 用 DMA 发 → 完成回调里启动 1 字节 DMA 收；
  收到后入 64 B FIFO → DMA 逐字节回显；重收也用 DMA。UART1 / USART6 的日志仍保留阻塞
  （日志本身适合阻塞，且要避免与 DMA 缓冲争用；如果学长要求日志也 DMA，再加发送队列）。
  UART 现在三种方式都有：阻塞 / 中断 / DMA。
- 驱动：`HAL_UART_Transmit_DMA` / `HAL_UART_Receive_DMA`；DMA 与 IT 共用
  `HAL_UART_TxCpltCallback` / `RxCpltCallback` / `ErrorCallback`；`bsp_uart_f4.c` 的 busy / cb 表按端口管理。
- 工程：`usart.c / usart.h` 加 `hdma_usart1_rx`（DMA2 Stream2 Ch4）/ `hdma_usart1_tx`（DMA2 Stream7 Ch4）、
  DMA2 时钟、`__HAL_LINKDMA`、DMA2 Stream2 / Stream7 NVIC（优先级 5）；`stm32f4xx_it.c / .h` 加两个 DMA IRQ 入口。
  `cboard.ioc` 暂未同步 DMA（DMA 配置手写在 `usart.c`；重新生成前要补）。
- 体积：加 DMA 后镜像超过 Keil MDK-Lite 32 KB 限制（32882 B）→ Keil C 选项 MiscControls 加 `-Os`；
  重建 **0 Error / 0 Warning**（Code=27946，RO-data=1850，RW-data=60，ZI-data=3660；
  镜像 29856 B < 32768 B）。PC host tests 全过。代码 commit `35ae4a6`。
- 待开发者：烧录后第二个 COM 口应出现 `[UART2] USART1 DMA echo ready, type something`；键入字符原样回显；
  日志口出现 `[I][UART] UART2 DMA echo on` 与 `uart2 rx=.. tx=.. drop=..`；回传结果。
- 备注：`-Os` 是工程级 C 优化（评估版 32 KB 限制的妥协）；以后若有 Keil 授权可再调回 -O2 / -O3。
- 验收通过（开发者，2026-12-20 15:14）：UART2 DMA 回显正常 → **UART 阻塞 / 中断 / DMA 三种方式验收通过**。

## D-032 Applications 裸机主循环（2026-12-20）

- 目标：把业务逻辑从 CubeMX 的 `main.c` 搬进 `Applications/`，让 `main.c` 只剩 MX_* 外设初始化 +
  `app_init()` + `app_loop()`，落地六层里的 Applications 层（D-001）。
- `Applications/app_main.h`：`bsp_err_e app_init(void); void app_loop(void);`。
- `app_init()`：UART1 / tick / log → CAN1 + GM6020 → I2C2 + OLED → UART2 DMA 回显；启动时打印
  BOOT / CAN / OLED / UART 日志；UART / tick / log 失败返回错误（main 调 `Error_Handler()`），
  CAN / OLED / UART2 失败只记日志、不致命。
- `app_loop()`：表驱动裸机调度，任务结构 `{period_ms, last_ms, run}`：
  tick 1000 ms、GM6020 反馈 200 ms、OLED 刷新 1000 ms、UART2 统计 1000 ms、
  GM6020 小电压测试 10 ms（`MOTOR_TEST_ENABLE = 0`，默认关）。
  每个任务 `(now - last_ms) >= period_ms` 时执行；以后做 RTOS 时这张表可作为任务划分草案。
- 迁移：`log_sink_uart`、OLED demo、UART2 DMA echo、GM6020 反馈打印、6020 小电压测试（含 `MOTOR_TEST_ENABLE`）
  全部从 `main.c` 移到 `Applications/app_main.c`。以后要转 6020 玩，宏在 `Applications/app_main.c`。
- `main.c`：只剩 CubeMX 生成部分 + `#include "app_main.h"` + `app_init()` / `app_loop()`；USER CODE 0 已清空；
  CubeMX 重新生成能保留 USER CODE 标记。
- 工程：Keil 加 `Framework/Applications` 组 + `../../../Applications` include path。
- 验证：Keil ARMCLANG V6.24 全量重建 **0 Error / 0 Warning**（Code=28014，RO-data=1782，RW-data=112，
  ZI-data=3640；镜像 29908 B < 32768 B）；PC host tests 全过。
- 待开发者：上板确认日志顺序（BOOT → CAN → OLED → UART → APP）、tick 1 s、GM6020 反馈 200 ms、
  OLED 每秒刷新、UART2 DMA 回显仍正常；回传结果。
- 上板验收通过（开发者，2026-12-20 15:28）：日志顺序、各任务周期、OLED 刷新、UART2 DMA 回显均正常。
- 下一步：代码自检 / 测试 / 文档 / 视频；FreeRTOS 任务划分仍暂缓（等学长确认）。

## D-033 代码自检与微调（2026-12-20）

- 开发者：Applications 主循环通过后，暂停后续功能，对全部手写代码做一次自检。
- 范围：`BSP/Interface`、`BSP/Driver/stm32f1xx|stm32f4xx`、`Modules`、`Applications`、`Tests/host`、
  `project/*/Core` 手写胶水层、Keil 工程；CubeMX 生成的 HAL/CMSIS 不逐行审。
- 方法：逐文件阅读 + 分层/依赖扫描 + 双板 Keil 全量重建 + host 单测 + 已有上板记录。
- 结论：`BSP/Interface`、`Modules`、`Applications` 无 HAL 泄漏；接口统一返回 `bsp_err_e`；
  无动态内存；DMA 缓冲生命周期明确；双板 0/0；host tests 全过。
- 本轮修复：
  - `bsp_uart_f4.c` 错误回调只通知 HAL 已置 READY 的方向，避免 RX 错误误判 TX 完成；
  - 裸机调度逐任务采样 tick，长任务不再整体后移后续任务；
  - `bsp_log` 拒绝负 level（无符号比较）并注明静态缓冲不可 ISR 重入。
- 命名规范确认：BSP `bsp_*`（Driver `bsp_*_f1/f4.c`）、Modules `mod_*`、Applications `app_*`、测试 `test_*`。
- 详细报告：`docs/code-review-2026-12-20.md`。
- 遗留（详见报告）：Port 层未独立成目录、`cboard.ioc` 的 DMA 未同步、F1 仅最小移植、UART1 日志仍阻塞、
  `-Os` 妥协、FreeRTOS 暂缓、开发文档/视频未成稿、无 HIL 自动化。

## D-034 考核题修订版（2026-12-20，开发者提供）

- 版本：`2027赛季电控组招新考核题.pdf`（修订版，4 页）；已存
  `..\2027赛季电控组招新考核题-修订版.pdf`。
- 任务 01 变化：
  - 总线从 UART / CAN / I2C 变为 **UART / USART / CAN / I2C / SPI**（新增 **SPI**）。
  - 工程要求从 5 项变为 **4 项**：C 语言 + BSP / Module / Application 分层、外设只通过统一接口、
    业务不直调 HAL；每外设至少两种方式并说明适用场景；统一错误码 / 日志；跨型号最小移植（串口 + 定时器）。
    **FreeRTOS 任务划分不再是任务 01 的硬性要求**；视频也不再要求。
  - 提交物：GitHub 仓库（完整 commit） + `docs/` 开发文档（架构图、目录说明、接口说明、移植步骤，
    另需方案选择、关键参数、测试数据与问题记录） + `ai-sessions/` 对话记录
    （Markdown / 文本 / 截图；提交前删除 API Key、账号密码等敏感信息）。
  - 提交方式：push 到自己的 GitHub 仓库 → 在 `github.com/olzjweu-design/2027-OL--` 的 Issues 里选
    「考核提交」模板，填姓名、仓库链接、最终 commit SHA、完成内容；截止 2027-02-21 23:59
    （以 Issue 创建时间为准）；私有仓库需邀请 `olzjweu-design` 为 Collaborator。
- 任务 02：基础 2 的传感器改为 **BMI088**（原 MPU6050）；仍不启动，只打任务 01。
- 后续：SPI BSP 与文档 / AI 使用记录整理见 D-035 ~ D-037；仍待 GitHub 远程与 Issue 提交。

## D-035 SPI BSP（2026-12-20）

- 目的：补修订版任务 01 新增的 **SPI** 总线封装；先把 C 板用户 SPI 做通，再进文档。
- 硬件：C 板用户 SPI = **SPI2**；U17 8-pin：pin1 = CS、pin3 = SCK、pin5 = MOSI、pin7 = MISO
  （pin2 = GND、pin4 = 3V3、pin6 = SCL、pin8 = SDA 与 I2C OLED 共用）；MCU 侧
  **PB12 = CS（软件 GPIO）、PB13 = SCK、PB14 = MISO、PB15 = MOSI**；SPI2 在 APB1，PCLK1 = 42 MHz。
- 接口 `BSP/Interface/bsp_spi.h`：`BSP_SPI_1`；`init / deinit / select / deselect /
  transfer / transfer_it`；8-bit 全双工、模式 0–3、MSB/LSB；`clock_hz` 取「不超过请求值的
  最大可用 SCLK」；**传输函数不自动控制 CS**，由调用方 `select` / `deselect`，便于多段事务。
- 方式：**阻塞 + 中断**（满足修订版「每外设 ≥2 种方式」）；UART 为阻塞 / 中断 / DMA 三种。
  **SPI DMA 暂不实现**：C 板加 SPI（阻塞 + 中断 + DMA）后镜像 33940 B（`-Oz`）超 MDK-Lite
  32 KB；去掉 DMA 后 32560 B 才通过。若以后拿掉 32 KB 限制再加。
- 工程：`spi.c/h`（MX_SPI2_Init + MSP，CS 推挽输出上电高）、`HAL_SPI_MODULE_ENABLED`、
  `SPI2_IRQHandler`、Keil 工程文件、`cboard.ioc` 同步 SPI2（不含 DMA）。
- 构建：C 板 Keil 0/0（Code=30490，RO=1942，RW=128，ZI=3752；镜像 32560 B）；C8T6 Keil 0/0
  （Code=12780，未动）；host tests 全过；C 选项由 `-Os` 改为 `-Oz`。
- 演示：`app_task_spi` 每 1 s 交替阻塞 / 中断回环，短接 PB14–PB15 后从 WARN mismatch 变 PASS。
- 上板结果：SPI 回环测试通过（2026-12-20，开发者确认；阻塞 / 中断交替演示正常）。

## D-036 文档与 AI 使用记录整理（2026-12-20）

- 触发：开发者按修订版继续完善交付物；要求**先审阅、暂不提交**。
- 目录：`Docs/` → `docs/`；`Docs/ai-sessions/` → 仓库根目录 `ai-sessions/`（修订版提交结构）。
- 文档：新增 `docs/README.md`（修订版要求逐项对照）、`architecture.md` + `architecture.svg`、
  `interfaces.md`、`porting.md`、`testing.md`、`hardware.md`、`submission.md`；
  `decisions.md` 与 `code-review-2026-12-20.md` 移入 `docs/`。
- `ai-sessions/`：按提交要求只保留**按阶段的过程概述**（利用 AI 解决/学习了什么、产出与验证）；
  只保留与考核任务相关的内容。
- 仓库文档统一使用中性称呼（开发者 / AI 助手）。
- 本轮不改代码；双板构建与测试数据沿用 D-033 / D-035。

## D-037 提交审查与记录精简（2026-12-20）

- 开发者审查意见：AI 使用记录只需要最简洁的过程概述；提交物只保留与考核任务相关的内容；
  SPI 回环测试已通过。
- 处理：只保留单文件 `ai-sessions/README.md`（按阶段概述）；清理仓库文档中与任务无关的内容；
  把 SPI 状态更新为回环测试通过。

## D-038 错误返回与数据校验收口（2026-12-20，评审反馈后）

- 评审反馈：要求 6「初始化失败、通信超时、数据校验失败必须有明确返回值，不允许静默失败」只部分满足：
  「数据校验失败」没有专门错误码 / 校验链路，文档还承认没有通用 CRC 层；部分 deinit 返回值和日志返回值被忽略。
- 处理（本轮只收紧错误处理与校验，不增加功能、不恢复 Session 转写 / 人设内容）：
  1. 错误码 `BSP/Interface/bsp_err.h` 增加 `BSP_ERR_CHECK = -7`，`bsp_err_str()` 返回 `"CHECK"`。
  2. 新增 `BSP/Interface/bsp_check.h/.c`：CRC-16/CCITT-FALSE（poly 0x1021、init 0xFFFF）的 `bsp_crc16()` 与
     `bsp_check_crc16()`；参数错误返回 `BSP_ERR_PARAM`，CRC 不匹配返回 `BSP_ERR_CHECK`。
  3. GM6020：`gm6020_unpack_feedback()` 改用 `bsp_err_e`，校验角度 0..8191、DATA[7] 为 0；
     `mod_gm6020` 的 RX 回调要求反馈是标准数据帧、DLC=8，畸形帧计入 `mod_gm6020_rx_errors()`；
     不相关的 CAN ID 忽略，不误计为校验错误。协议层只依赖 `bsp_err.h`，仍不依赖总线 / HAL。
  4. 应用层：`APP_LOG()` 检查每次 `bsp_log_write()` 返回值并累计到 `app_log_errors()`；
     `app_task_tick` 在计数变化时打印 `[W][LOG] write failures=N`；GM6020 拒绝帧计数变化时打印；
     OLED 更新、UART2 DMA 回调 / banner、SPI 片选与结果都检查返回值；`app_init()` 透传 UART1 / tick / log 的原始错误码；
     C8T6 最小 main 对日志失败调用 `Error_Handler()`。
  5. 反初始化：`bsp_can_f4` / `bsp_i2c_f4` / `bsp_spi_f4` 对 `HAL_*_DeInit`、`HAL_CAN_Stop`、
     `HAL_CAN_DeactivateNotification` 的返回值都检查；re-init 路径同样检查；失败返回错误且不提前清除已初始化状态。
  6. 日志级别：`bsp_log_set_level()` 改为返回 `bsp_err_e`，非法级别返回 `BSP_ERR_PARAM`。
  7. SPI 回环演示改为 **8 字节数据 + 2 字节 CRC16**（共 10 字节），用 `bsp_check_crc16()` 校验；校验失败返回 `BSP_ERR_CHECK`。
  8. 构建：新增代码用标准 C 库链接 33,304 B，超 MDK-Lite 32 KB；改用 Keil **MicroLIB**（`useUlib=1`，`-Oz` 保留）后
     镜像 29,224 B（Code=27660，RO=1436，RW=128，ZI=3168）；C8T6 Code=12804；版本增量为日志错误检查的 24 B。
     日志只使用整数 / 字符串格式，不使用浮点格式；MicroLIB 下的日志输出需要上板复核。
- 测试：新增 `test_bsp_check.c`（9 项）与 `test_mod_gm6020.c`（20 项，带 CAN stub）；
  `test_bsp_err` 增加 CHECK；`test_bsp_log` 增加 set_level 返回检查；`test_mod_gm6020_proto` 增加校验用例。
  D-038 时 **6 个套件、112 项断言全部通过**；双板 Keil 全量重建 0 Error / 0 Warning。
- 未重跑上板：本轮没有硬件会话；MicroLIB 日志、SPI 10 字节 CRC 帧、GM6020 结构校验后的正常反馈需开发者上板复核。
- 结论：要求 6 现在有专门错误码 `BSP_ERR_CHECK`、跨层校验链、拒绝计数与日志失败计数；deinit 与日志返回值不再被忽略。

## D-039 可移植性与 seqlock 修复（2026-12-20，Host 复测反馈）

- Host 复测：MinGW GCC 8.1.0 下按仓库脚本重跑，`test_bsp_log` 的 “long message still sent” 失败（74/75）；
  根因是旧 MSVCRT / MinGW 的 `vsnprintf` 在截断时返回 -1，`bsp_log.c` 把任何负返回值判成 `BSP_ERR_IO`。
  前缀 `snprintf` 截断时也有同类问题。这是可移植性与文档声明不一致，不是硬件功能问题。
- 修复：
  1. `bsp_log.c` 先清空缓冲区首部并在调用后强制 NUL 结尾；`vsnprintf` 负返回时，只要剩余缓冲区已写满就按截断继续发送，
     未写满 / 空输出才返回 `BSP_ERR_IO`；前缀 `snprintf` 负返回也保留已经写出的前缀。
  2. 新增 `Tests/host/test_bsp_log_trunc.c`（8 项，用 fake formatter 复现旧 MSVCRT 的 -1 截断语义）。
  3. 同时修复 `mod_gm6020_get_feedback()` 的 seqlock：原实现第一次读到奇数序号时 `continue` 跳到 `while (s1 != s2)`，
     此时 `s2` 尚未赋值（未定义行为）；改为 `for (;;)`，先判奇数重试，读快照并取得 `s2` 后才比较。
- 验证：host 7 个套件、120 项断言全过（本机 GCC 16.2.0）；双板 Keil 0/0（C 板 Code=27728，镜像 29,292 B；
  C8T6 Code=12868）。MinGW 8.1.0 的 -1 截断语义由 fake formatter 回归覆盖，需在对应环境重跑确认。
- 未上板：本轮没有硬件会话，上板复核项同 D-038。

## 待定（按顺序）

- **FreeRTOS（任务 01 已不要求）**：修订版删除了 FreeRTOS 任务划分要求；F1/F2 实验仍保留在分支
  `experiment/freertos-f1-f2`（未并入 main），任务 02 若启动再谈。
- 测试计划与各阶段验收。
