# 0.10.0 自定义工作台验收（安卓独有，无协议变更）

> **0.17.0 附录（2026-11-20）**：**画布快捷键自定义震动反馈**（用户需求：触摸板模块快捷键功能加可自定义震动；四项设计决策经用户确认：**组件域对齐音效 0.15.2 最终域[preset/custom/knob/wheel，joystick/text 不震] / 内置目录+自定义波形编辑器 / 设置页总开关+强度滑杆 / 组件级强度覆盖对齐 0.15.4**）——震动作为**独立于音效的第二反馈通道**（两者可同时启用、互不影响）。模式标识挂**画布组件级** `ButtonWidget.vibration: String?`（`builtin:<名>`/`file:<名>`，null=不震）+ `ButtonWidget.vibrationIntensity: Float?`（null=跟随全局）；`VIBE_WIDGET_KINDS` + `SchemeOps.withWidgetVibration`（域判定同 withWidgetSound，空白归 null、强度钳制，**不触碰 sound/soundVolume**）。内置 6 款程序定义波形段表（轻点 tick 10ms@80/咔哒 click 18ms@160/重击 heavy 30ms@255/双击 double 15@200+70停+15@200/三连 triple 3×(12@180,45停)/长震 long 60ms@255）；`VibrationPlayer`（app 模块新类，SimpleTouchApp 托管，模式同 SoundEffectPlayer）：Vibrator 直驱 `VibrationEffect.createWaveform(timings, amplitudes, -1)`（**首位补 0ms off**——createWaveform 约定 timings[0] 为起震前等待，直排震动段会被吞成等待期；API 31+ 走 VibratorManager.defaultVibrator、低版本 legacy getSystemService；强度=振幅缩放 amp×intensity 钳 1..255，**无振幅控制硬件系统自动忽略 amplitudes 无需播放分支**，`supportsAmplitudeControl` 供编辑面板提示）；自定义模式 `filesDir/vibes/<名>.json`（`{"v":1,"segments":[{"ms":30,"amp":200},{"ms":60,"amp":0}]}`，amp=0=停顿；消毒+重名避让「名(2)」**每次保存产生新文件不覆盖**、畸形文件跳过不崩；段≤12/单段 10–1000ms/总时长≤3000ms 两侧同源 `VibeSegment.MAX_*`）；`VibePickSheet`（feature/workspace 新弹层，镜像 SoundPickSheet 居中 Dialog：内置/自定义分组+试震+选用+无(不震)+组件强度滑杆[5% 步进+跟随全局回退]+**删除已选回落**+**自定义波形编辑器[同弹层面板切换，经验 #36]**——名称 TextField+段序列[强度 0-100%→0..255、0%=停顿 / 时长 10–1000ms 步进 10]+行删+添加段[段满/时长到限禁用+红字提示]+总时长显示+草稿试震[onPreviewDraft→playSegments 同源缩放]+保存[同步 IO 弹层内切 IO 线程、成功自动选中新模式]）；EditToolbar「震动」入口（图标/音效旁）；触发挂点与音效同位（sendClick/sendKnobTriggers/sendWheelTriggers 发送成功尾部新增 `onTriggerVibration` 独立回调，**单事件一次**粒度同音效，灰显天然不震）；设置页「触发震动」开关+「震动强度」滑杆（0–100% 5% 步进）；settings.json v3 可加性（顶层 `vibrationEnabled`[缺失=true]/`vibrationIntensity`[缺失=1.0]、buttons 追加 `vibration`/`vibrationIntensity` 非空才写、parseVibration/parseVibrationIntensity 同 sound 容错）。**零协议/蓝牙/PC 改动**。验证：JVM +9（SchemeOpsTest withWidgetVibration 8：builtin/file 标识/null 清除/空白归 null/强度钳制/knob-wheel 生效而 joystick-text 不生效/未知 id 无操作/**三通道互不干扰** + VibeSegment normalized 1）+ workspace androidTest **68/68**（+10：点按回调震动标识、未配 null+与音效独立、caps 灰显不回调、旋钮逐格[带组件强度 0.6 精确透传]、滚轮回调、弹层选用保存回写+触摸板/文本不出入口对照、调强度保存+跟随全局回退、选无清除、旋钮出震动入口、**新建自定义模式编辑器保存自动选中回写**[waitUntil 等 IO 回填]）+ app androidTest **30/30**（VibrationPlayerTest 12：内置列表[内置不外露段序列]/play 按 hasVibrator 分支断言[任何设备可跑]/未知静默/强度 0 恒不震+组件覆盖/updateIntensity 钳制/playSegments 草稿试震+空段拒绝/保存落盘进列表可播/重名避让新文件不覆盖/文件名消毒/越界拒绝无半成品/删除+内置拒删/**畸形文件跳过不崩[重启扫描]**）+ touchpad 3/3；真机 E2E——settings.json 直写（顶层 2 键+经典方案 3 按钮：音量+=builtin:click@0.7、音量−=builtin:heavy、静音=file:e2e_vibe）+ run-as 直拷 vibes/e2e_vibe.json →App 解析无警告→**设置页新两项渲染[开关/强度滑杆]→弹层正确回显选中「咔哒」+强度 70%+「跟随全局」→直拷文件出现在自定义组[重启重扫路径实证]**→试震无马达设备静默 no-op 无崩溃→编辑器新建「自定义震动」→**filesDir/vibes/自定义震动.json 落盘 `{"v":1,"segments":[{"ms":100,"amp":128}]}` 精确**→绑定音量−→方案保存 settings.json 回写 `vibration":"file:自定义震动"`→PC 日志 `HOTKEY presetId=1/2/3` 与重启后 `presetId=2` 照常（**链路零影响**）→触摸板回归 4 move/s→E2E 残留清理（settings.json+vibes/ 删除恢复出厂）。**★硬件实测结论：小米平板 5 Pro（M2105K81AC）无振动马达——`Vibrator` 实例存在但 `hasVibrator()=false`（平台 API 权威判定；dumpsys vibrator 的系统 OneShot 历史仅为请求记录、不代表硬件，GSMArena 式资料摘要不可信）——播放器按设计优雅降级：play 恒 false、触发链路零影响（logcat 临时探针实证 `play id=builtin:click override=0.7 hasVibrator=false` 后移除）**。**踩坑：①Kotlin 块注释内 `/*` 会嵌套开注释——KDoc 写 `目录/*.json` 通配符导致整个模块「Unclosed comment」级联报错，注释里路径通配符改文字描述；②`python -I` 隔离模式忽略 PYTHONIOENCODING——GBK 控制台输出中文须脚本内 `sys.stdout.reconfigure(encoding='utf-8')`；③真机弹层自动化点按坐标从截图换算时反复漂移（截图缩放 1.28 倍），**uiautomator dump 取 bounds 中心仍是唯一可靠坐标源**（经验 #26 重申）。**人工复核遗留：真实振动手感（需有马达的设备，如手机）、无振幅控制真机降级观感、编辑器滑杆手感、音效+震动同时启用观感**。versionCode 24 / versionName 0.17.0。

> **0.16.0 附录（2026-11-20）**：**画布快捷键自定义图标**（用户需求：触摸板模块快捷键功能加可自定义图标；三项设计决策经用户确认：**内置图标集+SAF 导入双轨 / 图标替代文字标签 / 组件域扩展到文本组件**）——图标标识挂**画布组件级** `ButtonWidget.icon: String?`（`builtin:<名>`/`file:<文件名>`，null=文字标签现行为；kind=preset/custom/text 点按语义按钮有效，`ICON_WIDGET_KINDS` 与 `SchemeOps.withWidgetIcon` 域一致，knob/wheel/joystick 专属视觉不参与）。内置 14 款 Material 矢量图标（res/drawable `ic_wk_*.xml`，path data 取 Apache 2.0 官方仓库：音量三键/播放/暂停/上一曲/下一曲/刷新 F5/关闭 Esc/桌面 Win+D/键盘[翻页]/电源/星标/截屏——**覆盖全部 11 预置键语义**），目录 `BuiltinIcons`（feature/workspace，id/label/byId/IDS；**不引 material-icons-extended 防 debug 包膨胀**）；自定义导入 `IconStore`（app 模块新类，SimpleTouchApp 托管，模式同 SoundEffectPlayer）：SAF OpenDocument `image/*` → filesDir/icons/（消毒+重名避让+2MB 上限+**BitmapFactory 解码校验**非图片拒绝+半成品清理）→ **启动/刷新后台预解码全部文件至 ≤512px 入 LruCache(32)**（同 SoundPool 预加载哲学——`resolveIcon` 组合期纯缓存查询零解码卡顿，解码失败/文件被删静默不入列表）；渲染 `WorkspaceButton`：icon 非空时**图标替代文字**（尺寸=短边×0.6，builtin 经 `painterResource` 随主题色着色[灰显自动跟随]、file 经 `BitmapPainter` 原样显示[灰显 alpha 0.5]，标识无效/位图未就绪**回退文字标签**兜底）；编辑态 EditToolbar「图标」入口（同音效模式）→ `IconPickSheet`（居中 Dialog：内置/自定义**4 列等宽网格缩略图**+「无（显示文字）」+SAF 导入+删除已选[先回落「无」防悬挂引用]）；settings.json v3 可加性（buttons 非空追加 `"icon"`、`parseIcon` 同 parseSound 容错）。**零协议/蓝牙/PC 改动**。验证：JVM +11（SchemeOpsTest withWidgetIcon 7：preset/custom/text 生效/knob 等不生效/空白归 null/与 sound 互不干扰 + BuiltinIconsTest 4：id/label 唯一/IDS 对应/byId 往返/容错）+ workspace androidTest **58/58**（+9：图标替代文字+发送链路不变、无效 id 回退、file 图标 resolver 渲染、resolver 未就绪回退文字、弹层选用保存回写、删除已选回落、选无清除、图标入口组件域 text 出/旋钮不出+音效对照）+ app androidTest **18/18**（IconStoreTest 8：内置列表/导入落盘 resolve 出图+缓存同实例/重名避让/非图片拒绝无半成品/超 2MB 拒绝/删除退出+内置拒删/**目录直拷重启扫描**/resolve 容错）+ touchpad 3/3 + 协议向量绿；真机 E2E——settings.json 直写（经典方案 4 按钮 icon：volume_up/play/refresh builtin + wk_e2e.png file）→App 解析无警告→**经典方案渲染截图：3 款白色矢量图标随主题着色替代文字、直拷 PNG 彩色位图原样显示、其余按钮文字不变**→点按带图标音量+按钮→**PC 日志 `HOTKEY presetId=1 → 音量+`（链路零影响）**→force-stop 重启恢复→触摸板滑动回归 `6 move/s`→E2E 残留清理（settings.json+icons/ 删除）。**踩坑：①测试断言 `deleted.contains(...)` 而接线 lambda 是 `remove`——列表从未 add 过该元素，断言恒假伪装成 ~50% flaky（排查走弯路：先疑滚动裁剪后疑注入偏移，logcat 时间戳+onClick 内 trace 才定位——**断言收集类列表必须确认有写入方**）；②Play Protect 拦截测试 APK 安装（INSTALL_FAILED_VERIFICATION_FAILURE+前台 PlayProtectDialogsActivity）——`settings put global verifier_verify_adb_installs 0`（可逆）+点掉弹窗；③onRoot 在 Dialog 存在时命中双 root——printToLog 须用带 tag 的具体节点**。**人工复核遗留：图标在胶囊/方角两种形状与小尺寸按钮下的观感、SAF 导入真机路径（MIUI picker 需人工）、自定义图标深色主题对比度、图标+音效组合按钮观感**。versionCode 23 / versionName 0.16.0。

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

---

## 0.18.0 附录：快捷键功能层+UI 层重构（纯安卓端，零协议/蓝牙/PC 变更）

> 分支 `feature/refactor-hotkey-layer` 五阶段提交（P1 模型与触发层 / P2 画布与编辑 UI 拆分 / P3 反馈弹层收敛 / P4 app 层归一 / P5 回归与文档）。**不考虑向后兼容**：settings.json 升 v4 重设计（旧文件整体重置出厂，同 0.10.0 先例），组件模型 sealed 化后 JSON 形态随之更换。

### A. 重构动机（量化痛点）

- 加一种组件/反馈通道需触 **9–12 处、跨 2 模块**，其中 6 处 kind 镜像分支（serde 白名单/clampButton/buttonLabel/widgetEnabled/渲染分发/picker 行）无编译期约束
- `ButtonWidget` 15 字段平铺（8 基础 + 8 个版本累积可空字段）；`refId` 一个字段承载三种语义（协议 id/widget id/TEXT 哨兵）
- 域表双写：`SOUND/ICON/VIBE_WIDGET_KINDS` 在 WorkspaceScreen 与 SchemeOps 内联 set 各一份，放开域改动编译器不提示
- God file：WorkspaceScreen 1361 行 30 参（18 lambda）10 职责；MainActivity 953 行；SettingsStore 636 行（模型在 workspace、16 个手写 serde 在 app 劈叉）
- 平行重复：3 PickSheet / 3 ConfigSheet / 3 播放器（消毒/避让/导入/列表扫描各复制 2–3 份）；sendKnobTriggers≈sendWheelTriggers 19 行×2；编辑拖动块×4；Dialog 骨架×6；滑杆量化×6
- 测试盲区：方案生命周期（保存/放弃/另存为/删除保护）零覆盖

### B. 新架构（文件级）

**模型层（feature/workspace，包名保持单包避免测试包改动）**：
- `CanvasWidget.kt`：sealed interface + `Action`（trigger 可空=null=文本组件，TEXT_WIDGET_REF_ID 哨兵消解）/`Knob`/`Wheel`/`Joystick` 四子类；`feedbackOrNull`/`dedupKey` 两个 exhaustive when = 能力域唯一事实来源（音效/震动域=preset/custom 点按+knob/wheel 手势，文本与摇杆类型天然排除——0.15.0/0.17.0 组件域语义由类型表达）
- `HotkeyBinding.kt`：sealed（Preset/Custom）+ resolveEvent/isSupported/label/dedupKey——替代 KnobBinding 与散落 5 处的同构 when 分支
- `TriggerFeedback.kt`：sound/soundGain/vibration/vibeGain 值对象 + `ResourceRef` 类型化标识（builtin:/file: 三处前缀常量收敛）+ `ResourceItem` 统一三弹层目录条目
- `WidgetJson.kt`：settings v4 多态 serde（type 标签 action/knob/wheel/joystick），回归 workspace 模块（模型与 serde 同居，变更编译期可见）
- `WidgetFactory.kt`：新建组件 id/默认几何/默认配置统一入口（替代 5 处构造点）
- `TriggerSender.kt`：sendBinding（绑定解析→逐格连发→反馈回调单事件一次）三合一 + sendHeldKeys
- `WidgetCapabilities.kt`：isEnabled/label 收敛替代 5 个私有函数
- `SchemeLibrary.kt`：方案库状态机（schemes/activeId/draft + 全部生命周期 + 上限保护）自 SettingsStore 迁入，persist 经 onPersist 回调接线

**UI 层**：WorkspaceScreen 1361→~490 行编排层；新文件 `CanvasNode`（定位/选中/拖动 modifier ×4 收敛 + rememberSnapBack ×3 回弹样板）/`WorkspaceButton`/`EditToolbar`（数据驱动 ToolbarEntry 列表，16 参收敛）/`AddWidgetPicker`（含 KeyPickList）/`WidgetSheetHost`（六弹层状态统一为 WidgetSheet sealed 单状态）/`SheetsCommon`（SheetDialog/QuantizedSlider/ClearOptionRow/ResourceOptionRow/rememberImportAction/KeyPickPane 六共用件）/`TextInputSheet`/`SaveAsDialog`/`SchemeManagementSheet`/`CustomKeyEditor`（HotkeyEditorDialog+HotkeyKeyCatalog 迁入，feature/hotkeys 模块退役）

**app 层**：`WorkspacePorts`（SchemeEditorPort/CustomKeyPort/SoundPort/IconPort/VibePort 端口接口，WorkspaceScreen 30 参→12 参 5 端口；app MainActivity 就地匿名对象装配）；SettingsStore 636→~300 行（serde/生命周期删除）；`CustomResourceStore` 归一三播放器文件级共性（~60 行×3）；SettingsScreen 独立文件；MainActivity 953→~590 行

### C. 扩展成本对比（重构验收标准）

| 场景 | 重构前 | 重构后 |
| --- | --- | --- |
| 加反馈通道（如灯光） | 9–12 处跨 2 模块 | ~5 处：TriggerFeedback 加字段 + Port + PickSheet（共用件）+ serde feedback 加键 + EditToolbar 一行 |
| 加画布组件 | 9–12 处含 5 处镜像分支 | ~6 处由类型系统引导（漏一处即编译错）：CanvasWidget 子类 + serde 分支 + WidgetFactory + 渲染文件 + EditToolbar entry + picker 行 |

### D. settings.json v4 格式要点

- 顶层键不变（version/touchpad/customHotkeys/soundEnabled/soundVolume/vibrationEnabled/vibrationIntensity/activeSchemeId/schemes）；`schemes[].buttons` → `schemes[].widgets`，按钮对象多态：`{"type":"action","trigger":{"preset":1}|{"custom":id}|null,"icon":tag,"feedback":{sound,soundGain,vibration,vibeGain}}` / `{"type":"knob","config":{step,cw,ccw}}` / `{"type":"wheel",...}` / `{"type":"joystick","config":{deadZone,up,down,left,right,center}}`，几何统一 `rect:{x,y,w,h}`
- version≠4 → 整体重置出厂（不迁移）；serde 畸形条目跳过+钳制语义沿用
- ⚠ org.json 在 android library 的 JVM 单测中不可 mock——WorkspaceJson 的测试放 workspace androidTest（先例=app VibrationPlayerTest）

### E. 验证

- JVM：workspace 158 例（+新增 HotkeyBinding/TriggerFeedback/TriggerSender/WidgetCapabilities/SchemeLibrary 共 50 例，含方案生命周期盲区补齐）+ 协议 17 例 = **175 例全绿**
- androidTest（真机 Xiaomi Pad 5 Pro / M2105K81AC / API 30）：**workspace 68/68 全绿**（fixture 全量适配新模型，testTag 与行为断言不变，1m54s）+ app 30 例 + touchpad 3 例（结果见 §7 结论行）
- 真机 E2E：v4 直写渲染/触发/编辑落盘/重启恢复/v3 旧文件重置路径（遗留人工项见 §7）

### F. 新经验（并入 任务继承.md §5）

- **#47 sealed interface 嵌套类名遮蔽**：`WidgetSheet` 内定义嵌套 data class `KnobConfig(val config: KnobConfig)` 时，属性类型 `KnobConfig` 递归解析到嵌套类自身（作用域遮蔽）而非顶层模型类——嵌套类命名不得与要引用的外层类型重名（改 Knob/Wheel/Joystick 解决）
- **#48 sealed interface 无 copy**：data class 的 copy 只在具体子类上，接口类型变量"换矩形"需 per-type when helper（SchemeOps.withRect 模式）；同理"改某字段跨多子类"用 `when (w) { is Action -> copy(...) ... }` exhaustive 收敛

## 0.19.0 附录：添加组件流程与界面现代化（纯安卓端，零协议/蓝牙/PC/settings 格式变更）

> 分支 `feature/add-flow` 六阶段提交（P1 智能落位+换绑操作 / P2 缩放手柄+工具栏瘦身 / P3 统一属性面板 / P4 picker 视觉升级 / P5 androidTest 迁移+真机回归 / 热修）。设计四决策经用户确认：**先放置后配置（统一六类创建时序）+ 工具栏入口不变 + 缩放手柄&统一属性面板 + 保持居中对话框（内容升级）**。

### A. 新流程（动因 → 方案）

动因四痛点：①时序不一致（预置/自定义/文本点选即落位、旋钮/滚轮/摇杆要弹层确认制）；②落位不直观（错位默认点，用户自己找自己拖）；③属性编辑分散（宽/高滑杆挤工具栏第二行、图标/音效/震动/类型设置散装入口）；④picker 纯文字无预览。

**统一创建时序（先放置后配置）**：六类组件点选即以默认配置经 `WidgetFactory` 创建（滚轮 0.10×0.30/摇杆 0.12×0.20/其余 0.10×0.14 默认尺寸保留）→ **智能落位**（`WorkspaceGeometry.findDropPosition`：0.04 步进候选网格按距画布中心距离排序，首个与全部占用矩形[组件+触摸板]留 0.01 间隙不重叠的位置；画布无空位回退 0.10.0 错位公式）→ 自动选中 → **旋钮/滚轮/摇杆自动弹出属性面板（预填默认值可改可关）**，点按/文本落位即用。`onAddKnob/onAddWheel/onAddJoystick` 三回调退役，`WidgetSheet.Knob/Wheel/Joystick(editingId=null)` 创建路径退役。

**画布缩放手柄（`ResizeHandleOverlay`）**：选中对象（组件+触摸板统一）矩形右下角 48dp 触摸目标/14dp tertiary 圆点，拖动实时 `resizeWidget(id, newW=current.w+dx/canvasW, newH=…)`（左上角锚定+上下限钳制沿用）；手柄 pointerInput 消费事件，组件 detectDragGestures 的 unconsumed 语义天然不重复响应（经验 #33 同源）；手柄中心=角点、越出画布边收回画布内（防劫持工具栏触摸）。宽/高滑杆与形状 chips（工具栏行）退役——形状移入属性面板。

**统一属性面板（`WidgetPropertySheet`）**：工具栏「属性」单入口（选中非触摸板对象时显示），按类型分组**实时回写草稿**（无确认按钮，「完成」仅关闭）：Action(有绑定)=按键换绑[KeyPickPane，placedKeys 排除自身]/形状/图标/音效/震动；Action(文本)=图标；Knob=灵敏度+顺/逆绑定+音效/震动；Wheel=朝向+灵敏度+正/负绑定+音效/震动；Joystick=死区+五向单键绑定。资源选择（选键/图标/音效/震动）为**同弹层内切 pane**（经验 #36，PropertyPane sealed 状态机：Main/BindingPick/JoystickPick/IconPick/SoundPick/VibePick，内切态点外部/返回键先回主面板）。三张 ConfigSheet 与三张 PickSheet **文件退役**（内容迁入 Sections/Panes，testTag 值全部保留；确认制→实时回写，sound/icon/vibe_save_btn 随之退役）；`WidgetSheet` 六变体收敛单 `Property(widgetId)`；交互从「保存确认」改「即改即所见」。

**picker 视觉升级**：「点按按键」区=预置 11 键+自定义 FilterChip FlowRow 网格（已放置/不支持灰显+状态尾注）+新建自定义入口；「功能组件」区=文本/旋钮/滚轮/摇杆**迷你预览卡**（与画布渲染同源防视觉漂移：KnobWidget/WheelWidget/JoystickWidget/WorkspaceButton 抽出 `drawKnobFace`/`drawWheelFace`/`drawJoystickFace`/`buttonChrome`+`buttonFaceColors` 共用，预览纯视觉无手势层）；**组件数达 `MAX_WIDGETS_PER_SCHEME=27` 全区禁用+「已达上限」**（堵 normalizeScheme 静默截断的数据丢失口）；文案「＋添加按键」→「＋添加组件」。`SchemeOps.withTrigger(id, binding)` 新增（Action 换绑定点操作，文本/手势组件守卫）。

### B. 真机 E2E 发现与热修

- **资源 pane「返回」被滚出视口**（真机实测）：音量组件音量滑杆拖动出现「跟随全局」按钮后，pane 内容超 560dp 滚动上限，底部「返回」滚出视口（uiautomator 确认不可见）——按 0.16.0「关键操作不进裁剪区」经验将三个资源 pane 的返回按钮**置顶恒可见**（编辑器视图保持底部行）
- **MIUI 右缘死区扩展**：编辑工具栏「保存」按钮中心 x≈2456（距右缘 104px）input tap/swipe 均无响应，x=2430 可达——自动化右缘按钮一律左移取点（并入经验 #31 右缘版）

### C. 验证

- JVM：workspace 173 例（+14：findDropPosition 8+withTrigger 6）全绿
- androidTest（真机 Pad 5 Pro）：**workspace 72/72**（21 例适配实时回写/内切 pane 流程+4 例新增[属性面板换绑与形状/picker 上限全禁用/缩放手柄改宽高×2/旋钮滚轮摇杆放置断言智能落位+自动弹面板]）+ app 30 + touchpad 3 = **105/105 全绿**
- 真机 E2E（adb 驱动+Agent 联调）：picker chips+预览卡渲染 ✓；音量+ 点选即落位（rect 0.44,0.40=智能落位）+自动选中 ✓；手柄拖拽放大（左上角锚定）✓；属性面板分组/音效选叮实时回写（面板回显「叮」）✓；旋钮放置自动弹面板（灵敏度/顺逆行在）✓；settings.json v4 落盘精确（sound=builtin:ding+knob 避让落位 0.56,0.40）✓；force-stop 重启恢复 ✓；点按音量+ → PC `HOTKEY presetId=1 (vk=0xAF)` ✓；触摸板滑动吞吐 4 move/s+点按左键 ✓（链路零影响）
- 人工复核遗留：缩放手柄与组件拖动的误触率（真实手指）、预览卡观感（横竖屏）、旋钮/滚轮自动弹面板的打断感、27 组件满配 picker 滚动、属性面板实时回写在低端机的重组频率

### D. 新经验（并入 任务继承.md §5）

- **#49 弹层底部关键操作会被滚动上限裁剪**：560dp 限高滚动列中，内容随交互动态增高（如「跟随全局」按钮出现）会把底部按钮滚出视口——关键操作（返回/保存/删除）置顶恒可见（0.16.0 删除行置顶经验的一般化）
- **#50 adb 截图经工具显示会被缩放**：Read 工具展示 screencap PNG 时按宽 2000 缩放（Pad 5 Pro 2560→×0.78），直接目测坐标注入会整体偏移 1.28 倍——真机自动化一律以 PNG 真实尺寸（`wm size` 或 PNG 头）+ uiautomator dump bounds 为准，目测坐标只做粗定位

## 0.20.0 附录：触摸板组件视觉改版（拟真触控板质感，纯静态零行为变更）

> 分支 `feature/touchpad-visual` 单提交。设计三决策经用户确认：**拟真触控板质感 + 不加交互反馈（纯静态）+ 编辑态保持纯边框**。动因：触摸板是画布上视觉最老旧组件（0.10.0 起素面 surfaceVariant 圆角矩形），与 0.19.0 现代化后其他组件观感落差明显。

### A. 改动内容（唯一文件 TouchpadGestureArea.kt）

- **`TouchpadPalette`**（私有 data class，组合作用域读 `MaterialTheme.colorScheme` 后传 DrawScope，同 workspace `JoystickPalette` 先例/经验 #42）：顶部内凹阴影 `Black 13%`、底部受光高光 `White 34%`、点阵 `onSurfaceVariant 15%`、内嵌细环 `outline 28%`、光标印 `onSurfaceVariant 14%`（App 无参 MaterialTheme 恒亮色，alpha 叠加换主题稳健）
- **`drawTouchpadFace`**（私有 DrawScope 扩展，纯静态无状态读取=仅首次绘制零逐帧开销）四层次叠在 surfaceVariant 底色上：①内凹浮雕（verticalGradient 顶影→透明→透明→底光）②细密点阵（11dp 间距/0.9dp 半径）③内嵌细环（1.5dp 内缩 1dp 描边，与 clip 16dp 同心——圆角常量 `FACE_CORNER_DP` 同文件共用防漂移）④中央光标印（经典指针箭头 Path 22dp 高）
- 组装 `.testTag().clip().background().drawBehind{face}.then(手势层)`；编辑态（enabled=false）同样渲染静态面
- **零改动**：手势逻辑（gestureLoop/sendMove/常量）、TOUCH_AREA_TAG、公开 API、WorkspaceScreen（提示文字/编辑覆盖层/16dp）、协议/蓝牙/PC/settings

### B. 验证

- 编译 assembleDebug ✓；真机视觉确认（Pad 5 Pro 截图）：运行态默认方案=浮雕+点阵+细环+光标印齐备且克制（v1→v2 加强浮雕对比迭代一轮，基线 `tools/tp_baseline3.png` vs `tools/tp_v2.png`）、编辑态纹理与描边共存 ✓
- androidTest 全量回归（真机）：**touchpad 3/3 + workspace 73/73 + app 30/30 = 106/106 全绿**（手势语义零影响）
- 真机 E2E：触摸板滑动→PC 吞吐 4 move/s、按压式点按→PC `BUTTON btn=0 action=0/1`（左键 down/up 对）——链路零影响 ✓
- 人工复核遗留：真实手指滑动时的纹理观感（点阵密度/浮雕强度是否干扰指针操作）、暗色系统下被系统强制深色时的对比度（App 恒亮色主题不受影响，仅理论项）

### C. 测试设备数据说明

androidTest 运行自身会卸载被测 App（AGP connectedAndroidTest 常规行为）→ 重装后 settings.json 恢复出厂（Pad 5 Pro 测试机上此前测试遗留的自定义方案随之清除，与本机历次 androidTest 回归同性质；正式设备不受影响——数据在各自设备本地）。

## 0.20.1 附录：触摸板视觉迭代——黑色拟物风（纯视觉零行为变更）

> 用户参照绘王（HUION）数位板产品图提出：黑色拟物风格、保留内部网格点、移除中间光标。分支 `feature/touchpad-visual-black` 单提交（versionCode 29）。

### A. 改动内容

- **TouchpadGestureArea.kt**（唯一视觉源）：
  - 炭黑机身底色 `#212226`（拟物风定值，不随主题变化，替代 surfaceVariant）
  - 内凹浮雕保留：顶缘内凹阴影 `Black 28%`（0→10% 高衰减）+ 底缘受光高光 `White 20%`（88%→底渐亮，数位板底缘 chamfer 受光观感）
  - 点阵纹理保留改浅色：`White 10%`（深底上低透明度），间距/半径不变（11dp/0.9dp）
  - **四角取景角标**新增：`White 38%` L 形圆头两臂（16dp 内缩/11dp 臂长/2dp 线宽）=数位板有效区标记语义
  - **内嵌细环 + 中央光标印整体退役**（参考图无此二者），`TouchpadPalette` 五字段收敛为四（shadowTop/rimBottom/dot/bracket），Path/Stroke/CornerRadius/Size/MaterialTheme import 随之清理
- **WorkspaceScreen.kt 连带修**：运行态手势提示文字 `onSurface 45%`（深灰）→ `White 45%`——触摸板改黑底后深灰字不可见
- 零改动：手势逻辑/testTag/公开 API/协议/settings；编辑态覆盖层（纯边框）不动

### B. 验证

- 真机 androidTest 全量回归 **106/106 全绿**（touchpad 3 + workspace 73 + app 30）
- 真机视觉确认（默认方案底部全宽=整块数位板观感）：炭黑机身+四角角标+点阵+底缘受光齐备，提示文字浅色可读；编辑态黑板面与浅色画布对比清晰、纹理与描边共存 ✓（截图 `tools/tp_black_final.png`，v1 `tools/tp_black_v1.png`）
- E2E 抽查：滑动→PC 吞吐 4 move/s、按压式点按→PC `BUTTON btn=0 action=0/1` ✓（链路零影响）
- 人工复核遗留：真实手指滑动时黑板面指纹/油污观感、点阵在强光环境下的可见度

## 0.20.2 附录：触摸板视觉微调——移除底缘白色渐变（纯视觉零行为变更）

> 用户反馈：板面下方的白色受光渐变观感干扰。versionCode 30，单提交。

- **改动**：`drawTouchpadFace` 的 verticalGradient 收敛为顶缘内凹阴影单段（0→10% 高衰减），`rimBottom` 字段退役；炭黑机身/点阵/四角角标/提示文字浅色均不变；手势语义/testTag/API 零改动
- **验证**：真机 androidTest 全量 **106/106 全绿**；终验截图均匀炭黑（`tools/tp_norim_final.png`）；E2E 滑动 4 move/s + 点按 BUTTON down/up ✓
- **新流程实践**：本轮用户已在测试机编辑过方案——回归前先 `run-as cat files/settings.json` 备份、androidTest 卸载重装后经 `adb push /data/local/tmp + run-as cp` 恢复（新装 App 须先启动一次落盘默认 settings 再覆盖，否则 cp 报 No such file；/data/local/tmp 清理须 MSYS_NO_PATHCONV=1 防 Git 路径转换，#21 同款）——androidTest 回归不再必然丢测试机自定义数据

## 0.21.0 附录：快捷键系统引入手柄按键（协议 v1.3 additive，双端）

> 分支 `feature/gamepad-buttons`。设计三决策经用户确认：**ViGEm 虚拟 XInput 手柄注入 + 16 键全量 + 单键逐个放置**（每方案每键一枚去重，同预置键语义）。动因：快捷键系统六类组件触发全部落在键盘/鼠标语义（HOTKEY/HOTKEY_KEYS/KEY），手柄游戏需要真手柄输入（SendInput 无法注入手柄）。

### A. 改动内容

- **协议 v1.3（三同步先行，经验 #6）**：新帧 `GAMEPAD_TAP 0x24 [button:u8]`（值域 1..16 越界双端协议异常）+ caps bit6 `GAMEPAD 0x40`（**动态能力**：仅 ViGEmBus 就绪时置位）+ 16 键枚举表（A/B/X/Y/LB/RB/BACK/START/LS/RS/LT/RT/DPAD×4，0x11–0xFF 预留）+ `test-vectors.json` +2 向量（gamepad_tap_a / gamepad_tap_dpad_right）；预留 0x25 GAMEPAD_BTN（down/up 按住语义，future 不实现）
- **安卓 core/protocol**：`ProtocolConsts.GamepadButton` 表 + `InputEvent.GamepadTap` + `Capabilities.gamepad`（v1.3 additive 缺省 false）+ `StMessage.GamepadTap` + FrameCodec 三分支（encode check / decode ProtocolException）
- **安卓 core/bluetooth**：`RfcommChannel` dispatch + GamepadTap 分支（单帧直发）
- **安卓 feature/workspace**：`HotkeyBinding.Gamepad(buttonId)` 第四种绑定（resolveEvent/isSupported[caps.gamepad+值域]/label/dedupKey="gamepad" to id/fromJsonKeys 值域拒绝）+ `GamepadButtons` 目录（16 键/6 分组/isFaceKey 标记，镜像 WorkspacePresets 模式）+ WidgetJson serde `{"gamepad":N}`（值域外 null→旧版 App 按文本组件显示的前向兼容边界）+ `AddWidgetPicker`「手柄按键」区（GamepadChipGrid 镜像 PresetChipGrid、未接 caps 显示降级提示）+ `KeyPickList` 追加手柄区（旋钮/滚轮方向与 Action 换绑全体系承接）+ `WorkspaceButton` ABXY 标签着 Xbox 惯例色（禁用态回灰显）；**零改动确认**：WidgetCapabilities/TriggerSender/WidgetFactory/SchemeOps.withTrigger 走通用路径，编译器 exhaustive when 兜底
- **PC Core**：ProtocolConsts/Messages/FrameCodec 同步 + `IInputInjector` +`TapGamepad`/`GamepadAvailable`
- **PC Host**：握手 caps 常量拆分 `BaseHandshakeCaps`（--ping/--send 用）+ 实例属性 `HandshakeCaps`（基础位|GAMEPAD 位按 ViGEmBus 就绪叠加）+ `case GamepadTapMessage → Task.Run(TapGamepad)`（线程池，同 HOTKEY 模式）+ 启动手柄状态日志
- **PC Platform.Windows**：新 `ViGEmGamepad`（ViGEmClient 构造期探测=驱动缺失/失败一律 Available=false 静默降级；Xbox360 目标 alloc+显式 Connect+AutoSubmitReport；Tap=down→30ms→up 经锁串行化防连发吞步[经验 #41 同机制]；LT/RT 数字按压=扳机轴 255↔0；映射表 16 键→Xbox360Button/Xbox360Slider 字段）+ WindowsInputInjector 聚合转发 + csproj 引 NuGet `Nefarius.ViGEm.Client 1.21.256`（**原生 ViGEmClient.dll 经 Costura 由包内嵌自动装载，无需单独分发**）

### B. 验证

- JVM：core/protocol 18 例（+2 向量自动覆盖+gamepadTap 往返/越界边界）+ workspace 183 例（+10：HotkeyBinding gamepad 组/TriggerSender 连发与越界/GamepadButtonsTest）全绿
- PC：73/73（+4：GAMEPAD_TAP 全值域往返/解码越界×2/编码越界）；解决方案构建 0 警告
- 真机 androidTest（Pad 5 Pro）：**workspace 80/80（+7：点按发送/caps 未接禁用/旋钮绑手柄键连发/serde 往返/picker 放置与重复禁用/caps 未接降级提示/属性面板换绑手柄键）+ app 30 + touchpad 3 = 113/113 全绿**；回归前备份/恢复测试机 settings（0.20.2 流程，用户自定义数据无损）
- 真机 E2E（Pad 5 Pro + 本机 ViGEmBus）：Agent 启动日志「ViGEm 虚拟 Xbox 360 手柄就绪/握手将含 GAMEPAD 位」→ settings.json 直写默认方案 gamepad A/RT 两键 → 重启恢复渲染（工作台页 dump 见 "A"/"RT" 按钮）→ 点按 → **Agent `GAMEPAD_TAP button=0x01/0x0C` ×10 + XInputGetState 轮询读回：user0 虚拟手柄可见、A=0x1000 脉冲 ×4（每次 ~31ms 保持）、RT=255 拉满 ×1、A 连发 3 次独立脉冲无吞步**（Windows.Gaming/XInput 生态原生识别实证）→ 触摸板滑动吞吐 5 move/s（链路零影响）
- **降级路径**（第一轮实测即天然覆盖）：ViGEmGamepad 构造期异常→Available=false→握手无 bit6，触摸板/快捷键/文本全链路正常（第一轮日志实证），平板手柄区显示「PC 端虚拟手柄不可用（未安装 ViGEmBus 驱动）」
- 人工复核遗留：真实游戏内手柄识别（Steam 大屏幕模式/手柄游戏实测）、ABXY 着色在真实按钮上的观感、多键满配方案、ViGEmBus 未装机器的降级灰显 UI 走查

### C. 新经验（并入 任务继承.md §5）

- **#52 ViGEm 构造期不可读 UserIndex + 虚拟手柄 E2E 用 XInputGetState 轮询**：①`controller.Connect()` 成功后 `UserIndex` 在 XInput 子系统首次上报前访问抛 `Xbox360UserIndexNotReportedException`（挂载成功≠立即可读）——构造期日志不读它、注入不依赖它；②**PC 侧读回断言用 xinput1_4.dll XInputGetState P/Invoke 轮询**（同经验 #42 GetAsyncKeyState 思路：测「状态」而非日志，15ms 采样抓脉冲沿）；③Nefarius.ViGEm.Client NuGet 经 Costura 内嵌 native ViGEmClient.dll（x86+x64），发布产物零额外文件；工厂 `CreateXbox360Controller()` **不自动插拔**须显式 `Connect()`，`AutoSubmitReport` 默认 true（Set* 即提交）；PS5 跑 here-string 脚本必须 CRLF 行尾（LF 文件解析失败，#25 编码坑的行尾版）

## 0.22.0 附录：摇杆组件适配手柄按键——按住式 GAMEPAD_BTN（协议 v1.4 additive，双端）

> 分支 `feature/joystick-gamepad-btn`。设计方案经用户审核批准（含范围决策：按钮绑定与摇杆轴映射都做，轴映射拆 0.23.0 另立版本）。动因：0.21.0 手柄点按绑定承接了 Action/旋钮/滚轮，触发组件仅剩摇杆（五槽位 `Int?` usage + 按住式 KEY 0x20）——手柄游戏需要「推住方向=按住手柄键」语义（TAP 的合成单次点按无法表达蓄力/蹲下）。

### A. 改动内容

- **协议 v1.4（三同步先行）**：兑现 protocol.md 预留位——新帧 `GAMEPAD_BTN 0x25 [button:u8][down:u8]`（down 1=按下/0=抬起，其余值协议错误；button 值域复用 GamepadButton 1..16）+ caps bit7 `GAMEPAD_BTN 0x80`（**与 bit6 同条件动态置位**：ViGEmBus 就绪）+ `test-vectors.json` +2 向量（gamepad_btn_a_down / gamepad_btn_rt_up）；语义=按住式（区别 TAP 合成点按），PC 端跟踪按下集合并断线复位
- **安卓 core/protocol**：`MsgType.GAMEPAD_BTN` + `CapsBits.GAMEPAD_BTN` + `StMessage.GamepadBtn(buttonId, down)` + FrameCodec 编解码（down 值域校验）+ `InputEvent.GamepadBtn` + `Capabilities.gamepadBtn`（additive 缺省 false）
- **安卓 core/bluetooth**：`RfcommChannel` dispatch GamepadBtn 分支（**走单消费者队列保 down/up 顺序**，与 TAP 单帧直发同路径）
- **安卓 feature/workspace 模型层**：新 sealed **`HeldBinding`**（`Key(usage)` / `Gamepad(buttonId)`；isValid/isSupported[toEvent/label]——单键无 caps 门控 KEY v1 核心、手柄键查 gamepadBtn 位；与点按域 HotkeyBinding 刻意分源：按住式只允许单键粒度，宏/键序/预置无意义）+ `JoystickConfig` 五槽位 `Int?`→`HeldBinding?`（出厂 WASD 包装 Key）+ `JoystickMath.holdKeysFor`→`holdBindingsFor`（数据类相等天然支持手柄/单键混排去重）+ `JoystickHoldTracker` 身份泛化（Int→HeldBinding，0↔1 计数语义不变）+ `TriggerSender.sendHeldKeys`→`sendHeld`（目标集先经 isSupported(caps) 过滤再进 tracker——caps 缺位差分自动释放）+ `WidgetCapabilities` Joystick 分支改 isSupported
- **serde（WidgetJson）**：摇杆槽位**双格式解析**——新对象 `{"key":N}|{"gamepad":N}`，**旧 int（0=未绑定）兼容读取升级不重置**（v4 保持 v4 不 bump，先例 0.21.0 additive）；畸形/值域无效置空不丢组件
- **UI（WidgetPropertySheet）**：`JoystickBindingRow` 参数类型化（label 走 HeldBinding.label）+ `JoystickKeyPickList` 追加**「手柄按键（按住式）」区**（16 键 FilterChip 网格 + caps.gamepadBtn 门控降级文案对齐 KeyPickList；GamepadButtons 目录首个全量消费方）+ `PropertyPane.JoystickPick` 回写 HeldBinding
- **运行态**：`JoystickWidget.onHeldKeys` 签名改 `Set<HeldBinding>`（手势/滞回/finally 释放零改动）+ `WorkspaceScreen` 接线传 caps
- **PC Core**：ProtocolConsts/Messages/FrameCodec 同步（BTN down 值域校验）+ `IInputInjector` +`GamepadBtn`/`ReleaseAllGamepad`
- **PC Platform.Windows**：`ViGEmGamepad` 增按下集合 `_held` + `Btn(button, down)`（瞬时注入+集合跟踪，与 Tap **共用一把锁**）+ **Tap 守护**（Tap 抬起后若该按钮正被按住则重新按下——同按钮混绑边界）+ `ReleaseAll()`（含 LT/RT 扳机轴归零）
- **PC Host**：`HandshakeCaps` 叠加 bit7（与 bit6 同条件）+ `case GamepadBtnMessage` **内联处理**（瞬时注入且 down/up 顺序必须保持，与 TAP 的 Task.Run 相反）+ `session.Disconnected` 挂点追加 `ReleaseAllGamepad()`（防卡键/卡扳机，对齐 #42）

### B. 验证

- JVM：core/protocol + workspace 共 **217 例全绿**（+16：gamepadBtn 往返/越界/向量字段断言/capsBit7 掩码、HeldBindingTest 6 例、tracker 混排计数、sendHeld caps 过滤、混绑差分、holdBindingsFor 混排去重）
- PC：**81/81**（+8：GamepadBtn 全值域双态往返/向量字段断言/非法载荷 Theory×3/编码越界）；构建 0 警告；版本 0.22.0
- 真机 androidTest（Pad 5 Pro）：**workspace 87/87（+7：推上 A 按住/斜向混绑先纵后横/仅手柄键缺位禁用/缺位但单键有效手柄路径过滤/serde 旧 int 兼容+新对象往返+畸形置空/属性面板换绑手柄键/选键面板缺位降级）+ app 30 + touchpad 3 = 120/120 全绿**；回归前备份/恢复测试机 settings（0.20.2 流程）
- 真机 E2E（Pad 5 Pro + ViGEmBus，settings 直写摇杆 up={"gamepad":1}/left={"key":26}/right={"key":7}）：**HELLO caps=0xff 实证新位点亮** → 长推上 2500ms → **XInputGetState 读回 A=0x1000 持续按住窗口 ~0.9s → 抬手 0x0000**（Agent 日志 GAMEPAD_BTN DOWN/UP 与读回吻合）→ 长推左 → **GetAsyncKeyState W 按住窗口 1.15s** → 斜推 NE → **GAMEPAD_BTN DOWN 与 KEY 0x07 同毫秒（18.436/18.437）**，A 读回与 D 读回各自成对 → **按住中 force-stop App → kill 后 108ms A 复位**（swipe 仍在进行=断线复位路径 ReleaseAllGamepad 生效，非自然抬手）→ 触摸板滑动 3 move/s（链路零影响）；0.21.0 TAP 路径由 androidTest 全量回归覆盖
- 人工复核遗留：真实游戏内按住手感（蓄力/蹲下类长按）、同按钮 TAP×HOLD 混绑极端场景、ViGEmBus 未装机器的摇杆手柄区降级走查

### C. 新经验（并入 任务继承.md §5）

- **#53 E2E 长推手势的时序账要按死区跨越算 + 状态复位断言要「杀在按住中」**：①`input swipe` 长推的按键 down 时刻=**死区跨越时刻**（死区半径/推距×时长），杀 App 类断言必须让跨越早于杀点（推距拉大缩短跨越时间），否则 A 从未按下、测试白跑（本轮三次翻车：杀点早于跨越/`sleep 2 + 1.8` 笔误/swipe 未后台化）；②force-stop 后 App 回连接页且方案朝向锁释放——重启后必须重新导航+重新 screencap 定位（旋转/页面全变）；③断线复位断言的证据是「kill 时刻 vs 抬起时刻」差（本轮 108ms<200ms）且 swipe 仍在进行（排除自然抬手）；④GetAsyncKeyState/XInput 轮询器要盯**实际绑定的键**（NE=上+右绑 D 时盯 VK 0x44 而非 W）

## 0.23.0 附录：摇杆组件轴映射——虚拟手柄左摇杆（协议 v1.5 additive，双端）

> 分支 `feature/joystick-gamepad-axis`。0.22.0 批准设计的第二阶段：手机摇杆连续偏移映射虚拟手柄左摇杆轴模拟量（游戏内视角/移动类操控），与按键绑定**模式互斥**（连续量与边沿按键语义不可混用）。

### A. 改动内容

- **协议 v1.5（三同步先行）**：新帧 `GAMEPAD_AXIS 0x26 [x:s16][y:s16]`（XInput sThumbLX/LY 同语义，0=居中、上推 y 为正）+ caps bit8 `GAMEPAD_AXIS 0x100`（与 bit6/7 同条件动态置位）+ `test-vectors.json` +2 向量（gamepad_axis_center / gamepad_axis_ne_full=±23170=32767/√2）；语义=**状态帧**（每帧携带完整当前状态，可安全合并/丢弃旧值——区别于边沿帧）；右摇杆不在此帧范围（0x27–0xFF 预留）
- **安卓 core/bluetooth**：`RfcommChannel` 16ms 合并循环扩展**轴值最新槽位**（pendingAxis 槽位仅保留最新值、与上次已发值相同则跳过——天然限频 ≤62.5 帧/s、丢旧保新、多摇杆并发安全；同 accX/accY 模式）
- **安卓 feature/workspace**：`JoystickOutput`（keys|gamepadAxis 二选互斥，镜像 WheelOrientation 先例）+ `JoystickConfig.output` 字段 + 新纯函数 `joystickAxis(dx,dy,maxR,deadR)`（**死区连续重映射**：模长≤死区→(0,0)；否则 (模长−死区)/(maxR−死区) 钳 0..1 避免死区边缘跳变，方向分量×32767 取整钳 s16、y 取负对齐 XInput；斜推满=分量 32767/√2≈23170）+ `TriggerSender.sendGamepadAxis`（caps.gamepadAxis 守卫+钳制）+ `WidgetCapabilities` Joystick 分支按 output 分流（轴模式查 bit8）+ `JoystickWidget` 双模式手势（轴模式 down/move 逐事件发轴值、finally 恒 (0,0)；hub 内点轴模式恒不亮）+ `WidgetPropertySheet` JoystickSection 顶部**输出模式 FilterChip 二选行**（轴 chip 缺 bit8 禁用+降级文案；轴模式隐藏五绑定行+说明文案切换）+ serde `output` 字段（缺失/非法回退 keys，0.22.0 及更早文件兼容）
- **PC 端**：ProtocolConsts/Messages/FrameCodec 同步（s16 双字段）+ `IInputInjector.GamepadAxis` + `ViGEmGamepad.Axis`（SetAxisValue LeftThumbX/Y+最后轴值跟踪）+ `ReleaseAll` 补轴复位归零（防推杆卡死）+ `AgentHost` HandshakeCaps 叠 bit8 + `case GamepadAxisMessage` **内联执行**（状态帧瞬时注入，不逐帧记日志对齐 MOUSE_MOVE 先例）+ 吞吐日志加「轴 N 帧/s」
- 出厂默认/音效震动域/0.22.0 按键模式路径零改动（additive）

### B. 验证

- JVM：**231 例全绿**（+14：gamepadAxis 往返端值/向量字段断言/capsBit8 掩码、JoystickAxisTest 8 例[死区零/边缘连续/四向满值/斜推满 23170/超界钳制/非法半径/半程重映射]、sendGamepadAxis 门控与钳制、output normalized 回退）
- PC：**85/85**（+4：GamepadAxis 往返端值/向量字段断言）；构建 0 警告；版本 0.23.0
- 真机 androidTest（Pad 5 Pro）：**127/127**（workspace 94 含 7 新例：轴推上/死区恒零/斜推符号/缺位禁用/output serde/面板切模式/轴 chip 降级）；回归前备份/恢复测试机 settings
- 真机 E2E（Pad 5 Pro + ViGEmBus，settings 直写 output:"gamepadAxis"）：**HELLO caps=0x1ff 实证 bit8 点亮** → 推上 0.85×半径 → **XInputGetState 轮询读回 sThumbLY 峰值 25901（理论重映射 26147，-0.9% 吻合）、sThumbLX=0**（上推 y 正向=发送端 -dy 对齐 XInput 实证）→ 45° 斜推 0.99×半径 → **LX/LY 同步爬升至 22595/22693（理论分量 22594，+0.04% 精确吻合）** → 死区内短推 → **零轴帧**（死区内恒 (0,0) 被发送侧同值跳过=零冗余设计行为证据）→ 三段抬手均见回中帧 (0,0) → **按住中 force-stop App → kill 后 120ms 轴复位 15190→0**（ReleaseAllGamepad 轴复位路径，swipe 仍在进行）→ 吞吐日志「轴 7-8 帧/s」（16ms 限频+同值跳过工作）→ 触摸板滑动 6 move/s（链路零影响）
- 人工复核遗留：游戏内左摇杆真实手感（视角灵敏度/移动线性度）、轴+按键双摇杆满配、未装驱动 PC 的轴 chip 灰显走查

### C. 新经验（并入 任务继承.md §5 #53 追加）

- ⑤**长轮询器输出重定向文件而非 pipe head**——`ps1 | head -N` 在轮询器继续跑时 pipe 提前关闭丢后半日志（本轮推满/回中帧全丢），`> 文件` 全量落盘后解析；⑥**多次 force-stop 后设备注入点击普遍丢失**（抽屉项/页面按钮 tap 与按压式 swipe 连续无效）——`am start --ez auto_touchpad true` 直达触摸板页是唯一可靠路径（force-stop 先行，#20 不生效陷阱的反向利用）

## 0.24.0 附录：画布任务栏组件——PC 任务栏镜像图标 dock（协议 v1.6 additive，双端）

> 分支 `feature/taskbar-widget`。设计方案经用户审核批准（含三决策：**仿真任务栏单击**[未在前台→激活/还原、已在前台→最小化、长按=关闭]、**含固定但未运行应用**[点击启动]、**关闭需手机端二次确认**）。项目首个「PC 状态→手机展示」类画布组件：PC 端把当前任务栏（运行窗口+固定项）映射为快照推送，手机渲染图标 dock 并回发动作。

### A. 改动内容

- **协议 v1.6（三同步先行）**：新帧家族 `TASKBAR_* 0x27–0x2A`——`TASKBAR_SYNC 0x27`（PC→手机，`[count:u8][item×(id:u64][state:u8][iconId:16B][titleLen:u8][title UTF-8≤60B]]`，**全量快照语义**，count≤32 越界断连）+ `TASKBAR_ACTION 0x28`（手机→PC，`[id:u64][action:u8]` 1=ACTIVATE 2=CLOSE 3=LAUNCH，PC 校验 id∈快照集合防陈旧误操作）+ `TASKBAR_ICON_REQ 0x29`（手机→PC，16B hash，**拉取模式**）+ `TASKBAR_ICON 0x2A`（PC→手机，`[iconId:16B][flags FIN][data≤4079B]` PNG 分帧，PC 端内联应答保证不交错）+ caps bit9 `TASKBAR 0x200`（**静态位**，shell 枚举无外部依赖，并入 BaseHandshakeCaps；握手 caps 0x1ff→0x3ff）+ id 双语义（运行窗口=HWND；固定项=.lnk 路径 MD5 前 8B 稳定 id）+ iconId=MD5(小写规范化 exe 路径或 AUMID) 16B（双端 32 位小写 hex 为缓存键，跨会话稳定）+ `test-vectors.json` +9 向量；0x2B–0x2F 改为 gamepad 家族预留（0x27 起让给 TASKBAR）
- **安卓 core/protocol**：4 个 StMessage + TaskbarApp 值类型 + FrameCodec 三处 when（SYNC 组包/解包+16B↔hex 转换+state/action 值域校验）+ `Capabilities.taskbar` + `InputEvent.TaskbarAction/TaskbarIconRequest`
- **安卓 core/bluetooth**：`RfcommChannel.dispatch` 两新臂直入 UNLIMITED FIFO（点击/REQ 低频，与点按同路径）
- **安卓 feature/workspace**：新 `CanvasWidget.Taskbar` 子类（零配置，**dedupKey=("taskbar",0)=每方案至多一个**同文本哨兵）+ `TaskbarWidget`（运行态图标 dock：格子自适应 28–56dp 超宽横向滚动、前台=底部指示条/最小化 alpha 0.5/固定未运行=无指示条、图标 miss=占位圆+标题首字、点按=ACTIVATE/LAUNCH、**长按=关闭确认 AlertDialog**[显示窗口 title，0.24.0 用户决策]、编辑态纯边框+「任务栏」标签）+ `TaskbarPort`（第 6 能力域端口：items/supported/resolveIcon/sendAction）+ `WidgetFactory.taskbar`（默认 0.72×0.12 智能落位）+ picker「任务栏」行+PreviewCard（已放置/不支持灰显）+ WidgetPropertySheet TaskbarSection（形状+说明）+ SchemeOps/WorkspaceGeometry/WidgetJson 全域补臂（**settings v4 不 bump**：旧 APK 未知 type 静默跳过已验证）
- **安卓 app**：`TaskbarIconStore`（filesDir/taskbar_icons/<32hex>.png 磁盘缓存+LruCache+**5s 重试窗去重发 REQ**[丢帧/断线自愈]+LRU 64 文件清理+run-as 直拷注入）+ `SessionController` taskbarItems 状态（SYNC 整体替换/断线清空）+ TASKBAR_ICON 按 iconId 分组累积到 FIN + `SimpleTouchApp` 装配 REQ 回调 + `MainActivity` TaskbarPort 匿名装配
- **PC Core**：4 个 ProtocolMessage + TaskbarItemInfo + FrameCodec 三处 switch + `TaskbarSnapshot`（HasChanged 纯 diff[含顺序=dock 渲染序]/TruncateTitle 码点截断[emoji 代理对不拆半]/ComputeIconId/StableItemId）+ caps bit9
- **PC Platform.Windows**：新 `WindowsTaskbarService`（clipboard-poll 先例 1s 轮询）——EnumWindows 过滤（visible+无 owner+非 toolwindow+非 cloaked[DWMWA]+非空标题+排除 Shell_TrayWnd/Progman/WorkerW/CoreWindow 类）→ exe 路径（QueryFullProcessImageName）/UWP AUMID（GetApplicationUserModelId+**ApplicationFrameWindow 子窗口 pid 解析**防 ApplicationFrameHost 假身份）→ 固定项 `%APPDATA%\...\User Pinned\TaskBar\*.lnk`（IShellLink GetIDList→**SHGetPathFromIDListW 纯 P/Invoke**+IPropertyStore 读 AppUserModel.ID best-effort）→ **pinned 序匹配合并**（exe/AUMID 匹配上的在 pinned 位次展示窗口项，未匹配展示 pinned 项）→ diff 变化才发 SYNC → 动作（ACTIVATE=前台→SW_MINIMIZE/minimized→SW_RESTORE+SetForegroundWindow+**AttachThreadInput 前台锁解法**；CLOSE=PostMessage WM_CLOSE；LAUNCH=ShellExecute .lnk）→ 图标提取（**IShellItemImageFactory.GetImage 64×64 ICONONLY**→**GetDIBits→GdipCreateBitmapFromScan0(PARGB)→GDI+ PNG 编码**[GdipCreateBitmapFromHBITMAP 对 32bpp alpha DIB 恒 InvalidParameter 的经典缺陷规避]）→ 固定项解析 **30s 降频缓存**（COM shell 调用偶发阻塞防护）
- **PC Host**：BaseHandshakeCaps|bit9 + `_taskbar` 服务接线（SnapshotChanged→SendAsync / OnSessionStarted 清基线重发 / OnSessionEnded 清目标表）+ `case TaskbarActionMessage`（内联）+ `case TaskbarIconRequestMessage`（内联应答+分帧 `SendTaskbarIcon`）+ E2E grep 日志（`TASKBAR_SYNC count=N`/`TASKBAR_ACTION id=0x… action=…`/`TASKBAR_ICON req=… bytes=N`）
- 版本：双端 0.24.0（android versionCode 34；PC Agent+Ui csproj——顺带补齐 Ui 落后两个版本的洞）；PC 侧 hash→identity 映射表随快照维护（协议只传 hash，REQ 应答经会话内映射还原身份串）

### B. 验证

- JVM：**241 例全绿**（+10：WidgetCapabilitiesTest 任务栏门控/标签/无反馈域 +1，core:protocol 向量理论自动扩展 +9）
- PC：**104/104**（+19：TASKBAR 4 消息往返与负例[count>32/action 越界/state 越界/icon 超限]+TaskbarSnapshot 4 例[diff 增删/状态/顺序/无变化+码点截断 emoji 不拆半+iconId 小写归一+稳定 id]）+ **9 条新向量双端逐字节往返**；构建 0 警告；版本 0.24.0
- 真机 androidTest（Pad 5 Pro）：**141/141 全绿**（workspace 104 含 10 新例：serde 往返+未知 type 跳过/dedupKey 单实例/运行态点按 ACTIVATE/pinned 点按 LAUNCH/长按确认弹层→CLOSE/长按取消不发/caps 缺失灰显/断线「未连接」提示/picker 放置+二次灰显/picker caps 降级；app 34 含 4 新例 TaskbarIconStoreTest：到货落盘解码+miss REQ 回调+5s 去重+直拷 refresh）；touchpad 3；回归前备份/恢复测试机 settings
- 真机 E2E（Pad 5 Pro + Win10 21H2 真实桌面）：**Step 0 spike 先行**（PowerShell EnumWindows 探针实证派生 shell 可见 17 个真实窗口+IsIconic/GetForegroundWindow 正常）→ settings 直写 taskbar 组件（备份/恢复）→ **TASKBAR_SYNC count=21 实证**（真实桌面 21 条目推送）→ 手机 dock 渲染 **19 个真实应用图标**（Chrome/VS Code/Edge/资源管理器/cmd 等可辨识+前台指示条+最小化变暗）→ **图标拉取链路 REQ×21→PNG 分帧回传全通**（首次占位圆→图标替换）→ **LAUNCH**：点 cmd 固定项→`action=LAUNCH`→1s 内 `SYNC 20→21`（cmd 窗口出现、pinned 项被窗口项替换）→ **ACTIVATE/MINIMIZE 切换**：点前台 VS Code[管理员]窗口→`action=ACTIVATE`→fg 转移（SW_MINIMIZE 生效）；再点→**SW_RESTORE+SetForegroundWindow 拉回前台**（fg=0x7C0680 回归，AttachThreadInput 前台锁解法对提权窗口实测有效）→ **长按关闭**：长按图标→「确定关闭『音量合成器-扬声器 (Realtek)』吗?」确认弹层（真实窗口标题）→ 点关闭→`action=CLOSE`→**SndVol 进程退出**→ **图标缓存**：杀 App 重连后 0 个 REQ（磁盘缓存命中）→ 触摸板回归 11 move/s（链路零影响）
- 人工复核遗留：**COM shell 调用偶发阻塞根因**（本轮实测一次 taskbar-poll 线程挂死于 COM 调用——已用 pinned 30s 降频缓存缓解+单轮耗时告警，长时间稳定性待观察）、提权窗口 CLOSE 的 UIPI 行为（WM_CLOSE 跨完整性级别静默丢弃可能）、UWP pinned AUMID 匹配命中率（Control Panel/File Explorer 类特殊 pin 的 target 为 null → 恒显示 pinned 态）、图标清晰度（64×64 → 28–56dp 格子）、确认弹层观感、多显示器场景

### C. 新经验（并入 任务继承.md §5 #54）

- ①**COM 接口字符串出参默认 marshal 踩坑双连**：IShellLinkW.GetPath 的 `[Out] char[]` 在 COM 接口方法里默认走 SafeArray marshaler → **CLR FailFast 0x80131506 崩进程**（P/Invoke 里 char[] 默认 LPArray 不炸，仅 COM 接口）；改 StringBuilder+LPWStr 后字符串被 **ANSI 字节错位解码成乱码**（"C:\Windows..." 每两字节一汉字）——IShellLink 系列**一律绕开字符串出参**：GetIDList→SHGetPathFromIDListW（纯 P/Invoke）。②**GDI+ 经典缺陷**：GdipCreateBitmapFromHBITMAP 对 32bpp 带 alpha 的 DIB section（IShellItemImageFactory.GetImage 的产物）恒返回 InvalidParameter——**GetDIBits 取像素→GdipCreateBitmapFromScan0(PARGB)→GdipSaveImageToStream** 才是正路。③**IShellItemImageFactory 的 IID 以本机 SDK idl 为准**（shobjidl_core.idl：bcc18b79-ba16-442f-**80c4**-8a59c30c463b——凭记忆写尾段必错，QI 恒 E_NOINTERFACE 且注册表 HKCR\Interface 无此键可自查）。④**COM shell 调用（SHCreateItemFromParsingName 等）在常驻轮询线程有偶发阻塞风险**（实测单次挂死线程）——**降频缓存**（pinned 30s）+ 单轮耗时告警，勿每秒全量 COM 解析。⑤**ExcludedClasses 之外的坑**：UWP ApplicationFrameWindow 的宿主进程恒为 ApplicationFrameHost.exe（多 frame 共享）——窗口身份须经子窗口（CoreWindow）pid 解析真实 AUMID，否则图标/固定项匹配全错。⑥**z 序即 dock 顺序**：ACTIVATE/MINIMIZE 改变窗口 z 序 → 下轮 SYNC 重排 dock 图标位置——E2E 点按坐标必须每步重新截图定位，不能复用上一步坐标（本轮两次点错目标）。⑦**Android 侧 Compose testTag 不进 uiautomator dump**（testTagsAsResourceId 未开）——画布组件 E2E 定位用截图裁剪放大+像素核对，或读 contentDescription（Image 的 title）。⑧**agent exe 目录 DLL 缺失假象**：`dotnet build` 报成功但旧进程文件锁致拷贝失败（MSB3027 静默吞进 grep）——启动前 `Get-Process SimpleTouch.Agent* | Stop-Process` + ls 验 DLL 存在（#9/#34 强化版）。

## 0.25.0 附录：画布任务栏组件显示配置——图标大小+网格换行+同应用多窗口堆叠（纯安卓端）

> 分支 `feature/taskbar-grid-stack`。设计方案经用户审核批准（四决策：**点击堆叠组=弹窗口列表**[点行=激活，近似 Windows 缩略图菜单]、**长按堆叠组=窗口列表弹层**[行尾「关闭」仍走 0.24.0 二次确认]、**堆叠做属性面板开关**[默认开]、**图标大小 24–64dp 默认 40**）。关键结论：PC 端 iconId=MD5(窗口 identity)，同应用多窗口天然同值且快照已带每窗口 id/title/state/z 序——**堆叠分组纯安卓端做，协议 v1.6 与 PC 端零改动**。

### A. 改动内容

- **模型**：`TaskbarConfig`（`iconSizeDp` 24–64 默认 40 + `stack` 默认 true，`normalized()` 钳制，LayoutScheme.kt 同 Knob/Wheel/JoystickConfig 惯例）+ `CanvasWidget.Taskbar` 增 `config` 字段（零配置→显示配置，dedupKey 语义不变）
- **serde（settings v4 可加性，不 bump）**：WidgetJson taskbar 分支写/读 `config` 对象（缺 key/缺对象=出厂默认、iconSize 越界钳制）——旧 APK 未知键忽略、新 APK 读旧文件回默认，双向兼容
- **分组纯函数 `TaskbarStacking.kt`**：`groupTaskbarItems(items, stackEnabled)` 按 iconId 归并（LinkedHashMap 保首现位置=固定项槽位语义保留，组员保持快照原序=PC z 序）；`TaskbarGroup` 值类型（stacked/hasWindow/aggregateState——任一前台=前台样式/全最小化=最小化样式/否则后台）
- **TaskbarWidget 重写**：格子=配置值钳 24–64dp（自适应尺寸退役）；**行数=floor(可视高/行高[cell+5dp])、列数=floor(可视宽/格)**——1 行=单行+横向滚动（0.24.0 行为）、≥2 行=**行主序网格+溢出纵向滚动**；堆叠组=合并一格+右上角计数角标（14dp 圆徽 primary/onPrimary）+指示条按 aggregateState 聚合+contentDescription「… 等 N 个窗口」；堆叠组点按/长按=`TaskbarWindowListDialog`（行=组员 title+状态标签[前台/后台/最小化/固定项]，点行=激活[固定项=LAUNCH]，withClose=长按语义行尾「关闭」→复用 0.24.0 关闭二次确认弹层）；单条目组行为与 0.24.0 完全一致
- **属性面板**：TaskbarSection 增「图标大小」QuantizedSlider（24–64dp step2，实时回写）+「堆叠同应用窗口」Switch；`SchemeOps.withTaskbarConfig`（经 normalized 钳制）；说明文字更新
- **picker 预览卡**：TaskbarPreviewVisual 第二格示意计数角标
- app/core:protocol/core:bluetooth/PC 双端：**零改动**（versionCode 35/versionName 0.25.0 仅版本号）

### B. 验证

- JVM：**workspace 全绿**（新增 TaskbarStackingTest 8 例[归并保序/首现位置/开关关闭平铺/空快照/三种聚合状态/纯固定项组]+SchemeOpsTest withTaskbarConfig 3 例[定点更新/钳制/非目标无操作]）
- 真机 androidTest（Pad 5 Pro）：**148/148 全绿**（workspace 111=104+7 新例：堆叠合并+角标[unmerged 树]/开关关闭平铺/点按堆叠组弹列表+点行激活不发直达动作/长按弹列表+逐窗口关闭走二次确认/网格换行几何断言[y 跨行差>格宽+行内 x 递增]/属性面板滑杆 SetProgress+开关回写/serde config 往返+旧格式默认+越界钳制；app 34+touchpad 3 首轮通过）——**新坑：combinedClickable 合并语义边界内 testTag 仅 unmerged 树可见**（badge 断言需 `useUnmergedTree=true`，首轮 1 例红即此）
- 真机 E2E（Pad 5 Pro + Win10 21H2 真实桌面）：备份/恢复 settings → settings 直写 taskbar（rect 0.8×0.30 + config iconSize=48/stack=true）→ **TASKBAR_SYNC count=16 实证**（3 个 notepad 窗口+真实桌面）→ **网格换行实证**（48dp 格两行 10+2，12 组=16 条目−4 合并精确吻合）→ **堆叠角标实证**（notepad「3」/白鸟GKD「2」/资源管理器「2」，真实图标+前台指示条齐备）→ **点击堆叠组=窗口列表**（「窗口列表（3）」3 行按 z 序+状态标签[前台/后台]，无关闭按钮=点击语义正确）→ **点行激活**：点 note1 行→`TASKBAR_ACTION id=0x81190 action=ACTIVATE`→**PC GetForegroundWindow=0x81190「note1.txt - 记事本」精确一致** → **长按堆叠组=列表带「关闭」**（行序随 z 序更新 note1 居首）→ 点 note2「关闭」→「确定关闭「note2.txt - 记事本」吗？」二次确认 → `action=CLOSE` → **SYNC 16→15+notepad 进程 3→2** → dock 角标 3→2 更新 → **配置生效实证**（改 iconSize=24+stack=false 重启：15 格平铺单行小图标、无角标、notepad×3/GKD×2/资源管理器×2 各自独立成格）→ 触摸板回归 7 move/s（链路零影响）
- 人工复核遗留：堆叠组在 PC z 序变化时组位置随首成员漂移（Windows 任务栏同语义，符合预期）、固定项+同 identity 双 .lnk 罕见场景归并显示（点击列表行 LAUNCH 可用）、角标在小格子（24dp）下占图标比例较大（观感可接受）、网格溢出纵向滚动仅在条目超容量时出现（E2E 未触发，几何断言由 androidTest 覆盖）

### C. 新经验（并入 任务继承.md §5 #55）

- **combinedClickable 合并语义边界内 testTag 仅 unmerged 树可见**：可点击祖先（combinedClickable/clickable）是合并边界，子节点 testTag 在 merged 树被吞——断言须 `onNodeWithTag(tag, useUnmergedTree = true)`（0.24.0 的格子 testTag 挂在可点击节点自身故未踩到，0.25.0 角标挂在子节点首轮即红）
- **connectedAndroidTest 结束后被测 App 可能被整体卸载**（本轮 app 模块跑完 com.simpletouch.app 消失、run-as 报 unknown package）——androidTest 后 E2E 前先 `dumpsys package` 确认版本存在，必要时 `install -r` 重装+重推 settings

## 0.27.0 附录：画布多页——方案内可切换选项卡（类安卓桌面翻页，纯安卓端）

> 分支 `feature/canvas-pages`。设计方案经用户审核批准（三决策：**触摸板每页独立**[页=完整迷你画布，游戏页可满屏组件不放触摸板]、**页点+空白区横滑翻页**[底部页点圆点点按直达+画布空白区横向拖动跟手翻页，命中测试排除触摸板/组件矩形，二者手势零冲突]、**settings v4 不 bump+双格式+双写兼容**[读旧文件自动单页；写单页与 0.26.x 格式逐字段一致；写多页附 pages[] 并镜像第 1 页到旧字段，旧版 App 仍可用第 1 页]）。次级决策：页数上限 4、组件上限 27 改语义为每页、去重域从方案改页（文本/任务栏每页至多一个、预置键同页去重跨页可复用）、组件 id 全方案唯一（跨页取 max）、新页=复制当前页触摸板+空组件、切页清空选中、当前页不持久化（重启回第 1 页）、编辑态长按页点删页（二次确认）。**协议/蓝牙/PC/manifest 零变更。**

### A. 改动内容

- **模型**：新 `CanvasPage(touchpad, widgets)`（页=完整迷你画布）+ `LayoutScheme.pages: List<CanvasPage>`（≥1）——替代旧 touchpad/widgets 平铺字段
- **WorkspaceGeometry**：`MAX_PAGES=4`、`MAX_WIDGETS_PER_SCHEME`→`MAX_WIDGETS_PER_PAGE`（27/页）、`newWidgetId(scheme)` 跨页取 max、`normalizeScheme`=名称截断+逐页 `normalizePage`（钳制/页内 dedupKey 去重/截断）、页数截断+空页兜底
- **SchemeOps 分层**：组件操作本体下沉 `CanvasPage` 扩展（触摸板+组件恰为页级二元结构，机械搬家）；`LayoutScheme` 层同名包装首参 `pageIndex`（编辑态恒作用当前页）+ `withPageAdded(at)`（复制该页触摸板）/`withPageRemoved(index)`（仅剩 1 页拒绝）/`indexOfWidget`；`findWidget` 保持方案级跨页
- **WidgetFactory**：全部工厂方法加 `pageIndex`（落位 occupied=该页组件+触摸板、existingCount=该页数、id 跨页分配）
- **WidgetJson 双格式（v4 不 bump）**：单页写出=0.26.x 格式逐字段一致（无 pages 键，存量文件零扰动）；多页=写 `pages:[{touchpad,widgets}...]`+旧字段镜像 pages[0]（旧版 App 忽略未知键仍渲染第 1 页）；解析有 pages 逐页解析（畸形页跳过、全失效回退旧字段）、无 pages 键按旧格式单页
- **新 CanvasPager.kt**：`CanvasPagerState`（连续页位 position=pageIndex+offset 两状态合成）+ `canvasPageDragGesture`（背景 pointerInput：down 已被消费/命中排除矩形即让位；否则跟踪横向拖动实时 dragTo、消费事件、松手按 0.35 页宽阈值吸附/回弹）——渲染侧 floor/ceil 相邻页 graphicsLayer translationX 跟手，position 仅在层 lambda 内逐帧读取+页对 derivedStateOf（拖动帧零重组）
- **新 PageIndicator.kt**：画布底部居中悬浮 pill（surfaceVariant 底衬+主题色圆点）：运行态仅多页显示（存量单页零变化）；编辑态恒显+行尾「＋」加页；长按圆点=删页请求（AlertDialog 二次确认 `workspace_page_delete_confirm`）；testTag `workspace_page_dot_{i}`/`workspace_page_add`/`workspace_page_indicator`
- **WorkspaceScreen**：页状态 `remember(scheme.id)`+页数钳制+切页清选中；画布内容抽 `CanvasPageContent`（触摸板槽位/提示文字或编辑覆盖层/组件循环/缩放手柄全部以页为源，提示文字在页点悬于其上时 bottom padding 6→26dp 避让）；多页渲染 floor/ceil 相邻页+`key(i)`；`onDraft` 草稿变换统一以最新草稿为基准（pointerInput 陈旧闭包只捕获 rememberUpdatedState 的 State 实例，#51 清单过审）
- **AddWidgetPicker/WidgetPropertySheet/WidgetSheetHost**：atLimit 与「已放置」灰显按当前页 dedupKey 集；属性面板/弹层 op 调用补 pageIndex（机械替换）
- **MainActivity：零改动**（顶栏/朝向锁定/BackHandler/触摸板槽位注入不受影响）；DefaultSchemes 三构造单页包装

### B. 验证

- JVM：**workspace 全绿**（SchemeOpsTest 50 例[43 存量迁页级+7 新例：pageIndex 路由/越界兜底/跨页查找/加页复制触摸板/页上限/删页守卫]+WorkspaceGeometryTest 32 例[28 存量+4 新例：跨页预置键各自保留/每页各自截断/页数截断与空页兜底/跨页 newWidgetId]）
- 真机 androidTest（Pad 5 Pro）：**162/162 全绿**（workspace **122**=111 存量 fixtures 迁 pages 后全过 + 11 新例：单页不显页点/多页页点+点按切页+跨页组件隔离/切页后触发当前页绑定/空白区横滑翻页/触摸板区横滑不翻页/编辑加页复制触摸板/长按页点删页二次确认/切页清空选中/页 serde 三例[单页逐字段一致/多页 pages+镜像往返/旧格式解析+畸形页回退]；app 37+touchpad 3）
- 真机 E2E（Pad 5 Pro + Win10 21H2，设备无自定义 settings 无需备份恢复）：run-as 注入双页 settings（首字符验 `{`，#40 路径）→ 连接后横屏锁定+**双页渲染实证**（页点 pill 2 圆点[第 1 个 primary 高亮]+音量+ 组件+提示文字避让上抬）→ **页点点按切页**（音量− 组件出现+第 2 圆点高亮）→ **页 2 点按→PC `HOTKEY presetId=2 → 音量− (vk=0xB0)` 精确** → **空白区横滑翻页**（向左滑被末页钳制实证+向右滑翻回第 1 页[dot1 高亮]）→ **触摸板区横滑不翻页**（dot 状态不变+吞吐 4 move/s 指针正常）→ **页 1 点按→`HOTKEY presetId=1 → 音量+ (vk=0xAF)`** → **编辑态加页**（页点行尾「＋」→3 页、新页触摸板复制 page0）→ **保存落盘校验**（settings.json pages=3+旧字段镜像 page0+page1 空组件）→ **force-stop 重启恢复**（3 页点渲染+回第 1 页=当前页不持久化设计行为）→ 残留清理（settings 删除回出厂）
- 人工复核遗留：翻页动画手感（240ms 标准减速曲线）、页点与触摸板底部叠放观感/误触率（页点悬于触摸板内，点按消费自身不影响指针，但视觉叠放需真机确认）、MIUI 边缘手势对空白区横滑的影响（本轮从中部起滑无碍，近缘起滑由系统拦截）、双摇杆跨页按住释放（依赖 JoystickWidget finally 语义，未真机专项验证）、页点 pill 亮色主题下观感

### C. 新经验（并入 任务继承.md §5 #59）

- ①**awaitEachGesture 受限作用域的「收尾动画」形态**（#5 复发）：手势块内松手后的吸附/回弹动画（animate/Animatable 等任意 suspend）同样不能调——**收尾一律 `scope.launch { state.settle() }` 移到组合作用域**（rememberCoroutineScope 于 composed{} 内取）；手势块内只做非挂起的实时状态更新（dragTo）
- ②**自定义翻页容器的零重组拖动渲染模式**：连续页位拆成 `pageIndex(mutableIntStateOf)+offset(mutableFloatStateOf)` 合成 position——渲染侧页对（floor/ceil）用 `derivedStateOf`（重组仅页对切换时发生），逐帧位移只在 `graphicsLayer { translationX=(i-position)*canvasW }` 层 lambda 内读（层属性阶段求值）——27 组件画布拖动帧零重组
- ③**Read 显示截图坐标 ≠ PNG 实际坐标（#50 强化）**：显示图按宽缩放（Pad 2560→2000 ×1.28），**读像素取色/注入点一律用 PNG 实际尺寸坐标**——本轮把显示坐标当 PNG 坐标读页点颜色两度读错（读到触摸板黑底）；换算链：显示坐标 ×1.28 → PNG 坐标 → adb 注入与 PIL 取色全用 PNG 系

## 0.32.0 附录：画布完整效果——深色沉浸 + 组件面深色玻璃化（纯安卓端）

> 工作树分支 `feat/0.30.0-clipboard`（与 0.31.0/P0–P5 改动同工作树，本轮未单独提交）。
> 设计依据 `docs/workspace-canvas-visual-plan.md` v1.1；用户决策 D1=改造组件面、D2=编辑按钮
> 实心蓝、D3=API 30 直接改色；D4–D7 按推荐（全宽工具栏/预览跟随/实线选中/归入 0.32.0）。
> **零协议 / 零 PC / 零 settings schema / 零布局几何变更；触摸板拟物面不动。**

### A. 改动内容

- **设计系统（`:core:designsystem`）**：`MiTokens` 新增画布色板（`CanvasCardHi`/`CanvasLine`
  白 8%/`CanvasText` 白 86%/`CanvasTextDim` 白 45%/`CanvasGlass` 78%/`CanvasGlassStrong`
  72%/`CanvasMetalHi`/`CanvasMetalLo`/`CanvasWheelHi·Mid·Lo`）；新 `MiCanvasTheme.kt`
  （`MiCanvasColors` + `staticCompositionLocalOf LocalCanvasColors` + provider）——**只提供
  画布局部色板，不改 MaterialTheme colorScheme**，其他页面/弹层保持 MIUI 浅色。
- **壳层（MainActivity/MiTopBar/MiChip）**：`workspaceActive = effectivePage=="touchpad" &&
  channel!=null`；根 `Box` CanvasBg；`MiTopBar(transparent=true)`（无底/无分隔线、≡/标题
  CanvasText）；方案 chip `MiChipTone.Dark`（白 10% 玻璃底）；「编辑布局」改 `MiButton(Primary)`
  实心蓝；编辑提示 Accent；`LaunchedEffect(workspaceActive, drawerOpen)` +
  `applyWorkspaceSystemBars`（API 30 `statusBarColor`/`navigationBarColor` = CanvasBg +
  `isAppearanceLight*Bars=false`；抽屉打开切白底深图标；原值快照一次，切页/断线/停止监听/
  Activity 销毁恢复）。
- **画布（WorkspaceScreen）**：根 `MiCanvasTheme` + CanvasBg 背景；编辑网格 alpha 0.08→0.05；
  `TouchpadEditOverlay` 选中 Accent 2dp / 未选中白 30%；页点 pill 内边距 8×4、点间距 4dp
  （22dp 命中区与 testTag 不变）。
- **组件面**：
  - `WorkspaceButton`：白 7.5%→3.5% 垂直渐变 + 白 9% 1dp 边 + **CanvasBg 基底**（picker
    预览可读）+ 选中 Accent 2dp；内置矢量图标 Accent（灰显 CanvasTextDim）。
  - `KnobWidget`：白 22% 刻度环 + 金属渐变盘（#33353B→#1E1F23）+ Accent 指针 + 中心白点
    （`drawKnobFace` 入参改 `bodyBrush`/`centerDotColor`）。
  - `WheelWidget`：朝向决定圆柱渐变轴（竖滚轮 horizontal / 横滚轮 vertical）+ 1dp 白 10% 边 +
    内高光/阴影 + 白刻度 + Accent 2.4dp 中央读数线（`drawWheelFace` 入参改 `bodyBrush`）。
  - `JoystickWidget`：CanvasCard 半透明盘 + 1dp 白 10% 细边 + CanvasTextDim 箭头 + Accent
    活动态/跟随点 + hub 1dp 描边（`JoystickPalette` 新增 `hubEdge`）。
  - `TaskbarWidget`：CanvasGlassStrong dock + 白 8% 1dp 边 + 18dp 圆角 + 阴影；固定未运行项
    虚线白 30%；非前台图标 alpha 0.78（最小化 0.5）；前台指示条/堆叠角标 Accent。
  - `ResizeHandle`：白底 + 2.5dp Accent 边 + 阴影。
  - `WidgetPreview`：全部读 `LocalCanvasColors` 同源渲染（deep 预览跟随，D5）。

### B. 验证

- JVM：`./gradlew test --rerun` **全模块全绿**（545）。
- 真机 androidTest（Pad 5 Pro，Android 11）：**179/179 全绿**——workspace **122/122**、
  app **40/40**、clipboard **14/14**、touchpad **3/3**（touchpad 套件最后跑，跑完 App 被
  卸载——#55 复现，已重装并从 `files.tar` 恢复）。
- 真机视觉/行为 E2E（Pad 5 Pro + Win10 21H2）：
  - 进入触摸板（已连接）：整屏 CanvasBg、透明顶栏白字、状态栏/导航栏深色白图标、方案 chip
    深玻璃、编辑布局实心蓝；
  - 抽屉打开：状态栏整条切白 + 深色图标（抽屉白面板可读），关闭后回深色；
  - 切设置页：浅色主题、白色顶栏、状态栏恢复主题默认（灰底白图标）；
  - 编辑态：网格可见、选中轮子 Accent 描边 + 白底蓝边手柄、工具栏深色条/实心蓝保存、
    页点 pill 深色（active 蓝点）；
  - 组件面：滚轮深色圆柱面 + 白刻度 + 蓝读数线；旋钮金属盘 + 蓝指针 + 白中心点；摇杆深玻璃
    细边 + 白箭头 + hub；任务栏 15 项真实图标 dock（Accent 角标 2/3、前台蓝条、固定项虚线、
    非前台 0.78 变暗、圆角 18dp）；
  - picker：深色缩略卡（文本/旋钮/滚轮/摇杆）在浅色弹层上可读；
  - 行为：滚轮上滑 3 格 → PC `HOTKEY presetId=1 → 音量+` ×2（adb swipe 采样略少 1 格，链路
    正常）；停止监听 → 回连接页浅色 + 系统栏恢复；启动监听重连 → 再入触摸板恢复沉浸态并
    可再次触发；临时加入的组件用「取消」/备份还原，未污染用户方案。
- 截图归档：`docs/ui-redesign-shots/p55-canvas-run.png`（运行态）、`p55-canvas-edit.png`（编辑
  网格/工具栏/页点）、`p55-canvas-selection.png`（选中/手柄）、`p55-canvas-picker.png`（深色
  预览）、`p55-canvas-drawer.png`（抽屉 + 白系统栏）、`p55-canvas-components-edit.png` /
  `p55-canvas-components-run.png`（旋钮/摇杆/任务栏 dock 组件面总览）。
- 设备数据：`tools/canvas_p55_backup/`（settings.json 2748B + clipboard-history.json 3045B +
  `files.tar`）；回归前后逐字节 diff 一致。

### C. 新经验（并入 任务继承.md §5 #67）

- 玻璃面（白低 alpha 渐变）叠在浅色弹层上会白字不可见——共用渲染必须在渐变下铺 CanvasBg
  基底；任务栏预览同理。
- Read 显示截图的缩放系数随图/工具变化（本轮 1600×1000=×1.6，非 #50 的 ×1.28）——坐标一律
  以 uiautomator bounds/PNG 实际尺寸为准。
- `adb push` 设备路径需 `MSYS_NO_PATHCONV=1`，否则静默落空、`run-as cp` 报路径不存在。
- 抽屉打开时全宽状态栏切白会在右侧画布上方留下白条（API 30 全宽语义），接受。
- library 模块 androidTest 结束后可能卸载主 App（#55 复现），收尾重装 + 整包恢复 + diff。

## 0.32.0 P5.7 附录：参考稿细节对齐（纯安卓端，2026-11-25 用户指定四项）

> 在 P5.5/P5.6 深色沉浸基础上，逐项对齐 `design/ui-mockup/src/components/canvas/*.vue` 与
> `WorkspaceRun/WorkspaceEdit` 的组件细节。**零协议 / 零 PC / 零 settings schema / 零画布
> 几何变更**（编辑工具栏外层保留 57dp 槽位，进出编辑态组件比例位置不变）。

### A. 改动内容

- **组件细节**
  - Action（`WorkspaceButton`）：文字 SemiBold；玻璃面加 `0 2px 8px 黑28%` 投影（shadow 2dp）；
    方角圆角 10→12dp；选中时组件 1dp 边框转 Accent（外框见下）。
  - 旋钮（`KnobWidget`/`drawKnobFace`）：刻度环改参考稿**虚线内缩环**（r≈86.7%、线宽 11.7%R、
    白 22%、dash 2.67%/8.67%R）；金属盘缩至 70%R + 白 12% 1dp 边 + 白 6% 内环（60%R）；
    指针改短细 Accent 线段（33.3%–56.7%R、线宽 6.7%R）；中心白点 8.3%R。
  - 摇杆（`JoystickWidget`/`drawJoystickFace`）：hub 半径 20%→**40%**、改 `#34363C→#212227`
    渐变 + 白 16% 1dp 边 + **偏移高光**（+11.7%R,-11.7%R，半径 11.7%R；中心键按住时 Accent）；
    箭头改 88.3%→73.3%R / 半宽 10.8%R / 白 60% + 圆头描边；盘边白 12% 1.4dp。
  - 任务栏（`TaskbarWidget`）：堆叠角标 15dp + 2dp CanvasBg 描边环（外 19dp、右上外溢 4dp）；
    固定项虚线 1.4dp；dock 内边距 10×7dp、格距 7dp。
- **选中态**：全组件改参考稿**虚线外框**（新 `CanvasSelection.canvasSelectionFrame`：
  1.6dp Accent、dash 4/3dp、形状由 `Shape.createOutline` 生成、外扩 inset 绘制在 clip 之前）——
  Action inset 7dp、旋钮/摇杆/任务栏/触摸板 3dp、滚轮 6dp；Action/Wheel 边缘同时保留
  Accent 1dp；缩放手柄 14→16dp、中心外落 3dp。
- **页点**（`PageIndicator`）：从画布底部居中移到**右下角**（end 16 / bottom 14）；
  pill 改 `rgba(28,29,34,.6)` 玻璃 + 2dp 阴影 + 8×14 内边距；点 6dp 白55% / 当前 8dp
  Accent + 12dp 光晕；「＋」白75%；18dp 点击格 + 0 间距 → 视觉点距 12dp（testTag 不变）；
  触摸板提示文字移除 26dp 上抬避让（页点已不在其上方）。
- **编辑工具栏**（`EditToolbar`）：全宽深色条 → 参考稿**底部居中浮动胶囊**——外层 57dp
  槽位（画布几何不变）、78% 玻璃底 + 白 8% 1dp 边 + 8dp 阴影；按钮 9×14 / 13sp SemiBold；
  「添加组件」后竖分隔线；保存=实心蓝 + 勾图标（新增 `ic_mi_check`）；顶部编辑按钮改
  `MiButton(compact=true, icon=Edit)`（新增 `ic_mi_edit`）、标题 SemiBold、编辑提示 13sp 600。
- **设计系统**：`MiButton` 增 `compact` 参数；`MiIcons` 增 `Edit`/`Check`；`MiTopBar` 标题
  SemiBold；`MiChip` chevron 16→14dp。

### B. 验证

- JVM：全模块 `./gradlew test --rerun` **全绿**（545）。
- 真机 androidTest（Pad 5 Pro）：**179/179 全绿**——app **40/40**、workspace **122/122**、
  clipboard **14/14**、touchpad **3/3**（顺序：app→clipboard→workspace，最后 touchpad；
  跑完 App 被卸载，已重装并从 `files.tar` 恢复，settings/clipboard 逐字节一致）。
- 真机视觉 E2E（截图 `docs/ui-redesign-shots/p55-canvas-*`）：
  - 运行态：编辑按钮铅笔图标 + 紧凑蓝胶囊；滚轮刻度加长/中央 Accent 读数线；Action 文字
    加粗 + 投影；任务栏宽间距 + 角标描边环 + 固定项虚线；页点位于右下。
  - 编辑态：旋钮虚线刻度环/小金属盘/短指针/白心；摇杆大 hub/短箭头/偏移高光；选中滚轮/
    Action/摇杆均为虚线外框 + Accent 边 + 白底蓝边手柄；底部居中浮动工具栏（添加/删除/
    属性/另存为/取消/保存 + 勾图标）；右下页点 pill。
  - 行为回归：浮动工具栏「添加组件/保存/取消」实际点击成功；保存后任务栏 13 项真实图标
    正常渲染；取消后 settings.json 与备份逐字节一致（未污染用户方案）。
- 截图：`p55-canvas-run.png`、`p55-canvas-edit.png`、`p55-canvas-selection.png`、
  `p55-canvas-action-selected.png`、`p55-canvas-components-edit.png`、
  `p55-canvas-components-run.png`（均为 P5.7 版本）。

### C. 新经验

- **任意形状虚线选中框**：Compose 1.7 的 `DrawScope.drawOutline` 不可用（unresolved）；
  改为 `shape.createOutline(size, layoutDirection, density)` → `Outline.Rounded/Rectangle/
  Generic` 转 `Path` → `drawPath(style = Stroke(pathEffect = dashPathEffect))`。外框必须画在
  组件 `clip` **之前**（`drawWithContent` 的 modifier 放在 clip 前），否则被裁掉。
- **视觉点距 vs 点击区**：参考稿点距 9px，但点需要独立 testTag/点击区——用 18dp 点击格 +
  0 间距得到 12dp 视觉点距（不要用负 spacing，语义边界会重叠）。
- **浮动工具栏保持画布几何**：外层仍占 57dp 高槽位、胶囊在其中居中，避免 overlay 导致
  画布高度变化 → 组件比例坐标漂移。
- **文本语义不丢**：工具栏用自定义 `Row.clickable` 时，`mergeDescendants` 仍让
  `onNodeWithText("＋ 添加组件"/"保存")` 找到可点击节点，既有 androidTest 零改动通过。
- **集中修改参考稿尺寸的比例换算**：mockup 880px 设备宽映射实际 1138dp，组件内部用
  半径比例（而非绝对 dp）才能在任何组件尺寸下保持观感一致。

---

## 0.32.0 附录（摘要）：MIUI 视觉改版与深色主题下的工作台（2026-11-25）

工作台行为/协议/settings v4 均零变更，改动全部在视觉层（详见 `docs/ui-miui-plan.md`
P5/P5.5–P5.7/P6 与 `docs/workspace-canvas-visual-plan.md` v1.2）：

- **深色沉浸外壳**：画布根 `CanvasBg` + 透明顶栏白字 + 状态栏/导航栏反色（抽屉打开时
  跟随抽屉 surface）；`MiCanvasTheme` 局部色板，MaterialTheme 只留字体/形状。
- **画布恒定深色**：P6 深色主题下画布区与浅色主题逐像素观感一致（`MiTokens.Canvas*`
  不随主题）；组件面深色玻璃/金属/圆柱、触摸板黑色拟物面不动。
- **P5.7 细节对齐**：旋钮虚线刻度环/70% 金属盘/短针、摇杆 40% hub/短箭头、Action 字重
  600/方角 12dp、任务栏角标描边、全组件 1.6dp 虚线选中外框、页点右下、编辑工具栏浮动胶囊。
- **回归**：workspace androidTest **122/122**、JVM workspace **230** 全绿；真机 E2E
  （P5.7）编辑/保存/取消、翻页、触发、picker/属性面板全通；P6 浅/深两主题画布截图一致。
- **截图**：`docs/ui-redesign-shots/p5-*.png`、`p55-*.png`、`p6-*-canvas.png`。



---

## 0.34.0 附录（摘要）：画布浅色模式——触摸板与组件适配应用浅色外观（2026-11-25）

用户审核通过 D1–D6：画布跟随应用外观 / 触摸板银白拟物 / 组件白玻璃+浅金属 / 画布底
`#F1F3F7` / 透明顶栏深色文字 / 深色画布保持 0.32.0 观感。零协议、零 PC、零方案数据、
零 settings schema 变更；纯视觉层。

- **主题传播**：`MiTheme` 提供 `LocalMiDarkTheme`；`MiCanvasTheme(dark=...)` 选择
  `MiCanvasColors.of(dark)`；`MiTheme` 内部提供 provider（MainActivity 零包装），顶栏/根背景/
  系统栏/chip 共用；
  默认 `true` 保证独立 androidTest/预览仍为深色基线。
- **色板**：`MiTokens` 新增 `Canvas*Light`；`MiCanvasTheme` 增 chrome/knob/wheel/joystick/
  touchpad 色组。深色值逐字段复用 0.32.0（含 Action/旋钮/滚轮/摇杆/任务栏/工具栏/页点）。
- **触摸板**：浅色=白色机身 + 1dp 黑 8% 边 + 黑 10% 顶缘阴影 + 黑 7% 点阵 + 黑 30% 角标；
  深色=原炭黑拟物面零变化。
- **组件**：Action 白玻璃、旋钮银盘、滚轮银白圆柱、摇杆白盘、任务栏白玻璃 dock；
  picker 预览与画布同源。
- **外壳**：网格/提示/触摸板编辑描边/工具栏/页点 palette 化；透明顶栏前景随色板；
  浅色画布系统栏深图标。
- **验证**：JVM **583/583**；真机 androidTest **185/185**（workspace **123** 新增 1 例
  `lightTheme_rendersCanvasComponentFaces`（MiTheme 浅色 + 真实 TouchpadGestureArea 注入）+
  app 40 + clipboard 14 + audio 5 + touchpad 3）；浅色运行态截图
  `docs/ui-redesign-shots/p6.1-light-canvas-run.png`。

---

## 0.35.0 附录：画布剪贴板组件——历史快捷粘贴（纯安卓端，零协议/PC 变更，2026-11-26）

> 设计：[docs/clipboard-widget-plan.md](clipboard-widget-plan.md) v1.0（D1–D10 用户审核通过）。
> 复用 0.30.0 PC→手机剪贴板历史与 0.31.0 `CLIPBOARD_PASTE`；协议 v1.10 不变，PC Agent/UI、
> manifest、settings 版本均零变更（settings v4 可加性，`type=clipboard` + `config.tap`）。

### A. 落地内容

- **模型**：`CanvasWidget.Clipboard`（第八种画布组件）+ `ClipboardConfig(tapAction)`；
  `dedupKey=("clipboard",0)` 每页至多一个、跨页可各一个；支持形状切换；无反馈域（v1）。
- **组件面** `ClipboardWidget`：玻璃面 + `MiIcons.Clipboard` +「剪贴板 · N 条」+ 最新内容预览
  （文本两行 / 图片尺寸）；粘贴中「正在粘贴到 PC…」；灰显「PC 不支持快捷粘贴」；编辑态固定
  占位；高 < 44dp 或宽 < 120dp 自动单行。
- **交互**：默认点按=打开历史、长按=直接粘贴最新；属性面板可切「直接粘贴最新」（长按=开历史）。
  无历史时两种手势均打开弹层。
- **历史弹层** `ClipboardHistorySheet`：最新在前 +「最新」角标 + 缩略图/链接着色 + 点按=粘贴
  并关闭 + 长按菜单（复制到手机/存相册/删除）+ 发送中/等待 ACK 横幅与取消 + 空态/不可用说明；
  新条目到达且列表在顶部附近时自动回顶。
- **端口**：`ClipboardPort`（历史只读投影/粘贴/复制/存相册/删除/缩略图），app 装配读
  `ClipboardController` 的 SnapshotStateList/Compose 状态；缩略图 LRU（`ThumbnailLoader` 采样解码）。
- **接线**：`WidgetJson`/`WorkspaceGeometry`/`SchemeOps`/`WidgetCapabilities`/`WidgetFactory`/
  `AddWidgetPicker`/`WidgetPreview`/`WidgetPropertySheet`/`WorkspaceScreen`/`MainActivity` 全量；
  `CanvasNode` 增加可选 `onLongClick`，顺带修复 0.19.0 `WorkspaceButton.onLongClick` 未接线
  （自定义键长按编辑）。

### B. 自动化验证

| 项 | 结果 |
| --- | --- |
| workspace JVM | **241/241**（+11：Geometry 4 / SchemeOps 8 / WidgetCapabilities 1，含钳制/去重/配置归一化/标签） |
| 全模块 JVM | `testDebugUnitTest` 全绿（workspace 241 + clipboard 19 + audio 15 + designsystem 11 + protocol 既有 33） |
| 真机 androidTest | **workspace 137/137**（+14：点按/长按/配置/空态/灰显/菜单/图片/自动置顶/进度/属性/picker×2/serde/自定义键长按） |
| App | Debug 安装 + 真机启动/E2E 通过（MainActivity `ClipboardPort` 装配、无崩溃） |
| 编译 | `:feature:workspace:compileDebugKotlin` / `:app:compileDebugKotlin` / androidTest 编译全绿 |

### C. 真机 E2E（Pad 5 Pro + Win10 Agent）

| # | 项 | 证据 |
| - | - | - |
| ① | 文本粘贴闭环 | 组件面预览「E2E-CLIP-WIDGET-2026-11-26」→ 点按开弹层（26 条）→ 点首条 → PC 目标窗口逐字一致；Agent `CLIPBOARD_PASTE id=1 kind=TEXT 26B` + `已写 PC 剪贴板并注入 Ctrl+V` |
| ② | 默认长按=粘贴最新 | PC 复制「E2E-LONGPRESS-2026」→ 长按组件 → 目标窗口追加该文本；Agent `CLIPBOARD_PASTE id=2 ... 18B` |
| ③ | `tap=latest` 配置 | 属性面板切「直接粘贴最新」→ settings 落盘 `config.tap=latest`；点按组件一次即粘贴（无弹层）；长按打开历史 |
| ④ | 图片粘贴闭环 | PC 复制 600×400 PNG（106603B/27 帧）→ 组件面「图片 600×400」→ 弹层首条（最新）→ 点按 → PC RichTextBox `hasPict=True clipboard=600x400`；Agent `kind=IMAGE 106603B` |
| ⑤ | 保存/重启恢复 | 保存方案后 `settings.json` 含 `{"type":"clipboard","id":4,"config":{"tap":"latest"}}`；force-stop 重启组件/配置/历史恢复 |
| ⑥ | 回归 | 触摸板/既有滚轮/文本/旋钮/任务栏渲染与运行正常；PC 无新增帧类型；触摸板并发在线 |

E2E 期间抓出并修复：弹层打开中新条目 prepend 被 LazyColumn 锚定隐藏 → 自动回顶 + 回归用例
`runMode_剪贴板弹层新条目到达自动置顶`。

### D. 已知限制

- 历史来源仅 PC→手机同步内容；不采集手机系统剪贴板（见设计稿 §8，后续可选）；
- 弹层不做筛选/清空全部（剪贴板页承担完整管理）；
- 组件级音效/震动 v1 未接入（可加性后续）；
- 旧 Agent（<0.31.0）缺 `caps.clipboardPaste` → 组件灰显「PC 不支持快捷粘贴」，历史仍可在
  剪贴板页查看/复制；
- 版本号未 bump：当前 versionCode 44 / versionName 0.33.0（0.31–0.34 未提交），本特性预定
  0.35.0，待拆分提交后统一 bump。

## 0.36.0 附录：画布「文件夹」组件（PC 共享文件夹映射）

- 设计/验收独立文档：[docs/folder-widget-plan.md](folder-widget-plan.md) / [docs/folder-acceptance.md](folder-acceptance.md)
- 新增 `CanvasWidget.Folder` + `FolderConfig(mode, folderId, tapAction)`；四种呈现（dock/card/inline/shortcut）
  由属性面板自选；settings v4 可加性 `type=folder`（不 bump）。
- 画布层：`FolderWidget`（磁贴/卡片/内嵌列表/快捷入口）、`FolderBrowserSheet`（root chips/面包屑/
  分页/长按菜单/下载进度）、`FolderPreviewPanel`（图片/文本，sheet pane + inline Dialog 共用）、
  `FolderPort`（app 装配，workspace 不依赖 app）+ `CanvasNode clickable` 可选参数。
- 关键交互修正（E2E）：内嵌列表面板边缘分体按钮收不到点按 → 表头收敛**单一命中区**
  （标题菜单：返回上级 / 切换文件夹 / 刷新，经验 #71）。
- 验证：workspace JVM 260 例全绿（FolderModel/FolderFormat + 既有全量）；真机 workspace androidTest
  **144/144**（+22 文件夹用例）；全仓 androidTest **210/210**；E2E 见 folder-acceptance。

## 0.38.0 附录：画布剪贴板组件改版——去二级弹层 → 组件面内嵌列表

- 设计修订：[docs/clipboard-widget-plan.md](clipboard-widget-plan.md) v1.1 §9（D11–D14 用户确认：
  表头无动作 / 默认 0.40×0.40+方角 / `ClipboardConfig.tapAction` 退役 / 长按条目菜单保留）。
- `ClipboardWidget` 重写为内嵌列表（folder inline 同款模式，经验 #71）：表头「剪贴板 · N 条」+
  粘贴状态（进度条+取消，等待 ACK 无取消）+ 可滚动条目行（44dp 紧凑行：32dp 缩略图/图标 +
  单行预览 + meta + 行尾「最新」角标）；点按条目=粘贴到 PC、长按=复制/存相册/删除菜单；
  新条目自动回顶（0.35.0 E2E 修复逻辑沿用）；外层 `canvasNode(clickable = editing)`。
- **`ClipboardHistorySheet` 删除**（二级弹层退役）；`ClipboardConfig`/`withClipboardConfig`/
  `parseClipboardConfig`/属性面板「点按行为」chips 退役；serde 不再写 config，旧 settings 的
  `config.tap` 读入静默忽略（v4 不 bump，旧 APK 读新文件不受影响）；存量组件保持原 rect/shape。
- 零变更：`ClipboardPort` 接口/app 装配/feature:clipboard/core:protocol/PC/manifest。

### 自动化验证

| 项 | 结果 |
| --- | --- |
| 全模块 JVM | `testDebugUnitTest` 全绿（Geometry/SchemeOps 剪贴板用例改零配置断言） |
| 真机 androidTest | **workspace 144/144**（13 个剪贴板用例按内嵌列表改写：渲染/点按粘贴/首条=最新/空态/灰显/长按菜单×2/自动置顶/粘贴状态+取消/等待 ACK 无取消/属性形状回写/picker×2/serde 旧格式兼容） |
| 编译 | workspace/app 主源 + androidTest 编译全绿；`assembleDebug` 成功 |

### 真机 E2E（Pad 5 Pro + Win10 Agent，LAN 通道 caps=0xffff）

| # | 项 | 证据 |
| - | - | - |
| ① | 旧格式直载兼容 | 注入 0.35.0 格式 scheme（`config.tap=latest`）→ 组件按内嵌列表渲染、旧字段忽略、不崩溃 |
| ② | 文本条目粘贴 | 点按「T4d」行 → PC `Get-Clipboard` = `T4d`（逐字） |
| ③ | 图片条目粘贴 | 点按「图片 1726×1034」行 → PC 剪贴板 `IMG 1726x1034` |
| ④ | 新条目回顶 | PC `Set-Clipboard "E2E新条目0380"` → 表头 33→34 条、首行新条目+「最新」角标，无需滚动 |
| ⑤ | 长按菜单 | 长按文本行 → 菜单「复制到手机剪贴板/删除」；复制后菜单关闭（回调链路由 androidTest 断言） |
| ⑥ | 删除 | 菜单删除测试条目 → 34→33 条、列表刷新 |
| ⑦ | 滚动与裁剪 | 列表滚动显示深层条目（缩略图/链接着色正常）、表头固定、内容在组件边界裁剪（截图实证） |
| ⑧ | 编辑态/属性 | 编辑占位「剪贴板 · 历史列表」；属性面板=新说明文案+形状 chips，点按行为 chips 已移除 |
| ⑨ | 持久化 | 保存落盘 clipboard 组件 JSON keys=[type,id,shape,rect]（无 config）；force-stop 重启渲染/历史恢复 |
| ⑩ | 回归 | 触摸板滑动/预置键渲染正常、App 无崩溃；PC 无新增帧类型 |

### 已知限制

- 粘贴中进度/取消实机不可稳定捕捉：LAN 通道 5.17 MiB/s 下 512KB 上限文本瞬时发送完成
  （状态渲染+取消回调由 androidTest fake-state 用例覆盖；BT 通道低速场景留人工复核）；
- 旧 Agent（缺 `caps.clipboardPaste`）灰显场景现网 Agent caps=0xffff 无法模拟（androidTest 覆盖）；
- 存量 0.34×0.12 小面组件渲染表头+约 1 行，需手动拉大（无自动迁移，见设计稿 §9.4）。
