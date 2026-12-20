# 代码自检 · 2026-12-20

> 范围：`BSP/Interface`、`BSP/Driver/stm32f1xx|stm32f4xx`、`Modules`、`Applications`、`Tests/host`、
> `project/*/Core` 手写胶水层、Keil 工程；CubeMX 生成的 HAL/CMSIS 源文件不逐行审。
> 方法：逐文件阅读 + 分层依赖扫描 + 两个目标板全量重建 + host 单测 + 已有上板记录。
>
> 本报告记录的是 **2026-12-20 15:37** 自检时的状态。之后补了 SPI BSP（D-035）、整理了文档与 AI 使用记录（D-036 / D-037），
> 并按评审反馈做了错误返回与数据校验收口（D-038）、可移植性与 seqlock 修复（D-039）；
> 构建体积的最新数据（`-Oz` + MicroLIB、29,292 B）与 SPI 相关取舍以 [testing.md](testing.md) 与 [decisions.md](decisions.md) 为准。

## 一、检查结果（通过项）

- **分层**：`BSP/Interface`、`Modules`、`Applications` 中没有 HAL 头或 `HAL_*` 调用（grep 验证）；
  `main.c` 只剩 CubeMX 外设初始化 + `app_init()` / `app_loop()`。
- **错误与日志**：BSP API 统一返回 `bsp_err_e`；参数 / 状态检查齐全；I2C NACK → `BSP_ERR_NODEV`；
  日志统一 `bsp_log`，当前都在主循环调用。
- **并发 / ISR**：GM6020 反馈使用 seqlock；UART2 的 ready / TX active / 计数为 `volatile`；
  DMA 缓冲是静态 RAM；ISR 内不做阻塞日志；回调与主循环通过 FIFO / volatile 计数交互。
- **资源**：OLED 1024 B framebuffer；UART2 echo FIFO 64 B；无动态内存、无递归。
- **构建**：
  - C 板：Keil ARMCLANG V6.24 全量重建 **0 Error / 0 Warning**
    （Code=28038，RO-data=1782，RW-data=112，ZI-data=3640；镜像 29932 B < 32768 B）。
  - C8T6：Keil 全量重建 **0 Error / 0 Warning**（Code=12780，RO-data=868，RW-data=16，ZI-data=1928）。
- **测试**：host tests 全过（`bsp_err`、`bsp_log`、GM6020 协议 26 项、OLED 渲染）；
  上板记录：CAN1 + GM6020、I2C2 + OLED、UART2 中断 / DMA 回显、Applications 主循环。
- **安全**：6020 小电压测试默认关闭（`MOTOR_TEST_ENABLE 0`），先等反馈再发帧；固定电机、低电压。

## 二、本轮发现并修复

1. `bsp_uart_f4.c` 的错误回调会同时完成 TX/RX 两个方向，RX 错误可能把正在进行的 TX 误判完成。
   改为只对 HAL 已置 READY 的方向通知回调。
2. 裸机调度每轮只在开头采样一次时间，长任务（OLED 写屏约 25 ms）会让后续任务整体后移。
   改为每个任务前重新采样。
3. `bsp_log` 的静态缓冲不可重入（ISR 不能与主循环同时写）——在 `bsp_log.h` 明确约束（当前日志都在主循环）。
4. `bsp_log` 负的 level 会被当成合法（enum 比较）——改为无符号比较拒绝，并在 host test 增加断言。

## 三、已知限制 / 后续可选

| # | 项 | 说明 / 建议 |
|---|---|---|
| 1 | Port 层未独立成目录 | 六层中的 Port（逻辑口 → CubeMX 句柄、引脚、时钟）目前合并在 Driver 的 `handle_of` 与 CubeMX MSP 中；答辩时需能讲清，后续可抽 `BSP/Port/`。 |
| 2 | `cboard.ioc` 未完全同步 | I2C2 / USART1 已在 ioc；USART1 的 DMA、DMA NVIC、DMA 句柄仍手写在 `usart.c`。**重新生成前必须先补 ioc**，否则丢 DMA 配置。 |
| 3 | F1 只做最小移植 | C8T6 只有 UART 阻塞 + tick（考核要求 5）；接口新增的 `bsp_uart_receive` / `_it` / `_dma` 未在 F1 实现。 |
| 4 | UART1 日志仍阻塞 | 低频、简单、不丢；UART2 已演示中断 + DMA。若要求日志也 DMA，可加 DMA 发送队列。 |
| 5 | `-Os` | MDK-Lite 32 KB 限制的妥协；有授权可换回 -O2 / -O3。 |
| 6 | FreeRTOS | 暂缓（学长建议）；当前任务表可直接作为后续任务划分草案。 |
| 7 | 开发文档 / 视频 | 2026-12-20 15:37 时文档与演示视频尚未完成；修订版已取消视频要求，文档已按 D-036 / D-037 补齐。 |
| 8 | 测试覆盖 | host 单测覆盖纯逻辑；HAL 驱动靠编译 + 上板验证；暂无自动化 HIL。 |
