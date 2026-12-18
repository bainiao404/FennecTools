# SimpleTouch Agent 0.40.0 (Qt 6.8.3) — release notes

> **历史版本**：本文记录 0.40.0；当前版本与协议见 [`README.md`](README.md)。
> 设计/验收资料为开发期本地归档（`_dev`），不随仓库分发。

消息中心版本。线协议升级 **v2.0**，与 Android **0.40.0** 同步发布；旧 0.38/0.39
客户端因 `HELLO.ver=2` 被拒绝，**不可混用**。

## 功能

- **消息中心**：文本 + 任意文件双向收发，自动接收、SHA-256 校验、取消、重名处理；
  附件单传输 + FIFO 队列 8（聊天与文件夹下载共用）。
- **会话**：多会话列表、未读优先 + 最新时间排序；聊天/文件双 tab；消息历史 SQLite
  `messages.db`（独立 DB 线程，schema v1）；图片缩略图缓存（≤256px）。
- **通知**：新消息托盘气泡，正文固定「收到一条新消息」，不展示消息内容。
- **UI**：七页（连接/设置/消息/共享/剪贴板/日志/后续功能）。原「文件」页收敛为「共享」页
  （只管理共享根目录）；消息页支持拖放文件、图片缩略图、打开附件。
- **协议 v2.0**：`MSG_TEXT` / `MSG_DELIVERED` / `MSG_FILE_OFFER|ACCEPT|DATA|CANCEL|RESULT` /
  `MSG_TYPING`；旧 `FILE_*` 0x31–0x35 退役；caps `ATTACHMENT`(0x20) + `CHAT`(0x10000)。
- 其余能力（触摸板/热键/手柄/剪贴板/任务栏/共享文件夹/音频/麦克风/LAN）保持 0.39 行为。

## 测试与验证

- **170 cases / 9097 assertions**，0 失败（含附件队列回环、SQLite Repository、
  MessageService、ChatSessionBridge、缩略图、ChatController）。
- UIA `uia_m6_probe.ps1` 七页 0 失败；`uia_gate_probe.ps1` 0 失败；浅/深主题截图通过。
- 真机 Android 0.40.0（LAN TCP）E2E：文本双向 + 送达 ACK、附件双向 SHA 一致/自动接收/
  缩略图、后台通知 + 未读清零、重连与会话持久化、共享文件夹下载（不产生聊天消息）。
  验收资料为开发期本地归档（`_dev/docs/`，未随仓库分发）。

## 已知限制（0.40.0）

- **双端 lockstep**：协议 v2.0 不与 0.38/0.39 互通；回滚需两端一起回滚。
- 仅送达回执，无已读回执；附件无断点续传；单传输 + 队列 8。
- 通知点击打开 App，不直达具体会话；通知不含消息正文。
- LAN 为明文 TCP；令牌以 Base64 保存在 `%LOCALAPPDATA%\SimpleTouch\Agent\settings.json`。
- Windows 蓝牙首连仍受 SDP 缓存限制：PC 主动连接可能在未配对时
  `Service cannot be found`，需手机发起配对或走 LAN。
- PC GA 阻断项不变：无 Authenticode 签名、8h/24h 未跑、Win11 干净机未验、
  QtBluetooth 重连句柄增长（报告为开发期本地归档，未随仓库分发）。
- 剪贴板历史仍仅内存；日志不落盘；无诊断 ZIP。
- 仅在 Windows 10 19044 x64 实测。

## 安装

解压 `SimpleTouchAgent-0.40.0-win64.zip`（含 Qt SQLite 插件 `sqldrivers/qsqlite.dll`），
运行 `SimpleTouchAgent.exe`。配置与 `messages.db` 在 `%LOCALAPPDATA%\SimpleTouch\Agent`
（可用 `--config-dir` 覆盖）。Android 需同版 0.40.0 APK。

SHA-256 见发布文件旁的 `.sha256`。