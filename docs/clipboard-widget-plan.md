# 0.35.0 画布剪贴板组件（含历史，快速粘贴）设计稿

> 状态：**v1.1 已批准并实施**（v1.0 设计 2026-11-25 用户审核通过；实施/验收 2026-11-26；
> **v1.1 修订 2026-11-26（0.38.0）：组件面去二级弹层 → 内嵌列表**，用户确认 D11–D14，见 §9）
> 目标版本：**0.35.0（仅安卓端）**；协议 **零变更**（复用 v1.9 `CLIPBOARD_PASTE`）；PC Agent / UI 零变更
> 前置说明：当前工作树含 0.31.0 + 0.32.0 P0–P7 + 0.33.0 + 0.34.0 未提交改动。建议先按
> `任务继承.md` 拆分提交、合 main 并打 tag，再从 main 拉 `feature/0.35.0-clipboard-widget`
> 动工；若直接在现工作树实现，本特性改动会与未提交版本混在一起，不推荐。

---

## 0. 实施与验收结果（2026-11-26）

- **已按 §4 落地**：`CanvasWidget.Clipboard` + `ClipboardConfig`；`ClipboardPort`（app 装配）；
  `ClipboardWidget`（组件面）/ `ClipboardHistorySheet`（历史弹层）；picker/属性面板/序列化/
  几何/操作全量接线；D10 顺带修复 `WorkspaceButton.onLongClick` 未接线（自定义键长按编辑）。
- **验证**：workspace JVM **241/241**（+11）；真机 workspace androidTest **137/137**（+14）；
  全模块 `testDebugUnitTest` 全绿。真机 E2E（Pad 5 Pro + Win10 Agent）：
  文本粘贴逐字一致、默认长按=粘贴最新、`tap=latest` 点按=粘贴最新且长按开历史、
  图片粘贴 PC `hasPict=True` / 剪贴板 600×400、保存/重启后组件与历史恢复。
- **E2E 抓出并修复**：弹层打开期间新条目到达时，LazyColumn 按旧首项 key 锚定会把 prepend
  的新条目藏在视口上方 → 新增「顶部附近自动回顶」规则 + 回归用例
  `runMode_剪贴板弹层新条目到达自动置顶`。
- **版本**：`versionCode/versionName` **未 bump**（工作树仍为 0.33.0）；待 0.31–0.34 拆分
  提交后统一 bump 至 0.35.0。
- **复核备注**：D1–D10 均按推荐落地；弹层仍不做筛选/清空全部（剪贴板页承担完整管理）。

---

## 1. 需求理解与范围

### 1.1 目标

在安卓端**自定义工作台画布**上增加一个「剪贴板」组件。运行态下：

- 快速查看 PC → 手机同步的剪贴板历史（文本 + 图片，最多 50 条）；
- 选择历史条目后，**直接粘贴到 PC 当前前台窗口的光标处**（复用 0.31.0 的
  `CLIPBOARD_PASTE`：PC 写系统剪贴板并注入 Ctrl+V）；
- 不离开画布、不经过抽屉 → 「剪贴板」页 → 条目 的两级导航。

### 1.2 非目标（本版不做）

- **不新增手机 → PC 以外的同步方向**：不把手机系统剪贴板内容采集进历史（见 §8 后续）；
- 不新增协议帧、不改 PC Agent/UI、不改 manifest、不新增运行时权限；
- 不做画布内嵌「多条历史直接平铺」的 dock（历史统一在弹层内展示）；
- 不做组件级触发音效/震动（v1 以 PC 实际粘贴 + 现有 Toast 为反馈，见 D7）。

### 1.3 关键假设（请审核确认）

1. **「快速粘贴」的目标是 PC**（与画布其他组件一致），不是粘贴到手机当前应用；
2. **历史来源复用现有 `ClipboardController` 的 PC→手机历史**，不新建第二套历史；
3. 历史条目点按 = 粘贴到 PC（与「剪贴板」页 0.31.0 行为一致）。

---

## 2. 现状与可复用件

| 能力 | 现状 | 本方案用法 |
| ---- | ---- | ---- |
| 历史模型/持久化 | `ClipboardItem` + `clipboard-history.json`（50 条，图片 16MB 上限） | 只读展示，不复制存储 |
| 快捷粘贴 | `ClipboardController.pasteToPc(item)` + 发送线程/进度/ACK/15s 超时/latest-wins | 组件的唯一粘贴入口 |
| 能力门控 | `Capabilities.clipboardPaste`（协议 v1.9 bit12，静态位） | 组件可用性 / picker 状态 |
| 结果提示 | `SimpleTouchApp` 已把 `onPasteResult` 接到 Toast | 画布内粘贴结果零新增通道 |
| 画布组件模型 | `CanvasWidget` sealed 多态（Action/Knob/Wheel/Joystick/Taskbar） | 新增 `Clipboard` 子类，编译器强制同步全部 when |
| 画布服务端口 | `WorkspacePorts`（TaskbarPort 先例） | 新增 `ClipboardPort`，workspace 不反向依赖 app/clipboard |
| 列表 UI 参考 | `ClipboardScreen` 的行/缩略图/长按菜单 | 在 workspace 内做紧凑版，不跨 feature 依赖 |

> 依赖方向：`feature:workspace` 只依赖 `core:protocol` + `core:designsystem`；`feature:clipboard`
> 是独立 feature。**不新增 workspace → clipboard 的编译依赖**，历史数据经 `ClipboardPort`
> 由 app 装配注入（与 TaskbarPort 同模式）。

---

## 3. 产品设计

### 3.1 组件形态

- 新组件类型：**剪贴板（clipboard）**，视觉为一块可缩放的玻璃面按钮；
- **每页至多一个**（`dedupKey = ("clipboard", 0)`，同任务栏哨兵语义）：历史是全局的，
  同页多个副本无信息增量；跨页可各放一个（不同场景页各自快速访问）；
- 默认尺寸 `0.34 × 0.12`（画布比例），可在编辑态拖拽/缩放手柄调整；
- 支持形状切换（胶囊/方角），与 Action/Taskbar 同一选中语言。

### 3.2 运行态交互

| 手势 | `tapAction = 打开历史`（默认） | `tapAction = 直接粘贴最新` |
| ---- | ---- | ---- |
| 点按组件 | 打开「剪贴板历史」弹层 | 直接粘贴最新一条到 PC（无历史则打开弹层） |
| 长按组件 | 直接粘贴最新一条（无历史则打开弹层） | 打开「剪贴板历史」弹层 |

- `tapAction` 在属性面板二选（默认「打开历史」，避免误触把内容粘进游戏/输入框）；
- 两种模式互为「主/次操作」，长按始终可到达另一种，无需记两个入口；
- 组件被灰显（`caps.clipboardPaste=false`）时两种手势都不触发，组件面显示原因；
- 粘贴进行中再触发 = 复用控制器 latest-wins（旧发送在下一帧前中止，PC 回 ACK 4）；
- 粘贴结果由现有 Toast 提示（成功/失败/超时/被取代），画布不新增提示通道。

### 3.3 历史弹层

`ModalBottomSheet`（与 `TextInputSheet` 同骨架），内容：

```text
┌──────────────────────────────────────────────┐
│ 剪贴板历史                      共 12 条      │
│ （粘贴中：正在发送到 PC… / 等待确认 + 取消）  │
│ （不可用提示：PC 未连接或 Agent < 0.31.0）    │
│ ┌──────────────────────────────────────────┐ │
│ │ [缩略图]  文本预览两行…          [最新]  │ │
│ │           21 字符 · 14:03:11              │ │
│ ├──────────────────────────────────────────┤ │
│ │ [缩略图]  图片 514×274                    │ │
│ │           4KB · 14:02:40                  │ │
│ └──────────────────────────────────────────┘ │
│ 点按条目=粘贴到 PC 光标处 · 长按=更多操作    │
└──────────────────────────────────────────────┘
```

- **点按条目**：关闭弹层并立即 `pasteToPc`（2 击内完成，不等 ACK）；组件面转入「正在粘贴…」；
- **长按条目**：`DropdownMenu` —— 文本=「复制到手机剪贴板 / 删除」，图片=「保存到相册 / 删除」
  （与剪贴板页 0.31.0 菜单一致；复制/存相册后弹层保持打开）；
- **最新**：第一条显示「最新」角标；
- **不可用时**（PC 未连接 / 旧 Agent）：顶部说明，条目半透明；点按不粘贴，长按菜单仍可用
  （复制到手机/删除是本地能力）；
- **空态**：「暂无剪贴板内容 / 在 PC 上复制文本或图片后自动同步到这里」；
- **新条目自动置顶**：弹层打开期间 PC 同步到新内容时，若用户仍在列表顶部附近，自动回顶
  显示最新条目（LazyColumn 默认按旧首项 key 锚定会把 prepend 条目藏在视口上方，E2E 实测）；
- 不做筛选 chips / 清空全部（剪贴板页仍承担完整管理，弹层只服务快速粘贴与单条处置）。

### 3.4 组件面视觉状态

| 状态 | 内容 |
| ---- | ---- |
| 运行·有历史 | 剪贴板图标 + 小字「剪贴板 · N 条」+ 最新内容预览（文本两行/图片「图片 W×H」），预览随 PC 同步实时更新 |
| 运行·空历史 | 图标 + 「剪贴板」+「暂无内容」 |
| 运行·粘贴中 | 图标 + 「剪贴板」+「正在粘贴到 PC…」（进度细节留在弹层） |
| 灰显（`caps.clipboardPaste=false`） | 图标降级色 + 「PC 不支持快捷粘贴」（不渲染历史） |
| 编辑态 | 纯边框 + 剪贴板图标 + 「剪贴板」占位（同任务栏编辑态，不读实时数据） |
| 小尺寸（高 < 44dp） | 自动退化为单行「剪贴板 · N 条」/「剪贴板」，防文字挤压 |

- 视觉沿用 0.32.0/0.34.0 画布语言：`buttonChrome` 玻璃面、`LocalCanvasColors` 深/浅色板、
  Accent 图标/选中虚线框；图标用设计系统 `MiIcons.Clipboard`（`ic_mi_clipboard.xml`）；
- 组件面显示最新内容预览是「直接粘贴最新」模式的安全前提（点按前可见要粘贴什么）。

### 3.5 添加与属性

- **添加组件** picker：「功能组件」区第二行与「任务栏」并列增加「剪贴板」预览卡
  （预览=迷你玻璃按钮+图标+「剪贴板」+假预览行）；
- 状态：`已达上限` / `已放置`（当前页已有）/ `PC 不支持`（`caps.clipboardPaste=false`）；
- **属性面板**（统一 `WidgetPropertySheet`，实时回写草稿）：
  - 点按行为 chips：`打开历史` / `直接粘贴最新`；
  - 形状 chips：胶囊 / 方角；
  - 说明文案：长按=另一动作；历史来自 PC 复制（最多 50 条）；点按条目=粘贴到 PC 光标处。
- 无绑定/图标/音效/震动分区（见 D7）。

---

## 4. 技术设计

### 4.1 模型（workspace）

```kotlin
// CanvasWidget.kt
const val TYPE_CLIPBOARD = "clipboard"

data class Clipboard(
    override val id: Long,
    override val rect: LayoutRect,
    override val shape: String = ButtonShape.PILL,
    val config: ClipboardConfig = ClipboardConfig.DEFAULT,
) : CanvasWidget
```

```kotlin
// LayoutScheme.kt
data class ClipboardConfig(
    val tapAction: String = TAP_OPEN_SHEET,
) {
    fun normalized(): ClipboardConfig =
        copy(tapAction = if (tapAction == TAP_PASTE_LATEST) TAP_PASTE_LATEST else TAP_OPEN_SHEET)

    companion object {
        const val TAP_OPEN_SHEET = "sheet"
        const val TAP_PASTE_LATEST = "latest"
        val DEFAULT = ClipboardConfig()
    }
}
```

能力域同步（全部为 exhaustive when，漏一处即编译错误）：

- `typeTag = TYPE_CLIPBOARD`
- `supportsShapeEditing = true`（加入 Action/Taskbar 集合）
- `feedbackOrNull = null`（v1 无组件反馈）
- `dedupKey = TYPE_CLIPBOARD to 0L`（每页至多一个）
- `WidgetCapabilities.isEnabled = caps.clipboardPaste`；`label = "剪贴板"`
- `WidgetFactory.clipboard(scheme, pageIndex)`：默认落位 `findDropPosition`
- `WorkspaceGeometry.clampWidget`：几何钳制 + `config.normalized()`
- `SchemeOps.withRect / withShape / withFeedback / withClipboardConfig / widgetTag`
- `WidgetJson` 读写（见 §4.4）
- `WidgetPropertySheet` 标题/分区
- `WorkspaceScreen.CanvasWidgetNode` 新分支

### 4.2 数据端口（依赖倒置）

```kotlin
// WorkspacePorts.kt
enum class ClipboardEntryKind { TEXT, IMAGE }

/** 历史条目在 workspace 侧的只读投影（不携带真实文件路径）。 */
data class ClipboardEntry(
    val id: Long,
    val kind: ClipboardEntryKind,
    val preview: String,      // 文本=折叠换行/截断；图片="图片 W×H"
    val charCount: Int,       // 文本字符数（图片=0）
    val width: Int,
    val height: Int,
    val byteSize: Int,
    val receivedAtMs: Long,
)

data class ClipboardPasteInfo(
    val waitingAck: Boolean,
    val fraction: Float?,     // 总字节未知时为 null
)

interface ClipboardPort {
    /** 历史（最新在前；由 app 层从 ClipboardController.items 投影，Compose 状态可观察）。 */
    val items: List<ClipboardEntry>

    /** 正在发送/等待 ACK；null=空闲。 */
    val pasting: ClipboardPasteInfo?

    /** 图片缩略图（app 层 LRU + 采样解码；文本/失败返回 null=占位图标）。 */
    fun thumbnail(entry: ClipboardEntry): ImageBitmap?

    fun paste(id: Long)
    fun cancelPaste()
    fun copyTextToPhone(id: Long)
    fun saveImageToGallery(id: Long)
    fun delete(id: Long)
}
```

**app 装配（MainActivity）**：

- `items` getter 读 `session.clipboard.items`（`SnapshotStateList`）映射为 `ClipboardEntry`；
  `preview` 由 `ClipboardItem.preview(160)` / `图片 W×H` 生成；
- `pasting` getter 读 `session.clipboard.pasting.value` 映射；
- `paste(id)`：按 id 在当前 items 中查找 → `controller.pasteToPc(item)`；条目已被删除则
  走 `controller.onPasteResult` 提示「条目已被删除」（并发删除兜底）；
- `copyTextToPhone` → `copyTextToClipboard` + app 层 Toast「已复制到手机剪贴板」
  （现有控制器只写日志，弹层需要可见反馈）；
- `saveImageToGallery` → 现有 `requestSaveClipboardImage(controller, item)`（API 28 权限路径不变）；
- `delete` → `controller.delete(id)`；`cancelPaste` → `controller.cancelPaste()`；
- `thumbnail(entry)`：`remember` 一个 `LruCache<String, ImageBitmap>(64)`，key =
  `id:receivedAt:byteSize`；miss 时复用 `feature:clipboard` 的 `ThumbnailLoader.load(path, 96)`
  （与剪贴板页同源采样解码），仅 LazyColumn 可见行触发。

> 线程：`pasteToPc` 要求主线程（id 分配/状态更新），Compose 点击回调天然在主线；
> 发送/落盘仍由控制器内部线程完成。

### 4.3 数据流

```text
PC 复制 → CLIPBOARD_SET/IMAGE → ClipboardController.items（已有）
                                      │
                                      ▼  app 投影（ClipboardPort.items）
画布 Clipboard 组件面（最新预览/条数/粘贴中）
                                      │ 点按/长按
                     ┌────────────────┴────────────────┐
                     ▼                                 ▼
            打开 ClipboardHistorySheet           直接粘贴最新
                     │ 点按条目                         │
                     └────────────────┬────────────────┘
                                      ▼
                    ClipboardController.pasteToPc(item)
                      → CLIPBOARD_PASTE 分帧 → PC 写剪贴板 + Ctrl+V
                      → ACK → 现有 Toast；组件面 paste 状态回落
```

### 4.4 序列化与兼容（settings.json v4，不 bump）

```json
{
  "type": "clipboard",
  "id": 12,
  "shape": "pill",
  "rect": { "x": 0.45, "y": 0.1, "w": 0.34, "h": 0.12 },
  "config": { "tap": "sheet" }
}
```

- `config` 缺失/畸形 → `ClipboardConfig.DEFAULT`（tap=sheet）；`tap` 未知值 → sheet；
- **v4 不 bump**，可加性：新 APK 读旧 settings 零变化；旧 APK 读新文件时 `parseWidget`
  未知 type 返回 null，组件被静默跳过（0.24.0 Taskbar 同先例），方案其余部分不受影响；
- 不做迁移、不写双格式（无旧字段需要镜像）。

### 4.5 文件级改动清单

**新增**

| 文件 | 内容 |
| ---- | ---- |
| `feature/workspace/.../ClipboardWidget.kt` | 组件面视觉（状态/大小自适应/编辑占位），`canvasNode` + 长按 |
| `feature/workspace/.../ClipboardHistorySheet.kt` | 历史弹层：列表/缩略图/长按菜单/粘贴中/不可用/空态 |
| `docs/clipboard-widget-plan.md` | 本文档 |

**修改**

| 文件 | 改动 |
| ---- | ---- |
| `CanvasWidget.kt` | `Clipboard` 子类 + typeTag/feedbackOrNull/dedupKey/supportsShapeEditing |
| `LayoutScheme.kt` | `ClipboardConfig` |
| `WorkspacePorts.kt` | `ClipboardEntry`/`ClipboardPasteInfo`/`ClipboardPort` |
| `WidgetFactory.kt` | `clipboard()` 默认尺寸/智能落位 |
| `WidgetJson.kt` | write/parse `clipboard` + config |
| `WidgetCapabilities.kt` | isEnabled/label |
| `AddWidgetPicker.kt` | 预览卡 + 状态 + `onAddClipboard` |
| `WidgetPreview.kt` | `ClipboardPreviewVisual` |
| `WidgetPropertySheet.kt` | 标题 + `ClipboardSection`（点按行为/形状/说明） |
| `WorkspaceGeometry.kt` | clampWidget |
| `SchemeOps.kt` | withRect/withShape/withFeedback/withClipboardConfig/widgetTag |
| `WorkspaceScreen.kt` | `clipboard` 端口参数、弹层状态、节点分支、弹层挂载 |
| `CanvasNode.kt` | `canvasNode` 增加可选 `onLongClick`（见 §7 顺带项） |
| `MainActivity.kt` | `ClipboardPort` 匿名装配 + thumbnail LRU + 复制 Toast |
| `android/feature/workspace/build.gradle.kts` | 无新增依赖（图标/设计系统已在） |
| `README.md` / `docs/workspace-acceptance.md` / `docs/clipboard-acceptance.md` | 版本与验收附录 |

**零改动**：`core:protocol`、`feature:clipboard`（只被 app 调用）、PC 全部工程、manifest、settings schema 版本。

### 4.6 边界与错误处理

| 场景 | 行为 |
| ---- | ---- |
| 历史为空 | 组件面「暂无内容」；点按/长按都打开弹层（空态） |
| `caps.clipboardPaste=false` | 组件灰显、picker「PC 不支持」；无粘贴调用 |
| 粘贴中再次触发 | 控制器 latest-wins；旧发送中止，PC ACK 4；新请求正常 |
| 条目在点按/长按前被同步淘汰 | `paste(id)` 查不到 → Toast「条目已被删除」，不发送 |
| 文本 > 512KB / 图片 > 4MB | 控制器现有上限校验 → Toast，弹层已关；不新增前置过滤 |
| 图片文件丢失 | 控制器 `图片文件不存在` Toast；缩略图回落图标 |
| 弹层打开时历史更新 | `SnapshotStateList` 驱动 LazyColumn 增量刷新，key=`kind_id` |
| 断线 | 控制器 `onDisconnected` 清半包/停止粘贴；工作台整体回连接页（现有语义） |
| 旧版 Agent | caps 缺 bit12 → 灰显/「PC 不支持」，历史仍可在剪贴板页查看 |
| 同步总开关关闭 | 不影响手动粘贴（0.30 语义）；组件仍可粘贴本地历史 |

---

## 5. 测试计划

### 5.1 JVM（workspace）

- `WorkspaceGeometryTest`
  - `clipboard` 配置归一化（未知 tap → sheet）；
  - 同页两个 clipboard 归一后只留一个；跨页各一个保留；
  - 几何钳制/最小最大尺寸。
- `SchemeOpsTest`
  - `withClipboardConfig` 回写正确；
  - `withShape` 对 clipboard 生效；
  - `widgetTag` = `workspace_btn_clipboard_<id>`。
- 现有方案/页/去重用例回归（不改语义）。

### 5.2 androidTest（workspace，org.json/Compose）

- `WorkspaceJsonTest`
  - clipboard 完整往返（shape/config/rect）；
  - 缺 config → 默认 sheet；tap 非法 → sheet；
  - 未知 type 仍跳过（旧 APK 兼容语义不变）。
- `WorkspaceScreenTest`（Fake `ClipboardPort`）
  - picker「剪贴板」卡：可添加/已放置/PC 不支持/达上限四状态；
  - 运行态点按 → 弹层出现；点按条目 → `paste(id)` 回调 + 弹层关闭；
  - `tapAction=latest`：点按 → `paste(最新 id)`，长按 → 弹层；
  - 不可用时点按不粘贴、长按菜单仍开；
  - 长按条目菜单「复制到手机/删除」（文本）与「保存到相册/删除」（图片）；
  - 属性面板 chips 实时回写草稿；跨页各自可放一个；
  - 编辑态占位渲染、无实时数据读取；
  - 空态/粘贴中/缩略图占位。
- 现有 workspace/androidTest 全量回归（testTag 不变的部分零扰动）。

### 5.3 真机 E2E（Pad 5 Pro + Win10 Agent）

| # | 项 | 断言 |
| - | - | - |
| ① | 文本快速粘贴 | PC 复制 → 组件面预览一致 → 点按/选条目 → 受控文本框逐字一致；Toast 成功 |
| ② | 图片快速粘贴 | PC 复制图片 → 缩略图/尺寸 → 粘贴 → PC 剪贴板图片尺寸一致 |
| ③ | 两种模式 | 默认点按开弹层、长按粘最新；切「直接粘贴最新」后点按粘最新、长按开弹层 |
| ④ | 长按菜单 | 复制到手机（可在手机粘贴验证）、存相册、删除；弹层保持/刷新正确 |
| ⑤ | 旧 Agent 降级 | 仅声明 `caps.clipboard`/无 bit12 → 组件灰显、picker「PC 不支持」、历史页仍可用 |
| ⑥ | 持久化 | 保存方案 → force-stop → 重启：组件类型/形状/tap 配置恢复，历史恢复 |
| ⑦ | 多页 | 页 1 放组件；页 2 picker 不显示「已放置」；页 2 再放一个；各页渲染/触发正确 |
| ⑧ | 并发/取代 | 大图发送中再点另一条 → 旧请求 ACK 4、新内容粘贴成功；组件面状态正确回落 |
| ⑨ | 回归 | 触摸板、Action/旋钮/滚轮/摇杆/任务栏、文本弹层行为不变；settings 前后一致 |
| ⑩ | 链路 | PC 无新增帧类型；日志仅 `CLIPBOARD_PASTE/ACK`；触摸板并发可用 |

---

## 6. 版本与提交

- 版本：**0.35.0**（安卓端；versionCode 在 0.31–0.34 拆分提交后统一 +1，具体值以拆分结果为准）；
- 协议：**v1.10 不变**；无 PC 版本变化；
- 分支：`feature/0.35.0-clipboard-widget`（建议从完成 0.31–0.34 收尾后的 main 拉出）；
- 提交拆分建议：
  1. `feat(workspace): 0.35.0 画布剪贴板组件——模型/端口/序列化`
  2. `feat(workspace): 0.35.0 画布剪贴板组件——组件面/历史弹层/属性`
  3. `test/docs: 0.35.0 验收与版本 bump`
- 合 main 后 tag：`0.35.0-done`。

---

## 7. 待审核决策表

| # | 决策 | 推荐 | 备选/说明 |
| - | ---- | ---- | ---- |
| D1 | 粘贴目标 | **PC 光标处**（复用 CLIPBOARD_PASTE） | 手机当前应用（需新机制，超出本方案） |
| D2 | 历史来源 | **复用 PC→手机同步历史**（文本+图片，50 条） | 采集手机系统剪贴板（见 §8） |
| D3 | 点按默认 | **打开历史**；属性可切「直接粘贴最新」；长按=另一动作 | 固定点按开历史（少一个配置） |
| D4 | 每页数量 | **至多一个**（跨页可各一） | 不限数量（无收益，易重复） |
| D5 | 组件面 | **最新内容预览 + 条数 + 状态** | 仅固定「剪贴板」标签（更省空间/更隐私） |
| D6 | 历史操作 | **点按=粘贴；长按=复制/存相册/删除** | 弹层只做粘贴（管理回剪贴板页） |
| D7 | 组件反馈 | **v1 无音效/震动**（PC 实际效果 + Toast） | 增加 TriggerFeedback（可后续可加性追加） |
| D8 | 持久化 | **v4 不 bump，type=clipboard + config.tap** | bump v5（无必要，破坏存量文件） |
| D9 | 范围 | **仅安卓端，零协议/PC/manifest 变更** | 双端改动（本需求不需要） |
| D10 | 顺带修复 | 发现 `WorkspaceButton.onLongClick` 参数未接线（0.19.0 自定义键长按编辑可能失效）；本方案需给 `canvasNode` 加 `onLongClick`，可顺手接线并补一条回归 | 不纳入（保持现状，Clipboard 单独用长按） |

---

## 8. 后续可选（不在本版）

1. **手机剪贴板条目**：弹层打开时读取手机当前系统剪贴板（文本）作为临时「手机剪贴板」条目，
   点按即粘贴到 PC。Android 10+ 前台应用可读，但需处理隐私/权限与图片 URI 解码，建议独立评审。
2. **后台监听手机剪贴板入库**：受后台读取限制、隐私与去重复杂度影响，不建议近期做。
3. **组件级音效/震动**：给 `Clipboard` 增加 `feedback: TriggerFeedback`，接入现有
   `onTriggerFeedback`（发送成功即反馈），属可加性改动。
4. **弹层筛选/清空**：若历史条数经常打满 50 条，可在弹层加「全部/文本/图片」chips 与清空入口。
5. **多条历史平铺 dock**：组件面直接在画布上展示最近 3–5 条（大尺寸组件），与「每页一个」互斥，需重新评审。

---

## 9. v1.1 修订（0.38.0）：去二级弹层 → 组件面内嵌列表（已实施）

> 用户需求：剪贴板组件**不使用二级界面**（`ClipboardHistorySheet` 底部弹层退役），
> 改为**单界面列表型组件**——历史列表直接渲染在组件面内。兑现 §8.5「多条历史平铺」方向。
> 实现复用 0.36.0 文件夹组件 inline 内嵌列表既有模式（`FolderWidget.kt` MODE_INLINE +
> 经验 #71 表头单一命中区），`ClipboardPort`/app 装配/协议/PC/manifest 全零变更。

### 9.1 决策（D11–D14，2026-11-26 用户确认）

| # | 决策 | 结论 |
| - | ---- | ---- |
| D11 | 表头点按行为 | **无动作**——表头只做「剪贴板 · N 条」+ 粘贴状态展示（含进度/取消），点按交互全部落在条目行 |
| D12 | 默认尺寸/形状 | **0.40×0.40 + 方角（RECT）**——仅影响新放置组件；存量组件保持原 rect/shape |
| D13 | `ClipboardConfig.tapAction` | **退役**——列表点按条目=粘贴该条（点首条=粘最新），覆盖原两种语义；删除 `ClipboardConfig`，serde 不再写 config，旧 settings 的 `config.tap` 读入时静默忽略（v4 不 bump） |
| D14 | 长按条目菜单 | **保留**——DropdownMenu：文本=复制到手机剪贴板/删除、图片=保存到相册/删除；筛选/清空全部仍归「剪贴板」页 |

### 9.2 组件面规格（替代 §3.2–§3.4）

```
┌──────────────────────────────────┐
│ 剪贴板 · 12 条      （粘贴状态区）│ ← 表头 28dp：10sp 标题；粘贴中右侧「正在粘贴…/等待 PC 确认…」
│ ┌──────────────────────────────┐ │   + 2dp LinearProgressIndicator + 取消（等待 ACK 无取消）
│ │ [缩略图] 文本预览一行…   最新 │ │ ← 行 44dp：图片=32dp 缩略图（port.thumbnail LRU）/文本=图标
│ │          21 字符 · 14:03:11  │ │   （链接蓝着色）；预览 11sp 单行 + meta 9sp；「最新」角标行尾
│ ├──────────────────────────────┤ │
│ │ [缩略图] 图片 514×274        │ │
│ └──────────────────────────────┘ │
└──────────────────────────────────┘
```

- 状态机：编辑态=固定「剪贴板 · 历史列表」占位（不读实时数据）→ `!enabled`=灰显
  「PC 不支持快捷粘贴」（不渲染列表）→ 空历史=「暂无内容/在 PC 上复制后自动同步」→ 列表；
- 条目 LazyColumn key=`"${kind}_${id}"`，**新条目到达自动回顶**（v1.0 §3.3 E2E 修复逻辑原样沿用）；
- 点按条目=`clipboard.paste(id)`（结果 Toast 由 app 装配既有通道承担）；
- 交互走 folder inline 同款：外层 `canvasNode(clickable = editing)`，运行态由行自处理
  点按/长按；组件内纵滚与画布横滑翻页零冲突（页滑手势命中测试排除组件矩形）；
- 紧凑降级：宽 < 120dp 隐藏 meta 行；
- testTag：`workspace_clipboard_item_<id>` 行、`workspace_clipboard_empty` 空态、
  `workspace_clipboard_pasting`/`workspace_clipboard_cancel_paste` 粘贴状态、
  `workspace_clipboard_menu_copy_/save_/delete_<id>` 长按菜单（沿 v1.0 命名）。

### 9.3 文件级改动（0.38.0）

| 文件 | 改动 |
| ---- | ---- |
| `ClipboardWidget.kt` | 重写为内嵌列表（表头+LazyColumn+行+长按菜单+状态机），签名改传 `port: ClipboardPort` |
| `ClipboardHistorySheet.kt` | **删除**（tag 常量迁移至 ClipboardWidget.kt） |
| `CanvasWidget.kt` / `LayoutScheme.kt` | `Clipboard` 去 `config` 字段；删 `ClipboardConfig` |
| `SchemeOps.kt` / `WorkspaceGeometry.kt` | 删 `withClipboardConfig` 两级 / clampWidget 仅几何钳制 |
| `WidgetJson.kt` | write 不写 config；parse 忽略旧 config；删 `parseClipboardConfig` |
| `WidgetFactory.kt` | 默认 0.40×0.40 + RECT |
| `WorkspaceScreen.kt` | 删 `showClipboardSheet`/`onOpenClipboard` 参数链/弹层挂载；Clipboard 分支传 port |
| `WidgetPropertySheet.kt` | ClipboardSection 删「点按行为」chips，保留形状+说明 |
| `WidgetPreview.kt` / `AddWidgetPicker.kt` | 预览卡改迷你列表视觉；desc 改「历史列表·点按粘贴」 |
| `WorkspaceScreenTest.kt` 等 | 13 个剪贴板用例按内嵌列表改写；serde 改旧格式兼容断言 |

### 9.4 兼容性

- settings.json **v4 不 bump**：新文件无 `config` 字段；旧 APK（0.35–0.37）读新文件
  → config 缺失=默认 sheet（预览卡+弹层行为照旧）；新 APK 读旧文件 → `config.tap` 被忽略；
- 存量已放置的剪贴板组件保持原 rect/shape（0.34×0.12 小面渲染表头+约 1 行，可手动拉大）。