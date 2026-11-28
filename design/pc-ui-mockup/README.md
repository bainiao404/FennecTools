# SimpleTouch PC 端 MIUI 风格 UI 参考稿（Vue 3）

> 目的：在改 Qt Widgets 代码前，用可热更的 Vue 3 样板先评审 **PC 端**的视觉方案。
> 设计语言来自 Android 0.38 的 `core:designsystem` / [`design/ui-mockup`](../ui-mockup/)；
> 本稿只做桌面适配，不改变 PC 端的信息架构与功能语义。
>
> 当前 PC 实现：Qt/C++ 0.39.0，六页（连接 / 设置 / 文件 / 剪贴板 / 日志 / 后续功能）。
> 本稿额外提供「设计规范」页，方便逐项对照令牌与组件。
>
> **落地状态（2026-11-27）**：Qt Widgets 六页已完成视觉重构（1280×820 默认窗口、
> 44px 标题栏、224/76px 侧栏、SVG 图标、卡片/开关/滑杆/表格样式）；浅/深色主题与
> 文件拖放发送已落地。

## 运行

```bash
cd design/pc-ui-mockup
npm install      # 首次
npm run dev      # http://127.0.0.1:5181
npm run build    # 产物 dist/
```

## 结构

```
src/
├─ tokens.css          设计令牌（颜色/字阶/圆角/阴影/布局，唯一事实来源）
├─ icons.js            内联 SVG 图标目录（Android 图标集 + 桌面补充）
├─ App.vue             桌面外壳：窗口 + 标题栏 + 页面栏 + 页面切换
├─ components/
│  ├─ WindowTitleBar   自绘标题栏（品牌/连接状态/主题/窗口按钮）
│  ├─ SideNav          224px 页面栏（76px 图标态）+ 底部连接状态卡
│  ├─ PageHeader       页面标题/副标题/右侧操作槽
│  ├─ MiIcon / MiSwitch / MiSlider
└─ screens/
   ├─ ConnectionScreen  连接：状态主卡、目标设备、局域网、能力、配对提示
   ├─ SettingsScreen    设置：指针、音频、麦克风、局域网、配置文件、关于
   ├─ FilesScreen       文件：拖放发送、进度、共享文件夹、保存目录、历史
   ├─ ClipboardScreen   剪贴板：当前内容、同步开关、推送记录
   ├─ LogsScreen        日志：级别筛选/搜索、控制台、会话信息、诊断摘要
   ├─ RoadmapScreen     后续功能：GA 阻断、HID、诊断包、深色主题等
   └─ SpecScreen        设计规范：色彩、字阶、圆角、组件、布局、交互
```

## 设计映射

| Android（0.38） | PC 参考稿 | 说明 |
| --- | --- | --- |
| `MiTokens` 强调蓝 `#3482ff` | 同值 | 主操作、选中、链接统一使用 |
| `MiCard` 22dp 大圆角 | 20px 卡片 | 桌面留白略收敛 |
| `MiRow` 分组设置 | `.mi-row`（56px） | 组标题在卡片外，图标语义色 |
| `MiSwitch` / `MiSlider` | 同形组件 | 白圆蓝环拇指、蓝色实轨 |
| `MiChip` / `MiBadge` | `.mi-chip` / `.mi-tag` | 选中=tint 底 + accent 字 |
| 手机抽屉 / 顶栏 | 224px 侧栏 + 44px 标题栏 | 桌面信息架构，不照搬手机尺寸 |
| 工作台恒定深色 | 不在本稿范围 | PC 无画布；深色主题仅作令牌演示 |

## 尺寸基线

- 窗口：`min(1440px, 96vw) × min(900px, 94vh)`，圆角 16px。
- 标题栏 44px；页面栏 224px（≤1080px 折叠为 76px 图标态）。
- 内容区 `padding: 28px`，最大宽度 1120px；双列断点 1180px。
- 卡片圆角 20px，间距 18px；行高 56px。
- 阴影：卡片 `0 8px 24px rgba(17,19,24,.045)`；窗口大阴影仅用于展示台。

## 范围说明

- **纯静态参考稿**：除页面切换、浅/深色、开关/滑杆/筛选外，不连接真实 Agent。
- 图标与状态标签不套背景色：图标只用语义色，状态标签用语义色文字（由用户评审确认）。
- 文案与信息项取自 Qt 0.39 的六页；部分数据为演示值（设备名、RTT、吞吐、历史记录）。
- 深色主题已在 Qt 落地（标题栏切换，QSettings 记忆）；后续改动仍需同步令牌。
- 落地时应把令牌映射到 Qt QSS/调色板，而不是直接复制 CSS；组件语义与 AutomationId 保持现状。
- 相关文档：[`docs/ui-miui-plan.md`](../../docs/ui-miui-plan.md)、[`pc/README.md`](../../pc/README.md)。