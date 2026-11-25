# 画布（工作台）完整效果实现文档

> 版本 v1.3｜2026-11-25｜**状态：0.32.0 深色沉浸 C1–C4/P5.7 + 0.34.0 浅色画布均已实施**
> 目标：把工作台从「P5 外围深色控件」推进到参考稿的**完整沉浸画布效果**
> 关联文档：`docs/ui-miui-plan.md`（§3 令牌 / §6.9 工作台外围 / §7 P5）、`任务继承.md`
> 视觉基准：`design/ui-mockup/src/screens/WorkspaceRun.vue`、`WorkspaceEdit.vue`、
> `design/ui-mockup/src/components/canvas/*.vue`、`src/tokens.css`
> 用法：新会话先读 `任务继承.md` → 读本文 → 按 §7 阶段动工 → 按 §8 验收

---

## 0. 一句话目标

**仅在「触摸板工作台」页且已连接时**，把整屏切换为参考稿的深色沉浸画布：`CanvasBg` 背景、
透明顶栏 + 白色图标/文字、白色系统栏图标、深色玻璃组件面、可见编辑网格与强调色选中态；
离开工作台立即恢复现有浅色主题。**不改布局几何、方案数据、协议、PC 端、触摸板拟物面。**

---

## 0.1 实施结果（2026-11-25）

- **决策**：D1=改造组件面、D2=编辑布局实心蓝、D3=API 30 直接改色（均按推荐选项经用户确认）；
  D4=工具栏保持全宽、D5=预览跟随深色、D6=选中先实线 Accent 2dp、D7=归入 0.32.0（P7 前）。
- **C1 沉浸外壳**：`MiTokens` 新增 Canvas 色板（Line/Text/TextDim/Glass/GlassStrong/金属与
  滚轮圆柱色）；新 `MiCanvasTheme.kt`（`MiCanvasColors`+`LocalCanvasColors`+provider）；
  `MiTopBar(transparent)`；`MiChip(tone=Dark)`；`MainActivity` 根背景/透明顶栏/实心蓝编辑按钮/
  编辑提示 Accent/系统栏反色 effect（含抽屉白底切换与销毁恢复）；`WorkspaceScreen` 包
  `MiCanvasTheme`+CanvasBg 根背景，编辑网格 alpha 0.08→0.05。
- **C2 编辑态**：选中描边统一 Accent（Action 2dp/触摸板 2dp/任务栏占位 2dp）；缩放手柄
  白底+2.5dp Accent 边+阴影；页点 pill 间距/内边距微调（22dp 命中区保留）。
- **C3 组件面**：Action 深玻璃渐变+白 9% 1dp 边（基底层 CanvasBg 保证 picker 预览可读，
  内置图标 Accent）；旋钮金属渐变盘+白 22% 刻度环+Accent 指针+中心白点；滚轮圆柱渐变
  （朝向决定渐变轴）+白刻度+Accent 2.4dp 读数线+内高光/阴影+白 10% 边；摇杆深玻璃盘+
  1dp 白 10% 边+CanvasTextDim 箭头+Accent 活动态+hub 描边；任务栏 CanvasGlassStrong dock+
  白 8% 边+18dp 圆角+阴影+固定项虚线白 30%+非前台 alpha 0.78+Accent 指示条/badge。
  picker 预览与画布同源绘制（D5 确认）。
- **C4 验证**：全模块 JVM 全绿；真机（Pad 5 Pro）workspace **122/122**、app **40/40**、
  clipboard **14/14**；真机视觉/行为抽查——深色沉浸、透明顶栏、白系统栏图标、抽屉白底回切、
  切设置页恢复浅色、编辑网格/强调描边/手柄、滚轮触发 PC 音量、picker 深色预览、
  任务栏真实图标 dock（Accent 角标/指示条/固定项虚线）。截图归档
  `docs/ui-redesign-shots/p55-canvas-*.png`。

- **P5.7 细节对齐（2026-11-25，用户指定四项）**：
  ① **组件细节**——Action：字重 600 + 2dp 投影 + 方角圆角 12dp；旋钮：虚线刻度环
  （r≈87%、白22%、dash 1.6:5.2）、金属盘缩至 70% + 白12% 1dp 边 + 白6% 内环、短细 Accent
  指针（33%–57% R）、中心白点 8.3%R；摇杆：hub 20%→40% 渐变盘 + 白16% 边 + 偏移高光、
  箭头 88.3%→73.3%/白60%/圆头描边、盘边白12% 1.4dp；任务栏：角标 15dp + 2dp 深色描边环
  外溢 4dp、固定项虚线 1.4dp、dock 内边距 10×7、格距 7dp。
  ② **选中态**：全部改参考稿虚线外框（1.6dp Accent；Action inset 7dp / 手势组件与任务栏
  3dp / 滚轮 6dp / 触摸板 3dp），Action/Wheel 边缘保留 Accent 1dp；手柄 16dp 外落 3dp。
  ③ **页点**：从画布底部居中移到右下（end 16 / bottom 14）；pill 60% 玻璃 + 2dp 阴影 +
  8×14 内边距，点 6/8dp + 12dp 光晕、18dp 点击格（视觉点距 12dp）、＋白75%；触摸板提示
  移除上抬避让。
  ④ **编辑工具栏**：全宽条改参考稿底部居中浮动胶囊——外层 57dp 槽位保持画布几何不变，
  78% 玻璃 + 白8% 1dp 边 + 8dp 阴影，按钮 9×14/13sp 600、竖分隔线、保存实心蓝 + 勾图标；
  文案/回调/testTag 语义不变。

---

## 0.2 浅色画布（0.34.0，2026-11-25 已实施）

> 决策（用户审核通过）：D1 画布跟随应用外观；D2 触摸板银白拟物；D3 组件白玻璃/浅金属；
> D4 浅色画布底 `#F1F3F7`；D5 顶栏透明+深色文字；D6 深色画布保持 0.32.0 观感。

### 0.2.1 主题传播

- `MiTheme` 新增 `LocalMiDarkTheme`（`darkTheme` 解析结果），默认值 `true`：独立组合的
  androidTest/预览未经过 MiTheme 时仍是原深色画布，存量 122 例观感零漂移。
- `MiCanvasTheme(dark = LocalMiDarkTheme.current)` 按外观选择 `MiCanvasColors.of(dark)`；
  `MiTheme` 内部调用 `MiCanvasTheme(dark = darkTheme)` 提供色板（MainActivity 无需额外包装），
  顶栏/根背景/画布组件共用同一 provider；独立使用 WorkspaceScreen 时其内部 provider 兜底。
- 颜色只在组合作用域读取，不放入无 key 的 `remember`；切换主题即时重组、不重建 Activity、
  不丢草稿/页状态。

### 0.2.2 色板（深色=0.32.0 现值，浅色=0.34.0 新增）

| 语义 | 深色 | 浅色 |
| --- | --- | --- |
| 画布底 `bg` | `#17181C` | `#F1F3F7` |
| 卡片/亮面 | `#212226` / `#2A2C31` | `#FFFFFF` / `#F7F8FB` |
| 描边 / 强描边 | 白 8% / 白 30% | 黑 10% / 黑 30% |
| 主/次文字 | 白 86% / 白 45% | 黑 88% / 黑 45% |
| 玻璃 / 强玻璃 / 页点 pill | `#1C1D22` 78% / 72% / 60% | 白 78% / 72% / 80% |
| 编辑网格 | 白 5% | 黑 5% |
| Action 面 | 白 7.5→3.5% 渐变 + 白 9% 边 | 白 95→78% 渐变 + 黑 8% 边；灰显黑 4% |
| 旋钮 | `#33353B→#1E1F23` + 白 22% 环 | `#FFFFFF→#E2E6EE` + 黑 20% 环 |
| 滚轮 | `#2D2F35→#202226→#26282D` + 白 85% 刻度 | `#FFFFFF→#F2F4F8→#E6EAF1` + 黑 85% 刻度 |
| 摇杆 | `#212226` 55% 盘 + 白 12% 环 + 白 60% 箭头 | 白 70% 盘 + 黑 12% 环 + 黑 60% 箭头 |
| 任务栏 | `#141519` 72% dock + 白 8% 边 | 白 72% dock + 黑 10% 边；占位 `#E9EDF3` |
| 触摸板 | `#212226` + 白 10% 点阵 + 白 38% 角标 | `#FFFFFF` + 1dp 黑 8% 边 + 黑 7% 点阵 + 黑 30% 角标 |

实现位置：`MiTokens` 新增 `Canvas*Light` 令牌；`MiCanvasTheme.kt` 用嵌套色组
`chrome/knob/wheel/joystick/touchpad` 收敛组件色，组件内不再散落 `Color.White.copy(alpha=...)`。
强调色、ABXY 手柄惯例色（浅色加深变体）、任务栏真实图标、选中虚线框不变。

### 0.2.3 组件/外壳

- 触摸板：银白机身 + 顶缘黑 10% 内凹阴影 + 点阵 + 四角角标 + 1dp 边界；深色值逐字段不变。
- 组件：Action/旋钮/滚轮/摇杆/任务栏全部读组件色组；picker 预览复用同一组绘制函数/色组。
- 外壳：根背景/编辑网格/手势提示/触摸板编辑描边/浮动工具栏/页点 pill 读 palette；
  顶栏 transparent 前景改读 `LocalCanvasColors.current.text`；浅色画布的方案 chip 用
  `MiChipTone.Light`；系统栏按 `dark` 取 `CanvasBg` / `CanvasBgLight`，浅色画布深图标。
- 不改属性面板/文本输入/音效/震动/图标弹层的 MaterialTheme 取色（深色主题下仍是深色弹层）。

### 0.2.4 验证

- JVM **583/583**（debug+release；`core:designsystem` 新增 5 例色板选择/深色基线断言）。
- 真机 androidTest **185/185**：workspace **123**（新增 1 例浅色画布全组件渲染，真实触摸板注入）
  + app 40 + clipboard 14 + audio 5 + touchpad 3。
- 截图：`docs/ui-redesign-shots/p6.1-light-canvas-run.png`（浅色画布运行态：白玻璃 Action、
  银盘旋钮、银白滚轮、白盘摇杆、白 dock 任务栏、银白触摸板）。
- 零协议 / 零 PC / 零 settings schema 变更；方案数据不受影响。
- 深色画布色组逐字段复用 0.32.0 值；主题切换不重建 Activity、不丢状态。

---

## 1. 现状与基线（0.32.0 P0–P5.6 已完成）

### 1.1 已完成

| 阶段 | 内容 | 状态 |
| --- | --- | --- |
| P0 | `:core:designsystem`：MiTokens/MiTheme/MiIcon + 12 图标 + 8 壳层组件 | ✅ |
| P1 | MiTopBar / 抽屉 / 页面底 background | ✅ |
| P2 | 连接页 + 设置页 | ✅ |
| P3 | 剪贴板 / 文本 / 文件 / 音频四页（含音频 UI 停止死锁修复 #66） | ✅ |
| P4 | 弹层统一：SheetDialog 22dp、MiRadioDot、MiSlider、TextInputSheet 26dp 顶角 | ✅ |
| P5 | 工作台外围：方案 MiChip、编辑布局按钮、页点/编辑工具栏深色 | ✅ |
| P5.5 | 沉浸外壳（C1/C2）：Canvas 令牌/局部主题/透明顶栏/系统栏反色/深色根背景/网格/选中态 | ✅ |
| P5.6 | 组件面（C3）：Action/旋钮/滚轮/摇杆/任务栏深色玻璃化 + picker 预览同源 | ✅ |
| P5.7 | 参考稿细节对齐：组件几何/虚线选中框/右下页点/浮动工具栏（2026-11-25 用户指定） | ✅ |

当前测试基线：**JVM 545**、真机 androidTest **179/179**（workspace 122 + app 40 + clipboard 14 +
touchpad 3）。当前 `versionName=0.31.0`（P7 才统一 bump 0.32.0）。

### 1.2 当前工作台视觉缺口（P5 后仍未达到参考稿；**已由 C1–C3 全部解决，保留为设计依据**）

看 `docs/ui-redesign-shots/p5-topbar.png` / `p5-edit-toolbar.png`：

1. **画布空白区仍是浅色**（全局页面底 `#F3F4F7`），只有触摸板/组件是深色 → 参考稿整屏 `#17181C`
2. **顶栏仍是白色不透明**（MiTopBar 96% surface），标题/≡/编辑提示为深色 → 参考稿透明顶栏 + 白字
3. **状态栏仍是系统浅色**、深色图标 → 参考稿深色状态栏 + 白色图标
4. **编辑网格已存在但不可见**：`WorkspaceScreen` 用 `Color.White.copy(alpha=0.08f)` 画 10×10
   网格，浅底上几乎看不见；深底后自动生效
5. **组件面是浅色主题色**：Action 按钮 `primary` 实心蓝 / `surfaceVariant` 灰，
   旋钮/滚轮/摇杆/任务栏同样取自 `MaterialTheme` → 参考稿为深色玻璃/金属面
6. **选中态**：当前 `buttonChrome` 用 `tertiary` 2dp 实线；参考稿为强调色虚线框 + 白底蓝边手柄
7. **页点/工具栏**：P5 已深色，基本达标（页点间距/内边距与参考稿略有差异，可选微调）

### 1.3 仓库/设备状态（新会话必读）

- 当前分支：`feat/0.30.0-clipboard`
- **工作树含 0.31.0 + P0–P5.6 未提交改动**（0.31.0/P0–P5 在 P5.5 动工前已存在；本轮 C1–C4
  改动叠加在同一工作树，未做提交拆分）。**不要直接 `git add -A` 提交。**
  建议按 0.31.0 → P0–P5 → P5.5/P5.6 拆 hunk（或至少拆 0.31.0 与 UI 改版两笔）。
- 测试机：Xiaomi Pad 5 Pro（Android 11 / API 30，360dpi，横屏 2560×1600）
- 设备数据备份：`tools/canvas_p55_backup/`（settings.json + clipboard-history.json + 整个
  `files/` tar；本轮 androidTest 前后逐字节 diff 一致）
- 当前 `settings.json` 为 v4 旧单页格式（`touchpad/widgets`，读入时自动升级单页）；不要手工改字段
- 关键坐标：≡(81,123)、方案 chip(2134,123)、编辑布局(2412,123)、页点/工具栏随布局数据漂移

---

## 2. 目标效果（按参考稿拆解）

### 2.1 整屏沉浸

- 工作台页根背景 = `CanvasBg #17181C`（恒定，不随主题）
- 顶栏透明（无底、无分隔线），叠在深色画布上
- 状态栏背景 = `CanvasBg`，图标/时间白色；导航栏同色、手势条白色
- 离开工作台（切页/断线/停止监听）→ 恢复原来的浅色页面底、白色顶栏、深色系统栏图标

### 2.2 顶栏（工作台态）

| 元素 | 目标 |
| --- | --- |
| ≡ | 白色/`CanvasText` 86% 图标，40dp 圆形点击区不变 |
| 标题「触摸板」 | `CanvasText` 86%，17sp SemiBold |
| 状态角标 | 沿用 `MiBadge`（绿 tint 在深底仍可读；参考稿用 ok-tint） |
| 方案 chip | 深色玻璃：白 10% 底、`CanvasText` 86% 文字、chevron `CanvasTextDim` |
| 编辑布局 | 参考稿为**实心蓝**按钮（白字）；P5 现为 Outline。见 §11-D2 |
| 编辑态提示 | 「正在编辑「x」」保留，颜色改 `Accent`（参考稿 `.editing-hint`） |

### 2.3 画布与编辑网格

- 画布空白区：`CanvasBg`；触摸板/组件保持原几何与层级
- 编辑网格：沿用 `WorkspaceScreen` 现有 10×10 `drawBehind`，颜色建议
  `Color.White.copy(alpha = 0.05f)`（参考稿 = 8% 线 × 55% 透明度 ≈ 4.4%）
- 触摸板手势提示文字：已是白 45%，不改
- 页点 pill：P5 已是 `CanvasBg 78% + 白 8% 描边`，可选把点间距/内边距对齐参考稿
  （当前 22dp 命中区 + 2dp gap；参考稿 6/8dp 点 + 9 gap + 8×14 padding）

### 2.4 组件面（是否改造见 §11-D1）

| 组件 | 现状 | 参考稿目标 |
| --- | --- | --- |
| Action 按钮 | `primary` 实心蓝 / `surfaceVariant` 灰 | 深色玻璃渐变 `white 7.5%→3.5%` + 白 9% 1dp 描边 + `CanvasText` 文字 + Accent 图标 |
| 旋钮 | 实心 primary/ surfaceVariant 圆 | 刻度环白 22% + 金属盘 `#33353B→#1E1F23` + Accent 指针 + 中心白点 |
| 滚轮 | primary/surfaceVariant 圆角条 | 圆柱光照 `#2D2F35→#202226→#26282D` + 白刻度（中心读数线 Accent）+ 白 10% 边 |
| 摇杆 | surfaceVariant 半透明盘 | 深色玻璃盘（白 6% + 白 10% 边）+ `CanvasTextDim` 箭头 + Accent 活动态 |
| 任务栏 | surfaceVariant 50% 半透明 | `rgba(20,21,25,.72)` 玻璃 dock + 白 8% 边 + 阴影；固定项虚线白 30%；前台条/badge Accent |
| 触摸板 | 黑拟物面（0.20.1 定值） | **不改** |
| 文本组件 | 复用 Action 按钮 | 随 Action 面改造 |

### 2.5 选中/编辑态

- 选中框：**已按 P5.7 落地参考稿 1.6dp Accent 虚线外框**（Action inset 7dp / 手势组件与
  任务栏 3dp / 滚轮 6dp；Action/Wheel 边缘保留 Accent 1dp）
- 缩放手柄：白色圆底 + 2.5dp Accent 边 + 阴影，圆点 16dp 中心外落 3dp
- 属性面板：保持 P4 的浅色 22dp Dialog（参考稿也是浅色玻璃面板），不改

### 2.6 页点 / 工具栏

- P5 已完成深色；结构、testTag、回调不变
- **P5.7 已按用户 2026-11-25 决策改参考稿浮动胶囊**：底部居中玻璃胶囊（57dp 槽位保持
  画布几何不变）；页点从底部居中移到右下（end 16 / bottom 14）

---

## 3. 范围与边界

### 做

- 工作台页深色根背景、透明顶栏、系统栏图标/底色
- `MiCanvasColors` 局部主题 + 组件面深色化（若 D1 批准）
- 选中框/手柄深色适配
- 编辑网格可见性、文字对比度
- 截图/测试/文档/坐标同步

### 不做

- ❌ 不改布局几何、方案 JSON / settings v4、页数/组件上限、协议 / PC 端
- ❌ 不改触摸板拟物面（0.20.1 定值）与手势语义（含触摸板页禁抽屉手势）
- ❌ 不把属性面板改成参考稿的右侧常驻面板（P4 已定居中 Dialog）
- ~~不把编辑工具栏改浮动胶囊~~（P5.7 已按用户决策改为浮动胶囊，槽位高度不变）
- ❌ 不引入真实模糊库（API 30 无 `Modifier.blur`；用 alpha + 边框 + 阴影降级）
- ❌ 不改其他页面浅色主题；不改抽屉浅色面板
- ❌ 不做 Android 15 edge-to-edge 全局适配（见 §9 风险）

---

## 4. 设计令牌与主题架构

### 4.1 新增 `MiTokens`（`core/designsystem/MiTokens.kt`）

```kotlin
// 工作台画布（恒定深色；参考 tokens.css --canvas-*）
val CanvasBg = Color(0xFF17181C)          // 已有
val CanvasCard = Color(0xFF212226)        // 已有（触摸板机身）
val CanvasCardHi = Color(0xFF2A2C31)      // 旋钮金属盘亮端 / 摇杆 hub
val CanvasLine = Color(0x14FFFFFF)        // 白 8%：网格/卡片描边
val CanvasText = Color(0xDBFFFFFF)        // 白 86%：主文字/图标
val CanvasTextDim = Color(0x73FFFFFF)     // 白 45%：辅助文字/刻度
val CanvasGlass = Color(0xC71C1D22)        // 78%：工具栏/页点/任务栏
val CanvasGlassStrong = Color(0xB8141519) // 72%：任务栏 dock
```

另建 `MiDimens` 可选值：`CanvasRadius = 18.dp`（dock/触摸板）、`CanvasBorder = 1.dp`。

### 4.2 `MiCanvasColors` + 局部 Provider（推荐，避免污染浅色主题）

新建 `core/designsystem/MiCanvasTheme.kt`：

```kotlin
@Immutable
data class MiCanvasColors(
    val bg: Color = MiTokens.CanvasBg,
    val card: Color = MiTokens.CanvasCard,
    val cardHi: Color = MiTokens.CanvasCardHi,
    val line: Color = MiTokens.CanvasLine,
    val text: Color = MiTokens.CanvasText,
    val textDim: Color = MiTokens.CanvasTextDim,
    val glass: Color = MiTokens.CanvasGlass,
    val glassStrong: Color = MiTokens.CanvasGlassStrong,
    val accent: Color = MiTokens.Accent,
)

val LocalCanvasColors = staticCompositionLocalOf { MiCanvasColors() }

@Composable
fun MiCanvasTheme(content: @Composable () -> Unit) {
    CompositionLocalProvider(LocalCanvasColors provides MiCanvasColors(), content = content)
}
```

原则：
- **不改 `MaterialTheme` 的 colorScheme**（其他页面/弹层仍是浅色）
- `WorkspaceScreen` 根节点包 `MiCanvasTheme`；所有画布组件从 `LocalCanvasColors` 取色
- 组件在画布之外（picker 预览、属性面板）同样在 provider 作用域内 → 预览会变成深色小卡，
  这是可接受的缩略图语义；若不希望，参考 §11-D5

### 4.3 组件取色改造原则

- 不再从 `MaterialTheme.colorScheme.primary/surfaceVariant/onSurfaceVariant` 取画布组件色
- 保留 `MaterialTheme` 仅用于字体/形状（`typography`/`shapes`）
- ABXY 面键颜色、任务栏 PNG 图标、自定义位图图标保持原样

---

## 5. 逐文件实施清单

### 5.1 `app/MainActivity.kt` — 沉浸外壳与系统栏

1. 计算 `workspaceActive`：
   ```kotlin
   val workspaceActive = effectivePage == "touchpad" && channel != null
   ```
   （必须在 `effectivePage` 计算之后；断线时 effectivePage 已回落 connection）
2. 在 `ModalNavigationDrawer` 外再包一层根 `Box`：
   ```kotlin
   Box(Modifier.fillMaxSize().background(
       if (workspaceActive) MiTokens.CanvasBg else MaterialTheme.colorScheme.background
   )) {
       ModalNavigationDrawer(...) { Column(Modifier.fillMaxSize()) {
           MiTopBar(..., transparent = workspaceActive, ...)
           Box(Modifier.weight(1f).fillMaxWidth().background(
               if (workspaceActive) Color.Transparent else MaterialTheme.colorScheme.background
           )) { ... }
       } }
   }
   ```
3. `MiTopBar` 调用加 `transparent = workspaceActive`；actions 分支：
   - `workspaceActive`（该分支必为 true）时方案 chip 使用 `MiChip(tone = Dark)`，
     chevron tint = `MiTokens.CanvasTextDim`
   - 「编辑布局」建议 `MiButton(kind = Primary)`（实心蓝；见 §11-D2；如坚持 P5 则 Outline）
   - 编辑态提示 `Text(color = MiTokens.Accent)`
4. 系统栏（API 30）：
   ```kotlin
   // 在 setContent 内、workspaceActive + drawerState.isOpen 变化时应用
   val drawerOpen by drawerState.isOpen  // 或 drawerState.currentValue != Closed
   LaunchedEffect(workspaceActive, drawerOpen) {
       applyWorkspaceSystemBars(workspaceActive, drawerOpen)
   }
   DisposableEffect(Unit) { onDispose { restoreSystemBars() } }
   ```
   实现在 Activity 私有方法中（保留首次进入前的原值）：
   ```kotlin
   private var sysBarOriginal: Triple<Int, Int, Boolean>? = null // status, nav, lightStatus
   private fun applyWorkspaceSystemBars(workspace: Boolean, drawerOpen: Boolean) {
       val w = window
       val c = WindowCompat.getInsetsController(w, w.decorView)
       val orig = sysBarOriginal ?: run {
           Triple(w.statusBarColor, w.navigationBarColor, c.isAppearanceLightStatusBars)
               .also { sysBarOriginal = it }
       }
       if (!workspace) {
           w.statusBarColor = orig.first; w.navigationBarColor = orig.second
           c.isAppearanceLightStatusBars = orig.third
           c.isAppearanceLightNavigationBars = orig.third
           return
       }
       if (drawerOpen) {
           // ★抽屉是浅色面板且盖住状态栏：必须切回「白底 + 深色图标」，
           //   否则白图标落在白色抽屉上不可见（P1 抽屉截图已证明面板会盖住状态栏）
           w.statusBarColor = Color.WHITE
           w.navigationBarColor = Color.WHITE
           c.isAppearanceLightStatusBars = true
           c.isAppearanceLightNavigationBars = true
       } else {
           w.statusBarColor = MiTokens.CanvasBg.toArgb()
           w.navigationBarColor = MiTokens.CanvasBg.toArgb()
           c.isAppearanceLightStatusBars = false
           c.isAppearanceLightNavigationBars = false
       }
   }
   ```
   - `WindowCompat.getInsetsController` 来自 `androidx.core.view`；若未显式依赖，activity-compose
     已带 core，可编译；否则在 app 的 `build.gradle.kts` 加 `androidx.core:core-ktx`。
   - `window.statusBarColor` 在 API 35 deprecated（见 §9）。
   - 抽屉开合是瞬时状态：开关动画期间颜色会切换一次，可接受；不要在动画中逐帧改。
5. 其他页面 / 抽屉 / 弹层逻辑不动。

### 5.2 `core/designsystem/components/MiTopBar.kt` — 透明变体

```kotlin
@Composable
fun MiTopBar(
    title: String,
    onOpenDrawer: () -> Unit,
    modifier: Modifier = Modifier,
    badge: (@Composable () -> Unit)? = null,
    actions: @Composable RowScope.() -> Unit = {},
    transparent: Boolean = false,
) {
    val contentColor = if (transparent) MiTokens.CanvasText
                       else MaterialTheme.colorScheme.onSurface
    Column(
        modifier = modifier.fillMaxWidth().then(
            if (transparent) Modifier
            else Modifier.background(MaterialTheme.colorScheme.surface.copy(alpha = 0.96f))
        ),
    ) {
        Row(...) {
            MiIcon(..., tint = contentColor)         // 当前未显式 tint（LocalContentColor 默认黑）
            Text(title, color = contentColor, ...)
            ...
        }
        if (!transparent) HorizontalDivider(...)
    }
}
```
注意：**当前 ≡ 图标没有显式 tint**，依赖 `LocalContentColor`；透明深底下会仍是黑色，必须传
`tint = contentColor`。

### 5.3 `core/designsystem/components/MiChip.kt` — 深色 tone

```kotlin
enum class MiChipTone { Light, Dark }

@Composable
fun MiChip(..., tone: MiChipTone = MiChipTone.Light) {
    val bg = if (selected) {
        if (tone == Dark) MiTokens.Accent.copy(alpha = 0.22f)
        else MaterialTheme.colorScheme.primaryContainer
    } else {
        if (tone == Dark) Color.White.copy(alpha = 0.10f)
        else MaterialTheme.colorScheme.surfaceVariant
    }
    val fg = if (selected) (if (tone == Dark) MiTokens.Accent else primary)
             else (if (tone == Dark) MiTokens.CanvasText else onSurfaceVariant)
    ...
}
```
调用点（MainActivity）只改工作台分支；剪贴板筛选等浅色调用零变化。

### 5.4 `feature/workspace/WorkspaceScreen.kt` — 画布根背景/编辑器网格

- 根 `Column(Modifier.fillMaxSize())` 外包 `MiCanvasTheme { ... }`，并加
  `Modifier.fillMaxSize().background(LocalCanvasColors.current.bg)`（便于单独预览/测试）。
- 编辑网格（现有 `drawBehind`）颜色：
  ```kotlin
  val line = Color.White.copy(alpha = 0.05f) // 原 0.08
  ```
- 页点/工具栏 P5 已完成，不改结构。
- 触摸板/hint 不改。

### 5.5 `WorkspaceButton.kt` — Action 按钮深色玻璃

当前：
```kotlin
buttonFaceColors(filled) = primary to onPrimary / surfaceVariant to onSurfaceVariant
buttonChrome = clip + background(bg) + border(2dp, tertiary if selected)
```
目标：
- `buttonFaceColors` 改为读 `LocalCanvasColors`：
  - filled：文字 `CanvasText`；背景不再用纯色（由 chrome 画渐变）
  - 禁用：文字 `CanvasTextDim`
- `buttonChrome`：
  ```kotlin
  val canvas = LocalCanvasColors.current
  val bgBrush = if (filled) Brush.verticalGradient(
      listOf(Color.White.copy(alpha = 0.075f), Color.White.copy(alpha = 0.035f))
  ) else SolidColor(Color.White.copy(alpha = 0.03f))
  this.clip(shapeDef)
      .background(bgBrush, shapeDef)
      .border(1.dp, Color.White.copy(alpha = 0.09f), shapeDef)
      .then(if (selected) Modifier.dashedBorder(canvas.accent, 1.6.dp, shapeDef) else Modifier)
  ```
- `labelColor`：`CanvasText`；ABXY 面键色保留；图标 Accent（内置矢量），自定义位图原样
- 禁用/灰显：整体 alpha 0.5 + `CanvasTextDim`（当前 `filled=false` 的浅灰面在深底会过亮）
- 选中虚线：新建 `Modifier.dashedBorder(color, width, shape)`（`drawBehind` + `PathEffect.dashPathEffect`），
  若实现成本高，先用 2dp Accent 实线（见 §11-D6）
- **注意** `buttonFaceColors`/`buttonChrome` 与 `WidgetPreview`/picker 预览共用：改后预览变深色小卡；
  若不可接受，加 `canvas: Boolean = true` 参数或给 picker 外层包浅色 provider

### 5.6 `KnobWidget.kt`

当前 `drawKnobFace` 入参 `bodyColor`/`pointerColor` 来自 `primary/surfaceVariant`。目标：
- 刻度环：`CanvasTextDim`（或白 22%）
- 盘面：`Brush.linearGradient(#33353B → #1E1F23)`（`drawCircle(brush = ...)`）
- 指针：`Accent`；中心点白 90%
- 活动态：指针/中心点加强，盘面不改成整块蓝
- 选中：复用 ResizeHandle + Accent 描边（虚线可选）
- 无马达/无 caps 的灰显：alpha 0.5 + `CanvasTextDim`

### 5.7 `WheelWidget.kt`

当前 `bodyColor` 同上。目标：
- 机身：按朝向 `linearGradient(#2D2F35 → #202226 → #26282D)`（竖滚轮横向渐变，横滚轮纵向）
- 边框 1dp 白 10%，内高光/内阴影（drawRoundRect 两条内线）
- 刻度：白，透明度随离中心距离衰减；中心读数线 **Accent 2.4dp**
- 选中：Accent 描边 + 手柄
- 配置/手势/读数逻辑不变；0.13.1 读数线语义保留（只换色）

### 5.8 `JoystickWidget.kt`

当前 palette 从 `scheme.surfaceVariant/onSurfaceVariant` 取。目标：
- disc：`CanvasCard` alpha 0.55（活动）/0.28（空闲）+ 白 10% 1dp 边
- 箭头：`CanvasTextDim`（活动 85%）+ 活动方向 `Accent`
- hub：`CanvasCardHi` 90% + 白 10% 边；hub dot `Accent`/`CanvasTextDim`
- 选中：Accent 描边
- 摇杆轴/按键输出、死区、按住逻辑零改动

### 5.9 `TaskbarWidget.kt`

当前 dock：
```kotlin
.background(MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f))
```
目标：
- dock：`CanvasGlassStrong` + 1dp `CanvasLine` + 18dp 圆角 + 轻阴影
- 格子：保持尺寸/网格/横滚逻辑
- 固定未运行项：虚线白 30% 边（当前可能已有虚线，确认并换色）
- 非前台图标：alpha 0.78
- 前台指示条 / 堆叠 badge：`Accent`
- 窗口列表 AlertDialog / 二次确认：保持 P4 浅色弹层（不改成深色）

### 5.10 选中/缩放手柄

- `ResizeHandle.kt`：白底圆点 + 2.5dp Accent 边 + 阴影（当前 tertiary 底 + surface 边）
- `buttonChrome` 选中描边改 Accent（虚线可选）
- 触摸板编辑覆盖层（`TouchpadEditOverlay`）选中描边如仍是浅色/tertiary，改 Accent

### 5.11 `PageIndicator.kt` / `EditToolbar.kt`

- P5 已完成深色玻璃；本文仅可选微调：
  - 页点 pill：参考稿 padding 8×14、点 gap 9；当前 6×3 + 2dp gap + 22dp 命中区。
    **建议保留 22dp 命中区**，只把视觉点 gap 调到 4–6dp（不影响 testTag/行为）
  - 工具栏：保持全宽深色条（见 §3 不做）
- 不改 `PAGE_*_TAG`、按钮文案、回调

### 5.12 预览/弹层影响

- `WidgetPreview`/`AddWidgetPicker` 预览卡会随组件面变深色；弹层本身仍是浅色 `MiCard`。
  在深色画布编辑态打开 picker 时，深色缩略卡 + 浅色弹层是可接受的 MIUI 图库语义。
- `WidgetPropertySheet`/SoundPickPane/VibePickPane 保持 P4 浅色（不读 CanvasColors）。
- `TextInputSheet` 保持 P4 底部弹层浅色（深色画布上弹层浅色 = MIUI 对比层级）。

---

## 6. 系统栏专项（易翻车）

### 6.1 方案选择

- **推荐（本次）**：API 30 `window.statusBarColor` + `WindowInsetsControllerCompat` 图标反色；
  不改 `enableEdgeToEdge`、不改全局 insets。测试机 API 30 可完整验证。
- 可选（后续独立项）：全局 `enableEdgeToEdge()` + 所有页面 insets padding + 状态栏透明；
  工作量大、影响所有屏幕，不在本文范围。

### 6.2 必须覆盖的状态

| 场景 | 期望 |
| --- | --- |
| 进入工作台（已连接） | 状态栏/导航栏 CanvasBg，白图标；顶栏透明 |
| 工作台切到设置/连接/其他页 | 恢复原状态栏颜色 + 深色图标；顶栏白色 |
| 工作台断线/停止监听 | `effectivePage` 回落 connection → 同上恢复 |
| 工作台旋转（方案朝向） | Activity 不重建（configChanges），效果保持；页点位置重算 |
| 抽屉打开 | **白底 + 深色图标**（浅色抽屉盖住状态栏，白图标会消失） |
| 抽屉关闭 | 回到深色底 + 白图标 |
| 属性面板/TextInputSheet 打开 | 保持深色底 + 白图标（居中/底部弹层不遮状态栏） |
| 系统深浅色切换 | 本方案不接深色主题（P6）；仅按 workspace 切换 |
| 应用退后台/回前台 | 效果保持；Activity 重建时重新 apply |
| Android 15（target 35 强制 edge-to-edge） | `statusBarColor` 无效；需另做 insets 适配（见 §9） |

### 6.3 抽屉白底冲突（务必真机验）

P1 抽屉截图已证实：M3 `ModalDrawerSheet` 背景延伸到状态栏下方。若工作台用白图标，
抽屉打开瞬间左侧白面板上的状态栏图标会“消失”。按 §5.1 的 `drawerOpen` 分支切回白底/深图标；
关闭时恢复。若 MIUI 上状态栏颜色切换有 1 帧闪烁，可接受；不要在两个 effect 里竞争。

---

## 7. 分阶段计划

> 建议作为 **0.32.0 的 P5.5（外壳）/ P5.6（组件面）** 在 P7 前完成；若用户决定独立版本，
> 则 versionName 0.33.0。每阶段独立提交（若工作树已整理干净）。

### C0 决策与基线（已完成）

- 确认 §11 的 D1–D7（尤其 D1 组件面是否改造、D2 编辑按钮形态）
- `git status` 确认工作树；先解决 0.31.0/P0–P5 提交拆分
- 基线：`assembleDebug` + JVM 545 + workspace 122（可选）
- 备份测试机 `settings.json` + `clipboard-history.json` + `files/clipboard/`
- DoD：决策记录进本文 §11；基线全绿

### C1 沉浸外壳（已完成）

- MiTokens/MiCanvasTheme/MiTopBar transparent/MiChip Dark
- MainActivity 根背景、transparent top bar、actions 深色、系统栏 effect（含抽屉分支）
- WorkspaceScreen 包 MiCanvasTheme + 背景 + 网格 alpha
- DoD：工作台整屏深色；顶栏白字；状态栏白图标；切页/断线恢复；抽屉打开图标可见；
  其他页面零变化；截图归档

### C2 编辑态/选中态（已完成）

- 网格可见、选中 Accent 描边、ResizeHandle 白底蓝边
- 编辑工具栏/页点 P5 配色复核
- DoD：编辑/保存/取消、页点、拖拽/缩放手感零变更；workspace 122 全绿

### C3 组件面（已完成，D1 已批准）

- Action/Knob/Wheel/Joystick/Taskbar 深色玻璃/金属面
- picker 预览影响复核
- DoD：7 类组件截图对照；触发/轴/任务栏行为零变更；workspace 122 全绿

### C4 回归收尾（已完成）

- JVM + workspace 122 + app 40 + clipboard 14
- E2E：深色沉浸/抽屉/切页恢复/旋转/多页/编辑保存/触摸板手势
- 截图归档 `docs/ui-redesign-shots/`；更新 `任务继承.md`/`docs/workspace-acceptance.md`
- DoD：§8 全部勾选

总估时：**3.5–4 天**（不含提交拆分）。

---

## 8. 验收标准

### 8.1 视觉

- [x] 工作台运行态：整屏 CanvasBg；顶栏透明无分隔线；≡/标题白 86%；方案 chip 深色玻璃；
      编辑按钮实心蓝（或确认保留 Outline）；状态栏/导航栏深色 + 白图标
- [x] 工作台编辑态：网格可见（白 4–8%）；选中 Accent 描边 + 白底蓝边手柄；深色工具栏/页点
- [x] 组件面（若 C3）：Action 深玻璃、旋钮金属盘、滚轮圆柱光照+Accent 读数线、
      摇杆深玻璃、任务栏深色 dock；触摸板黑拟物面不变
- [x] 参考稿逐屏对照：WorkspaceRun/WorkspaceEdit + ComponentGallery 7 类
- [x] 截图归档 `docs/ui-redesign-shots/`（建议命名 `p5.5-*` / `canvas-*`）

### 8.2 行为/测试

- [x] 工作台编辑/保存/取消/删除/属性/添加组件零变更
- [x] 页点点击切页、空白区横滑翻页、末页钳制、触摸板区横滑不翻页零变更
- [x] 触摸板单指/双指/三指手势与禁抽屉手势零变更
- [x] 工作台切换/断线后浅色主题完整恢复
- [x] 抽屉打开状态栏图标可见
- [x] JVM 545；workspace 122/122；app 40/40；clipboard 14/14
- [x] 零协议 / 零 PC / 零 settings schema 变更

### 8.3 回归冒烟（真机）

- [x] 连接 → 触摸板 → 编辑 → 选中 → 属性/音效/震动/图标 → 保存
- [x] 多页：2 页切页/翻页/页点/编辑加页/删页
- [x] 组件触发：预置 HOTKEY / 自定义键 / 旋钮/滚轮/摇杆/任务栏（有 PC 时）
- [x] 文本组件点按 → TextInputSheet 输入 → PC 逐字
- [x] 切设置/剪贴板/音频 → 返回工作台，状态栏/顶栏正确切换

### 8.4 设备数据

- [x] androidTest 前备份 `settings.json` + `clipboard-history.json` + `files/clipboard/`
- [x] 测后恢复并核对历史条数/方案

---

## 9. 风险与坑

1. **抽屉白底 vs 白图标**（★最高）：见 §6.3；不处理会在抽屉打开时“丢图标”
2. **MIUI 导航栏颜色可能被系统忽略**：手势条颜色/对比以真机截图为准；必要时只保证状态栏
3. **API 35 / Android 15**：targetSdk 35 强制 edge-to-edge，`statusBarColor` deprecated/无效；
   本文只保证 API 30 测试机。若要在 Android 15 验证，需另做全局 insets 适配（不要混入本阶段）
4. **组件面改造波及 picker 预览**：`buttonFaceColors/buttonChrome` 与 `WidgetPreview` 共用；
   改后预览卡变深色。若不接受，给预览传浅色 palette 或加 `canvas` 参数
5. **深底 + 黑触摸板边界弱**：用 1dp `CanvasLine` 描边/阴影区分，勿把触摸板改浅
6. **实心蓝按钮 → 深玻璃的可读性**：灰显态不要再用浅色 surfaceVariant（深底上过亮），
   用低 alpha 白面 + CanvasTextDim
7. **虚线选中框成本**：Compose `border` 不支持虚线；用 `drawBehind` + `PathEffect.dashPathEffect`；
   若圆角/胶囊路径复杂，先做 2dp Accent 实线（视觉差异可接受）
8. **截图坐标**：`Read` 显示会缩放 ×1.28；取色/坐标用 PNG 真实尺寸（经验 #50）
9. **androidTest 卸载清数据**：P1 已因漏备 `files/clipboard/` 丢 5 条图片历史；必须整包备份
10. **不要动 settings v4 / 方案几何**：本阶段是纯视觉；如误改 JSON 格式会造成用户方案重置
11. **状态栏 effect 竞争**：只在 `workspaceActive/drawerOpen` 变化时 apply，保留原值一次；
    不要在多个 LaunchedEffect 里各自读写
12. **uiautomator dump 在持续重组/动画时失败**：截图用 `adb exec-out screencap`（经验 #65）

---

## 9.1 实施中确认 / 修正（2026-11-25）

1. **抽屉白底冲突**：实测状态栏整条切白（左侧抽屉 + 右侧画布上方均白），深色图标可见；
   右侧画布上方的白条是 API 30 `statusBarColor` 全宽语义的必然结果，接受（方案 §6.3 预期）。
2. **MIUI 导航栏颜色被接受**：`navigationBarColor=CanvasBg` 生效，手势条白色可见。
3. **玻璃面预览可读性（本次真机发现并修复）**：Action 玻璃面是白色低 alpha 渐变，放在
   浅色 picker 弹层上会变成近白底 → 白字不可见。`buttonChrome` 增加 `CanvasBg` 基底层；
   任务栏预览同样加 CanvasBg 底。画布上基色与背景一致=视觉零变化。
4. **摇杆外圈对齐参考稿**：由粗环（7% 半径实心环）改为 1dp 白 10% 细边，hub 补 1dp 白 10%
   描边（`JoystickPalette` 新增 `hubEdge`）。
5. **截图显示缩放随图而异**：本轮 Read 显示为 1600×1000（Pad 2560×1600 ×0.625），坐标注入
   必须用 uiautomator dump bounds 或 PNG 实际尺寸换算；不要套用固定 1.28（#50 是另一工具
   展示宽度下的系数）。
6. **run-as 文件注入**：`adb push` 未加 `MSYS_NO_PATHCONV=1` 时目标 `/data/local/tmp/...`
   会被 Git Bash 改写，push 静默落空、`run-as cp` 报 `No such file`/`not directory`；
   正确姿势=`MSYS_NO_PATHCONV=1` + 本机参数用 `D:\...` 形式（#21 强化）。
7. **androidTest 本轮未卸载 App**：workspace 122 例跑完后 `settings.json` 与备份逐字节一致；
   但仍按流程整包备份（不可依赖）。

---

## 10. 新会话启动清单

1. 读 `任务继承.md`（最新状态/经验 #66/未提交工作树提醒）
2. 读本文 §3/§5/§7/§8；读 `docs/ui-miui-plan.md` §6.9
3. 打开参考稿：`cd design/ui-mockup && npm run dev` → http://127.0.0.1:5180
   （WorkspaceRun / WorkspaceEdit / ComponentGallery）
4. `git log --oneline -3 && git status`；先处理 0.31.0 + P0–P5 的提交拆分（不要 `add -A`）
5. 基线：`cd android && export JAVA_HOME="C:/Program Files/Android/Android Studio/jbr"`
   `./gradlew assembleDebug && ./gradlew test --rerun`（JVM 545）
6. 备份测试机数据（settings + clipboard-history + clipboard/）
7. 决策已记录于 §11（2026-11-25）；本方案已实施完毕——后续改动画布视觉时按 §8 复验并同步附录
8. 完成后更新 `任务继承.md`、`docs/workspace-acceptance.md` 附录、截图目录

---

## 11. 决策记录（2026-11-25 已确认）

| ID | 问题 | 结论 | 实施备注 |
| --- | --- | --- | --- |
| D1 | 是否改造画布组件本体（Action/旋钮/滚轮/摇杆/任务栏）为深色玻璃？ | **是**（用户确认） | 仅视觉，触发/手势/data 零改动；picker 预览同步变深色（见 D5） |
| D2 | 工作台顶栏「编辑布局」用实心蓝还是保留 P5 Outline？ | **实心蓝**（用户确认） | `MiButtonKind.Primary`；亮底不出现该按钮 |
| D3 | 系统栏方案：API 30 直接改色 vs 全局 edge-to-edge？ | **API 30 直接改色**（用户确认） | 抽屉打开切白底深图标；Android 15 edge-to-edge 另立单项 |
| D4 | 编辑工具栏保持全宽条 vs 参考稿浮动胶囊？ | **改浮动胶囊**（2026-11-25 用户重新决策） | 57dp 槽位保持画布几何；文案/回调/testTag 语义不变 |
| D5 | picker/属性面板预览是否跟随深色组件面？ | **跟随**（按推荐） | 深色缩略卡 + 浅色弹层；Action 需 CanvasBg 基底保证白字可读 |
| D6 | 选中框虚线 vs 实线？ | **虚线 1.6dp Accent 外框**（2026-11-25 用户重新决策） | Action inset 7dp / 手势组件与任务栏 3dp / 滚轮 6dp；手柄 16dp 外落 3dp |
| D7 | 版本归属：0.32.0 的 P5.5/P5.6 vs 独立 0.33.0？ | **归入 0.32.0**（按推荐） | versionCode/versionName 留给 P7 统一 bump |

---

## 附录 A：色值/令牌速查

| 令牌 | 值 | 用途 |
| --- | --- | --- |
| CanvasBg | `#17181C` | 工作台根背景/状态栏 |
| CanvasCard | `#212226` | 触摸板机身（定值） |
| CanvasCardHi | `#2A2C31` | 旋钮盘亮端/摇杆 hub |
| CanvasLine | `#14FFFFFF`（白 8%） | 网格/卡片描边 |
| CanvasText | `#DBFFFFFF`（白 86%） | 主文字/图标 |
| CanvasTextDim | `#73FFFFFF`（白 45%） | 辅助文字/刻度/未选点 |
| CanvasGlass | `#C71C1D22`（78%） | 页点/工具栏 |
| CanvasGlassStrong | `#B8141519`（72%） | 任务栏 dock |
| Accent | `#3482FF` | 选中/指针/读数线/前台条/badge |
| Ok | `#35C759` | 状态角标 |

参考稿对应：`tokens.css` 的 `--canvas-bg/--canvas-card/--canvas-card-hi/--canvas-line/
--canvas-text/--canvas-text-dim/--glass/--accent`。

---

## 附录 B：关键代码草图

### B.1 根背景 + 透明顶栏

```kotlin
val workspaceActive = effectivePage == "touchpad" && channel != null
Box(
    Modifier.fillMaxSize().background(
        if (workspaceActive) MiTokens.CanvasBg else MaterialTheme.colorScheme.background
    )
) {
    ModalNavigationDrawer(...) {
        Column(Modifier.fillMaxSize()) {
            MiTopBar(
                title = pageTitle(effectivePage),
                onOpenDrawer = { scope.launch { drawerState.open() } },
                transparent = workspaceActive,
                badge = { /* MiBadge 不变 */ },
                actions = { /* 深色 chip + Primary 编辑按钮 + 编辑态 Accent 文案 */ },
            )
            Box(
                Modifier.weight(1f).fillMaxWidth().background(
                    if (workspaceActive) Color.Transparent else MaterialTheme.colorScheme.background
                )
            ) { /* 页面 when */ }
        }
    }
}
```

### B.2 深色 chip / 编辑按钮

```kotlin
MiChip(
    text = "${scheme.name} · ${if (scheme.orientation == LANDSCAPE) "横屏" else "竖屏"}",
    selected = false,
    onClick = { schemeSheetVisible = true },
    tone = MiChipTone.Dark,
    trailing = {
        MiIcon(MiIcons.ChevronDown, null, Modifier.size(16.dp), tint = MiTokens.CanvasTextDim)
    },
)
MiButton(text = "编辑布局", onClick = { startEdit() }, kind = MiButtonKind.Primary)
```

### B.3 组件面（Action）

```kotlin
val canvas = LocalCanvasColors.current
val bg = if (filled) Brush.verticalGradient(
    listOf(Color.White.copy(alpha = 0.075f), Color.White.copy(alpha = 0.035f))
) else SolidColor(Color.White.copy(alpha = 0.03f))
Modifier
    .clip(shapeDef)
    .background(bg, shapeDef)
    .border(1.dp, Color.White.copy(alpha = 0.09f), shapeDef)
    .then(if (selected) Modifier.border(2.dp, canvas.accent, shapeDef) else Modifier)
```

### B.4 系统栏（API 30）

```kotlin
val controller = WindowCompat.getInsetsController(window, window.decorView)
window.statusBarColor = MiTokens.CanvasBg.toArgb()
window.navigationBarColor = MiTokens.CanvasBg.toArgb()
controller.isAppearanceLightStatusBars = false
controller.isAppearanceLightNavigationBars = false
// 抽屉打开：白底 + true（见 §6.3）
```

### B.5 虚线选中框（可选）

```kotlin
fun Modifier.dashedBorder(color: Color, width: Dp, shape: Shape): Modifier = drawBehind {
    val stroke = width.toPx()
    val path = Path().apply {
        addRoundRect(RoundRect(0f, 0f, size.width, size.height, CornerRadius(999f, 999f)))
    }
    drawPath(
        path = path,
        color = color,
        style = Stroke(
            width = stroke,
            pathEffect = PathEffect.dashPathEffect(floatArrayOf(12f, 8f)),
        ),
    )
}
```
（胶囊用 `CornerRadius(size.height/2)`；方角用 `10.dp` 对应圆角。）

---

## 附录 C：文件地图

| 文件 | 角色 |
| --- | --- |
| `android/core/designsystem/MiTokens.kt` | 新增 Canvas* 令牌 |
| `android/core/designsystem/MiCanvasTheme.kt`（新） | LocalCanvasColors/Provider |
| `android/core/designsystem/components/MiTopBar.kt` | transparent 变体 |
| `android/core/designsystem/components/MiChip.kt` | Dark tone |
| `android/app/src/main/kotlin/com/simpletouch/app/MainActivity.kt` | 根背景/顶栏/actions/系统栏 |
| `android/feature/workspace/.../WorkspaceScreen.kt` | CanvasTheme/背景/网格 alpha |
| `.../WorkspaceButton.kt` | Action 深玻璃面/选中描边 |
| `.../KnobWidget.kt` | 金属盘/指针 |
| `.../WheelWidget.kt` | 圆柱光照/读数线 |
| `.../JoystickWidget.kt` | 深玻璃盘/箭头 |
| `.../TaskbarWidget.kt` | 深色 dock |
| `.../ResizeHandle.kt` | 白底蓝边手柄 |
| `.../PageIndicator.kt` / `EditToolbar.kt` | P5 现状，可微调 |
| `docs/ui-redesign-shots/` | 截图归档 |

---

> 本文只定义方案，不改代码。新会话按 §11 先确认 D1/D2/D3，再按 §7 C1 动工；
> 任何“画布组件本体改造”都以用户确认 D1 为前提。