# PC 屏幕时间管理验收（0.44.0，仅 PC）

> 日期：2026-11-30（12-01 追加热点图 128×72 与连续使用提醒）｜ 分支：
> `feature/0.44.0-screen-time`（基于 main 0.42.0）
> 版本：PC Qt **0.44.0**；Android 保持 **0.42.0**（合并前需先完成 0.43 动态磁贴并变基）；
> 线协议 **不新增消息/caps**（当前分支仍为 v2.2；0.43 后 v2.3）。
> 设计：[screen-time-plan.md](screen-time-plan.md) ｜ 发布说明：
> [../pc/docs/release-notes-0.44.0.md](../pc/docs/release-notes-0.44.0.md)

## 1. 范围

本功能只在 PC Qt Agent 内统计**本机**屏幕使用：今日时长/目标环、7 天 + 24 小时趋势、
应用排行、每应用每日限额提醒、停用时间提醒、键盘/鼠标输入聚合统计、键盘/鼠标输入
热点图、本地 SQLite 历史与清除。Android、协议、手机 settings v4 均未改动；不依赖手机连接。

## 2. 构建与自动化

- PC：**233 cases / 9722 assertions，0 失败**（`build.bat release --test`）。
  - 新增 `screen_time` 单测：累计/空闲阈值/锁屏/灭屏/会话断开/长间隔/跨天/禁用、
    80%/100% 幂等、每日目标、静音时段跨午夜、appKey 归一化、输入统计按小时分桶/flush/load、
    热点图网格 helper（边界/负原点）、逐键/网格累积/dirty flush/load 不重写/跨天清零、
    **当前应用连续计时/切换/空闲重置、连续提醒每轮一次/切换/空闲/无规则关闭**。
  - 新增 `sqlite_screen_time`：建库/绝对 UPSERT 幂等/当日恢复/7 天查询/周排行/
    retention/清除/损坏库重建/input_day/input_hour roundtrip/range/key_heat/pointer_heat
    roundtrip/range/prune/clear/**schema v2→v3→v4 原地升级保留旧数据；v3 64×36 网格迁移到 128×72**。
  - `agent_settings`：新键 roundtrip/clamp/限额去重归一化/输入统计开关/热点图开关默认值/
    **连续提醒 roundtrip/去重/1–480 clamp/空数组默认关闭**/未知键保留。
- UIA：`st_ui/tools/uia_screen_time_probe.ps1` **0 失败** @ 100 / 125 / 150 / 200%
  （125–200% 用 `QT_SCALE_FACTOR` 驱动 Qt 缩放，未改 Windows 显示设置）。
  - 页面/图表/排行/限额/设置/添加限额/停用时间/输入统计控件可达；
  - 输入统计 4 个指标与设置开关可达；
  - 热点图范围/键盘热图/鼠标热图/图层/统计行可达；今日→最近 7 天切换独占、
    鼠标图层切换选中、热点明细开关写入并恢复；
  - 连续提醒卡/添加按钮可达；弹层列表/阈值/浏览/删除/保存可达；记事本规则预填 60 →
    改 61 落盘 → 改回 60 恢复；
  - 设置对话框目标值写入并落盘；修改后恢复原值；
  - 添加限额对话框列表/分钟/开关/浏览 exe 可达；
  - 停用时间开关切换并落盘，随后恢复。
- 既有回归：`uia_m6_probe.ps1` **0 失败**（`--config-dir out/ui-seed`，含 5 个会话；
  fresh 空配置下会话列表为空会报 1 项，属数据前置条件）；`uia_gate_probe.ps1` **0 失败**。
- 打包：`pc/out/SimpleTouchAgent-0.44.0-win64.zip`（14,329,615 bytes，
  SHA256 `9F4CBD38D54D4DCB7B0E099B5E60A33ECAC1FD46F9A42C6D72C21B0AF6DF054A`），
  含 `sqldrivers/qsqlite.dll`；clean-PATH `--version`/`--smoke` 通过。该包基于 0.42
  基线，0.43 合并后需重建。
- 截图：
  - `pc/out/ui-shots/screen-time-light-0.44.png`（1280×820，浅色）
  - `pc/out/ui-shots/screen-time-dark-0.44.png`（1280×820，深色）
  - `pc/out/ui-shots/screen-time-150.png`（150% 缩放）
  - `pc/out/ui-shots/screen-time-input-light.png`（输入统计卡种子数据）
  - `pc/out/ui-shots/screen-time-heat-keyboard-light.png`（键盘热图 104 键，浅色）
  - `pc/out/ui-shots/screen-time-heat-keyboard-dark.png`（键盘热图，深色）
  - `pc/out/ui-shots/screen-time-heat-mouse-light.png`（鼠标移动+点击叠加，浅色）
  - `pc/out/ui-shots/screen-time-heat-mouse-dark.png`（鼠标热图，深色）
  - `pc/out/ui-shots/screen-time-break-light.png`（连续使用提醒卡：Chrome 45/记事本 60）
  - `pc/out/ui-shots/screen-time-settings-dark.png`
  - `pc/out/ui-shots/screen-time-limit-dark2.png`
  - `pc/out/ui-shots/screen-time-app-dark.png`

## 3. 桌面 E2E

### 3.1 真实前台应用统计

用 PowerShell 启动 Agent（最小化）+ 记事本，`AppActivate` 记事本并每 1 s 发送一个空格
以保持真实输入，约 12 s 后关闭 Agent（触发 `aboutToQuit` flush）。SQLite 结果：

```text
app:   c:\windows\system32\notepad.exe  记事本
hour:  3  c:\windows\system32\notepad.exe  active_ms=13013 launches=1
day:   active_ms=13013 screen_on_ms=15018 longest_session_ms=13013 launches=1
```

- 显示名从版本资源解析为「记事本」，路径按小写反斜杠归一；
- `active` 只累计有输入的时间；首次无输入运行 14 s 时 `active_ms=0`、`screen_on_ms=14038`
  （空闲阈值 5 分钟），证明空闲门控生效；
- 正常关闭 Agent 后数据已落盘，重启可加载。

### 3.2 应用限额提醒

种子数据：记事本今日 95 分钟、限额 90 分钟（`screenTimeLimits`）。启动 Agent 后：

```text
fired:  2026-11-30  limit100  c:\windows\system32\notepad.exe
        2026-11-30  limit80   c:\windows\system32\notepad.exe
```

- 80%/100% 各只记录一次；页面行内显示「已到限额」且进度条变红；
- 托盘通知由 `screenTimeNotice` → `QSystemTrayIcon::showMessage` 发出（V1 仅提醒，
  不自动最小化/关闭应用）。

### 3.3 输入统计

- `st_agent --probe input-stats --seconds 5 --include-injected` + PowerShell
  `SendKeys`/`mouse_event`：捕获 **3 键 / 1 点击 / 1 滚轮 / 67 px**；
- 同一探针默认（不 `--include-injected`）发送同样合成输入 → **0**，证明生产默认排除手机
  注入/自动化事件；
- 种子 UI：键盘 12,500 / 点击 3,400 / 滚轮 560 / 移动 2,340,000 px，UIA 四个指标可达；
- 生产环境计数的是物理键鼠事件；自动化无法物理按键，故以探针 `--include-injected` 验证
  钩子计数路径，默认过滤另行验证。

### 3.4 键盘/鼠标输入热点图

- 种子 `key_heat` / `pointer_heat`：键盘 96 个键位、合计 18,025 次、峰值 1,500
  （Space）；鼠标 425,568 次 1 Hz 光标采样 + 19,507 次点击，5 个高斯活动区。
- 页面渲染：键盘 104 键 ANSI 布局（主键区/导航/小键盘），低→高按蓝→橙→红着色；
  悬停显示单键次数；页脚显示峰值与其他键。鼠标按虚拟桌面比例绘制 128×72 网格，
  蓝=移动密度、橙=点击热点；「移动/点击/叠加」默认叠加；图例显示采样/点击合计。
- 浅/深色截图：`screen-time-heat-keyboard-light.png` / `-dark.png` /
  `screen-time-heat-mouse-light.png` / `-dark.png`。
- 生产 UI 钩子写库验证（合成输入 + 临时诊断开关，**该开关未随包发布**）：
  `input_day` = 4 键 / 1 点击 / 1 滚轮；`key_heat` A/B/C/D 各 1；
  `pointer_heat` = 移动网格 3 次、5 次 + 点击网格 1 次。证明 QApplication 下
  `WH_KEYBOARD_LL`/`WH_MOUSE_LL` 与 1 Hz 光标采样均落到 SQLite。
- 控制台 `st_agent --probe input-stats --include-injected`：键盘 `key_counts`、
  1 Hz `move_cells` 可复现；该构建下的鼠标按钮钩子投递受 Qt 控制台消息循环限制，
  鼠标点击/滚轮以生产 UI 的 DB 结果为准（已知限制，见 §4）。
- 持久化：schema v2→v3→v4 原地升级并保留旧 `input_day/input_hour`；v3 网格迁移；注入过滤默认生效
  （生产 UI 不含注入的同样合成输入计数为 0）。

### 3.5 连续使用提醒

- **默认关闭**：`screenTimeBreakReminders` 为空数组，不产生任何提醒；界面显示
  「尚未配置，功能默认关闭」。
- 种子配置两条（仅验收数据）：Google Chrome 45 分钟、记事本 60 分钟；页面底部卡片
  按行显示应用图标、名称、「连续使用 N 分钟 · 达到阈值时提醒一次」、已启用标签和编辑。
- 添加/编辑弹层：最近 30 天应用列表（含已配置但近期未用的应用）+ 浏览 exe +
  阈值 1–480 分钟（默认 45）+ 删除；保存写入 `settings.json` 并即时更新服务。
- UIA：卡片/添加按钮/弹层列表/阈值/浏览/删除/保存可达；记事本行预填 60 → 写 61
  落盘 → 改回 60 恢复；四档 DPI 0 失败。
- 单测：`current_app_ms` 跨 tick 累积、切换/空闲清零；evaluator 每轮只发一次、
  切换/空闲后重置、无规则=关闭、多规则按 appKey 匹配。
- 托盘文案「%1 已连续使用 %2，建议休息一下。」与既有 80%/100% 通知共用
  `QSystemTrayIcon::showMessage`；本轮未做托盘弹窗像素级取证（与既有通知同路径）。
- 不新增 SQLite 表、不写 `fired`；连续计时与已提醒标记只在内存，重启从 0 开始。

### 3.6 设置与限额交互

- 设置对话框：目标 480 → 120 分钟写入 `settings.json`；随后恢复原值；
- 添加限额：列表显示记事本/Chrome/画图，选「画图」设 1 分钟 → `settings.json` 新增
  `c:\windows\system32\mspaint.exe` / `minutes=1`，页面限额卡出现新行；
- 应用详情：从排行「详情」打开，显示今日/本周/使用次数，限额开关/分钟可读写；
- 停用时间开关：开/关均即时写入 `settings.json`，随后恢复。

### 3.7 数据与隐私

- DB：`%LOCALAPPDATA%\SimpleTouch\Agent\screen_time.db`（测试用 `--config-dir` 覆盖）。
- 表：`app / usage_hour / day_stat / fired / input_day / input_hour / key_heat /
  pointer_heat`（schema v4）；60 s 绝对快照，关闭时 flush；只写 dirty 键/网格。
- 只记录 appKey、显示名、时长、次数、解锁/静音事件、键鼠**聚合次数/像素**，
  以及热点图的**逐键聚合次数**（VK 键码）与 **128×72 网格**光标采样/点击计数；
  **不记录按键内容、输入顺序、原始坐标、窗口标题或截图**。
- 输入统计/热点图默认排除注入输入；连续使用提醒只读取已有 appKey/显示名与用户
  配置的阈值，不新增采集；不产生任何协议帧/Android 改动。

## 4. 已知限制 / 未覆盖

- 锁屏/灭屏/睡眠的真实桌面手工切换未在本轮执行（状态机单测覆盖；`--probe screen-time`
  已验证 idle/前台/亮屏字段；实际托盘弹窗未做像素级取证）。
- 输入统计的自动化验证使用 `--include-injected` 注入事件；生产默认排除注入，
  真实物理键鼠计数需人工在桌面确认（钩子与计数路径已由生产 UI 的 DB 结果验证）。
- 热点图鼠标移动为 **1 Hz 光标采样**（停留/活动密度，不记录轨迹），点击落点为
  **128×72 网格**（约 7–30 px 精度）；多显示器/分辨率变化后历史网格按当前虚拟
  桌面比例绘制，不重算。
- 控制台 `st_agent --probe input-stats` 的鼠标按钮/滚轮钩子投递受 Qt 控制台消息
  循环限制（键盘与光标采样正常）；生产 UI 路径不受影响，已用 DB 实测验证。
- 连续使用提醒只在前台应用连续 active 时计时；切屏/空闲/锁屏/灭屏重置，每轮只提醒
  一次，重启从 0 计时。本轮验证了 tracker/evaluator/UI 配置链路，未等待真实阈值
  触发托盘弹窗（与既有 80%/100% 通知同一 `showMessage` 路径），建议人工用 1 分钟
  阈值复核一次。
- 提权/UWP 应用显示名或归因可能落到「受保护的应用」/exe 名（已设计回退桶）。
- 8 h/24 h 长跑、Win11 干净机未在本功能范围内复测（沿用 PC GA 阻断项）。
- 限额 V1 仅提醒，不阻断使用；用户可关闭/退出 Agent。
- 单测/截图/脚本路径见上；临时 E2E 配置在 `pc/out/e2e-screen`、`pc/out/e2e-live`。

## 5. 结论

PC-only 屏幕时间（含输入统计、键盘/鼠标热点图、连续使用提醒）的功能、持久化、
限额提醒与 UI 交互均通过自动化/桌面 E2E；待 0.43 动态磁贴完成后变基/合并，再统一
执行 PC 发布打包与版本 tag。