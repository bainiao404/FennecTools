# 0.29.0 验收报告：PC 端界面改造（左侧页面栏 + 右侧显示区）

> **归档文档（.NET/WPF 专用，不再维护）**：`main` 的 PC UI 已由 Qt Widgets 六页壳层取代，
> 见 [pc/README.md](../../pc/README.md) 与 [pc/docs/m6-report.md](../../pc/docs/m6-report.md)。

> 日期：2026-11-24 ｜ 环境：Win10 21H2 (19044) + Ryzen 7 5700G
> 结论：**UI 外壳重做完成，功能/协议/托盘行为零变更；构建 0 警告、单测 151/151 全绿、UIA 全链路可驱动、视觉经截图核验**

## 1. 改动概览

纯 PC 端 UI 改造，**协议零变更**（无 v1.8、无向量改动）、**安卓功能零变更**（仅 versionCode 39→40 / versionName 0.28.0→0.29.0）。

| 项 | 0.28.0 | 0.29.0 |
| --- | --- | --- |
| 导航 | `TabControl` 顶部五 Tab | 左侧页面栏（200↔64dp 可折叠）+ 右侧显示区 |
| 标题栏 | 系统标题栏 | 自绘 40dp（品牌 + 状态点 + 最小化/最大化/关闭） |
| 配色 | 内联硬编码紫 `#6750A4` | 语义令牌 + WinUI 蓝 `#0067C0` |
| 页面组织 | 全部内联在 `MainWindow.xaml`（195 行） | 五个 `UserControl` 拆分 |
| 控件外观 | 系统默认 3D 边框 | 统一扁平皮肤（按钮/输入/下拉/勾选/滑杆/进度/表格/列表） |
| ViewModel | App 与 Window **各 new 一个**（双实例缺陷） | App 单例注入（修缺陷） |

新增文件：

```
pc/SimpleTouch.Agent.Ui/
├─ Themes/Tokens.xaml            设计令牌（颜色/圆角/图标几何/阴影）
├─ Themes/Controls.xaml          控件皮肤 + 页面栏 TabControl 模板
└─ Views/
   ├─ ConnectionView.xaml(.cs)   连接页
   ├─ SettingsView.xaml(.cs)     设置页（指针 / 音频输出 / 快捷键表三卡片）
   ├─ FilesView.xaml(.cs)        文件互传页
   ├─ LogView.xaml(.cs)          日志页（自动滚底迁入）
   └─ RoadmapView.xaml(.cs)      后续功能占位页
```

改动文件：`MainWindow.xaml(.cs)`（外壳重写）、`App.xaml`（合并字典）、`App.xaml.cs`（单例注入）、
`ViewModels/MainViewModel.cs`（`IsNavCollapsed`/`NavWidth`/`StatusKind`/`ToggleNavCommand`）、
`Core/Config/AgentSettings.cs`（`NavCollapsed` 读写）、`Host/AgentHost.cs`（`SetNavCollapsed`）、
两个 PC `csproj`（0.29.0 + 注释转 ASCII）。

## 2. 设计令牌

| 类别 | 值 |
| --- | --- |
| 背景 | Window `#F3F3F3` · Rail `#F3F3F3` · Content `#FAFAFA` · Card `#FFFFFF` |
| 描边 | Card `#E8E8E8` · Divider `#EDEDED` · Control `#DCDCDC` |
| 文字 | Primary `#1A1A1A` · Secondary `#5C5C5C` · Tertiary `#8A8A8A` · Disabled `#B0B0B0` |
| 强调 | `#0067C0` · hover `#005FA8` · pressed `#004F8C` · soft `#E6F0FA` |
| 状态 | Success `#0F7B0F` · Warning `#9D5D00` · Danger `#C42B1C` · Muted `#8A8A8A` |
| 圆角 | 控件 4 · 卡片 8 · 内层 12 |
| 字号 | 页标题 20 · 正文 14 · 说明 12 · 日志 Consolas 12 |

页面栏图标用内联 `PathGeometry`（Material Design Icons，Apache-2.0），与安卓 `ic_wk_*.xml` 同源，**不引入图标字体或图片资源**（保持「零外部 NuGet + 零资源文件」惯例）。

## 3. 关键实现取舍

1. **继续用 TabControl，只重写模板**——不换成 Button 列表。原因：`TabItemAutomationPeer` 自带
   `ISelectionItemProvider`，仓库现有 `pc/tools/uia_send_step1.ps1` 靠「文件」项的
   `SelectionItemPattern.Select()` 切页，换控件会直接打断该自动化。换模板后脚本零改动。
2. **自定义标题栏用 `WindowChrome.CaptionHeight=40`**，不用 `AllowsTransparency`——后者会关掉硬件
   加速与 Aero Snap/双击最大化。标题栏内按钮标 `IsHitTestVisibleInChrome=True` 才收得到点击。
   **窗口阴影**：`GlassFrameThickness` 必须是 `-1`（DWM 默认玻璃框），系统才会绘制原生投影。
   实测三档（四边外扩 20px 逐像素差分，同一桌面位置「有窗口 vs 最小化后」）：
   `0` → 四周全 0（零阴影）；`0,0,0,1` → 仍全 0；`-1` → 左/上/右/下平滑渐变（右缘峰值 −48）。
   `-1` 下客户区 inset 全 0、最大化行为不变（window 1934x1094 @ -7,-7 与改前一致）。
3. **折叠按钮放在外壳层而非 TabControl 模板内**——WPF 的 `TabControlAutomationPeer` 只暴露
   TabItem 与选中内容，模板内部件在 UIA 树里完全不可见（实测 `COLLAPSE_BUTTON_NOT_FOUND`）。
   视觉位置仍在页面栏左下角。
4. **`TabItem` 不设 `Foreground`**——`Foreground` 是继承属性，会泄漏进页面内容。首次实现时
   文件页的「暂无传输」「保存路径」被染成强调蓝（截图取样 RGB(0,103,192) 取证）。改为在模板内
   对 `Glyph`/`HeaderText` 做目标化 Setter。
5. **DataGrid 只做属性级样式**，不重写模板，保住排序、列宽拖拽与虚拟化。
6. **ScrollBar 不重写**：Win10 Aero2 默认滚动条本身已扁平，重写收益低、Thumb 尺寸依赖
   ViewportSize 与 Track 联动，风险高。
7. **新增持久化字段同时改 `LoadOrCreate` 与 `Save`**——`AgentSettings.Save` 是手写固定键集
   （非序列化器），漏一处就会在下次保存时静默丢值。单测直接断言 JSON 里出现 `"navCollapsed": true`。
8. **两个 PC csproj 的注释转为 ASCII**——它们原是历史 GBK 乱码（非法 UTF-8），WPF 的
   `GenerateTemporaryTargetAssembly` 阶段用 UTF-8 读取时直接报 `Invalid character ... Line 11`。
   实测无 BOM 的 UTF-8 XAML 可正常构建（已去 BOM 复验），阻断源只在 csproj。

## 4. 自动化验证

| 项 | 结果 |
| --- | --- |
| `dotnet build SimpleTouch.slnx` | **0 警告 0 错误** |
| PC 单测 | **151/151 绿**（149 存量 + 2 新：`navCollapsed` 缺失回退 false、Save→Load 往返且不丢既有字段） |
| UIA 页面栏 | `PAGES: 连接 \| 设置 \| 文件 \| 日志 \| 后续功能`（五个 TabItem 名称完整） |
| UIA 切页 | `uia_nav.ps1 -Select 设置/文件/日志/后续功能` 全部 `SELECTED`，内容随之切换 |
| 折叠/展开 | `uia_nav.ps1 -ToggleCollapse` → `COLLAPSE_TOGGLED`，栏宽 200↔64、文字隐藏、箭头翻转、名称在「收起/展开页面栏」间切换 |
| 折叠持久化 | 折叠后 `settings.json` 出现 `"navCollapsed": true`；杀进程重启仍为折叠态（截图核验） |
| 既有自动化兼容 | `uia_dump.ps1` 仍列出「启动连接」(enabled=True)、五个 TabItem；窗口 Title 仍为 `SimpleTouch Agent` |
| 单 VM 修复 | `grep -rn "new MainViewModel"` 全仓库仅 1 处（App）；托盘与窗口共用同一实例 |
| 最大化 | 点击「最大化窗口」→ 客户区 7px 内缩、按钮图标切 `E923`(还原)、提示改「还原」 |
| 关闭到托盘 | 点击「关闭窗口到托盘」→ 进程存活（`MainWindowHandle=0`，窗口隐藏） |
| 视觉核验 | 五页 + 折叠态 + 展开态 + 最大化态逐张截图（`tools/ui029_*.png`）确认无裁剪/错位 |
| 窗口阴影 | `GlassFrameThickness=-1`：差分法确认四边原生投影（右缘峰值 −48，外扩 20px 渐变）；客户区 inset 全 0；最大化 rect 1934×1094 @ -7,-7 与改前一致 |

## 5. 人工验收清单（隔离桌面无法点系统托盘，需人工）

1. **托盘恢复**：关闭窗口 → 双击托盘图标 / 右键「打开 SimpleTouch」→ 窗口恢复且布局正常。
2. **托盘退出**：右键「退出」→ 进程消失（任务管理器无 `SimpleTouch.Agent.Ui` 残留）。
3. **标题栏原生行为**：拖动移动、双击最大化/还原、贴边 Aero Snap（左/右/上）。
4. **高 DPI**：100% 与 150% 各看一遍——侧栏图标与文字对齐、卡片内控件不被裁、DataGrid 列宽正常。
5. **真机连一遍**：启动连接 → 标题栏状态点变绿、`StatusText` 显示「已连接: …」、**托盘 tooltip 同步**
   （单 VM 修复的直接体感）；顺便点开触摸板/快捷键确认功能未受影响。

## 6. 已知限制

- **无 PerMonitorV2 DPI 清单**：高 DPI 下由 WPF 系统级 DPI 缩放处理，跨不同缩放显示器拖动时可能有
  一次重排。列为后续可选项（需新增 `app.manifest` 并逐页复验）。
- **托盘菜单状态仍是静态可用性**：`TrayMenuState`（`Services/TrayIconService.cs`）仍是未被引用的
  死代码（0.28.0 起即如此），本次未动。
- **`settings.json` 与 host 双写**：连接期间由 `AgentHost.Settings` 写、未连接时由 VM 的
  `_localSettings` 写，两者写同一文件。本次按既有模式接入 `SetNavCollapsed`，未改变该架构。
- 折叠动画未做过渡（即时切换）：200↔64 用 `DoubleAnimation` 需在模板内挂双向 `DataTrigger`，
  实测无动画也足够利落，避免额外的不稳定面。

## 7. 定点回归清单（后续改动 PC UI 时重跑）

```bash
cd pc
dotnet build SimpleTouch.slnx                                  # 必须 0 警告（TreatWarningsAsErrors）
dotnet test SimpleTouch.Agent.Tests/SimpleTouch.Agent.Tests.csproj   # 151/151
dotnet run --project SimpleTouch.Agent.Ui                      # 或直接跑 exe
powershell -File tools/uia_dump.ps1                            # 五个 TabItem + 启动连接 enabled=True
powershell -File tools/uia_nav.ps1 -Select 文件                # SelectionItemPattern 切页
powershell -File tools/uia_nav.ps1 -ToggleCollapse             # 折叠并落盘
# 重启后：settings.json 应仍含 "navCollapsed": true，界面保持折叠
```