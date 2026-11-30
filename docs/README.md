# SimpleTouch 文档索引

> 更新：2026-11-30 ｜ main：Android **0.42.0** / PC Qt **0.42.0**（tag `0.42.0-done`）
> ｜ 分支 `feature/0.44.0-screen-time`：PC **0.44.0** 屏幕时间已实施，待 0.43 后合并
> ｜ 协议 **v2.2 additive**（屏幕时间不新增协议）
> 仓库：`main` = 当前实现（Android + Qt `pc/`）；`net` = 冻结的 .NET PC Agent（`c98d00e`）。

先读 [任务继承.md](../任务继承.md) 了解当前状态与下一步；本文档只负责导航。

## 1. 权威文档

| 文档 | 内容 | 何时读 |
| ---- | ---- | ---- |
| [任务继承.md](../任务继承.md) | 跨会话交接：当前状态、任务清单、环境、硬核经验 #1–#91 | **新会话先读** |
| [docs/protocol.md](protocol.md) | 协议 v2.2 唯一权威：帧格式、消息、caps、分帧规则 | 动任何协议代码前 |
| [docs/protocol/test-vectors.json](protocol/test-vectors.json) | 91 条双端同源字节向量 | 改协议时必须“规范→向量→实现”三同步 |
| [docs/pairing-guide.md](pairing-guide.md) | 蓝牙 RFCOMM/LAN 配对、首连、SDP 约束与排障 | 连接/配对问题时 |
| [README.md](../README.md) | 项目总览、双端架构、构建与测试入口 | 第一次接触项目 |
| [pc/README.md](../pc/README.md) | PC Qt 构建/运行/测试/打包/CLI/目录 | 开发或发布 PC 端 |

## 2. PC（Qt/C++，`main`）

| 文档 | 内容 |
| ---- | ---- |
| [docs/qt-rewrite-plan-v2.md](qt-rewrite-plan-v2.md) | 重构执行基线：架构、单写者/并发、四级 QoS、差分测试、Phase-0 门禁与 M0–M7 验收计划 |
| [pc/docs/phase0-report.md](../pc/docs/phase0-report.md) | Phase-0 门禁证据（协议向量、真机蓝牙、WASAPI/MF、UIA、windeployqt） |
| [pc/docs/m1-report.md](../pc/docs/m1-report.md) | M1：CoreExecutor、FrameWriter、InjectWorker、RFCOMM、真机触摸板 |
| [pc/docs/m2-report.md](../pc/docs/m2-report.md) | M2：热键、手柄、剪贴板文本、断线重连、AppController/UI 壳层 |
| [pc/docs/m3-report.md](../pc/docs/m3-report.md) | M3：局域网认证、UDP 发现、TCP 会话、双通道仲裁 |
| [pc/docs/m4-report.md](../pc/docs/m4-report.md) | M4：剪贴板图片/粘贴、文件互传、任务栏、共享文件夹 |
| [pc/docs/m5-report.md](../pc/docs/m5-report.md) | M5：音频镜像/驱动模式、麦克风上行 |
| [pc/docs/m6-report.md](../pc/docs/m6-report.md) | M6：六页 UI、历史/诊断、UIA 多缩放回归 |
| [pc/docs/m7-report.md](../pc/docs/m7-report.md) | M7：fuzz/浸泡/重连/安全审计/便携打包与 **GA 阻断项** |
| [pc/docs/ui-restyle-report.md](../pc/docs/ui-restyle-report.md) | PC Qt 六页 MIUI 风格 UI 重构（2026-11-27）与 UIA 结果 |
| [pc/docs/release-notes-0.42.0.md](../pc/docs/release-notes-0.42.0.md) | 0.42.0 发布说明（画布磁贴板 + 协议 v2.2，当前 main） |
| [pc/docs/release-notes-0.44.0.md](../pc/docs/release-notes-0.44.0.md) | 0.44.0 发布说明（PC 屏幕时间，PC-only） |
| [docs/screen-time-plan.md](screen-time-plan.md) | PC 屏幕时间设计（D2/D3/D6/D7、D11–D14 热点图/连续提醒已确认，已实施） |
| [docs/screen-time-acceptance.md](screen-time-acceptance.md) | PC 屏幕时间验收（单测/UIA/桌面 E2E/热点图/连续提醒/截图） |
| [pc/docs/release-notes-0.41.0.md](../pc/docs/release-notes-0.41.0.md) | 0.41.0 发布说明（双向文件夹同步 + 协议 v2.1） |
| [pc/docs/release-notes-0.40.0.md](../pc/docs/release-notes-0.40.0.md) | 0.40.0 发布说明（消息中心 + 协议 v2.0） |
| [pc/docs/release-notes-0.39.0.md](../pc/docs/release-notes-0.39.0.md) | 0.39.0 发布说明（协议 v1.12 历史版） |
| [design/pc-ui-mockup](../design/pc-ui-mockup/) | PC 端 MIUI 风格 Vue 3 设计参考稿（六页 + 设计规范） |

## 3. Android（M0–0.42）

### 验收报告（E2E 数据、踩坑、已知限制）

- 早期 M0–M4 验收与延迟基线（.NET PC 时期）已归档，见 §4；当前功能验收见下方。
- 功能：[tile-board-acceptance.md](tile-board-acceptance.md)、[folder-sync-acceptance.md](folder-sync-acceptance.md)、[message-center-acceptance.md](message-center-acceptance.md)、[file-acceptance.md](file-acceptance.md)、[clipboard-acceptance.md](clipboard-acceptance.md)、[audio-acceptance.md](audio-acceptance.md)、[mic-acceptance.md](mic-acceptance.md)、[folder-acceptance.md](folder-acceptance.md)、[lan-acceptance.md](lan-acceptance.md)
- UI/工作台：[ui-drawer-acceptance.md](ui-drawer-acceptance.md)、[workspace-acceptance.md](workspace-acceptance.md)

### 设计与方案（已实施，改动前读）

- [lan-channel-plan.md](lan-channel-plan.md) —— 局域网通道 v1.3（D1–D10）
- [message-channel-plan.md](message-channel-plan.md) —— 0.40 消息中心 v0.3（统一 MSG_* / SQLite / 附件队列）
- [folder-sync-plan.md](folder-sync-plan.md) —— 0.41 双向文件夹同步 v2.1（D1–D16，已实施验收）
- [tile-board-plan.md](tile-board-plan.md) —— 0.42 画布磁贴板（0.42 静态底座已实施；0.43 动态磁贴待实施）
- [mic-input-plan.md](mic-input-plan.md) —— 麦克风上行 v1.2（D1–D7）
- [folder-widget-plan.md](folder-widget-plan.md) —— 画布文件夹组件
- [clipboard-widget-plan.md](clipboard-widget-plan.md) —— 0.38 画布剪贴板内嵌列表（D11–D14）
- [ui-miui-plan.md](ui-miui-plan.md) —— 0.32 MIUI 风格 UI 改版（P0–P7）
- [workspace-canvas-visual-plan.md](workspace-canvas-visual-plan.md) —— 画布视觉 v1.2（深色沉浸/组件玻璃化）
- [tile-board-plan.md](tile-board-plan.md) —— 画布「磁贴开始菜单」组件 v1.0（0.42 静态底座 → 0.43 动态，已审核待实施）
- [docs/ui-redesign-shots/](ui-redesign-shots/) —— 视觉参考截图



## 4. 已确认方案

- [message-channel-plan.md](message-channel-plan.md) —— 双端「消息」页、协议 v2.0、SQLite 与文件传输并入（v0.3，决策已确认）。

## 5. 历史归档（`docs/archive/`，不再维护）

仅用于追溯决策与旧实现背景；当前工作不要以此为据。

| 归档文档 | 原位置 | 说明 |
| ---- | ---- | ---- |
| [initial-architecture-v0.2.md](archive/initial-architecture-v0.2.md) | `方案前瞻探索.md` | 2026-11-17 初始架构（.NET 选型、RFCOMM+HID 降级） |
| [initial-execution-plan-v1.0.md](archive/initial-execution-plan-v1.0.md) | `项目执行流程和方案.md` | 2026-11-17 M0–M5 执行计划（.NET PC） |
| [feature-proposals-0.8.x.md](archive/feature-proposals-0.8.x.md) | `功能建议表.md` | 2026-11-24 路线建议，多已被 0.9–0.38 实现/调整 |
| [qt-rewrite-plan-v1.md](archive/qt-rewrite-plan-v1.md) | `docs/qt-rewrite-plan.md` | Qt 重构可行性草案与 POC 证据，已由 v2 取代 |
| [dotnet-cet-compat.md](archive/dotnet-cet-compat.md) | `docs/troubleshooting/cet-compat.md` | .NET 9/10 CET 闪退专题；仅 `net` 分支适用 |
| [m45-dotnet-wpf-acceptance.md](archive/m45-dotnet-wpf-acceptance.md) | `docs/m45-acceptance.md` | 旧 .NET WPF 托盘 UI（0.5.0）验收 |
| [ui-shell-0.29-wpf-acceptance.md](archive/ui-shell-0.29-wpf-acceptance.md) | `docs/ui-shell-acceptance.md` | 旧 .NET WPF 0.29.0 界面改造验收 |
| [m0-acceptance.md](archive/m0-acceptance.md) | `docs/m0-acceptance.md` | M0 握手/PING 验收（2026-11-17） |
| [m1-latency.md](archive/m1-latency.md) | `docs/m1-latency.md` | M1 触摸板验收与延迟基线（P50 17–27ms） |
| [m2-acceptance.md](archive/m2-acceptance.md) | `docs/m2-acceptance.md` | M2 手势/快捷键验收（含 BT 合并小帧发现） |
| [m3-acceptance.md](archive/m3-acceptance.md) | `docs/m3-acceptance.md` | M3 IME/剪贴板验收（含 SDP/沙箱踩坑） |
| [m4-acceptance.md](archive/m4-acceptance.md) | `docs/m4-acceptance.md` | M4 稳定性/发布验收（重连/打包） |

## 6. 维护约定

- 协议变更：先改 `protocol.md` 与 `test-vectors.json`，再改双端；主版本保持 1，additive 演进。
- 版本号：根 README、`pc/README.md`、本索引与 `任务继承.md` 顶部需同步当前版本/测试数。
- 验收文档只追加“版本附录”，不覆盖历史数据；已知限制与遗留项必须写清。
- 过期文档不直接删除：移入 `docs/archive/`，加归档横幅，并在本索引登记。
- 旧 .NET PC 的文档与代码只在 `net` 分支维护，不回流 `main`。