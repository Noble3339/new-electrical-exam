# AI Agent Session 记录（过程概述）

> 本目录使用 Markdown 概述与 RM 2027 电控考核任务 01 相关的 AI 使用情况。
> 按阶段记录：利用 AI 解决了什么 / 学到了什么，以及对应的产出与验证。

## 阶段一：框架设计与双板最小移植（2026-12-18）

- 解决：确定 BSP / Module / Application 分层与逻辑端口、统一错误码、可替换日志接口；搭建 C8T6 与 C 板最小工程；完成 F1/F4 的 UART 与 tick 接口实现。
- 学到：跨 F1/F4 的 HAL 接口差异、时钟/定时器配置、UART 日志链路；定位并修正 C 板 HSE 12 MHz 配置错误导致的串口乱码（252 MHz → 168 MHz）。
- 验证：双板 Keil 0 Error / 0 Warning；C8T6 与 C 板串口 boot/tick 上板正常；host 单测通过。

## 阶段二：CAN 与 GM6020（2026-12-19）

- 解决：实现 CAN BSP（中断接收 + 邮箱等待发送）与 GM6020 模块/纯协议；根据 CAN 错误寄存器（LEC/ESR）、收发器 GPIO 环回与单板测试数据逐步隔离，确认问题在电机/线束接线并修复。
- 学到：1 Mbps 位时序与采样点、终端电阻与 5 V 供电、loopback/normal 模式回读、GM6020 控制帧与反馈帧格式、seqlock 读取一致性、小电压测试的在线门控。
- 验证：CAN 环回、GM6020 反馈、1 V / 300 ms ×3 小电压测试上板通过；测试默认关闭。

## 阶段三：I2C / UART / Applications / SPI / 文档（2026-12-20）

- 解决：实现 I2C + OLED、UART2 中断与 DMA、Applications 裸机任务表、SPI2 BSP（阻塞 + 中断）；完成代码自检并修正 UART 错误回调、调度器采样、日志级别校验；按修订版补齐开发文档与提交检查表。
- 学到：I2C 扫描与 NACK 错误码、DMA 缓冲生命周期与回调方向、U17 上 I2C/SPI 引脚复用、MDK-Lite 32 KB 限制下的体积取舍（`-Oz`、取消 SPI DMA）、SPI 回环验证。
- 验证：C 板 Keil 0/0，C8T6 0/0；host 75 项断言通过（当时）；I2C OLED、UART2 中断/DMA、Applications、SPI 环回上板测试通过。

## 阶段四：错误返回与数据校验收口（2026-12-20，评审反馈后）

- 解决：增加 `BSP_ERR_CHECK` 与通用 CRC-16 校验接口 `bsp_check`；GM6020 反馈做帧型 / DLC / 角度范围 / 保留字节校验并计数；应用层检查日志、OLED、UART2、SPI 的返回值，反初始化路径检查 HAL 返回值；SPI 回环改为带 CRC16 的帧。
- 学到：错误码要覆盖“初始化 / 超时 / 参数 / 状态 / 设备无响应 / IO / 数据校验”；中断回调没有返回值时用计数器把失败上抛给主循环；MDK-Lite 32 KB 限制下用 MicroLIB 控制镜像体积。
- 验证：D-038 时 host 6 个套件、112 项断言全过；双板 Keil 0 Error / 0 Warning（C 板镜像 29,224 B）。本轮没有上板，MicroLIB 日志、SPI CRC 帧、GM6020 结构校验待开发者复核。

## 阶段五：可移植性与 seqlock 修复（2026-12-20，复测反馈）

- 解决：兼容旧 MSVCRT / MinGW 在 `snprintf` / `vsnprintf` 截断时返回 -1 的行为；修复 GM6020 反馈读取的 seqlock 首次读到奇数序号时使用未初始化 `s2` 的问题；新增 fake formatter 回归测试。
- 学到：标准库的截断返回值在不同 C 运行库间不一致；seqlock 的奇数序号重试必须在读到快照和第二个序号之前完成。
- 验证：host 7 个套件、120 项断言全过（本机 GCC 16.2.0）；双板 Keil 0 Error / 0 Warning（C 板镜像 29,292 B，C8T6 Code=12,868）；MinGW 8.1.0 环境需重跑确认。

## 涉及的主要文件

`BSP/Interface/`（含 `bsp_check`）、`BSP/Driver/`、`Modules/`、`Applications/`、`Tests/host/`、`docs/`。
