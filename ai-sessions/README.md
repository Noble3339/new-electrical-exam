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
- 验证：C 板 Keil 0/0，C8T6 0/0；host 75 项断言通过；I2C OLED、UART2 中断/DMA、Applications、SPI 环回上板测试通过。

## 涉及的主要文件

`BSP/Interface/`、`BSP/Driver/`、`Modules/`、`Applications/`、`Tests/host/`、`docs/`。
