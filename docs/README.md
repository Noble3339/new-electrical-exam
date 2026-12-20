# 开发文档 · RM 2027 电控考核 任务 01 Frameworks

> 本目录是考核提交物中的 `docs/`：方案选择、架构图、目录说明、接口说明、移植步骤、关键参数、测试数据与问题记录。
> AI 使用过程概述在仓库根目录 [`ai-sessions/`](../ai-sessions/README.md)。

## 阅读顺序（给评审的 10 分钟路线）

1. **这份 README**：交付物和考核要求对应关系；
2. [architecture.md](architecture.md)：分层架构 + 目录 + 启动/并发/错误模型 + 关键参数；
3. [interfaces.md](interfaces.md)：每个外设的接口、支持的方式及适用场景；
4. [testing.md](testing.md)：host 单测、双板构建、上板验收数据、问题记录；
5. [decisions.md](decisions.md)：ADR（D-001 ~ D-039，D-015~017 空缺），记录“为什么这么选”；
6. [porting.md](porting.md)：C8T6 最小移植与 C 板完整移植的复现步骤；
7. [hardware.md](hardware.md)：引脚/接线/安全注意事项。

## 文档索引

| 文档 | 内容 |
|---|---|
| [architecture.md](architecture.md) | 架构图（Mermaid）、分层职责、目录树、启动流程、并发与缓冲所有权、错误/日志模型、关键参数、设计取舍、已知限制 |
| [architecture.svg](architecture.svg) | 分层架构图（矢量图，可单独打开/嵌入幻灯片） |
| [interfaces.md](interfaces.md) | `bsp_err / check / log / tick / uart / can / i2c / spi`、GM6020、OLED、Applications 的接口、返回值、回调上下文、方式适用场景 |
| [porting.md](porting.md) | 换板原则、最小移植（UART + 定时器）步骤、跨系列坑点、C8T6/F407 实际移植证据、完整移植顺序 |
| [testing.md](testing.md) | 测试计划、120 项 host 断言（7 个测试套件）、双板 Keil 构建数据、上板验收记录、问题根因/修复、未完成验证项 |
| [hardware.md](hardware.md) | 两块板、C 板 UART/CAN/I2C/SPI 引脚与连接器、U17 八针线序、终端电阻、供电与测试安全 |
| [decisions.md](decisions.md) | 架构与推进决策记录（ADR，D-001 ~ D-039，D-015~017 空缺），含方案比较与问题复盘 |
| [code-review-2026-12-20.md](code-review-2026-12-20.md) | 全部手写代码自检：通过项、修复、遗留（SPI 加入前；SPI 的取舍见 D-035 与 testing.md） |
| [submission.md](submission.md) | 提交前检查表与 GitHub Issue 草稿（待填写仓库链接与 commit SHA） |

## 修订版考核要求对照

| 要求 | 本仓库对应 | 证据 / 位置 |
|---|---|---|
| 至少封装 UART/USART、CAN、I2C、SPI | `BSP/Interface/bsp_uart.h`、`bsp_can.h`、`bsp_i2c.h`、`bsp_spi.h`；F4 五个驱动文件 | C 板 UART / CAN1 / I2C / SPI2 已上板验收（SPI2 为回环测试）；CAN2 与 I2C IT 未单独立项验证。见 [interfaces.md](interfaces.md)、[testing.md](testing.md) 第 4 节 |
| 对所购物资封装 | `Modules/mod_gm6020.*`（GM6020 电机 CAN 协议/反馈）、`Modules/mod_oled.*`（0.96 寸 SSD1306 OLED） | 与 BSP 解耦；GM6020 上板控制/反馈通过；OLED 上板显示通过 |
| 模块化、高扩展性 | 逻辑端口 + 统一接口 + 按 MCU 分驱动；新设备加 Module 即可、换 MCU 改 Driver/Port | 新增 I2C/SPI/CAN 时接口和上层不变；[architecture.md](architecture.md) 第 2~3 节 |
| C 语言、BSP / Module / Application 分层；外设统一接口；业务不直接调 HAL | `Applications/` → `Modules/` → `BSP/Interface/` → `BSP/Driver/` → HAL；接口层零 HAL | 依赖扫描命令与结果见 architecture.md 第 2 节；`Applications`、`Modules` 不含 `HAL_` |
| 每个外设至少两种方式（阻塞/中断/DMA）并说明适用场景 | UART：阻塞 / 中断 / DMA；CAN：邮箱等待（阻塞）+ FIFO0 中断接收；I2C：阻塞 + 中断；SPI：阻塞 + 中断 | 方式表格与场景见 [interfaces.md](interfaces.md) 第 3~6 节；实际验证见测试报告 |
| 统一错误码与日志；初始化失败 / 超时 / 数据校验失败明确返回，不静默 | `bsp_err_e`（`PARAM/STATE/TIMEOUT/BUSY/IO/NODEV/CHECK`）+ `bsp_err_str`；`bsp_log` 可替换 sink，`bsp_log_set_level` 返回错误，应用层记录 `bsp_log_write` 失败次数；数据校验链：`bsp_check`（CRC-16/CCITT-FALSE）→ Module 协议结构校验（GM6020 帧型 / DLC / 角度范围 / DATA[7]）→ 应用层（SPI 回环 CRC16）；拒绝帧/日志失败计数可查（`mod_gm6020_rx_errors`、`app_log_errors`）；HAL / BSP 错误统一映射 | [interfaces.md](interfaces.md) 第 1~2、7 节；host 单测 `test_bsp_err`、`test_bsp_check`、`test_bsp_log`、`test_bsp_log_trunc`、`test_mod_gm6020` |
| 在另一块不同型号 STM32 上最小移植（串口 + 定时器） | C8T6：USART1 + TIM4；C 板：USART6/USART1 + TIM6；接口未改 | [porting.md](porting.md) 第 5 节；C8T6 上板日志；C 板上板日志 |
| 提交：GitHub 仓库 + 完整 commit + `docs/` + `ai-sessions/` | 本地 git 保留逐阶段 commit；`docs/` 本目录；`ai-sessions/` 为按阶段的过程概述 | [submission.md](submission.md) 提交检查表 |

## 当前状态与已知缺口（诚实说明）

- **已完成并上板验收**：C8T6 最小链路；C 板 UART（阻塞/中断/DMA）、CAN1 + GM6020（反馈 + 1 V 小电压测试）、I2C2 + 0.96 寸 OLED、Applications 裸机主循环、SPI2 阻塞/中断回环（旧 8 字节版本；新 CRC 帧待复核）。
- **已实现、未单独立项上板验证**：I2C 中断方式（演示走阻塞）；CAN2（驱动与工程已配，CAN1 已验收）。
- **按考核要求取舍掉的**：SPI DMA（D-035 时受 32 KB 限制去掉，本轮未实现；C 板改用 MicroLIB 后空间已释放）；FreeRTOS 任务划分（修订版任务 01 不要求）；演示视频（修订版改为 `docs/` + `ai-sessions/` + GitHub Issue，不再要求视频）。
- **已知遗留**：Port 层尚未独立成目录；`cboard.ioc` 中 USART1 DMA 未同步（手写在 `usart.c`）；C 板镜像 29,292 B（MicroLIB，约 3,476 B 余量），SPI DMA 仍未实现（本轮不扩展）；F1 只有最小移植；无自动化 HIL。详见 [architecture.md](architecture.md) 第 9 节与 [testing.md](testing.md) 第 7 节。
- **数据校验范围**：BSP 返回参数 / 状态 / 超时 / NACK / IO / `CHECK`；通用 CRC-16 由 `bsp_check` 提供；GM6020 反馈在 Module 层做帧型、DLC、角度范围与保留字节校验，失败计入 `mod_gm6020_rx_errors()`；SPI 回环在应用层用 CRC16 做数据校验。I2C OLED 当前协议没有读回 / 校验字段。
- **本轮上板复核项**：MicroLIB 下的日志输出、SPI 的 8+2 字节 CRC 回环帧、GM6020 结构校验后的正常反馈；本轮只有 Keil 构建与 host 单测数据，未重新上板（见 [testing.md](testing.md) 第 4.8 / 4.10 节）。
- **敏感信息 / 无关内容**：仓库不含 API Key、账号密码；`ai-sessions/` 只保留与任务相关的技术过程概述，详见 [ai-sessions/README.md](../ai-sessions/README.md)。

## 复现入口

- 构建（Keil）：`project/cboard/MDK-ARM/cboard.uvprojx`、`project/c8t6/MDK-ARM/c8t6.uvprojx`；
- host 单测：`Tests/host/build.ps1`；
- 引脚/接线：`docs/hardware.md`；
- 启动后应看到的日志：`docs/architecture.md` 第 4 节、`docs/testing.md` 第 4 节。
