# 0.8.0 文件互传验收

> 日期：2026-11-17 ｜ 协议 v1.2（FILE_* 0x31–0x35 + caps bit5 FILE，additive）｜ 双端 0.8.0

## 1. 范围

- 协议：FILE_OFFER/ACCEPT/DATA/CANCEL/RESULT（单 RFCOMM 会话多路复用；tid 会话内自增；SHA-256 校验；双端自动接收）
- PC：FileTransferManager（每会话状态机）+ AgentHost 透传 + WPF「文件」页（发送/进度/取消/保存目录/互传历史）+ 控制台 `--send` 自动化通道
- 安卓：FileTransferController（不走 InputChannel 队列）+ feature/files 页（发送/进度/取消/互传历史）+ auto_send 自动化入口
- 产物决策：**双端自动接收**（PC 存 `下载\SimpleTouch` 可配置；手机存系统下载 MediaStore.Downloads，API 28 回退应用目录）；互传历史为传输结果唯一可见性入口（进程内保留，安卓 50 条 / PC 100 条）

## 2. 单测（全绿）

- PC `dotnet test`：**67 通过**（42 → 67）。新增：FILE×6 向量自动纳入双端同源往返断言；环回端到端（成功/空文件/重名避让/接收方取消/忙回 BUSY/单传输并发约束）；编解码负例（空数据块/超 4095/文件名超 255/摘要长度）；消毒（非法字符/目录成分/UTF-8 字节截断 255/码点边界）；AgentSettings.fileSaveDir 往返与转义
- 安卓 `:core:protocol:test --rerun`：24 向量全绿 + `FileNamesTest` 6 例（中文保留/剥路径/非法字符/UTF-8 截断 255/emoji 码点边界）
- 测试发现并修复的真 bug：① PC OnOffer 未写回 `_receiving` 字段（所有 DATA 被忽略）；② UTF-16 char 迭代低估 emoji 字节数导致截断越界（双端同病）；③ 控制台 --send 未订阅 MessageReceived（ACCEPT 无人处理）

## 3. E2E（真机 Xiaomi Pad 5 Pro API 30 + Win10 21H2 Realtek BT）

| # | 场景 | 结果 |
|---|---|---|
| 1 | PC→手机，中文名 `测试文档.txt` 85B | ✓ 完成 140ms；手机 `/sdcard/Download/测试文档.txt`；MD5 `c1628ffb…` 与源一致 |
| 2 | PC→手机，`big.bin` 5,242,880B | ✓ 完成 53.75s = **95 KB/s**；`md5sum` `1e0cc57a…` 一致 |
| 3 | 手机→PC（auto_send 入口） | ✓ PC 自动接收至 `Downloads\SimpleTouch\测试文档.txt`；SHA-256 一致；MD5 与源一致 |
| 4 | 重名避让 | ✓ 同名二次接收落 `测试文档 (1).txt`（双端同策略） |
| 5 | 传输中断线（杀手机 App） | ✓ PC 状态机落 Failed「连接中止」；PC BYE 死链噪音已修复（try-catch） |
| 6 | 旧 APK caps 门控（0.7.0 release 包） | ✓ 握手 peer caps=0x0；console `--send` 干净报错「对端不支持文件互传」EXIT=1 |
| 7 | 半成品自愈 | ✓ PC 启动清 `*.stpart`；安卓启动清本应用 IS_PENDING 条目（进程被杀兜底） |

## 4. 互传历史

- 安卓「文件互传」页：当前传输卡片（进度条/取消）+ 互传历史列表（↓/↑ 方向、文件名、大小、结果、时间）——真机 dump 核对渲染正常（`↓ big.bin 5.00 MB · 完成 ✓ 11-17 08:28`）
- PC 文件页：当前传输卡片 + 历史表格（时间/方向/文件/大小/结果），终态自动追加 + 托盘气泡
- 历史为进程内内存（跨断线重连保留，应用/进程重启清空）；持久化为后续可选

## 5. 实测踩坑（新增，已录入 任务继承.md §5）

1. **MIUI documentsui（SAF picker）不响应 adb 注入点按**（tap/按压式 swipe 均无效）——picker 属独立 task，宿主被杀后仍驻留前台挡住 am start（`am start -W` 显示 delivered to running instance）。解法：App 加 `-e auto_send <uri>` 自动化入口（同 auto_touchpad 先例），E2E 用 `file:///sdcard/...` 直发
2. **UTF-16 char 迭代做 UTF-8 字节截断会低估增补字符**（emoji 代理对按 2 计实为 4）——双端同病，按码点迭代修复（PC `char.IsSurrogatePair` / 安卓 `Character.isHighSurrogate`）
3. **`Path.GetFileName` 的盘符语义**：`e:f*g?h.txt` → `f*g?h.txt`（`e:` 被当盘符剥除），消毒断言需按此预期
4. **接收状态机字段写回**：局部变量 ≠ 字段赋值（OnOffer 忘写 `_receiving` 的教训——单测环回覆盖此类接线错误）
5. 控制台宿主独立使用 FileTransferManager 时**必须自行订阅** `session.MessageReceived`（AgentHost 路径已内含）

## 6. 指标

- 5MB 有效吞吐 **95 KB/s**（4KB 帧/帧 flush 模式）；低于方案预估 100–300 KB/s，优化方向：发送侧合并多帧写/调大 chunk（协议不变），或等 WiFi 通道
- 小文件（85B）端到端完成 ~150ms（含哈希与握手往返）
- 传输期间事件链路不受阻：FILE_DATA 直走 `RfcommServer.send` 阻塞写=背压，未走 InputChannel UNLIMITED 队列（ANR 前科规避）

## 7. 人工复核遗留

- WPF 文件页 GUI（隔离桌面无法自动化）：发送按钮 caps 门控置灰、历史表格滚动、气泡文案
- 传输进行中触摸板手感（并发锁竞争下的光标流畅度）
- >50MB 大文件与手机端历史列表滚动体验
- 手机端互传历史重启清空是否满足预期（如需持久化 → settings/history.json 后续迭代）
