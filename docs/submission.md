# 提交检查表与 Issue 草稿

> 本文件是提交前的操作清单；提交时逐项确认，并把第 2 节的草稿复制到考核仓库 Issue。
> 修订版提交要求：GitHub 仓库（保留完整 commit 记录）、`docs/`（架构图 / 目录说明 / 接口说明 / 移植步骤 / 方案选择 / 关键参数 / 测试数据 / 问题记录）、
> `ai-sessions/`（AI 使用过程概述）。**没有视频要求，也没有邮箱投递要求。**

## 1. 提交前检查表

### 仓库与 Git

- [ ] 在 GitHub 创建自己的仓库（公开或私有；若私有，Settings → Collaborators 邀请 `olzjweu-design`）。
- [ ] 把本地 `main` push 到 GitHub，**保留完整 commit 历史**（不要 squash 成一个“最终版”提交）。
- [ ] 提交前最后一次 commit 包含全部文档 / AI 使用记录的修订；
- [ ] 记录最终 commit SHA（Issue 中要填，评分以该 SHA 为准）。
- [ ] 确认 GitHub 仓库页面能看到 `docs/` 与 `ai-sessions/`，README 链接可点开。

### 内容

- [ ] `docs/`：architecture（含 SVG 架构图）、interfaces、porting、testing、hardware、decisions、code-review、submission、README 都在。
- [ ] `ai-sessions/`：按阶段的过程概述（Markdown）；README 说明用途。
- [ ] README 指向 `docs/`、`ai-sessions/`，不再引用旧的 `Docs/` 路径。
- [ ] 代码注释/文档中不再有旧的占位或过期结论（例如旧的 TODO / 待定 / 待补 等）。
- [ ] 不提交构建产物（`.o`、`.axf`、`.hex`、`*.log`、`*.exe` 等已在 `.gitignore` 忽略；提交前 `git status` 再确认）。

### 敏感信息

- [ ] 全仓库没有 API Key、token、账号密码、私人邮箱/手机号等敏感信息；
- [ ] 若仓库公开，确认 `ai-sessions/` 中只有与任务相关的技术内容（开发者检查后再决定公开/私有）。

推荐扫描命令（在仓库根目录）：

```powershell
Get-ChildItem -Recurse -File -Include *.md,*.txt,*.json,*.yml,*.yaml,*.c,*.h |
  Select-String -Pattern 'sk-[A-Za-z0-9_-]{12,}','ghp_[A-Za-z0-9]{20,}','github_pat_',
                          'AKIA[0-9A-Z]{16}','Bearer\s+[A-Za-z0-9._-]{10,}',
                          'password\s*[:=]','密码\s*[:：=]',
                          '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}'
```

> 说明：文档正文里可能出现“API Key / 密码”这些词（提交要求本身、扫描命令等），它们不是密钥；逐条确认为占位文本即可。

### 提交动作（截止 2027-02-21 23:59，以 Issue 创建时间为准）

1. push 最终版本到 GitHub；
2. 打开 <https://github.com/olzjweu-design/2027-OL--/issues> → New issue → 选择「考核提交」模板；
3. 填姓名、仓库链接、**最终 commit SHA**、完成内容说明；
4. Create issue；
5. 提交后如果继续开发，评分以 Issue 中填写的那个 commit 为准（之后的新 commit 不算）。

## 2. Issue 填写草稿

> 仓库链接、SHA、姓名在真正提交时替换；正文可按模板调整。

```markdown
姓名：<待填>
仓库链接：<待填>
最终 commit SHA：<待填>

完成内容：
- 任务 01 Frameworks（仅打磨任务 01，按题目“可选择不完成后续任务，仅打磨该任务”）：
  - C 语言，BSP / Module / Application 分层；外设统一接口，业务代码不直接调用 HAL；
  - 封装 UART/USART、CAN、I2C、SPI；UART 支持阻塞 / 中断 / DMA，CAN 中断接收 + 邮箱等待发送，
    I2C 阻塞 / 中断，SPI 阻塞 / 中断；
  - 统一 bsp_err_e 错误码（含数据校验失败 `BSP_ERR_CHECK`）与可替换 sink 日志；CRC-16 通用校验 +
    GM6020 帧结构校验 + 应用层返回值检查；
  - 两个 STM32 目标：STM32F103C8T6（最小移植：UART + TIM4）与 STM32F407IGH6（C 板完整外设）；
  - GM6020（CAN 电压控制/反馈）与 SSD1306 OLED 模块封装；
  - 开发文档在 docs/（架构图、目录、接口、移植、参数、测试数据与问题记录）；
  - AI 使用过程概述在 ai-sessions/（按阶段记录利用 AI 解决/学习的内容）。
- 任务 02 Gimbal Master：未完成（按题目允许只提交任务 01）。
```

> 备注：任务 02 的修订版基础要求使用 BMI088；本项目按“只打任务 01”的策略没有开始任务 02，不要写成已完成。

## 3. 当前已知缺口（提交前可选处理）

| 项 | 影响 | 建议 |
|---|---|---|
| SPI DMA 未实现 | 考核只要求每外设 ≥2 种方式；UART 已有三种 | 文档说明本轮未扩展；C 板改用 MicroLIB 后已有约 3.5 KB 余量，后续可补 |
| `cboard.ioc` 与手写 DMA 不完全同步 | 重新生成工程会丢配置 | 已在文档提醒“不要直接重新生成”；如要彻底解决需把 DMA 补进 ioc |
| 未开始任务 02 | 题目允许只做任务 01 | Issue 中明确写“仅任务 01” |

## 4. 提交后的更新原则

- 评分以 Issue 中填写的 commit SHA 为准；2027-02-21 23:59 后仍可继续开发，但不算入评分。
- 如果后面还有文档修订，记得重新 push 并在截止前更新 Issue 里的 SHA（或重新提交说明）。
