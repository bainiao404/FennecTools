# SimpleTouch 通信协议规范

> **协议版本 v1**（HELLO.ver u16 恒为 1）｜ 修订 v1.1（0.7.0）：新增 HOTKEY_KEYS(0x23) 与 caps bit4 CUSTOM_KEYS，向后兼容 ｜ 修订 v1.2（0.8.0）：新增 FILE_* 文件互传家族(0x31–0x35) 与 caps bit5 FILE，向后兼容 ｜ 修订 v1.3（0.21.0）：新增 GAMEPAD_TAP(0x24) 与 caps bit6 GAMEPAD（虚拟手柄注入），向后兼容 ｜ 修订 v1.4（0.22.0）：新增 GAMEPAD_BTN(0x25) 与 caps bit7 GAMEPAD_BTN（按住式手柄键），向后兼容 ｜ 修订 v1.5（0.23.0）：新增 GAMEPAD_AXIS(0x26) 与 caps bit8 GAMEPAD_AXIS（虚拟手柄摇杆轴），向后兼容 ｜ 修订 v1.6（0.24.0）：新增 TASKBAR_* 任务栏镜像家族(0x27–0x2A) 与 caps bit9 TASKBAR，向后兼容 ｜ 修订 v1.7（0.26.0）：新增 AUDIO_* 音频镜像家族(0x36–0x3A) 与 caps bit10 AUDIO，向后兼容 ｜ 修订 v1.8（0.30.0）：新增 CLIPBOARD_IMAGE(0x3B)/CLIPBOARD_IMAGE_ACK(0x3C) 剪贴板图片同步与 caps bit11 CLIPBOARD_IMAGE，向后兼容 ｜ 定稿：2026-11-17 ｜ 状态：M0 基线
> 本文件是协议的**唯一权威来源**。任何变更必须先改本文件与 `test-vectors.json`，再动双端实现（三同步原则）。
> 双端编解码单测必须加载同一份 `docs/protocol/test-vectors.json`。

## 1. 传输层

- 通道：经典蓝牙 RFCOMM（SPP 语义），可靠有序字节流
- 服务 UUID：`8b6d7c1a-2f4e-4c9b-9a3d-5e1f0a2b3c4d`
- 服务名：`SimpleTouch`
- 连接方向：**Android 为 Server**（`listenUsingRfcommWithServiceRecord`），Windows Agent 为 Client（WinRT `RfcommDeviceService` + `StreamSocket`）
- 前提：两端已完成系统级蓝牙配对（安全 RFCOMM）
- 预留：WiFi(TCP) 通道后续以 `ITransport` 新实现接入，帧格式与消息层完全复用

## 2. 帧格式（所有多字节字段均为小端 LE）

```text
┌──────────┬──────────┬──────────┬───────────────┐
│ len :u16 │ type :u8 │ seq  :u8 │ payload 0..4K │
└──────────┴──────────┴──────────┴───────────────┘
```

| 字段 | 说明 |
| ---- | ---- |
| len | **仅** payload 长度，上限 4096 |
| type | 消息类型，见 §3 |
| seq | 发送方逐帧自增计数（mod 256），用于 RTT 测量与排障 |
| payload | 按消息类型定义，可为空 |

帧头共 4 字节（len 2 + type 1 + seq 1）。接收方按流式读取：先取 4 字节头，再取 len 字节 payload。

## 3. 消息总表

| type | 名称 | 方向 | payload 长度 | 说明 |
| ---- | ---- | ---- | ---- | ---- |
| 0x01 | HELLO | 双向 | ≥7 | 握手：版本/能力/设备名 |
| 0x02 | READY | PC→手机 | 0 | PC 端就绪（注入器可用） |
| 0x10 | MOUSE_MOVE | 手机→PC | 4 | 指针相对移动（手机端已做加速度） |
| 0x11 | MOUSE_BUTTON | 手机→PC | 2 | 按键按下/抬起 |
| 0x12 | MOUSE_SCROLL | 手机→PC | 2 | 滚轮/水平滚动 |
| 0x20 | KEY | 手机→PC | 3 | 按键事件（HID Usage ID 编码） |
| 0x21 | TEXT | 手机→PC | ≥1 | Unicode 文本直注（可分帧） |
| 0x22 | HOTKEY | 手机→PC | 2 | 预置快捷键/媒体动作（PC 端映射表决定实际键序） |
| 0x23 | HOTKEY_KEYS | 手机→PC | 3+2n | 自定义快捷键键序直传（v1.1/0.7.0，n=count 步数） |
| 0x24 | GAMEPAD_TAP | 手机→PC | 1 | 手柄按键单次点按（v1.3/0.21.0，PC 端 ViGEm 虚拟手柄注入） |
| 0x25 | GAMEPAD_BTN | 手机→PC | 2 | 手柄按键按住式按下/抬起（v1.4/0.22.0，PC 端 ViGEm 虚拟手柄注入） |
| 0x26 | GAMEPAD_AXIS | 手机→PC | 4 | 虚拟手柄左摇杆轴连续量（v1.5/0.23.0，状态帧可合并限频） |
| 0x27 | TASKBAR_SYNC | PC→手机 | 可变（≤4096） | 任务栏应用快照（v1.6/0.24.0，全量快照语义，见 §4） |
| 0x28 | TASKBAR_ACTION | 手机→PC | 9 | 任务栏动作：激活/最小化切换、关闭、启动固定项（v1.6/0.24.0） |
| 0x29 | TASKBAR_ICON_REQ | 手机→PC | 16 | 请求应用图标（v1.6/0.24.0，拉取模式） |
| 0x2A | TASKBAR_ICON | PC→手机 | ≥17 | 应用图标数据（PNG，可分帧；v1.6/0.24.0） |
| 0x30 | CLIPBOARD_SET | 双向 | ≥1 | 剪贴板同步（可分帧） |
| 0x31 | FILE_OFFER | 发起→接收 | 可变（≤297） | 文件互传元数据通告（v1.2/0.8.0，见 §4） |
| 0x32 | FILE_ACCEPT | 接收→发起 | 2 | 文件互传应答（同意/拒绝/忙） |
| 0x33 | FILE_DATA | 发起→接收 | 1..4096 | 文件数据块（数据 ≤4095B） |
| 0x34 | FILE_CANCEL | 双向 | 2 | 取消进行中的传输 |
| 0x35 | FILE_RESULT | 接收→发起 | 2 | 传输结果（校验/写入） |
| 0x36 | AUDIO_REQ | 手机→PC | 1 | 音频镜像启停请求（v1.7/0.26.0，PC 端 WASAPI loopback 采集→AAC 推流） |
| 0x37 | AUDIO_CFG | PC→手机 | ≥11 | 音频流参数通告（codec/采样率/声道/码率/ASC，见 §4） |
| 0x38 | AUDIO_DATA | PC→手机 | 1..4095 | AAC 音频帧（数据 ≤4095B，一帧=1024 样本） |
| 0x39 | AUDIO_STAT | 手机→PC | 6 | 播放缓冲状态回报（每秒一次，诊断用） |
| 0x3A | AUDIO_STOP | PC→手机 | 1 | 音频流结束（正常/失败/挂起） |
| 0x3B | CLIPBOARD_IMAGE | PC→手机 | ≥10 | 剪贴板图片（PNG，可分帧；v1.8/0.30.0，见 §4） |
| 0x3C | CLIPBOARD_IMAGE_ACK | 手机→PC | 5 | 图片同步结果回报（v1.8/0.30.0） |
| 0x40 | PING | 双向 | 8 | RTT 测量 |
| 0x41 | PONG | 双向 | 8 | 原样回显 PING 的 payload |
| 0x50 | BYE | 双向 | 1 | 优雅断开 |

## 4. 载荷字段定义

### HELLO (0x01)

```text
┌─────────┬─────────┬──────────┬────────────────┐
│ ver :u16│ caps:u32│ nameLen:u8│ name:UTF-8    │
└─────────┴─────────┴──────────┴────────────────┘
```

- ver：协议版本，当前 = 1。主版本不一致 → 回 BYE(3) 并断开
- caps 能力位（bit0 起）：

| bit | 名称 | 含义 |
| ---- | ---- | ---- |
| 0 | TEXT_INJECT (0x01) | 支持 Unicode 文本直注 |
| 1 | CLIPBOARD (0x02) | 支持剪贴板同步 |
| 2 | MACROS (0x04) | 支持宏 |
| 3 | CONSUMER (0x08) | 支持媒体/consumer 动作（经 HOTKEY 通道） |
| 4 | CUSTOM_KEYS (0x10) | 支持自定义快捷键键序直传（HOTKEY_KEYS，v1.1/0.7.0 起） |
| 5 | FILE (0x20) | 支持文件互传（FILE_* 家族 0x31–0x35，v1.2/0.8.0 起） |
| 6 | GAMEPAD (0x40) | 支持手柄注入（GAMEPAD_TAP，v1.3/0.21.0 起；仅当 PC 端虚拟手柄就绪时置位） |
| 7 | GAMEPAD_BTN (0x80) | 支持按住式手柄键（GAMEPAD_BTN，v1.4/0.22.0 起；与 bit6 同条件，仅当 PC 端虚拟手柄就绪时置位） |
| 8 | GAMEPAD_AXIS (0x100) | 支持虚拟手柄摇杆轴（GAMEPAD_AXIS，v1.5/0.23.0 起；与 bit6 同条件，仅当 PC 端虚拟手柄就绪时置位） |
| 9 | TASKBAR (0x200) | 支持任务栏镜像（TASKBAR_* 家族 0x27–0x2A，v1.6/0.24.0 起；静态位——shell 枚举无外部依赖，PC 端无条件置位） |
| 10 | AUDIO (0x400) | 支持音频镜像（AUDIO_* 家族 0x36–0x3A，v1.7/0.26.0 起；动态位——仅当 PC 端 MF AAC 编码器可用时置位） |
| 11 | CLIPBOARD_IMAGE (0x800) | 支持剪贴板图片同步（CLIPBOARD_IMAGE 0x3B / ACK 0x3C，v1.8/0.30.0 起；静态位——Windows DIB 读取与 GDI+ PNG 编码无外部依赖，PC 端无条件置位） |

### MOUSE_MOVE (0x10)：`dx:i16, dy:i16`（已含加速度的最终增量）

### MOUSE_BUTTON (0x11)

- button：`0`=左键，`1`=右键，`2`=中键
- action：`0`=按下，`1`=抬起

### MOUSE_SCROLL (0x12)：`dx:i8, dy:i8`（正 dy = 向上滚动）

### KEY (0x20)：`code:u8, action:u8, mods:u8`

- code：USB HID Usage ID（Keyboard/Keypad 页 0x07），如 A=0x04；**双端共用词表**（HID 降级模式直通的前提）
- action：同上（0=按下，1=抬起）
- mods 位掩码：bit0=Ctrl(0x01)，bit1=Shift(0x02)，bit2=Alt(0x04)，bit3=Meta/Win(0x08)

### TEXT (0x21) / CLIPBOARD_SET (0x30)

```text
┌─────────┬──────────────────┐
│ flags:u8│ data:UTF-8 字节  │
└─────────┴──────────────────┘
```

- flags bit0 = FIN（最后分帧标记）。单帧发送时 flags=0x01
- 超过 4095 字节的内容按 UTF-8 码点边界分帧；接收方按序拼接至 FIN
- TEXT 的 data 必须是完整 UTF-8 码点序列，不跨帧拆码点
- CLIPBOARD_SET 为**双向**（PC→手机 推送；手机→PC 写入 PC 剪贴板），语义与 TEXT 分帧规则完全一致

### HOTKEY (0x22)：`presetId:u16`（M2 细化枚举见下表；映射表存于 PC 端 JSON 配置）

presetId 枚举表（协议 v1，M2 定稿）：

| presetId | 常量名 | 名称 | 类别 | PC 默认映射（hotkeys.json 可改） |
| -------- | ------ | ---- | ---- | -------------------------------- |
| 0x0001 | VOLUME_UP | 音量+ | consumer | VK_VOLUME_UP (0xAF) |
| 0x0002 | VOLUME_DOWN | 音量− | consumer | VK_VOLUME_DOWN (0xB0) |
| 0x0003 | VOLUME_MUTE | 静音 | consumer | VK_VOLUME_MUTE (0xAD) |
| 0x0004 | PLAY_PAUSE | 播放/暂停 | consumer | VK_MEDIA_PLAY_PAUSE (0xB3) |
| 0x0005 | MEDIA_PREV | 上一曲 | consumer | VK_MEDIA_PREV_TRACK (0xB1) |
| 0x0006 | MEDIA_NEXT | 下一曲 | consumer | VK_MEDIA_NEXT_TRACK (0xB2) |
| 0x0007 | PAGE_UP | PgUp | macro | VK_PRIOR (0x21) |
| 0x0008 | PAGE_DOWN | PgDn | macro | VK_NEXT (0x22) |
| 0x0009 | F5 | F5 | macro | VK_F5 (0x74) |
| 0x000A | ESC | Esc | macro | VK_ESCAPE (0x1B) |
| 0x000B | WIN_D | Win+D | macro | Meta + VK_D (0x44) |

- 类别 = consumer 的预设依赖 PC 端 **CONSUMER** 能力位；macro 依赖 **MACROS** 能力位。
  手机端快捷面板按 PC HELLO.caps 门控（禁用不支持类别的按钮）
- 0x0010–0x00FF 预留给 PC 映射表自定义预设；未收录的 presetId 一律忽略并记日志（兼容规则）

### HOTKEY_KEYS (0x23)：`count:u8, steps × (mods:u8, vk:u8)`（v1.1/0.7.0 新增）

```text
┌──────────┬─────────────────────────────────────┐
│ count:u8 │ steps × ( mods:u8 , vk:u8 )         │
└──────────┴─────────────────────────────────────┘
```

- count：步数，**1..8**；0 或 >8 为协议错误，接收方按异常处理断连（与帧长度校验同风格）
- mods：同 KEY 位掩码（bit0=Ctrl 0x01，bit1=Shift 0x02，bit2=Alt 0x04，bit3=Win 0x08）
- vk：**Windows 虚拟键码**（与 hotkeys.json 的 vk 字段同编码；媒体键直接用 VK_VOLUME_UP(0xAF) 等）。
  不用 KEY(0x20) 的 HID 编码——Consumer 页（媒体键）无法表达，且 VK 与 HOTKEY 映射表语义一致
- 语义：手机端自定义快捷按钮的键序直传（键序=宏）。PC 端逐步 `TapKey(vk, mods, holdMs=30)`
  （SendInput 组合按下→保持→抬起），步间 50ms；单帧 ≤17 字节，不分帧
- 门控：PC HELLO.caps bit4（CUSTOM_KEYS）；手机端自定义面板在未握到位时禁用并发提示
- 兼容：旧 PC 按「未知 type 丢弃」忽略；旧手机忽略 caps 未知 bit；双方主版本仍为 1 不触发 BYE(3)

### GAMEPAD_TAP (0x24)：`button:u8`（v1.3/0.21.0 新增）

```text
┌──────────┐
│ button:u8│
└──────────┘
```

- button：手柄按键枚举（见下表），**1..16**（0x01–0x10）；越界为协议错误，接收方按异常处理断连（与 HOTKEY_KEYS count 校验同风格）
- 语义：手柄按键**单次点按**（tap）。PC 端合成 down→保持 30ms→up 注入虚拟手柄
  （ViGEm Xbox 360 目标：面键/肩键/摇杆键/十字键 SetButtonState，扳机 LT/RT 为轴值 255→0）；
  连发经锁串行化（同毫秒重复 down/up 会被 XInput 轮询吞步，与 HOTKEY→TapKey 同机制）
- 门控：PC HELLO.caps bit6（GAMEPAD）——**仅当 PC 端虚拟手柄（ViGEmBus）就绪时置位**，
  未装驱动时 PC 握手无此位、手机端手柄入口灰显降级，其余功能零影响
- 兼容：旧 PC 按「未知 type 丢弃」忽略；旧手机忽略 caps 未知 bit；主版本仍为 1
- 按住式语义由 v1.4 GAMEPAD_BTN(0x25) 承接（见下节）

button 枚举表（协议 v1.3，0.21.0 定稿）：

| button | 常量名 | 名称 | 类别 |
| ------ | ------ | ---- | ---- |
| 0x01 | A | A | 面键 |
| 0x02 | B | B | 面键 |
| 0x03 | X | X | 面键 |
| 0x04 | Y | Y | 面键 |
| 0x05 | LB | LB | 肩键 |
| 0x06 | RB | RB | 肩键 |
| 0x07 | BACK | Back(View) | 功能 |
| 0x08 | START | Start(Menu) | 功能 |
| 0x09 | LS | 左摇杆按下 | 摇杆键 |
| 0x0A | RS | 右摇杆按下 | 摇杆键 |
| 0x0B | LT | LT | 扳机 |
| 0x0C | RT | RT | 扳机 |
| 0x0D | DPAD_UP | 十字↑ | 十字键 |
| 0x0E | DPAD_DOWN | 十字↓ | 十字键 |
| 0x0F | DPAD_LEFT | 十字← | 十字键 |
| 0x10 | DPAD_RIGHT | 十字→ | 十字键 |

- 0x11–0xFF 预留（含 GUIDE 键）；未收录的 button 一律按协议错误处理

### GAMEPAD_BTN (0x25)：`button:u8, down:u8`（v1.4/0.22.0 新增）

```text
┌──────────┬─────────┐
│ button:u8│ down:u8 │
└──────────┴─────────┘
```

- button：同 GAMEPAD_TAP 枚举表（1..16）；越界为协议错误
- down：`1`=按下，`0`=抬起；其余值为协议错误
- 语义：手柄按键**按住式**（区别于 GAMEPAD_TAP 的合成单次点按）——按下/抬起由发送端显式成对发出；
  PC 端直接注入虚拟手柄按下态（ViGEm Xbox 360：面键/肩键/摇杆键/十字键 SetButtonState，扳机 LT/RT 轴值 255↔0），
  并跟踪按下集合；断线时复位全部按下键与轴值（防卡键，同 KEY(0x20) 按住语义的 PC 端兜底）
- 手机端发送序：抬起先于按下（方位切换差分）；单流有序，PC 端内联按序注入（不入线程池，与 TAP 相反——TAP 有 30ms 合成保持才入池）
- 门控：PC HELLO.caps bit7（GAMEPAD_BTN）——与 bit6 同条件（ViGEmBus 就绪才置位）；
  手机端按住式绑定入口按 bit7 灰显（0.21.0 PC 有 bit6 无 bit7 → 新入口自动降级，旧路径零影响）
- 兼容：旧 PC 按「未知 type 丢弃」忽略；旧手机忽略 caps 未知 bit；主版本仍为 1

### GAMEPAD_AXIS (0x26)：`x:s16, y:s16`（v1.5/0.23.0 新增）

```text
┌────────┬────────┐
│ x :s16 │ y :s16 │
└────────┴────────┘
```

- x/y：虚拟手柄**左摇杆**轴值（XInput sThumbLX/sThumbLY 同语义），-32768..32767、0=居中，
  **上推 y 为正**（屏幕坐标 y 向下，发送端已取负）；右摇杆不在此帧范围（0x2B–0x2F 预留）
- 语义：**状态帧**（非增量/非边沿）——每帧携带轴的完整当前状态，可安全合并/丢弃旧值；
  手机端经发送侧 16ms 合并限频（≤62.5 帧/s，仅保留最新值、与上次已发值相同则跳过），
  多个摇杆组件并发安全；抬手/回中发送 (0,0)
- PC 端：直接 `SetAxisValue(LeftThumbX/Y, x, y)` 注入虚拟手柄（ViGEm AutoSubmitReport）；
  跟踪最后轴值供断线复位归零（防推杆卡死，同 GAMEPAD_BTN 按下集合的兜底语义）
- 门控：PC HELLO.caps bit8（GAMEPAD_AXIS）——与 bit6 同条件（ViGEmBus 就绪才置位）；
  手机端轴模式入口按 bit8 灰显
- 兼容：旧 PC 按「未知 type 丢弃」忽略；旧手机忽略 caps 未知 bit；主版本仍为 1

### TASKBAR_* (0x27–0x2A)：任务栏镜像（v1.6/0.24.0 新增）

PC 端把**当前任务栏**（运行中窗口 + 固定未运行项）映射为快照推送到手机，手机任务栏组件渲染图标 dock 并回发动作。**PC 是唯一快照发送方**（轮询 diff 变化才发），图标按**拉取模式**传输。

| type | 名称 | 方向 | payload |
| ---- | ---- | ---- | ---- |
| 0x27 | TASKBAR_SYNC | PC→手机 | `[count:u8][item × count]` |
| 0x28 | TASKBAR_ACTION | 手机→PC | `[id:u64][action:u8]` |
| 0x29 | TASKBAR_ICON_REQ | 手机→PC | `[iconId:16B]` |
| 0x2A | TASKBAR_ICON | PC→手机 | `[iconId:16B][flags:u8][data:≤4079B]` |

item 结构：

```text
┌────────┬─────────┬────────────┬───────────┬────────────────┐
│ id :u64│ state:u8│ iconId:16B │ titleLen:u8│ title:UTF-8   │
└────────┴─────────┴────────────┴───────────┴────────────────┘
```

- count：条目数，**0..32**；>32 为协议错误，接收方按异常处理断连（与 HOTKEY_KEYS count 校验同风格）
- id：**双语义**——运行窗口项 = 窗口句柄 HWND（u64，PC 端会话内校验有效性）；固定未运行项 =
  PC 端为 .lnk 路径生成的稳定 id（MD5 前 8 字节）。手机不解释 id，原样回发 TASKBAR_ACTION
- state：`0`=normal，`1`=minimized，`2`=foreground，`3`=pinned-not-running；其余值为协议错误
- iconId：应用图标标识 = MD5(小写规范化 exe 路径或 AUMID) 16 字节——跨会话稳定，
  手机端以 32 位小写 hex 为磁盘缓存键（命中即免重传）
- titleLen：窗口/固定项标题 UTF-8 字节数，≤60（发送端按码点边界截断）；接收方仅用于展示与无障碍
- TASKBAR_SYNC 为**全量快照**语义：接收方以收到帧整体替换当前列表；PC 端轮询 diff（任一条目
  增删/状态变化）才发送，会话建立时发送一次全量
- TASKBAR_ACTION action：`1`=ACTIVATE（仿真任务栏单击：未在前台→激活/还原，已在前台→最小化），
  `2`=CLOSE（PostMessage WM_CLOSE 语义，由应用自身的保存提示兜底），`3`=LAUNCH（启动固定项）；
  其余值为协议错误。PC 端校验 id ∈ 当前快照集合（窗口 id 集合 ∪ 固定项 id 集合），未知 id
  忽略并记日志（防陈旧 id 误操作）
- TASKBAR_ICON 分帧：flags bit0 = FIN（同 TEXT/CLIPBOARD_SET 风格），data 为 PNG 字节，
  接收方按 iconId 分组累积至 FIN 后落盘解码；PC 端仅响应 TASKBAR_ICON_REQ（拉取模式，
  手机缓存命中不发 REQ），同一图标的分帧顺序发送不与其他图标交错
- 单帧 data 上限 = 4096 − 16(iconId) − 1(flags) = 4079B；64×64 PNG 通常 1–3 帧
- 门控：HELLO.caps bit9（TASKBAR）——**静态位**，PC 端无条件置位（shell 枚举无外部依赖）；
  手机端组件入口按 bit9 灰显降级（text 组件先例）
- 兼容：旧 PC 按「未知 type 丢弃」忽略；旧手机忽略 caps 未知 bit；主版本仍为 1

### FILE_* (0x31–0x35)：文件互传（v1.2/0.8.0 新增，双向）

**单 RFCOMM 会话内多路复用**；同一时刻只允许一个传输进行，新的 OFFER 回「忙」。所有消息首字节均为 `tid:u8`（发起方分配，会话内自增）。

| type | 名称 | 方向 | payload |
| ---- | ---- | ---- | ---- |
| 0x31 | FILE_OFFER | 发起→接收 | `[tid:u8][nameLen:u8][name:UTF-8≤255B][size:u64 LE][sha256:32B]` |
| 0x32 | FILE_ACCEPT | 接收→发起 | `[tid:u8][result:u8]` |
| 0x33 | FILE_DATA | 发起→接收 | `[tid:u8][data:≤4095B]` |
| 0x34 | FILE_CANCEL | 双向 | `[tid:u8][reason:u8]` |
| 0x35 | FILE_RESULT | 接收→发起 | `[tid:u8][result:u8]` |

- nameLen：文件名 UTF-8 字节数，≤255；接收方须**消毒**（剥离路径分隔符）并处理重名后落盘
- size：文件字节数；接收方累计 DATA 字节 == size 即传输结束（**无 FIN 位**，结束由累计字节数判定）
- sha256：源文件完整内容的 SHA-256（发起方发送前一次性算好）；接收方边写边算，完成后比对得出 RESULT
- ACCEPT result：`0`=同意，`1`=拒绝，`2`=忙（已有传输进行中）
- RESULT result：`0`=校验通过，`1`=哈希不符，`2`=大小不符，`3`=写入失败
- CANCEL reason：`0`=用户取消，`1`=源读取失败，`2`=接收端错误，`3`=超时

时序：

```text
发起方(先整文件 SHA-256) → FILE_OFFER → 接收方应答 FILE_ACCEPT
  → (同意) FILE_DATA × n → (累计字节==size) 接收方校验 → FILE_RESULT → 结束
  → (拒绝/忙/超时) 结束
任一方可随时 FILE_CANCEL；断线时双方重置传输状态并删除未完成文件
```

- **两端均自动接收**（0.8.0 产品决策：PC 存入设置目录，手机存入系统下载；手机端交互退化为互传历史界面）：ACCEPT 应在秒级返回，发起方应答超时设 5s（超时即视为链路异常）

- FILE_DATA **不经**输入事件通道：安卓端直走 `RfcommServer.send`（阻塞写即天然背压，避免 UNLIMITED 队列堆积），PC 端走 `SendAsync` 同理
- 门控：HELLO.caps bit5（FILE）；两端各自按**对端** caps 门控发送入口
- 兼容：旧端按「未知 type 丢弃」忽略（见 §6）

### AUDIO_* (0x36–0x3A)：音频镜像（v1.7/0.26.0 新增）

PC 端把**默认渲染端点的播放混音**（WASAPI loopback，镜像模式：本机扬声器照常出声）实时编码为 AAC-LC 流推送到手机播放。**PC 是唯一数据发送方**，手机以 AUDIO_REQ 控制启停。

| type | 名称 | 方向 | payload |
| ---- | ---- | ---- | ---- |
| 0x36 | AUDIO_REQ | 手机→PC | `[on:u8]` |
| 0x37 | AUDIO_CFG | PC→手机 | `[codec:u8][sampleRate:u32 LE][channels:u8][bitrateKbps:u16 LE][ascLen:u8][asc:ascLen B]` |
| 0x38 | AUDIO_DATA | PC→手机 | `[flags:u8][data:≤4094B]` |
| 0x39 | AUDIO_STAT | 手机→PC | `[bufferedMs:u16 LE][underrunCount:u16 LE][droppedFrames:u16 LE]` |
| 0x3A | AUDIO_STOP | PC→手机 | `[reason:u8]` |

- AUDIO_REQ on：`1`=请求开启，`0`=请求关闭。PC 端校验对端 caps.audio 后执行；收到 on=1 后先回
  AUDIO_CFG（流参数通告）再持续 AUDIO_DATA；无法启动（无 MF 编码器/无音频端点/采集失败）回
  AUDIO_STOP(reason=2)。on=0 后 PC 停止发送（不再回帧）
- codec 枚举：`1`=AAC-LC（当前唯一；0 与未收录值按协议错误处理）
- sampleRate/channels：编码采样率（44100/48000 等混音格式率）与声道数（1=单声道 2=立体声）
- bitrateKbps：编码码率（kbit/s，双端仅用于展示；实际帧长由 AAC 流自身决定）
- asc：AudioSpecificConfig 字节序列（AAC-LC 立体声 44.1k 典型 2B），手机端作 MediaCodec 解码器
  csd-0 配置；ascLen 1..5，越界（0 或 >5）为协议错误
- AUDIO_DATA flags：保留位恒 0（连续流无 FIN 语义）；data 为**完整 AAC 帧**（一帧=1024 样本，
  44.1kHz≈23.2ms，128kbps≈372B）；单帧上限 = 4096 − 1(flags) = 4095B；连续流依赖 RFCOMM 可靠有序性，
  无序号/无重传语义
- AUDIO_STAT：手机端每秒回报一次播放缓冲状态（仅诊断，PC 端记日志不参与流控）；bufferedMs=当前
  缓冲毫秒数，underrunCount=欠载累计次数，droppedFrames=队列溢出丢弃累计帧数
- AUDIO_STOP reason：`1`=正常停止（PC 端主动停），`2`=启动失败/采集异常，`3`=挂起（文件互传
  带宽互斥，PC 端暂停推送；互传结束后 PC 重发 AUDIO_CFG+DATA 恢复，手机状态机自动承接）
- 语义约束：AUDIO_DATA **不经**输入事件通道——PC 端走 `SendAsync`（与 FILE_DATA 同背压语义），
  手机端在 BT 读线程直收直喂有界队列（满则丢弃计数，绝不无界堆积）；音频帧与输入事件经同一
  RFCOMM 会话复用，发送侧串行化
- 路由模式（0.28.0）：PC 端可在**镜像模式**（采集系统默认端点，本机扬声器照常出声）与**驱动模式**
  （系统默认输出被接管到第三方虚拟声卡、本机静音）之间切换——**纯 PC 本地采集路由语义，不经协议通告**，
  AUDIO_* 帧/caps 位/版本号全部不变，手机端行为与展示逻辑无需感知
- 门控：HELLO.caps bit10（AUDIO）——**动态位**，仅当 PC 端 MF AAC 编码器可用时置位
  （Windows N 版无 Media Foundation → 无此位，手机端页面降级说明，同 bit6 ViGEm 模式）；
  手机端播放能力恒支持（MediaCodec AAC 全设备标配），两端 HELLO 均声明此位
- 兼容：旧 PC 按「未知 type 丢弃」忽略；旧手机忽略 caps 未知 bit；主版本仍为 1

### CLIPBOARD_IMAGE (0x3B) / CLIPBOARD_IMAGE_ACK (0x3C)：剪贴板图片同步（v1.8/0.30.0 新增）

PC 端检测到剪贴板里是**图片**（无可用文本时）即把其编码为 PNG 推送到手机；手机端按 id 累积、解码校验后
存入本地剪贴板历史并回 ACK。**PC 是唯一图片发送方**（手机→PC 方向仍只有文本 CLIPBOARD_SET）。

| type | 名称 | 方向 | payload |
| ---- | ---- | ---- | ---- |
| 0x3B | CLIPBOARD_IMAGE | PC→手机 | `[id:u32 LE][total:u32 LE][flags:u8][data:≤4087B]` |
| 0x3C | CLIPBOARD_IMAGE_ACK | 手机→PC | `[id:u32 LE][result:u8]` |

- id：PC 端**会话内**自增（从 1 起，回绕跳过 0）；接收方按 id 分组累积
- total：本次 PNG 的**完整字节数**，1..4194304（4 MiB）；**越界即协议错误**，接收方按帧长度校验同风格
  丢弃该 id（回 ACK 2）不断连。每帧重复携带，接收方据此显示进度并在分配前做硬上限校验
- flags：bit0 = FIN（最后分帧标记），单帧发送时 `flags=0x01`；其余位保留恒 0
- data：PNG 原始字节；单帧 data 上限 = 4096 − 4(id) − 4(total) − 1(flags) = **4087B**
- 分帧：帧顺序发送，**同一 id 的分帧不与其他 id 交错**；接收方收到**新 id** 而旧 id 尚未 FIN 时，
  直接丢弃旧 id 的半成品（**latest-wins**，剪贴板语义天然只关心最新内容），不回 ACK
- ACK result：`0`=已入库，`1`=图片解码失败（非 PNG/损坏），`2`=超限或累计字节 ≠ total 丢弃，
  `3`=被新图取代，`4`=本端已关闭图片同步（手机设置开关关闭）无法接收
- 语义约束：CLIPBOARD_IMAGE **不经**输入事件通道——PC 端走 `SendAsync`（与 FILE_DATA/AUDIO_DATA 同背压
  语义），与文本 CLIPBOARD_SET、鼠标键盘事件经同一 RFCOMM 会话复用，**发送侧剪贴板帧统一串行化**
  （同一队列单消费者，避免两组分帧在链路上交错）
- 带宽互斥：单张图片推送期间 PC 端暂停音频镜像（`AUDIO_STOP(reason=3)` 挂起），推送结束后自动
  重发 AUDIO_CFG+DATA 恢复——与文件互传同机制
- 门控：HELLO.caps bit11（CLIPBOARD_IMAGE）——**静态位**，PC 端无条件置位；手机端未声明此位时
  PC 端**不推图片**（文本仍照推，旧 APK 行为零变化）
- 兼容：旧 PC（无此位）→ 手机不会收到图片帧；旧手机（无此位）→ PC 端跳过图片推送；未知 type 丢弃规则兜底

### PING (0x40) / PONG (0x41)：`ts:u64`（发送方毫秒时间戳）。PONG 必须逐字节回显 payload

### BYE (0x50)：`reason:u8`：`0`=正常，`1`=应用退出，`2`=会话被替换，`3`=版本不兼容，`4`=协议错误

## 5. 连接时序

```text
配对（一次性） → RFCOMM 连接
  → 双方各自立即发送 HELLO（互不等待）
  → 各自校验对端 HELLO（版本/能力）；主版本不符 → BYE(3) + 断开
  → PC 发送 READY
  → 事件流（双向 PING 保活 ≥1s 间隔；手机→PC 输入事件）
  → 断线：PC 端退避重连；BYE 为优雅退出
```

## 6. 兼容规则

- 未知 type：**丢弃该帧**（len 前置保证流不脱同步），记录日志
- 未知字段/扩展位：容忍（新版本可加 caps 位与 payload 尾部字段）
- caps 中未知 bit 置 0 处理

## 7. 测试向量

`test-vectors.json` 为双端共同验收基准：

```json
{ "version": 1, "vectors": [ { "name": "...", "desc": "...", "hex": "1800..." } ] }
```

- hex 为**完整帧**（含帧头）的十六进制串
- 双端单测要求：① 解码字段断言正确；② 以相同 seq 重新编码后与向量逐字节一致
- 已覆盖：HELLO×2、READY、MOUSE_MOVE/BUTTON/SCROLL、KEY、TEXT（单帧 FIN + 两帧分帧）、HOTKEY×2（generic + Win+D）、HOTKEY_KEYS×2（Win+R 单步 + Ctrl+S→Ctrl+P 两步）、GAMEPAD_TAP×2（A 面键 + 十字→）、GAMEPAD_BTN×2、GAMEPAD_AXIS×2、CLIPBOARD_SET（中文）、CLIPBOARD_IMAGE×4（单帧 FIN / 两帧非 FIN+FIN / ACK 已入库）、FILE×6（OFFER 中文文件名 / ACCEPT 同意 / DATA 两帧 / CANCEL / RESULT）、TASKBAR×9（SYNC 快照 / SYNC pinned / ACTION×3 / ICON_REQ / ICON 单帧 FIN / ICON 分帧非 FIN+FIN）、AUDIO×7（REQ 开启/关闭、CFG 44.1k 立体声 128kbps、DATA、STAT、STOP 正常/挂起）、PING/PONG、BYE
