# 安卓端 UI 改版落地方案（MIUI 风格）

> 版本 v1.0｜2026-11-25｜目标版本 **0.32.0**（纯 UI，零协议 / 零 PC 变更）
> 视觉基准：仓库内 Vue 3 参考稿 `design/ui-mockup/`（可热更新，比截图更权威）
> 用法：新会话先读 `任务继承.md` → 读本文 → 按 §7 分阶段动工 → 按 §8 验收

---

## 1. 背景与目标

### 1.1 现状（0.31.0 基线）

| 维度 | 现状 |
| --- | --- |
| 主题 | `MainActivity.kt:148` 裸 `MaterialTheme {}`，无父主题 → M3 baseline 紫；纯浅色，无深色适配 |
| 体系 | 无 `designsystem` 模块；全仓库无 Color.kt / Theme.kt / Type.kt / Shape.kt |
| 圆角 | 逐处硬编码：16dp×7、12dp×2、10dp×3、8dp×11、50%…无统一 Shape |
| 字号 | 全 M3 默认值，未覆写 Typography |
| 导航 | `ModalNavigationDrawer` + 纯文字 `NavigationDrawerItem`（无图标）；顶栏为手写 Row + Unicode「≡」 |
| 弹层 | 居中 `Dialog` + `Surface(16dp)` 限高 560dp 内部滚动；唯一 `ModalBottomSheet` 是文本输入弹层 |
| 硬编码色 | 触摸板机身 `0xFF212226`、状态角标三色、手柄 ABXY 四色、IME 背景 |
| 已有视觉资产 | 触摸板黑色拟物面（0.20.1，用户多轮确认）、画布组件的深色玻璃系 |

### 1.2 目标

1. 建立**唯一设计令牌来源**（对应参考稿 `tokens.css`），消灭逐处硬编码圆角/色值/字号
2. 浅色界面整体改造为 MIUI 语言：分组卡片、实心色块反馈、彩色语义图标、磨砂层级（降级见 §5.1）
3. 抽屉/顶栏/弹层统一为同一套壳层组件
4. 工作台画布（触摸板拟物面 + 组件渲染）**保持不变**（除经确认的独立微调项）
5. 全部行为断言、协议、settings.json schema **零变更**

### 1.3 不做的事（边界，重要）

- ❌ 不改协议双端（v1.9 保持）、不改 PC 端任何代码
- ❌ 不改 settings.json 结构（v4 不 bump）
- ❌ 不改导航结构（字符串 `page` 路由保留，不引 Navigation Compose / Scaffold）
- ❌ 不改触摸板拟物面（`TouchpadPalette` 定值）与画布组件交互几何
- ❌ 不引入第三方 UI / 图标 / 模糊库（延续「零外部包」与「不引 material-icons-extended」决策）
- ❌ 不打包字体（用系统 sans，MIUI 上即 MiSans）
- ❌ 不改现网文案（除参考稿明确调整处，如剪贴板条目重复提示合并为页尾一次说明）

---

## 2. 参考稿使用方式

```bash
cd design/ui-mockup && npm run dev      # http://127.0.0.1:5180
```

左侧清单逐屏对照（11 屏）。参考稿是**视觉目标**，不是功能规格；文案与交互以现网为准。

### 2.1 屏幕 ↔ 代码映射

| 参考稿（`design/ui-mockup/src`） | 现网 Compose | 改造性质 |
| --- | --- | --- |
| `screens/SpecScreen.vue` | 无 | 设计规范速查，仅参考 |
| `screens/ComponentGallery.vue` | 无 | 画布组件视觉参照（7 类变体） |
| `components/NavDrawer.vue` + `AppTopBar.vue` | `MainActivity.kt:650-783`（`AppTopBar` / `StatusBadge` / `AppDrawerContent`） | 重写为壳层组件 |
| `screens/ConnectionScreen.vue` | `MainActivity.kt:564-642`（内联 `ConnectionScreen`） | 抽独立文件 + 重排 |
| `screens/SettingsScreen.vue` | `app/SettingsScreen.kt` | 重排为分组卡片 |
| `screens/ClipboardScreen.vue` | `feature/clipboard/ClipboardScreen.kt` | 列表结构重排 + 筛选 |
| `screens/TextScreen.vue` | `feature/keyboard/TextInjectScreen.kt` | 卡片化 + 按钮层级 |
| `screens/FilesScreen.vue` | `feature/files/FileTransferScreen.kt` | 卡片化 + 历史分组 |
| `screens/AudioScreen.vue` | `feature/audio/AudioStreamScreen.kt` | 模式改实心分段 |
| `screens/WorkspaceRun.vue` / `WorkspaceEdit.vue` | `feature/workspace/WorkspaceScreen.kt` | 外围可选（P5） |
| `components/canvas/*.vue` | `feature/workspace` 同名组件 | 默认不改（P6 可选） |

---

## 3. 设计令牌（唯一事实来源）

### 3.1 色板

| 令牌 | 值 | Compose 映射 | 用途 |
| --- | --- | --- | --- |
| `--accent` | `#3482FF` | `primary` | 主操作、选中、读数线 |
| `--accent-strong` | `#1C66E8` | `primary` 按下态自算 | 深一档强调 |
| `--accent-tint` | `#3482FF` 10% | `primaryContainer` | 仅小面积（选中行/角标） |
| `--ok` / `--ok-solid` | `#35C759` / `#2ECC5C` | 扩展色 `success` / `successSolid` | 状态、驱动模式块 |
| `--warn` | `#FF9F0A` | 扩展色 `warn` | 监听中、引导 |
| `--danger` | `#FF3B30` | `error` | 停止/删除/清空 |
| `--bg` / `--bg-deep` | `#F3F4F7` / `#EBEEF3` | `background` | 页面底 |
| `--card` / `--card-2` | `#FFFFFF` / `#F6F7FA` | `surface` / `surfaceVariant` | 卡片 / 行内块、分段容器 |
| `--text-1` | `#17181C` @0.92 | `onSurface` | 正文标题 |
| `--text-2` | `#17181C` @0.55 | `onSurfaceVariant` | 副标题、说明 |
| `--text-3` | `#17181C` @0.34 | 扩展色 `textTertiary` | 元信息、页脚 |
| `--divider` | `#17181C` @0.07 | 扩展色 `divider` / `outline` | 分隔线、卡片描边 |
| `--canvas-bg` | `#17181C` | 常量 `MiTokens.CanvasBg` | 工作台画布（恒定，不随主题） |
| `--canvas-card` | `#212226` | 常量 `MiTokens.CanvasCard` | 触摸板机身（沿用现状） |

### 3.2 图标语义色（彩色图标、无背景容器）

| 语义 | 色 | 使用处 |
| --- | --- | --- |
| 连接 / 触摸板 | `#3482FF` | 抽屉、连接页、快捷入口 |
| 文本 | `#A66BFF` | 抽屉、设置、剪贴板条目 |
| 文件 / 音效 | `#FF9500` | 抽屉、设置、剪贴板图片 |
| 音频 | `#00C2B2` | 抽屉、音频页 |
| 剪贴板 | `#35C759` | 抽屉、设置、文本页 |
| 震动 | `#FF5C8A` | 设置 |
| 警示 | `#FF9F0A` | 电池白名单引导 |
| 中性 | `textTertiary` | 关于、说明类 |

### 3.3 圆角 / 字号 / 间距

| 令牌 | 值 | M3 `Shapes` 槽 |
| --- | --- | --- |
| `--r-card` | 22dp | `large` |
| `--r-sheet` | 26dp | `extraLarge` |
| `--r-row` | 16dp | `medium` |
| `--r-inner` | 12dp | `small` |
| `--r-pill` | 999dp（`RoundedCornerShape(50)`） | 按钮/角标/分段 |

字号：页标题 26/700（`headlineMedium`）、区块标题 18/600（`titleMedium`）、分组标题 16/600（`titleSmall`）、正文 15/400（`bodyMedium`）、辅助 13/400（`bodySmall`）、角标 12/400（`labelSmall`）。

间距：页面水平 20dp；卡片内 16–18dp；行最小高 54dp（单行）/ 78dp（带缩略位）；分组间距 18–20dp；卡片间距 14dp。

### 3.4 三条硬性设计规则（用户明确要求）

1. **实心色块反馈**：主操作 / 危险操作 / 选中态用实心饱和色块（蓝/绿/红）。`*-tint` 只允许出现在极小面积（状态角标、列表选中行、"最新"标签）。
2. **图标自带色彩**：有图标的控件由彩色图标本身表达语义，**不套彩色背景方块**。
3. **文字操作纯色链接**：行内次要操作（去设置 / 取消 / 清空）用纯色文字（蓝 / 红），不加背景。

---

## 4. 新模块 `core:designsystem`

### 4.1 结构与注册

```
android/core/designsystem/
├─ build.gradle.kts                  # compose + material3，仅依赖 compose（不依赖 feature）
└─ src/main/
   ├─ kotlin/com/simpletouch/designsystem/
   │  ├─ MiTokens.kt                 # 色值/圆角/间距/图标语义色常量（对应 tokens.css）
   │  ├─ MiTheme.kt                  # MiTheme{} / MiExtendedColors / Type / Shapes
   │  ├─ MiIcon.kt                   # vector 资源目录（ic_mi_*）
   │  └─ components/
   │     ├─ MiCard.kt                # 卡片（22dp + 克制阴影）
   │     ├─ MiGroupHeader.kt         # 卡外分组标题
   │     ├─ MiRow.kt                 # 设置行（彩色图标 + 标题 + 副标题 + trailing）
   │     ├─ MiButton.kt              # Primary / Outline / Danger / Text / GhostDanger
   │     ├─ MiSegmented.kt           # 实心分段选择器（含 green 变体）
   │     ├─ MiBadge.kt               # 状态角标（tint 底 + 圆点）
   │     ├─ MiTopBar.kt              # 全局顶栏（≡ / 标题 / 角标 / actions 槽）
   │     └─ MiDivider.kt             # 行分隔线（起点可偏移，用于缩略位对齐）
   └─ res/drawable/ic_mi_*.xml       # 24dp vector（Material 官方 path，Apache 2.0）
```

注册：`android/settings.gradle.kts:29` 的 `include(...)` 追加 `":core:designsystem"`；
`app` 与 6 个 feature 模块 `build.gradle.kts` 加 `implementation(project(":core:designsystem"))`
（`core:designsystem` 不得反向依赖任何 feature/app）。

### 4.2 MiTheme 骨架

```kotlin
// MiTokens.kt
object MiTokens {
    val Accent = Color(0xFF3482FF)
    val AccentStrong = Color(0xFF1C66E8)
    val Ok = Color(0xFF35C759)
    val OkSolid = Color(0xFF2ECC5C)
    val Warn = Color(0xFFFF9F0A)
    val Danger = Color(0xFFFF3B30)
    val Bg = Color(0xFFF3F4F7)
    val Card = Color(0xFFFFFFFF)
    val Card2 = Color(0xFFF6F7FA)
    val Text1 = Color(0xEB17181C)   // 0.92
    val Text2 = Color(0x8C17181C)   // 0.55
    val Text3 = Color(0x5717181C)   // 0.34
    val Divider = Color(0x1217181C) // 0.07
    val Scrim = Color(0x590A0C10)
    // 画布恒定色（不随主题）
    val CanvasBg = Color(0xFF17181C)
    val CanvasCard = Color(0xFF212226)
    // 图标语义色
    val IconAccent = Accent
    val IconText = Color(0xFFA66BFF)
    val IconFile = Color(0xFFFF9500)
    val IconAudio = Color(0xFF00C2B2)
    val IconClip = Ok
    val IconVibe = Color(0xFFFF5C8A)
    val IconNeutral = Text3
}

// MiTheme.kt
@Immutable
data class MiExtendedColors(
    val success: Color,
    val successSolid: Color,
    val warn: Color,
    val textTertiary: Color,
    val divider: Color,
)

val LocalMiColors = staticCompositionLocalOf { MiExtendedColors(...) }

private val LightScheme = lightColorScheme(
    primary = MiTokens.Accent,
    onPrimary = Color.White,
    primaryContainer = MiTokens.Accent.copy(alpha = 0.10f),
    onPrimaryContainer = MiTokens.Accent,
    secondary = MiTokens.Accent,
    error = MiTokens.Danger,
    onError = Color.White,
    background = MiTokens.Bg,
    onBackground = MiTokens.Text1,
    surface = MiTokens.Card,
    onSurface = MiTokens.Text1,
    surfaceVariant = MiTokens.Card2,
    onSurfaceVariant = MiTokens.Text2,
    outline = MiTokens.Divider,
    outlineVariant = MiTokens.Divider,
    scrim = MiTokens.Scrim,
)

private val MiShapes = Shapes(
    extraSmall = RoundedCornerShape(10.dp),
    small = RoundedCornerShape(12.dp),
    medium = RoundedCornerShape(16.dp),
    large = RoundedCornerShape(22.dp),
    extraLarge = RoundedCornerShape(26.dp),
)

@Composable
fun MiTheme(
    darkTheme: Boolean = false,            // P6 已接深色（MiThemeMode 解析后传入）
    content: @Composable () -> Unit,
) = MaterialTheme(
    colorScheme = if (darkTheme) DarkScheme else LightScheme,
    shapes = MiShapes,
    typography = MiTypography,
    content = {
        CompositionLocalProvider(LocalMiColors provides ext) { content() }
        // 另需提供 textTertiary/divider 便捷读取：val MiExt = LocalMiColors.current
    },
)
```

Typography 用 `Typography()` 覆写 `headlineMedium/titleMedium/titleSmall/bodyMedium/bodySmall/labelSmall`；**不要在 TextStyle 里写死 color**（会污染所有该 style 文本，参考 0.29.0 PC `TabItem.Foreground` 泄漏先例）。

### 4.3 关键组件签名

```kotlin
@Composable fun MiCard(modifier: Modifier = Modifier, content: @Composable ColumnScope.() -> Unit)
// Surface(shape = MaterialTheme.shapes.large, color = surface, shadowElevation = 2.dp)

@Composable fun MiGroupHeader(title: String, modifier: Modifier = Modifier)

@Composable fun MiRow(
    title: String,
    subtitle: String? = null,
    modifier: Modifier = Modifier,
    leading: (@Composable () -> Unit)? = null,   // 彩色图标（24dp，无底）
    trailing: (@Composable () -> Unit)? = null,
    onClick: (() -> Unit)? = null,
)

@Composable fun MiButton(
    text: String,
    onClick: () -> Unit,
    kind: MiButtonKind = MiButtonKind.Primary,   // Primary|Outline|Danger|Text|GhostDanger
    modifier: Modifier = Modifier,
    icon: ImageVector? = null,
    enabled: Boolean = true,
)

@Composable fun MiSegmented(
    options: List<String>,
    selectedIndex: Int,
    onSelect: (Int) -> Unit,
    modifier: Modifier = Modifier,
    tone: MiSegTone = MiSegTone.Accent,          // Accent | Green
)

@Composable fun MiBadge(text: String, tone: MiBadgeTone = MiBadgeTone.Ok)  // Ok|Warn|Off
```

`MiTopBar(title, onOpenDrawer, badge, actions: @Composable RowScope.() -> Unit)`：高 56dp、40dp 圆形 ≡ 点击区、标题 17sp SemiBold、角标紧随标题。

### 4.4 图标清单（`ic_mi_*.xml`，24dp）

P0 必需（12）：`menu / link / touch / text / folder / audio / clipboard / settings / chevron-down / chevron-right / plus / close`
P1–P3 按屏补（约 20）：`trash / check / image / doc / send / wifi / bt / vol-up / vol-down / tune / rotate / scroll / note / vibration / shield / info / download / copy / monitor / tablet / power / gauge / gamepad / paste`

约定：与既有 14 款 `ic_wk_*.xml`（`feature/workspace/res/drawable`）同源做法——Material 官方 path data（Apache 2.0），本地命名为 `ic_mi_*`，不引 `material-icons-extended`（debug 包膨胀，0.16.0 决策）。

---

## 5. 技术约束与降级（必须先定，否则会返工）

### 5.1 磨砂玻璃在 API 30 上不可用

- `Modifier.blur` / `RenderEffect` 要求 **API 31+**；测试机 Pad 5 Pro 是 **Android 11 / API 30**，minSdk 28。
- 参考稿的 `backdrop-filter` 只是视觉示意，**落地不追求真实模糊**：
  - 顶栏：`surface.copy(alpha = 0.96f)` + 底部 1dp `divider` 描边
  - 抽屉：`ModalDrawerSheet` 默认 surface + `drawerShape = RoundedCornerShape(topEnd = 26.dp, bottomEnd = 26.dp)`
  - 弹层：不透明 `surface`（22dp 圆角）
  - API 31+ 设备可选加 `Modifier.blur` 分支，但不作为验收项
- 不引入 blur 第三方库（haze 等）。

### 5.2 字体

不打包 MiSans（体积）；`FontFamily.Default`。MIUI 设备上系统字体即 MiSans，视觉一致；其他设备回退系统 sans，可接受。

### 5.3 M3 1.3.1 已知限制

- `NavigationDrawerItem` 无 `String` label 重载、无 `enabled` 参数 → 灰显沿用「降透明 + 点击无操作」手法（0.9.0 已踩）
- `Slider` 对测试注入 drag/tap 不响应 → androidTest 一律走 `SemanticsActions.SetProgress`（经验 #38）
- `Switch` 尺寸固定（32dp 轨高）→ 用默认尺寸 + colors 定制，不重绘（参考稿 28dp 差异可接受）
- 保持「无 Scaffold」惯例（现网 Column + 顶栏 + Box 权重布局）

### 5.4 状态栏 / 系统栏

- 0.32.0 只做浅色：`themes.xml` 已是 `Theme.Material.Light.NoActionBar`；建议改用 `enableEdgeToEdge()` + 状态栏图标自适应（API 30 用 `windowLightStatusBar`）
- 工作台页为深色画布：进入时状态栏图标转白、离开还原（对应参考稿 `dark` 状态栏）

---

## 6. 逐屏改造清单

### 6.1 壳层（顶栏 / 抽屉 / 页面底）

| 项 | 现状 | 目标 |
| --- | --- | --- |
| 顶栏 | 手写 `Row` + Unicode「≡」48dp | `MiTopBar`：40dp 圆形 ≡ 点击区（图标 `ic_mi_menu`）、标题 17sp、状态角标紧随、actions 槽位保留（触摸板页方案 chip / 编辑入口） |
| 状态角标 | pill + 圆点（三色） | `MiBadge`：tint 底 + 圆点，Ok/Warn/Off 三态色沿用 |
| 抽屉 | 纯文字 `NavigationDrawerItem` | 品牌头（42dp 蓝渐变方块 logo + 名称 + "蓝牙外设 · 已连接"）+ 7 项带彩色图标（顺序不变）+ 未连接降透明 0.38 + 尾部「连接后可用」角标 + 底部版本号；面板宽 280dp、右侧 26dp 圆角 |
| 页面底 | 默认 surface | `background`（#F3F4F7）；各页统一水平 padding 20dp |
| 返回键 | `BackHandler` | 不变 |

**必须保持**：`gesturesEnabled = !(page == "touchpad" && channel != null)`（触摸板页禁左缘滑出，0.9.0 关键决策；MIUI 全面屏手势也依赖显式 ≡ 入口）。

### 6.2 连接页（`MainActivity.kt:564-642` → 新 `app/ConnectionScreen.kt`）

- 结构：顶栏 → 状态主卡（彩色 `ic_mi_monitor` + 设备名 + 已连接时长 + **实心红「停止监听」**）→ 电池白名单卡（`ic_mi_shield` 琥珀 + 纯蓝「去设置」）→ 三宫格快捷入口（触摸板/文本/文件互传，彩色图标无底）→ 日志卡（15sp 标题 + 12sp 时间列）
- 行为不变：启停监听、白名单引导跳转、三入口导航、日志 LazyColumn 自动滚底
- 抽出独立文件后 `MainActivity` 只保留装配（减少 700+ 行主文件负担）

### 6.3 设置页（`app/SettingsScreen.kt`）

- 结构：四个分组卡（触摸板 / 触发反馈 / 剪贴板 / 关于），组标题在卡外
- 行：`MiRow` + 彩色图标（灵敏度蓝 / 自然滚动紫 / 滚动阈值青 / 音效橙 / 震动粉 / 剪贴板绿 / 关于灰）+ 实时数值（13sp 右对齐）
- 滑杆行：行标题 + 数值同行，滑杆独占下一行（参考稿 `.mi-row.col`）
- 开关：M3 `Switch` + `SwitchDefaults.colors(checkedTrackColor = accent)`
- 音效/震动子项随开关显隐的行为不变（`v-if` 语义 → `if` 条件组合）
- **保留**：文案、`steps` 量化、`store.update` 调用点、Slider 的 SetProgress 测试路径

### 6.4 剪贴板页（`feature/clipboard/ClipboardScreen.kt`）

- 结构：活动进度卡（彩色图标 + 标题 + 副行 + 百分比 + 纯红「取消」+ 4dp 内嵌进度条）→ 分组标题「剪贴板历史」+ 条数 + 纯红「清空」→ 筛选 chips（全部/文本/图片，`MiChip`）→ **单卡列表**（分隔线，起点 84dp 对齐缩略位右侧）→ 页尾一次性说明
- 行：左侧 56dp 位（图片=圆角缩略图，文本=紫 T，链接=蓝链）+ 正文 2 行 + 信息行（字符数/尺寸·KB/时间 + 「最新」小标签）
- 新增交互：筛选 chips **仅前端过滤已加载列表**（不改 `ClipboardController`/历史结构）；筛选无结果走空态
- **必须保留** testTag：`clipboard_empty` / `clipboard_item_<id>` / `clipboard_clear` / `clipboard_clear_confirm` / `clipboard_pasting`（+ 取消），长按菜单（复制/存相册/删除）语义不变

### 6.5 文本页（`feature/keyboard/TextInjectScreen.kt`）

- 草稿卡（输入区 16dp 圆角 + 底部元信息行）→ 实心蓝主按钮「直注发送」+ 描边蓝次级「发送到 PC 剪贴板」→ 说明卡（两行彩色图标 + 标题 + 说明）
- 保留：文本长度计数、caps 门控、发送路径

### 6.6 文件互传页（`feature/files/FileTransferScreen.kt`）

- 发送卡（实心主按钮 + 副行说明）→ 进行中进度卡（文件名 + 已传/总 + 速度 + 4dp 进度 + 纯红取消）→ 历史分组（`MiCard` + `MiRow`：方向彩色图标 + 文件名 + 大小·时间 + 状态色文字）
- 「已完成 / 已中断」状态用 `success` / `danger` 纯色文字（不用背景）
- 保留：SAF 选择、进度节流、互传历史 50 条

### 6.7 音频输出页（`feature/audio/AudioStreamScreen.kt`）

- 模式二选改 `MiSegmented(tone=Green)`：**镜像=蓝实心 / 驱动=绿实心**（对齐参考稿与 MIUI「上网卡」绿色语义）
- 当前模式说明卡（彩色图标 + 标题 + 副行）→ 启停按钮（未运行=实心蓝「开始输出」/ 运行中=实心红「停止输出」）→ 实时状态卡（采样格式/帧率/缓冲液位滑杆）→互斥说明卡
- 保留：caps 门控、`auto_audio` 自动化入口、STAT 数据绑定

### 6.8 弹层体系

| 组件 | 现状 | 目标 |
| --- | --- | --- |
| `SheetsCommon.SheetDialog` | `Surface(16dp)` + 限高 560dp 内部滚动 | 22dp 圆角；**限高与「关键操作置顶」策略不变**（经验 #49） |
| 行控件 | `◉/○` Unicode 选中标记 | `RadioButton` 或自绘圆点；资源选项行彩色缩略/图标 |
| `QuantizedSlider` | M3 默认 | 轨道/拇指配色定制；`SemanticsActions.SetProgress` 测试路径不变 |
| `TextInputSheet` | M3 `ModalBottomSheet` 默认 | 26dp 顶圆角 + 拖柄 + 内边距；IME 行为不变 |
| `WidgetPropertySheet` / 三 PickPane | 居中 Dialog + pane 状态机 | **P4 可选**：视觉与上述统一，全部 `KNOB_/WHEEL_/JOYSTICK_` testTag 与实时回写行为不变 |

### 6.9 工作台外围（P5，可选，需确认）

- 顶栏右侧：方案 chip（`MiChip` + `chevron-down`）、「编辑布局」由 `TextButton` → `MiButton(Outline)`；编辑态「正在编辑「x」」保留
- 页点 pill / 编辑工具栏：改深色玻璃配色（`CanvasBg` 系），结构与 testTag 不变
- 画布组件本体（按钮/旋钮/滚轮/摇杆/任务栏/触摸板）：**默认不动**；滚轮读数线（中央蓝刻度，参考稿已定稿）可作为独立小项单独评审后再改 `WheelWidget`

---

## 7. 分阶段实施计划

> 每阶段独立提交（Conventional Commits），阶段内可再拆；版本号在 P7 统一改。

| 阶段 | 内容 | DoD（完成判定） | 估时 |
| --- | --- | --- | --- |
| **P0 基础设施** | 新模块 `:core:designsystem` + gradle 注册 + `MiTokens/MiTheme/Typography/Shapes/MiExtendedColors` + `MiCard/MiRow/MiGroupHeader/MiButton/MiSegmented/MiBadge/MiTopBar` + 12 款图标；`MainActivity` 把裸 `MaterialTheme` 换成 `MiTheme`（视觉仅换色板，布局不动） | `assembleDebug` 绿；JVM `./gradlew test --rerun` 全绿；真机启动无异常、截图确认色板生效 | 1 天 |
| **P1 壳层** | `MiTopBar` 替换手写顶栏；抽屉品牌头 + 彩色图标项 + 280dp + 圆角 + 版本尾注；页面底 `background` | 抽屉 7 项导航全通；未连接降透明与「连接后可用」角标保留；触摸板页手势禁用不变；androidTest 全绿 | 1 天 |
| **P2 连接页 + 设置页** | `ConnectionScreen` 抽文件并重排；`SettingsScreen` 分组卡片 + 彩色图标 + 实心开关/滑杆 | 真机逐屏对照参考稿截图；启停监听 / 白名单跳转 / 8 项设置即时落盘冒烟通过 | 1–1.5 天 |
| **P3 四个功能页** | 剪贴板（单卡列表 + 筛选 + 活动进度）/ 文本 / 文件互传 / 音频（实心分段） | 各页截图对照；点按粘贴、清空二次确认、发送文件、音频开关与 STAT 显示冒烟通过；剪贴板 testTag 全保留 | 2 天 |
| **P4 弹层统一** | `SheetDialog` 22dp + 行控件 + 滑杆/开关配色；`TextInputSheet` 顶圆角；（可选）属性面板与三 PickPane | 弹层限高与关键操作置顶行为不变；workspace androidTest 全绿 | 1 天 |
| **P5 工作台外围（可选）** | 方案 chip / 编辑入口 / 页点 / 编辑工具栏配色 | 画布编辑/保存/翻页行为零变更；androidTest 全绿 | 0.5 天 |
| **P6 深色主题（可选）** ✅ 已完成 2026-11-25 | `DarkScheme` + `MiThemeMode`（跟随系统/浅色/深色）+ 画布恒定色不变 + 状态栏图标反色 + 自研 IME 适配 | 两主题切换截图；画布区两种模式下观感一致（恒定深色）；见 §12 实施记录 | 1 天 |
| **P7 回归与收尾** ✅ 已完成 2026-11-25 | 全量 JVM + 真机 androidTest；E2E 坐标重测；文档更新；版本 0.32.0 | 见 §8 与 §13（提交/tag 待用户确认） | 1 天 |

命令基线：

```bash
cd android && export JAVA_HOME="C:\Program Files\Android\Android Studio\jbr"
./gradlew assembleDebug && ./gradlew test --rerun
"$LOCALAPPDATA/Android/Sdk/platform-tools/adb.exe" install -r app/build/outputs/apk/debug/app-debug.apk
./gradlew :app:connectedDebugAndroidTest          # 视需要分模块
```

---

## 8. 验收标准

### 8.1 视觉

- [x] 每屏与参考稿逐项对照（背景色、圆角、分行结构、按钮形态、图标颜色），截图归档 `docs/ui-redesign-shots/`（新目录，按屏幕命名）
- [x] 三条硬性规则落地：主/危险操作实心；图标彩色无底盒；行内操作纯色文字
- [x] 触摸板拟物面、画布组件深色系观感与 0.31.0 一致（未被"浅色化"污染）

### 8.2 功能与测试

- [x] 安卓 JVM 全绿（0.31.0 为 545 例 → **557**，+6 为 P6 `MiThemeModeTest`）
- [x] 真机 androidTest 全绿（**179/179**：workspace 122 + app 40 + touchpad 3 + clipboard 14）
- [x] 零协议变更（`docs/protocol.md` / test-vectors 不动）、零 PC 变更
- [x] settings.json v4 读写往返不变（改版不得新增/重排字段；**唯一例外**：P6 经用户批准新增 `themeMode`，见 §12，可加性兼容、v4 不 bump）
- [x] 行为冒烟：抽屉导航、触摸板滑动（不出抽屉）、剪贴板筛选/长按菜单/清空确认、文本草稿输入、音频开关；剪贴板点按粘贴/文本直注/文件互传行为路径零改动（沿用 0.31.0/P3 验收）

### 8.3 坐标与文档（易漏）

- [x] 顶栏高度、抽屉项位置、各页按钮坐标全部重测 → 更新 `任务继承.md` §6 坐标表与 `docs/ui-drawer-acceptance.md` §6
- [x] 相关验收文档追加 0.32.0 附录（`docs/ui-drawer-acceptance.md` §6、`docs/workspace-acceptance.md` 0.32.0 附录、`docs/clipboard-acceptance.md` 0.32.0 附录）
- [x] 版本号：`versionCode` 43、`versionName = "0.32.0"`（`app/build.gradle.kts`）
- [ ] 打 tag `0.32.0-done`（合 main 后，沿用现有惯例；**待提交/合 main**）

---

## 9. 风险与已知坑（改版前务必过一遍）

1. **MIUI 边缘手势**：抽屉只能靠 ≡ 呼出；不要为"更现代"移除按钮（经验 #31）。触摸板页 `gesturesEnabled=false` 保持不变。
2. **弹层关键操作被裁**：改圆角/内边距时，返回/保存/删除必须置顶恒可见（经验 #49）。
3. **Slider 测试注入失效**：所有滑杆断言走 `SemanticsActions.SetProgress`（经验 #38），不要写 `performTouchInput`。
4. **testTag 语义边界**：`combinedClickable` 是 merge boundary，子节点 tag 只在 unmerged tree 可见（经验 #55）。改造剪贴板行结构时，`clipboard_item_*` 继续挂在可点击行自身。
5. **坐标全失效**：改版后所有既有 E2E 坐标（连接页按钮、抽屉项、剪贴板条目）都会漂移 → 每阶段结束立即 screencap 重测，不要沿用旧值。
6. **截图缩放**：`Read` 显示 screencap 会按宽缩放（×1.28），取色/坐标一律用 PNG 真实尺寸（经验 #50/#59）。
7. **androidTest 卸载重装丢数据**：回归前备份测试机 `settings.json`，结束后恢复（0.20.2 起的惯例）。
8. **library 模块 connectedAndroidTest 不刷新 APK**：视觉核对前显式 `install -r` 并核对 versionName（0.13.1 经验）。
9. **uiautomator dump 在持续重组界面失败**：进度动画/连续刷新时改用 `adb exec-out screencap`（经验 #65）。
10. **API 30 无模糊**：不要试图用 `Modifier.blur` 追参考稿磨砂（§5.1）。
11. **新增模块注册**：`settings.gradle.kts` 漏加 → 编译期 `Unresolved reference`；依赖方向必须 feature → core，不得反向。
12. **文案变动会打断断言**：除参考稿明确调整（剪贴板重复提示合并），一律保留现网文案。

---

## 10. 后续可选（不在 0.32.0 范围）

- 画布组件视觉统一（滚轮读数线已定稿，其余组件参考 `ComponentGallery.vue` 单独评审）
- 动效（页面切换、卡片按下反馈、分段滑动指示）
- 触摸板/旋钮/摇杆真实手感增强（需真机人工复核，沿用现有验收清单）

---

## 11. 新会话启动清单

1. 读 `任务继承.md`（最新状态与经验）
2. 读本文（§3 令牌、§4 模块、§6 逐屏、§7 阶段）
3. `cd design/ui-mockup && npm run dev` 打开参考稿（http://127.0.0.1:5180）
4. 确认基线：`cd android && ./gradlew assembleDebug && ./gradlew test`（全绿再动工）
5. 从 P0 开始，每阶段结束 → 截图对照 + 测试 + 提交；阶段 DoD 见 §7

---

## 12. P6 深色主题实施记录（2026-11-25，已完成）

### 12.1 决策（用户确认）

- **切换方式：跟随系统 + 手动覆盖**——设置页「外观 → 深色模式」三段选择（跟随系统 / 浅色 / 深色），手动模式优先；`settings.json` 追加 `themeMode`（`system` 缺失默认，未知值回落），**v4 可加性兼容、不 bump**（§8.2「不新增字段」的唯一经批准例外）。
- **自研输入法 `SimpleTouchIme` 一并适配**（独立系统窗口，与 App 共用同一份主题偏好）。

### 12.2 落地

- **令牌**：`MiTokens.Dark*` 照参考稿 `tokens.css .dark`——`bg #101114 / bgDeep #0C0D10 / card #1D1F24 / card2 #26282E`、白 8% 分隔线、白 16% 底轨、白 92/55/34% 三级文字、深色 glass/scrim。强调色与语义色两主题同源（`#3482FF / #35C759 / #FF9F0A / #FF3B30`），避免语义漂移。
- **主题入口**：`MiTheme(darkTheme = ...)` 接 `MiDarkScheme` + 深色 `MiExtendedColors`；扩展色新增 `track` 字段（滑杆/开关/进度条统一底轨）。
- **主题模式**：`core:designsystem` 新 `MiThemeMode`（`System/Light/Dark` + `key/fromKey/resolveDark`）与 `MiThemeModeProvider`；`SimpleTouchApp` 实现转发 `SettingsStore.themeMode`，供同进程 IME 读取。设置页新「外观」分组：Moon 图标 + 当前值 + `MiSegmented`（testTag `settings_theme_mode`），选中即 `updateThemeMode`（即时重组 + 异步落盘）。
- **外壳**：`MainActivity` 解析 `darkTheme` 传入 `MiTheme`；系统栏改为**三态统一驱动**——普通页状态栏=surface / 导航栏=background，画布沉浸=CanvasBg 浅图标，画布上抽屉=抽屉 surface（图标随主题反色）；退役 P5.5 快照/恢复模型；窗口底色随主题设置（冷启动首帧不闪）；manifest `configChanges` 加 `uiMode`（系统深色切换不重建 Activity）；新增 `values-night/themes.xml` 深色启动窗口底色。
- **页面/组件**：`MiExt.track` 替换 `MiTokens.Track`（MiSlider、设置页开关、音频/剪贴板/文件三条进度条）；`MiTokens.IconNeutral` 用点改 `MiExt.textTertiary`；卡片/抽屉/弹层/AlertDialog 全部走 M3 槽位（DarkScheme 覆盖 `surfaceContainer*`）。
- **画布域零改动（0.32.0 P6 当时）**：`MiCanvasTheme` / `MiTokens.Canvas*` 不随主题，浅/深两种外壳下观感一致。
  **0.34.0 已推翻该限制**：画布域改为跟随外观，浅色外观提供银白触摸板+白玻璃/浅金属组件，详见
  `docs/workspace-canvas-visual-plan.md` §0.2。
- **IME**：键帽/状态栏/按键文字按主题取深/浅令牌（浅色沿用原 `#E8ECF2/#FFFFFF` 视觉）；`onStartInputView` 比对主题重建、`onConfigurationChanged` 重建；手动覆盖经 `MiThemeModeProvider` 与 App 同源。

### 12.3 验证

- 构建：`assembleDebug` 绿。
- JVM：**557**（0.31.0 基线 545 + 新增 `MiThemeModeTest` 6 例；含 debug+release 双变体与 protocol 33 例）。
- 真机 androidTest：**179/179**（workspace 122 + app 40 + touchpad 3 + clipboard 14）。
- 真机 E2E（Xiaomi Pad 5 Pro，2560×1600）：浅/深色逐页对照（连接/设置/抽屉/剪贴板/文件/音频/方案弹层）；**画布浅/深两种模式截图一致**；`cmd uimode night yes/no` 即时切换且页面状态不丢；手动覆盖（系统浅色 + `themeMode=dark`）App 与 IME 均深色；`themeMode` 落盘/读回；IME 浅色/系统深色/手动深色三态截图。
- 截图归档：`docs/ui-redesign-shots/p6-*.png`（13 张）。
- 测试机收尾：`settings.json` + `clipboard-history.json` 已备份/恢复（`tools/settings_backup_p6.json`、`tools/clipboard_history_backup_p6.json`），IME 切回搜狗、系统深色关闭。

---

## 13. P7 回归与收尾实施记录（2026-11-25，已完成）

### 13.1 版本与构建

- `versionCode 43` / `versionName "0.32.0"`（`android/app/build.gradle.kts`）；`assembleDebug` 绿，抽屉尾注实测 `SimpleTouch · v0.32.0`。
- JVM：**557** 全绿（debug+release 双变体 262×2 + protocol 33；含 P6 新增 6 例）。
- 真机 androidTest：**179/179**（workspace 122 + app 40 + touchpad 3 + clipboard 14，M2105K81AC / API 30）。

### 13.2 坐标复测（2560×1600 横屏，uiautomator dump 实测中心）

| 页面 | 元素 | 坐标 |
| --- | --- | --- |
| 全局 | ≡ 打开抽屉 | (81,123) |
| 抽屉 | 连接/触摸板/文本/文件互传/音频输出/剪贴板/设置 | y=301/408/515/622/729/836/943（x=353） |
| 连接 | 停止监听 / 去设置 | (1310,437) / (2400,647) |
| 连接 | 触摸板 / 文本 / 文件互传 | (466,957) / (1280,957) / (2094,957) |
| 设置 | 深色模式 跟随系统/浅色/深色 | (490,438) / (1280,438) / (2070,438) |
| 设置 | 指针灵敏度滑杆 / 自然滚动开关 / 滚动阈值滑杆 / 触发音效开关 | (1280,824) / (2415,1037) / (1280,1269) / (2415,1529) |
| 剪贴板 | 清空 / 筛选 全部·文本·图片 | (2459,256) / (106,374)(283,374)(460,374) |
| 文本 | 草稿框 / 直注发送 / 发送到 PC 剪贴板 / 复制到手机剪贴板 | (1280,418) / (1310,779) / (1310,919) / (1310,1373) |
| 文件互传 | 选择文件并发送 | (1309,297) |
| 音频输出 | 启停按钮 | (1310,256) |
| 工作台 | 方案 chip / 编辑布局（顶栏行尾） | (2134,123) / (2412,123) |

> 设置页 P6 新增「外观」分组后，其下所有行整体下移（旧 0.32.0 阶段前坐标作废）；旧 `docs/ui-drawer-acceptance.md` §5 是 0.9.0 历史坐标，已在该文 §6 提供 0.32.0 新表。

### 13.3 行为冒烟

- 抽屉 7 项导航、连接页状态、设置页外观分段：✓
- 触摸板滑动 → PC 光标移动（两轮 swipe 实测 X/Y 位移）：✓
- 剪贴板：文本/图片筛选、图片空态、长按菜单（复制到手机剪贴板/删除）、清空二次确认「取消」后历史仍 24 条：✓
- 文本页草稿输入与字符计数（`p7smoke` → 7 字符）：✓；清空由离页重置（未发送，避免向用户桌面焦点窗口注入）
- 音频输出开→47 帧/s、0 欠载、106ms 液位；再点停止→按钮回落「开启音频输出」：✓
- 剪贴板点按粘贴（会向 PC 焦点窗口注入 Ctrl+V）、文本直注、文件互传：行为路径 P6/P7 零改动，沿用 0.31.0/P3 验收，未在本次复测（避免污染用户桌面）。

### 13.4 已知陷阱（本轮再次踩到并恢复）

- `:app:connectedDebugAndroidTest` 结束会**卸载 App** → `files/` 数据全清。P7 流程：测试前备份
  `settings.json` + `clipboard-history.json` 到 `tools/settings_backup_p7.json` /
  `tools/clipboard_history_backup_p7.json`；测试后重新安装 → **先启动一次 App 让 `files/` 建立** →
  force-stop → `run-as cp` 绝对路径回填（相对路径 `files/...` 在 `run-as` 下会报 "not directory"）。
- `adb shell uiautomator dump /sdcard/...` 与 `adb push` 的设备绝对路径必须 `MSYS_NO_PATHCONV=1`，
  否则被 Git Bash 改写成 `/Files/Git/sdcard/...`（经验 #21 的延伸）。

### 13.5 剩余（待用户确认）

- 工作树仍包含 **0.31.0 + 0.32.0（P0–P7）** 未提交改动，需按版本拆分提交（建议：0.31.0 单独一笔，
  0.32.0 按 P0/P1–P2/P3/P4/P5/P6/P7 或至少 UI 改版单笔），随后合 main 打 `0.32.0-done` tag。
- 发布 `assembleRelease` + `apksigner verify` 未在 P7 执行（需本地 keystore；留待发布流程）。