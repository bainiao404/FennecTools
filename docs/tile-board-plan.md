# 画布「磁贴开始菜单」组件设计方案（0.42.0 静态底座 → 0.43.0 动态磁贴）

> 状态：**0.42.0 静态底座已实施并真机验收（2026-11-30）；0.43.0 动态磁贴待实施**。
> 验收证据见 [tile-board-acceptance.md](tile-board-acceptance.md)。
> 协议：0.42.0 = v2.2 additive（TILE_* 0x79–0x7D，caps bit18）；0.43.0 = v2.3 additive
> （TILE_STATE 0x7E，caps bit19）。
> 手机端不编辑磁贴内容，只负责绑定磁贴板、展示与点按。

## 1. 目标与边界

安卓画布新增 `TileBoard`（磁贴板）组件，视觉与交互对标 Win10 开始菜单磁贴：PC 端提供多板库、
自由画布（拖放+网格吸附）、磁贴内容和动作；手机端按 PC 下发的坐标渲染、点按触发 PC 动作、
接收动态数据。

已确认的产品决策：

1. **多板库**：PC 可建多个磁贴板（办公/游戏/影音…），每个画布磁贴组件在属性面板绑定一个板；
   `boardId=null` = 跟随 PC 指定默认板。同一板可被多个方案/页/组件复用。
2. **自由画布 + 网格吸附**（0.42.0 修订，替代分组）：列数 2–6 可配，磁贴尺寸 1×1 / 2×1 /
   1×2 / 2×2；磁贴可拖到画布任意吸附格，允许空格，无分组/组标题。PC 负责落位，
   手机按 PC 下发的绝对 `row/col/span` 精确渲染。
3. **动作**：启动应用/激活窗口、打开文件或文件夹、打开网址。手机只回发 `boardId+tileId`，
   动作目标与校验全部留在 PC。
4. **完整动态磁贴（0.43.0）**：时钟/日期、应用运行状态、系统指标（CPU/内存/系统盘/电量）、
   媒体正在播放（Windows SMTC + 封面）、天气（Open-Meteo）。

非目标：手机端编辑磁贴内容/布局；快捷键磁贴；图片轮播/邮件/未读角标；PC 直接改写安卓
`settings.json` 布局。画布组件矩形、形状、绑定仍属于手机方案本地配置。

## 2. 总体架构与数据流

```text
PC 编辑器（Qt 磁贴页）
  → TileLayoutStore（tiles.json + tile-assets/）
  → TileSession（TILE_SYNC 全量分片 / TILE_ICON / TILE_ACTION 处理）
  → 蓝牙 RFCOMM 或局域网 TCP
安卓 SessionController
  → TileBoardController（分片重组/文档解析/状态合并/断线清理）
  → TileIconStore（PNG 磁盘缓存 + revision）
  → MainActivity TileBoardPort
  → TileBoardWidget（组/网格/磁贴/动态样式）
点按：TileBoardWidget → InputEvent.TileAction → TILE_ACTION → PC TileActionExecutor → TILE_RESULT → Toast
动态：PC 采样服务 → AppController → Session → TILE_STATE → TileBoardController → Compose 状态
```

沿用 Taskbar/Folder 的成熟模式：PC 是内容源、按 caps 门控、全量快照、图标拉取缓存、动作只回发
稳定 id、断线清空运行时数据；不复制 Taskbar 的“旧手机不声明也强推”历史特例。

## 3. 协议设计

### 3.1 版本与消息号

- **0.42.0 / 协议 v2.2 additive**（HELLO.ver 仍为 2）：
  - `0x79 TILE_SYNC`（PC→手机，布局文档分片）
  - `0x7A TILE_ACTION`（手机→PC）
  - `0x7B TILE_RESULT`（PC→手机）
  - `0x7C TILE_ICON_REQ`（手机→PC）
  - `0x7D TILE_ICON`（PC→手机，PNG 分片）
  - caps bit18 `TILES = 0x40000`
- **0.43.0 / 协议 v2.3 additive**：
  - `0x7E TILE_STATE`（PC→手机，动态状态）
  - caps bit19 `TILE_LIVE = 0x80000`
- `0x7F` 保留（当前被 Android 单测当 Unknown 样例）；`0x31–0x35` 永久退役不复用。
- 手机 HELLO：0.42 声明 `TILES`；0.43 追加 `TILE_LIVE`。PC 仅在对端声明对应位时推送；
  旧端忽略未知 caps/type。

### 3.2 TILE_SYNC（PC→手机，全量布局文档）

分片帧：`[revision:u32][total:u32][offset:u16][flags:u8][data≤4085]`，flags bit0=FIN。
`total≤128KiB`；同一 revision 的分片连续发送，新 revision 到达即丢弃旧半包；FIN 后整包解析，
解析失败保留旧文档并记日志。

文档（version=2，自由画布；v1 分组格式已废弃）：

```text
[u8 ver=2][16B defaultBoardId][u8 boardCount]
board: [16B id][u8 nameLen][name][u8 columns][u16 tileCount]
tile:  [u16 id][u8 row][u8 col][u8 spanW][u8 spanH][u32 colorARGB]
       [16B iconId][u8 labelLen][label]
       [u8 liveKind][u8 liveStyle][u8 liveFlags][u8 liveAux]
```

- 上限：`boardCount 0–8`（0=清空）；`columns 2–6`；每板磁贴 ≤64；
  `row ≤63`；`col+spanW ≤columns`；`spanW 1–3`、`spanH 1–2`；`name ≤64B`、
  `label ≤48B`；文字均 UTF-8；同板矩形不得重叠。
- `row/col` 由 PC 编辑器拖放吸附后持久化并下发；安卓不实现第二套排布/吸附，只按坐标留白渲染。
- `iconId` 全 0 = 无图标；颜色 `0xAARRGGBB`，alpha 固定 FF，文字颜色按背景亮度自动黑/白。
- `liveKind`：0=静态、1=时钟、2=应用状态、3=系统指标、4=媒体、5=天气；
  `liveStyle`：0=图标+标题、1=大字、2=进度、3=媒体、4=状态徽标。
- v2.2 中 live 字段必须为 0；v2.3 启用其值；0.42 安卓读到非 0 值按静态回退渲染。
- 默认板 id 全 0 = 无默认板；安卓解析顺序：组件绑定 boardId → defaultBoardId → 第一块板 → 空态。

### 3.3 图标与图片

`TILE_ICON_REQ`：`[16B iconId]`。

`TILE_ICON`：`[16B iconId][total:u32][flags:u8][data≤4087]`，flags bit0=FIN、bit1=ERROR
（total=0）。单图 ≤512KiB，按 iconId 分组累积到 FIN；ERROR 后本会话不再重试。
静态图标/URL favicon/自定义图/媒体封面/天气条件图标共用此通道；手机缓存
`filesDir/tile_icons/`，5s 请求去重 + LRU。

### 3.4 动作与回执

- `TILE_ACTION`：`[16B boardId][u16 tileId]`（手机→PC）。
- `TILE_RESULT`：`[16B boardId][u16 tileId][u8 result]`
  - 0=OK、1=NOT_FOUND、2=DENIED、3=FAILED、4=BUSY；手机对非 0 弹 Toast。
- PC 校验 boardId/tileId 必须存在于当前配置；应用/文件/URL 目标只来自 PC 配置，
  拒不接受手机传来的路径或命令。

### 3.5 TILE_STATE（0.43，PC→手机）

`[revision:u32][count:u8≤32]`，entry：

```text
[16B boardId][u16 tileId][u8 kind][u8 flags][u8 progress][16B imageId]
[u8 l1len][l1][u8 l2len][l2]
```

- `revision` 必须等于当前文档 revision，否则丢弃；count 按每帧字节预算动态打包（≤4096），
  可多帧增量更新。
- `progress` 0–100，0xFF=无进度；`imageId` 全 0=无图；l1/l2 ≤48B。
- flags 语义按 kind：应用状态 bit0 运行/bit1 前台/bit2 最小化；媒体 bit0 播放中；
  天气 bit0 数据过期。`kind` 与磁贴 liveKind 一致。
- clock 不发状态，手机本地走时；其余动态磁贴由 PC 1–2s / 15min 推送。

### 3.6 安全与限流

- 手机只发 id；PC 只执行配置内动作；URL 仅 http/https；文件动作拒绝可执行/脚本扩展名
  （复用 Folder 的拒绝表），exe 请用“应用”磁贴。
- 文档/图标/文本全部限长；分片有 total 上限；Android 端每 iconId 累积字节数校验，
  避免半包撑爆内存。
- TILE_SYNC 走 Control lane；TILE_ICON 走 Interactive；TILE_STATE 走 Control（1Hz 小帧）。

## 4. 安卓端设计

### 4.1 模型与持久化（settings v4 不 bump）

- `CanvasWidget.kt` 新增 `TileBoard(id, rect, shape, config)`，typeTag=`tileboard`；
  `feedbackOrNull=null`；`dedupKey=(tileboard, id)` 允许多实例/多板。
- `LayoutScheme.kt` 新增 `TileBoardConfig(boardId: String? = null)`；`normalized()` 校验
  32 位小写 hex，非法回 null；默认形状 RECT。
- `WorkspaceJson`：写 `config.board`，缺失/畸形读默认；旧字段忽略；新 type 被旧 APK 静默丢弃。
- `WorkspaceGeometry`：新增 per-type 尺寸策略——TileBoard 最大 1.0×1.0、最小 0.18×0.12，
  默认 0.62×0.45；`findDropPosition`/`clampWidget` 支持 per-type max，其余组件保持 0.5 上限。
- `WidgetFactory.tileBoard`、`WidgetCapabilities`（caps.tiles 门控，标签「磁贴」）、
  `SchemeOps`（withRect/withShape/withTileBoardConfig/widgetTag）、
  `WidgetPropertySheet`（板选择 + 形状 + 说明）、`AddWidgetPicker`（「磁贴板」预览卡）、
  `WidgetPreview`。
- 属性面板板选择：列出 PC 同步的板（名称/列数/磁贴数）+「跟随 PC 默认板」；当前保存 id
  不在同步列表时显示「未同步/已删除」，允许改选。

### 4.2 端口、控制器与缓存

- `WorkspacePorts.kt` 新增只读投影 `TileBoardView/TileGroupView/TileView/TileLiveStateView`
  与 `TileBoardPort`：`boards`、`defaultBoardId`、`syncing`、`supported`、
  `state(boardId,tileId)`、`resolveIcon`、`sendAction`。
- 新增 `android/app/.../TileBoardController.kt`：
  - TILE_SYNC 分片累积（新 revision 重置）、后台解析（纯 Kotlin
    `core/protocol/TileDocumentCodec`）、主线程整体替换 boards 并清空 states；
  - TILE_STATE 按 revision 合并 per-tile 状态；TILE_RESULT → Toast；
  - 断线/切换链路清空 boards+states+buffer；不持久化 PC 布局；图标缓存跨会话保留。
- 新增 `TileIconStore`（仿 `TaskbarIconStore`）：`filesDir/tile_icons/`、total/512KB 校验、
  LruCache、失败集合、`revision` 驱动重组、支持 run-as 直拷。
- `SessionController`：HELLO caps 加 TILES/TILE_LIVE；TILE_* 路由；新增 `onTileIcon`；
  断线清理。`SimpleTouchApp` 建 store 并接 onMissing → `InputEvent.TileIconRequest`；
  `MainActivity` 实现 `TileBoardPort`（读 controller/store）。
- `InputEvents.kt` 新增 `TileAction(boardId,tileId)`、`TileIconRequest(iconIdHex)`；
  `LinkInputChannel` 映射；`Capabilities` 加 tiles/tileLive 与 toMask/fromMask。

### 4.3 TileBoardWidget 渲染与交互

- 外层 `canvasNode(... clickable=false)`，玻璃面板 + 边框；运行态内部磁贴自行处理点击，
  编辑态显示「磁贴板」占位。
- 板选择/空态：PC 不支持 / 未连接 / 等待同步 / 暂无磁贴板 / 已删除 / 磁贴板为空。
- 网格：`BoxWithConstraints` 按板 columns 计算方格边长（44–96dp 自适应，低于 44dp 时以
  44dp 横向滚动）；扁平磁贴按 PC 下发的绝对 `row/col/span` 定位（无分组/组标题），
  画布高度按 `max(row+spanH)` 留白；内部横/纵滚动。
- 磁贴：圆角矩形 + 背景色 + 图标（`ContentScale.Fit`）+ 标题；文字自动黑/白；
  无图标时标题居中；点按去抖 300ms 后 `sendAction`。
- 动态样式（0.43）：时钟大字/日期（本地 ticker）；应用状态图标+状态点+窗口数；
  系统指标大字+进度条；媒体封面背景+标题/歌手+进度线+播放标记；天气温度+条件+城市+
  条件图标。无状态时回退静态图标+标题。
- 尺寸/暗色画布均使用 `LocalCanvasColors`；testTag：
  `workspace_tile_<boardId前8>_<tileId>`。

## 5. PC 端设计

### 5.1 持久化

- 新增 `pc/st_domain/include/st/domain/tiles/tile_layout.h` + `src/tiles/tile_layout.cpp`：
  - `tiles.json`（`%LOCALAPPDATA%\SimpleTouch\Agent\tiles.json`）：
    `version=2`、`revision`、`boards[]`；不塞进 settings.json。
  - board：id/name/columns/tiles（扁平）；tile：id/label/color/row/col/span/icon/action/live。
    **row/col 持久化**（拖放吸附结果），允许空格；载入时仅修复越界/重叠。
  - 保留顶层与每 tile 未知键；QSaveFile 原子写；board id 用 UUID 16B，tile id 板内自增 u16；
    校验/钳制非法值；旧 `groups` 键保存时清除。
  - `tile-assets/` 存 URL favicon/自定义图标；保存时清理未引用资产；
    `app-catalog.json` 存应用目录缓存。
- `AppController` 增加加载/保存/查询 API、`tilesChanged` 信号、`notifyTilesChanged()`
  （仿 sharedFolders 热推送）。
- 0.43 新增 `live` 配置（kind/style/flags/metric/城市经纬度）。

### 5.2 PC 编辑器页面

- `GateWindow` 导航新增「磁贴」（建议插在「剪贴板」之后，使用 `grid.svg`），同步修正现有
  `show_page` 的 row 2/3/4 刷新错位，并更新 `--page`/UIA 索引。
- 新增 `pc/st_ui/tile_editor_page.{h,cpp}`；把 `gate_window.cpp` 匿名 namespace 的卡片/分段/
  图标着色等 helper 抽到 `ui_helpers.{h,cpp}` 共用（降低 4k 行文件膨胀），加入 `st_agent_ui`。
- 三栏：左=板列表（新建/复制/重命名/删除/设为默认）+ 列数；中=画布工具栏（＋磁贴/
  保存并下发）+ QScrollArea 网格画布；右=属性面板（标签/颜色/图标/尺寸/动作/动态类型）。
- 画布实现：`QWidget` 绝对定位 + 子级 `QPushButton`（UIA 可见）；`QDrag` 拖放 +
  网格吸附高亮（可用/占用红/蓝反馈）；释放到空格=移动，占用/越界=不移动；无分组层。
  `row/col` 直接写入 tile；新增磁贴落到首个空位；列数变化/尺寸放大后修复重叠。
- 添加磁贴对话框：应用（可搜索应用目录）/文件或文件夹（QFileDialog）/网址（URL 校验 +
  抓 favicon 存资产）/动态卡片（0.43）；统一标签/颜色/尺寸；默认 1×1、按类型取色。
- 保存：校验 → 修复越界/重叠 → revision++ → 原子写 → 更新内存 → 若已连接立即 `TILE_SYNC`；
  状态栏显示「已保存并下发 rev N / 已保存（未连接）」；页面维护 dirty 标记。

### 5.3 应用目录、图标与动作

- 新增 `st_platform/tile_apps.*`：扫描用户+公共开始菜单 `.lnk` 与 `shell:AppsFolder`（UWP），
  解析 name/identity（exe 路径或 `aumid:`）/参数，去重、缓存、后台刷新；应用选择对话框搜索。
- 新增 `st_platform/tile_icons.*`：STA 工作线程 + 内存/磁盘缓存；来源解析：应用/文件/文件夹
  走 `shellIconPng(identity,128)`（复用现实现），内置图标用 QSvgRenderer 渲染（按背景自动
  黑/白），自定义图/Favicon 读文件缩放，动态封面/天气图由内存注册；
  `iconId=MD5(来源描述)`。
- 新增 `st_platform/window_actions.*`：从任务栏服务抽出 `find_windows_for_identity` /
  `activate_window` / `launch_identity`，供任务栏与磁贴共用。
- `TileActionExecutor`：应用=运行中→激活、前台→最小化、未运行→启动（ShellExecute /
  `shell:AppsFolder\AUMID`）；文件/目录=ShellExecute（文件拒绝可执行扩展名）；
  URL=仅 http/https；返回协议结果码。

### 5.4 动态磁贴服务（0.43）

- `TileLiveService`（st_host，QObject/定时器）：
  - 系统指标：Win32 `GetSystemTimes` / `GlobalMemoryStatusEx` / `GetDiskFreeSpaceEx` /
    `GetSystemPowerStatus`，2s；
  - 媒体：Windows SMTC（C++/WinRT，独立 MTA 线程），title/artist/播放状态/进度 +
    封面 PNG，1s；无会话/不可用优雅回退；
  - 应用状态：复用 Session 收到的 Taskbar 快照（按 action 目标 identity 的 iconId 匹配
    运行/前台/最小化/窗口数），不额外枚举窗口；
  - 天气：Open-Meteo 免费无 key，15min；编辑器城市搜索（geocoding），离线保留上次并标记过期；
  - 变化去重 + 10s 心跳，产出 `TileLiveValue` → Session → TILE_STATE；
    仅当对端 caps.tileLive 时发送。
- 编辑器动态预览读取同一服务缓存；无数据时显示占位。

## 6. 兼容、版本与发布

- 安卓 `settings.json` 保持 **v4 不 bump**：新增 type 被旧 APK 丢弃；新 APK 读旧文件无影响。
- PC `tiles.json` 独立 version=2（自由画布，row/col 持久化），不触碰 settings.json 未知键；
  旧 version=1 分组文件不再兼容（0.42 未发布，无迁移包袱）。
- 协议 v2.2 → v2.3 additive，HELLO.ver 恒 2；旧 PC 无 caps → 组件灰显「PC 不支持」；
  旧手机忽略新消息。
- 版本：0.42.0（Android versionCode 51 / PC CMake 0.42.0）、0.43.0（52 / 0.43.0）；
  tag `0.42.0-done`、`0.43.0-done`。bump 时同步 CMake、main fallback、package.bat、README、
  docs/README、任务继承、UI About/roadmap。
- 文档：先改 `docs/protocol.md` + `test-vectors.json` 再改双端。

## 7. 实施步骤

**A. 0.42.0 静态底座**

1. 协议 v2.2：常量/消息/编解码/文档 codec/共享向量；PC `static_assert` 类型数、
   Android `TileCodecTest`。
2. PC：TileLayoutStore + 板/组/磁贴模型 + pack 算法 + 单测；TileSession
   （sync/action/icon）+ Session/LinkRunner/LanSessionRunner/AppController 接线。
3. PC：应用目录、图标服务、动作执行、磁贴编辑页 + UIA 探针；Gate 模式空态。
4. 安卓：协议/InputEvent/Capabilities；TileBoardController + TileIconStore +
   SessionController/SimpleTouchApp/MainActivity。
5. 安卓画布：TileBoard 模型/serde/几何/工厂/能力/picker/属性面板/Widget/预览。
6. 测试、文档、版本 bump 0.42.0，真机 E2E。

**B. 0.43.0 动态**

1. 协议 v2.3：TILE_STATE + caps bit19 + 向量/测试。
2. PC 动态服务：系统指标、SMTC 媒体、天气、应用状态；TileSession 状态打包/节流/心跳；
   编辑器动态配置与预览。
3. 安卓动态渲染：状态 map、时钟 ticker、五种 live 样式、封面/条件图标、过期回退。
4. 并发/长跑/断线重连测试，文档与版本 bump 0.43.0。

## 8. 测试与验收

- 协议：每条消息正常/边界/截断/保留位/超限；TILE_SYNC 多片与 revision 切换；
  TILE_STATE 增量合并/旧 revision 丢弃；文档 hex 双端一致；更新
  `test_vectors.json` 与 PC 向量计数。
- PC：`tile_layout_test`（默认创建/未知键/ID 唯一/重排/上限/原子写）、
  `tile_session_test`（握手同步/动作/图标/热更新）、`tile_codec_test`、天气/指标纯函数；
  `build.bat release --test` 全绿。
- 安卓：JVM 协议/文档解析/Capabilities/几何；androidTest `TileIconStoreTest`、
  `WorkspaceJson` 往返/旧字段、`WorkspaceScreenTest` 假端口（板/组/跨格/点按/空态/断线/
  属性绑定/编辑占位）；JVM + androidTest 全绿。
- UIA：新增 `uia_tile_probe.ps1`，100/125/150/200% 检查磁贴页导航、板列表、画布磁贴按钮、
  保存按钮；Gate 模式不崩。
- 真机 E2E（BT + LAN）：
  - 建 2 板/自由画布任意落位（含空格）/四种尺寸/应用/文件/文件夹/URL，保存→手机自动出现；
    多组件绑不同板；重启 PC 持久化；编辑后热更新；拖放吸附与占用格拒绝。
  - 点按应用（运行中激活、前台最小化、未启动）、文件/文件夹、URL；失败 Toast；
    断线重连全量恢复；旧 PC 灰显、旧 APK 丢组件不影响方案。
  - 0.43：时钟走时；应用状态随窗口变化；CPU/内存/盘/电量刷新；媒体标题/封面/进度/播放态；
    天气城市/温度/条件、断网过期；与触摸板/音频/剪贴板并发可用。
- 性能：典型板文档 ≤16KiB、≤4 片；64 磁贴/8 板文档 ≤128KiB；TILE_STATE 1Hz 小帧不阻塞输入；
  图标懒加载。

## 9. 风险与已知限制

- **C++/WinRT（SMTC）** 是新增依赖/首次引入；不可用时媒体磁贴回退「媒体不可用」，
  不影响其余动态类型。
- **天气依赖公网**（Open-Meteo，无 key）；离线保留上次并标记过期，编辑器城市搜索失败给出提示。
- **PC 编辑画布为项目首次自绘拖拽**；用 QWidget+QPushButton+QDrag 控制 UIA/高 DPI 风险，
  单个磁贴仍是标准按钮。
- 应用状态依赖任务栏快照（32 项上限），窗口数超限/无窗口进程可能显示不完整。
- 全宽磁贴板需 per-type 尺寸上限 1.0，可能覆盖触摸板；由用户自行摆放，z 序仍按组件列表。
- BT 下动态 1Hz 推送与音频/剪贴板并发需实测；必要时降到 2s 或只发变化值。
- 手机不持久化 PC 布局；断线显示未连接，重连后全量同步。媒体标题、天气城市等动态文本会经
  链路传输，属于预期可见内容。

## 10. 代码落点摘要

- 安卓：`core/protocol`（TILE_*/TileDocumentCodec/Capabilities）；
  `app`（TileBoardController/TileIconStore/SessionController/SimpleTouchApp/MainActivity）；
  `feature/workspace`（模型/serde/几何/Widget/端口/picker/属性面板）。
- PC：`st_protocol`（constants/messages/codec/tile_document）；`st_domain/tiles`
  （TileLayoutStore/TileSession）；`st_platform`（tile_apps/tile_icons/window_actions）；
  `st_host`（TileLiveService/TileSession 接线）；`st_ui`（tile_editor_page + ui_helpers）。
- 文档：本文件、`docs/protocol.md`、`docs/protocol/test-vectors.json`、
  `docs/tile-board-acceptance.md`、README/任务继承/PC release notes。