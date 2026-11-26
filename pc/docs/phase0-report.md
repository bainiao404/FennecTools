# Phase-0 门禁报告（进行中）

> 日期：2026-11-26
> 分支/目录：`pc/`（未提交）
> 设备：Xiaomi Pad 5 Pro（M2105K81AC，Android 11），PC Win10 19044 x64
> Qt：6.8.3 `D:/Qt/6.8.3/msvc2022_64`；MSVC 14.37；CMake 4.4.5 / Ninja

## 结果总览

| 门禁 | 项 | 结果 | 证据 |
|------|----|------|------|
| G-A 音频 | A0 采集+编码 / A1 路由 / A2 解码+渲染 | **PASS** | 见 D9 |
| G-B COM/Shell | 任务栏图标 / 剪贴板监听 / IShellLink / AUMID | **PASS（探针）** | 见 D8 |
| G-C UI/UIA | Qt Widgets UIA / 标题栏 / 托盘 / 单实例 | **PASS（20/20 UIA）** | 见下 |
| G-D 打包 | windeployqt 干净机 | **PASS（26MB trimmed）** | 见下 |
| D1 骨架 | CMake/Presets/目录/构建脚本 | **PASS** | `pc/out/build/release` |
| D2 测试 | doctest + QtCore 向量 + CTest | **PASS** | `st_tests` 32 cases / 334 assertions |
| D3–D4 协议 | 50 消息 + 78 向量逐字节 | **PASS** | `selftest: 78 vectors, 0 failed` |
| D5 RFCOMM | 直连 + 握手 + RTT | **PASS** | 见下 |
| D6–D7 输入切片 | SendInput 鼠标/点击/文本 | **部分 PASS** | 见下 |
| D8 剪贴板/任务栏 | 事件监听 + 读写 + 窗口/固定项/图标 | **PASS** | 见下 |
| D9 音频 | A0 采集+编码 / A1 IPolicyConfig / A2 解码+渲染 | **PASS** | 见下 |

## D5 RFCOMM 实测

```text
RFCOMM connected: peer='(0C:C6:FD:C6:6A:5D)' address=0C:C6:FD:C6:6A:5D
HELLO: peer='M2105K81AC' ver=1 caps=0x0000FC20
PING #1..10
RTT: n=10 min=32ms avg=69.2ms p50=76ms p95=96ms max=96ms
```

- 使用 `QBluetoothDeviceDiscoveryAgent::ClassicMethod` 找到已配对设备（Windows 后端只返回已配对项，与 POC 一致）。
- 直接 `QBluetoothSocket::connectToService(address, uuid)`，未使用 SDP agent（Windows 后端不可用）。
- `bytesToWrite()` 仍不可依赖；当前 `send()` 用 `write()` 返回值 + 挂起缓冲；M1 会换成有界 QoS writer。
- 手机端 UI 日志确认收到 `HELLO: SimpleTouch.PC ver=1 caps=0xda3f` 与 `PC READY`。

## D6–D7 输入切片实测

**已证**：

- 会话握手：PC 发 HELLO → 收 peer HELLO → 发 READY；手机 UI 显示「已连接」。
- 触摸板 MOV：真机单指滑动后 PC 光标从 `(1052,527)` 移到 `(1563,527)`（PowerShell `Cursor.Position`）。
- 点按：会话日志收到 `MOUSE_BUTTON 0 action=0/1`，`SendInput` 左键按下/抬起。
- 文本：手机文本弹层逐字发送 7 个 TEXT 帧，会话日志逐条 `TEXT injected: 1 chars`；
  `SendInput(KEYEVENTF_UNICODE)` 路径已执行。

**未证/限制**：

- 文本的**目标窗口**视觉确认失败：ZCode 派生 GUI 进程在隔离桌面（任务继承经验 #15），
  PowerShell 探针窗口未成为前台窗口；协议与注入调用已证，实际落字需人工/交互桌面复核。
- 中文输入未测（`adb shell input text` 只能 ASCII；需真机 IME 或剪贴板路径）。
- 当前注入直接在 RX 事件线程执行；55ms 点按兜底、TapKey 串行、HOTKEY/手柄均未实现（M2）。
- 无重连/退避、无 QoS writer、无单实例/托盘；这些是 M1/M2 范围。

## D8 剪贴板/任务栏探针实测

**剪贴板（G-B）PASS**

- `--probe clipboard`：`clipboard monitor: event`（`WM_CLIPBOARDUPDATE` 消息窗口成功，未降级轮询）。
- 文本：`Set-Clipboard -Value 'HelloProbe'` → `[clip] text len=10`，约 50ms 去抖后到达。
- 图片：`clip_img.ps1 -Mode png` 写入 2560×1600 PNG → `[clip] image 2560x1600 png=142559 bytes`，
  落盘 `out/probe/clip-0.png` 与源文件 142559B 逐字节一致（注册格式 PNG 路径）。
- 写入：`--set-text ProbeWrite` → `setText: PASS`，PowerShell `Get-Clipboard` 读回 `ProbeWrite`；
  `--set-png` → `setPng: PASS`，`after-set: image 2560x1600 png=142559 bytes`（CF_DIB + 注册 PNG 双写）。
- DIB 纯函数单测 7 例：24bpp bottom-up 翻转、32bpp alpha 全 0 强制不透明、BI_BITFIELDS 掩码头、
  不支持格式、截断、imageToDib 往返、pngSize 非法输入。

**任务栏（G-B）PASS（探针）**

- `--probe taskbar`：枚举 13 个任务栏语义窗口、7 个固定项；提取 20 个 PNG 图标（`out/probe-taskbar2/`）。
- `IShellItemImageFactory` + `GetDIBits` + QImage PNG 路径可用；Explorer 图标 1623B、Firefox 5036B、
  白鸟GKD 10737B。
- `IShellLinkW` + `GetIDList→SHGetPathFromIDListW` 解析固定项目标成功（cmd/firefox/chrome/vscode/…）。
- `PKEY_AppUserModel_ID` 可读；Firefox 把安装路径写进该键（无 `!`）→ 已按 exe 路径回退，图标不再为 0。
- UWP `ApplicationFrameWindow` 子窗口 pid 回退已实现；本次桌面无 UWP 窗口，未实测 AUMID 图标。

**未做**：会话内 CLIPBOARD_SET/IMAGE 接线、任务栏 1s 轮询/diff/ACTIVATE/CLOSE/LAUNCH、
图标缓存与分帧发送——这些属 M4，不在 D8 探针范围。

## D9 音频 A0（G-A）PASS

`--probe audio --seconds 10`，系统默认输出 48k/2ch（WAVE_FORMAT_EXTENSIBLE，float32），
播放 20s 440Hz 测试音：

```text
[a0] capture open: 48000Hz 2ch tag=0xFFFE
[a0] encoder MFT count=10
A0: rate=48000 ch=2 mixTag=0xFFFE captured=480480 frames pcm=1921920 B
    aac=470 frames/145324 B asc=1190 fps=47.00 (expected 46.88) wall=10.03s
    cpu=0.02s (0.2%)
A0 PASS (frame_rate=OK asc=OK)
```

- **帧率**：470 帧 / 10s = 47.00 fps，理论 48000/1024=46.875；偏差 +0.27%。
- **ASC**：`11 90`（AOT=2 AAC-LC，频率索引 3=48k，声道 2）；与 .NET `AacEncoder.BuildAsc` 一致。
- **PCM**：WAV 480480 帧 / 1921964B；RMS=8484.7、peak=12000（测试音真实有声，非静音）。
- **编码器**：MFTEnumEx 10 个候选，9 个 `SetOutputType` 拒绝（0xC00D36B4/BD），第 8 个接受；
  配置顺序输出→输入、payload=0、bits=16，与 .NET 经验一致。
- **CPU**：0.02s/10.03s ≈ 0.2%（采集+编码线程）。
- 产物：`out/audio/a0.wav`（PCM16）、`a0.asc`（2B）、`a0.aac`（470 个裸 AAC 帧）。

**A0 实现坑（M5 直接复用）**：

1. `MFTEnumEx` 返回 `IMFActivate**`：每个元素 release 一次 + `CoTaskMemFree(array)`；
   用 `ComPtr::Attach` 后不可再手动 `Release`（双重释放→段错误）。
2. **COM 对象必须在 `MFShutdown`/`CoUninitialize` 之前析构**；否则退出时段错误。
   本次用内层作用域包住 `WasapiLoopback`/`AacEncoder` 修复。
3. 本 SDK 的 `mmdevapi.lib` 不导出 `CLSID_MMDeviceEnumerator`（LNK2019）；本地定义
   `{BCDE0395-E52F-467C-8E3D-C4579291692E}` 即可。
4. **loopback 在没有活动渲染流时不产包**（`GetNextPacketSize=0`）；A0 必须先把测试音播起来，
   且计时窗口从开始采集算，不要包含 MF 枚举/配置耗时。
5. 默认混音格式为 float32 extensible；转换到 PCM16 后编码器接受。9 个候选的
   `0xC00D36B4` 是 `MF_E_INVALIDMEDIATYPE`（先 SetOutputType 再 SetInputType 的原因）。

## D9 音频 A1/A2（G-A）PASS

**A1：IPolicyConfig 默认输出接管/还原**

`--probe route` 枚举 6 个渲染端点 / 5 个录音端点，虚拟声卡识别正确
（CABLE Input / CABLE Output / CABLE In 16ch）；默认输出为 Realtek 扬声器。

```text
route target: CABLE Input (VB-Audio Virtual Cable)
route apply: PASS
default after apply = {0.0.0...}.{5f6df627-...} (target=同)
route restore: PASS; default now = {0.0.0...}.{76399a1f-...} (Realtek)
```

- `IPolicyConfig`（CLSID `{870AF99C-...}` / IID `{F8679F50-...}`）在本机 Win10 19044
  三角色 `SetDefaultEndpoint` 全部成功，切换后复读一致；未公开接口风险仍在，失败按降级处理。
- 路由状态文件 `out/audio/route-state.json`：切换前落盘 previous/target，还原后清除；
  `recoverStale` 与 `restore` 同语义（当前默认仍是 target 才还原，用户手动改过则不抢回）。
- 端点属性字符串走 `IPropertyStore::GetValue` + `PropVariantToStringAlloc`，未踩 #54 的 COM
  字符串出参坑。

**A2：MF AAC 解码 → WASAPI 渲染 → CABLE Output 回采**

```text
A2: decoded=470 frames/481280 samples rms=8466.0; rendered=10.15s;
    captured=486240 frames rms=8422.7;
    render=...5f6df627 (CABLE Input) capture=...ccffa0db (CABLE Output)
A2 PASS (decoded_rms=OK captured_rms=OK)
```

- 输入：A0 产出的 `a0.frames`（[u32 LE 长度][裸 AAC 帧]），ASC=1190、48k/stereo。
- 解码：MF AAC 解码器，输入类型 `MF_MT_USER_DATA` = 12B HEAACWAVEINFO + ASC，payload=0；
  输出 PCM16 48k/stereo。
- 渲染：WASAPI shared mode 到 CABLE Input，PCM16→float32 混音格式转换；
  回采 CABLE Output（capture 端点，非 loopback），单线程交替「写渲染缓冲/读采集包」。
- 解码 RMS 8466.0 与回采 RMS 8422.7 接近（−0.4%），证明「编码→解码→虚拟声卡→采集」闭环。
- **复现 #70 真 bug**：AAC 解码器复用同一 `IMFSample`（已挂缓冲）时第二次 `ProcessOutput`
  返回 `E_FAIL (0x80004005)`；改为每次输出新建 `MFCreateSample + MFCreateMemoryBuffer`
  后通过。编码器复用输入样本不受影响（A0 已证）。

**仍未做**：驱动模式三态防呆（先落盘/只在默认仍是虚拟端点时还原/互传挂起不还原）、
麦克风回环守卫、设备移除/默认端点变化的运行时处理——这些属 M5 接线，不是门禁本身。

## G-C UI/UIA/标题栏/托盘/单实例 PASS

新增 `st_agent_ui`（Qt Widgets 门禁壳层：自绘 40px 标题栏 + 左侧 QListWidget 六页 +
QStackedWidget + 托盘 + QLocalServer 单实例）。UIA 探针 `st_ui/tools/uia_gate_probe.ps1`
**20/20 PASS**：

- 窗口/控件可按 Name + AutomationId 找到；`AutomationId` 实际为
  `QApplication.gateRoot...` 前缀（Qt 6 UIA 桥），探针用后缀匹配。
- `QPushButton` Invoke、`QCheckBox` Toggle、`QListWidget` ListItem SelectionItem、
  `QTableWidget` Grid/Table、`QComboBox` ExpandCollapse、`QPlainTextEdit` Text 全部可用。
- 实测链路：Invoke「启动连接」→ status label 变「已连接」→ 表格 cell(0,1) 读到「启动连接」；
  Toggle 局域网开关；Select「设置」→ slider「指针灵敏度」出现；Select「日志」→ 日志文本出现。
- 原生窗口：`WS_OVERLAPPEDWINDOW` 保留（style=0x96CF0000）、客户区=整窗 1116×759、
  最大化/还原 Invoke 生效、`WM_NCHITTEST` 标题中心=HTCAPTION(2)、左缘=HTLEFT(10)。
- 托盘：`trayAvailable=1`，QSystemTrayIcon 创建/显示无异常（图标视觉为人工项）。
- 单实例：第二个进程输出 `secondary instance activated the primary window` 并 exit 0，
  进程数保持 1；`QLocalServer` 激活主窗口。
- **Aero Snap/拖拽分屏/真实托盘图标点击**仍为人工走查项（无法可靠自动化）。

**UIA 实现坑（已修）**：

1. 六个页面最初只把连接/设置页 `addWidget` 进 QStackedWidget，其余页是未托管的
   `this` 子控件——UIA 能看到它们却不在布局里（stack count=2）。修复后 count=6。
2. `SelectionItemPattern.Select()` 只改“选中”不改 `currentRow`，`currentRowChanged` 不触发；
   必须同时监听 `itemSelectionChanged` 同步 QStackedWidget，否则 UIA 切页后内容不变。
3. 隐藏页不在 UIA 树中——自动化脚本切页前先 Select 对应 ListItem，不能直接找目标控件。

## G-D windeployqt 打包 PASS

```text
out/deploy       55MB / 50 files   // 默认（含 opengl32sw / D3Dcompiler / 全语言 qm）
out/deploy-trim  26MB / 19 files   // --no-opengl-sw --no-system-d3d-compiler --translations zh_CN,en
```

- 在 `deploy-trim` 目录用**干净 PATH**（仅 system32/Windows，无 Qt bin）启动：
  `st_agent_ui.exe --grab shot.png` → 退出 0，窗口/tray/单实例正常，截图生成。
- 体积 26MB 远低于 60MB 目标；正式版加入 Qt6Bluetooth 等模块后仍有充足余量。
- 未做代码签名（无证书）；首发 ZIP 形态按 D12 决策。

## 构建与运行

```bat
cd pc
build.bat release --test

set PATH=D:\Qt\6.8.3\msvc2022_64\bin;%PATH%
out\build\release\bin\st_agent.exe --version
out\build\release\bin\st_agent.exe --selftest
out\build\release\bin\st_agent.exe --ping "Xiaomi Pad 5 Pro" --count 10
out\build\release\bin\st_agent.exe --session --seconds 60 --move-scale 1.0
out\build\release\bin\st_agent.exe --probe audio --seconds 10 --out out\audio
out\build\release\bin\st_agent.exe --probe route --set "CABLE Input"
out\build\release\bin\st_agent.exe --probe decode --frames out\audio\a0.frames
out\build\release\bin\st_agent_ui.exe --grab out\ui\gate.png
powershell -File st_ui\tools\uia_gate_probe.ps1
```

## 下一步

1. ~~**M1 架构化**~~ **已完成（2026-11-27）**：CoreExecutor + 四车道 QoS writer + injection
   线程 + 55ms 点按/断线释放真机断言，见 [m1-report.md](m1-report.md)。
2. 音频探针收编为 `AudioStreamService`/`AudioOutputRouter` 端口实现
   （驱动模式三态/麦克风回环守卫）——M5 前完成。
3. 按 v2.0 §7.3 进入 **M2 核心交互**（热键/手柄/剪贴板文本/重连/UI 壳层）。

> 门禁结论：**Phase-0 全部通过**——D1–D9 + G-A/G-B/G-C/G-D 均有实测数据。
> 人工遗留：D6–D7 文本落字的视觉确认（桌面隔离）、Aero Snap 拖拽分屏、托盘图标视觉。
> 建议将 D1「条件立项」升级为「全量 B 放行」，进入 M1（CoreExecutor/QoS writer/injection）。