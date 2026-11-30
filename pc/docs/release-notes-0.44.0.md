# 0.44.0 发布说明 —— PC 屏幕时间管理（仅 PC）

> 日期：2026-12-01 ｜ PC Qt **0.44.0** ｜ Android 保持 **0.43.0**（动态磁贴完成后）
> 协议：**不新增消息/caps**（0.43 的 v2.3 保持不变）｜ 设计：
> [../../docs/screen-time-plan.md](../../docs/screen-time-plan.md) ｜ 验收：
> [../../docs/screen-time-acceptance.md](../../docs/screen-time-acceptance.md)

## 亮点

- **导航新增「时间」页**（位于「磁贴」后）：对标 MIUI 屏幕时间管理的本机版本。
- **今日使用**：目标环、使用/亮屏/空闲、解锁次数、最长连续使用、Top5 应用占比条。
- **趋势**：最近 7 天柱状图与今天 24 小时分布切换；平均/最高摘要。
- **应用排行**：今日/本周切换，图标、时长、占比、使用次数；应用详情弹层。
- **输入统计**：键盘按键、鼠标点击、滚轮格数、鼠标移动像素（今日 + 最近 7 天合计）；
  仅聚合计数，不记录按键内容/原始坐标；默认排除手机注入与自动化合成输入；可设置关闭。
- **键盘/鼠标热点图**：时间页内嵌两张卡。键盘标准 104 键 ANSI 布局按使用次数着色，
  悬停看单键次数；鼠标按虚拟桌面 128×72 网格展示「移动密度 + 点击热点」，可在
  移动/点击/叠加间切换；支持今日/最近 7 天/最近 30 天。只保存逐键聚合次数与
  粗网格计数，不保存按键序列、原始坐标或轨迹；明细默认开启，可单独关闭。
- **使用限额**：每应用每日额度，80%/100% 托盘提醒；V1 仅提醒，不自动最小化/关闭应用。
- **连续使用提醒（默认关闭）**：可为每个应用单独设置 1–480 分钟阈值；同一应用连续
  在前台使用达到阈值时托盘提醒一次，切换应用/空闲/锁屏后重新计时。只提醒，不阻断。
- **停用时间**：每日时间段提醒（支持跨午夜），只提醒，不锁定电脑。
- **隐私**：只记录 exe 路径/显示名、时长、次数、解锁/亮屏事件；不记录窗口标题、按键、
  截图；数据仅存本机 SQLite（`<config>/screen_time.db`），可一键清除。
- **离线可用**：与手机连接状态无关；不产生任何协议流量，Android/协议零改动。

## 实现

- `st_domain/screen_time`：`ScreenTimeTracker`（1 Hz 状态机/分桶/跨天、当前应用连续
  计时）、`ScreenTimeLimitEvaluator`（80/100/目标幂等）、
  `ScreenTimeBreakEvaluator`（连续提醒每轮一次）、模型/静音时段 helper。
- `st_platform/desktop_monitor`：前台应用解析（UWP 子窗口 PID/桌面/自身/受限回退）、
  `GetLastInputInfo`、WTS 锁屏/解锁/断线、会话显示状态电源通知、隐藏通知窗口。
- `st_platform/input_stats_monitor`：`WH_KEYBOARD_LL`/`WH_MOUSE_LL` 聚合键鼠计数，
  逐键次数（小键盘 Enter 单独编码）与 128×72 虚拟桌面网格的点击/1 Hz 光标采样；
  排除注入事件；设置开关控制卸载/安装与明细采集。
- `st_host/screen_time`：`ScreenTimeService`（1 s tick、60 s 绝对落盘、日切、限额/静音/
  连续提醒、暂停/启停、今日内存+历史 SQL 聚合）与 `SqliteScreenTimeRepository`
  （schema v4，WAL；key_heat/pointer_heat additive 表，v2/v3 原地升级）。
- `st_ui/screen_time_page`：自绘目标环/趋势图/占比条、应用排行、输入统计、热点图
  （`input_heatmap_widgets`：104 键键盘与 128×72 鼠标热力）、连续提醒卡/添加编辑弹层、
  设置/添加限额/应用详情弹层；浅/深色与 100–200% 缩放。
- `st_agent --probe screen-time --seconds N`：输出前台 app/idle/lock/display 采样；
  `--probe input-stats [--include-injected]` 输出键/点击/滚轮/像素与逐键/网格明细
  （控制台构建的鼠标按钮钩子投递受限，生产 UI 路径用 DB 验证）。
- `st_ui/tools/uia_screen_time_probe.ps1`：UIA 回归。

## 测试

- PC：**233 cases / 9722 assertions，0 失败**。
- UIA：`uia_screen_time_probe.ps1` 0 失败 @ 100/125/150/200%（125–200% 用
  `QT_SCALE_FACTOR`；含热点图范围/图层/明细开关、连续提醒弹层预填/写盘/恢复）；既有
  `uia_m6_probe.ps1`（含会话数据）与 `uia_gate_probe.ps1` 均 0 失败。
- 桌面 E2E：记事本真实输入 12 s → `active_ms=13013 / screen_on_ms=15018`；
  95 min 用量 + 90 min 限额 → `fired limit80/limit100`；添加 1 min 限额落盘；
  设置目标写入/恢复；停用时间开关写入/恢复。
- 热点图写库：合成输入 4 键/1 点击/1 滚轮 → `key_heat` A/B/C/D 各 1，
  `pointer_heat` 移动网格 3/5 次 + 点击网格 1 次；种子 UI 96 键、18,025 次，
  鼠标 425,568 采样 / 19,507 点击。
- 截图：`../out/ui-shots/screen-time-light-0.44.png`、`screen-time-dark-0.44.png`、
  `screen-time-heat-keyboard-light.png`、`screen-time-heat-keyboard-dark.png`、
  `screen-time-heat-mouse-light.png`、`screen-time-heat-mouse-dark.png`、
  `screen-time-break-light.png` 等。

## 打包

- `out/SimpleTouchAgent-0.44.0-win64.zip`（14,329,615 bytes），
  SHA256 `9F4CBD38D54D4DCB7B0E099B5E60A33ECAC1FD46F9A42C6D72C21B0AF6DF054A`。
- 包内 `sqldrivers/qsqlite.dll` 已保留；`package.bat` 的 clean-PATH `--version`/`--smoke`
  通过。该包基于 0.42 基线，0.43 合并后按最终版本重建并重算哈希。

## 升级

- 覆盖安装/替换 PC 程序即可；首次启动自动创建 `screen_time.db`，默认开启统计。
- 已有的 0.44.0 beta `screen_time.db` 自动从 schema v2/v3 升到 v4（v3 的 64×36 网格按 2×2 迁移到 128×72，保留历史）。
- 不兼容变化：无。`settings.json` 只新增 `screenTime*` 键（含
  `screenTimeInputHeatmapEnabled`，默认 true；`screenTimeBreakReminders`，默认空=
  连续提醒关闭）；旧 .NET/其他组件键保留。
- Android 无需升级；手机连接功能与协议不受影响。

## 已知限制

- 统计仅随 Agent 进程运行；退出 Agent 的时段不计。
- 空闲判定默认 5 分钟，看视频/读长文无输入时会暂停 active；可在设置改为 0（纯亮屏）。
- 限额仅是提醒，不阻断使用；提权/UWP 应用归因可能回退为「受保护的应用」。
- 连续使用提醒只在前台应用连续 active 时计时；切屏/空闲/锁屏/灭屏会重新计时，
  每轮只提醒一次，重启 Agent 从 0 开始；同样只提醒，不阻断。
- 输入统计默认排除 SimpleTouch 手机注入/自动化合成事件；只统计物理键鼠，且只累计
  次数/移动像素。热点图另存逐键聚合次数与 128×72 网格计数，但**不记录按键内容、
  输入顺序、原始坐标或轨迹**；鼠标移动为 1 Hz 光标采样，点击精度约 7–30 px。
  真实物理输入需人工确认（自动化用生产 UI 的 DB 结果验证钩子路径）。
- 锁屏/灭屏/睡眠的真实桌面手工切换本轮未复测（单测覆盖状态机）；Win11/长跑沿用
  PC GA 阻断项。