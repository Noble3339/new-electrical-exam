# 硬件与接线速查

> 记录开发/验收时实际使用的板卡、引脚与接线，以及做测试时必须注意的电气安全事项。
> 引脚来源：RoboMaster 开发板 C 型用户手册、原理图 V1.0，以及本项目上板验证过程中核对的结果。

## 1. 板卡

| 项 | C8T6 核心板 | RoboMaster 开发板 C 型 |
|---|---|---|
| MCU | STM32F103C8T6 | STM32F407IGH6 |
| 外部晶振（HSE） | 8 MHz | **12 MHz** |
| 主频 | 72 MHz | 168 MHz |
| 工程 | `project/c8t6` | `project/cboard` |
| 用途 | 最小移植（串口 + 定时器） | 主开发板：全部外设 + 模块 + 应用 |
| 供电 | USB / 3.3V（调试器） | 24 V 输入（8–28 V）或 USB；CAN 收发器需要 **5 V 轨** |
| 下载/调试 | SWD | SWD（板载下载口） |

> ⚠️ C 板只接 SWD 的 3.3 V 时 MCU 能跑，但 **CAN 收发器的 VCC_5V 可能没有供电**，CAN 会表现为无反馈 / bus-off / LEC=5。做 CAN 测试前先确认 5V 口对 GND 有 5 V。

## 2. C 板接口与引脚

### 2.1 串口

| 外壳丝印 | MCU | 引脚 | 连接器 | 逻辑端口 | 本项目用途 |
|---|---|---|---|---|---|
| UART1 | USART6 | PG14 = TX，PG9 = RX | 3-pin 1.25 mm：1=GND、2=TXD、3=RXD | `BSP_UART_1` | 日志口（115200 8N1，阻塞） |
| UART2 | USART1 | PA9 = TX，PB7 = RX | 4-pin 1.25 mm J30：1=RX、2=TX、3=GND、4=5V | `BSP_UART_2` | 回显演示（115200 8N1，IT / DMA；当前 DMA） |

接法（USB-TTL / DAPLink VCP）：

- 板 **TX → 适配器 RX**，板 **RX → 适配器 TX**，**GND 共地**；
- 3.3 V 电平适配器；**不要接 J30 pin4 的 5V**，也不要把适配器 VCC 接到板子上；
- 115200 8N1。

UART1 的 3-pin 座子 1.25 mm 线在 2026-12-19 到位后，D-011 的临时 PC6 TX 方案已结束，TX 恢复 PG14。

### 2.2 CAN

| 口 | MCU | 连接器 / 引脚 | 板载终端 | 逻辑端口 | 备注 |
|---|---|---|---|---|---|
| CAN1 | CAN1：PD0 = RX，PD1 = TX（AF9） | 2-pin（原理图网络：pin1 = CAN1_L、pin2 = CAN1_H） | R91 120 Ω | `BSP_CAN_1` | 当前 GM6020 使用 |
| CAN2 | CAN2：PB5 = RX，PB6 = TX（AF9） | 4-pin：pin1=5V、pin2=GND、pin3=CAN2_H、pin4=CAN2_L | R102 120 Ω | `BSP_CAN_2` | 驱动/工程已配置，应用当前未使用 |

- CAN 收发器：CAN1 = U14、CAN2 = U15，均为 **TJA1044GTK/3**；VCC = 5V，VIO = 3.3V，STB 接地（始终 Normal）。
- 1 Mbps 时序：Prescaler=3、BS1=11 TQ、BS2=2 TQ、SJW=1 TQ（APB1 42 MHz → 14 TQ/bit）。
- 终端电阻：板上已有一个 120 Ω；GM6020 的 SW4 打开后（电机侧 120 Ω）总线约 **60 Ω**。**不要**因为量到 120 Ω 就在板端再并一个电阻——那通常说明电机 SW4 没开。
- 接线：板 CAN_H ↔ 电机红线（CAN_H），板 CAN_L ↔ 电机黑线（CAN_L）；**GND 共地**（板 GND ↔ 电机电源负极）；用 2-pin CAN 线，不要误用 PWM 3-pin 线。
- 单节点（只接板子、总线上没有第二个节点）发送会得到 **ACK error（LEC=3）**，这是正常现象；要通信至少要有板子 + 电机（或另一个 CAN 节点）。

### 2.3 用户 8-pin 接口 U17（I2C2 + SPI2 共用）

U17 是 2.54 mm 2×4 牛角座：

| 引脚 | 信号 | MCU 引脚 | 用途 |
|---|---|---|---|
| 1 | SPI2_CS | PB12 | 软件 GPIO 片选（空闲高），由 BSP `select/deselect` 控制 |
| 2 | GND | — | 地 |
| 3 | SPI2_CLK | PB13 | SCK（AF5） |
| 4 | 3.3V | — | 3.3 V 电源 |
| 5 | SPI2_MOSI | PB15 | MOSI（AF5） |
| 6 | I2C2_SCL | PF1 | OLED SCL（AF4 开漏） |
| 7 | SPI2_MISO | PB14 | MISO（AF5） |
| 8 | I2C2_SDA | PF0 | OLED SDA（AF4 开漏） |

- **奇数脚 1/3/5/7 是 SPI2，偶数脚 2/4/6/8 是 GND/3.3V/I2C**；别把 SPI 的 MOSI/MISO 接到 6/8 的 I2C 上。
- I2C2 板载 R126/R127 2.2 kΩ 上拉到 3.3 V（R209 0 Ω 贴，R210 去 5V 为 NC），3.3 V OLED 直接接；地址 0.96 寸模块为 **0x3C / 0x3D**（启动时扫描自动选）。
- OLED 接线：U17 pin6=SCL、pin8=SDA、pin4=3.3V、pin2=GND；OLED 模块 4-pin 的 GND/VCC/SCL/SDA 一一对应。
- SPI 当前无外接从机；回环验证只需要一根杜邦线短接 **pin5 (MOSI) 与 pin7 (MISO)**，**不要碰 pin4 (3.3V) 和 pin2 (GND)**。CS (pin1) 不接也能做纯回环（CS 仅由 PB12 软件驱动）。

### 2.4 其它记录

- 可配置 I/O（PF0/PF1/PB12–PB15）没有 USART TX/RX 复用，不能当硬件 UART 用。
- 调试/下载口：SWD 20-pin 与板载调试口按官方板资料使用；本项目未改硬件。
- 7.0 寸 USART HMI 串口屏（淘晶驰 TJC1060X570_011C_I）与本次任务无关；本项目使用 0.96 寸 I2C OLED。

## 3. C8T6 最小移植接线

- USART1：PA9 = TX、PA10 = RX，115200 8N1；USB-TTL 3.3 V，TX/RX 交叉、GND 共地（验证时使用 COM17）。
- TIM4 作 1 ms tick（PSC=71、ARR=999，APB1 36 MHz）。
- 工程只实现 `BSP_UART_1 → huart1` 的阻塞收发与 tick；未接 CAN/I2C/SPI 外设。

## 4. 测试安全

| 测试 | 要求 |
|---|---|
| **GM6020 小电压测试**（`MOTOR_TEST_ENABLE=1` 时） | 电机必须固定；手离电机和联轴器；24 V 电源稳定、随时可断电；先确认 1 号电机反馈在线（代码门控）；只用 **1 V**（1000 mV）短脉冲（300 ms ×3），不要直接上大电压；测试默认关闭，正常使用不要改宏 |
| **CAN 接线** | 断电改线；确认 H/L 极性与共地；确认终端约 60 Ω（板 120 Ω + 电机 SW4 ON）；不要把 5V 接到 CAN 信号线 |
| **I2C / OLED** | 只在 3.3 V 供电下接；不要把 5V 接到 U17 pin4；确认 SCL/SDA 不反 |
| **SPI 回环** | 只短接 pin5–pin7；不要把 3.3V 与 GND 短接；不要接到 I2C 引脚 |
| **UART** | 适配器 3.3 V 电平；TX/RX 交叉、共地；不接 VCC/5V |
| **烧录/复位** | 下载前确认供电正常；C 板烧录后若电机意外动作，立即断电（正常情况下 `MOTOR_TEST_ENABLE=0` 时不会发控制帧） |

## 5. 与硬件有关的已解决问题（摘要）

- **C 板串口乱码**：HSE 被按 8 MHz 配置，实际 12 MHz → SYSCLK 252 MHz、UART 波特率 ×1.5；修正为 12 MHz / PLLM=12（D-013）。
- **C 板 CAN 无反馈**：一开始怀疑板侧，后用单板 tx0、收发器 GPIO 环回、RX 空闲电平等逐步隔离，最终确认是电机/线束 CAN 接线问题（D-022 ~ D-026）；具体接线错误未留档，验收以“CAN1 + GM6020 链路正常”为准。
- **I2C/SPI 共用 U17**：OLED 接 pin6/8，SPI 回环接 pin5/7；引脚顺序错会表现为扫描不到 OLED 或 SPI mismatch。
- **GM6020 反馈 ID**：临时解析曾把 0x204 当反馈；正式模块只接受 **0x205..0x20B**（1..7 号）。
- **终端电阻**：C 板已带 120 Ω，不要重复并电阻；电机 SW4 ON 后约 60 Ω。
