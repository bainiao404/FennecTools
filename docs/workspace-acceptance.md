# 0.10.0 自定义工作台验收（安卓独有，无协议变更）

> **0.15.4 附录（2026-11-20）**：**单按键独立音效音量**（用户需求：0.15.3 全局音量基础上组件级覆盖）——`ButtonWidget.soundVolume: Float?`（0..1，**null=跟随设置页全局音量**，仅 sound 非空有语义）；`SchemeOps.withWidgetSound` 扩展第三参（null=跟随全局、超界钳制 0..1）；SoundPickSheet 弹层新增「音量」滑杆（5% 步进，初始值=组件音量 ?? 全局值）+ **拖动即视为自定义、「跟随全局」TextButton 回退**（仅已自定义时显示）；试听传当前滑杆值即时验证手感；`onTriggerSound`/`onPreviewSound` 回调扩展第二参（组件音量，null=跟随全局）→ `SoundEffectPlayer.play(soundId, volumeOverride)` 声道参数覆盖（超界钳制）；settings.json v3 可加性（buttons 追加 `"soundVolume"` 非空才写、缺失/null/NaN 回 null）。验证：JVM SchemeOpsTest +1（音量回写/钳制/null=跟随全局）+ workspace androidTest **49/49**（+2：点按回调 Pair 化断言组件音量透传、弹层 SetProgress 调音量保存回写+重开弹层「跟随全局」按钮可见+回退保存=null）+ app androidTest **10/10**（+play override：0 静音仍调度/超界钳制后调度）。**踩坑：SoundPickSheet 首版漏传 `initialVolume`（EditToolbar 装配 SoundSheetRequest 只带 initial）→ 保存后重开弹层读不到已配音量、「跟随全局」按钮不出现——Request 数据类加字段后装配点必须同步补参（androidTest 抓出）**。听感复核遗留：组件音量与全局音量叠加语义（覆盖非相乘）是否符合直觉。versionCode 22 / versionName 0.15.4。

> **0.15.3 附录（2026-11-20）**：**音效音量设置项**（用户需求）——设置页「触发音效」开关下方新增「音效音量」滑杆（0–100%，5% 步进 roundToInt 防浮点向下取整偏差）；SettingsStore 加 `soundVolume`（v3 可加性，缺失/畸形回默认 1.0、钳制 0..1，`updateSoundVolume`+reset 归 1）；SoundEffectPlayer 加 `volume`（private set+`updateVolume` 钳制——**方法名避开 `var` 属性委托生成的 JVM `setVolume(F)` 签名 clash**）经 `pool.play(sampleId, volume, volume, …)` 声道参数生效，**触发与试听同源**；MainActivity `LaunchedEffect(soundVolume)` 同步 store→player。workspace 模块零改动。验证：app androidTest **9/9**（+updateVolume 钳制 1.5→1/-0.2→0/0.5 原值）+真机 E2E——设置页点按滑杆中点→UI「音效音量 50%」→settings.json `"soundVolume":0.5` 落盘→点按 95%/100% 步进精确（`(2400-13)/2534`→0.95、2520→1.0）。**踩坑：MIUI 右缘 ~20px 是系统返回手势区——拖滑杆起点 x=2540 触发返回退回连接页（经验 #31 右缘版）；改 Material3 Slider「点按轨道跳值」+ 落点距右缘 ≥40px 免手势冲突（拖动改点按更稳）**。听感复核遗留：音量档位感知度（50% 是否明显变轻）。versionCode 21 / versionName 0.15.3。

> **0.15.2 附录（2026-11-20）**：**旋钮/滚轮组件支持触发音效**（用户扩展需求；0.15.0 设计决策时排除手势路径，实际使用后用户要求放开）——触发域扩展 `sendKnobTriggers`/`sendWheelTriggers` 发送成功后回调 `onTriggerSound(widget.sound)`，**音效粒度=手势事件回调粒度**：慢速分段旋转每过一格回调一次=棘轮逐格一声（与触发节奏 1:1，SoundPool maxStreams=4 天然限流）、快速甩动单 move 大跳一次回调 triggers=N 格=合并一声（自适应防刷屏）——弹层文案明示；绑定无效/零格静默不播，摇杆（按住式无触发沿）/text 维持不播。入口域 `SOUND_WIDGET_KINDS` 常量（preset/custom/knob/wheel）统一 EditToolbar 装配与 `SchemeOps.withWidgetSound` 域（joystick/text 恒不生效）；storage 通用字段零改动。验证：JVM SchemeOpsTest 改域断言（knob/wheel 生效/joystick+text 不生效）+ workspace androidTest **47/47**（+4：旋钮逐格 6 声、单事件大跳合并 1 声、滚轮 3 格 3 声、选中旋钮出音效入口）+ app 8/8 回归；0.15.2 APK 真机启动正常。**踩坑：新用例首跑按「单事件一声」预期断言失败（10 段旋转=6 次回调）——onRotate/onWheel 本就按手势事件粒度回调（单事件大跳合并、分段逐格），「音效粒度」应跟随既有触发回调结构而非另行合并，快慢自适应正是期望手感**。听感人工复核遗留：逐格棘轮声节奏观感、快甩合并声自然度。versionCode 20 / versionName 0.15.2。

> **0.15.1 附录（2026-11-20）**：**触发音效无声热修**（用户报告：点按与试听均无实际音效，内置/自定义皆然）——两处叠加根因：①**内置音效从未 `pool.load()`**（0.15.0 实现 init 仅调 `refreshSounds()` 扫描自定义目录文件，BUILTINS 的 load 循环在落地时被精简丢失 → `play()` 在 `sampleIds[soundId]` 查无此键静默返回，内置全部无声——**「设计里有、落地时丢了」型接线错误，靠可断言测试才抓出**）；②**`USAGE_ASSISTANCE_SONIFICATION` 路由系统提示音音量流**（平板系统音量静音/极低时即使正确播放也听不见 → 改 `USAGE_MEDIA` 跟媒体音量流，日常 >0 且被音量键直接调节）。加固：`play()` 返回 Boolean（SoundPool streamId 非 0=调度成功，调用方零改动）+ `isLoaded()` 探针 + androidTest 新增「内置音效解码完成且播放调度成功」（awaitReady 轮询 OnLoadComplete 5s 超时抓漏 load 回归 + play 调度断言；导入用例同步加就绪/调度断言）——**8/8 全绿，4 款内置全部完成解码且调度成功**。versionCode 19 / versionName 0.15.1。听感复核：媒体音量 >0 时内置/自定义触发与试听均有声（待用户确认）。

> **0.15.0 附录（2026-11-20）**：**画布快捷键触发音效（可自定义）**（用户需求：快捷键触发加可自定义音效；三个设计决策经用户确认：**预置+自定义按钮都支持 / 内置音效+SAF 导入 / 设置页加总开关**）——音效标识挂**画布组件级** `ButtonWidget.sound: String?`（`builtin:<名>`/`file:<文件名>`，null=静音；仅 kind=preset/custom 点按按钮语义有效，旋钮/滚轮/摇杆手势触发不播）；播放器 `SoundEffectPlayer`（app 模块新类，SimpleTouchApp 托管进程级单例）：SoundPool(maxStreams=4, USAGE_ASSISTANCE_SONIFICATION 不抢音频焦点)+**启动全量预加载**（OnLoadComplete 才标记可播，触发路径零解码延迟），内置 4 款程序生成 wav（res/raw：叮/咔哒/嘟/泡泡，正弦+包络合成各 <25KB）+ 自定义导入 `filesDir/sounds/`（SAF OpenDocument `audio/*` → 复制落盘+文件名消毒+重名避让「名(2)」+ **2MB 上限**半成品清理；**列表刷新时对新文件补 load——支持 run-as 直拷的 E2E 注入路径**）；触发挂点 `sendClick` 发送成功尾部回调 `onTriggerSound(widget.sound)`（app 装配层先查总开关 `settingsStore.soundEnabled` 再 play——**开关只管触发路径，弹层试听/导入不受限**；灰显按钮 enabled=false 天然不响）；编辑态 EditToolbar 新增「音效」入口（选中 preset/custom 才显示，同 knob/wheel/joystick 模式）→ `SoundPickSheet`（居中 Dialog 模式同 KnobConfigSheet：内置/自定义分组+试听+选用+「无（静音）」+SAF 导入[成功自动选中新项/失败弹层内报错]+删除[正被选中自动回落防悬挂引用]）；设置页「触发音效」Switch 行（总开关，语义见上）。workspace 解耦沿用触摸板槽位注入模式：workspace 只回传音效标识（新参数全带默认值，既有调用点零改动），播放/试听/导入/删除回调由 app 层装配。settings.json 保持 v3 可加性（buttons 条目非空追加 `"sound"`、顶层 `"soundEnabled"` 缺失默认 true；`optString` 对 JSONObject.NULL 产物 "null" 字符串过滤）。**零协议/蓝牙/PC 改动**。验证：JVM +6（SchemeOpsTest withWidgetSound：preset/custom 生效/空白归 null/null 清除/手势与文本组件不生效/不存在 id 无操作）+ workspace androidTest **43/43**（+5：预置点按发送后回调音效标识、未配=回调 null、caps 缺失灰显不回调、编辑态选中出音效入口+弹层选用保存回写草稿[触摸板选中无入口断言]、选无静音清除）+ **app 模块 androidTest 首次落地**（SoundEffectPlayerTest 7/7：内置列表/静默兜底不崩/导入落盘进列表/重名避让/超 2MB 拒绝无半成品/删除退出列表+内置拒删/**目录直拷重启扫描**）+ 协议向量全绿；真机 E2E——settings.json 直写（E2E 方案 preset 按钮 `"sound":"builtin:ding"` + `soundEnabled:false`）→App 解析无警告→方案渲染（顶栏「E2E音效·横屏」+音量+按钮就位）→蓝牙会话→按压式点击按钮→**PC 日志 `HOTKEY presetId=1 → 音量+`（音效链路零影响）**→触摸板滑动回归→run-as 直拷 pop.wav 进 files/sounds/→重启加载无 SoundPool 异常→E2E 残留清理（settings.json 删除=出厂默认）。**踩坑：①app 模块 implementation 依赖不进 androidTest classpath——SoundItem 需显式 `androidTestImplementation(project(":feature:workspace"))`；②首目录未建：filesDir/sounds/ 不存在时 FileOutputStream 抛 FNFE 被 catch 吞成「导入失败」——importSound 前置 `dir.mkdirs()`；③file:// uri 无 ContentProvider 可查 DISPLAY_NAME——queryDisplayName 分 scheme 处理（file 取路径文件名）；④uiautomator 报的是 Text 子节点 bounds（文字 83×45px）非按钮整体——按钮真实位置按画布几何换算（**画布起点=顶栏下方 y≈202**，比例 y0.1 → 实际 y≈340 起，与 0.10.0「画布满高」直觉不同）；⑤instrumentation.runOnMainSync 返回 Unit 不能取 lambda 值——须外持变量/onMain 辅助函数**。**人工复核遗留：内置音效真实听感（音量/时长观感）、SAF 导入真机路径（MIUI picker 需人工）、总开关切换即时性、导入超长音频（>5s）SoundPool 内存占用观感**。versionCode 18 / versionName 0.15.0。

> **0.14.0 附录（2026-11-19）**：**画布方向摇杆组件**（用户需求：非手柄摇杆的定向触发组件，按摇杆方向触发自定义按键，类似 WASD 四方向/八方位，附圆形四箭头样图；三个设计决策经用户确认：**按住式语义 / 4 向绑定+斜向组合 / 中心可绑键**）——`ButtonKind` 第六种组件 `JOYSTICK`（refId=创建时 widget id，同旋钮可多个）；配置模型 `JoystickConfig(deadZonePercent 10..50 默认 25 / up/down/left/right/center 单键 HID usage 可空)`，**出厂默认预绑定 WASD**（上=W 0x1A/下=S 0x16/左=A 0x04/右=D 0x07、中心不绑）；键位目录 `JoystickKeys`（纯 Kotlin，**全集=PC WindowsInputInjector.HidToVk 镜像**：字母/数字/方向键/F1–F12/编辑键/修饰键，`labelOrInvalid` 失效降级）。**触发语义=按住式**：推住方向=绑定键 KEY(0x20) down、回中/松手=up（真 WASD 手感）——**零协议/蓝牙改动**（KEY down/up 全链路 0.x 起现成：`InputEvent.KeyPress` → RfcommChannel 按序队列 → AgentHost → `WindowsInputInjector.KeyPress` + `_vksDown` 去重）；**斜向自动展开相邻两键组合**（推左上=按住 W+A，先纵后横顺序稳定、同键去重），无效 usage 视为未绑定不丢组件。方位判定 `JoystickMath`（纯 JVM）：atan2 定 8 扇区（45°/格）+ **双滞回防振荡**（死区半径进入 25%/退回 25%×0.7；扇区边界切换需越过 3° 余量）；`JoystickHoldTracker`（纯 JVM）跨组件按住计数——多摇杆共享同键时只在 0↔1 跳变产出注入差分、**抬起先于按下**，防提前抬键竞态。运行态 `JoystickWidget`：`awaitEachGesture` 骨架同旋钮（down 即按 down 坐标判定方位、单 pointerId、逐 move 消费、**finally 含手势取消回中释放全部键**）；视觉=深色圆盘+外环+四向三角箭头（激活点亮、斜向点亮相邻两个）+中心圆钮（中心键按住点亮）+手指跟随点（钳制 0.72 半径、松手 140ms 回中），调色板组合作用域读取（drawBehind 非 Composable 上下文）。编辑态 picker 摇杆行 → `JoystickConfigSheet`（死区滑杆 5% 步进+上/下/左/右/中心五条单键绑定行+**同弹层内切分组 FilterChip 选键面板**——单键绑定与 knob/wheel 的 preset/custom 绑定不同源，`KeyPickList` 不复用）；形状 chips 隐藏；**KEY 为协议 v1 核心能力无 caps 门控**（`joystickEnabled` 只看绑定有效性，与旋钮/滚轮差异点）。settings.json 保持 v3（kind=joystick 追加 `joystick{deadZone,up,down,left,right,center}`，usage 存 int/0=未绑，无效 usage 置空、块缺失回 DEFAULT）。**PC 端小加固**：`WindowsInputInjector.ReleaseAllKeys()`（遍历 `_vksDown` 逐个注入 UP）+ AgentHost `session.Disconnected` 挂点——摇杆按住中断线/杀 App 防按键永久卡死。验证：JVM **84 用例**（新增 JoystickMathTest 15：8 扇区/死区滞回/角滞回/斜向展开顺序/无效过滤/去重；JoystickConfigTest 4：钳制/DEFAULT WASD；JoystickHoldTrackerTest 6：差分顺序/共享键计数/幂等 release）+ workspace androidTest **38/38**（新增 10：推上方=KeyPress down/up 对、NE=W+D 顺序、方位切换=旧 up 先新 down 后、死区内零事件、中心键按住、**CAPS_NONE 仍可用**[无 caps 门控]、全空绑定禁用、编辑拖动零发送、picker 放置 refId=id、设置改死区+换绑[K usage=0x0E]）+ touchpad 3/3 + PC 67 单测全绿；真机 E2E——UI 放置摇杆（picker→弹层五绑定行 W/S/A/D 齐全→放置→保存）→JSON `joystick{deadZone:25,up:26,down:22,left:4,right:7,center:0}` 落盘→force-stop 重启恢复渲染→**按住语义：PowerShell GetAsyncKeyState(0x57) 轮询——2.5s 上推中 W 按下持续 ≈1.5s（越过死区起算）抬手即释放**、PC 日志 `KEY code=0x1A`→**NE 斜推=同毫秒 `KEY 0x1A`+`KEY 0x07`**→**断线卡键保护：按住 W 时 force-stop 手机 App，PC 端 200ms 内 W 自动抬起**（`连接断开: 对端正常关闭`→ReleaseAllKeys）→触摸板回归 15 move/s。**踩坑：①单键绑定别混淆 HID usage 与 VK/ASCII——`K`=usage 0x0E 而非 0x4B（androidTest 断言写错被设备抓出，A=0x04 起算）；②`List` 不能 Pair 解构（`val (a,b) = release(...)` 按下标取元素越界）；③drawBehind 内不可调 `MaterialTheme.colorScheme`（非 Composable 上下文）——调色板须组合作用域读好后传参；④MIUI 注入点按本日频发丢失（input tap 与同点 swipe 均有）——按钮点击失败时换点位重试；⑤enum 不能与数字相乘（sectorIndex×45 需独立索引函数）**。**人工复核遗留：真实游戏 WASD 手感（死区/滞回观感）、斜向组合键在真实游戏的触发节奏、多摇杆满配**。versionCode 17 / versionName 0.14.0。

> **0.13.1 附录（2026-11-19）**：**滚轮视觉改版：去数字→仿真刻度标线**（用户反馈：移除滚轮数字，添加仿真刻度标线）——WheelWidget 视觉层重写：移除 TextMeasurer/drawText 数字带，改为**主刻度（每触发格一根，近中心按 proximity 加长至 0.60×厚度）+ 半格密齿小刻度（0.20×厚度、透明度折减 0.55）**，透明度随格距 3 格衰减，中央指示线保留；手势/触发/回弹逻辑零改动（纯 drawBehind 绘制替换）。验证：JVM+androidTest 回归 **28/28** + touchpad 不涉；真机视觉确认——0.13.1 APK 安装后纵向滚轮渲染主/次刻度带+中央指示线（数字消失）。**踩坑：library 模块 connectedAndroidTest 不保证刷新被测 App APK（设备仍装 0.13.0 旧版致截图验旧视觉）——视觉/行为 E2E 前必须显式 `install -r app-debug.apk` 并 dumpsys 核对 versionName；模块主类打包在测试 APK 内不受影响（28/28 实测的是新代码）**。versionCode 16 / versionName 0.13.1。

> **0.13.0 附录（2026-11-19）**：**画布滚轮组件**（用户需求：按滚动方向触发自定义按键+固定距离灵敏度+横竖向可配，附数字刻度带样图）——`ButtonKind` 第五种组件 `WHEEL`（**refId=创建时 widget id**，同旋钮方案内唯一、可多个）；配置模型 `WheelConfig(orientation vertical|horizontal / stepDp 16..96 默认 32 / positive / negative KnobBinding)`，方向语义**纵向 向上=正/横向 向左=正**（轴向取负号=朝起点方向为正），切换朝向两槽绑定保留、弹层行标签随朝向变化（向上/向下↔向左/向右）；出厂预绑定音量+/−；运行态轴向拖动手势复用 `awaitEachGesture` 骨架（只跟踪起始 pointerId、逐 move 消费防触摸板误触发、参考轴坐标从 down 就位），**分格数学直接复用 knobStep（单位无关，px 累积）**、**抬手丢弃段内余量**（同旋钮）；触发=方向绑定解析 HOTKEY/HOTKEY_KEYS **逐格发送与按钮同路径零协议变更**；视觉=胶囊圆角条带**数字刻度带**（drawBehind+clipPath 胶囊内 drawText：格数数值带随手平移、**中央高亮当前净格数**（跨手势累计、可负）+中央指示线、字号钳制 min(格距×0.62, 厚度×0.34) 防相邻重叠、透明度随格距 3 格衰减、中央字号 ×1.3），松手 `Animatable` 140ms 回弹对齐最近刻度；编辑态 picker 底部滚轮行 → `WheelConfigSheet`（方向 FilterChip 二选一+灵敏度滑杆 8dp 步进+两向绑定行，选键同弹层内切换——经验 #36），`BindingRow`/`bindingLabel` 自 KnobConfigSheet 抽出共用（新 BindingRow.kt）；形状 chips 对滚轮隐藏（视觉恒胶囊条带）、宽/高滑杆通用；绑定的自定义键被删→该向无操作不丢组件；settings.json 保持 v3（kind=wheel 追加 `wheel{orientation,step,positive,negative}`，缺失/畸形回退 DEFAULT，旧版 App 读新 kind 静默跳过）。验证：JVM +9 用例（WheelConfigTest 3：normalized 钳制/朝向非法回退/DEFAULT 预绑定；SchemeOpsTest +3：withWheelConfig 更新/钳制/无操作；GeometryTest +3：多滚轮去重不塌缩/灵敏度钳制/孤儿恒保留）+ workspace androidTest **28/28**（新增 10：纵上滑 3.5 格→3×HotkeyTrigger(0x1)、下滑→0x2、**横向左右→对应键**、单事件大位移 5.5 格→5 格连发、**抬手余量重置** 1.4+1.4→2 次、caps/无绑定禁用、编辑拖动、picker 放置 refId=id、设置改灵敏度+切横向+换绑[Slider 走 a11y SetProgress 经验 #38]）+ touchpad 3/3 全绿；真机 E2E——settings.json 直写 wheel（x0.40/y0.03/w0.12/h0.46，density 360→32dp=72px）→数字刻度带渲染（中央 0 高亮+指示线，与样图一致）→**上滑 3.5 格=3×「HOTKEY presetId=1 音量+」、下滑 3.5 格=3×音量−、两次 1.4 格=2×音量+（余量丢弃精确）**、直写横向→**左滑 2.5 格=2×音量+/右滑=2×音量−**、编辑态拖动+选中（「滚轮设置」入口出现）+保存→JSON wheel 块落盘（x 0.40→0.43）→force-stop 重启恢复（朝向/几何/绑定保持）→重启后左滑=2×音量+、触摸板回归 5 move/s。**踩坑：adb shell 多参数拼接丢内层引号——`sh -c 'cat > path'` 的重定向落到设备外层 shell（run-as cwd 正确但嵌套 sh 收到裸命令）；文件注入改走 `adb push /data/local/tmp + run-as cp` 直拷（免引号免重定向）；布尔 extra 须 `--ez`（`--es`/`-e` 传 "true" 读回 false）；编辑态选中组件后滑杆行展开、「保存」按钮 y 漂移——点前先 screencap**。**人工复核遗留：真实手指拖动手感（回弹阻尼观感）、横向滚轮误触率、多滚轮满配数字带绘制性能**。versionCode 15 / versionName 0.13.0。

> **0.12.0 附录（2026-11-18）**：**画布旋钮组件**（用户需求：按旋转方向触发自定义按键+灵敏度可调）——`ButtonKind` 第四种组件 `KNOB`（**refId=创建时 widget id**，方案内唯一、无外部语义，(kind,refId) 去重不塌缩、每方案可多个）；配置模型 `KnobConfig(stepDegrees 5..90 默认 15 / cw / ccw KnobBinding(preset|custom))`，出厂预绑定音量+/−；运行态旋转手势=自定义 `awaitEachGesture` 循环（**参考角从 down 就位，首个 move 角差不丢失**——instrumentation 实测 10 段×10° 少 1 格后修复；中心 15% 内只更新参考角防 atan2 抖动；逐 move 消费防触摸板误触发），触发循环**向 0 回收**（0.4.1 死循环教训）、**手抬手丢弃段内累积**（手势局部状态天然重置）；触发=方向绑定解析为 HOTKEY/HOTKEY_KEYS **逐格发送，与按钮同路径零协议变更**；视觉=圆盘+外环+指针随手转、松手 `Animatable` 回弹到「已完成整格数×步距」（刻度卡顿感）；编辑态「＋添加按键」picker 底部旋钮行 → `KnobConfigSheet`（灵敏度滑杆+顺/逆时针绑定行，**选键在同一弹层内切换内容**——弹层上叠 Dialog 测试索引不到故弃用；BindingRow 权重全 fill=true——`weight(fill=false)` 未用满份额留行尾会把「清除」推到行中心吃掉行点击）；绑定的自定义键被删→该向无操作不丢组件（filterOrphans 不动）；settings.json 保持 v3（缺 knob 字段回退出厂默认）。验证：JVM 50 用例（KnobRotationTest 9：±180° wrap/单事件多格/反向清账/余量收敛/抖动不触发；geometry+ops 5）+ workspace androidTest 18/18（CW 100°→6×HotkeyTrigger(0x1)、CCW→0x2、单事件大跳、**抬手重置** 28°+28°=2 格、caps/无绑定禁用、picker 放置 refId=id、换绑+灵敏度）+ touchpad 3/3 全绿；真机 E2E——settings.json 直写 knob（默认方案 x0.40/y0.10）→App 解析渲染圆盘+指针→右侧竖弦 120° 顺时针→**PC 7×「HOTKEY presetId=1 音量+」**、反向→**7×「音量−」**、净 0 格指针回弹 0°、触摸板滑动回归 3 move/s、force-stop 重启 knob 落盘恢复。**踩坑：手写 settings.json 漏外层 `{}`→JSONException 整体重置（设计行为按预期）；MIUI 截屏 /sdcard 路径需 MSYS_NO_PATHCONV=1（经验 #21 复发）；Material3 1.3 Slider 对测试注入 drag/tap 均不响应→androidTest 走无障碍 SetProgress（TalkBack 同路径）**。**人工复核遗留：真实手指旋转手感（阻尼回弹观感）、多旋钮满配、绑定自定义键序听感**。versionCode 14 / versionName 0.12.0。

> **0.11.1 附录（2026-11-18）**：**文本组件输入实时同步**（用户反馈：应同步输入而非一次性发送）——TextInputSheet 去掉「直注发送」按钮，改为**镜像语义**（与自研 IME 直注模式同构）：`TextSyncDiff`（新纯函数，JVM 8 用例）对「已同步提交文本」与「当前提交文本」做公共前缀/后缀差分 → 回删按**码点**计（emoji 代理对=1，与 PC 一次退格删一个字形对齐）逐个发 KEY 退格（HID 0x2A down/up 对，复用 SimpleTouchIme 触摸条模式）、插入段发 TEXT；IME 组词区（拼音预编辑）经 `TextFieldValue.composition` 剔除不同步，候选上屏才参与差分；「取消」改「关闭」（无内容可取消）。验证：JVM TextSyncDiffTest 8/8 + workspace androidTest 9/9（两次输入→两条 TEXT、清空→3 码点 6 个退格事件、caps 禁用、picker）+ touchpad 3/3 全绿；真机 E2E——`input text hello123`（搜狗逐字符提交）→ PC **8 次「TEXT 直注 1 字符」即时到达**、`keyevent 67`×2 → **2 次「KEY code=0x2A」**、输入框镜像 `hello1`（8-2）与 PC 一致、BACK 收键盘→BACK 关弹层。**人工复核遗留：中文拼音组词（组词区剔除）真实 IME 路径、弹层手感、PC 真实窗口注入**。versionCode 13 / versionName 0.11.1。

> **0.11.0 附录（2026-11-18）**：**文本输入画布组件**（仅输入功能，不含剪贴板）——`ButtonKind` 新增第三种组件 `TEXT`（refId 恒 1 哨兵、每方案至多一个，复用 placedRefs「已放置」去重 + normalizeScheme distinctBy 双保险）；运行态点按组件唤出 `TextInputSheet`（ModalBottomSheet 底部锚定 + `imePadding`，规避经验 #35 横屏 IME 顶走居中对话框），输入文字 → `InputEvent.TextInput` → TEXT 帧直注 PC 焦点窗口；caps.textInject 门控（按钮灰显 + picker「（PC 不支持）」）；编辑态拖动/形状/宽高滑杆走 ButtonWidget 通用路径零新增。settings.json **保持 version=3**（新 kind 可加性变更，旧版 App 读到静默跳过不崩）。验证：JVM +3 用例（TEXT 钳制/去重/孤儿保留）+ workspace androidTest 8/8（点按→弹层→TextInput 事件、caps 禁用、picker 放置+已放置禁用）+ touchpad 3/3 + 协议向量全绿；真机 E2E——编辑态 picker 放置「文本」组件→拖至 Win+D 右侧空位→保存→JSON `{"kind":"text","refId":1,"x":0.870,"y":0.752}` 落盘→force-stop 重启恢复→运行态点按弹层→`input text hello123`→横屏 IME 弹起**弹层整体上移输入框可见**→BACK 收键盘→直注发送→PC 日志 `TEXT 直注 8 字符`→弹层自动关闭→触摸板滑动回归 `4 move/s`。**人工复核遗留：中文经弹层直注组词、弹层真实手感、PC 真实窗口注入效果**。versionCode 12 / versionName 0.11.0。

> **0.10.2 附录（同日）**：顶栏重排（用户标注图）——状态角标紧随页面标题（原行尾位置，绿区）；**方案切换 chip + 编辑布局入口上移顶栏行尾**（原画布下方方案行整行退役，黄区），编辑态行尾显示「正在编辑「X」」；AppTopBar 新增 `actions: @Composable RowScope.() -> Unit` 槽位（触摸板页专属，其余页空）；画布吃满顶栏以下全部高度（比例坐标无几何影响）。真机 E2E：连接页/触摸板页顶栏布局 ✓、Sheet 从顶栏 chip 呼出 ✓、编辑态提示替换入口 ✓、取消退出恢复 ✓。versionCode 11 / versionName 0.10.2。

> **0.10.1 附录（同日）**：组件尺寸改为**宽/高独立配置**——编辑工具栏单「尺寸」滑杆（等比缩放）替换为「宽」「高」两条独立滑杆（范围不变：按钮 6%–50%、触摸板宽 ≥30% 高 ≥15%）；`SchemeOps.resizeWidget(id, newW?, newH?)` 传 null 保持原值，位置恒保持左上角。验证：SchemeOpsTest JVM 7 用例（独立宽高/钳制/位置不动）全绿；真机 E2E——选中音量+分别拖宽滑杆至 ~30% 与高滑杆至 ~75%，画布实时变竖长矩形且互不牵连，保存后 JSON `w=0.185 h=0.386`（x/y 0.522/0.097 不动）；workspace androidTest 5/5 + touchpad 3/3 回归保持。versionCode 10 / versionName 0.10.1。

> 日期：2026-11-18 ｜ 分支：`feature/workspace-editor` ｜ 测试机：Xiaomi Pad 5 Pro（M2105K81AC，Android 11）｜ PC Agent（console，协议 v1.2）在线
> 主题：触摸板+快捷键「王者式」画布组件化——组件可拖动/调大小/选形状；方案库可保存/切换，**方案绑定场景朝向、切换自动旋转**

## 1. 改动范围

- **协议**：无任何变更（纯安卓 UI 改版；PC 端零改动；HOTKEY(0x22)/HOTKEY_KEYS(0x23) 发送链语义不变）
- **新增模块 `feature/workspace`**（只依赖 core:protocol）：
  - `LayoutScheme.kt`：方案模型（orientation 绑定 + 触摸板 rect + buttons[{kind,refId,shape,x,y,w,h}]，全部画布比例坐标）
  - `WorkspaceGeometry.kt`：钳制/上限（按钮 6%–50%、触摸板 ≥30%×15%、refId 去重、27 键/20 方案上限）+ 孤儿过滤
  - `SchemeOps.kt`：moveWidget/resizeWidget/withButtonShape/withoutButton/withAddedButton（编辑态不可变变换，纯函数可测）
  - `DefaultSchemes.kt`：出厂双方案——「默认」（横屏，触摸板底部全宽 {0,0.55,1,0.45} 无按键）+「经典」（横屏，触摸板左半 + 11 预置键右半 4×3 网格，还原 0.6.0 两区布局）
  - `WorkspacePresets.kt`：11 预置键表自 HotkeyButtonGrid 迁入
  - `WorkspaceScreen.kt`：画布（运行态渲染/按钮发送/caps 门控 + 编辑态拖动/选中/尺寸滑杆/形状切换/删除/添加按键 picker/另存为/网格背景）+ 屏幕常亮迁移
- **`feature/touchpad`**：`TouchpadScreen` 两区布局退役；导出公开 `TouchpadGestureArea(channel, config, modifier, enabled)`——gestureLoop 手势逻辑零改动；`awaitFirstDown` 改 `requireUnconsumed=true`（按钮可与触摸板叠放：叠放按钮消费 down 后不再误触发指针手势）；新增 `enabled` 参数（编辑态停用手势）
- **`feature/hotkeys`**：`HotkeyButtonGrid` 删除（被画布取代）；`CustomHotkey`+`MAX_*` **迁至 core/protocol**（画布与编辑器共用纯数据）；HotkeyEditorDialog/HotkeyKeyCatalog 保留
- **`core/protocol`**：+`CustomHotkey.kt`（HOTKEY_KEYS 手机端实体，随协议语义归位）
- **`app/SettingsStore.kt`**：**版本化重构**——settings.json 带 `version: 3`；版本不符/解析失败**整体重置出厂默认（不向后兼容，按用户决策）**；+schemes/activeSchemeId 持久化 + draftScheme（内存草稿：编辑态=非 null，旋转/切页不丢，进程死亡丢弃）
- **`app/MainActivity.kt`**：触摸板页装配=方案行（方案 chip→SchemeManagementSheet + 编辑布局）+ WorkspaceScreen（触摸板槽位 lambda 注入 TouchpadGestureArea）；**方案绑定朝向 LaunchedEffect**（进页锁定 SENSOR_LANDSCAPE/PORTRAIT、离页恢复 FULL_SENSOR）；编辑态 BackHandler→保存/放弃确认弹窗；+SchemeManagementSheet/NewSchemeDialog/RenameSchemeDialog
- **`AndroidManifest.xml`**：MainActivity +`configChanges="orientation|screenSize|screenLayout|smallestScreenSize"`（**关键前置**：方案切换自动旋转时不重建 Activity，否则页面/草稿状态丢失）
- `versionCode 9 / versionName 0.10.0`
- **关键设计决策**：
  1. 方案绑定单朝向（用户选定）：坐标只存一份、旋转零形变；编辑器永远编辑「当前画布」
  2. 几何全部画布比例坐标（0..1），x/w 相对宽、y/h 相对高——不同分辨率自适应
  3. 按钮形状二选（胶囊/方角）跟随主题色；按钮 z 序=列表顺序，允许与触摸板叠放（tap 优先命中上层按钮）
  4. 触摸板组件每方案有且仅有一个（不可删），可拖动/滑杆调大小
  5. 「默认」方案 id=1 保留不可删；删除激活方案回落默认

## 2. 自动化验证数据（真机 + JVM，全部通过）

| 项 | 结果 |
| ---- | ---- |
| `:feature:workspace:test` + `:core:protocol:test`（JVM） | ✓ 15 用例全绿（钳制/出厂方案幂等/孤儿过滤/refId 去重/截断上限；其中 1 例抓出 clampButton 上限未用 BUTTON_MAX 的真 bug，已修） |
| `assembleDebug` | ✓ BUILD SUCCESSFUL |
| `:feature:touchpad:connectedAndroidTest` | ✓ 3/3（手势回归：双指滚动双向/右键点按，TouchpadGestureArea 改造后语义不变） |
| `:feature:workspace:connectedAndroidTest` | ✓ 5/5（画布按方案落位底部全宽/预置键 HotkeyTrigger/自定义键 HotkeyKeys/caps 缺失禁用不发/编辑态拖动产生草稿几何变化） |
| 运行态·默认方案 | ✓ 触摸板底部全宽渲染；滑动（800,1250→1500,900）→ PC 光标 960,540→1919,0（方向/灵敏度正确） |
| 方案切换 | ✓ Sheet 列表/「当前」高亮/「默认」删除灰显；默认↔经典↔Portrait 三方案互切 |
| 经典方案 | ✓ 触摸板左半 + 11 预置键右半网格渲染还原 0.6.0；点「音量+」→ PC 日志 `HOTKEY presetId=1 → 音量+ (vk=0xAF mods=0x00)`；左半滑动→ `吞吐: 4 move/s` |
| 编辑态 | ✓ 「正在编辑「经典」」提示/触摸板编辑边框/网格背景；音量+ 拖至左半（叠放触摸板上方）；形状胶囊→方角实时切换；尺寸滑杆放大（h 撞 0.5 上限被钳制）；保存→退出编辑态 |
| 持久化 | ✓ settings.json `version=3` + activeSchemeId + 双方案几何（拖动/形状/尺寸全部落盘，button0={shape:rect, x:0.209, w:0.226}）；force-stop 重启后布局原样恢复、自动重连 |
| 新建方案+自动旋转 | ✓ 新建「Portrait」竖屏方案→设备**自动旋转至竖屏**（screencap 变 1249×2000 竖版）；方案行「Portrait · 竖屏」；再切经典→**自动旋转回横屏**（往返双向验证） |
| 连接维持 | ✓ 方案切换/旋转全程 PC 会话不断（configChanges 生效，未重建 Activity） |

## 3. 已知限制

1. **编辑草稿仅内存**：旋转/切页不丢（SettingsStore 进程级托管），但进程死亡（force-stop/被杀）后草稿丢弃、回到已保存方案。
2. 组件重叠允许（z 序=添加顺序），无磁吸对齐（王者同款简化）；编辑器画布在编辑态比运行态矮一行工具栏，比例坐标下无像素级对齐影响。
3. 方案数上限 20、每方案按键上限 27（11 预置+16 自定义 refId 唯一）；自定义按键**定义**数仍受 16 上限（0.7.0 惯例）。
4. 搜狗 IME 弹起时新建方案对话框的「创建」按钮被遮挡（需先收键盘）；横屏 IME 会把对话框顶出上半屏——`BACK` 收键盘不关对话框（Android 11 行为）。
5. 旋转期间（横↔竖切换瞬间）画布有一帧重排，BT 会话不受影响。

## 4. 人工复核清单

- [ ] 真实手指手感：拖动跟手度、滑杆步进粒度、长按编辑（自定义键）在叠放/非叠放两种布局下的体验
- [ ] 双指滚动/三指中键在「触摸板底部全宽」与「经典左半」两种布局下的复核（自动化已覆盖双指滚动单布局）
- [ ] 竖屏方案实际使用手感（Pad 竖屏握持下的按钮可达性）
- [ ] 16 个自定义键全部放置 + 触摸板叠放满配时的画布性能（重组频率）
- [ ] 「另存为」上限（20 方案）路径 + 提示文案

## 5. 自动化坐标速查（2560×1600 横屏；方案行高度≈56dp，画布区域随之偏移——自动化前先 screencap 确认）

```
顶栏（0.10.2 重排）: ≡(57,98) 页面标题(~135,98) 状态角标(378,98)；触摸板页行尾: 方案 chip(2246,123) · 编辑布局(2456,123)
方案 Sheet（打开后，3 方案时）: 经典行(1304,1202) · 新建方案按钮(1280,1420)（随方案数下移）
新建方案对话框: 方案名(1280,621) · 竖屏 chip(1178,761) · 创建(1493,1100)
  ⚠ IME 弹起会顶起对话框并遮挡创建按钮——先 BACK 收键盘（不 dismiss 对话框）再点创建
编辑态: 顶栏行尾变「正在编辑「X」」文本；工具栏: ＋添加按键(128,1505) · 形状 胶囊(320,1470) 方角(457,1470) · 宽滑杆(486..1485,1505) · 高滑杆(1553..2540,1505) · 保存(2457,1399)
  ⚠ 选中组件后滑杆行展开，保存/取消按钮行上移——保存(2457,1397)（0.11.0 实测；未选中时在 y≈1505）
添加按键 picker（0.11.0）: 880 区滚动两屏后 文本输入行(753,1202)；弹层（0.11.0 文本组件）: 输入框(1280,1228) · 直注发送(1784,1440)（空文案置灰；IME 弹起时弹层整体上移，坐标需重取）
经典方案（横屏）: 音量+ 当前位(1355,400)（0.10.1 编辑后；组件位置=方案数据随编辑漂移，先 screencap 确认）
默认方案（横屏）: 触摸板区中心≈(1280,1250)；画布顶边 y≈145（0.10.2 方案行退役后满高）
竖屏（Portrait 方案激活）: 物理屏 1600×2560，坐标空间随之旋转——全部坐标失效需重新 screencap 换算
```

## 6. 回归确认

- 文本/文件/设置页装配零改动（仅触摸板页分支重写）；IME 触摸条不受影响
- 协议单测（16 向量）+ PC 端零改动
- 0.7.0 HotkeyEditorDialog 接线保持（画布长按自定义键/添加按键「新建自定义按键」入口均路由到该弹窗）
