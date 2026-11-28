# 归档文档（不再维护）

本目录保存已被取代或仅适用于旧实现的历史文档，供追溯决策使用。**不要以这里的
版本号、架构或命令作为当前实现依据。**

当前文档入口：[docs/README.md](../README.md)、[README.md](../../README.md)、
[任务继承.md](../../任务继承.md)。

| 文档 | 说明 | 取代者 |
| ---- | ---- | ---- |
| [initial-architecture-v0.2.md](initial-architecture-v0.2.md) | 2026-11-17 初始架构（.NET 10 PC Agent、B 主线 + HID 降级） | 当前 [README.md](../../README.md) + [docs/qt-rewrite-plan-v2.md](../qt-rewrite-plan-v2.md) |
| [initial-execution-plan-v1.0.md](initial-execution-plan-v1.0.md) | 2026-11-17 M0–M5 执行计划与发布检查单 | [任务继承.md](../../任务继承.md) §8、[pc/docs/m7-report.md](../../pc/docs/m7-report.md) |
| [feature-proposals-0.8.x.md](feature-proposals-0.8.x.md) | 2026-11-24 功能/路线建议表 | 实际版本记录：[任务继承.md](../../任务继承.md) §1/§7 |
| [qt-rewrite-plan-v1.md](qt-rewrite-plan-v1.md) | Qt 重构可行性草案与 POC 证据 | [docs/qt-rewrite-plan-v2.md](../qt-rewrite-plan-v2.md) |
| [dotnet-cet-compat.md](dotnet-cet-compat.md) | .NET 9/10 CET 闪退分析与修复 | 仅 `net` 分支；`main` 的 Qt 版无此问题 |
| [m45-dotnet-wpf-acceptance.md](m45-dotnet-wpf-acceptance.md) | 旧 .NET WPF 托盘 UI（0.5.0）M4.5 验收 | [pc/docs/m6-report.md](../../pc/docs/m6-report.md)（Qt UI） |
| [ui-shell-0.29-wpf-acceptance.md](ui-shell-0.29-wpf-acceptance.md) | 旧 .NET WPF 0.29.0 界面改造验收 | [pc/docs/m6-report.md](../../pc/docs/m6-report.md)（Qt UI） |
| [m0-acceptance.md](m0-acceptance.md) | 2026-11-17 M0 握手/PING 验收 | [任务继承.md](../../任务继承.md) §7 |
| [m1-latency.md](m1-latency.md) | M1 触摸板/延迟基线（.NET PC） | [任务继承.md](../../任务继承.md) §7 |
| [m2-acceptance.md](m2-acceptance.md) | M2 手势/快捷键验收 | [任务继承.md](../../任务继承.md) §7 |
| [m3-acceptance.md](m3-acceptance.md) | M3 IME/剪贴板验收 | [任务继承.md](../../任务继承.md) §7 |
| [m4-acceptance.md](m4-acceptance.md) | M4 稳定性/发布验收 | [任务继承.md](../../任务继承.md) §7 |

旧 .NET PC Agent 的完整代码与文档保留在 `net` 分支（最后提交 `c98d00e`）。