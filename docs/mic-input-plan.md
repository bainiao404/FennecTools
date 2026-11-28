# 手机麦克风输入到 PC（手机 → PC 音频上行）设计方案

> 版本 v1.2（**已实施，2026-11-25**）｜目标版本 **0.33.0 / 协议 v1.10**（验收见 `docs/mic-acceptance.md`）
> 关联：`docs/protocol.md`（协议唯一权威来源）、`docs/audio-acceptance.md`（0.26.0 音频镜像 / 0.28.0 驱动模式）、
> `任务继承.md`、`docs/archive/feature-proposals-0.8.x.md`（B 线补充，已归档）
> 用法：审核通过后按 §10 阶段动工；动工前先读 `任务继承.md`（当前工作树含 0.31.0/0.32.0 未提交改动，
> 需先按版本拆分提交并合 main，再从 main 拉 `feature/0.33.0-mic`）
>
> **决策确认记录（2026-11-25，用户审核）**：D1=第三方虚拟声卡；D2=AAC-LC 48k/48kbps；
> D3=可选开关默认关（首次确认）；D4=**并入「音频」页双区块**（不新增抽屉页）。D5–D7 按推荐默认实施（不挂起/仅手动开麦/手机发 CFG）。

> **实施记录（2026-11-25）**：方案已按本文件落地，E2E 验收见 `docs/mic-acceptance.md`。相对草案的偏差：
> ① opcode 改为 0x3F + 0x42–0x45（0x40/0x41 被 PING/PONG 占用）；② MF AAC 编码器本机不接受 mono，
> Phase 0 解码验证改用立体声，生产手机编码 mono 已 E2E 通过；③ AAC 解码器不可复用输出样本（每次新建）；
> ④ 修复驱动模式「停止音频」不还原默认输出的既有回归（`AudioStreamService.StopStream`）；
> ⑤ `auto_mic` 自动化入口等待对端 caps + 500 ms 余量（PC 握手窗口）。

---

## 0. 一句话目标

**手机充当 PC 的无线麦克风**：手机采集麦克风 → AAC-LC 编码 → 既有 RFCOMM 链路回传 → PC 解码 →
写入第三方虚拟声卡的**播放端点**（VB-CABLE 的 CABLE Input），会议/语音软件把该虚拟声卡的
**录音端点**（CABLE Output）选为麦克风即可听到手机的声音；可选自动接管系统默认录音设备，
停流/断线/崩溃后还原。

**范围**：

- ✅ 手机 → PC 单向实时音频（上行）；与 0.26.0 的 PC → 手机（下行）互为镜像，可同时运行（全双工）。
- ✅ PC 端虚拟声卡交付（复用 0.28.0 已确立的「依赖第三方虚拟声卡、不做自研驱动」决策）。
- ✅ 协议 additive 扩展（v1.10，caps bit13），旧端零影响。
- ❌ 不做：自研虚拟麦克风驱动（EV 签名/WHQL/提权，与免安装分发冲突，0.28.0 已决策排除）、
  上行降噪/AEC/AGC 算法、双向对讲专用页面、Opus/LC3 编码、PC → 手机的额外回传。

---

## 1. 背景与现状

### 1.1 为什么「PC 能收到字节」不等于「PC 有了麦克风」

Windows 应用（微信/Teams/Discord/录音机）只从**系统录音端点**取麦克风音源，不会读取任意应用的
私有音频流。因此「手机作为麦克风」必须解决**交付问题**：把收到的音频变成 PC 上可被应用选择的
录音设备。三条路：

| 方案 | 说明 | 结论 |
| --- | --- | --- |
| A. 第三方虚拟声卡（VB-CABLE / VAC / VoiceMeeter） | PC 把手机音频**渲染**到虚拟声卡的播放端点（CABLE Input），应用从虚拟声卡录音端点（CABLE Output）取到该音频；可自动切换系统默认录音设备 | **采用**——与 0.28.0 驱动模式同一地基，零自研驱动、零提权、免安装分发 |
| B. 自研虚拟麦克风驱动 | 需内核驱动、EV 签名/WHQL、管理员安装 | 否决（0.28.0 决策已排除） |
| C. 仅 PC 端内录/存 WAV | 不能用于会议/语音 | 否决 |

> 备注：系统级蓝牙 HFP 也能让手机当 PC 麦克风（Windows 把手机识别为 Headset），但窄带音质、
> 会劫持手机音频路由、无法与 App 链路共存，不作为本方案；本方案的价值是**宽带 AAC + 既有 App 链路
> + 与触摸板/剪贴板等功能并行**。

### 1.2 可复用的既有基础

| 既有能力 | 复用方式 |
| --- | --- |
| RFCOMM 会话（`RfcommServer` / `ProtocolSession` 同一链路复用） | MIC_* 帧与输入事件/文件/剪贴板串行复用，无新连接 |
| AUDIO_* 家族形态（REQ/CFG/DATA/STAT/STOP）与背压语义 | MIC_* 采用**同构反向**设计：编码器在手机，故 CFG 反向（手机→PC），STAT 反向（PC→手机） |
| PC `AacEncoder` 的手写 MF COM 互操作（IMFTransform/MFTEnumEx/IMFSample） | 新增 AAC **解码器**复用同一套 vtable 与 ProcessInput/Output 骨架（抽公共基类，绝不复制布局，经验 #56） |
| PC `AudioEndpointManager` + `AudioOutputRouter` + `route-state.json`（0.28.0） | 新增**录音侧**端点枚举/配对/默认设备切换/状态文件/崩溃自恢复（同模式） |
| Android `AudioStreamController` 的有界队列/状态机/STAT 节拍 | `MicStreamController` 反向实现（采集→编码→阻塞发送） |
| 前台服务 `ConnectionService`（connectedDevice） | 动态追加 `microphone` 前台服务类型（见 §5.1） |
| caps 动态位惯例（0x400 AUDIO 仅编码器可用时置位） | bit13 MIC 仅在「MF 解码器可用 **且** 虚拟声卡端点对可解析」时置位 |
| 自动化通道（`auto_touchpad`/`auto_send`/`--audio-route`） | 新增 `auto_mic` + `--mic-record`/`--mic-route` |

---

## 2. 方案总览

```text
┌────────────── 手机 ───────────────┐         ┌──────────────── PC ──────────────────────────┐
│ MicStreamController               │         │ MicStreamService（新）                       │
│  AudioRecord 48k mono PCM16       │         │  MIC_DATA 有界队列（drop-oldest）            │
│      ↓                            │         │      ↓                                      │
│  MediaCodec AAC-LC 48kbps         │ RFCOMM  │  AacDecoder（MF AAC 解码器，新）             │
│      ↓ MIC_CFG / MIC_DATA  ───────┼────────→│      ↓ PCM16 mono 48k                       │
│  （阻塞写 = 天然背压）             │         │  WasapiRenderClient（新）                    │
│      ↑ MIC_STAT（1/s 诊断）        │←────────│      ↓ 渲染                                  │
│      ↑ MIC_STOP（失败/冲突）       │         │  "CABLE Input"（虚拟声卡播放端点）            │
└───────────────────────────────────┘         │      ↓ VB-CABLE 内部回环                     │
                                              │  "CABLE Output"（虚拟声卡录音端点）           │
                                              │      ↓                                      │
                                              │  微信 / Teams / Discord（选为麦克风）         │
                                              │  ↕ 可选：自动切换系统默认录音设备（IPolicyConfig）│
                                              └─────────────────────────────────────────────┘
```

- 手机是**唯一音频上行发送方**；PC 只发控制/诊断帧。
- 编码在手机（MediaCodec 全设备标配），解码在 PC（MF AAC 解码器全 Win10/11 标配，N 版除外）。
- 码率 48 kbps → 约 **6 KB/s** 上行，占实测 RFCOMM 95 KB/s 的 6%，对输入事件/触摸板延迟无感。

---

## 3. 核心决策（待审核）

| # | 决策 | 推荐 | 备选 | 理由 |
| --- | --- | --- | --- | --- |
| D1 | 交付方式 | **第三方虚拟声卡**（VB-CABLE 默认，兼容 VAC/VoiceMeeter）：渲染到 CABLE Input，应用选 CABLE Output（✅ 已确认） | 自研驱动 / 仅内录 | 复用 0.28.0 决策与地基；免安装、免提权；本机已装 VB-CABLE 可现场 E2E |
| D2 | 编码 | **AAC-LC 单声道 48 kHz 48 kbps**（手机 MediaCodec 编码，PC MF 解码）（✅ 已确认） | PCM16 16 kHz 裸流（32 KB/s） | AAC 占链路 6% vs 33%；48k 帧长 21.3 ms（16k 时一帧 64 ms 延迟大）；与 0.26.0 技术栈对称；PC 解码器为系统组件 |
| D3 | 默认录音设备自动接管 | **可选开关，默认关**；首次开启需风险确认；停流/断线/崩溃还原（✅ 已确认） | 默认开 / 不做接管 | 系统级默认设备变更应显式授权（0.28.0 的 `audioDriverConfirmed` 先例）；关闭时用户仍可在应用里手选 CABLE Output |
| D4 | 安卓入口 | **并入「音频」页双区块**：「音频输出」（现有内容零改动）+「麦克风输入」（追加于输出状态卡之后） | 独立抽屉页「麦克风」 | ✅ 已确认（用户选择）。抽屉保持 7 项；页面标题「音频输出」→「音频」；两类流共用一页但各自独立状态机/启停按钮，可同时运行；仅追加区块，不回归现有输出行为 |
| D5 | 与大块传输互斥 | **不互相挂起**：MIC 仅 6 KB/s，实时优先，抖动交给 PC 抖动缓冲吸收 | 复制 AUDIO 的 SUSPENDED 机制 | 会议中途被暂停体验不可接受；文件互传时麦克风继续可用 |
| D6 | 启停时机 | **仅手动开启，绝不随连接自动开麦**；断线/重连回落 IDLE | 连接后自动恢复 | 麦克风隐私；Android 系统隐私指示器语义 |
| D7 | 格式协商方向 | **手机发 MIC_CFG**（含编码器产出的 ASC），PC 据此配置解码器 | PC 下发格式 | 编码器在手机，ASC 由编码器产出最可靠；PC 用 WASAPI AUTOCONVERTPCM 适配任意端点混音率 |

---

## 4. 协议设计（v1.10，additive）

### 4.1 版本与能力位

- 协议修订 **v1.10（0.33.0）**：新增 `MIC_*` 家族（**0x3F + 0x42–0x45**；0x40/0x41 已被 PING/PONG 占用）与 caps **bit13 = `MIC (0x2000)`**。
- caps 语义：**动态位**——PC 端满足 ① Media Foundation AAC 解码器可用 且 ② 可解析出一对
  「虚拟声卡渲染端点 + 对应录音端点」（用户指定或关键词自动识别）时置位；否则手机端页面降级说明。
  （与 bit6 ViGEm / bit10 AUDIO 的「能力探测」惯例一致；装 VB-CABLE 后需重启 Agent 重新握手。）
- 手机端 HELLO.caps 增加 MIC 位（声明具备采集能力；实际采集仍受运行时权限门控）。
- 旧端：未知 type 丢弃、未知 caps 位忽略，主版本仍为 1，零破坏。`settings.json` 不涉及。

### 4.2 帧表

| type | 名称 | 方向 | payload |
| --- | --- | --- | --- |
| 0x3F | MIC_REQ | 手机→PC | `[on:u8]` |
| 0x42 | MIC_CFG | 手机→PC | `[codec:u8][sampleRate:u32 LE][channels:u8][bitrateKbps:u16 LE][ascLen:u8][asc:ascLen B]` |
| 0x43 | MIC_DATA | 手机→PC | `[flags:u8][data:≤4094B]` |
| 0x44 | MIC_STAT | PC→手机 | `[bufferedMs:u16 LE][underrunCount:u16 LE][droppedFrames:u16 LE]` |
| 0x45 | MIC_STOP | PC→手机 | `[reason:u8]` |

> **布局与 AUDIO_* 完全同构、方向相反**：CFG/DATA/STAT 的字段顺序与上限原样复用（AUDIO_CFG/
> AUDIO_DATA/AUDIO_STAT 的编解码实现可直接镜像，减少双端新代码与向量维护面）。

- `MIC_REQ on`：`1`=请求开启，`0`=请求关闭。PC 校验对端 caps.mic 后执行；on=1 后 PC 开始解析
  端点对并等待 MIC_CFG（3 s 超时→`MIC_STOP(2)`）；on=0 后 PC 停渲染、还原默认录音（不回 STOP，
  手机已在关闭路径）。
- `codec`：`1`=AAC-LC（当前唯一；0 与未收录值按协议错误处理）。
- `sampleRate/channels/bitrateKbps`：手机编码参数（默认 48000/1/48；编码器不支持 48k 时按
  48000→44100→32000 回退，CFG 携带实际值）。`channels` 当前恒 1（2 保留）。
- `asc`：AudioSpecificConfig（MediaCodec 编码器的 csd-0；48k mono AAC-LC 典型 `11 88`；长度 1..5，
  越界为协议错误）。编码器未给出 csd-0 时手机端由参数确定性推导（`AacAsc.build`，与 PC
  `AacEncoder.BuildAsc` 同源规则）。
- `MIC_DATA flags`：保留恒 0（连续流无 FIN 语义）；data 为**完整 AAC 帧**（1024 样本≈21.3 ms；
  48 kbps≈128 B/帧，约 46.9 帧/s）。单帧上限 = 4096 − 1 = 4095 B。依赖 RFCOMM 可靠有序，
  无序号/无重传。
- `MIC_STAT`：PC 端每秒回报一次**渲染侧**状态（仅诊断，手机 UI 展示，不参与流控）：
  `bufferedMs`=渲染端点当前缓冲毫秒；`underrunCount`=欠载累计；`droppedFrames`=抖动队列丢弃累计。
- `MIC_STOP reason`：`1`=正常停止（PC 主动停：端点丢失等），`2`=启动失败（无端点/解码器/渲染
  初始化失败/CFG 超时），`3`=挂起（**保留**，当前不发送），`4`=端点冲突（与音频镜像/驱动模式
  回环，见 §6.4）。

### 4.3 时序

```text
手机                                          PC
  │── MIC_REQ on=1 ─────────────────────────→│ 校验 caps.mic；解析虚拟声卡端点对
  │── MIC_CFG（48k mono 48kbps asc）────────→│ 建 AacDecoder + WasapiRenderClient → Start
  │── MIC_DATA × n（阻塞写=背压）────────────→│ 有界队列 → 解码 → 渲染到 CABLE Input
  │←──────────────────── MIC_STAT 1/s ───────│ bufferedMs / underrun / dropped
  │── MIC_REQ on=0 ─────────────────────────→│ 停渲染 → 还原默认录音设备（若接管过）
  │                                           │
  │←──────────────────── MIC_STOP 2/4 ───────│ 异常/冲突路径（手机停采集，UI 显示原因）
```

- **异常路径**：PC 收到 REQ(1) 后 3 s 未收到 CFG、或解码器/渲染器初始化失败 → `MIC_STOP(2)`；
  手机收到 STOP 立即停止采集并回 IDLE/FAILED。
- **断线**：双方会话层直接复位（PC 还原默认录音；手机停采集），不依赖帧送达。
- **CFG 之前不发送 DATA**（RFCOMM 有序保证 CFG 先到；PC 对 CFG 前的 DATA 丢弃计数）。

### 4.4 语义约束

- MIC_DATA **不经**输入事件通道：手机侧直调 `RfcommServer.send`（阻塞写=天然背压，同 FILE_DATA
  惯例），PC 侧 BT 读线程只入队（有界 drop-oldest），绝不无界堆积（M4 ANR 教训）。
- 单会话单麦克风流（无流 id；重复 REQ on 幂等）。
- 无流控帧：实时音频用「丢旧保新」代替重传；PC 抖动缓冲钉住延迟目标（§6.3）。
- MIC_STAT 由 PC 渲染线程每秒 `SendAsync` 一次（与 AUDIO_STAT 同背压路径）。

### 4.5 测试向量（`docs/protocol/test-vectors.json`，双端三同步）

新增 7 条（`MIC_REQ` on/off、`MIC_CFG`、`MIC_DATA`、`MIC_STAT`、`MIC_STOP` 失败/冲突）：`MIC_REQ`（on=1 / on=0）、`MIC_CFG`（48k mono 48kbps asc=`11 88`）、`MIC_DATA`（4B 数据）、
`MIC_STAT`（buffered=96 / underrun=1 / dropped=3）、`MIC_STOP`（reason=2）。

---

## 5. 安卓端设计

### 5.1 权限与前台服务（★关键细节）

| 项 | 改动 |
| --- | --- |
| manifest 权限 | 新增 `RECORD_AUDIO`（运行时）、`FOREGROUND_SERVICE_MICROPHONE`（API 34+ 必需，API 30 无害） |
| 前台服务 | `ConnectionService` 的 `foregroundServiceType` 改为 `connectedDevice|microphone`；**启动时仍只声明 connectedDevice**，仅在麦克风开始/结束时通过 Service intent 动作重新 `startForeground(...)` 追加/移除 microphone 类型 |
| 原因 | API 30 上以 microphone 类型启动 FGS 需要 RECORD_AUDIO 已授予，否则 `SecurityException` 会连带打断监听；而息屏后持续采集又必须有 microphone 类型的 FGS。动态切换两者兼得 |
| 失败降级 | 追加类型失败（权限被撤销/系统限制）→ 记录日志，采集仍在 App 前台时可用；Android 后续在后台会由系统切断（UI 提示「息屏使用需授予麦克风权限」） |

- 权限申请：音频页「麦克风输入」区块权限卡按钮 → `RequestPermission(RECORD_AUDIO)`（MainActivity 现有 launcher 模式）；
  拒绝 → 说明卡；永久拒绝 → 「去设置」（`ACTION_APPLICATION_DETAILS_SETTINGS`）。
- 不申请音频焦点：录音不需要 focus，申请会打断用户正在播放的音乐/下行音频。

### 5.2 `MicStreamController`（app 模块，新增）

线程模型沿用 `AudioStreamController`/`FileTransferController` 惯例（无协程）：

- BT 读线程：`MIC_STAT`/`MIC_STOP` → 仅状态翻转 + 计数（不阻塞读循环）。
- 单线程 `"simpletouch-mic"`：`AudioRecord.read(10 ms chunk)` → MediaCodec AAC 编码 →
  **逐帧阻塞 `RfcommServer.send`**；`@Volatile running` 控制退出。
- 停止：UI/断线线程先置 `running=false` + `record.stop()` 解除阻塞读，工作线程 finally 释放
  `AudioRecord`/`MediaCodec` 并发 `MIC_REQ(0)`（关闭路径先发请求再释放）。
- 队列策略：单线程内不做无界缓冲；编码器输入不足时暂存当前 PCM chunk 重试；发送阻塞期间
  AudioRecord 内部缓冲（请求 100 ms）吸收，超出即自然丢音（实时语义，可接受）。
- 采集参数：`MediaRecorder.AudioSource.MIC`、48000 Hz、CHANNEL_IN_MONO、ENCODING_PCM_16BIT；
  `AudioRecord` bufferSize = max(minBuf, 100 ms)。**不开 AEC/NS/AGC**（D6 简化；回声风险见 §7）。
- 编码参数：`audio/mp4a-latm`、48000/1ch、bitrate 48000、`KEY_AAC_PROFILE=AACObjectTypeLC`；
  同步模式；`INFO_OUTPUT_FORMAT_CHANGED` 或 `BUFFER_FLAG_CODEC_CONFIG` 取 csd-0 → 发 `MIC_CFG`
  （取不到时用 `AacAsc.build` 兜底）；随后每帧 `MIC_DATA`。
- 状态机：`IDLE → REQUESTING（已发 REQ 1，编码器启动中）→ ACTIVE → STOPPING → IDLE`；
  `FAILED`（编码器/采集失败、PC `MIC_STOP`）。断线/停止监听 → 全量复位 IDLE。
- 本地统计：发送帧数/字节、编码器错误、输入电平（RMS，UI 每 100 ms 更新）；PC 回传的
  `MIC_STAT` 也只更新 UI。
- 会话级开关**不持久化**（同音频镜像）；重连后不自动开麦（D6）。

### 5.3 安卓 UI：并入「音频」页（`AudioStreamScreen` 追加麦克风区块）

抽屉**不新增项**（保持 7 项）：`MainActivity` 抽屉项与 `pageTitle` 文案「音频输出」→「音频」
（page id 保持 `audio`，导航逻辑零改动）；需同步 `docs/ui-drawer-acceptance.md` §6 的文案与坐标。
`AudioStreamScreen` 保持单滚动页，改为两个区块（沿用 0.32.0 P3 MIUI 卡片；`MicUiState`/`MicPhase`
新增于 `feature/audio`）：

1. **区块「音频输出」**（现有组件原样保留：连接/caps 降级卡、启停按钮、提示卡、流送状态卡；
   `audio_toggle` testTag 与全部行为不变）。
2. **区块「麦克风输入」**（新增，追加在输出状态之后）：
   - 未连接 / caps.mic=false 降级卡（原因：Agent < 0.33.0 / 无 MF 解码器（N 版）/ 未检测到虚拟声卡）；
   - 权限卡（未授予时；testTag `mic_permission_card`）+「去设置」兜底；
   - 主按钮（testTag `mic_toggle`）：`开启麦克风` / `请求中…` / `停止麦克风` / `重试`
     （ACTIVE 态 Danger 样式）；
   - ACTIVE 状态卡：编码格式（48kHz mono AAC-LC 48kbps）、上行帧率、已发送帧/字节、
     PC 渲染缓冲/欠载/丢弃、输入电平条；
   - 说明卡：PC 需安装 VB-CABLE（与驱动模式同依赖）；会议软件中选 `CABLE Output` 为麦克风
     （若 PC 未开自动接管）；同时开「音频输出」时建议使用耳机避免回声。

- 页尾保留现有「镜像/驱动模式说明卡」与「互斥说明卡」（作用于整页）。
- 两个区块各自独立状态机/按钮，可同时运行（全双工）；任一区块降级不影响另一区块。
- `MicUiState`/`MicPhase` 与 `AudioUiState` 并列，页面只消费状态 + 回调（便于 androidTest
  构造状态断言）。
- 自动化入口：MainActivity 新增 `-e auto_mic 1`（先 force-stop 再 start，经验 #20）；
  E2E 可选 `-e auto_mic_tone 1` 在开麦同时用 `AudioTrack` 播放 3 s 1 kHz 正弦（仅测试路径，
  用于 PC 侧录音断言）。

### 5.4 安卓不改动清单

- AUDIO_* 帧/状态机/输出行为零改动；音频页仅追加区块与标题文案，现有输出组件/回调/testTag 不变；
  RfcommChannel 事件队列零改动；settings.json 零改动（无新持久化字段）；触摸板/工作台零改动。

---

## 6. PC 端设计

### 6.1 Phase 0 探针（门禁，先于一切实现）

新增 `pc/tools/mic_probe`（console、零 NuGet，同 `policy_probe` 惯例），在开发机（Win10 21H2 +
VB-CABLE + Pad 5 Pro）实证四件事，全过才进入 Phase 1：

1. **MF AAC 解码器**：`MFTEnumEx(MFT_CATEGORY_AUDIO_DECODER, MFAudioFormat_AAC)` 找到解码器 MFT；
   `IMFTransform` 激活成功。
2. **ASC 布局**：用既有 `AacEncoder` 编 1 s 440 Hz 正弦 → 新解码器解码 → 断言样本数/采样率/RMS/频率，
   **确认 `MF_MT_USER_DATA` 期望的是裸 ASC 还是带 `HEAACWAVEINFO` 前缀**（凭记忆必错，经验 #56）。
3. **渲染链路闭环**：新 `WasapiRenderClient` 以共享模式 + `AUTOCONVERTPCM|SRC_DEFAULT_QUALITY`
   初始化 CABLE Input（PCM16 mono 48k），渲染 2 s 正弦；同时用普通 WASAPI 采集客户端录
   CABLE Output → WAV，断言 RMS/频率/时长。**证明「CABLE Input 写入 → CABLE Output 被应用读到」全链路。**
4. **默认录音接管**：读当前默认录音端点 id → `IPolicyConfig.SetDefaultEndpoint` 切到 CABLE Output
   （tri-role）→ 复读自证 → 还原 → 复读自证；验证未公开接口在录音侧同样可用。

### 6.2 MF AAC 解码器（新 `AacDecoder.cs`）

- 复用 `AacEncoder` 的 MF COM 互操作骨架（抽 `MfTransformBase` 或静态 helper：MFTEnumEx/
  ActivateObject/SetInputType/SetOutputType/ProcessInput/ProcessOutput/缓冲池），**不复制 vtable 布局**。
- 输入类型：`MFAudioFormat_AAC` + 采样率/声道（来自 MIC_CFG）+ `MF_MT_USER_DATA`（ASC，布局由
  Phase 0 定案）。
- 输出类型：`GetOutputAvailableType` 枚举并选 `MFAudioFormat_PCM` 16-bit、与流同采样率/单声道。
- 解码输出 PCM `short[]`（1024 帧/包）；`MF_E_TRANSFORM_NEED_MORE_INPUT` 视为正常；
  格式变更重选输出类型；异常上抛由服务发 `MIC_STOP(2)`。
- 静态探测 `AacDecoderProbe.IsAvailable`（MFStartup + 解码器枚举），供握手上报 caps bit13。

### 6.3 WASAPI 渲染（新 `WasapiRenderClient.cs`）

- `IMMDeviceEnumerator.GetDevice(renderEndpointId)` → Activate `IAudioClient`；
  `GetMixFormat`（诊断用）→ `Initialize(shared, AUTOCONVERTPCM|SRC_DEFAULT_QUALITY, 200 ms, 0,
  PCM16 mono@senderRate)`；`GetService(IAudioRenderClient IID=F294ACFC-…-ADDCA7C260E2)`（新增互操作，
  仅 `GetBuffer/ReleaseBuffer` 两方法）。
- 若初始化失败：回退为「按 mix format 初始化 + 显式 `PcmConvert`（mono→Nch、int16→float32/int16）」；
  采样率不一致的极端端点直接判失败（`MIC_STOP(2)`），不做自写重采样。
- 抖动缓冲（★延迟与稳定的核心）：
  - 目标液位 **100 ms**（≈5 个 AAC 帧），硬上限 **180 ms**；
  - 待播（`GetCurrentPadding` 换算 ms）低于目标时从队列取帧解码写入（不预滚死锁：第一帧解码后
    即 Start，声卡静音填充由引擎负责）；
  - 超过硬上限 → 丢队列最旧**编码帧**（解码前丢弃，省 CPU），计 `droppedFrames`；
  - 待播为 0 且无数据 → 写静音（`ReleaseBuffer(..., AUDCLNT_BUFFERFLAGS_SILENT)` 或零填充），
    欠载上升沿计数一次。
- 渲染线程节奏 5 ms 轮询；每秒 `MIC_STAT`（buffered/underrun/dropped）经 `SendAsync`。

### 6.4 端点配对与默认录音接管

**`MicEndpointManager`（扩展现有 `AudioEndpointManager` 或新增静态类）**

- `ListCaptureEndpoints()` / `GetDefaultCaptureId()` / `TrySetDefaultCapture(id)`（IPolicyConfig
  三角色；失败降级，不阻塞流送）。
- 虚拟声卡关键词补充录音侧（`cable output` / `cable out` / `voicemeeter out` / `voicemeeter aux` /
  `voicemeeter vaio`；保留原有渲染侧关键词），避免只认 "CABLE Input" 导致录音端点识别不到；
  仍只匹配具体产品名，不用泛词「virtual」。
- **配对纯函数** `TryPairCapture(render, captures, overrideId)`：
  1. 用户显式指定的录音端点仍存在 → 用它；
  2. 渲染/录音**同名**匹配（VAC：Line 1 ↔ Line 1）；
  3. 名称 `Input↔Output`、`In↔Out` 互换后匹配（VB-CABLE：CABLE Input↔CABLE Output；
     16ch：CABLE In 16ch↔CABLE Out 16ch；VoiceMeeter：VoiceMeeter Input↔VoiceMeeter Output）；
  4. 共享虚拟厂商关键词（vb-audio / voicemeeter / virtual audio cable）的录音端点；
  5. 失败 → null（麦克风功能不可用，UI 给出安装提示）。
  纯函数 JVM 单测覆盖上述五类 + 大小写/别名。

**`MicInputRouter`（新，复刻 `AudioOutputRouter` 形态）**

- 状态文件 `config/route-state-mic.json`：`{ previousCaptureId, virtualCaptureId }`。
- `Apply(captureId)`：读当前默认录音；若已指向虚拟端点 → **不写状态**（用户配置本就是虚拟，
  不能记成「切换前」）；否则先写状态再切换 + 复读自证；失败 → 删除状态并返回 false（流送继续，
  UI 提示手动选择）。
- `Restore()`：状态存在且当前默认仍为 virtual → 切回 previous，删状态；用户中途手动改过默认
  → 不覆盖（同 `ShouldRestore` 语义）。
- `RecoverStaleRoute()`：Agent 启动时若发现状态文件（上次崩溃未还原）→ 还原；与 0.28.0
  `AudioOutputRouter.RecoverStaleRoute` 同模式。

**与音频镜像/驱动模式的冲突防护（★易被忽略的回环）**

- 回环成因：驱动模式下 PC 系统声音被渲染到 CABLE Input，手机通过 loopback 采集 CABLE Input
  播放；若麦克风也渲染到同一端点 → 手机听到自己的麦克风 → 无限回环。镜像模式下若系统默认
  渲染端点恰是麦克风写入端点（开发机就是 CABLE Input），同样回环。
- 判定纯函数 `WouldFeedback(micRenderId, audioCaptureEndpointId)`：两 id 相同即冲突。
- 双向守卫（AgentHost 装配，决策逻辑纯函数可测）：
  - MIC_REQ on：若音频正在流送且其当前采集端点 == mic 渲染端点 → `MIC_STOP(4)`，手机显示
    「PC 正在使用该虚拟声卡输出声音，请切换镜像模式或改用另一张虚拟声卡」；
  - AUDIO_REQ on / 流送中切模式：若麦克风正在流送且新采集端点 == mic 渲染端点 → 拒绝/停流并
    记日志（`AUDIO_STOP(2)` + 明确日志），手机音频页显示失败原因。
- 有两张虚拟声卡（VB-CABLE A+B / VoiceMeeter）时，用户可分别指定，二者并行。

### 6.5 `MicStreamService`（新，Platform.Windows）

- 状态机：`Idle → Armed（收到 REQ on）→ Streaming（收到 CFG 并成功建解码器/渲染器）→ Idle`；
  `Failed` 经 `MIC_STOP` 通知手机。
- 生命周期：`OnSessionStarted(session)` / `OnSessionEnded()`（停流+还原，不发帧）；`Dispose`
  双保险还原。与 `AudioStreamService` 同构。
- 接收：BT 读线程 `HandleMicReq/HandleMicCfg/HandleMicData`；DATA 入有界队列（容量 32 帧≈680 ms，
  满则丢最旧计数），CFG 前 DATA 丢弃计数。
- 渲染线程：单 async/线程（同 `StreamLoopAsync` 风格），解码+写渲染+1 s STAT+抖动治理。
- 会话级属性：`IsStreaming`、`FrameRate`、`BufferedMs`、`RenderEndpointId`、`CaptureEndpointId`、
  `RouteApplied`，供 UI/AgentHost 冲突守卫。
- 启动失败/端点丢失/CDC 异常 → `MIC_STOP(2)`。
- 静态 `IsAvailable(settings)`：解码器可用 **且** `TryPairCapture(...)` 成功。

### 6.6 AgentHost / PC UI / 设置

- `AgentHost`：构造 `_mic = new MicStreamService(cfgPath)`；`HandshakeCaps` 追加
  `(MicStreamService.IsAvailable(settings) ? CapsBits.Mic : 0)`；会话开始/结束挂点；
  消息分派新增 `MicReq/MicCfg/MicData`（其余为 PC→手机方向忽略）；启动 `RecoverStaleRoute()`；
  与 `AudioStreamService` 互注入端点 id 提供者做 §6.4 冲突守卫。
- `AgentSettings` 新增（`LoadOrCreate` 与 `Save` **双改**，经验 #63⑤）：
  `micRenderDeviceId`（空=自动识别）、`micCaptureDeviceId`（空=自动配对）、
  `micAutoTakeover`（默认 false）、`micTakeoverConfirmed`（默认 false）。
- 设置页新卡片「麦克风输入（手机 → PC）」：
  - 状态行：未启用 / 等待手机 / 正在接收 47 帧/s · 缓冲 98 ms；端点丢失/无配对时红字提示安装 VB-CABLE；
  - 下拉「虚拟声卡（写入）」：全部渲染端点（默认=自动识别的虚拟端点，优先与驱动模式目标不同的一张）；
  - 只读行「录音端点（软件中选择）」+ 可展开「手动指定录音端点」下拉（配对失败时兜底）；
  - 开关「自动切换系统默认录音设备」（首次勾选弹确认，落盘 `micTakeoverConfirmed` + `micAutoTakeover`）；
  - 「立即还原默认录音设备」自救按钮；
  - 驱动模式与麦克风目标同端点时显示冲突警告（不可自动接管，仍可手选）。
- CLI（E2E/自救，`SimpleTouch.Agent`）：
  - `--mic-route list|default|set <id>|restore`（同 `--audio-route`）；
  - `--mic-record <wav> [seconds]`：用普通 WASAPI 采集客户端录**已配置的录音端点**，输出
    RMS/峰值/时长，供 E2E 断言（同时作为故障诊断工具）。
- 不新增 PC 页面（0.29.0 六页结构不变）。

---

## 7. 延迟预算、带宽与共存

| 环节 | 预估 |
| --- | --- |
| AudioRecord 分块 + 系统采集缓冲 | 10–50 ms |
| AAC-LC 编码（一帧 1024 样本 + 编码器 priming） | 21–60 ms |
| RFCOMM（干净链路；2.4 GHz WiFi 共存时抖动显著变大，经验 #58） | 20–80 ms |
| PC 抖动缓冲目标 | 100 ms |
| 解码 + WASAPI 周期 + 虚拟声卡内部 | 20–40 ms |
| **合计** | **≈170–330 ms**（会议语音可接受；体验目标 <300 ms） |

- 上行 48 kbps ≈ 6 KB/s + 帧头 ≈ 6.5 KB/s；对输入事件（触摸板 16 ms 合并）与文件互传
  （95 KB/s）并存的额外负担很小。
- **不做**大块传输挂起（D5）：文件/剪贴板传输期间麦克风继续；链路拥塞时麦克风丢旧帧、
  PC 侧欠载计增，不崩溃。后续如实测不可接受，再启用协议预留的 `MIC_STOP(3)` 挂起机制。
- 手机 WiFi 2.4 GHz 共存会同时影响上下行（0.26.1 结论）；文档与 UI 说明建议 5 GHz 或关闭 WiFi。
- 回声：手机同时开「音频输出」并用外放时，手机扬声器声音会被自身麦克风拾取；说明卡建议耳机。
  本版不做 AEC。

---

## 8. 测试与验收计划

### 8.1 Phase 0（门禁）

见 §6.1，四项全过；否则调整方案（如 ASC 布局、渲染初始化 flags、默认录音切换不可用→改为仅手动）。

### 8.2 单元测试

| 端 | 用例 |
| --- | --- |
| PC | 帧向量 6 条；`TryPairCapture`（VB-CABLE / 16ch / VoiceMeeter / VAC / 无匹配 / 用户覆盖）；`MicInputRouter` 状态往返 + ShouldRestore/Recover + 「默认本就是虚拟」不写状态；`PcmConvert`（mono→stereo、int16→float32、直通）；`AacDecoder` **真编码→解码回环**（1 s 正弦：样本数/RMS/采样率）；抖动缓冲 trim/underrun 纯决策；`AgentSettings` 旧文件默认值兼容 + 新字段往返 |
| 安卓 JVM | 协议编解码双向 6 条；`AacAsc.build`（48k mono → `11 88`，44.1k/16k 表）；`MicStreamMath`（帧时长/字节率/电平 RMS/STAT 映射）；caps 门控；控制器状态化简（若抽出 reducer） |
| 安卓 androidTest | 「音频」页双区块渲染（输出区块现有断言不回归 + 麦克风区块各态：未连接 / caps 关 / 权限未授予 / IDLE / ACTIVE 统计）；抽屉仍 7 项且「音频」页标题/导航正确；`mic_toggle`/`mic_permission_card` testTag；权限授予后的按钮文案 |

### 8.3 真机 E2E（Pad 5 Pro + 本机 Win10 + VB-CABLE）

| # | 场景 | 断言 |
| --- | --- | --- |
| 1 | 页面与端点 | 「音频」页双区块渲染（输出区块零回归，麦克风区块权限/启停/说明可见，两区块可同时运行）；设置页识别虚拟声卡：渲染=CABLE Input、录音=CABLE Output（自动配对）；`--mic-route list` 一致 |
| 2 | auto_mic + auto_mic_tone，`--mic-record mic.wav 5` | PC 日志 MIC_REQ/CFG(48000/1/48k, asc 2B)/DATA ≈47 帧/s/STAT 1s；WAV 时长≈5 s、RMS>-30 dBFS、主频≈1 kHz（±5%） |
| 3 | 自动接管 | 流送中 `--mic-route default` = CABLE Output；状态文件双 id；停止后还原原麦克风、状态文件删除 |
| 4 | 流送中 taskkill Agent → 重启 | 启动自恢复：默认录音还原（`RecoverStaleRoute`） |
| 5 | 停止/断线 | 手机 UI 回落 IDLE；PC 停渲染、STAT 停止、默认录音还原；重连不自动开麦 |
| 6 | 息屏 30 s | 采集/发送不断（FGS microphone 类型生效）；PC 帧率稳定；亮屏状态一致 |
| 7 | 并发 | 麦克风 + 触摸板（≥8 move/s）；麦克风 + 音频镜像（不同端点时双向同时流送）；麦克风 + 文件互传（传输吞吐≥80 KB/s、麦克风不中断，drop 计数可增） |
| 8 | 端点冲突 | 驱动模式（或镜像采集端点=CABLE Input）时开麦 → `MIC_STOP(4)`，手机显示冲突说明；反向：开麦时开音频 → 音频 `STOP(2)` + 明确日志 |
| 9 | 权限路径 | 拒绝权限→说明卡；永久拒绝→去设置；授予后立即可用 |
| 10 | 手动交付 | Windows 录音机/会议软件选择 CABLE Output 能录到手机声音（人工复核） |

### 8.4 人工复核（不可自动化）

- 真实会议软件（微信/Teams）语音听感、延迟主观评价、回声/底噪表现；
- 手机外放 + 麦克风同开的回声程度；
- 5 GHz WiFi / WiFi 关闭两种链路的稳定性对比。

---

## 9. 兼容性、风险与回滚

| 风险 | 影响 | 缓解 |
| --- | --- | --- |
| MF AAC 解码器输入类型/ASC 布局不确定 | 解码失败 | Phase 0 门禁实证；不通过则回退方案（手机发裸 PCM 16k，PC 仅渲染） |
| IPolicyConfig 录音侧切换失败/未公开接口变动 | 自动接管不可用 | 降级为手动选择 CABLE Output；流送不受影响；「立即还原」自救 |
| 虚拟声卡命名变体/用户改名 | 配对失败 | 五级配对纯函数 + 手动指定录音端点下拉 + caps 不置位时降级说明 |
| 驱动模式/镜像端点与麦克风同端点回环 | 啸叫 | `WouldFeedback` 双向守卫，`MIC_STOP(4)` + UI 说明；支持双虚拟声卡并行 |
| 2.4 GHz WiFi 共存干扰（经验 #58） | 丢帧/欠载 | 有界队列丢旧保新 + 100 ms 抖动缓冲；文档建议 5 GHz |
| MIUI 权限/后台麦克风限制 | 息屏断采 | FGS 动态 microphone 类型 + 权限引导；真机实测兜底 |
| 隐私 | 误开麦 | 仅手动开启、断线即停、系统隐私指示器、无持久化自动恢复 |
| 电量/发热 | 长时会话耗电 | 采集+编码为轻负载；说明卡提示 |

**回滚**：全部为 additive（新帧/caps/新页/新设置字段），不触碰 AUDIO_*/现有页面语义；
关闭特性 = 不启用麦克风区块即可，无需数据迁移。分支独立，出问题整支回退不影响 0.32.0 基线。

**不兼容项**：无。旧 PC → 手机端页面 caps.mic=false 降级；旧手机 → PC 端 caps 不置位，
`MIC_REQ` 不会到来，服务空转。

---

## 10. 里程碑与工作量

| 阶段 | 内容 | 预估 |
| --- | --- | --- |
| Phase 0 | `pc/tools/mic_probe` 四项门禁（解码/ASC/渲染闭环/默认录音切换） | 0.5–1 d |
| Phase 1 | 协议 v1.10：protocol.md + 6 向量 + 双端 ProtocolConsts/Messages/FrameCodec + 单测 | 0.5 d |
| Phase 2 | 安卓：MicStreamController + 权限/FGS 动态类型 + 「音频」页追加麦克风区块 + 标题/自动化入口 | 1–1.5 d |
| Phase 3 | PC：AacDecoder + WasapiRenderClient + 端点配对/接管 + MicStreamService + AgentHost/CLI | 2–3 d |
| Phase 4 | PC 设置页麦克风卡片 + AgentSettings 双改 | 0.5 d |
| Phase 5 | 单测补全 + 真机 androidTest + E2E 十场景 + 文档（mic-acceptance）+ 任务继承/经验 | 1–1.5 d |
| **合计** | | **≈5.5–8 个工作日（M–L）** |

**版本**：`versionCode 44 / versionName "0.33.0"`；协议 v1.10；合 main 后 tag `0.33.0-done`。

---

## 11. 决策清单（已全部确认）

| # | 决策 | 推荐选项 | 状态 |
| --- | --- | --- | --- |
| D1 | PC 交付方式 | 第三方虚拟声卡（CABLE Input 写入 / CABLE Output 应用选用，可自动接管默认录音） | ✅ 已确认 |
| D2 | 编码/码率 | AAC-LC mono 48 kHz / 48 kbps（手机编码，PC MF 解码） | ✅ 已确认 |
| D3 | 默认录音自动接管 | 可选开关，**默认关**，首次确认；停流/断线/崩溃还原 | ✅ 已确认 |
| D4 | 安卓入口 | **并入「音频」页双区块**（抽屉保持 7 项，标题→「音频」） | ✅ 已确认 |
| D5 | 与大块传输互斥 | 不挂起麦克风（实时优先，抖动由 PC 缓冲吸收） | ✅ 按推荐实施 |
| D6 | 启停时机 | 仅手动开启，绝不随连接自动开麦 | ✅ 按推荐实施 |
| D7 | 格式协商 | 手机发 MIC_CFG（含 ASC）→ PC 配置解码器/渲染器 | ✅ 按推荐实施 |

> 审核通过后：先在 `任务继承.md` 登记本方案与决策结论，再按 §10 阶段动工；
> 动协议前先完成 `docs/protocol.md` + `test-vectors.json` 三同步（经验 #6）。