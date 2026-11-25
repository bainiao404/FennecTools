# 0.26.0 双端：手机作为 PC 声卡（音频镜像输出）验收

> 日期：2026-11-21/22 ｜ 分支：`feature/audio-stream` ｜ 协议 v1.6 → **v1.7**（additive）
> 方案四决策经用户审核批准：①镜像模式（PC 扬声器照常出声，零驱动依赖）②仅 PC→手机单向输出
> ③手机端入口=侧边栏独立「音频输出」页 ④默认码率 128kbps（96/128/192/256 可调）

## 1. 功能与改动范围

**PC→手机音频镜像**：PC 端 WASAPI loopback 采集默认渲染端点混音 → Media Foundation AAC-LC
编码（MF 内置编码器，零第三方依赖；N 版 Windows 无 MF → caps 不置 AUDIO 位，手机端灰显降级）
→ RFCOMM 实时推流 → 手机端 MediaCodec 解码 + AudioTrack 播放（手机=无线扬声器/耳机）。
延迟目标 200–350ms（无线音箱语义，游戏 lip-sync 不适用）。

| 层 | 文件 |
| ---- | ---- |
| 文档 | `docs/protocol.md`（v1.7 修订头+§3 总表+§4 AUDIO_* 小节）、`docs/protocol/test-vectors.json`（+7 audio 向量） |
| 安卓协议 | `core/protocol`：ProtocolConsts（MsgType 0x36–0x3A + CapsBits.AUDIO + object Audio）、Messages（5 data class）、Capabilities(+audio)、FrameCodec（5 类编解码） |
| 安卓业务 | `app/AudioStreamController.kt`（新，播放管线：有界队列 16→MediaCodec 同步→AudioTrack 非阻塞分片+pendingWrite 续写+预滚 4 帧+欠载上升沿+1s STAT+音频焦点）、SessionController（audio 装配/audioSend 直调阻塞写/onFrame 委托/断线复位/HELLO caps=FILE\|AUDIO）、MainActivity（抽屉「音频输出」/路由/effectivePage/`-e auto_audio on\|off` 自动化入口） |
| 安卓 UI | `feature/audio` 新模块：AudioStreamScreen（状态卡+开关+CFG 参数/帧率/缓冲/计数统计+镜像说明）+AudioStreamUi |
| PC 协议 | Agent.Core：ProtocolConsts/Messages/FrameCodec 同步 v1.7 |
| PC 平台 | `Agent.Platform.Windows/Audio/`：**AudioInterop.cs**（全部 COM 声明，见 §4 经验）、**WasapiLoopbackCapture.cs**（轮询驱动 loopback，float32/int16/extensible 混音格式→int16）、**AacEncoder.cs**（MFTEnumEx→CLSID 属性→CoCreateInstance 激活，输出先于输入设型，ASC 确定性推导，输入/输出样本常驻复用）、**AudioStreamService.cs**（启停状态机/文件互传互斥/实时节拍发送/1s 帧率统计/IsAvailable 静态探测） |
| PC 宿主 | AgentHost（caps 动态位=IsAvailable 才置 AUDIO；AUDIO_REQ 校验 PeerCaps 后启停；AUDIO_STAT 日志；TransferUpdated→互斥；断线兜底停流；SetAudioBitrate 落盘）、AgentSettings（audioBitrateKbps 默认 128）、MainViewModel（AudioStatusText 1s 刷新+码率 ComboBox）、MainWindow.xaml（设置页「音频镜像输出」区块） |
| 测试 | PC `AudioStreamServiceTests`+`AudioStreamServiceMutexTests`（RecordingTransport 捕帧）、安卓 JVM `AudioStreamMathTest`、真机 `AudioStreamControllerTest`（6 例） |

## 2. 自动化测试结果

| 套件 | 结果 |
| ---- | ---- |
| PC 全量单测 | **125/125 绿**（111 旧 + 7 audio 协议向量/字段 + ASC 推导 4 + MF vtable 探针 + 可用性探测 + **真编码 1s 正弦 46 帧** + 互斥全链路 1） |
| 协议三同步 | test-vectors.json +7 audio 向量（req on/off、cfg、data、stat、stop×2），双端向量测试绿 |
| 安卓 JVM | 223（Android 模块）+ 24（core:protocol 含 audio 向量）= **247 全绿** |
| 安卓 androidTest | **154/154 绿**（app 40[+6 AudioStreamControllerTest：AAC 往返真跑/STOP 三态映射/队列溢出丢弃/非法 CFG 确定性负例]+workspace 111+touchpad 3） |

## 3. 真机 E2E（Xiaomi Pad 5 Pro + 本机 Win10 21H2）

| 验证项 | 结果 |
| ---- | ---- |
| 握手 caps | 手机 `caps=0x420`（FILE\|AUDIO）实证；PC 端日志「音频镜像: MF AAC 编码器就绪（握手将含 AUDIO 位，码率 128kbps）」——**动态位**（构造期 MFT 探测成功才置位） |
| auto_audio 自动入口 | `am start -e auto_audio on` → 连接后自动 `AUDIO_REQ on=True` 到达（同 auto_send 先例；⚠️ 30s 轮询窗口，见 §4-3） |
| CFG 参数 | PC `AUDIO 流启动: 48000Hz 2ch 128kbps asc=2B (帧 1024 样本≈21.3ms)`；手机日志同参数；音频页 UI 精确回显「AAC-LC · 48000Hz · 2 声道 · 128kbps」 |
| DATA 帧率 | **46–47 帧/s**（48000/1024=46.875 精确吻合，PC 吞吐行 + 手机 UI 帧率双证） |
| STAT 回报 | 1s 节拍稳定到达（buffered 85–234ms 稳态波动、underrun 仅启动期少量后恒稳、drop=0） |
| 手机播放 UI | 状态卡 ACTIVE：帧率 48/s · 缓冲 234ms · 已收 3100 帧 · 欠载 4 · 丢弃 0（截图 `tools/audio_page_e2e.png`） |
| 触摸板并发回归 | 音频流送中触摸板滑动 **11 move/s**（≥7 达标）同时音频 46 帧/s 持续——链路并发零干扰 |
| 真实音频内容 | PC 循环播放 440+660Hz 双音 wav（SoundPlayer），STAT 帧率/缓冲无异常（听感=人工复核项） |
| 杀 App → PC 停流 | force-stop → PC 干净进入重连循环（无异常/无泄漏），App 重启后 ~1.6s 自动重连成功（「断线重连成功」日志） |
| 断线回落 | 手机断线回落连接页（effectivePage 白名单），PC 侧自动重连后音频保持关闭（会话级开关不持久化，设计行为） |

**人工复核遗留**：①真实听感/延迟感受（440+660Hz 双音源已备 `tools/e2e_audio_tone.wav`）②PC 调系统音量→手机听感同步（镜像语义：loopback 采集于音量后级）③平板接蓝牙耳机时的路由（USAGE_MEDIA 媒体流）④真机同会话文件互传互斥的 UI 表现（SUSPENDED→自动恢复文案；PC 侧逻辑已单测覆盖，真机路径需 WPF UI 手动发送触发）。

## 4. 本轮踩坑（→ 任务继承.md §5 #56/#57）

1. **★CLR ComImport 接口继承不做 vtable 布局（#56，本轮最硬坑）**：.NET 的 ComImport
   vtable=**隐式 IUnknown（3 槽）+接口自身声明的方法**，接口继承完全不参与槽位计算；继承自
   基接口的方法经 QI 出的基接口指针派发（槽位按基接口算，正确）。后果：派生接口（IMFSample/
   IMFActivate）的**自有方法**全部落在原生对象属性区（AddBuffer 落到 GetString 系槽位 → 恒
   MF_E_ATTRIBUTENOTFOUND；IMFActivate.ActivateObject 同因恒败——0.24.0 时代无解之谜就此破案）。
   修复=派生接口**平铺声明**（基方法作占位，且**不可**显式声明 IUnknown 占位——那会被当自有方法
   再后移 3 槽）。诊断利器=裸 vtable 委托逐槽调用（`tools/mf_probe`，崩溃点即真槽位）。
2. **★ComImport 接口方法的数组参数默认 SAFEARRAY 编组（#54① 同族）**：`MftOutputDataBuffer[]`
   不加 `[MarshalAs(LPArray)]` → SAFEARRAY 套自定义结构体需 typelib → 运行时
   0x80131165「Typelib export: Type library is not registered」。
3. **★WAVEFORMATEX 结构体对齐（#57）**：18 字节结构体在默认自然对齐下 sizeof 被填充到 20
   （4 对齐），WAVEFORMATEXTENSIBLE 后续字段整体 +4 → SubFormat 读到堆垃圾（E2E 抓出
   「混音格式不支持」）。mmreg.h 实际 pack(2)——**Windows 原生结构体 P/Invoke 一律核对
   头文件 packing**。
4. **手机播放管线 pendingWrite 无续写路径（#57）**：WRITE_NON_BLOCKING 部分写一旦发生，
   pendingWrite 被赋值后无人重试 → 管线永久卡死（drop 以帧率恒增、buffered 冻结——E2E STAT
   日志抓出）。修复=循环顶部续写分支+writtenFrames 只计实际写入字节。
5. **AudioTrack 缓冲取 minBuf\*2 过大**：本机实测 351ms 恒满=延迟超目标；改
   `max(minBuf, prerollBytes)`（本机 171ms，端到端 ≈300ms 落在目标内）。
   **（0.26.1 修正：「容量=延迟主体」的模型被推翻——容量只是抖动余量，稳态延迟由液位决定且
   液位可被闸门+裁剪钉住；本条保留作历史记录，见 §7 附录）**
6. **auto_audio 30s 轮询窗口**：启动参数自动化入口轮询等链路 ≤30s——启动 Agent 前若被
   文件锁/构建耗时卡过久，窗口过期 REQ 发不出去（链路不可用静默）。重启 App 即复现重触发。
7. **WPF OpenFileDialog 在隔离桌面不可自动化**：UIA Invoke 可点按钮，但 explorer 对话框的
   文件名区/打开按钮在隔离桌面 UIA 树中不完整（底部栏未构建）——文件互传互斥的真机触发
   只能人工（PC 侧逻辑以 RecordingTransport 单测全链路覆盖替代）。

## 5. 真机 androidTest 全量

**154/154 全绿**（BUILD SUCCESSFUL 3m27s）：app 40（+6 音频例）+ workspace 111 + touchpad 3。期间修复一处测试假设（零 ASC 在本机 MediaCodec configure 不拒——改 sampleRate=0 确定性负例）并补一处控制器健壮性（播放循环异常 setUi FAILED，防死管线假活）。

## 6. 版本与合入

双端 0.26.0（安卓 versionCode 36，versionName 同步）；分支 `feature/audio-stream` → main 合入 tag `0.26.0-done`；
`任务继承.md` 同步更新（§1/§4/§5/§6/§7/§9）。

---

# 0.26.1 附录：音频镜像延迟优化（纯安卓端，零协议/PC 变更）

> 日期：2026-11-22 ｜ versionCode 36→37 ｜ 动机：0.26.0 E2E ≈300ms（171ms 液位恒满），
> 目标：压低稳态液位并钉住防漂移。

## 7.1 实现（三机制 + 低延迟播放路径）

| 改动 | 位置 | 说明 |
| ---- | ---- | ---- |
| 入料液位闸门 | `AudioStreamController.playbackLoop` 步骤 1 | 待播液位（writtenFrames−playbackHead）超 `LEVEL_TARGET_FRAMES`（3 帧≈64ms）暂停喂解码器，超限帧滞留队列——液位被困死在 track 内的路径不存在；预滚积累期豁免（防凑不满预滚死锁） |
| 积压裁剪 | 同上 步骤 0 | 总积压（track 待播+队列）超 `TRIM_TARGET_FRAMES`（5 帧≈107ms）丢队列最旧整帧（`AudioStreamMath.backlogTrimCount` 纯函数 JVM 可测），丢弃的正是「迟到的过去」，液位钉在目标带防随机游走漂移；日志限频 1s |
| 小缓冲+低延迟路径 | `ensureTrack`/`buildTrack` | 先请求 `prerollBytes`（3 帧=12288B≈64ms）+ `PERFORMANCE_MODE_LOW_LATENCY` 争 fast-track；系统拒绝时回退 `max(minBuf, prerollBytes)`；实际 capacity 打日志 |
| 预滚 4→3 帧 | `AudioStreamMath.PREROLL_FRAMES` | 初始液位=稳态液位（须 ≤ 液位目标，否则闸门与预滚自相矛盾） |

**延迟模型**：AudioTrack **缓冲容量≠延迟**——稳态延迟=预滚液位+闸门/裁剪钉住的目标带；
容量（哪怕被系统钳到 minBuf 171ms）只是抖动余量。0.26.0 的「容量=延迟主体」模型（§4-5）被推翻。

## 7.2 真机 E2E 实证（Xiaomi Pad 5 Pro，手机 WiFi 关闭=干净链路）

| 验证项 | 结果 |
| ---- | ---- |
| 小缓冲被系统接受 | 连接页日志 `AudioTrack 就绪: 48000Hz 2ch capacity=3072帧（请求 12288 字节）`——**64ms 容量成立**（0.26.0 为 171ms），低延迟模式随小缓冲生效 |
| 液位钉住 | STAT 3min 稳态 **avg 57ms / max 106ms**（0.26.0 同链路恒满 171ms，长会话漂至 341ms）——液位被钉在 3–5 帧目标带 |
| 端到端延迟 | **≈190ms 平均 / ≈236ms 峰值**（0.26.0 ≈300ms 恒定，**−35%**）；进一步下探受限于采集+编解码+BT 传输固有开销（~130ms） |
| 裁剪行为 | 启动期集中（队列建立），稳态 ~0.3 帧/s 微裁剪（≈0.5% 丢帧率，每 3–4s 一帧 21ms 微缺口，无线音箱语义无感）；连接页限频日志可见累计值 |
| 触摸板并发 | 音频 46–47 帧/s 持续（并发回归由 androidTest 手势例覆盖） |
| 杀 App 闭环 | force-stop → PC「连接断开: 对端正常关闭/会话结束」干净无异常，自动重连循环正常 |

## 7.3 ★重大发现：手机 WiFi/BT 共存干扰是链路质量主导变量（本轮最硬经验）

**现象**：同一份代码（含 0.26.0 基线），手机 WiFi 开关两种状态下表现天差地别：

| 手机 WiFi | BT 到达特征 | 0.26.0（512ms 缓冲） | 0.26.1 各档目标 |
| ---- | ---- | ---- | ---- |
| **开（2.4GHz 信道 6）** | 300ms–1s 级到达间隙+突发 | underrun 0.3/s + drop 1.5/s **同样断续** | 85/171/341ms 档全部欠载频发（underrun 0.6–0.7/s） |
| **关** | 干净、微抖动 | 液位 42–128ms 零欠载零 drop | 液位钉 3–5 帧，avg 57ms 零欠载 |

**破案过程**：0.26.1 初版（85ms 目标）实测欠载频发→怀疑链路包络大→提档 171ms 仍欠载→**还原
0.26.0 基线对照，基线同样欠载**（排除代码因素）→逐一排查环境变量→`svc wifi disable` 后同一
基线**立即痊愈**（underrun 2min 仅启动期 3 次后归零、drop 恒 1、液位 85ms 稳如磐石）→恢复 WiFi
确认手机连在 **2437MHz（2.4GHz 信道 6）**，与蓝牙同频段（PC 侧 Realtek 8822BU USB 网卡也在
信道 6）。0.26.0 昨晚验收时的「buffered 85–341ms 零欠载」是在低干扰窗口测得的。

**结论**：2.4GHz WiFi 共存把 BT SPP 打成 300ms–1s 级间隙——**任何固定缓冲都扛不住**（0.26.0
的 512ms 缓冲同样断续），这不是缓冲问题、不是代码问题，是射频环境问题。0.26.0 的 171ms 恒满
液位在干净链路上本来就是纯浪费。

**运维诊断（音频断续时按序排查）**：
1. 手机 WiFi 是否连在 **2.4GHz**（`dumpsys wifi` 看 Frequency 2xxxMHz=有害；5GHz 无同频干扰）——
   改连 5GHz 或临时关闭；
2. PC 侧 2.4GHz WiFi 信道（本机 8822BU 在信道 6，信道 1/6/11 最拥挤）；
3. USB3 设备靠近 BT 适配器的宽带干扰。

## 7.4 测试与版本

| 套件 | 结果 |
| ---- | ---- |
| 安卓 JVM | **250 全绿**（+3：backlogTrimCount 稳态/突发/边界三例；预滚断言同步 3 帧） |
| 真机 androidTest | **154/154 全绿**（app 40 + workspace 111 + touchpad 3，最终代码全量） |
| 协议/PC | **零变更**（纯安卓端） |

**遗留（后续可选）**：①自适应液位（AIMD：欠载反馈升目标/静默降目标，兼顾坏链路连续性与好链路
延迟）②L2CAP CoC 传输层替换 SPP 进一步压固有开销 ③5GHz WiFi 场景的听感人工复核。

---

# 0.28.0 附录：音频驱动模式（PC 接管系统默认输出到虚拟声卡）

> 日期：2026-11-24 ｜ versionCode 38→39 ｜ 分支 `feature/audio-driver-mode`
> 动机：0.26.x 镜像模式是「手机额外同步出声」，PC 扬声器照常响。驱动模式让手机**真正替代**
> PC 声卡：系统默认播放设备切到第三方虚拟声卡，本机静音，全部系统声音只经手机播放。
> 七条决策经用户审核批准：①双模式并存用户可选 ②依赖第三方虚拟声卡（VB-CABLE 默认，兼容
> VAC/VoiceMeeter）+ Agent 自动接管 ③**不开自研内核驱动**（免 EV 签名/WHQL/提权，与免安装
> 分发模型一致）④模式入口在 PC 设置页 ⑤本机已装 VB-CABLE 可现场 E2E ⑥**协议零变更**
> ⑦停流/断线立即还原 + 崩溃自恢复。

## 8.1 架构

```text
手机 AUDIO_REQ(on=1)
  → AudioStreamService.StartStream
     → AudioOutputRouter.Apply(mode)
         mirror: 无操作，采集系统默认端点（0.26.x 现状，零行为变化）
         driver: ① 枚举渲染端点，关键词认出虚拟声卡（CABLE Input / VB-Audio / VoiceMeeter / VAC）
                 ② 记录原默认端点 → 写 config/audio-route-state.json（applied=true）
                 ③ IPolicyConfig.SetDefaultEndpoint(虚拟端点, 三角色)
                 ④ 复读默认端点自证 → 用该端点 id 构造 WasapiLoopbackCapture
     → AUDIO_CFG → 采集 → AAC → RFCOMM（AUDIO_* 帧与 caps 位完全不变）
  → 停流/断线/REQ(off)/退出/异常 → Router.Restore()
         当前默认仍是虚拟端点 → 切回 previousId → 删除状态文件
         已被用户手动改动 → 只删状态文件（不抢回）
```

**驱动模式不改善延迟**：仍是 SPP+AAC（≈190ms，0.26.1 结论），只改路由语义。UI/文档均已写明。

## 8.2 改动范围

| 层 | 文件 |
| ---- | ---- |
| PC 平台 | 新增 `Audio/`：**AudioEndpointManager.cs**（端点枚举 IMMDeviceCollection、属性读 PKEY_Device_FriendlyName / PKEY_DeviceInterface_FriendlyName、默认端点读、IPolicyConfig 切换、静音检测、关键词识别纯函数、`SelectVirtualEndpoint` 纯函数）+ **AudioOutputRouter.cs**（AudioOutputMode 枚举 / Apply / Restore / RecoverStaleRoute / ProbeAvailability / 纯决策函数 ShouldRestore·ShouldRecover·NeedsDefaultSwitch / AudioRouteState 状态文件 + AudioOutputModes 字符串互转）；`WasapiLoopbackCapture` 增可选 `endpointId` 参数（null=默认端点）；`AudioStreamService` 增 Router 接线、`_restoreRouteOnExit`（互传挂起不还原）、模式切换即时生效、异常退出兜底还原；`AudioInterop` 增 IMMDeviceCollection / IPropertyStore / PropertyKey / IAudioEndpointVolume / PolicyConfigClientComClass / IPolicyConfig 声明 + `PropVariantClear`（IID 全取自本机 SDK 头 + 注册表） |
| PC 宿主 | `AgentHost`：ctor 建 AudioStreamService(routeStatePath) + **启动期 RecoverStaleRoute** + 驱动模式能力日志；新增 SetAudioOutputMode / SetAudioDriverDeviceId / MarkAudioDriverConfirmed / ListAudioEndpoints / GetDefaultAudioEndpointId / RestoreAudioRoute / ProbeAudioDriverMode + ParseOutputMode·ToModeString |
| PC 配置 | `AgentSettings` 新增 `audioOutputMode`("mirror"/"driver")、`audioDriverDeviceId`、`audioDriverConfirmed`（旧文件缺字段全回退默认，零扰动） |
| PC CLI | `--audio-route list / default / set <id\|名称> / restore`（E2E 断言 + 故障自救，无需连手机） |
| PC UI | 设置页「音频输出」区块：驱动模式 CheckBox（首次弹风险确认，落盘 audioDriverConfirmed）、虚拟声卡下拉（含「自动识别」项 + 虚拟标记 + 刷新）、状态行（模式/接管设备/帧率/可用性含静音告警）、「立即还原默认设备」自救按钮 |
| 手机 | `AudioStreamScreen` 说明卡改模式中性文案 + KDoc 更新；**零逻辑、零协议、零状态机变更** |
| 探针工具 | 新增 `pc/tools/policy_probe/`（Phase 0 门禁：端点枚举 + IPolicyConfig 候选 IID QI + 切换自证 + 虚拟端点 loopback 帧统计） |

## 8.3 Phase 0 门禁探针结论（先探针后写代码）

`dotnet run --project pc/tools/policy_probe`（本机 Win10 21H2 + VB-CABLE）：

| 验证项 | 结果 |
| ---- | ---- |
| 端点枚举 + 友好名/接口名 | ✔ 6 个渲染端点，`CABLE Input (VB-Audio Virtual Cable)` 与 `CABLE In 16ch` 均识别为虚拟 |
| IPolicyConfig QI | ✔ IID `F8679F50-850A-41CF-9C72-430F290290C8` QI hr=0（另两个候选 Vista/10 未验证） |
| SetDefaultEndpoint | ✔ 三角色 hr=0 + **复读默认端点一致**（vtable 布局自证） |
| 虚拟端点 loopback | ✔ 1.5s 收到 71040 帧（48kHz 满帧率，虚拟端点 loopback 有数据） |
| 还原 | ✔ 切回原端点成功 |

## 8.4 真机 E2E（Pad 5 Pro + 本机 Win10 21H2 + VB-CABLE）

| 验证项 | 结果 |
| ---- | ---- |
| 驱动模式全链路 | 日志 `驱动模式: 默认输出 → CABLE Input（原: 扬声器 Realtek）` → `AUDIO 流启动（驱动模式 → CABLE Input）48000Hz 2ch 128kbps` → `吞吐 … 音频 46 帧/s`；`--audio-route default` 复核 = CABLE，状态文件写入 previous/virtual 双 id |
| 停流还原（手机 force-stop） | 连接断开 → `驱动模式: 已还原默认输出 → 扬声器 (Realtek)`；`--audio-route default` 回到 Realtek，状态文件已删 |
| 崩溃自恢复 | 流送中 `taskkill /F` Agent（默认仍停在 CABLE，PC 将无声）→ 重启 Agent → `驱动模式: 检测到上次驱动模式未恢复，已还原默认输出 → 扬声器 (Realtek)` + 状态文件清理 |
| 「已是虚拟端点」分支 | 用户默认本就是 CABLE 时开流：`系统默认输出已是虚拟声卡…无需切换`，**不写状态文件**；停流不还原（不篡改用户自己的配置） |
| 镜像模式回归 | settings `mirror`：普通 `AUDIO 流启动` 46 帧/s、buffered 64ms、**默认端点全程未被改动** |
| 互传挂起语义 | 代码路径 `StopStream(restoreRoute: false)`——SUSPENDED 期间不还原（避免扬声器突然出声），互传结束继续驱动路由 |

## 8.5 本轮踩坑（→ 任务继承.md §5 #60）

1. **★裸 vtable 槽位调用 IPolicyConfig 崩进程**：`Marshal.GetIUnknownForObject` + `ReadIntPtr(vtbl, 3+10)`
   + `GetDelegateForFunctionPointer` 调 SetDefaultEndpoint → 首角色 `0x800706F4` 后 **0xC0000005 访问
   违规**。改用 CLR 接口派发（ComImport 接口直接 cast）即全部 hr=0。结论：**未公开接口也优先走
   RCW 正常派发，别手算槽位**——手算只适合探针诊断通路的槽位计数（#56 场景），不适合生产调用。
2. **★同一身份 RCW 被 `FinalReleaseComObject` 连带作废（E2E 抓出）**：早期实现
   `GetIUnknownForObject` → `QueryInterface` → `GetObjectForIUnknown` 拿到 policy，收尾时
   `SafeRelease(comClass)`（内部 `FinalReleaseComObject`）把**同身份**的 RCW 整体作废 → 之后
   `SetDefaultEndpoint` 抛「COM object that has been separated from its underlying RCW」。
   Phase 0 探针因只做裸 QI + 非 final 释放而未暴露。修复=`comObject as IPolicyConfig` 直接 cast
   + 收尾非 final `ReleaseComObject`。
3. **系统默认端点可能本来就是虚拟声卡**：开发机默认输出就是 CABLE Input（用户自身配置），
   探针「切换到虚拟端点」因此无法自证切换 → 改为切到**非虚拟端点**再自证。生产侧对应加
   「已是虚拟端点 → 只记录不切换、不写状态文件」分支（否则退出时会把用户的默认改成别的）。
4. PowerShell 单引号字符串内的 `` `n `` 在 Git Bash 下会被 shell 吃掉，写 settings.json 用
   Write 工具而非内联命令。

## 8.6 测试与版本

| 套件 | 结果 |
| ---- | ---- |
| PC 全量单测 | **149/149 绿**（125 旧 + 24 新：虚拟声卡识别 10/普通设备误判 5/端点选择 3/路由决策 5/状态文件 2/settings 3/本机枚举 1；含真机端点枚举断言） |
| 协议向量 | **零变更**（AUDIO_* 五帧与 caps bit10 不动，无 v1.8） |
| 安卓 JVM | **498 全绿**（core:protocol 24 + feature 237 + app 模块，零改动回归） |
| 真机 androidTest | **165/165 全绿**（app 40 + workspace 122 + touchpad 3） |
| 双端版本 | PC `0.28.0`；安卓 versionCode 39 / versionName 0.28.0 |

**已知限制**：①依赖未公开 `IPolicyConfig`（Windows 未来版本可能移除 → 失败一律回退镜像模式，
镜像永远可用）②用户装的是 VAC/VoiceMeeter 时靠关键词识别，可在设置页手动指定端点 id
③部分应用固定/独占输出设备（WASAPI exclusive、自带设备选择器的播放器）不被接管
④虚拟声卡被静音时手机无声（状态行有告警）⑤驱动模式不降低延迟。

---

## 附录：0.33.0 热修——「停止音频」不还原默认输出

0.33.0 麦克风 E2E（先开驱动模式音频、再尝试开麦触发回环冲突）发现：点「停止音频输出」后
`AUDIO_REQ on=0` 已到达、流已停，但系统默认渲染端点仍停在 CABLE Input，状态文件也未删除。
根因：`AudioStreamService.StopStream(restoreRoute:true)` 先置 `_streamCts=null`，而流循环
finally 用 `isCurrent = _streamCts == cts` 判定收尾，显式停流时恒为 false，`_router.Restore()`
永不执行（异常退出的路径才走 finally 还原）。修复：`StopStream` 在取消后同步调用
`_router.Restore()`（幂等；异常路径 finally 仍兜底）。E2E 复测：驱动模式开流默认 → CABLE Input，
停止后 → Realtek 扬声器，`audio-route-state.json` 删除；断线/杀 Agent 路径回归正常。
