# 0.9.0 全局抽屉导航验收（安卓独有，无协议变更）

> 日期：2026-11-18 ｜ 分支：`feature/ui-drawer` ｜ 测试机：Xiaomi Pad 5 Pro（M2105K81AC，Android 11）｜ PC Agent 0.8.0 在线

## 1. 改动范围

- **协议**：无任何变更（纯安卓 UI 改版；PC 端零改动）
- `android/app/MainActivity.kt`：新增全局壳——`ModalNavigationDrawer`（模态抽屉）+ `AppTopBar`（≡ 呼出按钮 / 页面标题 / 连接状态角标）+ `BackHandler`（子页返回→连接页）；删除 `RailButton`/`VerticalText`（随工作台竖条退役）；`StatusBadge` 自 TouchpadScreen 迁入顶栏（状态显示单一来源）
- `feature/touchpad/TouchpadScreen.kt`：签名瘦身为 `(channel, config, quickPanel)`；`StatusBadge`/`RailColumn` 及 `onExit`/`statusText`/`connected`/`listening`/`rail` 参数移除，触摸区占满左列
- `feature/keyboard/TextInjectScreen.kt`、`feature/files/FileTransferScreen.kt`：`onBack` 参数与页内「返回」按钮退役（导航全局收敛抽屉一处）
- `TouchpadScrollGestureTest.kt` 调用点同步；`versionName 0.9.0 / versionCode 8`
- **关键设计决策**：
  1. 抽屉形态=模态覆盖式（用户选定）；呼出按钮落点=全局顶栏（项目无 Scaffold，各页左上角均有内容，浮层按钮会重叠）
  2. **触摸板工作台页 `gesturesEnabled = false`**——M3 抽屉左缘滑出手势会劫持触摸板左边缘单指移动；其余页面保留边缘滑出
  3. 菜单项纯文字（NavigationDrawerItem 组合式 label，零 icons 依赖；material3 1.3.1 无 `enabled` 参数——未连接项手动降饱和 + 点击无操作 + 「连接后可用」角标）

## 2. 自动化验证数据（真机，全部通过）

| 项 | 结果 |
| ---- | ---- |
| `assembleDebug` | ✓ BUILD SUCCESSFUL |
| `:core:protocol:test --rerun` | ✓ 全绿（协议回归） |
| `:feature:touchpad:connectedAndroidTest` | ✓ 3/3（M2105K81AC，手势回归不受壳层影响） |
| 抽屉交互（竖屏+横屏） | ✓ ≡ 打开→标题/5 菜单项/选中态高亮/`v0.9.0` 版本号；点「设置」→页面切换+顶栏标题联动+抽屉自动关闭 |
| 系统返回 | ✓ 设置页返回→连接页（BackHandler）；抽屉打开时返回优先关抽屉（M3 内置） |
| 工作台手势（竖屏+横屏） | ✓ 触摸区滑动→PC 光标移动（如 960,540→2223,1172），抽屉零干扰；**近左缘起点（x=50）滑动照常**（gesturesEnabled=false 生效） |
| 重启 | ✓ force-stop→抽屉初始关闭、自动重连 PC |

## 3. 已知限制

1. **MIUI 全面屏手势优先于应用内边缘手势**：连接页左缘滑动呼出抽屉会被系统拦截为「返回」（应用退后台）。抽屉呼出以顶栏 ≡ 按钮为主；工作台页已禁用抽屉边缘手势，不受影响。
2. 未连接灰显（触摸板/文本/文件互传三项）自动化无法在 Agent 在线时复现，见 §4 人工复核。

## 4. 人工复核清单

- [ ] 未连接状态下抽屉三项灰显与「连接后可用」提示
- [ ] 真实手指操作手感（≡ 位置、遮罩、导航节奏、横竖屏切换）
- [ ] `auto_send` 自动化入口复跑（逻辑未动、抽屉初始关闭无遮罩，理论无影响）
- [ ] 文件互传历史多条时滚动与抽屉并存

## 5. 布局坐标速查（2560×1564 横屏，含电池白名单卡片时；布局会再移，自动化前先 screencap/dump 确认）

```
顶栏 ≡ 呼出抽屉: (72,123)（全页面通用）
抽屉项（打开后）: 连接(400,258) 触摸板(400,393) 文本(400,528) 文件互传(400,663) 设置(400,798)
连接页: 停止监听(1280,456) 触摸板(653,829) 文本(1907,829) 文件互传(1280,964) 设置(1280,1099)
工作台(横屏): 竖条已退役；触摸区中心≈(650,840)（左起≈x30）；快捷键首行 音量+(1459,443)
文本页: 草稿框(1280,460) 直注发送(207,811) 发送到PC剪贴板(573,811)
文件页: 选择文件并发送(1280,452)
```
