# M2 报告 — 热键 / 剪贴板文本 / 手柄三帧

> 日期：2026-11-27
> 范围：`pc/`（未提交）；设备：Xiaomi Pad 5 Pro（M2105K81AC）+ Win10 19044
> 计划依据：[docs/qt-rewrite-plan-v2.md](../../docs/qt-rewrite-plan-v2.md) §5.4/§5.5、§7.3 M2

## 本批完成

| 能力 | 状态 | 证据 |
|------|------|------|
| HOTKEY 预设（media VK/Windows 键） | 完成 | 真机音量 14%→16%→14%；`--probe hotkey` 14→16→14 |
| HOTKEY_KEYS 1–8 步键序 | 完成（单测） | 2 步顺序/50ms 步间；真机自定义按钮待走查 |
| TapKey 扫描码路由 + 修饰键 + hold | 完成 | 媒体键实证（经验 #41 回归路径 C++ 复现） |
| hotkeys.json 默认/自定义/容错 | 完成 | 11 预设默认生成、用户覆盖、坏 JSON 回退 |
| 配置目录 D10 | 完成 | `%LOCALAPPDATA%\SimpleTouch\Agent`；旧 `config/` 自动导入；`--config-dir` |
| 剪贴板文本 手机→PC | 完成 | 手机文本页 → PC 剪贴板逐字精确 `Phone2PC_M2_OK` |
| 剪贴板文本 PC→手机 | 完成 | PC `PC2PHONE_M2_OK`/`AfterPhone` → 手机文本页预览 + 日志「PC 剪贴板同步」 |
| 防回环 | 完成 | WindowsClipboard 程序化写入登记 + Session 手机文本比对 |
| 手柄 TAP/BTN/AXIS | 完成 | ViGEm 虚拟 X360；XInput 回读 A/B/轴/复位全过 |
| 动态 caps bit6–8 | 完成 | 手机日志 `HELLO caps=0xdbff`（=0xda3f + 0x1c0） |
| 断线重连 | 完成 | 杀 App → 1s/2s 退避 → 第 3 次尝试握手成功；重连后触摸板可注入 |
| UI 壳层 / 连接页 | 完成 | AppController + 真实启动/停止/重连；UIA 0 失败 |

## 输入完整层

- `HotkeyMap`（`st_domain/config/hotkey_map.*`）：与 .NET `HotkeyMap.cs` 语义一致
  （presetId 4 位十六进制键、name/vk/mods/holdMs；缺省 30ms；文件缺失自动生成 11 项）。
  坏 JSON/空 presets 回退默认并返回错误（.NET 会抛异常终止启动，这里选择可恢复）。
- `--config-dir`：显式目录优先；否则 `%LOCALAPPDATA%\SimpleTouch\Agent`；
  `importLegacyConfigFile` 在目标缺失时从 `<exe>/config/` 复制（D10）。
- `IInputInjector::tapKey(vk, mods, hold)`：
  - 媒体/扩展键走 **扫描码路由**（E0 前缀；0xAD→0x20、0xAF→0x30、0xB0→0x2E、
    0xB1→0x10、0xB2→0x19、0xB3→0x22、0xB4→0x24），普通键走 wVk；
  - mods 按 Ctrl/Shift/Alt/Meta 顺序按下、抬键后按同序抬起；hold 限制 10–200ms；
  - 注入线程串行，因此无需额外 TapKey 锁。
- `InjectWorker` 新增 TapKey/HotkeySequence 命令：序列在注入线程执行，
  `hold=30ms`、步间 `50ms`，断线 abort 检查；统计 `tapKeys`/`hotkeySteps`。
- `Session`：HOTKEY 查表并注入；未知 presetId 只记 warning（兼容规则）；
  HOTKEY_KEYS 原样执行。

## 剪贴板文本

端口化：`st_domain/ports/i_clipboard_port.h` + `st_platform/windows_clipboard_port.*`。

- Windows 端口自带 `QThread`；`WindowsClipboard` 在 worker 线程创建（QTimer 亲和），
  提供异步 `writeText`、一次性 `readText`、文本变更回调。核心线程永不 `OpenClipboard`。
- 手机→PC：`CLIPBOARD_SET` 按帧累积（≤512KiB）→ FIN 后 `writeText`；
  先登记 `last_from_phone_text_`，随后的本地变更事件同内容则跳过回推。
- PC→手机：本地文本变更 → latest-wins 待发；`split_text(4096)` 分帧；
  每帧完成回调驱动下一帧（Interactive 车道，避免 Bulk/图片分帧交错）；
  512KiB 上限；同内容重复不重发。
- 握手完成：一次性「连接补推当前 PC 剪贴板」；文本**不**依赖对端 caps
  （.NET 0.29+ 语义；Android caps 0xFC20 不含 CLIPBOARD 位，仅图片同步使用该位）。
- 回环：`WindowsClipboard::setText` 更新内部 `last_` 快照（0.29 既有机制），
  Session 再做一次手机文本比对；实测手机推送后 PC 剪贴板变更未被回推。

## 手柄三帧（GAMEPAD_TAP/BTN/AXIS）

- 原生依赖：`third_party/vigem/ViGEmClient.dll` 从既有 MIT NuGet
  `Nefarius.ViGEm.Client 1.21.256` 的 costura64 资源提取（与 .NET 0.37.0 同一原生库），
  随 exe 复制；`LoadLibraryW` 动态绑定，驱动/DLL 缺失时 `available()=false` 优雅降级。
- `st_platform/vigem_gamepad.*`：VIGEM_ERROR_NONE=0x20000000、XUSB_REPORT 12B
  （wButtons/两扳机/左摇杆 XY/右摇杆 XY）；TAP=down→hold→up 且按下集合存在时恢复按下态；
  BTN 按住集合幂等；AXIS 左摇杆；releaseAll 全清并回中。
- `InjectWorker`：新命令 GamepadTap/Btn/Axis 在注入线程串行；ReleaseAll 同时
  `ReleaseAllKeys` + 手柄复位（断线防卡键/卡轴）。
- `Session`：TAP hold 30ms；BTN/AXIS 分派；AXIS 计数；握手 caps 动态加
  GAMEPAD|GAMEPAD_BTN|GAMEPAD_AXIS（0x1C0）。
- 真机断言 `--probe gamepad`（XInputGetState 轮询）：

```text
[vigem] virtual Xbox 360 gamepad ready
gamepad: user=0 A down=yes up=yes
gamepad: tap B seen=yes up=yes
gamepad: axis seen=yes (lx=20000 ly=-15000) center=yes
gamepad: releaseAll dirty=yes cleared=yes
gamepad probe: 0 failure(s)
```

- 蓝牙会话握手：手机日志 `HELLO: SimpleTouch.PC ver=1 caps=0xdbff`，动态位生效。
- **未做**：手机摇杆组件的手柄按键/轴模式真机走查（需在平板画布新建摇杆并切输出模式）；
  PC 端协议编解码/AXIS 限频由向量与单测覆盖，Android 端 0.21–0.23 已有 .NET 实机结论。

## 断线重连（`st_host/LinkRunner`）

- 新增 `st_host` 组合根：`LinkRunner` 持有**每链路**的
  `RfcommTransport + FrameWriter + Session`；`CoreExecutor/InjectWorker/剪贴板/手柄/热键`
  为宿主生命周期服务。
- 退避表与 .NET `AgentHost.BackoffDelayMs` 一致：1s → 2s → 4s → 8s → 15s → 30s 封顶；
  `--reconnect N` 限制总重试次数（不带数字时=100，受 `--seconds` 截止约束）；握手成功
  重置重试计数并统计 `reconnects`。
- 每链路带 generation；transport 回调 → core 的任务先校验 generation，拆除链路时先
  失效 generation 再 `core.flush`，避免旧链路回调触达已销毁 Session。
- `LinkRunner` 拆除延迟到 queued 事件（不在 transport 信号栈内 delete），并在队列
  任务里按「session 结束 → writer.stop → transport.stop → reset」逆序清理。
- `RfcommTransport::startByName` 改为**异步发现**（不再嵌套 QEventLoop），避免发现
  事件在 start 栈内触发拆除；`Session` 析构清空剪贴板端口回调（宿主端口跨链路复用），
  连接补推的 read 回调用 `QPointer` 守卫。
- CLI `--session` 已整体走 `LinkRunner`；`--ping` 保留直连路径并回归通过
  （按名异步发现 RTT 47ms / 按地址 46–63ms）。

### 真机 E2E（杀 App → 自动重连 → 继续注入）

```text
link: 连接断开（Remote host closed connection）；1.0 秒后重试（1/5）
link: 第 2 次重连尝试…
link: 连接断开（Service cannot be found）；2.0 秒后重试（2/5）
link: 第 3 次重连尝试…
link: RFCOMM 已连接，握手中…
link: 已连接 M2105K81AC (ver=1 caps=0x0000fc20)
[session] peer HELLO …；触摸板滑动 → 光标 468,624 → 1011,624
link stats: attempts=3 reconnects=1 lastDelay=2000ms
```

## UI 壳层 / AppController（M2-D）

- `st_host/AppController`：宿主组合根，持有 settings/hotkeys/CoreExecutor/InjectWorker/
  剪贴板端口/ViGEm 手柄/LinkRunner；向 UI 投影
  `stateChanged/connected/linkEnded/errorOccurred/gaveUp/logLine/clipboardReady`。
- `st_domain/AgentSettings`：`settings.json` 读写，**保留未知键**（兼容 .NET 0.37.0
  配置），新增 `btAddress`/`reconnectRetries`；moveScale/reconnect 越界钳制。
- 壳层（复用 Phase-0 窗口骨架）：
  - 连接页：目标设备/蓝牙地址/断线重连次数/启动连接/断开/状态/手柄/剪贴板/日志表；
  - 设置页：指针灵敏度滑杆**实时保存**、配置目录与能力概览；
  - 日志页：qInstallMessageHandler 汇总的完整运行日志；
  - 托盘：启动/断开/打开/退出，状态变化更新 tooltip；单实例激活主窗口。
- `--gate` 保留 Phase-0 模拟行为，UIA 回归 **20/20 PASS**；
  新 `--autostart` 供 E2E/无人值守启动；`--config-dir` 选择配置目录。

### UIA + 真机 E2E

```text
window found: SimpleTouch Agent
status='连接状态: 已连接: M2105K81AC (ver=1 caps=0x0000fc20)'
device='Xiaomi Pad 5 Pro'
Invoke 断开 → status='连接状态: 已停止'，start enabled
Invoke 启动连接 → status='连接状态: 已连接…'
slider 100 → 150 → settings.json moveScale=1.5
secondary instance activated the primary window（进程数保持 1）
gate probe: 20/20 PASS
```

## 真实设备 E2E

**输入**

```text
手机「音量+」→ PC volume 14% → 16%；「音量−」→ 14%（Session HOTKEY presetId=1/2）
--probe hotkey（真实 SendInput）: 14.0% → 16.0% → 14.0% PASS
```

**剪贴板 PC→手机**

```text
Set-Clipboard PC2PHONE_M2_OK
[session] PC clipboard → CLIPBOARD_SET (14 chars, 1 frames)
手机文本页预览 = PC2PHONE_M2_OK；手机日志「PC 剪贴板同步 (14 字符)」
再设 AfterPhone → 手机预览同步更新
```

**剪贴板 手机→PC**

```text
手机文本页输入 Phone2PC_M2_OK → 「发送到 PC 剪贴板」
[session] CLIPBOARD_SET ← phone (14 chars) → PC clipboard
PowerShell Get-Clipboard = Phone2PC_M2_OK
```

## 测试

```text
st_tests: 78 cases / 1162 assertions, 0 failed
  hotkey_map               5
  inject_worker            9（+TapKey/序列/手柄）
  session                 16（+HOTKEY/HOTKEY_KEYS/剪贴板/手柄 8 例）
  link_runner              1（退避表）
  agent_settings           3（默认/未知键保留/钳制）
  既有 protocol/DIB/执行器/车道/会话 44
--selftest: 78 vectors, 0 failed
```

## 本批抓出的问题

1. **CoreExecutor::isCoreThread() 恒 false**：`start()` 在创建线程前就置 `started_=true`，
   而 loop 只在 `!started_` 时记录 `thread_id_`，导致跨线程判断失效（剪贴板
   push-on-connect 测试顺序相关失败暴露）。修复：loop 每次进入都记录当前线程 id。
2. **文本剪贴板不能按 peer caps 门控**：真机 HELLO caps=0xFC20 不含 CLIPBOARD 位，
   早期实现因此完全不推送；对齐 .NET「文本只看 PC 开关，图片才看 caps」后闭环。
3. **XInput 用户索引只能在虚拟手柄上报后探测**：构造期读不可靠；探针先用
   按下 A 扫描 user0–3 找索引，再做 TAP/AXIS/ReleaseAll 断言。
4. **会话测试 drain 需要多轮**：剪贴板分帧的下一帧由写完成回调 post 回 core，
   单轮 core→writer→worker 会在第二帧入队前返回；测试改为 4 轮稳定收敛。
5. **在 `errorOccurred` 回调内同步 `QBluetoothSocket::close()` 会崩溃**：WinRT 后端在
   信号返回后访问已关闭的 socket handler（连接失败路径 100% 段错误）。改为
   `QTimer::singleShot(0, socket, close)` 后连接失败/重试闭环。
6. **链路拆除不能发生在 transport 信号栈内**：同步 delete transport/writer 会让
   emitter 返回后访问已销毁对象。`LinkRunner` 用 queued 事件延迟拆除，并用
   generation 让旧回调失效。

## M2 结论与后续

M2 的 DoD（热键/手柄/滚轮/拖拽、剪贴板文本、断线重连、托盘/连接页）已全部落地；
文件/剪贴板/音频等完整页面属后续里程碑。剩余人工走查：HOTKEY_KEYS 自定义按钮、
手机摇杆手柄按键/轴模式；热键配置重载入口留待 UI 完整页。下一里程碑 **M3 局域网直连**。