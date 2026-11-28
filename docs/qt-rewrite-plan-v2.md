# PC 客户端 C++/Qt6 重构方案 v2.0

> 状态：**执行基线（2026-11-26；2026-11-27 更新）**，取代
> [archive/qt-rewrite-plan-v1.md](archive/qt-rewrite-plan-v1.md)（v1 保留为选型与 POC 证据，
> 蓝牙/UI 两个 POC 的原始数据不在此重复）。
>
> **当前实现**：`main` 的 `pc/` 已是 Qt/C++ 0.39.0（旧 .NET 0.37 冻结在 `net` 分支），
> Phase-0 + M1–M7 已落地，GA 门禁未闭合。本文后续章节保留立项时的设计与估算依据；
> 各里程碑实际验收证据见 [pc/docs/](../pc/docs/)，GA 阻断项见
> [pc/docs/m7-report.md](../pc/docs/m7-report.md)。
>
> **执行进度**：Phase-0 门禁全过（2026-11-26，[pc/docs/phase0-report.md](../pc/docs/phase0-report.md)）；
> M1 内核架构化完成（2026-11-27，[pc/docs/m1-report.md](../pc/docs/m1-report.md)）；
> **M2 已完成**（[pc/docs/m2-report.md](../pc/docs/m2-report.md)）：热键/剪贴板文本/
> 手柄三帧/断线重连/`AppController`+UI 壳层（连接页/设置/日志/托盘，UIA 0 失败）；
> ViGEm 虚拟 X360 + 动态 caps 0xDBFF；真机杀 App 后 1/2s 退避重连并继续注入。
> **M3 已完成**（[pc/docs/m3-report.md](../pc/docs/m3-report.md)）：LAN 认证/令牌/
> UDP 发现/TCP 会话/`LAN_INFO`/BYE(5) 仲裁/仅局域网模式 + Qt LAN 设置卡；真机 Android
> 配对、令牌自动重连、局域网触摸板/TEXT、BT→LAN 切换（BYE reason=5）。
> **M4 已完成核心能力**（[pc/docs/m4-report.md](../pc/docs/m4-report.md)）：
> 剪贴板图片/快捷粘贴、文件互传 SHA/取消/重名、任务栏快照/图标/动作、文件夹
> SYNC/列表/动作/缩略图/预览；Android 图片/粘贴/文件/任务栏/文件夹 E2E。当时占位的
> Qt 剪贴板/文件/文件夹页已在 M6 补全。
> **M5 已完成音频/麦克风**（[pc/docs/m5-report.md](../pc/docs/m5-report.md)）：
> AUDIO caps 动态编码器探测 + WASAPI loopback/MF AAC-LC 镜像、驱动模式默认输出接管/
> 还原/强杀恢复、文件与剪贴板图片传输互斥挂起（STOP 3）、MIC caps 解码器+端点对探测、
> MF 解码+WASAPI 渲染到 CABLE Input、默认录音接管/恢复、双向回环拒绝；真机 47 帧/s、
> PC 渲染缓冲 95ms、上行 RMS 96.9/停止 0.0。122 cases/2305 assertions。
> **M6 已完成全量 UI + UIA**（[pc/docs/m6-report.md](../pc/docs/m6-report.md)）：
> 文件页（发送/取消/进度、共享根 CRUD、保存目录、历史）、剪贴板页（三开关/图片上限/
> 当前内容/立即推送/50 条记录）、日志清空/配置目录/诊断摘要复制、设置页滚动布局；
> 126 cases/2412 assertions；`uia_m6_probe.ps1` 六页 30+ 控件在 100/125/150/200% 缩放
> 0 失败，Phase-0 UIA 回归仍 0 失败。
> **M7 硬化完成，GA 门禁未闭合**（[pc/docs/m7-report.md](../pc/docs/m7-report.md)）：
> 确定性 fuzz 100 轮（400k 随机流/800k 解码/80k UTF-8 分帧）0 失败；120s 浸泡
> 5715 帧/1200 move/120 ping、内存 3.0→6.9MB/句柄不变；真机 50/50 重连成功但观察到
> QtBluetooth WinRT 每连接约 +8 原生句柄（复用 socket 会崩，已回退）；便携 ZIP
> 12.6MB + 版本/PerMonitorV2 manifest + LGPL/ViGEm notices + clean-PATH 冒烟 +
> SHA-256。GA 阻断项：句柄增长、8h/24h 门禁未跑、无 Authenticode 证书、Win11 干净机
> 未验、LAN 令牌未 DPAPI、无防火墙 UI。
> 下一步：修复重连句柄（原生 RFCOMM 或 Qt 修复）→ 长跑/签名/Win11 → GA。
>
> 审阅基线（立项时）：`main` @ .NET PC 0.37.0 / Android 0.38.0；协议 v1.12；PC 端 21,126 行 C# + 1,594 行 XAML，
> 209 个单测方法（199 Fact + 10 Theory / 38 InlineData）；Android 端 211 个 androidTest。
>
> 本文件回答三个问题：**v1.0 差在哪、v2.0 怎么设计、按什么顺序做才能不烂尾。**

---

## 目录

- [0. 结论摘要](#0-结论摘要)
- [1. v1.0 方案评审](#1-v10-方案评审)
- [2. 重构定位与目标](#2-重构定位与目标)
- [3. 目标架构](#3-目标架构)
- [4. 关键机制设计](#4-关键机制设计)
- [5. 子系统移植规格](#5-子系统移植规格)
- [6. 验证与质量工程](#6-验证与质量工程)
- [7. 实施路线图](#7-实施路线图)
- [8. 工程基础设施](#8-工程基础设施)
- [9. 安全、合规与运维](#9-安全合规与运维)
- [10. 风险登记](#10-风险登记)
- [11. 决策点](#11-决策点)
- [12. 验收标准](#12-验收标准)
- [附录](#附录)

---

## 0. 结论摘要

1. **技术可行**：两个 POC 已消除 Qt 蓝牙直连与 Windows 自绘窗口两个未知数；剩余未知数集中在
   Windows 平台层（WASAPI/MF、Shell/COM、剪贴板）与并发/生命周期重写，不在 Qt 本身。
2. **不应逐行直译**：v1.0 的 58 人日等价于把现有 21k 行按结构平移。现有代码有 5 个结构性缺陷
   （详见 §1）：1,604 行的 `AgentHost` 上帝对象、17 处 `_ = Task.Run(...)` 即发即忘、
   协议编解码 50 类型双 switch、手写 settings 键集、发送侧无服务质量（QoS）。
   直译会把这些缺陷一并带入 C++，而 C++ 没有 GC/async 运行时兜底，只会更难排障。
3. **正确目标是「三层兼容 + 内部重设计」**：
   - 线协议字节级不变（v1.12，50 个消息类型、78 组向量）；
   - 时序/会话行为不变（45ms 发送侧间隙 + 55ms 注入侧兜底、16ms 轴限频、5s/15s 心跳、退避表等，见附录 A）；
   - Android 端零改动；
   - 内部改为**单写者执行器 + 有界队列 + 分级发送 + 每会话服务实例**。
4. **最大风险是音频/COM，不是 UI**。必须在立项前做 4–6 人日 Phase-0 门禁（W0）：
   C++ WASAPI loopback + MF AAC 真编码、`IPolicyConfig` 路由接管/还原、Qt 剪贴板事件监听、
   Qt Widgets 的 UIA 可达性、windeployqt 干净机启动。任一不过，按下述回退方案处理（§7.4）。
5. **交付方式改为垂直切片**：M1（约第 6 周）就能用真平板控制 Qt Agent 的鼠标并直注中文；
   而不是像 v1.0 那样把首次端到端联调拖到 P3/P8。每阶段都有可演示物与退出闸门。
6. **估算**：熟手 **114–144 人日**（完整档，含新测试/CI/加固/发布），加 20% 未知缓冲
   **137–173 人日**；5 天/周约 **27–35 周（6–8 个月）**。含 Qt 学习曲线 ×1.6–1.8
   约 **219–311 人日**；3 天/周约 **17–24 个月**。若只求功能等价、暂缓硬化，可走
   **105–135 人日** 的 Parity-First 档（§7.2）。v1.0 的 58 人日只相当于直译内核，
   不含架构、差分测试、CI、打包与安全，不能作为承诺工期。
7. **已确认（2026-11-26）**：采用 **B 兼容重设计** + **先 10 天 Phase-0 门禁再全量**；
   C++20 + doctest/Qt Test + QJson 表驱动 + 协议混合；**仅便携 ZIP、版本 0.39.0**、
   Win10 19044 + Win11；.NET 冻结、配置 LocalAppData、无遥测、DPAPI、音频失败优先降级。
   完整结论见 §11。

---

## 1. v1.0 方案评审

### 1.1 做对的部分

| 项 | 评价 |
|----|------|
| 先做 POC 再立项 | ✅ 正确。RFCOMM 直连路径与 `WM_NCCALCSIZE/NCHITTEST` 配方是两个真正的不确定点，已被实测消除 |
| 技术选型 | ✅ 基本正确：Widgets + QSS、CNG、WASAPI/MF 原生、ViGEm 原生、windeployqt/LGPL 动态链接 |
| 阶段顺序 | ✅ 协议先行、音频靠后、UI 最后，方向正确 |
| 红线意识 | ✅ 提出「E2E 磨出的时序语义作为常量表整体搬运，禁止顺手优化」 |
| 风险登记 | ✅ R1–R9 覆盖了主要面，尤其 R1 音频与 R9 烂尾 |
| 诚实定位 | ✅ 明确「等价重建」，没有把重写包装成低成本升级 |

### 1.2 结构性缺口（按严重度）

| # | 缺口 | 证据 | 后果 |
|---|------|------|------|
| G1 | **上帝对象直译** | `AgentHost.cs` 1,604 行；36 处 `lock/volatile/Interlocked`；同时管重连、仲裁、UI 事件、音频、麦克风、剪贴板、任务栏、文件夹、文件、局域网 | C++ 版会成为 2,000+ 行、10+ 线程句柄的 `GodHost`；生命周期 bug 比 C# 更难定位 |
| G2 | **并发模型只给了映射表** | 65 个 `async` 方法、17 处 `_ = Task.Run(...)` 即发即忘、4 个裸 `Thread`；`ProtocolSession` 事件在 RX 线程触发，发送来自任意线程 | 直译会把「无主任务 + 重入 + 关闭竞态」带入 C++；没有 GC/同步上下文兜底，崩溃与卡死概率更高 |
| G3 | **协议编解码靠双 switch 手写** | `FrameCodec.cs` 1,355 行，50 个消息类型 × 编码/解码/校验；`Messages.cs` 51 个 `ProtocolMessage` record（含 Unknown） | 50 类型的长度/值域/保留位规则容易漂移；新增一个字段要改 4 处；缺少生成式单一事实源 |
| G4 | **没有差分验证** | 209 例是「现有实现的行为快照」，不是「新实现与旧实现等价」的证明 | 移植者会不自觉地把「以为的行为」写进测试；必须用 .NET 参考实现做 oracle 逐字节对拍 |
| G5 | **音频只有风险条目，没有门禁** | R1 写了「先行探针」，但 P0–P10 没有对应的 go/no-go 阶段与通过标准 | 音频若在 P7 才发现 C++ MF/WASAPI 行为差异，前面 7 个阶段的投入已无法回收 |
| G6 | **UI/UIA 只估了 8 人日** | WPF 1,594 行 XAML + 1,996 行 CS；7 个 `uia_*.ps1` 依赖 TabItem 的 `SelectionItemPattern`、AutomationId、DataGrid 结构 | Qt 自绘控件的 UIA 树与 WPF 差异大；8 人日不足，且没有 Phase-0 可达性探针 |
| G7 | **配置/密钥方案缺失** | `AgentSettings.Save` 是 30 行手写字符串拼接（#63.5 已知坑）；LAN token 以 base64 **明文**落盘 | 新增字段漏改 `Save` 会静默丢失；令牌可被同机任意进程读取 |
| G8 | **可观测性缺失** | `Log.cs` 34 行：控制台 + UTF-8 文件，无轮转、无级别过滤、无结构化字段、无崩溃转储 | 重构期最难的是排障；没有 dump/指标/诊断包，HIL 失败只能猜 |
| G9 | **发布/LGPL/签名只有一句** | D8 只写了「动态目录」；没有安装器、签名、升级、Qt 许可清单、杀软误报处理 | Qt 6 为 LGPLv3，合规义务比 LGPLv2.1 多；无签名的托盘程序易被 SmartScreen/杀软拦截 |
| G10 | **没有威胁模型** | 局域网 TCP 监听 `0.0.0.0`、令牌明文落盘、日志可能含设备名/路径 | 需要明确资产、攻击面、残余风险；至少做 DPAPI、日志脱敏、限流复核 |
| G11 | **首次端到端过晚** | P1 协议 → P2 LAN → P3 BT → P4–P7 平台 → P8 Host：第一条真实会话在第 8 阶段 | 集成风险后置；应把「协议 + BT + 基础输入」做成第一个垂直切片 |
| G12 | **估算没有区间/缓冲/关键路径** | 58 人日精确到个位，无置信区间；P9 UI 8 人日、P6 任务栏+文件夹 6 人日明显偏低 | 无法据此排期；也无法向自己解释「为什么第 10 周还没看到可运行物」 |

### 1.3 事实校正

| v1.0 表述 | 校正 |
|-----------|------|
| 「93 record」 | `Messages.cs` 为 51 个 `ProtocolMessage` record（50 个线上消息 + `UnknownMessage`） + 4 个辅助 record（`HotkeyStep`/`TaskbarItemInfo`/`FolderRootInfo`/`FolderEntryInfo`） + `ParsedFrame`；`MsgType` 为 **50 个消息类型**（含 0x40/0x41/0x50/0x51/0x52） |
| 「209 例」 | 准确：199 个 `[Fact]` + 10 个 `[Theory]`（38 组 `InlineData`） |
| 「POC 已验证」 | 仅验证 happy path：单次连接、握手、PING/PONG、吞吐。**未验证**重连、配对失败、音频并发、Qt 剪贴板、Qt UIA、Qt 托盘、windeployqt |
| 「音频 P7 风险最高」 | 正确，但还应加「Qt Bluetooth 的重连/错误路径」与「UIA 可达性」两项中高风险 |
| 「0.37.0 全部能力」 | 当前 PC 版本仍为 0.37.0；Android 0.38.0 的剪贴板内嵌列表是纯安卓 UI 变更，不涉及 PC 协议/代码 |
| 「Qt 6.8.3 LTS」 | 本机模块清单已核对：Widgets/Network/Bluetooth/Concurrent/Test/Svg 齐全；Multimedia 未安装，也不需要（音频走原生 WASAPI/MF） |
| 「C++17」 | 建议改为 **C++20**（`std::span`/`jthread`/designated initializers/concepts），不引入 C++23 依赖（自写 50 行 `Result` 替代 `std::expected`） |

### 1.4 评审结论

v1.0 是一份**合格的可行性备忘录**，但不是一份可执行的工程计划。它回答了「能不能做」，
没有回答「怎么保证做对、做完、可回退」。v2.0 保留其选型与 POC 结论，重写架构、并发、
验证、发布与估算五块。

---

## 2. 重构定位与目标

### 2.1 四条路线对比

| 路线 | 内容 | 工作量（熟手） | 优点 | 缺点 | 结论 |
|------|------|----------------|------|------|------|
| A 直译移植 | 按现有类 1:1 翻成 C++/Qt | 58–75 人日 | 最快看到等价物 | 保留 §1.2 全部结构缺陷；C++ 下更难排障 | 不推荐 |
| **B 兼容重设计** | **线协议/时序/UX 不变，内部架构重设计** | **114–144 人日** | 质量、可维护性、跨平台预留最好 | 周期长，需要纪律 | **推荐** |
| C 双栈并行 | Qt UI + .NET Core 子进程/IPC | 40–55 人日 | 避开音频/COM 重写 | 仍带 .NET 运行时；IPC/打包/生命周期复杂；违背立项动因 | 仅作应急回退 |
| D Avalonia/C# | 只换 UI 框架 | 25–35 人日 | 保留 17k 行 Core/Platform；跨平台 | 不解决 COM 互操作痛点（#54/#56/#57） | 若动因仅是 UI 则更优，但不符合本次目标 |

**推荐 B，并保留 C 作为音频门禁失败时的应急方案（仅音频走 sidecar，其余仍 Qt）。**

### 2.2 设计原则（不可妥协）

1. **协议是契约，不是实现细节**：`docs/protocol.md` 与 `test-vectors.json` 是唯一事实源；
   C++ 代码不得「顺手修正」任何字段布局、值域或保留位。
2. **行为等价由测试证明，不由代码相似证明**：以 .NET 0.37.0 为 oracle 做逐字节/逐状态差分。
3. **单写者原则**：每个可变状态只有一个线程写；跨线程只传消息，不共享可变对象。
4. **核心线程不阻塞**：文件、剪贴板、COM、Shell、音频、注入全部在工作线程；
   核心执行器单任务上限 2ms。
5. **所有异步都有归属**：禁止 detached thread / 即发即忘；每个任务可取消、可等待、可观测。
6. **错误是一等公民**：模块边界用 `Result<T, Error>`；异常只用于不可恢复（OOM/编程错误）。
7. **端口/适配器**：平台能力经窄接口注入；Core/Domain 不 `#include <windows.h>`。
8. **可观测性优先**：每个服务有状态、计数器、队列深度、最后错误；日志可脱敏、可轮转、可打包。
9. **配置/协议都版本化**：schema 版本 + 迁移 + 原子写 + 备份；旧文件可导入、可回退。
10. **UI 是状态的投影**：页面不直接调平台 API；所有命令经 AppController 投递到核心执行器。

### 2.3 目标与非目标

**目标**

- G1 功能等价：PC 0.37.0 全部能力（BT/LAN 双通道、注入、剪贴板文本/图片/快捷粘贴、文件互传、
  文件夹映射、音频镜像/驱动模式、麦克风、任务栏、托盘、CLI、防火墙）。
- G2 协议零变更：v1.12 帧格式、50 个消息类型、caps 16 位、LAN 认证前导/发现逐字节不变。
- G3 行为零回归：附录 A 的时序/上限/排序/过滤语义全部保持。
- G4 质量：209 个既有测试语义 1:1 可追溯；新增差分/模糊/集成/HIL 测试；
  核心模块行覆盖率 ≥80%，平台层关键路径 ≥60%。
- G5 部署：windeployqt 目录分发（LGPL 动态链接），体积 ≤60MB（不含调试符号），
  干净 Win10 19044 / Win11 冷启动可用。
- G6 可运维：结构化日志、崩溃转储、`--diag-bundle` 一键诊断、单实例激活。
- G7 可回退：阶段闸门 + 保留 .NET 0.37.0 发布包；Qt 版使用独立配置目录，不破坏旧配置。

**非目标（本版明确不做）**

- 不做 macOS/Linux 实现（只做端口抽象与编译隔离）。
- 不改 Android 任何产品代码/协议。
- 不新增产品功能（深色主题、自动更新、遥测、多 PC 同时连接、远程桌面等均不做）。
- 不做静态 Qt 单文件（LGPL 义务不划算）。
- 不引入 DI 容器、ORM、RPC 框架、QML。
- 不替换 ViGEmBus（驱动可用性作为动态 caps 处理）。
- 不重写 Android 端测试基础设施；HIL 复用现有 `adb` + `uia_*.ps1` 思路。

### 2.4 兼容性契约的四层

| 层 | 内容 | 验证方式 |
|----|------|----------|
| L1 线格式 | 帧头/长度/类型/seq/字段布局/UTF-8/分帧边界/未知类型丢弃 | 78 组向量 + 生成式往返 + 差分对拍 + fuzz |
| L2 时序 | 点按 55ms、HOTKEY_KEYS 30/50ms、轴 16ms 合并、心跳 5s/15s、退避 1/2/4/8/15/30s、音频 1024 样本节拍 | 假时钟单测 + 抓包/日志时序断言 + HIL |
| L3 会话 | HELLO→READY、early HELLO、版本不匹配 BYE(3)、LAN 抢占 BYE(5)、单会话仲裁、断线清理 | 状态机单测 + 假对端 + 真机 E2E |
| L4 体验 | 页面布局/文案/快捷键/托盘/标题栏/UIA 自动化 ID | 视觉走查 + UIA 脚本 + 截图基线 |

---

## 3. 目标架构

### 3.1 目录与模块

```text
pc/
├─ CMakeLists.txt / CMakePresets.json
├─ cmake/                        # 部署、警告、sanitizer、代码生成
├─ contract/                     # 行为契约（唯一事实源，见 §4.6/附录 A）
│  ├─ behavior-contract.yaml     # 常量/超时/上限/排序规则
│  ├─ protocol-schema.yaml       # 50 消息字段/方向/校验（可选生成）
│  └─ generated/contract_consts.h
├─ st_protocol/                  # 纯 C++20，零 Qt 依赖（可被 fake peer/工具复用）
│  ├─ constants.h  messages.h
│  ├─ codec.h/.cpp  frame_reader.h/.cpp  text_splitter.h/.cpp
│  └─ validation.h
├─ st_transport/                 # QtCore/QtNetwork/QtBluetooth
│  ├─ itransport.h  frame_writer.h/.cpp   # 分级 QoS（四车道）
│  ├─ rfcomm_transport.cpp  tcp_transport.cpp
│  ├─ lan_auth.cpp  lan_server.cpp  lan_discovery.cpp
│  └─ loopback_transport.cpp     # 测试/回放
├─ st_domain/                    # QtCore；只依赖协议与端口接口
│  ├─ session/  input/  clipboard/  files/  folders/  taskbar/  audio/  mic/  lan/
│  ├─ settings/  # schema 表驱动
│  └─ ports/     # IInjector/IClipboard/ITaskbarSource/IFolderSource/IAudio*/IGamepad/IFirewall/IClock
├─ st_platform/                  # Windows 实现
│  ├─ win/  input.cpp  clipboard.cpp  taskbar.cpp  folders.cpp
│  │        wasapi_capture.cpp  mf_aac.cpp  audio_router.cpp  mic_render.cpp
│  │        vigem.cpp  firewall.cpp  dpapi.cpp  single_instance.cpp  shell.cpp
│  └─ fake/                     # 单测替身
├─ st_host/                      # 组合根/AppController/托盘/崩溃处理/单实例
├─ st_ui/                        # Widgets：壳层、六页、模型、主题、可达性
├─ st_cli/                       # 控制台宿主 + 全部诊断/维护命令
├─ st_tests/                     # unit/integration/contract/fuzz
├─ tools/                        # e2e、probe、packaging、fake_phone
└─ resources/                    # qss/icons/translations/manifest/rc
```

**依赖规则（编译期强制）**

- `st_protocol` 不依赖 Qt；可被 `tools/fake_phone` 直接复用。
- `st_domain` 只依赖 `st_protocol` + `st_domain/ports` + QtCore；**禁止**包含 `<windows.h>`、
  `QtBluetooth`、`QtNetwork`、`QtWidgets`。
- `st_platform` 依赖 `st_domain/ports` + Windows SDK + QtGui（仅图像编解码）。
- `st_host` 依赖全部；`st_ui` 只依赖 `st_host` 暴露的 AppController 接口 + 设计系统。
- `st_tests` 可依赖任意层，但**禁止**把测试专用代码反向链接进产品二进制。

### 3.2 运行时拓扑

```text
┌─ UI thread ──────────────┐        ┌─ Core executor (single, serial) ─────────────┐
│ Widgets / models / tray  │  post  │ AppController / LinkArbiter / Session        │
│ 只读快照 + 命令          │ ─────► │ Input / Clipboard / Files / Folders /        │
│ 信号回投（queued）       │ ◄───── │ Taskbar / Audio / Mic / Lan 服务状态机       │
└──────────────────────────┘ signal └───────┬───────────────────┬──────────────────┘
                                            │ post result       │ send(msg, lane)
                                            ▼                   ▼
┌─ RX thread (per link) ─┐        ┌─ TX writer (per link) ─┐   ┌─ Worker threads ────────────┐
│ blocking read/parse    │ frame  │ priority queues:       │   │ clipboard msg-only window   │
│ → core.post(batch)     │ ─────► │ Control / Realtime /   │   │ taskbar STA (COM)           │
└────────────────────────┘        │ Interactive / Bulk     │   │ folder thumb/preview        │
                                  └───────────┬────────────┘   │ audio capture/encode        │
                                              │ write()        │ mic decode/render           │
                                              ▼                │ file IO / hash              │
                                         Transport             │ injection thread             │
                                                               └──────────────────────────────┘
```

### 3.3 线程清单与职责

| 线程 | 数量 | 职责 | 禁止 |
|------|------|------|------|
| UI | 1 | 绘制、输入、对话框、托盘 | 调平台 API、等锁、等网络、读大文件 |
| Core executor | 1 | 所有服务状态机、定时器、命令、会话编排 | 阻塞 >2ms、COM、Shell、磁盘 IO、`SendInput` |
| RX | 每链路 1 | 阻塞读帧、解析、批量投递 | 直接改服务状态、直接发帧 |
| TX writer | 每链路 1 | QoS 队列、`write()`、部分写续写、断开失败所有 pending | 直接调服务、读配置 |
| Clipboard | 1 | message-only 窗口、消息循环、读写剪贴板 | 调 UI/核心状态 |
| Taskbar STA | 1 | `EnumWindows`/Shell/COM、图标提取 | 每秒全量 COM（pinned 30s 缓存） |
| Folder worker | 2 | 缩略图/预览（Shell 调用可能阻塞） | 占 RX/core |
| Audio capture/encode | 1 | WASAPI loopback + MF AAC + 节拍 | 等待 UI/锁 |
| Mic decode/render | 1 | MF 解码 + WASAPI 渲染 + 抖动缓冲 | 等待 UI/锁 |
| Injection | 1 | `SendInput` 序列、TapKey 串行、文本批量 | 在 RX 线程阻塞 |
| File IO | 1（可选） | 落盘/哈希/重命名 | 占 core |
| Single-instance | 1（QLocalServer 事件驱动，无需裸线程） | 激活已有实例 | — |

**线程总数上限**：常态 8–10，音频/麦克风同时开 11–12。每个线程必须有名字、句柄、
`stop()` 与 `join(deadline)`；退出时打印未停止线程。

### 3.4 对象所有权与生命周期

- `AppController` 拥有 `SettingsStore`、`LogSink`、`LinkArbiter`、`Session`（0/1 个）。
- `Session` 拥有其全部服务（`unique_ptr`），会话结束按依赖逆序 `stop()`；
  **不再有** `_currentSession`、`_currentFileTransfer`、`_currentFolders` 这类全局指针。
- 服务只持有 `SessionContext&`（发送、定时、取消、日志、时钟），不持有 transport 具体类型。
- Qt 对象父子关系仅用于 UI；核心对象一律 `unique_ptr`/值语义，不用 `QObject` 父子做生命周期。
- 所有回调捕获 `weak_ptr`/`QPointer` 或显式 `Subscription`，析构时自动退订（杜绝悬空回调）。

### 3.5 核心数据流

**接收方向**：`RX` 读帧 → `st_protocol::decode` → 批量 `post` 到 core → 会话按类型分派 →
服务状态机 → 需要注入则投递到 injection thread / 需要回复则 `send`。
**发送方向**：服务构造 `Message` → `Session::send(msg, lane, completion)` → `FrameWriter` 入队 →
TX 线程按 QoS 取帧 → `write()` → 部分写则保留剩余 → 全部写完通知 completion → core 收到结果。
**UI 方向**：core 状态变化 → `AppController` 发信号（queued）→ ViewModel 更新属性/模型 →
页面重绘。UI 命令 → `AppController::post(command)` → core 执行 → 结果信号回投。

---

## 4. 关键机制设计

### 4.1 并发：单写者执行器 + 可注入时钟

v1.0 说「线程 + 队列」，但没有定义**谁拥有状态、谁等待谁、如何关闭**。v2.0 固定为：

```cpp
class CoreExecutor {
public:
    void post(Task task);                 // 任意线程；FIFO + 定时器堆
    void postAfter(ms delay, Task task);  // 定时器，可取消
    void run();                           // 核心线程主循环
    void stop();                          // 取消所有定时器，拒绝新任务，排空后退出
};
```

- **所有服务状态只在 core 线程读写**；没有 `std::mutex`。跨线程只投递消息。
- **定时器统一走 core 的定时器堆**，时钟接口 `IClock` 可注入假时钟；所有超时/去抖/节拍可单测。
- **异步结果**：worker 完成后 `post` 回 core，附带 `Result`；core 更新状态并发信号。
- **取消树**：`AppController → Session → Service → Worker` 每层持有 `CancellationToken`
  （自写轻量版或 `std::stop_token`），父取消自动取消子；关闭有 deadline（默认 3s），
  超时记录未退出线程并强制 `TerminateThread`（仅最后手段，记录 dump）。
- **即发即忘禁止**：所有任务返回 `TrackedTask`，可 `cancel()`/`wait()`；退出时统一 join。
  对应替换现有 17 处 `_ = Task.Run(...)`。

**为什么不做每服务一线程？** 服务之间有大量顺序约束（会话建立→服务启动→发送，
断开→服务停止→BYE），多线程会重新引入锁与顺序竞态；单 core + 明确工作线程是最小复杂度。

### 4.2 发送 QoS：四级车道 + 信用

POC 实测 `QBluetoothSocket::bytesToWrite()` 恒 0（Win32 后端同步直写），**不能靠 socket
缓冲水位做背压**。v1.0 只说了「自建有界队列」，没有定义调度；v2.0 定义如下：

| 车道 | 消息 | 策略 | 队列上限 |
|------|------|------|----------|
| Control | HELLO/READY/BYE/PONG/PING/ACK/STOP/LAN_INFO/ERROR | 严格优先，永不丢弃；队满返回 `Backpressured`，由服务延后重试（不回压 core） | 64 帧 |
| Realtime | AUDIO_DATA | 按节拍入队；若积压 >3 帧则丢最旧并重对时（保持现有「落后 >1 帧重对时」语义） | 128 帧 |
| Interactive | TASKBAR_ICON、FOLDER_THUMB/PREVIEW | 加权轮转（权重 2）；同 id 分帧不交错；新请求可覆盖旧请求 | 64 帧 / 256KiB |
| Bulk | FILE_DATA、CLIPBOARD_IMAGE/PASTE 分帧 | 信用式（初始 8 帧，ACK/写完回填）；队满返回 `Busy` 让服务等待/降速 | 128 帧 / 512KiB |

- 调度器：Control 绝对优先（但每轮最多连续 8 帧，防饿死）；其余按 4:2:1 加权轮转。
- **部分写**：`write()` 返回 n < len 时保留剩余，等待 `bytesWritten` 继续；绝不丢弃半帧。
- **断开**：所有 pending 完成回调收到 `Error::LinkDown`；服务据此清理，不等待超时。
- **指标**：每车道队列深度、等待时间 p50/p95、丢弃数、写阻塞次数；UI 状态页与 `--stats` 可见。
- **兼容性**：现有「文件互传/剪贴板图片期间音频挂起」的产品行为**保留**（0.26/0.30 语义），
  但 QoS 保证即使不挂起，Control/ACK 也不会被 Bulk 拖死。后续可评估取消挂起，需单独决策。

### 4.3 错误模型

```cpp
enum class ErrorCode {
    Ok, Cancelled, Timeout, LinkDown, Protocol, InvalidArgument, Busy, Denied,
    Unavailable, Io, ComFailure, Internal
};
struct Error { ErrorCode code; std::string context; int win32 = 0; };
template <class T> class Result { /* value or Error */ };
```

- 模块边界不抛异常；`decode` 返回 `Result<Message>`；`send` 返回 `SendStatus`。
- COM/Win32 失败保留 `HRESULT/GetLastError`，日志一行包含操作名与上下文。
- 协议错误分级：**可恢复**（未知类型丢弃、未知 presetId 忽略）vs **不可恢复**
  （长度越界、保留位非 0、载荷截断）→ 后者关闭链路由上层重连。
- 所有错误日志必须能回答：哪个会话、哪条链路、哪个服务、哪个消息 id/type、重试次数。

### 4.4 协议层：变体消息 + 统一读写器 + 校验表

**消息表示**

```cpp
struct Hello { uint16_t version; uint32_t caps; std::string name; };
using Message = std::variant<Hello, Ready, MouseMove, /* ... */ Unknown>;
struct ParsedFrame { uint8_t seq; Message message; };
```

**编解码**

- `PayloadReader`：`u8/u16/i16/u32/i64/bytes(n)/utf8(n)/hex16()`，越界返回 `Protocol`;
  统一错误带字段名与偏移。
- `PayloadWriter`：`put(...)`，编码前校验长度/值域；`encode(Message, seq) -> std::vector<uint8_t>`。
- 每个消息族一个 `encode_<family>/decode_<family>` 函数，集中在 `codec.cpp`；
  固定布局消息由 `validation_table` 驱动长度/值域检查，变长族（TEXT/FILE/FOLDER/TASKBAR_SYNC/
  LAN_INFO）用自定义函数。
- **为什么不完全 codegen**：50 类型中有 9 个变长/自定义布局（文件夹按字节装填、任务栏快照、
  LAN_INFO、TEXT 分帧等），纯生成器收益有限。折中：`contract/protocol-schema.yaml` 作为
  文档 + 生成「消息矩阵/长度表/向量测试骨架」；编码解码手写但共用读写器。若后期漂移严重，
  再把固定布局部分升级为生成式（D9）。
- **UTF-8 语义**：与 .NET 一致采用**宽松解码**（非法序列替换），但长度/截断按码点边界；
  不做严格校验，避免与 Android 行为分叉。
- **Unknown**：保留 type+payload，会话层丢弃并限频日志（同现有兼容规则）。
- **FrameReader**：增量缓冲，最大 4+4096 字节；返回 `NeedMore/Frame/Error`；
  帧边界 EOF = 正常断开，帧中途 EOF = 错误；payload 超限立即关闭。
- **序号**：`uint8_t` 自增回绕；仅用于排障，不参与可靠性。

**验收**：78 组向量逐字节；负例（截断/超长/保留位/值域）逐条；随机合法消息往返；
变异 payload fuzz 24h 无崩溃/无 OOM。

### 4.5 会话与链路生命周期

**App 状态机**（UI 可见）

```text
Idle → Connecting → Handshaking → Connected ⇄ Reconnecting → Stopped
                          └──────────────► Stopped
```

**链路仲裁**（保留现有语义）

- 局域网优先：LAN 认证成功 → `BeginLan` → 向 BT 发 BYE(5) → 取消 BT 尝试 → 等待 ≤2s →
  旧会话服务逆序停止 → 新 Session 建立。
- BT 兜底：LAN 断开 → 2s 后恢复 BT 循环；若 LAN 曾主动切换，`btFallback=true` 仅手动切回。
- 单会话：同一时刻只有一个 `Session`；用 generation token 防止旧清理覆盖新会话。
- **修复现有已知缺陷**：切换链路时显式收尾旧音频/麦克风/文件/文件夹/剪贴板（#74），
  不依赖旧 link 的 `onLinkClosed`。

**握手**

- 发 HELLO → 等对端 HELLO（5s）→ 版本校验 → 发 READY；
- **容忍早到 HELLO**（缓存最后一个 HELLO，握手时先消费）；
- 版本不匹配：BYE(3) 并关闭；
- caps 计算：基础位 + 动态位（ViGEm 就绪、MF 编码/解码可用、麦克风端点可用）。

**心跳**

- 仅 LAN：每 5s PING；>15s 无任何入站关闭；PONG RTT 每 6 次（≈30s）汇总一行。
- BT 不设应用层心跳（链路断开由 socket 事件驱动）。

**关闭顺序**

1. 停止接受新命令；2. 取消心跳/定时器；3. 停止数据服务（音频/麦克风/文件/文件夹/任务栏/剪贴板）；
4. 发 BYE（若链路仍可写，最多 200ms）；5. 关闭 writer（排空 Control 车道，丢弃 Bulk）；
6. 关闭 RX；7. join 所有 worker；8. 停 LAN server/discovery；9. 刷日志/写 dump。

### 4.6 配置、密钥与迁移

**路径**：`%LOCALAPPDATA%\SimpleTouch\Agent\`（settings.json / hotkeys.json /
audio-route-state.json / mic-route-state.json / logs/ / cache/ / crash/）。
支持 `--config-dir <path>` 覆盖（便携/测试）。

**首次启动迁移**：检测旧 `AppContext.BaseDirectory/config/`（.NET 版）→ 只读复制到新目录，
记录 `importedFrom` 与时间；**不删除旧文件**。这样回退 .NET 版不受影响。
Beta 期间 Qt 版始终使用新目录；GA 时提供「导入旧配置」按钮与备份。

**SettingsStore（表驱动）**

```cpp
struct FieldDef { const char* key; Type type; Default def; Validator validate; };
constexpr FieldDef kFields[] = { {"moveScale", Float, 1.0f, Range(0.1,3.0)}, ... };
```

- 加载：逐字段读取；缺失用默认；越界钳制；类型错误用默认并记 WARN；未知键保留在 `extra`。
- 保存：已知字段 + 未知键 + `schemaVersion: 2`，经 `QSaveFile` 原子写；保留 `.bak` 一份。
- **解决 #63.5**：新增字段只改表一行，Load/Save 自动同步；单测断言「加载→保存→再加载」逐字段相等。
- **密钥**：`lanPairedDevices[].token` 与 `lanPairCode` 用 DPAPI（`CryptProtectData`，
  entropy=`SimpleTouch.Agent.Secret.v1`）加密后 base64 存储；旧明文文件在加载时透明迁移。
- **热键**：`hotkeys.json` 保持现有 schema（presetId→{name,vk,mods,holdMs}）；校验失败保留旧表，
  支持「重新加载」。
- **旧格式兼容**：.NET 0.37.0 的 25 个键全部支持；`schemaVersion` 是新增键，旧版读取时忽略。

### 4.7 日志、指标、崩溃与诊断

**日志**

- 级别：Trace/Debug/Info/Warn/Error；默认 Info；`--log-level`。
- 格式：`HH:mm:ss.fff [LEVEL] [thread] [session] [domain] message | k=v...`
- 输出：UTF-8 文件 + UI 环形缓冲（最近 5,000 行）+ 控制台（CLI）；文件按 10MB × 5 轮转。
- 脱敏：永不记录剪贴板文本内容/图片字节、按键文本、token、配对码原文、完整文件内容；
  设备名/IP 可记录；路径记录但可被 `--redact-paths` 替换。
- 线程安全：无锁环形队列 + 单写线程；退出时 flush（deadline 1s）。

**指标**（UI 状态页 + `--stats` + 日志每 5s 一行）

- 链路：RX/TX 帧率、字节率、RTT p50/p95、重连次数、最后错误。
- 输入：move/s、axis/s、注入失败数、TapKey 队列深度。
- 音频/麦克风：帧率、欠载、丢弃、缓冲液位、路由状态。
- 文件/文件夹：吞吐、队列深度、缓存命中、Shell 调用耗时。
- 任务栏：轮询耗时、pinned 刷新耗时、COM 失败数。
- 进程：句柄数、线程数、工作集、CPU（每 30s）。

**崩溃与诊断**

- 未处理异常/SEH：`MiniDumpWriteDump`（MiniDumpNormal + 线程信息）到 `crash/`；
  记录最后 200 行日志与 App 状态；下次启动提示「上次异常退出」。
- `--diag-bundle <zip>`：日志（脱敏）、settings（token 已加密）、hotkeys、路由状态、
  系统信息（OS/CPU/内存/蓝牙适配器/音频端点/驱动版本）、进程指标、最近会话摘要。
- `--selftest`：协议向量、配置往返、端点探测、单实例、托盘可用性。

### 4.8 UI 架构（Qt Widgets）

- **壳层**：自绘 40px 标题栏（POC 配方）+ 左侧 200↔64 折叠导航 + `QStackedWidget` 六页；
  托盘 `QSystemTrayIcon`；单实例激活；窗口尺寸/位置/折叠状态持久化。
- **MVVM**：`AppController` 暴露 `Q_PROPERTY` 与信号；每页一个 `PageViewModel : QObject`；
  列表用 `QAbstractTableModel`（日志/历史/设备/热键/文件夹），避免一次性重建。
- **设计系统**：从 `Themes/Tokens.xaml` 提取语义令牌（颜色/间距/字号/圆角/图标几何）到
  `resources/theme/tokens.json` + QSS 生成；控件皮肤 `QProxyStyle`；图标用 `QtSvg` 或
  `QPainterPath`（与 WPF Path 几何一一对应）。
- **页面**（与 WPF 1:1）：连接（设备/连接方式/状态/对端/caps/启动/断开/诊断/重配对/
  LAN 卡片/防火墙/已配对设备）、设置（灵敏度/音频/麦克风/热键表/配置目录）、
  文件（发送/进度/历史/保存目录）、剪贴板（开关/上限/补推/记录/立即推送）、
  日志（实时/级别/清空/打开目录）、后续功能（占位）。
- **可达性**：每个可交互控件 `setObjectName()`（稳定的 AutomationId）+ `setAccessibleName()`；
  自绘控件实现 `QAccessibleInterface`；键盘 Tab 顺序、焦点环、高对比度；
  `QTabBar`/`QListView` 的 UIA 模式需 Phase-0 实测（见 §5.12）。
- **DPI**：Qt 6 自动高 DPI；自绘标题栏的 `WM_NCHITTEST` 用物理像素，需按
  `devicePixelRatio` 换算；100%/150%/200% 与多显示器走查。
- **主题**：本版只做 0.29.0 浅色主题（与 WPF 一致），不做深色（非目标）。
- **文案**：中文为主；所有字符串 `tr()`，为未来翻译留口；不改变既有按钮文案（UIA/肌肉记忆）。

### 4.9 安全设计摘要

- 资产：LAN 设备令牌（32B）、配对码、剪贴板内容、音频/麦克风、文件路径、按键。
- 主要威胁：同网段攻击者（暴力配对/重放/DoS）、同机低权限进程（读配置/令牌）、
  恶意手机应用（协议滥用）、日志泄露、未签名二进制被替换。
- 措施：PBKDF2 120k + HMAC + AES-GCM（沿用协议）、常量时间比较、每连接 nonce、
  配对失败 5 次/10min 限流、认证并发 ≤2、令牌/配对码 DPAPI、日志脱敏、
  LAN 仅私网/域防火墙规则、单实例命名管道 ACL、可执行文件默认禁止打开、路径沙箱、
  Authenticode 签名、LGPL 动态链接。
- 残余风险：LAN 无 TLS（协议约束，主动 MITM 可中继；需协议升级才能根治）、
  ViGEm 内核驱动第三方、Qt LTS 补丁滞后。详见 §9。

### 4.10 跨平台预留（不在本次实现）

- 端口接口按 macOS/Linux 能力设计：`IInputInjector`（CGEvent/uinput）、
  `IClipboard`（NSPasteboard/X11/Wayland）、`IAudio*`（CoreAudio/PipeWire）、
  `ITaskbarSource`（Dock/任务栏抽象，可为空实现）。
- `st_protocol`/`st_domain`/`st_host` 不含 `#ifdef _WIN32`；平台差异只在 `st_platform/*`。
- CI 暂不构建 macOS/Linux；但保持 `st_domain` 在 Linux 上可编译（无 Windows 头）作为架构守卫。

---

## 5. 子系统移植规格

> 每节格式：**源/规模 → 职责 → 必须保持 → C++ 设计 → 验证**。
> 「必须保持」项直接对应附录 A 的契约，不得「顺手优化」。

### 5.1 协议层（`st_protocol`）

- **源**：`Protocol/FrameCodec.cs` 1,355 + `Messages.cs` 205 + `ProtocolConsts.cs` 483 +
  `FrameReader.cs` 56 + `TextFrameSplitter.cs` 30；测试 `FrameCodecTests` 42 +
  `TextFrameSplitterTests` 5 + `ProtocolSessionTests` 1。
- **职责**：50 消息编解码、帧流解析、UTF-8 码点分帧、常量/枚举。
- **必须保持**：小端；len 仅 payload；上限 4096；seq u8；所有长度/值域/保留位校验；
  TEXT/CLIPBOARD_SET 按码点边界；未知类型丢弃；HELLO nameLen u8；LAN_INFO 布局。
- **C++ 设计**：§4.4；常量用 `constexpr`/`enum class`；`std::variant`；`Result`；
  不分配多余拷贝（数据帧一次拷贝到 `vector<uint8_t>`，文件块用 `span` 分块）。
- **验证**：78 向量；42+5 例等价；负例；往返；差分；fuzz。

### 5.2 蓝牙传输（`st_transport/rfcomm`）

- **源**：`WinRfcommTransport.cs` 161 + POC 619 行（直连路径）。
- **职责**：发现已配对设备、直连服务 UUID、帧读写、断开通知、重连。
- **必须保持**：服务 UUID/名称；PC 为 client；5s 握手；退避 1/2/4/8/15/30s；
  断线后自动重连；杀 App 后 200ms 内 `ReleaseAllKeys`（由会话层触发）。
- **C++ 设计**：
  - `QBluetoothLocalDevice::allDevices()` 取已配对；名称缺失时用
    `QBluetoothDeviceDiscoveryAgent::ClassicMethod` 补名（不进 SDP）；
  - `connectToService(address, uuid)` 直连；**不使用** `QBluetoothServiceDiscoveryAgent`；
  - RX 用 `QBluetoothSocket::readyRead` + 自建 `FrameReader`（在 socket 所属线程事件循环）；
  - TX 用 §4.2 writer；`bytesToWrite()` 不可作为背压依据；
  - 错误：`errorOccurred` + `errorString()`；断开与错误只上报一次（幂等）；
  - 进程单实例 + 残留进程检测（RFCOMM 单客户端）。
- **回退方案**：若 QtBluetooth 在重连/错误路径不稳定，实现 `Win32RfcommTransport`
  （`WSASocket(BTHPROTO_RFCOMM)` + `SOCKADDR_BTH`）作为同接口第二实现；不改上层。Phase-0
  只验证 Qt 路径，回退实现按需在 M1 后评估。
- **验证**：真机连接/断开/杀 App/蓝牙关开/适配器重启；重连 50 次；日志时序；吞吐 bench。

### 5.3 局域网传输（`st_transport/lan` + `st_domain/lan`）

- **源**：`LanServer.cs` 185 + `TcpTransport.cs` 106 + `LanAuth.cs` 378 +
  `LanDeviceBook.cs` 103 + `LanDiscoveryResponder.cs` 158 + `LanDiscoveryCodec.cs` 172 +
  `LanDiscoveryLimiter.cs` + `LanAddresses.cs` 55 + `LanPairingCode.cs`；测试 28 例。
- **职责**：TCP Server 47821、认证前导、令牌/配对、设备簿、UDP 发现 47820、LAN_INFO。
- **必须保持**：`STL1/STL0/STD1` 魔法；字段顺序；PBKDF2 120k；AES-GCM 封装；
  限流 5/10min；认证并发 ≤2；5s 前导超时；发现查询/应答布局；每源 5/s、全局 50/s；
  地址上限 4；名称 64B；`LAN_INFO` 仅在监听时带 port/地址。
- **C++ 设计**：
  - `QTcpServer` + 每连接 `LanAuthSession`；认证在独立小线程池（≤2）或 core 外的
    `QtConcurrent` 有界池，完成后把结果 post 回 core；
  - 密码学用 **CNG**：`BCryptDeriveKeyPBKDF2`、`BCryptCreateHash`/`BCryptHashData`（HMAC）、
    `BCryptEncrypt`（AES-GCM）；封装 `Crypto` 端口，单测用 `lan-auth-vectors.json`；
  - 设备簿：内存 + settings 持久化；token DPAPI；`Touch` 更新 lastSeen；
  - 发现：`QUdpSocket` 绑定 47820，解析/应答，限流器；日志按来源+状态节流；
  - LAN_INFO：地址用 `QNetworkInterface` 枚举 IPv4，排序/过滤与 .NET `LanAddresses` 一致；
  - 仲裁接口见 §4.5。
- **验证**：LAN 认证向量；配对/令牌/失败/限流/忙；发现畸形样本；跨端 E2E；
  防火墙规则；端口占用；双 PC 发现（如条件允许）。

### 5.4 输入注入（`st_platform/win/input` + `st_domain/input`）

- **源**：`WindowsInputInjector.cs` 287 + `ViGEmGamepad.cs` 176 + `AgentHost` 分派段；
  测试 `HotkeyMapTests` 3 + 手写 E2E 断言（GetAsyncKeyState/XInput）。
- **职责**：鼠标移动/按键/滚轮、HID→VK、修饰键、Unicode 文本、TapKey、热键映射、
  手柄 tap/btn/axis、断线释放。
- **必须保持**：`SendInput`；HID usage 表；媒体键**扫描码路由**（E0 前缀，0xAD→0x20/
  0xAF→0x30/0xB0→0x2E/0xB1→0x10/0xB2→0x19/0xB3→0x22/0xB4→0x24）；TapKey 串行化；
  鼠标 down→up 最小 55ms；HOTKEY_KEYS 30ms hold/50ms 步间；修饰键计数 0↔1 注入；
  `ReleaseAllKeys`/`ReleaseAllGamepad`；手柄 LT/RT 数字按压；ViGEm 构造期不读 UserIndex。
- **C++ 设计**：
  - 独立 injection 线程 + 命令队列（`InjectCommand` 变体）；RX/core 只入队，不阻塞；
  - `SendInput` 用 `std::array<INPUT,N>`，确保 `cbSize=sizeof(INPUT)`（x64 40B）；
    失败记录 `GetLastError` 与返回数；
  - `TapKey` 在注入线程内串行（无需锁）；hold 用条件变量/定时；
  - 文本按 UTF-16 码元批量，限制单批（如 4,096 码元）避免超大数组；
  - 手柄用 ViGEmClient 原生库；`Connect()` 后不读 `UserIndex`；`AutoSubmitReport` 语义保持；
  - 热键表解析/校验在 domain；注入器只执行。
- **验证**：`GetAsyncKeyState`/`XInputGetState` 轮询（25ms/15ms）；媒体键扫描码；
  连发吞步；断线复位 200ms；中文/emoji 直注；管理员窗口 UIPI 失败仅日志。

### 5.5 剪贴板（`st_platform/win/clipboard` + `st_domain/clipboard`）

- **源**：`WindowsClipboard.cs` 597 + `GdiPng.cs` 234 + `ClipboardSyncService.cs` 532 +
  `ClipboardPasteReceiver.cs` 194；测试 6+15+11=32 例。
- **职责**：监听文本/图片、推送队列（latest-wins）、图片分帧/ACK、手机→PC 文本、
  快捷粘贴（文本/图片）、防回环、监听降级。
- **必须保持**：文本优先读取；注册格式 `"PNG"` 优先；`CF_DIB` 回退；32bpp alpha 全 0
  强制不透明；bottom-up 翻转；`OpenClipboard` 自旋 ~200ms；50ms 去抖；
  `WM_CLIPBOARDUPDATE` 失败降级 250ms 轮询；推送单队列串行；图片 4MiB/4087B；
  粘贴文本 512KiB/图片 4MiB/4086B；Ctrl+V（VK 0x56）hold 30ms；ACK 结果码；
  程序化写入指纹登记防回环；单 id 一次 ACK（禁用时）。
- **C++ 设计**：
  - 专用剪贴板线程：`CreateWindowEx(HWND_MESSAGE)` + `AddClipboardFormatListener` +
    `GetMessage` 循环；窗口创建失败 → `QTimer` 250ms 轮询；
  - 读：`CF_UNICODETEXT` → 注册格式 `"PNG"` 裸字节 → `CF_DIB` → `QImage`；
    `CF_DIBV5` 仅作为后续增强（先做差异验证，不改变首发语义）；不用 GDI+；
  - 写：`QImage` → DIB（32bpp，alpha 处理） + 注册 `"PNG"` 原始字节；
    `GlobalAlloc(GMEM_MOVEABLE)` + `SetClipboardData`；失败重试/结果码；
  - 防回环：`EchoRegistry`（kind+hash+head/tail+time），程序化写入前登记；
  - 推送：domain 单消费者队列 + latest-wins；图片传输中不切半张；ACK 状态机；
  - 快捷粘贴：同一串行工作项「写剪贴板→Ctrl+V→ACK」；新 id 到达旧半包 ACK4；
  - 图片编解码：`QImage` PNG/JPEG；DIB 纯函数可单测（移植 6 例）。
- **验证**：DIB 6 例；推送 15 例；粘贴 11 例；真机文本/图片双向；回环；剪贴板占用；
  事件/轮询两种模式；大图 4MiB 分帧不交错。

### 5.6 文件互传（`st_domain/files`）

- **源**：`FileTransferManager.cs` 668；测试 17 例。
- **职责**：发送预哈希→OFFER→ACCEPT(5s)→DATA→RESULT(30s)；接收流式落盘+边写边哈希；
  取消/超时/重名/半成品清理；单传输并发。
- **必须保持**：tid u8；name ≤255B 消毒（剥离目录/非法字符/码点截断/空回退 `file`）；
  chunk 4095B；SHA-256；进度 32KiB；`.stpart` + 成功后 `Move`；重名 `name (n).ext`；
  OFFER 5s/ RESULT 30s；启动清残留 `.stpart`；单传输并发（Busy）。
- **C++ 设计**：状态机（Idle/Offering/WaitingAccept/Sending/Receiving/Completed/Failed/
  Cancelled）；`QFile` + `QCryptographicHash::Sha256`（增量）；文件 IO 在工作线程，
  状态更新 post core；发送走 Bulk 车道 + 信用；接收保持现有「顺序写 + 关闭时 flush」语义，
  **不**对每块 `fsync`（避免把链路吞吐拖成磁盘延迟）；路径解析/唯一化纯函数。
- **验证**：17 例等价；环回 fake transport；SHA 不一致/大小不符/IO 错误；取消；
  断线清理；真机 1MB/21MB/中文/emoji 文件名。

### 5.7 文件夹映射（`st_domain/folders` + `st_platform/win/folders`）

- **源**：`FolderPathPolicy.cs` 264 + `FolderConfigSanitizer.cs` 54 + `FolderIdentity.cs` +
  `FolderText.cs` 133 + `WindowsFolderService.cs` 529；测试 15 例。
- **职责**：共享根快照、只读列表、动作（OPEN/REVEAL/DOWNLOAD/OPEN_FOLDER）、缩略图、
  预览（图片/文本）。
- **必须保持**：rootId=MD5(规范化小写完整路径) 前 16B；thumbId=MD5(path|size|mtime) 前 16B；
  相对路径规则（拒绝绝对/盘符/ADS/`..`/空段/尾部空格或点/段 >255/深度 >16/字节 >1024）；
  root 内逐段拒绝 reparse point；枚举跳过 hidden/system/reparse；目录优先、名称
  OrdinalIgnoreCase 再 Ordinal；≤5000 截断；每帧 ≤200 且按字节装填（头 26B，条目 30+name）；
  缩略图 128px PNG ≤512KiB/分块 4079B；预览图片 1280px JPEG q80 ≤2MiB、文本严格 UTF-8
  ≤128KiB、分块 4088B；latest-wins；单 worker；可执行文件默认拒绝 OPEN；
  DOWNLOAD 复用 FILE_OFFER。
- **C++ 设计**：`FolderPathPolicy` 纯函数（`QFileInfo::canonicalFilePath` + 段级 reparse 检查）；
  `QDir`/`std::filesystem` 枚举；`QImage`/`QImageReader` 缩放+JPEG；Shell 缩略图用
  `IShellItemImageFactory`（见 5.8 的图像管线复用）；worker 线程 + 有界队列（缩略图 64/预览 4）；
  缓存 `thumbId→bytes` + 负缓存；请求 id/generation latest-wins。
- **验证**：15 例等价；路径逃逸/junction；排序/过滤/分页边界；缩略图/预览；
  真机 1MB 下载 SHA；21MB 确认弹层；热推送。

### 5.8 任务栏镜像（`st_platform/win/taskbar` + `st_domain/taskbar`）

- **源**：`WindowsTaskbarService.cs` 849 + `TaskbarSnapshot.cs` 56；测试 4 例。
- **职责**：1s 快照（窗口+固定项+z 序）、diff 全量 SYNC、ACTIVATE/CLOSE/LAUNCH、
  图标拉取（PNG 分帧）。
- **必须保持**：过滤规则（可见/无 owner/非 toolwindow/非 cloaked/非空标题/排除 shell 类）；
  UWP 经 `ApplicationFrameWindow` 子窗口 pid 解析 AUMID；固定项 `User Pinned\TaskBar\*.lnk`
  解析（`GetIDList→SHGetPathFromIDListW`，绕开字符串出参）；pinned 30s 降频；
  条目上限 32；标题 60B 码点截断；iconId=MD5(小写规范化身份) 16B hex；icon chunk 4079B；
  id 校验∈当前快照；ACTIVATE 语义（前台→最小化、最小化→恢复+前台、后台→前台+AttachThreadInput）；
  CLOSE=PostMessage WM_CLOSE；LAUNCH=ShellExecute .lnk；z 序即 dock 顺序。
- **C++ 设计**：
  - 专用 STA 线程（`CoInitializeEx(COINIT_APARTMENTTHREADED)`）；`EnumWindows` +
    `DwmGetWindowAttribute(DWMWA_CLOAKED)`；`GetWindowLong`/owner/class/title；
  - UWP：`SHGetPropertyStoreForWindow` 读 `PKEY_AppUserModel_ID`，失败再走子窗口 pid；
  - 固定项：`IShellLinkW` + `IPersistFile::Load` + `GetIDList` + `SHGetPathFromIDListW`；
  - 图标：`SHCreateItemFromParsingName` + `IShellItemImageFactory::GetImage(64×64, ICONONLY)`
    → `GetDIBits`（bottom-up/alpha 修正）→ `QImage` → PNG（不再用 GDI+，消除 GDI+ 进程单例坑）；
  - 缓存：`iconId→PNG`、失败负缓存；`pinned` 30s；单轮 >5s 告警；
  - 动作：`AttachThreadInput` 前台锁；`PostMessage`；`ShellExecuteW`；
  - 失败一律 `Result`，不让 COM 异常穿透线程。
- **验证**：4 例快照 diff；SYNC 21 项；图标 19 项；四类动作；UWP 图标；pinned 未运行；
  前台/最小化状态；z 序重排；COM 阻塞降频。

### 5.9 音频镜像（`st_platform/win/audio` + `st_domain/audio`）

- **源**：`AudioInterop.cs` 524 + `WasapiLoopbackCapture.cs` 163 + `AacEncoder.cs` 265 +
  `AudioStreamService.cs` 456 + `AudioEndpointManager.cs` 433 + `AudioOutputRouter.cs` 294；
  测试 16+9+1=26 例（含真 MF 编码）。
- **职责**：WASAPI loopback 采集（默认/指定端点）→ MF AAC-LC 编码 → 1024 样本/帧按节拍推送；
  镜像/驱动两种路由；文件/剪贴板大块传输时挂起/恢复；崩溃后恢复默认输出；麦克风回环防护。
- **必须保持**：AAC-LC、ASC 推导、CFG 字段；1024 样本；46–47 帧/s@48k；帧数据 ≤4095；
  环形缓冲 2 帧余量+丢最旧；落后 >1 帧重对时；STOP 1/2/3；互斥语义（`_resumeAfterBusy` 的三条规则）；
  驱动模式三态防呆（先落盘→只在默认仍是虚拟端点时还原→互传挂起不还原）；
  `ProbeAvailability` 决定 caps。
- **C++ 设计**：**Phase-0 门禁**（§7.4）先证明：
  - `IAudioClient` loopback（轮询模式；事件模式不作为依赖）读 float32/int16/extensible；
  - `MFTEnumEx` AAC 编码器 + `IMFTransform` 输入 PCM/输出 AAC；ASC 生成与 .NET 一致；
  - `IPolicyConfig`（CLSID/IID/vtable 从本机 SDK/注册表核对）切换默认端点；失败不崩；
  - 编码线程按 `std::chrono` 节拍；`PcmRing` 无锁（单线程生产/消费在 audio 线程内）；
  - 路由状态 `audio-route-state.json` 原子写；启动 `RecoverStaleRoute`；
  - 采集端点变化/设备移除 → STOP(2) + 日志，不自动重启（保持现有语义）；
  - 大块传输挂起由 domain 协调，音频线程只收到 `pause/resume` 命令。
- **验证**：真编码 1s 46 帧；ASC/CFG 字段；驱动模式接管/还原/强杀恢复；镜像模式；
  文件互传挂起/恢复；剪贴板图片挂起；麦克风冲突拒绝；8h 稳定性；CPU/内存。
- **回退**：若 Phase-0 失败，Qt 版首发放弃 AUDIO/MIC caps（手机端自动灰显），
  音频继续由 .NET 0.37.0 提供；或采用路线 C 的音频 sidecar。不得在门禁未过时进入 M5。

### 5.10 麦克风输入（`st_platform/win/mic` + `st_domain/mic`）

- **源**：`MicStreamService.cs` 538 + `MicInputRouter.cs` 209 + `WasapiRenderClient.cs` 294 +
  `AacDecoder.cs` 428；测试 14 例。
- **职责**：手机 AAC-LC → MF 解码 → WASAPI 渲染到虚拟声卡播放端点；默认录音接管/还原；
  抖动缓冲；回环守卫；STAT 回报。
- **必须保持**：ASC 布局（12B HEAACWAVEINFO + ASC）；每帧新建 `IMFSample`/`IMemoryBuffer`
  （解码器不复用输出样本）；队列 32 帧、目标 100ms、上限 180ms、5ms 循环；
  CFG 3s 超时；STOP 1/2/3/4；端点五级配对（用户指定→同名→Input/Output 互换→厂商关键词→null）；
  接管三态防呆；回环双向拒绝；启动恢复。
- **C++ 设计**：MF 解码线程 + 环形 PCM 队列 + WASAPI 渲染线程（共享模式，事件/轮询按 Phase-0）；
  端点配对纯函数（移植 8 例）；`MicInputRouter` 状态文件；`IMFSample` 每帧新建；
  统计每秒回报；设备移除 → STOP(2)+还原。
- **验证**：14 例；1kHz 声学闭环 RMS/过零；46–53 帧/s；接管/还原/强杀；息屏 15s；
  与音频并发；回环拒绝。

### 5.11 Host / 会话编排（`st_host` + `st_domain/session`）

- **源**：`AgentHost.cs` 1,604 + `SessionArbiter.cs` 45 + `ProtocolSession.cs` 108。
- **职责**：AppController、重连循环、LAN/BT 仲裁、服务装配、设置/热键热重载、状态上报。
- **必须保持**：UI 状态枚举与文案；退避表；LAN 优先/抢占/BYE(5)/2s 等待；单会话；
  握手/心跳；服务启动/停止顺序；设置即时生效项；托盘通知时机。
- **C++ 设计**：§3.4/§4.5；`AppController` 不再直接持有每个服务，改为 `Session` 组合；
  `AppState`/`PeerInfo`/`LanStatus` 作为值对象发信号；所有服务构造注入 `SessionContext`。
- **验证**：SessionArbiter 3 例；状态机表驱动测试；假对端全事件路径；真机切换/重连。

### 5.12 UI / 托盘 / 单实例 / 防火墙 / CLI

- **源**：`MainWindow.xaml` 136 + 6 Views XAML 1,458 + `MainViewModel.cs` 1,644 +
  `TrayIconService.cs` 80 + `Program.cs` 460 + `WindowsFirewall.cs` 188；UIA 脚本 7 个。
- **职责**：六页 UI、托盘、单实例、防火墙规则、CLI/诊断。
- **必须保持**：页面/文案/按钮/字段；侧栏折叠 200↔64；自绘标题栏 Aero Snap/最大化；
  托盘菜单/气泡；`--list/--diag/--repair/--ping/--send/--audio-route/--mic-route/--mic-record/
  --firewall-*/--list-lan-devices/--remove-lan-device/--forget-lan/--transport/--lan-port/
  --pair-code/--no-lan-discovery` 的参数与退出码；UIA 自动化 ID/模式（尽最大可能）。
- **C++ 设计**：
  - Widgets + QSS；`QStackedWidget` + 自定义导航；`QTabBar`/`QListView` 的 UIA 模式
    Phase-0 实测；自绘控件补 `QAccessibleInterface`；
  - 托盘：`QSystemTrayIcon` + `QMenu`；双击显示；气泡 `showMessage`；
  - 单实例：`QLocalServer` 名字含用户 SID；`--firewall-add` 在单实例检查**之前**处理
    （#75）；提权用 `ShellExecuteEx("runas")`；
  - 防火墙：`netsh advfirewall` 规则名/端口/`profile=private,domain`；查询用退出码；
  - CLI：`QCommandLineParser` 但保留原始参数顺序/取值规则（值参先摘除再解析设备名）；
  - UIA：建立「旧 AutomationId → Qt objectName」映射表；脚本重建；PS 存 UTF-8 BOM；
  - 日志页：环形缓冲模型，批量刷新（避免逐行重绘）。
- **验证**：UIA 全链路（切页/折叠/点击启动连接/读 DataGrid/下拉选择）；Aero Snap/最大化/
  多 DPI 人工走查；托盘；单实例；防火墙 UAC；CLI 退出码；干净机冒烟。

### 5.13 探针与工具（`tools/`）

- 保留并移植：`mf_probe`、`mic_probe`、`policy_probe`、`lan_probe`、`lan_busy_probe`、
  `clip_img.ps1`、`uia_*.ps1`。
- 新增：`fake_phone`（C++/Python，按 §6.4）、`frame_trace` 工具（读/写 trace）、
  `bench`（RTT/吞吐/QoS 压力）、`e2e_runner`（统一场景/报告）。
- 工具与产品共用 `st_protocol`，保证向量与实现同源。

---

## 6. 验证与质量工程

> v1.0 的验收是「209 例等价 + E2E 重跑」。这只能证明「测试写完了」，不能证明「行为等价」。
> v2.0 增加**差分 oracle、协议模糊、假对端、故障注入、性能基线**五类证据。

### 6.1 测试金字塔与门禁

| 层 | 内容 | 规模目标 | 运行时机 | 门禁 |
|----|------|----------|----------|------|
| L0 静态 | `/W4 /WX`、clang-tidy、MSVC `/analyze`、clang-format | 0 警告 | 每次提交 | 阻断合并 |
| L1 单元 | 协议/配置/策略/状态机/纯函数（doctest） | ≥209 等价 + ≥100 新增 | 每次提交（<5 min） | 阻断合并 |
| L2 契约 | 78 向量、负例、往返、变异、差分 | 全绿 + fuzz 24h | 每晚 | 阻断里程碑 |
| L3 集成 | Loopback/FakePhone、全事件路径、会话切换 | ≥40 场景 | 每次提交/每晚 | 阻断里程碑 |
| L4 HIL | 真平板 + 真适配器 + 真音频设备 | ≥20 场景（§6.6） | 每晚/发布前 | 阻断发布 |
| L5 性能/浸泡 | 吞吐/延迟/8h/50 次重连/故障注入 | 基线不回退 >10% | 每周/发布前 | 阻断发布 |

### 6.2 209 例等价映射

| 源测试文件 | 方法数 | Qt 目标 | 类型 |
|------------|-------:|---------|------|
| FrameCodecTests | 42 | `protocol/codec_vectors_test` | 单元/契约 |
| TextFrameSplitterTests | 5 | `protocol/text_splitter_test` | 单元 |
| ProtocolSessionTests | 1 | `domain/session_test` | 单元 |
| AgentSettingsTests | 13 | `domain/settings_test` | 单元 |
| LanSettingsTests | 4 | `domain/settings_lan_test` | 单元 |
| HotkeyMapTests | 3 | `domain/hotkeys_test` | 单元 |
| FileTransferTests | 17 | `domain/files_test` | 单元（Loopback） |
| FolderTests | 15 | `domain/folders_policy_test` | 单元 |
| ClipboardSyncServiceTests | 15 | `domain/clipboard_sync_test` | 单元（Fake send） |
| ClipboardPasteReceiverTests | 11 | `domain/clipboard_paste_test` | 单元 |
| ClipboardDibTests | 6 | `platform/clipboard_dib_test` | 平台纯函数 |
| GdiPngTests | 4 | `platform/image_codec_test` | 平台纯函数（改 QImage/WIC） |
| AudioStreamServiceTests | 9 | `platform/audio_encode_test` | 集成（真 MF） |
| AudioStreamServiceMutexTests | 1 | `domain/audio_mutex_test` | 单元（假服务） |
| AudioDriverModeTests | 16 | `platform/audio_route_test` | 单元（纯策略）+ 集成 |
| MicInputTests | 14 | `platform/mic_test` | 单元（配对纯函数）+ 集成 |
| TaskbarSnapshotTests | 4 | `domain/taskbar_snapshot_test` | 单元 |
| LanAuthTests | 3 | `transport/lan_auth_test` | 单元（向量） |
| LanAddressesTests | 2 | `transport/lan_addresses_test` | 单元 |
| LanDeviceBookTests | 5 | `domain/lan_device_book_test` | 单元 |
| LanDiscoveryTests | 8 | `transport/lan_discovery_test` | 单元 |
| LanServerTests | 6 | `transport/lan_server_test` | 集成（回环 TCP） |
| SessionArbiterTests | 3 | `domain/arbiter_test` | 单元 |
| WindowsFirewallTests | 2 | `platform/firewall_test` | 单元（字符串/退出码） |
| **合计** | **209** | | |

**规则**：每个旧测试方法在新仓库有同名或注释标注的对应项（`// ported from <file>#<method>`），
便于审计；允许拆分/合并，但必须在映射表中登记。新增行为（QoS、配置迁移、DPAPI、崩溃转储、
UIA 桥）必须有新测试，不复用旧编号。

### 6.3 协议契约测试

1. **向量**：`test-vectors.json` 78 组逐字节；`lan-auth-vectors.json`、
   `lan-discovery-vectors.json` 同源加载。
2. **负例**：每个消息族的截断/超长/保留位/值域/UTF-8 长度；错误码与「关闭/丢弃」决策。
3. **往返**：所有合法消息构造 → encode → decode → 字段相等；边界值（0/最大/最小/负数）。
4. **变异**：对合法帧随机翻转 1–4 字节，解码器必须返回错误或 Unknown，不得崩溃/超时。
5. **模糊**：libFuzzer（clang-cl）喂 `FrameCodec::decode` 与 `FrameReader`；语料=向量+抓包；
   每晚 30 min，发布前 24h；发现即修。
6. **确定性**：同一输入多次编码字节一致；不依赖本地化/时间/随机。

### 6.4 差分 oracle（.NET 0.37.0）

这是 v2.0 最重要的新增验证手段：

- 给 .NET 参考实现加**仅测试用**的 `--trace-frames <file>`（或环境变量开关），记录
  `monotonic_ms,direction,hex`；不改变产品行为。允许对 `pc/` 做这一处 test-only 补丁。
- Qt 实现同样的 trace 输出；两侧跑同一脚本/同一 fake peer，比较：
  - 编码字节（相同消息构造）；
  - 解码结果（相同帧流，含 Unknown/错误）；
  - 状态日志（忽略时间戳/线程名，按语义事件序列比较）；
  - 断线/超时/重连决策序列（用同一假时钟或容差窗口）。
- **语料生成**：`tools/gen_corpus` 按 schema 生成全类型边界值消息 + 随机组合；再加上
  HIL 抓到的真实会话 trace。语料入库（`st_tests/corpus/`），版本化。
- **不允许**用「Qt 实现自己生成期望值」；oracle 必须是独立的 .NET/Kotlin 侧。

### 6.5 集成测试：FakePhone + Loopback

- `tools/fake_phone`（复用 `st_protocol`）：
  - 实现 HELLO/READY/PING/PONG/ACK/BYE 与剧本 DSL（YAML/JSON）；
  - 可注入：延迟、乱序、半包、粘包、超长、未知类型、突然断开、慢读（背压）；
  - 可通过 TCP 连接 Qt Agent（LAN），RFCOMM 用真机或第二适配器（HIL）。
- `LoopbackTransport`：进程内双端，直接对接 `FileTransfer/Clipboard/Folder` 状态机，
  用于 209 例中的环回场景（替代 C# `RecordingTransport`）。
- **场景库**（≥40）：握手早到 HELLO、版本不匹配、BYE 各 reason、心跳超时、LAN 抢占、
  BT 兜底、文件 5s/30s 超时、剪贴板 latest-wins、图片分帧交错、任务栏图标分帧、
  文件夹 latest-wins、音频挂起/恢复、断线释放按键、进程被杀、配置损坏。

### 6.6 HIL 矩阵与场景

| 维度 | 取值 |
|------|------|
| OS | Win10 21H2 19044、Win11 23H2/24H2（至少两套） |
| 蓝牙 | 板载 Realtek、Intel、USB dongle（至少两种） |
| 平板 | Xiaomi Pad 5 Pro / Android 11（现有）；条件允许加一台 Android 13 |
| 网络 | WiFi 2.4GHz、5GHz、手机热点、以太网；AP 隔离/多网卡 |
| 音频 | VB-CABLE 已装/未装；ViGEmBus 已装/未装；MF 可用/N 版（VM 模拟） |
| 显示 | 100%/150%/200% DPI；单/双显示器 |
| 输入 | 触摸板、键盘、中文/emoji、手柄、媒体键、旋转编码器事件 |

**场景清单（最低）**

| # | 场景 | 断言 |
|---|------|------|
| E1 | BT 首次连接/握手/caps | 日志 `连接通道:蓝牙`，caps 位与能力一致 |
| E2 | 触摸板 move/click/scroll | move/s 基线；点按 55ms；无卡键 |
| E3 | 中文/emoji 直注 | 文本逐字一致（含代理对） |
| E4 | 快捷键 presets/自定义键序 | `GetAsyncKeyState` 时序；媒体键扫描码 |
| E5 | 手柄 tap/btn/axis | `XInputGetState` 状态；断线复位 |
| E6 | 剪贴板文本/图片双向 | 179ms 级推送；PNG 指纹不回流 |
| E7 | 快捷粘贴文本/图片 | 写剪贴板→Ctrl+V→ACK；大图 4MiB |
| E8 | 文件互传 | SHA 一致；取消；超时；重名；`.stpart` 清理 |
| E9 | 文件夹 | 列表/预览/缩略图/下载/OPEN/拒绝可执行 |
| E10 | 任务栏 | SYNC 21 项；19 图标；ACTIVATE/CLOSE/LAUNCH |
| E11 | 音频镜像 | 46–47 帧/s；互斥挂起/恢复；STOP |
| E12 | 驱动模式 | 接管/还原；强杀恢复；默认已是虚拟端点不写状态 |
| E13 | 麦克风 | 46–53 帧/s；1kHz RMS；接管/还原；回环拒绝 |
| E14 | 音频+麦克风并发 | 双向不啸叫；CPU/内存 |
| E15 | LAN 配对/令牌/发现 | 配对码/设备簿/60s 扫描/CLIENT_KNOWN |
| E16 | LAN 抢占 BT | BYE(5) → 2s → 新会话；旧服务收尾 |
| E17 | LAN 断开 BT 兜底 | 2s 后 BT 重连；`btFallback` 语义 |
| E18 | 杀 App/杀 Agent | 200ms 释放键/轴；自动重连 |
| E19 | 蓝牙关开/适配器移除 | 退避；恢复后连接 |
| E20 | 8h 浸泡 + 50 次重连 | 内存/句柄无增长；无崩溃；音频稳定 |
| E21 | 干净机 windeployqt | 冷启动；托盘；无缺失 DLL；体积 |
| E22 | UIA 全链路 | 切页/折叠/启动/读表/下拉 |
| E23 | Aero Snap/多 DPI | 拖拽分屏/最大化/双击/边框 |
| E24 | 配置迁移/回退 | 旧 settings 导入；DPAPI；回退 .NET 可读 |
| E25 | 故障注入 | 慢读/断链/剪贴板占用/设备移除/磁盘满 |

**执行纪律**（沿用仓库经验）：E2E 前备份/恢复平板 `files/`；`force-stop` 后 `am start`；
PS 脚本 UTF-8 BOM；adb 路径 `MSYS_NO_PATHCONV=1`；截图坐标以 PNG 实际尺寸/dump 为准；
UIA 脚本与 adb 脚本分别产出 JUnit/JSON 报告；失败保留日志/截图/trace。

### 6.7 性能与稳定性基线

| 指标 | 基线/目标 |
|------|-----------|
| 冷启动 | 托盘可见 <1.5s（SSD，Release） |
| 空闲 CPU | <1%（单核百分比，托盘常驻） |
| 工作集 | <150MB（无音频）；音频+麦克风 <250MB |
| 输入延迟 | PING/PONG p50 ≤ 现有同环境 ±20%；move/s 不低于现有 |
| BT 吞吐 | ≥70 KiB/s（POC 72.3；.NET 95 应用级） |
| LAN 吞吐 | ≥5 MiB/s（0.37 E2E 5.17） |
| 音频 | 46–47 帧/s@48k；欠载 0（低干扰环境）；缓冲 85–120ms |
| 麦克风 | 46–53 帧/s；稳态欠载 0 |
| 重连 | 50 次无句柄/线程泄漏；退避时序正确 |
| 浸泡 | 8h 内存增长 <10%；句柄增长 <5% |
| 关闭 | 3s 内全部线程退出；无 dump |

**故障注入**：杀进程（App/Agent）、断 BT/WiFi、拔适配器、剪贴板被占用、删除虚拟声卡、
磁盘满/只读、防火墙阻断、慢读背压、超长/畸形帧、系统休眠/唤醒、多显示器热插拔。

### 6.8 证据与报告

每次里程碑/HIL 产出 `artifacts/<milestone>/<date>/`：
`build.txt`（commit/Qt/MSVC/CMake）、`test.xml`、`hil.json`、`logs/`（脱敏）、
`trace/*.bin`、`screenshots/`、`perf.csv`、`report.md`（场景/期望/实际/结论/遗留）。
报告必须能复现：命令、设备、配置、时长。

---

## 7. 实施路线图

### 7.1 分支、仓库与变更控制

- 新代码在 `pc/` 并行目录；分支 `pc`（或 worktree），不阻塞 `main` 的安卓演进。
- **PC 协议冻结**：v1.12 不变；任何协议变更需 protocol.md + test-vectors.json + Android +
  .NET + Qt 五方同步，本重构期内原则上拒绝（除非安全/致命缺陷）。
- **.NET 版冻结**：只接受安全/致命修复；允许测试专用 trace 补丁。
- **Android 零改动**：仅当 HIL 自动化确需入口且现有 `auto_*` 无法覆盖时，才允许测试专用改动。
- **配置隔离**：Qt 版使用 `%LOCALAPPDATA%\SimpleTouch\Agent\`；旧 `config/` 只读导入。
- 里程碑标签：`qt-m0` … `qt-m7`、`qt-ga`；每个里程碑合并前跑完整门禁。

### 7.2 交付档位与估算

**档位 A：Parity-First（先等价，后硬化）** — 105–135 熟手人日
覆盖 W0–W13 + 基础 W14（E2E 骨架）+ 最小 W16（ZIP 打包）；不做完整模糊/浸泡/安全评审/
UIA 全量。适合「尽快替换 .NET」。
**档位 B：完整重构（推荐）** — 114–144 熟手人日
覆盖 W0–W16；全部门禁、差分、模糊、HIL、加固、签名、合规。两者共享绝大部分工作，
B 的增量主要是测试基建与硬化，不是功能。

| WP | 内容 | 低（人日） | 高（人日） |
|----|------|-----------:|-----------:|
| W0 | Phase-0 平台门禁（音频/COM/剪贴板/UIA/打包） | 4 | 5 |
| W1 | 工程骨架（CMake/CI/日志/配置/执行器/端口） | 6 | 7 |
| W2 | 协议层（50 类型/向量/负例/fuzz） | 8 | 10 |
| W3 | 传输层（RFCOMM/TCP/帧读写/QoS/重连） | 8 | 10 |
| W4 | 输入注入（鼠标/键盘/文本/热键/手柄/复位） | 5 | 6 |
| W5 | 剪贴板（监听/DIB/PNG/防回环/快捷粘贴） | 6 | 8 |
| W6 | 文件互传 | 4 | 5 |
| W7 | 文件夹映射 | 6 | 8 |
| W8 | 任务栏镜像 | 7 | 9 |
| W9 | 音频镜像 | 11 | 14 |
| W10 | 麦克风输入 | 6 | 7 |
| W11 | Host/会话/仲裁/生命周期 | 8 | 10 |
| W12 | UI（壳层/六页/模型/主题/托盘/可达性） | 14 | 18 |
| W13 | CLI/诊断/工具 | 4 | 5 |
| W14 | 测试基建（FakePhone/trace/差分/HIL/CI） | 8 | 11 |
| W15 | 加固（fuzz/浸泡/安全/崩溃） | 5 | 7 |
| W16 | 打包/发布/文档/合规 | 4 | 6 |
| **合计** | | **114** | **144** |

**换算**：
- 加 20% 未知缓冲：137–173 人日；5 天/周 ≈ 27–35 周（6–8 个月）。
- 含 Qt 学习曲线 ×1.6–1.8：219–311 人日；5 天/周 ≈ 44–62 周（10–14 个月）；
  3 天/周 ≈ 17–24 个月。
- v1.0 的 58 人日 = 直译内核（W2–W12 的机械部分），不含 W0/W1/W13–W16 与架构重设计；
  将其当作承诺工期会低估 2–2.5 倍。

### 7.3 里程碑

| 阶段 | 周期（5d/wk） | 范围（WP） | DoD / 演示 | 退出闸门 |
|------|---------------|------------|------------|----------|
| M0 门禁+骨架 | 2 周 | W0,W1 | 空壳可运行；日志/配置/单实例/托盘；5 项门禁报告 | 门禁全过；否则按 §7.4 回退 |
| M1 首次接触 | 3–4 周 | W2,W3(部分),W4(基础),W13(部分) | **真平板控制 Qt Agent 鼠标 + 中文直注**；`--ping` RTT；协议向量全绿 | 握手/输入/文本 E2E；无卡键 |
| M2 核心交互 | 3–4 周 | W4(完整),W5(文本),W11(部分),W12(壳层/连接页) | 热键/手柄/滚轮/拖拽；剪贴板文本；断线重连；托盘/连接页 | 209 中协议/输入/设置类全绿；杀 App 复位 |
| M3 LAN | 2–3 周 | W3(LAN),W11(仲裁),W12(连接页 LAN) | 配对/令牌/发现/防火墙；LAN 抢占 BYE(5)；仅局域网模式 | 跨端配对；切换/兜底；防火墙 |
| M4 批量能力 | 4–5 周 | W5(图片/粘贴),W6,W7,W8,W12(文件/剪贴板页) | 文件 SHA；文件夹/缩略图/预览；任务栏 SYNC/动作；图片双向 | E6–E10 全过；互斥挂起 |
| M5 音频/麦克风 | 4–5 周 | W9,W10,W11(收尾) | 46–47 帧/s；驱动模式接管/还原；麦克风 1kHz 闭环；回环拒绝 | E11–E14；强杀恢复 |
| M6 UI 全量+UIA | 3–4 周 | W12(全页),W13,W14(UIA) | 六页 1:1；设置/日志/文件/剪贴板；UIA 脚本全链路；多 DPI | E22/E23；人工走查 |
| M7 硬化+GA | 3–4 周 | W14,W15,W16 | fuzz 24h；8h 浸泡；50 次重连；安全评审；签名/ZIP；文档 | E20/E21/E24/E25；发布检查单 |

**总日历**：约 24–31 周（5 天/周，不含缓冲）。每个里程碑结束做一次 **go/continue/abort**
评审；M1 未打通真机、M5 音频门禁未过，均触发回退决策。

### 7.4 Phase-0 门禁与回退

**G-A 音频（最高风险）**
- A0：C++ 程序用 WASAPI loopback 采集系统默认端点 10s，MF AAC-LC 编码，输出 ASC + AAC 帧；
  用参考解码器/现有 `mf_probe` 验证时长/采样率/声道；CPU <5%；无崩溃。
- A1：`IPolicyConfig` 切换默认输出到 VB-CABLE 并可还原；强杀后状态文件恢复。
- A2：MF AAC 解码 + WASAPI 渲染到 CABLE Input；解码 ASC 布局正确。
- 通过标准：A0/A1/A2 全过 → 进入 M5；任一失败 → 暂停，评估：
  - 选项 1：Qt 首发关闭 AUDIO/MIC caps（手机灰显），音频继续用 .NET 0.37.0（产品降级）；
  - 选项 2：音频 sidecar（路线 C），Qt 主进程 + .NET 音频子进程，仅此模块走 IPC；
  - 选项 3：终止 Qt 重构，保留 .NET。
- **禁止**在门禁未过时把音频排进关键路径或承诺日期。

**G-B COM/Shell**
- 任务栏图标 `IShellItemImageFactory` → `GetDIBits` → `QImage` PNG；剪贴板事件监听/读写；
  `IShellLinkW`+`GetIDList`；UWP AUMID。每项 0.5–1 天，全部可独立 demo。

**G-C UI/UIA**
- Qt Widgets 探针：UIA 找窗口、枚举 Tab/按钮、Invoke、SetValue、读 QTableView；
  自绘标题栏 Aero Snap/最大化；托盘；单实例。输出「旧 AutomationId → Qt 映射」草案。
- 若 UIA 树不满足：为关键控件实现 `QAccessibleInterface`/自定义 UIA provider；仍不满足则
  调整 UI 控件选型（用标准 QTabWidget/QTableView 替代纯自绘）。

**G-D 打包**
- `windeployqt` 目录在干净 Win10 19044 启动；体积 ≤60MB；无缺失 DLL；Qt 许可文件齐全。

### 7.5 发布与切换

- **Alpha**（M3 后）：内部/自用；只保证 BT+LAN+基础输入；收集崩溃/性能。
- **Beta**（M5 后）：3–5 名真实用户，2–4 周；音频/文件夹/任务栏全开；每日诊断包回收。
- **RC**（M6 后）：功能冻结；只修 bug；UIA/DPI/ZIP 走查。
- **GA**（M7）：`0.39.0` 首个 Qt 正式版；协议仍 v1.12；**仅提供便携 ZIP**（不做安装器）。
- **并行安装**：Qt 版便携 ZIP 解压到独立目录（默认 `%LOCALAPPDATA%\SimpleTouch\App`），.NET 版保留；
  托盘/单实例/防火墙规则名需区分（`SimpleTouch Agent (Qt)` vs 旧名），避免互抢。
- **回退**：保留 .NET 0.37.0 包与旧配置；Qt 配置独立；回退只需退出 Qt、启动旧版。
- **回退触发**：音频/麦克风不可用、崩溃率 >1%、输入延迟回退 >20%、UIA 关键流程失败、
  数据/配置损坏。任一触发即暂停 GA，修复或回退。

---

## 8. 工程基础设施

### 8.1 构建

- CMake ≥3.25 + Ninja + MSVC 2022（cl 14.37+）；C++20；`/permissive- /W4 /WX /utf-8
  /Zc:__cplusplus /EHsc /guard:cf /DYNAMICBASE /NXCOMPAT`；Release `/O2 /Gy /OPT:REF /OPT:ICF`。
- `CMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL`（与 Qt 一致）；Debug 用 `/MDd`。
- Qt 6.8.3 `msvc2022_64`；`CMAKE_PREFIX_PATH=D:/Qt/6.8.3/msvc2022_64`；`windeployqt`。
- 预编译头仅用于 Qt/Windows 重头；避免全局 PCH 掩盖依赖。
- 编译期开关：`ST_ENABLE_ASAN`、`ST_ENABLE_FUZZ`、`ST_PLATFORM_FAKE`（测试替身）。
- 版本：`project(SimpleTouchAgent VERSION 0.39.0)` → `windows.rc` + `--version`
  （打印 app/protocol/Qt/MSVC）。
- **不再需要** `CETCompat=false`（无 CLR apphost）；但保留在旧 .NET 工程，勿混淆。

### 8.2 CI

| Job | 触发 | 内容 | 产物 |
|-----|------|------|------|
| build | push/PR | Debug+Release 编译、`/WX`、clang-tidy | 二进制、编译日志 |
| unit | push/PR | L1 + L2（无 HIL） | JUnit XML、覆盖率 |
| integration | push/PR | Loopback/FakePhone L3 | JUnit、trace |
| fuzz | nightly | libFuzzer 30 min | crash corpus、覆盖率 |
| hil | nightly（自托管 Windows + 平板） | E1–E19 核心集 | 视频/截图/日志/报告 |
| perf | weekly | bench/8h 浸泡 | CSV/图表 |
| release | tag | windeployqt、签名、ZIP、许可 | 发布包、校验和 |

- Qt 安装用 aqt + 镜像（同现有 POC），CI 缓存 Qt 目录；固定版本。
- 自托管 runner 必须能访问平板（adb）与蓝牙适配器；测试前恢复平板配置。
- 所有测试输出 JUnit/JSON，CI 汇总；失败保留 artifacts 7–30 天。

### 8.3 打包与分发

- `windeployqt --release --no-system-d3d-compiler --no-opengl-sw`（按实际依赖裁剪）；
  保留 `platforms/qwindows.dll`、`imageformats/qpng/qjpeg`、`styles`、`tls`（如用到）、
  `qtbase_zh_CN.qm`（Qt 内置对话框）。
- 目录分发为主：`SimpleTouchAgent.exe` + Qt DLL + `plugins/` + `resources/` + `LICENSES/`。
- **首发仅便携 ZIP**（用户 2026-11-26 确认）：解压即用，无需管理员；Inno Setup/MSIX
  作为后续可选，不纳入本次范围。
- 签名：Authenticode（SHA-256 时间戳）；无证书则明确告知 SmartScreen 风险。
- 清单：`SimpleTouchAgent.exe.manifest`（PerMonitorV2 DPI、longPathAware、UTF-8、
  supportedOS Win10/11）；版本资源。
- 卸载保留用户配置（可选删除）；升级覆盖程序文件，不动 `%LOCALAPPDATA%` 配置。
- 自动启动：可选 `HKCU\...\Run`（默认关，设置页开关；非本次新增功能则不做）。

### 8.4 许可与合规

- Qt 6.8 采用 **LGPLv3**（部分模块 GPLv3/commercial）；动态链接 + 许可文本 +
  源码获取途径（Qt 官方源码链接/书面 offer）；不静态链接。
- `LICENSES/Qt-LGPL-3.0.txt`、`LICENSES/ViGEmClient.txt`、`THIRD-PARTY-NOTICES.md`；
  关于页展示「Qt 6.8.3, LGPLv3」与源码链接。
- ViGEmClient 原生库许可（MIT，需核对包内 LICENSE）；ViGEmBus 驱动由用户自行安装，
  其许可单独说明。
- AAC 编解码使用 Windows Media Foundation（系统组件），不打包第三方编解码器。
- 发布检查单加入：DLL 清单、许可文件、源码 offer、签名、版本、CET/DPI 清单。

### 8.5 文档与开发者体验

- `pc/README.md`：构建/运行/测试/打包/已知限制。
- `docs/adr/`：关键决策记录（D1–D18 落地为 ADR）。
- `docs/behavior-contract.md`：附录 A 的可读版；`contract/` 为机器可读版。
- `docs/migration.md`：.NET→Qt 配置/安装/回退。
- `docs/testing.md`：分层、FakePhone DSL、HIL 清单、故障注入。
- 代码规范：`.clang-format`、命名（snake_case 类型/函数？与 Qt 风格一致：类 `PascalCase`，
  方法 `camelCase`，成员 `m_`）；注释只写「为什么/约束」，不复述代码。
- 代码评审清单：线程归属、所有权、取消、错误路径、日志脱敏、协议常量、测试。

---

## 9. 安全、合规与运维

### 9.1 威胁模型（STRIDE 简表）

| 资产 | 威胁 | 现有/新增缓解 | 残余风险 |
|------|------|----------------|----------|
| LAN 设备令牌 | 同机进程读取 | DPAPI 加密落盘；日志脱敏 | 同用户恶意进程可解密（Windows 用户边界） |
| 配对码 | 暴力/肩窥 | 6–32 位、PBKDF2 120k、5 次/10min 限流、仅 UI 显示 | 弱配对码用户自选；需 UI 提示强度 |
| 局域网会话 | 重放/MITM | 每连接 16B nonce、HMAC 双向、AES-GCM 封装令牌、常量时间比较 | **无 TLS**：主动 MITM 可中继（协议约束）；公网暴露风险；仅私网/域防火墙 |
| 协议解析 | 畸形帧/DoS | 4096 上限、长度/值域校验、fuzz、单会话、认证并发 ≤2 | 未知类型丢弃；CPU 放大攻击面小 |
| 剪贴板/按键 | 隐私泄露 | 不记录内容；仅长度/哈希；本地用户可见 | 同机截屏/键盘记录器（OS 层） |
| 文件/文件夹 | 路径逃逸/执行恶意文件 | root 沙箱、逐段 reparse 拒绝、可执行默认拒绝、只读 | 用户显式允许可执行；文件内容本身风险 |
| 二进制 | 替换/劫持 | Authenticode 签名、DLL 搜索路径、Qt 插件目录 | 无证书时 SmartScreen；本地管理员可替换 |
| 日志/诊断包 | 敏感信息 | 脱敏、token 加密、路径可选脱敏 | 设备名/IP 仍可见；分享前提示 |

### 9.2 密钥与敏感数据

- DPAPI `CryptProtectData`（CurrentUser）用于 token/pairCode；entropy 固定字符串；
  解密失败视为损坏 → 清空该设备并要求重新配对（记日志，不崩）。
- 内存中的 token 用 `SecureZeroMemory` 在析构时擦除；不打印、不序列化到日志。
- 配对码输入框不自动填充；显示时可切换遮罩；复制到剪贴板需确认（可选）。

### 9.3 隐私

- 无遥测、无云、无自动上传；诊断包仅本地生成，用户手动分享。
- 日志默认不记录剪贴板内容/按键文本/文件内容；只记录类型、长度、哈希前缀。
- 文件传输/文件夹访问只在本机与已配对的手机之间；LAN 仅监听私网/域（防火墙规则）。

### 9.4 运维与故障自救

- 启动时检测遗留状态：音频/麦克风路由状态文件 → 还原；`.stpart` → 清理；崩溃 → 提示。
- `--audio-route restore`、`--mic-route restore`、`--firewall-add`、`--diag-bundle` 保留；
  新增 `--selftest`、`--dump-caps`、`--stats`、`--replay`。
- 托盘菜单：显示/隐藏、连接/断开、打开日志、诊断包、退出；状态气泡节流。
- 升级：覆盖安装；配置版本迁移；失败可回退旧版（配置独立）。

---

## 10. 风险登记

| # | 风险 | 概率 | 影响 | 触发信号 | 缓解 | 退出标准 |
|---|------|------|------|----------|------|----------|
| R1 | 音频/COM 在 C++ 下行为差异 | 高 | 高 | Phase-0 A0–A2 失败；帧率/ASC 不符 | 先门禁；mf_probe/wasapi 探针；原生头文件；sidecar 回退 | M5 前 46–47 帧/s + 路由闭环 |
| R2 | QtBluetooth 重连/错误路径不稳 | 中高 | 高 | 杀 App/关蓝牙后无法重连；错误码异常 | POC 扩展压测；Win32 RFCOMM 第二实现；日志 | 50 次重连/关开全过 |
| R3 | UIA 可达性不足 | 中 | 中高 | 探针无法枚举/Invoke/读表 | 标准控件优先；`QAccessibleInterface`；映射表 | E22 全链路 |
| R4 | 并发/生命周期重写引入竞态 | 高 | 高 | 卡死/崩溃/关闭挂起；偶发丢帧 | 单写者执行器；无锁 core；取消树；压力/浸泡；评审 | 8h/50 次重连无异常 |
| R5 | 协议/行为漂移 | 中 | 高 | 差分不一致；Android 异常 | 冻结协议；向量；差分 oracle；fuzz；变更控制 | 差分全绿 |
| R6 | 配置/密钥迁移损坏 | 中 | 中 | 旧配置丢失；token 解不开 | 独立目录；只读导入；schema 表；DPAPI 迁移；备份 | E24 |
| R7 | 任务栏 COM 阻塞/崩溃 | 中 | 中 | 轮询 >5s；图标缺失；进程崩 | STA 线程；30s pinned；缓存；Result；超时告警 | E10 + 8h |
| R8 | 剪贴板格式/占用/回环 | 中 | 中 | 图片读不出；回推循环；写入失败 | 事件+轮询降级；PNG+DIB；指纹；重试 | E6/E7 |
| R9 | UI 工期/视觉回归 | 中 | 中 | M6 延期；UIA/DPI 问题 | 设计令牌；截图基线；标准控件；早做壳层 | E22/E23 |
| R10 | 打包/杀软/SmartScreen | 中 | 中 | 干净机缺 DLL；被拦截 | windeployqt 清单；签名；VM 冒烟；提交误报 | E21 |
| R11 | Qt LTS 补丁滞后/漏洞 | 低 | 中 | 安全公告 | 固定 6.8.x；关注 CVE；必要时源码补丁 | 发布检查 |
| R12 | LGPLv3 合规 | 低 | 中 | 法务/发布审查 | 动态链接； notices；源码 offer；不静态 | 发布检查 |
| R13 | ViGEmBus 不可用/停维护 | 中 | 中 | 手柄 caps 缺失 | 动态 caps；文档；后续评估替代 | 降级可用 |
| R14 | 单人项目烂尾 | 高 | 高 | 里程碑连续延期；无演示 | 垂直切片；每阶段可回退；Parity-First 档；时间盒 | M1/M3/M5 闸门 |
| R15 | 范围蔓延（新功能） | 中 | 中 | 「顺便加个…」 | 非目标清单；变更控制；parity 矩阵 | 评审拒绝 |
| R16 | 性能回退 | 中 | 中 | move/s、RTT、音频帧率 | 基线；A/B 同链路；QoS；性能门禁 | L5 |
| R17 | Windows 版本/DPI/多屏差异 | 中 | 中 | 19044/11 行为不同 | 矩阵；清单；VM；人工走查 | E21/E23 |
| R18 | 数据/配置被 E2E 污染 | 中 | 中 | 用户配置丢失 | 测试前备份/恢复；独立 config；run-as 注入 | 每次 HIL 检查 |

---

## 11. 决策点

> **2026-11-26 已确认**：用户选择「B 兼容重设计」，并通过选项确认下表结论。
> 其中 **D12 打包 = 仅便携 ZIP**、**D13 版本 = 0.39.0** 与 v2 初稿推荐不同，按用户选择执行；
> 其余采用推荐项。未列出的实现细节（命名、目录、库内部分层）由实现者按本文件原则决定。

| # | 决策 | 已确认结论（2026-11-26） | 生效点 |
|---|------|--------------------------|--------|
| D1 | 是否立项 | **条件立项**：先做 10 个工作日 Phase-0 门禁（附录 G），第 10 天 go/no-go；通过后按完整 B 推进 | M0 |
| D2 | C++ 标准 | **C++20**（`std::span`/`jthread`/designated initializers/concepts；不用 C++23 依赖） | M0 |
| D3 | 测试框架 | **doctest（纯逻辑）+ Qt Test（Qt/事件循环）**，CTest 统一与 JUnit 输出 | M0 |
| D4 | JSON | **QJsonDocument + schema 表驱动**（零运行时依赖；解决手写 Save 漏键） | M0 |
| D5 | UI | **Qt Widgets**（不用 QML；UIA/表单/迁移成本） | 已定 |
| D6 | .NET 版 | **冻结**：仅安全/致命修复 + 作为差分 oracle；不并行演进功能 | M0 |
| D7 | Qt 版本 | **固定 6.8.x**（本机 6.8.3；只随 patch 升级） | 已定 |
| D8 | 分发 | **动态链接（LGPLv3）**；不静态链接 | M0 |
| D9 | 协议编解码 | **混合**：schema 文档 + 手写 codec + 表驱动长度/值域校验 | M2 |
| D10 | 配置目录 | **`%LOCALAPPDATA%\SimpleTouch\Agent`** + 旧 `config/` 只读导入；支持 `--config-dir` | M1 |
| D11 | UIA 策略 | **标准控件优先 + 关键自绘补 `QAccessibleInterface`**；M0 先做 UIA 探针 | M0 |
| D12 | 打包 | **仅便携 ZIP**（windeployqt 目录）；Inno/MSIX 不纳入本次范围 | M7 |
| D13 | 版本号 | **0.39.0** 首个 Qt GA；协议仍 v1.12 | M0 |
| D14 | 遥测 | **无遥测/无上传**；仅本地 `--diag-bundle`，用户手动分享 | M0 |
| D15 | 密钥 | **DPAPI** 加密 token/pairCode；日志脱敏；内存擦除 | M1 |
| D16 | Windows 矩阵 | **Win10 19044 + Win11**（x64）；两套 VM/真机冒烟 | M0 |
| D17 | 交付档位 | **完整 B**（先 Phase-0 门禁）；Parity-First 仅作时间紧时的降级选项 | M0 |
| D18 | 音频失败回退 | **优先关闭 AUDIO/MIC caps 降级**（手机灰显）；`.NET 音频 sidecar` 仅备选；不终止整个重构 | M5 门禁 |

---

## 12. 验收标准

### 12.1 GA 定义（DoD）

| 类别 | 标准 | 证据 |
|------|------|------|
| 协议 | 78 向量 + 差分全绿；fuzz 24h 无崩溃 | 报告、corpus |
| 功能 | 附录 B 能力矩阵 100% 可用（动态 caps 缺失除外） | HIL 报告 |
| 测试 | 209 等价映射全绿；新增测试全绿；覆盖率达标 | CI/JUnit |
| E2E | E1–E25 全过（允许明确人工项） | artifacts |
| 性能 | §6.7 基线不回退 >10% | perf.csv |
| 稳定 | 8h 浸泡 + 50 次重连无泄漏/崩溃 | 报告 |
| 安全 | DPAPI/脱敏/限流/防火墙/签名检查 | 检查单 |
| UX | 六页 1:1、Aero Snap、多 DPI、托盘、UIA | 截图/走查 |
| 部署 | 干净 Win10 19044 + Win11 冒烟；≤60MB | E21 |
| 合规 | LGPL/ViGEm/AAC  notices；源码 offer | `LICENSES/` |
| 运维 | 日志/转储/`--diag-bundle`/回退文档 | 文档 |

### 12.2 明确保留的人工验收项

- 真实听感/延迟（音频镜像/麦克风）。
- Aero Snap/最大化内缩/阴影手感。
- 多显示器/高 DPI 视觉。
- WiFi 2.4GHz 共存干扰下的音频/触摸板体感（环境依赖，记录条件）。
- 托盘图标在浅/深任务栏下的可读性。

---

## 附录

### 附录 A：行为契约常量（红线）

> 以下值来自 PC 端源码与协议文档，**移植时整体搬运，禁止「顺手优化」**。
> 机器可读版：`contract/behavior-contract.yaml`；新增/修改必须有 ADR 与差分测试。

**帧/握手**

| 项 | 值 |
|----|----|
| 帧头 | len:u16 LE + type:u8 + seq:u8 |
| payload 上限 | 4096 |
| 协议版本 | 1（HELLO.ver=1） |
| 握手超时 | 5s；版本不匹配 BYE(3) |
| 序号 | u8 自增回绕 |

**输入**

| 项 | 值 |
|----|----|
| 鼠标点按最小按住 | 55ms（PC 注入侧兜底） |
| HOTKEY_KEYS hold / 步间 | 30ms / 50ms；1–8 步 |
| 快捷粘贴 Ctrl+V hold | 30ms；VK 0x56 |
| 轴合并限频（发送侧） | 16ms；状态帧 |
| 手柄 Tap hold | 30ms（ViGEm，内部串行） |
| 断线复位 | `ReleaseAllKeys`/`ReleaseAllGamepad`；实测 <200ms |

**文件**

| 项 | 值 |
|----|----|
| OFFER 超时 / RESULT 超时 | 5s / 30s |
| 数据块 | 4095B |
| 文件名 | ≤255B，码点截断，非法字符→`_`，空→`file` |
| 摘要 | SHA-256；进度粒度 32KiB |
| 半成品 | `.stpart`；成功后 Move；启动清理 |
| 重名 | `name (n).ext` |

**剪贴板**

| 项 | 值 |
|----|----|
| 文本上限（推送/粘贴） | 512KiB |
| 图片上限 | 4MiB PNG |
| 图片块 / 粘贴块 | 4087B / 4086B |
| 监听去抖 | 50ms；失败降级 250ms 轮询 |
| 打开剪贴板重试 | ~200ms 自旋 |
| 记录环 | 50 条 |
| 图片上限设置 | 512–4096KB，默认 2048 |
| ACK 结果 | 0..4（见协议） |

**文件夹**

| 项 | 值 |
|----|----|
| roots / entries | 8 / 5000；每帧 ≤200；按字节装填（头 26B，条目 30+name） |
| 名称/相对路径/深度 | 255B / 1024B / 16 |
| 缩略图 | 128px PNG ≤512KiB，块 4079B |
| 预览 | 图片 1280px JPEG q80 ≤2MiB；文本 UTF-8 ≤128KiB；块 4088B |
| 排序 | 目录优先；名称 OrdinalIgnoreCase 再 Ordinal |
| 过滤 | hidden/system/reparse 跳过；root 内 reparse 拒绝 |
| 权限 | 只读；OPEN 可执行默认拒绝 |

**任务栏**

| 项 | 值 |
|----|----|
| 快照轮询 / pinned 刷新 | 1s / 30s |
| 条目上限 / 标题 | 32 / 60B 码点截断 |
| iconId | MD5(小写规范化身份) 16B → 32 hex |
| 图标块 | 4079B；FIN 分帧 |
| 单轮告警 | >5s 记 WARN |

**音频/麦克风**

| 项 | 值 |
|----|----|
| 编码 | AAC-LC；1024 样本/帧；ASC ≤5B |
| 帧数据 | ≤4095B |
| 码率 | 96–256kbps，默认 128 |
| 节拍 | 48k → 46.875 帧/s；落后 >3 帧重对时 |
| 环形缓冲 | 容量 ≥12 帧；溢出丢最旧保 2 帧 |
| 麦克风 | 队列 32 帧；目标 100ms；上限 180ms；CFG 3s |
| 互斥 | 大块传输挂起音频（STOP 3）；恢复规则见 §5.9 |

**LAN**

| 项 | 值 |
|----|----|
| 端口 | TCP 47821 / UDP 47820 |
| 认证超时 / 并发 | 5s / ≤2 |
| PBKDF2 | SHA-256，120000 迭代，32B |
| nonce / token / GCM nonce | 16B / 32B / 12B |
| 配对失败限流 | 5 次/10min |
| 发现 | 查询/应答 `STD1`；地址 ≤4；名称 ≤64B；1.2s 监听；60s 周期 |
| 发现限流 | 每源 5/s，全局 50/s |
| LAN_INFO | 21+nameLen+4×n；监听时 port/地址必填 |

**重连/仲裁**

| 项 | 值 |
|----|----|
| BT 退避 | 1/2/4/8/15/30s |
| LAN 抢占等待 | ≤2s；BYE(5) |
| LAN 心跳 | 5s PING；>15s 无入站关闭 |
| 单会话 | 是；generation 防旧清理 |

### 附录 B：消息与 caps 矩阵

| 族 | type | 方向 | 关键 caps |
|----|------|------|-----------|
| 核心 | 0x01 HELLO, 0x02 READY, 0x10–0x12 鼠标, 0x20 KEY, 0x21 TEXT, 0x22 HOTKEY, 0x23 HOTKEY_KEYS | 双向/手机→PC | TEXT_INJECT 0x01, CLIPBOARD 0x02, MACROS 0x04, CONSUMER 0x08, CUSTOM_KEYS 0x10 |
| 手柄 | 0x24 TAP, 0x25 BTN, 0x26 AXIS | 手机→PC | GAMEPAD 0x40, GAMEPAD_BTN 0x80, GAMEPAD_AXIS 0x100（ViGEm 动态） |
| 任务栏 | 0x27 SYNC, 0x28 ACTION, 0x29 ICON_REQ, 0x2A ICON | PC→手机/手机→PC | TASKBAR 0x200 |
| 剪贴板 | 0x30 SET, 0x3B IMAGE, 0x3C IMAGE_ACK, 0x3D PASTE, 0x3E PASTE_ACK | 双向 | CLIPBOARD_IMAGE 0x800, CLIPBOARD_PASTE 0x1000 |
| 文件 | 0x31–0x35 | 双向 | FILE 0x20 |
| 音频 | 0x36–0x3A | PC→手机 + REQ/STAT | AUDIO 0x400（MF 动态） |
| 麦克风 | 0x3F, 0x42–0x45 | 手机→PC + STOP/STAT | MIC 0x2000（端点/MF 动态） |
| 文件夹 | 0x46–0x4E | 双向 | FOLDER 0x4000 |
| 设备 | 0x40 PING, 0x41 PONG, 0x50 BYE, 0x51 LAN_INFO, 0x52 LAN_INFO_REQ | 双向/PC→手机 | LAN 0x8000 |

**caps 全表**：0x01 TEXT_INJECT / 0x02 CLIPBOARD / 0x04 MACROS / 0x08 CONSUMER /
0x10 CUSTOM_KEYS / 0x20 FILE / 0x40 GAMEPAD / 0x80 GAMEPAD_BTN / 0x100 GAMEPAD_AXIS /
0x200 TASKBAR / 0x400 AUDIO / 0x800 CLIPBOARD_IMAGE / 0x1000 CLIPBOARD_PASTE /
0x2000 MIC / 0x4000 FOLDER / 0x8000 LAN。

### 附录 C：目标目录结构

见 §3.1；补充测试目录：

```text
st_tests/
├─ unit/        protocol/ domain/ platform/
├─ contract/    vectors/ differential/ fuzz/
├─ integration/ fake_phone/ scenarios/
├─ fixtures/    vectors/ corpus/ traces/
└─ hil/         e2e scripts + reports（或 tools/e2e）
```

### 附录 D：既有测试映射

见 §6.2（24 个源文件 → Qt 目标）。要求每个旧测试方法在代码中标注
`// ported from <file>#<method>`，并在 `docs/testing.md` 维护映射表。

### 附录 E：命令速查（目标形态）

```bat
:: 构建（示例）
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
ctest --preset windows-msvc-release --output-on-failure

:: 运行（Qt DLL 在 PATH）
set PATH=D:\Qt\6.8.3\msvc2022_64\bin;%PATH%
pc\out\release\SimpleTouchAgent.exe

:: CLI
SimpleTouchAgent.exe --ping
SimpleTouchAgent.exe --send <文件> ["设备名"]
SimpleTouchAgent.exe --transport lan --lan-port 47821 --pair-code ABC123
SimpleTouchAgent.exe --firewall-status|--firewall-add|--firewall-remove
SimpleTouchAgent.exe --audio-route list|default|set <id|名称>|restore
SimpleTouchAgent.exe --mic-route list|default|set <id|名称>|restore
SimpleTouchAgent.exe --mic-record <wav> [秒]
SimpleTouchAgent.exe --diag-bundle <zip>
SimpleTouchAgent.exe --selftest
SimpleTouchAgent.exe --stats
SimpleTouchAgent.exe --replay <trace> [--speed N]

:: HIL（沿用现有思路）
adb exec-out run-as com.simpletouch.app tar -cf - files > backup.tar
powershell -File tools/uia_*.ps1 ...
```

### 附录 F：术语

| 术语 | 含义 |
|------|------|
| Oracle | .NET 0.37.0 参考实现，用于差分对拍 |
| FakePhone | 实现协议剧本的假手机对端 |
| Trace | 带时间戳的帧流记录，用于回放/差分 |
| QoS 车道 | Control/Realtime/Interactive/Bulk 四级发送队列 |
| Core executor | 单线程串行执行器，所有服务状态的唯一写者 |
| Parity-First | 先交付功能等价、后补硬化的档位 |
| HIL | Hardware-in-the-Loop：真机/真适配器/真音频的端到端测试 |
| DPAPI | Windows 数据保护 API，用于本地密钥加密 |
| WIC | Windows Imaging Component（本方案用 QImage/WIC 替代 GDI+） |

---

### 附录 G：前 10 个工作日开工清单（M0/M1 起步）

> 目的：把「立项」变成一个 10 天内能看到证据的动作，而不是先写三周文档。
> 每一天的产出都进 `artifacts/m0/`；第 10 天开 go/no-go 评审。

| 天 | 任务 | 产出/验收 |
|----|------|-----------|
| D1 | `pc/` 骨架、CMakePresets、clang-format、CI build job、Qt 路径、空窗口 + `--version` | Release 可启动；CI 绿 |
| D2 | `Result`/日志/`SettingsStore`/`CoreExecutor`/端口接口骨架；单实例 + 托盘 | 单测通过；托盘可见；二次启动激活 |
| D3–D4 | `st_protocol` 常量/消息/编解码/FrameReader；加载 78 向量；负例骨架 | 协议向量全绿；`--selftest` |
| D5 | RFCOMM 直连 + 握手 + `--ping`；真平板首次连接 | 日志 HELLO/READY/PONG；RTT 输出 |
| D6–D7 | 输入注入线程：move/button/scroll/key/text；55ms 点按兜底 | **真平板控制鼠标 + 中文直注**（第一垂直切片） |
| D8 | 剪贴板事件监听 + 任务栏图标提取两个 spike | 监听 50ms 去抖；64×64 PNG 落盘 |
| D9 | 音频 A0：WASAPI loopback + MF AAC 10s | 46–47 帧/s；ASC/时长校验；CPU 记录 |
| D10 | UIA/标题栏/tray/windeployqt 探针；门禁报告；go/no-go | G-A~G-D 结论；继续/条件继续/停止 |

**门禁报告模板**（一页）：

```text
日期 / 构建号 / Qt / MSVC / OS / 设备
G-A 音频：A0 pass/fail（帧率/CPU/ASC）；A1 pass/fail（接管/还原/强杀）；A2 pass/fail
G-B COM/剪贴板：任务栏图标 / 剪贴板监听 / IShellLink / AUMID 各自 pass/fail
G-C UI/UIA：窗口/控件枚举/Invoke/读表/标题栏/托盘/单实例 各自 pass/fail
G-D 打包：干净机启动/体积/缺失 DLL/许可
未知数与风险：
决策：go / conditional go（条件与期限） / stop（回退路线）
```

**停止规则**：若 D5 无法完成真机握手且 2 天内无法定位；或 D9 音频 A0 失败且无明确修复路径，
则不在 M1/M5 上继续投入，转入 §7.4 的回退评估。**不要用「后面再说」掩盖门禁失败。**

---

### 附录 H：端口清单与接口草案

> 以下是**接口意图**，不是最终签名；实现时以 `st_domain/ports/` 为准。
> 字符串规则：协议层用 `std::string`（UTF-8 字节）/`std::vector<std::byte>`；
> domain/UI 用 `QString`；转换集中在 session/adapter，含非法 UTF-8 替换语义单测。

| 端口 | 职责 | Windows 实现 | 测试替身 |
|------|------|--------------|----------|
| `ITransport` | 连接/收发帧/断开/统计 | RFCOMM、TCP | Loopback、FakeLink |
| `IInputInjector` | 鼠标/键盘/文本/Tap/手柄/释放 | SendInput + ViGEm | RecordingInjector |
| `IClipboard` | 读写/监听/图片/监听模式 | message-only 窗口 + DIB/PNG | FakeClipboard |
| `ITaskbarSource` | 快照/动作/图标 | EnumWindows + Shell COM | FakeTaskbar |
| `IFolderSource` | 根/列表/动作/缩略图/预览 | Win32/QDir + Shell | FakeFolders |
| `IAudioCapture` | 采集 PCM | WASAPI loopback | FakeCapture（生成正弦） |
| `IAudioEncoder` | PCM→AAC/ASC | MF AAC | FakeEncoder（直通） |
| `IAudioDecoder` | AAC→PCM | MF AAC | FakeDecoder |
| `IAudioRender` | PCM→端点 | WASAPI render | FakeRender（计数） |
| `IAudioRouter` | 默认端点接管/还原/恢复 | IPolicyConfig + 状态文件 | FakeRouter |
| `IGamepad` | 虚拟手柄 | ViGEmClient | FakeGamepad |
| `IFirewall` | 查询/添加/移除 | netsh | FakeFirewall |
| `ICrypto` | PBKDF2/HMAC/AES-GCM/随机 | CNG | 向量实现/测试用 |
| `ISecretStore` | 加密/解密 | DPAPI | Fake（base64） |
| `IClock` | 单调/墙钟/定时 | std::chrono | FakeClock |
| `ILogger` | 结构化日志/脱敏 | 文件/环形缓冲 | RecordingLogger |
| `ISingleInstance` | 互斥/激活 | QLocalServer | 进程内 Fake |
| `IShell` | 打开/定位/资源管理器 | ShellExecute | RecordingShell |

```cpp
// 发送：所有服务经 SessionContext，不直接碰 transport。
enum class Lane { Control, Realtime, Interactive, Bulk };
enum class SendStatus { Queued, Backpressured, LinkDown };
using SendCompletion = std::function<void(Result<void>)>;

struct SessionContext {
    virtual ~SessionContext() = default;
    virtual SendStatus send(const Message& msg, Lane lane, SendCompletion cb = {}) = 0;
    virtual TimerId scheduleAfter(std::chrono::milliseconds, std::function<void()>) = 0;
    virtual std::stop_token stopToken() const = 0;
    virtual IClock& clock() = 0;
    virtual ILogger& log() = 0;
};

class ITransport {
public:
    virtual ~ITransport() = default;
    virtual Result<void> connect() = 0;
    virtual void start() = 0;                 // RX 线程/事件循环
    virtual SendStatus send(std::span<const std::byte> frame, Lane lane, SendCompletion cb) = 0;
    virtual void close() = 0;                 // 幂等；唤醒所有 pending
    virtual TransportStats stats() const = 0; // 队列深度/丢弃/RTT/重连
};

class IInputInjector {
public:
    virtual ~IInputInjector() = default;
    virtual void mouseMove(int16_t dx, int16_t dy) = 0;
    virtual void mouseButton(uint8_t button, bool down) = 0;
    virtual void mouseScroll(int dx, int dy) = 0;
    virtual void keyPress(uint8_t hidUsage, bool down, uint8_t mods) = 0;
    virtual void text(std::span<const char16_t> utf16) = 0;
    virtual void tapKey(uint16_t vk, uint8_t mods, int holdMs) = 0;
    virtual void tapGamepad(uint8_t button) = 0;
    virtual void gamepadBtn(uint8_t button, bool down) = 0;
    virtual void gamepadAxis(int16_t x, int16_t y) = 0;
    virtual bool gamepadAvailable() const = 0;
    virtual void releaseAllKeys() = 0;
    virtual void releaseAllGamepad() = 0;
};
```

**接口纪律**：端口方法必须线程安全或明确「仅 core 调用」；所有耗时/阻塞操作在工作线程；
所有返回 `Result`；不在端口里记录敏感内容。

---

**文档维护**：任何协议/时序/行为变更必须先改 `contract/` 与 `docs/protocol.md`/向量，
再改代码；本文件的 §附录 A 与 §6.2 映射表随里程碑更新。v1.0 的 POC 数据继续有效，
但不再作为实施依据。