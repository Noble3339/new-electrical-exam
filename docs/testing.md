# 测试报告

> 记录本框架的测试层级、构建结果、上板验收数据与问题修复。日期均为 2026 年。
> 上板验收以串口日志 + 开发者口头确认记录；没有拍照/截图存档的地方已注明“未留图”。

## 1. 测试层级

| 层级 | 验证什么 | 怎么做 | 频率 |
|---|---|---|---|
| L1 主机单测 | 纯逻辑：错误码字符串、日志、GM6020 协议、OLED 渲染 | PC `gcc` 严格编译 + 断言 | 每次改接口/纯逻辑 |
| L2 交叉编译 | 双板工程无错误、无警告、体积在限制内 | Keil ARMCLANG V6.24 全量重建 | 每次代码改动 |
| L3 上板功能 | 实际硬件：tick、UART、CAN、I2C、SPI、OLED、GM6020、应用任务 | 烧录 + 串口日志/现象 | 每个外设接入后 |
| L4 代码审查 | 分层依赖、并发、DMA 生命周期、资源、错误处理 | 逐文件审查 + grep + 双板构建 + host tests | 阶段性（2026-12-20 做过一次） |

## 2. 主机单元测试（L1）

运行方式（在 `Tests/host` 目录）：

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

编译选项：`-std=c99 -Wall -Wextra -Werror -pedantic`。当前结果：**7 个测试套件、120 项断言全部通过**。

| 套件 | 断言数 | 覆盖内容 |
|---|---|---|
| `test_bsp_err` | 9 | `BSP_OK` 到 `BSP_ERR_CHECK` 全部字符串、未知值 `UNKNOWN` |
| `test_bsp_check` | 9 | CRC-16/CCITT-FALSE 标准向量 `0x29B1`、空输入、NULL / 长度参数、合法帧、数据损坏与 CRC 损坏返回 `BSP_ERR_CHECK` |
| `test_bsp_log` | 28 | 未初始化/空 sink/非法 level/空 tag/空 fmt、格式 `[I][TAG] text`、级别过滤、`NONE`、长消息截断与 NUL 结尾、sink 错误传播、重新初始化、`set_level()` 返回错误 |
| `test_bsp_log_trunc` | 8 | 用 fake `snprintf` / `vsnprintf` 复现旧 MSVCRT / MinGW 截断返回 -1：截断消息与前缀仍发送、NUL 结尾、短消息格式不变 |
| `test_mod_gm6020_proto` | 28 | 电压限幅、打包、反馈 ID、拆包、负数；角度 > 8191 与 DATA[7] != 0 返回 `BSP_ERR_CHECK`；空指针 |
| `test_mod_gm6020` | 20 | 端口绑定、标准帧 / DLC / 角度 / 保留字节校验、拒绝帧计数、不相关 ID 忽略、快照读取、发送帧 ID 与参数检查 |
| `test_mod_oled` | 18 | 初始化命令流、页/列窗口命令、`AB` 字形像素位置、清屏、flush 8 页、参数越界（page/col/NULL/端口） |

> 单测不包含需要 HAL 的 `bsp_*_f4/f1.c` 驱动；驱动靠 L2 编译 + L3 上板验证。`test_mod_gm6020` 用本地 `bsp_can_*` stub 注入帧，验证模块的校验与计数。

## 3. 构建验证（L2）

工程与编译器：Keil μVision + ARMCLANG V6.24（C99）。最终全量重建结果：

| 工程 | 结果 | Code | RO-data | RW-data | ZI-data | 镜像 / 备注 |
|---|---|---|---|---|---|---|
| C 板 `project/cboard/MDK-ARM/cboard.uvprojx` | **0 Error / 0 Warning** | 27,728 B | 1,436 B | 128 B | 3,168 B | 29,292 B < 32,768 B（MDK-Lite 限制）；`-Oz` + MicroLIB（`useUlib=1`） |
| C8T6 `project/c8t6/MDK-ARM/c8t6.uvprojx` | **0 Error / 0 Warning** | 12,868 B | 868 B | 16 B | 1,928 B | 最小移植工程；D-039 后 +64 B |

构建历史中的体积变化（用于说明 32 KB 限制的取舍）：

| 节点 | C 选项 | 镜像 / 体积 | 说明 |
|---|---|---|---|
| Applications + UART DMA（SPI 前） | `-Os` | 29,932 B | 2026-12-20 15:37 自检时 |
| 加 SPI（阻塞+中断+DMA 尝试） | `-Os` | 35,102 B | 超 32 KB，链接失败 |
| 改 `-Oz`，仍保留 SPI DMA | `-Oz` | 33,940 B | 仍超 32 KB |
| 去掉 SPI DMA（D-035 时） | `-Oz` | 32,560 B | 只差 208 B；0 Error / 0 Warning |
| 本次错误码 / 校验 / 返回值检查（标准 C 库） | `-Oz` | 33,304 B | 超 32 KB，链接失败 |
| 改用 MicroLIB（D-038） | `-Oz` + MicroLIB | 29,224 B | 剩余约 3,544 B；0 Error / 0 Warning |
| **可移植性与 seqlock 修复（当前，D-039）** | `-Oz` + MicroLIB | **29,292 B** | 剩余约 3,476 B；0 Error / 0 Warning |

> `-Oz` + MicroLIB 是满足 MDK-Lite 32 KB 的妥协；日志只使用整数 / 字符串格式（不使用浮点格式）。有正式授权时可换回 `-O2/-O3` 并重新评估 SPI DMA。

## 4. 上板验收记录（L3）

### 4.1 C8T6 最小移植（2026-12-18）

- 接线：USART1 PA9/PA10 → USB-TTL，115200 8N1，COM17；终端 TX/RX 交叉、GND 共地。
- 现象：上电后 `[I][BOOT] boot v2`，之后每秒一行 `[I][TICK] tick`。
- 结论：**通过**（最小链路：时钟 → 1 ms tick → UART 日志 → 统一错误码）。未留截图。
- 2026-12-19 口述验收：C8T6 时钟链（8 MHz→72 MHz、APB1 36 MHz）、TIM4 1 ms、`BSP_UART_1→huart1`、F1/F4 驱动差异。

### 4.2 C 板最小移植（2026-12-19 13:20）

- 接线：C 板丝印 UART1（3-pin，GND/TXD/RXD）→ USB-TTL/DAPLink VCP，115200 8N1；
- 现象：`[I][BOOT] boot v2 cboard`，之后每秒 `[I][TICK] tick`；
- 前置修复：HSE 由 8 MHz 改为 12 MHz（见问题记录 1）；
- 结论：**通过**；C2/C3 口述验收（时钟链、TIM6 PSC/ARR、`BSP_UART_1→huart6`、F1/F4 差异）亦通过。
- 应用层后续上板（Applications 主循环）见 4.7；SPI 加入后的最终构建结果见第 3 节。

### 4.3 CAN1 环回（2026-12-19 14:56）

- 上电自检：`[I][CAN] loopback ok id=0x123`，随后 `[I][CAN] normal ready 1Mbps`；
- 结论：**通过**（CAN1 控制器 + RX0 中断 + 回调）；Mode 回读 `BTR=0x001A0002`、`MCR=0x00010040`（INRQ=0，DBF=1 为正常）确认 Normal。

### 4.4 CAN1 + GM6020 反馈与小电压（2026-12-19）

- 现象：串口每 200 ms 出现 `[I][GM6020] id=0x205 ang=.. spd=.. cur=.. temp=.. n=..`；`n` 每次增加 200 → 反馈频率 1 kHz；
- 小电压测试（先等 1 号反馈在线，再 1 s 零电压后 1 V / 300 ms ×3 次，脉冲间 2 s 零，10 ms 一帧，结束后继续保持 0）：
  - 第 1 次脉冲观测：`ang 2835→2952`、`spd=6`、`cur=558`；`pulse 1 OFF` 后 `ang=3061`、`spd=0`、`cur≈136~143`；
  - 第 2/3 次脉冲与 `done, zero held` 均正常出现；
- 结论：**通过**（链路验收 20:47，测试收口 21:08）；
- 默认关闭：`MOTOR_TEST_ENABLE=0` 后重新烧录 + 复位，电机不再动作（确认通过）。测试宏在 `Applications/app_main.c` 顶部。
- 备注：具体 CAN 接线错误是什么未完整留档；最终以“CAN1 + GM6020 链路正常”为准。

### 4.5 I2C2 + OLED（2026-12-20 14:21）

- 接线：0.96 寸 IIC OLED（GND/VCC/SCL/SDA）→ U17 pin2/4/6/8；I2C2 400 kHz；
- 现象：上电扫描地址，OLED 初始化，屏幕显示 `RM2027 OLED OK / C board I2C2 / 400kHz PF0/PF1 / t=秒数`，每秒刷新；
- 结论：**通过**（开发者确认屏幕显示正常）。未留图/串口原文；
- 备注：1.3 寸 SH1106 的列偏移（`MOD_OLED_COL_OFFSET=2`）未验证；7 寸串口屏不是 I2C OLED，本次未用。

### 4.6 UART2（USART1）中断与 DMA 回显（2026-12-20）

- 接线：第二只 USB-TTL → J30（UART2，4-pin）：pin2 TX → 适配器 RX、pin1 RX → 适配器 TX、pin3 GND 共地；不接 pin4 5V；115200 8N1；
- IT 回显：上电 banner + 逐字节回显通过（随后按学长建议改 DMA）；
- DMA 回显：banner 用 DMA 发送 → 完成后启动 1 字节 RX DMA → 收字节入 64 B FIFO → 逐字节 DMA 回显；
- 现象（日志口）：`[I][UART] UART2 DMA echo on`；`[I][UART] uart2 rx=.. tx=.. drop=..` 计数随输入变化；
- 结论：**通过**（2026-12-20 15:14 开发者确认 DMA 回显正常）→ UART 阻塞 / 中断 / DMA 三种方式均验收通过。未留具体计数截图。

### 4.7 Applications 裸机主循环（2026-12-20 15:28）

- 现象：日志顺序为 `BOOT → CAN → GM6020 → I2C/OLED → UART → SPI → APP`（实际以 `app_init` 调用顺序为准）；tick 1 s、GM6020 200 ms、OLED 1 s、UART2 统计 1 s；OLED 与 UART2 DMA 回显仍正常；
- 结论：**通过**（开发者确认）。

### 4.8 SPI2 环回（旧版 2026-12-20 通过；新 CRC 帧待复核）

- 旧版（8 字节图样）回环测试通过：开发者确认阻塞 / 中断交替演示正常；纯跳线回环，无需 SPI 从机。
- 本次（D-038）演示改为 **8 字节数据 + 2 字节 CRC16**（共 10 字节），模式 0、1.3125 MHz（42 MHz ÷ 32）；
  期望日志（短接 U17 pin5 MOSI – pin7 MISO 后）：`[I][SPI] blocking loopback PASS (CRC16 ok)` 与 `[I][SPI] IT loopback PASS (CRC16 ok)` 交替；
  未短接时：`[W][SPI] ... loopback CHECK failed rx[0]=0x.. (short PB14-PB15)`，并每秒重试。
- 验证状态：Keil 0/0（镜像 29,292 B）；host 单测通过；**新 CRC 帧尚未上板复核**。未留存具体日志截图。

### 4.9 代码自检（2026-12-20 15:37）

- 范围：`BSP/Interface`、`BSP/Driver/stm32f1xx|stm32f4xx`、`Modules`、`Applications`、`Tests/host`、`project/*/Core` 手写胶水层、Keil 工程；
- 结果：Interface/Modules/Applications 无 HAL 依赖；错误码/日志统一；无动态分配；DMA 缓冲静态；双板构建 0/0；host 测试全过；
- 修复：UART 错误回调按方向通知、裸机调度逐任务采样 tick、`bsp_log` 拒绝负 level 并注明不可 ISR 重入；
- 报告：[code-review-2026-12-20.md](code-review-2026-12-20.md)；本次 SPI 之后的更新见问题记录与 [decisions.md](decisions.md) D-035。

### 4.10 错误返回与数据校验改动（2026-12-20，D-038）

- 改动：`BSP_ERR_CHECK`；`bsp_check` CRC-16 通用校验；GM6020 帧 / 字段校验与拒绝计数；应用层日志返回值计数、
  OLED / UART2 / SPI 返回值检查、`app_init` 错误码透传；CAN / I2C / SPI 的 deinit 与 re-init 返回值检查；SPI 回环改为 CRC16 帧。
- 验证：C 板 Keil 0/0（镜像 29,292 B，MicroLIB）；C8T6 Keil 0/0（Code=12,868）；host 7 个套件、120 项断言全过。
- 未验证：本轮没有上板；MicroLIB 下的日志输出、SPI 10 字节 CRC 帧、GM6020 结构校验后的正常反馈需开发者上板复核。
- 数据校验失败路径已由 host 单测覆盖：CRC 不匹配、GM6020 角度越界、保留字节非 0、扩展帧 / 远程帧 / DLC 错误均返回
  `BSP_ERR_CHECK` 或计入拒绝计数。

### 4.11 可移植性与 seqlock 修复（2026-12-20，D-039）

- Host 复测：MinGW GCC 8.1.0 下 `test_bsp_log` 的 “long message still sent” 失败。根因是旧 MSVCRT / MinGW 的
  `vsnprintf` 在截断时返回 -1，而 `bsp_log.c` 把任何负返回值当成 `BSP_ERR_IO`；同一问题也覆盖前缀 `snprintf` 截断。
- 修复：`bsp_log.c` 强制保证 NUL 结尾；`vsnprintf` 返回负数时，若缓冲区已写满则按截断处理并继续发送，
  只有未写满 / 空输出才返回 `BSP_ERR_IO`；前缀 `snprintf` 同样保留截断输出。新增 `test_bsp_log_trunc`（fake formatter）回归。
- 并发修复：`mod_gm6020_get_feedback()` 原 seqlock 在第一次读到奇数序号时 `continue` 跳到 `while (s1 != s2)`，
  此时 `s2` 尚未赋值（未定义行为）；改为 `for (;;)`，奇数序号先重试，读快照并取得 `s2` 后才比较。
- 验证：host 7 个套件、120 项断言全过（本机 GCC 16.2.0）；C 板 Keil 0/0（镜像 29,292 B）；C8T6 Keil 0/0（Code=12,868）。
  MinGW 8.1.0 的截断行为由 fake formatter 覆盖，建议在对应环境重跑确认。

## 5. 问题记录与修复

| # | 现象 | 根因 | 修复 / 处理 | 证据 |
|---|---|---|---|---|
| 1 | C 板 UART 乱码 | HSE 12 MHz 被按 8 MHz 配置（PLLM=8），SYSCLK 实际 252 MHz、UART 波特率约 172800 | `HSE_VALUE=12000000`、PLLM=12；SYSCLK 168 MHz、UART 实际 115226（误差 0.023%） | 2026-12-19 13:20 重烧后日志正常；D-013 |
| 2 | C 板 UART1 3-pin 座子线未到位 | 连接器尺寸暂时无法接 | 临时把 TX 改到 PC6（PWM Pin-C5，TIM8_CH1）；线到位后恢复 PG14 | D-011/D-012；2026-12-19 恢复 |
| 3 | CAN Normal 零反馈 | 初期怀疑代码，后用单板 tx0（LEC=3 ACK error 正常）、收发器 GPIO 环回、RX 空闲电平等排除板侧；接电机后 LEC=5/bus-off | 确认是电机/线束 CAN 接线问题，修复接线后链路通；具体错线未留档 | D-020~D-026；2026-12-19 20:47 验收 |
| 4 | CAN 终端电阻误判 | C 板已自带 120 Ω；电机 SW4 未开时量到 120 Ω，被误认为缺终端 | 记录“板 120 Ω + 电机 SW4 ON ≈ 60 Ω”；**不要**再并电阻 | D-021/D-025 |
| 5 | GM6020 反馈 0x204 被当成有效 | 临时解析范围写成 0x204..0x20B | 正式模块只接受 0x205..0x20B（ID 1..7） | D-027；host 断言（现 28 项） |
| 6 | UART DMA 后镜像超 32 KB（32,882 B） | MDK-Lite 32 KB 链接限制 | C 选项加 `-Os`，镜像 29,856 B；后为 SPI 改用 `-Oz` | D-031/D-035；第 3 节 |
| 7 | 加 SPI（阻塞+中断+DMA）镜像超限 | 同上（-Os 35,102；-Oz 33,940） | **去掉 SPI DMA**，保留阻塞+中断；`-Oz` 后 32,560 B | D-035；第 3 节 |
| 8 | UART 错误回调可能把另一方向误判完成 | HAL 错误回调在 READY 状态下会同时被调用 | 只通知 HAL 已置 READY 的方向；host 无驱动测试，靠代码审查 + 上板 | 自检修复；D-033 |
| 9 | 长任务（OLED 写屏 ~25 ms）拖后后续任务 | 调度器每轮只在开头采样一次 tick | 每个任务前重新读 `bsp_tick_ms()` | 自检修复；D-033 |
| 10 | `bsp_log` 负 level 被当成合法 | enum 比较问题；静态缓冲不可 ISR 重入 | 无符号比较拒绝负 level；头文件注明不可 ISR 重入；host 增加断言 | 自检修复；D-033 |
| 11 | `cboard.ioc` 与手写配置不一致 | USART1 DMA 手写在 `usart.c`；SPI2 已进 ioc 但无 DMA | 记录为遗留；不要直接 CubeMX 重新生成 | code-review / D-035 |
| 12 | C 板 SPI 只有阻塞+中断 | D-035 时受 32 KB 限制 | 考核要求 ≥2 种方式；UART 已有三种；SPI DMA 记为可选后续（D-038 后空间已释放） | D-035、D-038 |
| 13 | F1 只实现 tick + UART 阻塞 | 最小移植范围（考核要求 5） | 文档明确列出 F1 能力边界；不声称 F1 支持 CAN/I2C/SPI | porting.md 第 2 节 |
| 14 | 日志 sink 失败在应用层被忽略 | 多数 `bsp_log_write` 调用以 `(void)` 丢弃返回值 | D-038：应用层 `APP_LOG` 检查返回值并累计到 `app_log_errors()`；C8T6 main 日志失败调用 `Error_Handler()`；日志失败不影响控制 | code-review / D-038 |
| 15 | 新增错误码 / 校验 / 返回值检查后 C 板镜像 33,304 B 超限 | MDK-Lite 32 KB 链接限制；标准 C 库 printf 体积大 | C 板 Keil 改用 MicroLIB（`useUlib=1`），保留 `-Oz` → 29,224 B，0/0 | D-038；第 3 节 |
| 16 | 评审：数据校验失败无专门错误码 / 校验链，部分 deinit 与日志返回值被忽略 | 只有 PARAM/STATE/TIMEOUT/BUSY/IO/NODEV；部分 HAL DeInit / Stop / Deactivate 与 `bsp_log_write` 返回值未检查 | 增加 `BSP_ERR_CHECK`；新增 `bsp_check` CRC-16；GM6020 帧 / 字段校验；SPI 回环 CRC16；应用层日志失败计数；反初始化返回值全部检查 | D-038；第 4.10 节；`test_bsp_check` / `test_mod_gm6020` |
| 17 | MinGW GCC 8.1.0 下 `test_bsp_log` 长消息测试失败；Review 同时指出 GM6020 seqlock 读取 UB | 旧 MSVCRT `vsnprintf` 截断返回 -1 被当作 IO；`continue` 跳到 `while` 条件时 `s2` 未赋值 | 负返回且缓冲写满时按截断继续发送并强制 NUL；seqlock 改为 `for (;;)`，先判奇数再读快照，`s2` 赋值后才比较；新增 `test_bsp_log_trunc` | D-039；第 4.11 节 |

## 6. 关键参数与数据的复现方式

| 数据 | 来源 / 复现 |
|---|---|
| C 板 1 ms tick | TIM6：84 MHz / (83+1) / (999+1) = 1 kHz；串口每秒一行 tick 粗验 |
| UART 波特率误差 | USART6 BRR 计算值；D-013 记录实际 115226（目标 115200，0.023%） |
| CAN 1 Mbps、采样点 | APB1 42 MHz / Prescaler 3 = 14 TQ / bit；BS1=11、BS2=2、SJW=1；采样点 (1+11)/14 = 85.7% |
| GM6020 反馈 1 kHz | 每 200 ms 打印一次，`n` 每次 +200 |
| I2C 400 kHz | `bsp_i2c_cfg_t{400000}`；OLED 初始化命令流见 `test_mod_oled` |
| SPI SCLK | 请求 1,312,500 Hz；PCLK1 42 MHz / 32 = 1.3125 MHz，模式 0 |
| 镜像尺寸 | Keil build 日志 `Program Size`；也可在 Keil 里看 `.map` / Build Output |
| host tests | `Tests/host/build.ps1`；预期 `=== all host tests passed ===` |

## 7. 未完成 / 后续验证

- [ ] 上板复核 D-038 改动：MicroLIB 日志输出、SPI 10 字节 CRC 帧、GM6020 结构校验后的正常反馈；
- [ ] 在 MinGW GCC 8.1.0 环境重跑 host 测试，确认 D-039 修复（本机用 fake formatter 覆盖该行为）；
- [ ] SPI DMA：本轮未实现；改用 MicroLIB 后已有约 3.5 KB 余量，可按 UART 的 `_dma` 接口补，并验证 DMA 缓冲生命周期；
- [ ] CAN2 单独总线验收（驱动与工程已配置；本次只用 CAN1 完成 GM6020 验收）；
- [ ] UART2 高速/大块 DMA 压测（当前是 1 字节回显演示，FIFO 64 B）；
- [ ] I2C IT 模式上板验证（驱动/接口已实现，OLED 演示走阻塞）；
- [ ] SH1106 列偏移选项验证；
- [ ] 逻辑分析仪/示波器波形（当前没有采集波形数据）；
- [ ] 长时运行/异常注入测试（断线、总线错误恢复、DMA 错误回调）；
- [ ] 若获得 FreeRTOS 需求，再把裸机任务表迁移为 RTOS 任务（当前修订版任务 01 不要求 FreeRTOS）。
