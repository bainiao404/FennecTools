# 0.33.0 手机麦克风输入验收（手机 → PC 音频上行）

> 验收日期：2026-11-25｜版本 `versionCode 44 / versionName "0.33.0"`｜协议 **v1.10**（MIC_* 家族 + caps bit13）
> 关联：`docs/mic-input-plan.md`（设计方案 v1.1）、`docs/protocol.md` §4 MIC_*、`docs/audio-acceptance.md`
> 设备：Xiaomi Pad 5 Pro（M2105K81AC，Android 11/API 30）+ 本机 Win10 21H2 + VB-CABLE
> 分支：当前工作树（含 0.31/0.32 未提交改动；0.33.0 改动未单独提交）

## 1. 交付摘要

手机采集麦克风 → MediaCodec AAC-LC 48 kHz mono 48 kbps → RFCOMM `MIC_DATA` → PC
MF AAC 解码 → WASAPI 渲染到虚拟声卡播放端点（CABLE Input）→ 应用从 CABLE Output 取到手机麦克风。
协议与 AUDIO_* 同布局、方向相反；caps bit13 动态（解码器 + 端点对可解析）。可选默认录音接管
（默认关，首次确认，停流/断线/崩溃还原），与音频镜像/驱动模式做双向回环守卫。

| 端 | 新增/修改 |
| --- | --- |
| 协议 | `docs/protocol.md` v1.10（0x3F/0x42–0x45，避开 PING/PONG 0x40/0x41）、6 条向量（总 62）、双端 ProtocolConsts/Messages/FrameCodec |
| 安卓 | `MicStreamController`（采集/编码/阻塞发送）、`MicStreamUi`+`MicStreamMath`、音频页「麦克风输入」区块、RECORD_AUDIO 权限、FGS 动态 microphone 类型、`auto_mic`/`auto_mic_tone` 自动化入口 |
| PC | `AacDecoder`（MF 解码）、`WasapiRenderClient`（AUTOCONVERTPCM）、`WasapiCaptureClient`（诊断录音）、`MicEndpointManager` 扩展（录音枚举/配对/默认录音切换）、`MicInputRouter`（状态文件/崩溃恢复）、`MicStreamService`（抖动缓冲/STAT/回环守卫）、设置页麦克风卡片、`--mic-route`/`--mic-record` CLI |

## 2. 自动化测试

| 套件 | 结果 |
| --- | --- |
| PC 单测 | **234/234**（原 211 + 23：帧向量 +7 条 MIC；端点配对 9；路由状态 3；解码回环 2；麦克风设置 2） |
| 安卓 JVM | **573/573**（debug+release 双变体；新增 MicStreamMath 8 例 ×2 = 16） |
| 真机 androidTest | **184/184**（workspace 122 + app 40 + clipboard 14 + **feature/audio 5** + touchpad 3） |

## 3. 真机 E2E 结果

环境：干净链路（手机 WiFi 状态未强制关闭；音量临时调至 130/150 后已还原为 10）。

| # | 场景 | 结果 |
| --- | --- | --- |
| 1 | 音频页双区块 | 输出区块 `audio_toggle` 零回归；麦克风区块 caps/权限/按钮/说明卡渲染正确 |
| 2 | 握手/协议 | 手机 HELLO caps=`0x3C20`（含 MIC 0x2000）；PC 日志 `MIC_REQ on=1` → `MIC_CFG codec=1 sr=48000 ch=1 kbps=48 asc=2B`；稳态 **46–53 帧/s** |
| 3 | 渲染缓冲 | 稳态 `padding=36–120ms`、queue 0–3、欠载 0（启动 1 次）；少量一次性丢帧（WiFi 共存抖动，<15 帧/会话） |
| 4 | 声学闭环 | `auto_mic` + `auto_mic_tone`（1 kHz 3 s）：CABLE Output 录音 10 s，前 2 s RMS **13443/11220**、正斜率过零 **967/1018 次/s**（≈1 kHz），语音带明确可辨 |
| 5 | 默认录音接管 | 开麦后 `--mic-route default` = CABLE Output；`mic-route-state.json` 双 id；停止后还原 UGREEN USB 麦克风、状态文件删除 |
| 6 | 断线还原 | 流送中 force-stop App → 会话结束 → 默认录音立即还原（日志 `麦克风: 已还原默认录音设备`） |
| 7 | 崩溃自恢复 | 流送中强杀 Agent（默认停在 CABLE Output，状态文件保留）→ 重启 Agent 日志 `检测到上次接管未恢复，已还原默认录音设备`；复读默认=UGREEN |
| 8 | 回环冲突 A（先音频后麦克风） | 驱动模式音频流送（采集 CABLE Input）时点开麦 → 服务 `MIC_STOP(4)`；手机显示「端点冲突：PC 正把系统声音写入同一虚拟声卡…」并给「重试」 |
| 9 | 回环冲突 B（先麦克风后音频） | 麦克风流送中点开音频 → PC 拒绝开流（日志明确原因），手机音频页显示「PC 端音频启动失败…」；麦克风继续 47 帧/s |
| 10 | 息屏持续 | 开麦后息屏 15 s：PC 端仍 46–48 帧/s、欠载 0（FGS 动态 microphone 类型生效） |
| 11 | 并发触摸板 | 麦克风 47 帧/s 同时触摸板滑动 **4 move/s**（PC 吞吐行与 MIC 诊断行同时可见） |
| 12 | 停止路径 | 手机「停止麦克风」→ `MIC_REQ on=0` → 停流 + 默认录音还原 + UI 回落；无残留状态文件 |
| 13 | 权限 | `pm grant RECORD_AUDIO` 后可用；未授权时按钮禁用并提示（UI 测试覆盖） |

未执行/需人工：
- 文件互传期间麦克风并发的吞吐压测（设计 D5 不挂起；本次仅验证触摸板并发）；
- PC 设置页麦克风卡片的人工点击走查（构建通过，绑定与既有音频卡片同模式）；
- 真实会议软件（微信/Teams）听感、延迟主观评价、回声程度、5 GHz WiFi 对比。

## 4. E2E 暴露并修复的真问题

1. **AAC 解码器不能复用已挂缓冲的输出样本**：第二次 `ProcessOutput` 返回 `E_FAIL (0x80004005)`。
   改为每次输出新建 `IMFSample + IMFMediaBuffer`（≈5 KB/帧 × 47 帧/s），解码回环 46 帧样本数 46080 通过。
2. **驱动模式「停止音频」不还原默认输出（0.28.0 回归）**：显式 `StopStream` 先置 `_streamCts=null`，
   循环 finally 的 `isCurrent` 判定为 false，永不执行 `_router.Restore()`；直到 E2E 冲突场景才发现。
   修复：`StopStream(restoreRoute=true)` 内同步还原（幂等），E2E 复测默认输出 CABLE Input → Realtek。
3. **自动开麦请求落在 PC 握手窗口被丢弃**：`auto_mic` 在 channel 建立即发 `MIC_REQ`，偶发 PC 侧
   `Handshake` 尚未启动事件循环 → 静默丢失。修复：自动化路径等待对端 `caps.mic` + 500 ms 余量
   （仅测试入口；手动开麦不受影响）。
4. **adb `-e` 传的是字符串**：`getBooleanExtra("auto_mic_tone")` 恒 false，声学音调从未播放（前几轮
   E2E 录音全静音即此因）。修复：布尔/字符串两种形态都接受。
5. **MIC 家族 opcode 不能取 0x40/0x41**（已被 PING/PONG 占用）：实际落地为 `0x3F + 0x42–0x45`；
   设计文档与协议文档已同步。

## 5. 复现命令（摘录）

```bash
# 手机侧（权限已授予）
adb shell am force-stop com.simpletouch.app
adb shell am start -n com.simpletouch.app/.MainActivity -e auto_mic on -e auto_mic_tone true

# PC 侧（先启动 App 监听，再启动 Agent；E2E 用干净链路）
dotnet run --project pc/SimpleTouch.Agent -- "Xiaomi Pad 5 Pro"
dotnet run --project pc/SimpleTouch.Agent -- --mic-route list
dotnet run --project pc/SimpleTouch.Agent -- --mic-route default
dotnet run --project pc/SimpleTouch.Agent -- --mic-record "D:/tmp/mic.wav" 10

# 自动化回归
dotnet test pc/SimpleTouch.Agent.Tests
cd android && ./gradlew test connectedDebugAndroidTest
```

## 6. 遗留与风险

| 项 | 说明 |
| --- | --- |
| 文件互传并发 | 未做吞吐压测；设计不挂起麦克风（MIC 仅 ~6 KB/s），但 95 KB/s 文件流下抖动需实测 |
| 2.4 GHz WiFi 共存 | 仍会出现一次性丢帧（本次会话 ≤15 帧）；建议 5 GHz/关 WiFi |
| 回声 | 手机同时开音频输出且外放时存在回声；本版不做 AEC，说明卡建议耳机 |
| 虚拟声卡依赖 | 与驱动模式相同（VB-CABLE/VAC/VoiceMeeter）；未装时 caps.mic=false、手机灰显 |
| 单声道/48k | MF AAC **编码器**不接受 mono（探针）；生产链路编码在手机（MediaCodec 支持），PC 解码器 mono 配置已实证 |

## 7. 版本与文档

- 安卓 `versionCode 44 / versionName 0.33.0`；PC `SimpleTouch.Agent` `<Version>0.33.0</Version>`。
- 协议 `docs/protocol.md` v1.10 + `docs/protocol/test-vectors.json` 62 条（双端同源）。
- 新增 `docs/mic-input-plan.md`（方案 v1.1）与本文。
- `任务继承.md` / `docs/archive/feature-proposals-0.8.x.md` / `docs/ui-drawer-acceptance.md`（音频页标题）已同步。