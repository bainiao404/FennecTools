# PC 屏幕时间管理设计方案（仅 PC 端，0.44.0）

> 状态：**已实施（2026-11-30；12-01 追加 128×72 热点图与连续使用提醒，PC-only）**。按 D6，实现已在
> `feature/0.44.0-screen-time`（基于 0.42.0-done）完成；**合并/发版仍排在
> 0.43.0 动态磁贴之后**，届时变基到 0.43 并统一 tag。
> 目标版本 **PC Qt 0.44.0（仅 PC）**；Android 在发版时保持 **0.43.0**；
> 线协议 **不加任何屏幕时间消息/caps**（0.43 的 v2.3 保持不变）。
> 前置：0.42.0 已提交并 tag `0.42.0-done`；0.43.0 动态磁贴尚未开始。
> 本功能与手机连接无关，Agent 单独运行即可统计。

## 1. 目标与边界

### 1.1 目标

在 PC Qt Agent 新增「屏幕时间」页，对标 MIUI 屏幕时间管理的核心信息与操作：

> 统计对象是 **PC 本机桌面/前台应用**，不是手机屏幕时间；手机端不展示、不上报、
> 不参与本功能，也不产生任何协议流量。

- 今日使用总时长 + 每日目标完成度；
- 应用使用排行（时长、占比、使用次数）；
- 最近 7 天趋势 + 今日 24 小时分布；
- 解锁次数 / 最长连续使用 / 亮屏时长；
- 每应用每日使用限额（80%/100% 提醒）；
- 每日总时长目标；
- 停用时间（到点提醒休息）；
- 数据仅本机、不上传、可一键清除。

### 1.2 非目标

- 不做手机端屏幕时间，不改 Android、不改协议、不改 Android `settings.json` v4。
- 不做通知数量统计（Windows 无稳定公开计数接口，需 WinRT 通知监听）。
- 不做进程杀死/挂起/内核级拦截；V1 限额**只提醒**，不做自动最小化/窗口干预，
  也远不是家长控制。后续如需强制可再评估。
- 不做云同步、周报分享、账号体系、PIN 锁。
- 不做 Windows 服务/开机常驻；只在 Agent 进程运行时统计。
- 不记录窗口标题、键盘输入、截图、网页内容。

### 1.3 MIUI 功能映射

| MIUI 屏幕时间管理 | PC 对应 | 本版 |
| --- | --- | --- |
| 今日屏幕时间 | 今日使用时长（active）+ 亮屏时长 | ✅ |
| 应用使用排行 | 前台应用时长/占比/使用次数排行 | ✅ |
| 使用时长分布 | 最近 7 天柱状图 + 今日 24 小时分布 | ✅ |
| 解锁次数 | WTS 解锁事件计数 | ✅ |
| 通知数量 | —（无稳定接口） | ❌ |
| 应用使用限额 | 每应用每日限额 + 80%/100% 提醒（V1 不自动干预） | ✅ |
| 停用时间 | 时间段提醒（默认只提醒，不锁机） | ✅ |
| 专注模式 | —（V1 不做强制屏蔽） | ❌ |

## 2. 统计口径（D2）

### 2.1 三个时长

- **亮屏时长 `screen_on`**：会话已解锁 && 显示器点亮 && 非睡眠/断线。
- **使用时长 `active`**：`screen_on` && 距最后一次键鼠输入 ≤ 空闲阈值（默认 **5 分钟**）。
- **空闲**：`screen_on` 中超过阈值的部分；只累计亮屏，不累计使用。

主指标、周趋势、限额、每日目标都用 `active`；页面副标题同时展示 `screen_on`，避免
“挂机也算”的争议。空闲阈值可选 **1 / 5 / 10 / 30 分钟**，另设 **0 = 关闭空闲判定
（始终按亮屏口径计 active）**，默认 5 分钟。实现上 0 是特例，不能直接用
`idle <= 0` 判断。

### 2.2 状态机

```text
DISABLED ──开启──> TRACKING
TRACKING --锁屏/断线/睡眠/灭屏--> PAUSED
PAUSED   --解锁/连接/唤醒/亮屏--> TRACKING
TRACKING --idle > 阈值---------> IDLE（累计 screen_on，不累计 active）
IDLE     --键鼠输入------------> TRACKING
```

- 1 秒 tick；`dt` 取 `QElapsedTimer` 单调时钟，正常约 1000ms。
- `dt > 5s` 视为睡眠/事件循环阻塞/时钟异常，**丢弃该段**（不补记）。
- 跨天：本地日期变化时先落盘旧日，再初始化新日；跨天瞬间的连续 session 分段。
- 时钟回拨/前跳：时长只信单调时钟；sample 同时带 `wall_ms`，若 wall 与单调时钟偏差
  > 2 分钟，丢弃该 tick 并保持当前日期，避免跨天分桶被系统改时间污染。
- 崩溃：每 60 秒绝对快照落盘，最多丢 60 秒；重启从 DB 恢复当日并继续。
- 解锁计数：只统计 `WTS_SESSION_UNLOCK` 事件；重启后的首次登录不计（页面文案写明）。

### 2.3 应用归因

- `GetForegroundWindow()` + `GetWindowThreadProcessId()` → `QueryFullProcessImageNameW`；
  绝对路径转小写、统一 `\` 作为 `appKey`。
- **UWP**：前台是 `ApplicationFrameHost.exe` 时，找子窗口
  `Windows.UI.Core.CoreWindow` 的 PID 再取真实进程；失败回退 `protected`。
- **桌面**：`Progman` / `WorkerW` / `Shell_TrayWnd` → `shell:desktop`「桌面」。
- **自身**：Agent 窗口 → `self`「SimpleTouch」。
- **受限/提权进程**：`OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION)` 失败 →
  `protected`「受保护的应用」（聚合，不记录标题）。
- **系统壳**：`SearchHost` / `StartMenuExperienceHost` / `ShellExperienceHost` /
  `TextInputHost` 在排行中合并显示为「系统界面」，不参与限额；DB 仍按原 appKey 记录。
- 显示名：版本资源 `FileDescription` / `ProductName`（`Version.lib`），回退文件名去扩展名；
  按 `appKey` 缓存；前台解析结果按 HWND/PID 缓存 10s，避免每秒 `OpenProcess`。
- 1 秒采样对应用切换最多 1 秒误差，统计用途足够；本版不引入
  `EVENT_SYSTEM_FOREGROUND` hook（后续可加，用于亚秒级切换精度）。

## 3. UI 设计（D5）

### 3.1 导航与索引

- 新增导航项「时间」，0-based index **6**，位于「磁贴」之后、「日志」之前。
- 「日志」6 → 7，「后续功能」7 → 8；保留「后续功能」页。
- `--page 6` 打开时间页；`GateWindow::showPage`、`show_page` 注释、UIA 脚本同步更新。
  `uia_tile_probe.ps1` 按第 6 行（1-based）= 磁贴，不受影响。
- 图标复用 `st_ui/icons/clock.svg`；页面标题「屏幕时间」，副标题
  「仅统计本机使用情况，数据保存在本地，不上传。」

### 3.2 页面布局

```text
屏幕时间                                                    [仅本机] [设置]
┌ 今日使用 ─────────────────────────────┐ ┌ 使用趋势 ──────────────────────┐
│  6 小时 24 分           ◠ 76%         │ │  8h ┤                          │
│  目标 8 小时 · 还差 1 小时 36 分       │ │  6h ┤        ▂   ▅   ▃   █     │
│  解锁 23 次 · 最长连续 1h 48m          │ │  4h ┤  ▃  █  ▄  █  █  █  █     │
│  亮屏 7h 02m · 空闲 38m                │ │  0h └  一  二  三  四  五  六  日│
│  [Chrome██][VS Code██][桌面█][其他░]   │ │  [最近 7 天] [今天 24 小时]     │
└────────────────────────────────────────┘ └────────────────────────────────┘
┌ 应用使用排行 ─────────────────────────────────────── [今天|本周] ─────────┐
│ [icon] Google Chrome      2h18m  ████████████░░░░░ 36%   限额 3h  [>]   │
│ [icon] Visual Studio Code 1h42m  ████████░░░░░░░░░ 27%              [>]   │
│ [icon] 桌面               0h48m  ████░░░░░░░░░░░░░ 13%              [>]   │
│ …                                                                         │
└────────────────────────────────────────────────────────────────────────────┘
┌ 使用限额 ──────────────────────────────┐ ┌ 停用时间 ──────────────────────┐
│ Chrome  2h18m / 3h   已用 76%  [编辑] │ │ [开] 23:00 – 07:00             │
│ [添加限额]                             │ │ 到点仅提醒休息，不锁定电脑      │
└────────────────────────────────────────┘ └────────────────────────────────┘
```

- 顶部两卡：左「今日使用」+ 环 + Top5 堆叠占比条；右「使用趋势」7 天/24 小时切换。
- 中部整宽：应用排行，行内图标/名称/时长/占比条/限额状态；点击行进应用详情。
- 排行下方整宽：**输入统计**卡（键盘按键/鼠标点击/滚轮格/鼠标移动像素 + 最近 7 天合计）。
- 底部两卡：使用限额列表 + 添加按钮；停用时间开关/时间段/说明。
- 空态：统计关闭 → 「开启屏幕时间统计」按钮；无数据 → 「今天还没有使用记录」。
- Gate 模式（controller == nullptr）→ 整页说明「Gate 模式未启用屏幕时间」。

### 3.3 控件与实现

| 控件 | 实现 |
| --- | --- |
| 今日目标环 | `ScreenTimeRing` 自绘（QPainter 圆弧，含中心时长），无目标时只显示数字 |
| 7 天/24 小时趋势 | `UsageBarChart` 自绘柱状图，hover `QToolTip`，今天/当前小时高亮 |
| Top5 占比条 | `StackedUsageBar` 自绘圆角分段条 + 图例 |
| 排行行 | 自定义 `QWidget`：`QFileIconProvider` 图标缓存、进度条、限额 tag |
| 输入统计 | 4 个今日数值 + 最近 7 天合计；数字用 `QLocale` 千分位；关闭时显示“—”。 |
| 应用详情 | `QDialog`：今日/本周时长、使用次数、限额编辑、打开文件位置 |
| 限额编辑 | `QDialog`：应用选择（今日排行 + 浏览 exe）、每日分钟、启用 |
| 设置 | `QDialog`：统计开关、空闲阈值、每日目标、保留天数、清除记录、隐私说明 |
| 刷新 | 页面可见时 5s `QTimer` 拉快照；`hideEvent` 停止 |
| 通知 | `AppController::screenTimeNotice` → `QSystemTrayIcon::showMessage`；页面内同时显示状态条 |

- 限额编辑的应用选择器排除 `shell:desktop` / `self` / `protected` 等非真实 exe 项。

- 深浅色：标准控件复用全局 QSS 的 `card` / `rowTitle` / `rowSub` / `tagAccent` /
  `tagWarn` / `tagDanger` / `secondary` / `accent` 等 objectName；自绘控件提供
  `set_dark(bool)`，由 `GateWindow::applyTheme` / `setDarkTheme` 下发。
- 颜色：主 accent `#3482FF`；正常 `#35C759`；预警 `#FF9F0A`；超限 `#FF3B30`；
  Top5 分段使用 accent/青/紫/橙/灰。
- 无障碍/UIA：所有可操作控件设置 `accessibleName`，关键控件同时设置
  `automationId`（沿用现有 UIA 模式）。
- DPI：100/125/150/200% 下 UIA 探针 0 失败；截图存档 `pc/out/ui-shots/`。

### 3.4 交互细节

- 排行「今天/本周」segmented：本周按 DB `usage_hour` 聚合 7 天。
- 限额进度 >80% 橙色，>=100% 红色；行内 tag 显示「已到限额」，次日重新计算；
  V1 不自动最小化。
- 每日目标为 0 时不画环，只显示「今日使用」；目标可 30–1440 分钟。
- 关闭统计后页面保留历史可看，顶部显示「统计已关闭」和开启按钮。

## 4. 采集架构

### 4.1 Win32 API

| 用途 | API / 库 | 说明 |
| --- | --- | --- |
| 前台窗口 | `GetForegroundWindow` / `GetWindowThreadProcessId` | 1s 轮询 |
| 进程路径 | `OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION)` + `QueryFullProcessImageNameW` | 受限进程走回退 |
| UWP 归因 | `EnumChildWindows` / `FindWindowExW` 找 `Windows.UI.Core.CoreWindow` | ApplicationFrameHost 场景 |
| 空闲 | `GetLastInputInfo` + `GetTickCount` | DWORD 回绕安全 |
| 锁屏/解锁/断线 | `WTSRegisterSessionNotification` + `WM_WTSSESSION_CHANGE` | 链接 `Wtsapi32.lib`；初始态 + 每 30s 复核用 `WTSQuerySessionInformation(WTSSessionInfoEx)` 兜底 |
| 灭屏/亮屏 | `RegisterPowerSettingNotification(GUID_SESSION_DISPLAY_STATUS)` + `WM_POWERBROADCAST` | 用 `DEVICE_NOTIFY_WINDOW_HANDLE`；`PowerSettingRegisterNotification` 在本机返回 87，已改用 User32 版本；失败时假定亮屏，靠 idle/gap 兜底 |
| 睡眠/唤醒 | `PBT_APMSUSPEND` / `PBT_APMRESUMEAUTOMATIC` | 另有 5s gap 兜底 |
| 隐藏通知窗 | `CreateWindowExW` 0×0 隐藏顶层窗口（`WS_POPUP` + `WS_EX_TOOLWINDOW`） | 不显示、不进 Alt-Tab；接收 WTS/电源消息 |
| 应用图标 | `QFileIconProvider`（UI 线程 + 缓存） | 失败用首字母色块 |

> WTS 通知对 message-only 窗口的兼容性因系统而异，本设计用 0×0 隐藏顶层
> `WS_EX_TOOLWINDOW` 窗口，主机线程消息循环接收；启动时主动查询一次初始锁屏状态。

### 4.2 模块分层

```text
st_platform/DesktopMonitor         Win32 采样 + 会话/电源事件 → DesktopSample
st_domain/ScreenTimeTracker        纯状态机/分桶/跨天（可注入 fake sample）
st_domain/ScreenTimeLimitEvaluator 80%/100% 触发判定（幂等，fired 由 host 持久化）
st_host/ScreenTimeService          1s 定时、内存快照、60s 落盘、限额/目标通知
st_host/SqliteScreenTimeRepository screen_time.db
st_host/AppController              生命周期、settings、UI facade
st_ui/ScreenTimePage               页面/自绘图表/对话框
```

- 依赖方向：domain 不依赖平台；platform 不依赖 Qt Widgets（允许 QtCore）；
  host 组装；UI 只依赖 controller 的 facade 与 domain 模型。
- `DesktopMonitor` 通过 `ScreenTimeSource` 接口暴露 `sample()`，测试可注入假数据。
- 1s tick 在主线程 QTimer；`dt` 由 service 用 `QElapsedTimer` 计算后交给 tracker。
- 应用切换/锁屏/亮屏事件只更新状态位；每秒统一采样一次，避免事件与定时器竞争。

### 4.3 生命周期

- `AppController` 构造后创建 `ScreenTimeService`；`screenTimeEnabled` 时 start，
  `shutdown()` 时 flush + stop。
- 与连接状态完全解耦：未连接手机、未配对、蓝牙关闭都照常统计。
- 单实例由 `QLocalServer` 保证，不会双计数。
- 不做 Windows 服务；Agent 退出即停止统计。页面/设置说明「仅 Agent 运行时统计」。
- 开机自启沿用现有 `--autostart`/用户启动项，本版不自动注册启动项。

### 4.4 输入统计（0.44.0 追加）

- 指标（全局、按日/小时）：**键盘按键次数**、**鼠标点击次数**、**滚轮格数**、
  **鼠标移动像素**（相邻事件的曼哈顿距离）。
- 采集：`st_platform/InputStatsMonitor` 安装 `WH_KEYBOARD_LL` + `WH_MOUSE_LL`（主线程
  消息循环），回调只做整数计数；键盘按 VK 去重自动重复（按下/松开表），不保存 VK 值。
- **排除注入输入**（`LLKHF_INJECTED`/`LLMHF_INJECTED`）：SimpleTouch 手机注入、自动化
  脚本不计入；`--probe input-stats --include-injected` 仅供诊断/验收。
- Service 每 1 s `take_delta()`；仅当会话/亮屏/未锁屏时交给 tracker（锁屏期间的按键
  delta 丢弃）；tracker 按本地小时分桶，随 60 s 绝对快照落盘 `input_day/input_hour`。
- 隐私：不记录按键内容、VK 码、鼠标坐标、窗口标题；只存聚合次数/像素。
- 设置键 `screenTimeInputStatsEnabled` 默认开启；关闭时卸载 hooks，历史数据保留。
- UI：排行榜下方新增「输入统计」卡（4 个今日指标 + 最近 7 天合计 + 隐私说明）；
  设置弹层新增「统计键盘/鼠标输入（仅次数与移动像素）」开关。

### 4.5 键盘/鼠标输入热点图（0.44.0 追加，D11–D13）

- **目标**：在时间页内嵌两张热图，把 4.4 的聚合计数展开到「哪个键用得多」与
  「屏幕上哪里点击/活动多」，不引入按键内容或轨迹。
- **键盘**：
  - 低层键盘钩子在原有去重逻辑上按**物理按键**累加次数：`VK` 作为键码，
    小键盘 Enter 用 `0x10D`（`VK_RETURN + LLKHF_EXTENDED`）与主 Enter 区分；
  - UI 使用标准 104 键 ANSI 布局（主键区 + 导航区 + 小键盘）；未映射的媒体/IME
    键在页脚计入「其他键」；
  - 每个键只保存当日**聚合按下次数**，不保存按下/松开时间、顺序或文本。
- **鼠标**：
  - 点击：在 `WM_*BUTTONDOWN` 时取 `MSLLHOOKSTRUCT.pt`，归一化到虚拟桌面的
    `128×72` 网格（`screen_time_heat_cell`，边界外忽略），每个网格只加 1；
  - 移动：不记录轨迹；Service 在每秒 tick 用 `GetCursorPos` 采样一次，把光标所在
    网格 +1（即「光标停留/活动密度」），锁屏/灭屏/断线时不采样；
  - UI 提供「移动 / 点击 / 叠加」三个图层，默认叠加；网格用平滑热力+点击热点叠加；
  - 保存的只有 `(day, kind, cell, count)`，不保存原始坐标、移动路径或时间。
- **采集门控**：`screenTimeInputStatsEnabled` 开启 hooks；新增
  `screenTimeInputHeatmapEnabled`（默认开启，D11）控制逐键/网格明细。关闭明细时
  仍保留 4 个聚合指标；关闭总开关时两者都停止并卸载 hooks。
- **注入过滤**沿用 4.4：只统计物理输入；`--include-injected` 仅诊断/验收。
- **存储**：按日绝对快照，只 flush 有变化的键/网格（dirty set）；今日从内存读，
  历史按日 SQL `SUM`，页面 1/7/30 天切换；30 天依赖 retention ≥30（默认 90）。
- **UI**：输入统计卡下方新增「输入热点图」标题行（今日/7 天/30 天）与两张卡：
  「键盘热图」（104 键、悬停显示单键次数、峰值/其他键页脚）与「鼠标热图」
  （虚拟桌面比例、移动/点击/叠加、图例与采样/点击合计）。浅/深色均可用。

## 5. 数据模型与存储（D4）

### 5.1 SQLite schema（`screen_time.db`，schema v4）

```sql
PRAGMA journal_mode=WAL;

CREATE TABLE IF NOT EXISTS meta (
  key TEXT PRIMARY KEY, value TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS app (
  app_key TEXT PRIMARY KEY,
  exe_path TEXT NOT NULL DEFAULT '',
  display_name TEXT NOT NULL,
  last_seen_at_ms INTEGER NOT NULL DEFAULT 0
);

CREATE TABLE IF NOT EXISTS usage_hour (
  day TEXT NOT NULL,              -- 本地 YYYY-MM-DD
  hour INTEGER NOT NULL,          -- 0..23
  app_key TEXT NOT NULL,
  active_ms INTEGER NOT NULL DEFAULT 0,
  launches INTEGER NOT NULL DEFAULT 0,
  PRIMARY KEY (day, hour, app_key)
) WITHOUT ROWID;

CREATE TABLE IF NOT EXISTS day_stat (
  day TEXT PRIMARY KEY,
  active_ms INTEGER NOT NULL DEFAULT 0,
  screen_on_ms INTEGER NOT NULL DEFAULT 0,
  unlock_count INTEGER NOT NULL DEFAULT 0,
  longest_session_ms INTEGER NOT NULL DEFAULT 0,
  launches INTEGER NOT NULL DEFAULT 0,
  first_active_at_ms INTEGER NOT NULL DEFAULT 0,
  last_active_at_ms INTEGER NOT NULL DEFAULT 0
) WITHOUT ROWID;

CREATE TABLE IF NOT EXISTS fired (
  day TEXT NOT NULL,
  kind TEXT NOT NULL,             -- limit80 | limit100 | goal
  ref TEXT NOT NULL,              -- app_key 或空
  at_ms INTEGER NOT NULL,
  PRIMARY KEY (day, kind, ref)
) WITHOUT ROWID;

CREATE TABLE IF NOT EXISTS input_day (
  day TEXT PRIMARY KEY,
  key_presses INTEGER NOT NULL DEFAULT 0,
  mouse_clicks INTEGER NOT NULL DEFAULT 0,
  wheel_notches INTEGER NOT NULL DEFAULT 0,
  mouse_move_px INTEGER NOT NULL DEFAULT 0
) WITHOUT ROWID;

CREATE TABLE IF NOT EXISTS input_hour (
  day TEXT NOT NULL,
  hour INTEGER NOT NULL,
  key_presses INTEGER NOT NULL DEFAULT 0,
  mouse_clicks INTEGER NOT NULL DEFAULT 0,
  wheel_notches INTEGER NOT NULL DEFAULT 0,
  mouse_move_px INTEGER NOT NULL DEFAULT 0,
  PRIMARY KEY (day, hour)
) WITHOUT ROWID;

-- schema v4（0.44.0 热点图，additive；v3→v4 双倍网格迁移）
CREATE TABLE IF NOT EXISTS key_heat (
  day TEXT NOT NULL,
  key_code INTEGER NOT NULL,      -- VK；小键盘 Enter=0x10D
  count INTEGER NOT NULL DEFAULT 0,
  PRIMARY KEY (day, key_code)
) WITHOUT ROWID;

CREATE TABLE IF NOT EXISTS pointer_heat (
  day TEXT NOT NULL,
  kind INTEGER NOT NULL,          -- 0=移动采样，1=点击
  cell INTEGER NOT NULL,          -- 0..9215 (128x72)
  count INTEGER NOT NULL DEFAULT 0,
  PRIMARY KEY (day, kind, cell)
) WITHOUT ROWID;
```

- DB 路径：`<config-dir>/screen_time.db`；`--config-dir` 时跟随自定义目录。
- **v3→v4 网格迁移**：v3 的 `pointer_heat.cell` 是 64×36；打开时把旧格 `(row,col)`
  映射到 128×72 的 2×2 块左上角（`cell=(cell/64)*256+(cell%64)*2`），再置
  `user_version=4`；v2 库直接建表为空。旧数据保留但呈块状，之后新采样为细网格。
- 明细保留 90 天、`day_stat` 保留 730 天、`fired` 保留 90 天（retention 可调 30/90/180/365）。

### 5.2 写入策略

- **内存是唯一实时源**；每 60 秒把当日 dirty 行**绝对写回**（`UPSERT SET`，不做累加），
  幂等、防重试双计；dirty 行与 `day_stat` 放在**同一事务**，避免崩溃后明细/汇总不一致。
  应用切换/跨小时/跨天标记 dirty。
- `fired` 在触发时立即写入（单条小事务），避免重启后重复提醒。
- `day_stat` 表写绝对 `active_ms` / `screen_on_ms` / `unlock_count` / `longest_session_ms` /
  `first_active_at_ms` / `last_active_at_ms` / `launches`；`input_day` / `input_hour` 同事务
  绝对写回（键鼠次数/滚轮/移动像素）。
- `key_heat` / `pointer_heat` 同事务、只写 dirty 键/网格的**当日绝对计数**；
  保存失败时与 `usage_hour` 一样进入 pending 合并，下一轮重试，避免丢分钟级增量。
- `fired` 记录当日已触发的 80%/100%/目标，重启不重复提醒。
- 读：启动加载当日 `usage_hour` + `day_stat` + `fired`；限额配置由
  `AgentSettings::screenTimeLimits` 提供（settings.json 是限额的唯一真源），
  7 天/本周排行按需 SQL；页面 5s 快照直接读内存。
- 写入在主线程同步执行，单次约 1ms、每分钟一次；使用独立 SQLite 连接名，避免与
  messages 的 Worker 连接冲突；若实测 AV 卡顿，再迁独立 DB 线程（复用 messages 的 Worker 模式）。
- 关闭/切页不强制 flush；`aboutToQuit` 与 `shutdown()` 兜底 flush。

### 5.3 保留、清理、损坏

- 启动时 + 每 24h 清理：`usage_hour` / `input_hour` / `key_heat` / `pointer_heat` < retention、
  `day_stat` < 730 天、`fired` < 90 天。
- DB 损坏/无法打开：rename 为 `screen_time.db.bad-<ts>`，重建空库，日志 + 页面提示；
  不阻塞 Agent 启动。
- 「清除使用记录」：删除 `usage_hour` / `day_stat` / `fired` / `input_day` / `input_hour` /
  `key_heat` / `pointer_heat`；限额配置在 settings.json，保持不动；同步重置内存当日快照
  （不中断统计）；可选 `VACUUM`。
- 时区变化：日期按本地日历分桶；跨时区/手动改日期不做历史重算（文档说明）。

### 5.4 settings.json 新增键（全部 additive，不 bump version）

```jsonc
{
  "screenTimeEnabled": true,          // 默认开启；仅本机
  "screenTimeIdleSeconds": 300,       // 秒；0=关闭空闲判定（仅亮屏）；可选 60/300/600/1800
  "screenTimeDailyGoalMinutes": 0,    // 0=不设目标；30..1440
  "screenTimeRetentionDays": 90,      // 30/90/180/365
  "screenTimeInputStatsEnabled": true, // 键盘/鼠标聚合统计；默认开
  "screenTimeInputHeatmapEnabled": true, // 逐键/128x72 网格热点明细；默认开（D11）
  "screenTimeQuietEnabled": false,
  "screenTimeQuietStart": "23:00",
  "screenTimeQuietEnd": "07:00",
  "screenTimeLimits": [
    {
      "app": "c:\\program files\\google\\chrome\\application\\chrome.exe",
      "name": "Google Chrome",
      "minutes": 180,
      "enabled": true
    }
  ],
  "screenTimeBreakReminders": [      // 连续使用提醒；空数组=关闭（默认）
    {
      "app": "c:\\program files\\google\\chrome\\application\\chrome.exe",
      "name": "Google Chrome",
      "minutes": 45                  // 1..480
    }
  ]
}
```

- `screenTimeLimits` 上限 64，按 `app` 去重；`app` 按平台 appKey 规则规范化
  （绝对路径、小写、反斜杠）；解析时 clamp 分钟 1..1440。
- V1 限额只有 `enabled` + `minutes`；后续若加最小化/严格模式，再 additive 增加 `action`。
- `screenTimeBreakReminders` 上限 64、按 `app` 去重、`minutes` clamp 1..480；
  空数组=关闭（默认）。无新增 SQLite 表。
- `screenTimeIdleSeconds` clamp 0..3600；goal 0..1440；retention 30..365。
- 未知键继续由 `AgentSettings::raw_` 保留，不影响旧 .NET 配置。

## 6. 限额与停用时间（D3 / D8）

### 6.1 触发规则

- 每应用每日额度 `daily_minutes`；用量达到 **80%** 发一次提醒；达到 **100%** 再发一次提醒。
- 每个 `(day, appKey, 阈值)` 只触发一次；`fired` 持久化，重启不重复。
- 编辑/启用某应用的限额后，清除该 app 当日的 `limit80` / `limit100` fired；
  下一次评估按新额度判断（可能立即触发 80%/100%）。
- 达到 100% 后行内 tag 显示「已到限额」，次日按新的一天重新计算。
- 每日总目标独立：达到 100% 发一次提醒（`fired` ref 为空）。
- 统计关闭时不评估、不提醒。

### 6.2 提醒方式（V1 仅提醒）

| 触发 | 行为 |
| --- | --- |
| 应用 80% | 托盘通知「Chrome 今日已用 2 小时 24 分，达到限额的 80%」 |
| 应用 100% | 托盘通知「Chrome 今日已用 3 小时，已达到限额」；页面 tag「已到限额」 |
| 每日目标 100% | 托盘通知「今日使用已达目标 8 小时」 |
| 停用时间开始 | 托盘通知「停用时间已开始，建议休息」 |
| 应用连续使用阈值 | 托盘通知「Chrome 已连续使用 45 分钟，建议休息一下」；每轮一次 |

- V1 **不自动最小化、不杀进程、不挂起、不注入**；用户可关闭/编辑限额或退出 Agent。
- 后续可选（需再次确认）：到点最小化一次、严格反复最小化；届时 additive 增加
  `action` 字段与平台窗口动作。
- 托盘通知用 `QSystemTrayIcon::showMessage`；页面状态条与限额 tag 始终可见。

### 6.3 停用时间

- 开关默认关；`start`/`end` 为 `HH:mm`，支持跨午夜（23:00–07:00）。
- 进入时间段时发一次托盘提醒「停用时间已开始，建议休息」；退出时重置。
- V1 只提醒，**不锁定电脑、不改灰度/静音**；「到点锁定工作站」列入后续可选，
  需用户单独确认。

### 6.4 连续使用提醒（0.44.0 追加，D14）

- **默认关闭**：配置为空即关闭；按应用逐条 `screenTimeBreakReminders`
  `{app,name,minutes}` 开启，`minutes` 1..480（默认 45），最多 64 条，按 appKey 去重。
- **连续口径**：只统计当前前台应用在 `active` 状态下的不间断时长；以下任一情况清零并
  开始新的一轮：切换应用、空闲超过阈值、锁屏/灭屏/会话断开、跨天、重启 Agent。
- **触发**：同一轮内首次达到该应用阈值时发一次托盘提醒
  「%1 已连续使用 %2，建议休息一下。」；继续使用不重复，直到切换/中断后开始新一轮。
  阈值编辑/删除或统计开关变化时清空评估状态，按新配置重新判断。
- **不落盘**：提醒触发标记只在内存，随会话结束消失；不新增表、不写 `fired`，重启后
  从 0 开始计时。
- **UI**：时间页底部新增「连续使用提醒」卡（默认关闭提示、应用行/阈值/编辑、添加提醒）；
  添加/编辑弹层复用最近 30 天应用列表 + 浏览 exe + 阈值 1–480 分钟，可删除规则。
- **实现**：`ScreenTimeTracker` 维护 `current_app_key/current_app_ms`；
  `ScreenTimeBreakEvaluator` 纯函数评估（每轮一次）；Service 复用 1 s tick，
  与限额/静音通知共用 `ScreenTimeNotice`（新增 `BreakReminder`）。
- **隐私**：只使用既有 appKey/显示名与阈值；不新增采集内容，不上传。

## 7. 隐私与安全

- 只记录：应用路径/显示名、时长、次数、解锁/亮屏事件、限额/连续提醒配置；输入统计只记
  按键/点击/滚轮**次数**与鼠标**移动像素**；热点图额外保存**每个按键的聚合次数**
  （VK 键码，无文本/顺序/时间）与 **128×72 虚拟桌面网格**的光标采样/点击计数
  （无原始坐标/轨迹）。**不记录按键内容、输入顺序、原始坐标、窗口标题、URL、
  剪贴板、截图或网络内容。**
- 热点图明细默认开启（D9）；设置页可单独关闭，关闭后保留已存聚合数据，可一键清除。
- 数据只写本机 `<config>/screen_time.db`，不做任何网络上传/协议同步。
- 页面固定展示「仅本机统计」；设置页提供「清除使用记录」二次确认。
- DB 未加密（低敏感数据）；如后续需要，可加 DPAPI/Windows Hello，不在本版。
- V1 限额只发通知，不执行任何进程/窗口操作，不读写目标应用数据。

## 8. 测试与验收

### 8.1 单元测试（`st_tests`）

- `screen_time_test.cpp`
  - 正常 tick 累计 active/screen_on，app 排行与占比正确；
  - 空闲边界：`idle == threshold` 仍计，`idle > threshold` 停止；阈值 0 时纯亮屏；
  - 锁屏/断线/灭屏暂停，恢复继续；解锁计数；
  - `dt > 5s` gap 丢弃；跨天分段/落盘；时钟跳变；
  - 应用切换与使用次数；桌面/自身/受限 appKey；
  - 限额 80/100 精确边界、每阈值仅一次、编辑后重新触发、重启 fired 去重；
  - 输入统计按小时分桶/flush/load、跨天清零；仓储 input_day/input_hour roundtrip/
    range/clear；设置开关 roundtrip。
  - 热点图：网格 helper 边界/负虚拟桌面原点；逐键与网格 delta 累积、dirty flush
    绝对计数、load 不重写、跨天清零；仓储 key_heat/pointer_heat roundtrip/range/
    prune/clear/schema v2→v3→v4 原地升级（v3 网格迁移）。
  - 连续使用：current_app_key/current_app_ms 跨 tick 累积、切换/空闲/暂停重置、
    重启从 0；break evaluator 每轮一次、应用切换/空闲后重置、无规则=关闭、
    多规则按 appKey 匹配；settings 连续提醒 roundtrip/dedupe/clamp/空数组默认关闭。
  - 每日目标只触发一次。
- `sqlite_screen_time_repository_test.cpp`
  - 建库/迁移、绝对 UPSERT 幂等、当日恢复、7 天/本周查询、retention、损坏重建、
    清除记录保留限额。
- `agent_settings_test.cpp` 增补新键 roundtrip/default/clamp/未知键保留。

### 8.2 平台探针

- `st_agent --probe screen-time --seconds 30`：每秒输出一行 JSON
  `{t, app_key, name, idle_ms, locked, display_on, dt_ms}`，用于人工核对。
- `st_agent --probe input-stats --include-injected`：输出键/点击/滚轮/移动像素 +
  `key_counts` / `move_cells` / `click_cells`（hex 键码/网格）；用于快速验证键盘
  热点与 1 Hz 光标采样。控制台构建下低层鼠标按钮钩子的事件投递依赖 Qt 消息循环，
  鼠标点击/滚轮/移动像素路径以**生产 UI**（QApplication）的 DB 结果为准（见 8.4）。
- 手工场景：记事本/Chrome 各用 2 分钟；Win+L 1 分钟；关闭显示器 1 分钟；
  睡眠/唤醒；空闲阈值设 30s 后离开 60s；检查 active/screen_on 差异。

### 8.3 UIA / 截图

- 新增 `pc/st_ui/tools/uia_screen_time_probe.ps1`：
  - 导航「时间」可达；页面标题/今日时长/趋势卡/排行/限额/设置控件存在；
  - 热点图标题行/两张热图/统计行/时间范围/鼠标图层存在；范围切换独占、
    图层切换选中、明细开关写入并恢复；
  - 连续提醒卡/添加按钮存在；弹层列表/阈值/浏览/删除/保存存在；预填已有规则，
    修改阈值落盘，改回原值恢复；
  - 添加 1 分钟限额 → 列表出现；编辑/删除；
  - 关闭/开启统计；清除记录二次确认；
  - 100/125/150/200% DPI 0 失败。
- `--grab` 输出浅色/深色、1280×820 与 150% 截图到 `pc/out/ui-shots/`。
- Gate 模式页面不崩溃、不启动定时器。

### 8.4 E2E 验收清单

1. 开启统计，记事本使用 2 分钟 → 今日时长 +2m，排行出现「记事本」。
2. Chrome 1 分钟 + 记事本 1 分钟 → 排行分别约 1m，占比正确。
3. 空闲阈值 30s：无输入 60s → active 停在 ~30s，screen_on 继续增长；移动鼠标恢复。
4. Win+L 1 分钟 → active/screen_on 均不增长；解锁次数 +1。
5. 关闭显示器 1 分钟 → 不增长；亮屏恢复继续。
6. 睡眠/唤醒 2 分钟 → 不计入；无跨天/异常大数。
7. 限额 1 分钟 + notify → 48s 左右 80% 提醒，60s 100% 提醒；同日不重复。
8. 限额 1 分钟 + 仅提醒 → 48s 左右 80% 通知，60s 100% 通知；同日不重复；
   编辑为 2 分钟后 fired 清除，再次越过新阈值时重新提醒。
9. 退出 Agent 再启动 → 今日数据保留；杀进程最多丢 60s。
10. 跨天（可用单元测试）→ 旧日保留，新日从 0 开始。
11. 未连接手机/蓝牙关闭 → 统计与页面正常，协议无任何新帧。
12. 热点图：种子/真实输入后键盘对应键与鼠标点击/移动网格着色；今日/7 天/30 天
    切换数据正确；关闭明细开关后两张图显示空态，重开恢复；重启后数据保留。
13. 连续提醒：为记事本设 1 分钟阈值 → 连续使用约 1 分钟收到一次托盘提醒；切换到
    其他应用再回来 → 重新计时；空闲/锁屏后重置；删除规则后不再提醒；无规则时默认关闭。
14. UIA 四档 DPI 0 失败；浅/深色截图通过。

## 9. 里程碑

| 阶段 | 内容 | 预估 |
| --- | --- | --- |
| P0 | domain 模型/Tracker/LimitEvaluator + settings 键 + SQLite repo + 单测 | 1.5d |
| P1 | `DesktopMonitor`（WTS/电源/前台/空闲）+ `ScreenTimeService` + AppController 接线 + `--probe` + 托盘通知 | 1.5d |
| P2 | `ScreenTimePage` 页面/自绘图表/排行/应用详情/限额/设置对话框 + 深浅色/空态 | 2d |
| P3 | 停用时间提醒、清除/保留、异常兜底、通知去重/编辑重置 + UIA | 1d |
| P4 | 桌面 E2E、截图、验收文档、版本/打包/发布说明、任务继承更新 | 1d |

总计约 **6–7 个工作日**。P0/P1 完成即可先用 `--probe` 验证统计正确，再进入 UI。

### 9.1 文件与构建增量

```text
新增
  st_domain/include/st/domain/screen_time/screen_time_model.h
  st_domain/include/st/domain/screen_time/screen_time_tracker.h
  st_domain/src/screen_time/screen_time_tracker.cpp
  st_domain/include/st/domain/screen_time/screen_time_limit_evaluator.h
  st_domain/src/screen_time/screen_time_limit_evaluator.cpp
  st_domain/include/st/domain/screen_time/screen_time_break_evaluator.h
  st_domain/src/screen_time/screen_time_break_evaluator.cpp
  st_platform/include/st/platform/desktop_monitor.h
  st_platform/src/desktop_monitor.cpp
  st_platform/include/st/platform/input_stats_monitor.h
  st_platform/src/input_stats_monitor.cpp
  st_host/include/st/host/screen_time/screen_time_service.h
  st_host/src/screen_time/screen_time_service.cpp
  st_host/include/st/host/screen_time/sqlite_screen_time_repository.h
  st_host/src/screen_time/sqlite_screen_time_repository.cpp
  st_ui/screen_time_page.h
  st_ui/screen_time_page.cpp
  st_ui/input_heatmap_widgets.h
  st_ui/input_heatmap_widgets.cpp
  st_tests/screen_time_test.cpp
  st_tests/sqlite_screen_time_repository_test.cpp
  pc/st_ui/tools/uia_screen_time_probe.ps1

修改
  pc/CMakeLists.txt            加入上述源文件/测试；st_platform 链接 Wtsapi32/Version/Uuid
  st_domain/src/config/agent_settings.cpp  新键 parse/save
  st_host/src/app_controller.cpp           service 生命周期/facade/signals
  st_ui/gate_window.cpp/.h                 nav/index/theme/notice 接线
  st_ui/main.cpp                           fallback 版本 0.44.0
  st_tests/agent_settings_test.cpp         新键测试
  docs/README.md / 任务继承.md             索引/状态
```

- 新增 Win32 依赖均为系统 DLL：`Wtsapi32.dll`、`User32.dll`（电源通知）；`Version.lib`
  静态链接用于版本资源显示名，`Uuid.lib` 提供系统 GUID；不新增打包文件。
- 编译目标保持 `/W4 /WX` 干净；Win32 代码单独放在 `st_platform`，domain 保持可跨平台测试。

### 9.2 实施结果（2026-11-30）

- P0–P4 已落地：domain tracker/evaluator、settings 新键、SQLite repo、DesktopMonitor、
  ScreenTimeService/AppController、页面/图表/弹层、静音时段、连续使用提醒、清除/保留、
  UIA/探针/文档。
- PC 单测 **233 cases / 9722 assertions，0 失败**；UIA `uia_screen_time_probe.ps1`
  **0 失败** @ 100/125/150/200%（含热点图范围/图层/明细开关、连续提醒弹层预填/
  写盘/恢复）。
- 桌面 E2E：记事本真实输入 12 s → `active 13013 ms / screen_on 15018 ms`；
  95 min 用量 + 90 min 限额 → `fired limit80/limit100`；添加 1 min 限额落盘；
  目标/停用时间写入并恢复。
- 输入统计：`--probe input-stats --include-injected` 计数 3 键 / 1 点击 / 1 滚轮 /
  67 px；默认（不含注入）同样输入为 0，证明过滤生效；种子 UI 12,500 键 / 3,400 点击 /
  560 轮 / 2,340,000 px。
- 热点图（0.44.0 追加）：真机 UI 用合成输入验证写库：`input_day` 4 键 / 1 点击 /
  1 滚轮；`key_heat` A/B/C/D 各 1；`pointer_heat` 移动网格 3/5 次 + 点击网格 1 次。
  种子 UI：键盘 96 键有输入、峰值 1,500；鼠标 425,568 采样 / 19,507 点击，128×72
  网格 + 叠加图层；浅/深色截图见验收文档。schema v2→v3→v4 原地升级且保留旧输入历史。
- 连续提醒（0.44.0 追加）：seed Chrome 45/记事本 60；UI 卡片与弹层 UIA 预填 60 →
  改 61 落盘 → 改回 60；domain 单测覆盖每轮一次/切换/空闲重置/无规则关闭。
  托盘弹窗未做像素级取证（与既有 80%/100% 通知同一 `showMessage` 路径）。
- 证据与未覆盖项：[screen-time-acceptance.md](screen-time-acceptance.md)。
- 合并顺序：先完成 0.43.0 动态磁贴 → 将 `feature/0.44.0-screen-time` 变基到 0.43 →
  统一 PC 0.44.0 打包/tag。Android 与协议零改动。

## 10. 风险与已知限制

1. **UWP/提权应用归因不完整**：ApplicationFrameHost 子窗口/受限进程可能归入
   「受保护的应用」；UWP 显示名可能仍是 exe 名（未解析 AppxManifest）。已用回退桶
   保证不丢总时长。
2. **空闲口径**：默认 5 分钟无输入暂停；看视频/读长文不发输入时会暂停。
   设置 0（纯亮屏）可解决；媒体播放检测（WASAPI 活动）列入后续。
3. **限额只是提醒**：V1 不阻断使用，用户可关闭/退出 Agent 忽略；不杀进程、不挂起，
   符合本版的安全边界。
4. **仅 Agent 运行期间统计**：退出/未自启的时段不计；页面与文档明确。
5. **WTS/电源通知兼容性**：个别系统/远程桌面/快速用户切换下事件可能缺失；
   idle + 5s gap + 启动初始查询兜底，极端情况可能少计/多计少量时间。
6. **主线程 SQLite 写**：每分钟一次、<1ms；若 AV/磁盘卡顿导致 UI 抖动，迁独立
   DB 线程（已预留与 messages 相同的 Worker 方案）。
7. **多用户/远程桌面**：仅统计当前会话；不同用户各自 DB；跨会话不做合并。
8. **隐私**：应用名/路径本身可能暴露使用偏好（路径还可能包含用户名）；热点图的逐键
   次数与 128×72 网格也能反映输入习惯（但不含内容/顺序/原始坐标）。数据仅本地、
   可清除、保留期有限，明细默认开但可单独关闭。
9. **Windows 11 差异**：UWP 宿主/圆角/DPI 行为与 Win10 不同；本版以 Win10 19044 为主，
   Win11 做冒烟验证，若环境不可用则在验收文档标注未覆盖。
10. **热点图精度**：鼠标移动为 1 Hz 光标采样（停留密度），点击落点精度为
    128×72 网格（约 7–30 px）；多显示器/分辨率变化后历史网格按当前虚拟桌面比例
    绘制，不重算。控制台 `st_agent --probe input-stats` 的鼠标按钮钩子投递受 Qt
    控制台消息循环限制；生产 UI（QApplication）路径已用 DB 实测验证。
11. **连续使用提醒**：只在前台应用连续 `active` 时计时；切屏/空闲/锁屏/灭屏会重置，
    因此短暂离开再回来要重新累计。每轮只提醒一次，继续使用不会重复；重启 Agent
    从 0 计时。只提醒，不阻断；删除规则或关闭统计即停止。

## 11. 已确认决策与剩余默认值

> **2026-11-30 用户确认 D2 / D3 / D6 / D7**；同日追加确认 **D11–D13**（热点图）。
> 2026-12-01 用户追加 **D14**（连续使用提醒：默认关闭、按应用阈值）。
> 其余按推荐值执行。实施前如需调整，先更新本表并标注日期。

| # | 决策 | 结论 | 状态 |
| - | ---- | ---- | ---- |
| D1 | 功能范围 | 今日/周趋势/排行/解锁/限额/目标/停用提醒 | 按推荐 |
| D2 | 时长口径 | **解锁 + 亮屏 + 空闲 ≤5 分钟** 计 active；亮屏单列 | **已确认** |
| D3 | 限额动作 | **V1 仅提醒**（80%/100% 托盘通知），不自动最小化 | **已确认** |
| D4 | 存储 | 本地 SQLite `screen_time.db`，明细 90 天/日汇总 2 年 | 按推荐 |
| D5 | 页面位置 | 新导航「时间」插在「磁贴」后（index 6），日志/后续顺延 | 按推荐 |
| D6 | 版本/顺序 | **0.43.0 动态磁贴后，PC 0.44.0**；Android 保持 0.43.0/协议 v2.3 | **已确认** |
| D7 | 默认状态 | **默认开启统计**（仅本机，页面可关；首访显示隐私说明） | **已确认** |
| D8 | 停用时间 | V1 只提醒，不锁定电脑 | 按推荐 |
| D9 | 跟踪周期 | 随 Agent 进程运行，不做 Windows 服务 | 按推荐 |
| D10 | 隐私边界 | 只记 exe 路径/时长/次数；不记标题/按键内容/截图/网络 | 按推荐 |
| D11 | 热点图默认 | 逐键次数 + 128×72 网格明细**默认开启**（仅本地聚合，可单独关闭） | **已确认** |
| D12 | 鼠标图层 | **点击热点 + 移动密度**，UI 可切换移动/点击/叠加 | **已确认** |
| D13 | 热点图位置 | **时间页内嵌两张卡**（键盘/鼠标），不新增导航页/弹层 | **已确认** |
| D14 | 连续使用提醒 | **默认关闭**；按应用设 1–480 分钟阈值，每轮连续使用提醒一次 | **已确认** |

> 实施前提：0.43.0 动态磁贴（双端）完成并合 main；本功能不再改协议/Android。
> 审核通过后先写 `docs/screen-time-acceptance.md` 验收条目，按 P0→P4 实施。

## 12. 版本与文档联动

- `pc/CMakeLists.txt`、`st_ui/main.cpp` 回退版本 → **0.44.0**；`--version` 在变基到 0.43 后
  打印协议 **v2.3**（当前 0.42 基线上仍为 v2.2）。
- Android 版本、versionCode、协议文件、测试向量 **零改动**（发版时 Android 为 0.43.0）。
- 新增/更新文档：
  - `docs/screen-time-plan.md`（本文，D2/D3/D6/D7 与 D11–D13 已确认，实施结果见 §9.2）
  - `docs/screen-time-acceptance.md`（已写，含 E2E/截图/未覆盖项）
  - `pc/docs/release-notes-0.44.0.md`（已写）
  - `docs/README.md` 索引
  - `任务继承.md` 当前状态 + 经验条目
- 打包：`screen_time.db` 运行时生成；`qsqlite.dll` 已在 `package.bat` 保留，无新增依赖；
  release ZIP/SHA256 按现有流程重算（`package.bat` 已改为 0.44.0）。
- 分支：**`feature/0.44.0-screen-time` 已创建并实施**；待 0.43.0 合 main 后变基，
  合 main 后 tag `0.44.0-done`（PC-only）。