# FennecTools 通信协议规范

> **协议版本 v4.0**（HELLO.ver u16 = 4；FennecTools 0.51.0 起，**不兼容 v3**）｜ v4.0 更新身份（FTL1/FTL0/FTD1、FT-* 认证域、RFCOMM 服务名/UUID、插件 ABI v2），双剪贴板表沿用 v3.0 设计：`CLIPBOARD_TABLE_*` 0x80–0x8E + caps bit20 `CLIPBOARD_TABLES`，PC 表/安卓表独立、源设备权威、两端完整缓存；旧 `CLIPBOARD_SET/IMAGE/PASTE` 退役｜ `HELLO.ver != 4` → BYE(3) 并断开｜ 定稿：2026-12-22
> 本文件是协议的**唯一权威来源**。任何变更必须先改本文件与 `test-vectors.json`，再动双端实现（三同步原则）。
> 双端编解码单测必须加载同一份 `docs/protocol/test-vectors.json`。

## 1. 传输层

FennecTools 有两条传输，**帧格式（§2）与消息层（§3/§4）完全复用**：

- **蓝牙 RFCOMM**（SPP 语义，可靠有序字节流）
  - 服务 UUID：`f7d3a1c2-9e4b-4a6d-8b2f-5c7e9d1a3b6f`
  - 服务名：`FennecTools`
  - 连接方向：**Android 为 Server**（`listenUsingRfcommWithServiceRecord`），Windows Agent 为 Client（WinRT `RfcommDeviceService` + `StreamSocket`）
  - 前提：两端已完成系统级蓝牙配对（安全 RFCOMM）
- **局域网 TCP**（v1.12/0.37.0 起）
  - 连接方向：**PC 为 Server**（`TcpListener`，默认端口 **47821**），**Android 为 Client**
  - 前提：两端可互相路由（同一 WiFi/以太网/手机热点）；帧格式与消息层不变
  - 认证：TCP 建连后先走**认证前导**（§1.1），通过后才进入 §2 帧流
  - 发现：手机主动 UDP 广播查询 / PC 单播应答（§1.2）；蓝牙 `LAN_INFO` 与手动输入地址为辅助
  - 说明：蓝牙方向不变（PC→手机 RFCOMM）；Android 不能主动发起 RFCOMM

### 1.1 TCP 认证前导（传输层，不进帧流）

TCP 连接建立后、任何 FennecTools 帧之前：

**① ServerHello（S→C）**

```text
"FTL1"(4B) | ver:u8=1 | flags:u8 | pcId:16B | nonceS:16B | nameLen:u8 | name:UTF-8
flags bit0 = PAIRING_ENABLED（PC 已设置配对码）
```

**② ClientAuth（C→S）**

```text
"FTL1"(4B) | mode:u8 | nonceC:16B | deviceId:16B | nameLen:u8 | name:UTF-8 | proof:32B
mode: 1=令牌认证；2=配对
令牌: proof = HMAC-SHA256(token, "FT-AUTH-C" || nonceS || nonceC || deviceId)
配对: pairKey = PBKDF2-HMAC-SHA256(UTF8(code), salt=nonceS||nonceC, iterations=120000, 32B)
      proof = HMAC-SHA256(pairKey, "FT-PAIR-C" || nonceS || nonceC || deviceId)
```

**③ ServerResult（S→C）**

```text
成功: "FTL1"(4B) | flags:u8 | proofS:32B | [配对时] gcmNonce:12B | wrappedToken:48B
      令牌: proofS = HMAC-SHA256(token, "FT-AUTH-S" || nonceS || nonceC || deviceId)
      配对: proofS = HMAC-SHA256(pairKey, "FT-PAIR-S" || nonceS || nonceC || deviceId)
      flags bit0 = TOKEN_ISSUED（仅配对成功）
      wrappedToken = AES-256-GCM(
          key  = HMAC-SHA256(pairKey, "FT-TOKEN-KEY" || nonceS || nonceC),
          iv   = gcmNonce(12B),
          aad  = "FT-TOKEN" || pcId || deviceId || nonceS || nonceC,
          pt   = token(32B))          // 32B 密文 + 16B tag
失败: "FTL0"(4B) | code:u8             // 随后关闭
      code: 1=认证失败 2=配对未启用 3=配对尝试过多 4=PC 忙 5=协议/版本错误
```

- 双端互认证：手机验 `pcId` + `proofS`；PC 验 `deviceId` + `proof`；`Constant-Time` 比较；每次连接新 16B nonce 防重放。
- 令牌 32B 随机；配对成功时用配对码派生密钥 AES-256-GCM 封装下发；后续只用令牌 HMAC 认证，不再输入配对码。
- 手机对已配对 PC 先校验 ServerHello 的 `pcId`，不一致不得发送令牌证明（提示重新配对）。
- 配对码仅在本机 UI 显示；日志只记指纹（`SHA-256(token)` 前 4B），不记令牌/配对码原文。
- 限流：配对失败 5 次/10 min → 锁 10 min（code 3）；并发认证 ≤2；活动会话单实例。
- 整个前导超时 5 s；失败即关闭；PC 记录原因，手机按 code 提示。
- 测试向量：`docs/protocol/lan-auth-vectors.json`（令牌/配对、proof、pairKey、AES-GCM 封装）。

### 1.2 局域网主动发现（UDP，非帧流）

- 端口：UDP **47820**（与 TCP 47821 分开）；仅 IPv4。
- 查询（手机→广播）：`"FTD1"(4B) | ver:u8=1 | type:u8=1 | deviceId:16B | nameLen:u8 | name:UTF-8(≤64B)`
- 应答（PC→单播）：`"FTD1"(4B) | ver:u8=1 | type:u8=2 | pcId:16B | tcpPort:u16 | flags:u8 | nameLen:u8 | name:UTF-8(≤64B)`
  - flags bit0=LISTENING（TCP 服务已绑定）、bit1=PAIRING_ENABLED（配对码已设置）、bit2=CLIENT_KNOWN（PC 设备簿含查询 deviceId）。
- 手机对每个 WiFi/以太网网络的 IPv4 子网广播地址 + `255.255.255.255` 发查询，监听约 1.2 s；应答源 IP 即 PC 可达地址。
- 手机默认每 60 s 周期扫描（可关），面板打开/配对/连接失败时即时扫描；按 pcId 去重，只更新地址/列表，不改变已建立连接方式。
- PC 应答器随局域网服务启停，可单独关闭；每来源 ≤5 次/s、全局 ≤50 次/s；发现层**不认证**，配对码/令牌/会话认证仍在 §1.1。
- 测试向量：`docs/protocol/lan-discovery-vectors.json`（查询/应答/畸形样本）。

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
| 0x30 | CLIPBOARD_SET | 双向 | ≥1 | **v1.x 历史，v3.0 退役，ID 永久保留**（由 0x80–0x8E 取代） |
| 0x31–0x35 | ~~FILE_*~~ | — | — | **v2.0 退役，ID 永久保留**（由 `MSG_FILE_*` 取代） |
| 0x36 | AUDIO_REQ | 手机→PC | 1 | 音频镜像启停请求（v1.7/0.26.0，PC 端 WASAPI loopback 采集→AAC 推流） |
| 0x37 | AUDIO_CFG | PC→手机 | ≥11 | 音频流参数通告（codec/采样率/声道/码率/ASC，见 §4） |
| 0x38 | AUDIO_DATA | PC→手机 | 1..4095 | AAC 音频帧（数据 ≤4095B，一帧=1024 样本） |
| 0x39 | AUDIO_STAT | 手机→PC | 6 | 播放缓冲状态回报（每秒一次，诊断用） |
| 0x3A | AUDIO_STOP | PC→手机 | 1 | 音频流结束（正常/失败/挂起） |
| 0x3B | CLIPBOARD_IMAGE | PC→手机 | ≥10 | **v1.x 历史，v3.0 退役，ID 永久保留**（v1.8/0.30.0，见 §4） |
| 0x3C | CLIPBOARD_IMAGE_ACK | 手机→PC | 5 | **v1.x 历史，v3.0 退役，ID 永久保留**（v1.8/0.30.0） |
| 0x3D | CLIPBOARD_PASTE | 手机→PC | ≥11 | **v1.x 历史，v3.0 退役，ID 永久保留**（v1.9/0.31.0，见 §4） |
| 0x3E | CLIPBOARD_PASTE_ACK | PC→手机 | 5 | **v1.x 历史，v3.0 退役，ID 永久保留**（v1.9/0.31.0） |
| 0x3F | MIC_REQ | 手机→PC | 1 | 麦克风启停请求（v1.10/0.33.0，手机编码→PC 解码→虚拟声卡交付） |
| 0x42 | MIC_CFG | 手机→PC | ≥11 | 麦克风编码参数通告（codec/采样率/声道/码率/ASC，见 §4；0x40/0x41 已被 PING/PONG 占用） |
| 0x43 | MIC_DATA | 手机→PC | 1..4095 | AAC 麦克风帧（数据 ≤4095B，一帧=1024 样本） |
| 0x44 | MIC_STAT | PC→手机 | 6 | 渲染缓冲状态回报（每秒一次，诊断用） |
| 0x45 | MIC_STOP | PC→手机 | 1 | 麦克风流结束（正常/失败/预留挂起/端点冲突） |
| 0x46 | FOLDER_SYNC | PC→手机 | 可变（≤4096） | 共享文件夹快照（v1.11/0.36.0，全量替换语义，见 §4） |
| 0x47 | FOLDER_LIST_REQ | 手机→PC | ≥22 | 目录列表请求（v1.11/0.36.0，rootId+相对路径+分页起点） |
| 0x48 | FOLDER_LIST | PC→手机 | 可变（≤4096） | 目录列表（v1.11/0.36.0，按字节装填分页，见 §4） |
| 0x49 | FOLDER_ACTION | 手机→PC | ≥21 | 文件/文件夹动作（v1.11/0.36.0：打开/定位/下载/打开目录） |
| 0x4A | FOLDER_RESULT | PC→手机 | 4 | 动作结果回执（v1.11/0.36.0，下载后续走 `MSG_FILE_*`） |
| 0x4B | FOLDER_THUMB_REQ | 手机→PC | 16 | 请求缩略图（v1.11/0.36.0，拉取模式） |
| 0x4C | FOLDER_THUMB | PC→手机 | ≥17 | 缩略图 PNG（v1.11/0.36.0，可分帧） |
| 0x4D | FOLDER_PREVIEW_REQ | 手机→PC | ≥22 | 图片/文本预览请求（v1.11/0.36.0） |
| 0x4E | FOLDER_PREVIEW | PC→手机 | ≥8 | 预览内容（v1.11/0.36.0，可分帧，见 §4） |
| 0x40 | PING | 双向 | 8 | RTT 测量 |
| 0x41 | PONG | 双向 | 8 | 原样回显 PING 的 payload |
| 0x50 | BYE | 双向 | 1 | 优雅断开 |
| 0x51 | LAN_INFO | PC→手机 | 21 + nameLen + 4×n | 局域网端点与配对状态（v1.12/0.37.0，见 §4） |
| 0x52 | LAN_INFO_REQ | 手机→PC | 0 | 请求刷新 LAN_INFO（v1.12/0.37.0） |
| 0x60 | MSG_TEXT | 双向 | 22..4096 | 文本消息分帧（v2.0/0.40.0，data ≤4070B，flags bit0=FIN） |
| 0x61 | MSG_DELIVERED | 双向 | 9..257 | 批量送达回执（count 1..32，每 id u64 LE） |
| 0x62 | MSG_FILE_OFFER | 发起→接收 | ≥64 | 附件元数据（v2.0/0.40.0，见 §4） |
| 0x63 | MSG_FILE_ACCEPT | 接收→发起 | 5 | 附件接收应答（0=接受 1=拒绝 2=忙） |
| 0x64 | MSG_FILE_DATA | 发起→接收 | 5..4096 | 附件数据块（data ≤4092B） |
| 0x65 | MSG_FILE_CANCEL | 双向 | 5 | 取消附件传输 |
| 0x66 | MSG_FILE_RESULT | 接收→发起 | 5 | 附件终态回执（校验/写入/取消/大小） |
| 0x67 | MSG_TYPING | 双向 | 1 | 输入中提示（预留，当前忽略） |
| 0x68 | SYNC_CHANGED | PC→手机 | 20 | 根目录变更通知（v2.1/0.41.0，触发自动同步） |
| 0x69 | SYNC_BEGIN | 手机→PC | 21 | 开始一次同步会话（rootId/sessionId） |
| 0x6A | SYNC_BEGIN_ACK | PC→手机 | 25 | 会话受理/拒绝 + generation |
| 0x6B | SYNC_MANIFEST | PC→手机 | 15+ | PC inventory 分页（v2.1/0.41.0，见 §4） |
| 0x6C | SYNC_HASH_REQ | 手机→PC | 8+ | 冲突路径批量 SHA-256 查询 |
| 0x6D | SYNC_HASH | PC→手机 | 8+ | SHA-256 查询响应（path + 32B） |
| 0x6E | SYNC_MKDIR | 手机→PC | 8+ | PC 侧批量建目录 |
| 0x6F | SYNC_DELETE | 手机→PC | 8+ | PC 侧批量删除 |
| 0x70 | SYNC_OP_RESULT | PC→手机 | 10 | 批量 mkdir/delete 结果 |
| 0x71 | SYNC_PULL_REQ | 手机→PC | 26+ | 请求 PC→手机文件（带期望元数据） |
| 0x72 | SYNC_PULL_BEGIN | PC→手机 | 66+ | 拉取开始（size/mtime/SHA/offset） |
| 0x73 | SYNC_PUSH_BEGIN | 手机→PC | 59+ | 手机→PC 上传开始 |
| 0x74 | SYNC_FILE_ACCEPT | PC→手机 | 9 | 上传接受/拒绝 |
| 0x75 | SYNC_FILE_DATA | 双向 | 17+ | 文件块（xferId + offset + FIN） |
| 0x76 | SYNC_FILE_RESULT | 双向 | 10+ | 文件终态（校验/IO/取消/变更） |
| 0x77 | SYNC_END | 手机→PC | 25 | 会话结束统计 |
| 0x78 | SYNC_CANCEL | 双向 | 4 | 取消会话/传输 |
| 0x79 | TILE_SYNC | PC→手机 | 11..4096 | 磁贴板布局文档分片（v2.2/0.42.0，全量文档；见 §4） |
| 0x7A | TILE_ACTION | 手机→PC | 18 | 磁贴点按（boardId+tileId，动作由 PC 执行；v2.2/0.42.0） |
| 0x7B | TILE_RESULT | PC→手机 | 19 | 磁贴动作结果回执（v2.2/0.42.0） |
| 0x7C | TILE_ICON_REQ | 手机→PC | 16 | 请求磁贴图标/图片（v2.2/0.42.0，拉取模式） |
| 0x7D | TILE_ICON | PC→手机 | ≥21 | 磁贴图标/图片 PNG 分片（v2.2/0.42.0） |
| 0x80 | CLIPBOARD_TABLE_SNAPSHOT | 源→镜像 | 14+ | 源表元数据快照分页（v3.0，单页≤16 条） |
| 0x81 | CLIPBOARD_TABLE_DELTA | 源→镜像 | 18+ | 源表增量（ADD/UPDATE/PIN/UNPIN/REMOVE/CLEAR/TRIM/RESET） |
| 0x82 | CLIPBOARD_TABLE_ITEM_REQ | 镜像→源 | 47 | 按 id/hash 请求条目全文/图片 |
| 0x83 | CLIPBOARD_TABLE_ITEM | 源→镜像 | 51+ | 条目内容分片（≤4045B/帧） |
| 0x84 | CLIPBOARD_TABLE_ITEM_ACK | 镜像→源 | 14 | 内容接收结果 |
| 0x85 | CLIPBOARD_TABLE_OP | 镜像→源 | 14 | 置顶/取消/删除/清空/重拉快照 |
| 0x86 | CLIPBOARD_TABLE_RESULT | 源→镜像 | 15 | 表操作结果 + revision |
| 0x87 | CLIPBOARD_PASTE_BY_ENTRY | 手机→PC | 14 | 按 table/id 粘贴到 PC 光标 |
| 0x88 | CLIPBOARD_PASTE_RESULT | PC→手机 | 14 | 粘贴结果 |
| 0x89 | CLIPBOARD_APPLY_ENTRY | PC→手机 | 14 | 把条目写入安卓系统剪贴板 |
| 0x8A | CLIPBOARD_APPLY_RESULT | 手机→PC | 14 | 应用结果 |
| 0x8B | CLIPBOARD_APPLY_CONTENT | 手机→PC | 10+ | 文本页草稿写 PC 剪贴板（不注入） |
| 0x8C | CLIPBOARD_CONTENT_RESULT | PC→手机 | 5 | 草稿写入结果 |
| 0x8D | CLIPBOARD_TABLE_IMPORT | 手机→PC | 50+ | 旧安卓历史一次性导入 PC 表（≤4046B/帧） |
| 0x8E | CLIPBOARD_TABLE_IMPORT_RESULT | PC→手机 | 13 | 导入结果 + PC 新 id |

> **剪贴板家族 v3.0 说明**：`CLIPBOARD_SET` (0x30)、`CLIPBOARD_IMAGE`/`ACK` (0x3B/0x3C)、
> `CLIPBOARD_PASTE`/`ACK` (0x3D/0x3E) 为 v1.x 历史消息，v3.0 会话**不再发送或解码**；
> 消息 ID 永久保留、禁止复用。新实现使用 `CLIPBOARD_TABLE_*` (0x80–0x8E)。
> 下文 §4 保留旧载荷定义仅用于历史对照与向量阅读，不构成当前实现要求。

## 4. 载荷字段定义

### HELLO (0x01)

```text
┌─────────┬─────────┬──────────┬────────────────┐
│ ver :u16│ caps:u32│ nameLen:u8│ name:UTF-8    │
└─────────┴─────────┴──────────┴────────────────┘
```

- ver：协议版本，当前 = **4**。主版本不一致 → 回 BYE(3) 并断开（v4.0 不兼容 v3 及更早客户端）
- caps 能力位（bit0 起）：

| bit | 名称 | 含义 |
| ---- | ---- | ---- |
| 0 | TEXT_INJECT (0x01) | 支持 Unicode 文本直注 |
| 1 | CLIPBOARD (0x02) | 支持剪贴板同步 |
| 2 | MACROS (0x04) | 支持宏 |
| 3 | CONSUMER (0x08) | 支持媒体/consumer 动作（经 HOTKEY 通道） |
| 4 | CUSTOM_KEYS (0x10) | 支持自定义快捷键键序直传（HOTKEY_KEYS，v1.1/0.7.0 起） |
| 5 | ATTACHMENT (0x20) | 支持附件传输（`MSG_FILE_*` 0x62–0x66：聊天附件 + 共享文件夹下载；v2.0/0.40.0 起，取代原 FILE 位） |
| 6 | GAMEPAD (0x40) | 支持手柄注入（GAMEPAD_TAP，v1.3/0.21.0 起；仅当 PC 端虚拟手柄就绪时置位） |
| 7 | GAMEPAD_BTN (0x80) | 支持按住式手柄键（GAMEPAD_BTN，v1.4/0.22.0 起；与 bit6 同条件，仅当 PC 端虚拟手柄就绪时置位） |
| 8 | GAMEPAD_AXIS (0x100) | 支持虚拟手柄摇杆轴（GAMEPAD_AXIS，v1.5/0.23.0 起；与 bit6 同条件，仅当 PC 端虚拟手柄就绪时置位） |
| 9 | TASKBAR (0x200) | 支持任务栏镜像（TASKBAR_* 家族 0x27–0x2A，v1.6/0.24.0 起；静态位——shell 枚举无外部依赖，PC 端无条件置位） |
| 10 | AUDIO (0x400) | 支持音频镜像（AUDIO_* 家族 0x36–0x3A，v1.7/0.26.0 起；动态位——仅当 PC 端 MF AAC 编码器可用时置位） |
| 11 | CLIPBOARD_IMAGE (0x800) | **v1.x 历史位**：剪贴板图片同步（CLIPBOARD_IMAGE 0x3B / ACK 0x3C，v1.8/0.30.0；v3.0 由 bit20 `CLIPBOARD_TABLES` 取代，保留定义、不再协商） |
| 12 | CLIPBOARD_PASTE (0x1000) | **v1.x 历史位**：快捷粘贴（CLIPBOARD_PASTE 0x3D / ACK 0x3E，v1.9/0.31.0；v3.0 由 0x87/0x88 与 bit20 取代，保留定义、不再协商） |
| 13 | MIC (0x2000) | 支持手机麦克风输入（MIC_* 家族 0x3F/0x42–0x45，v1.10/0.33.0 起；**动态位**——仅当 PC 端 MF AAC 解码器可用且能解析出「虚拟声卡渲染端点 + 对应录音端点」时置位；手机端置位表示具备采集/编码能力） |
| 14 | FOLDER (0x4000) | 支持 PC 文件夹映射（FOLDER_* 家族 0x46–0x4E，v1.11/0.36.0 起；**静态位**——目录枚举/ShellExecute/Shell 缩略图无外部依赖，PC 端无条件置位；手机端置位表示具备浏览/预览能力） |
| 15 | LAN (0x8000) | 支持局域网 TCP 通道（v1.12/0.37.0 起；**静态位**——PC=可提供 TCP 监听，手机=具备 TCP 客户端与配对能力；当前是否可用由 `LAN_INFO.flags` 动态告知） |
| 16 | CHAT (0x10000) | 支持文本消息与送达回执（`MSG_TEXT` 0x60 / `MSG_DELIVERED` 0x61 + 会话 UI；v2.0/0.40.0 起；**静态位**） |
| 17 | FOLDER_SYNC (0x20000) | 支持双向文件夹自动同步（`SYNC_*` 0x68–0x78，v2.1/0.41.0 起；**静态位**——PC 具备同步服务，手机具备 SAF 扫描/写入；是否建立会话由手机 profile 的链路配置决定） |
| 18 | TILES (0x40000) | 支持画布磁贴板（`TILE_*` 0x79–0x7D，v2.2/0.42.0 起；**静态位**——PC 具备磁贴编辑器/布局与动作执行，手机具备磁贴渲染/图标缓存/动作回发；v2.3 起 bit19 另行门控动态状态） |
| 19 | TILE_LIVE (0x80000) | **保留位**：动态磁贴状态（v2.3 设计预留，未实现；双方不协商） |
| 20 | CLIPBOARD_TABLES (0x100000) | 支持双剪贴板表（`CLIPBOARD_*` 0x80–0x8E，v3.0 起；**静态位**——双方均具备源表/镜像、快照/增量与内容拉取能力） |

> 以下 §4 各子节中的「兼容」注记描述 **v1.x 内部演进**（当时主版本恒为 1）。自 v2.0 起不再向后兼容：
> `HELLO.ver != 4` 直接 BYE(3)，旧客户端无法建立会话。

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

> `CLIPBOARD_SET` 为 v1.x 历史消息（v3.0 退役，ID 永久保留）；本节定义仅用于历史对照。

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

### TILE_* (0x79–0x7D)：画布磁贴板（v2.2/0.42.0 新增）

PC 端编辑**磁贴板**（多板/自由画布/网格吸附/磁贴内容与动作），手机画布 `TileBoard` 组件只绑定、
渲染与点按。**PC 是唯一布局/动作源**；手机只回发 `boardId+tileId`，不持有路径/URL/命令。
板是**扁平磁贴列表**：无分组/组标题，每个磁贴持久化拖放吸附后的绝对 `row/col/span`；
允许空格，手机按坐标直接渲染。布局文档按帧分片、全量替换；图标按拉取模式传输。

| type | 名称 | 方向 | payload |
| ---- | ---- | ---- | ---- |
| 0x79 | TILE_SYNC | PC→手机 | `[revision:u32][total:u32][offset:u16][flags:u8][data:≤4085B]` |
| 0x7A | TILE_ACTION | 手机→PC | `[boardId:16B][tileId:u16]` |
| 0x7B | TILE_RESULT | PC→手机 | `[boardId:16B][tileId:u16][result:u8]` |
| 0x7C | TILE_ICON_REQ | 手机→PC | `[iconId:16B]` |
| 0x7D | TILE_ICON | PC→手机 | `[iconId:16B][total:u32][flags:u8][data:≤4075B]` |

**TILE_SYNC**
- `revision`：PC 端布局版本，保存/热更新时自增；同一 revision 的分片连续发送，接收方按
  `offset` 累积；新 revision 到达即丢弃旧半包并重新开始。
- `total`：完整文档字节数，**1..131072（128KiB）**；`offset+data.size ≤ total`；FIN
  （`flags bit0`）必须恰好到达 `total`，否则为协议错误。
- `flags` 仅 bit0=FIN，其余位保留恒 0。
- 单帧 data 上限 = 4096 − 4 − 4 − 2 − 1 = **4085B**。
- 只允许一个文档重组缓冲；断线/切换链路清空。FIN 后整包解析，解析失败保留旧文档并记日志。

布局文档（version=2，自由画布；v1 分组格式已废弃，不做兼容）：

```text
[u8 ver=2][16B defaultBoardId][u8 boardCount]
board: [16B id][u8 nameLen][name][u8 columns][u16 tileCount]
tile:  [u16 id][u8 row][u8 col][u8 spanW][u8 spanH][u32 colorARGB]
       [16B iconId][u8 labelLen][label]
       [u8 liveKind][u8 liveStyle][u8 liveFlags][u8 liveAux]
```

- `boardCount`：0..8；0=清空（手机显示「暂无磁贴板」）。`defaultBoardId` 全 0=无默认板；
  组件未绑定 boardId 时按 `defaultBoardId` → 第一块板 → 空态解析。
- board：`id` 16B（32 位小写 hex 为双端字符串键）、`name` ≤64B、`columns` 2..6、
  `tileCount` 0..64（每板 ≤64）。
- tile：`id` u16 非 0、板内唯一；`row` 0..63、`col < columns`、`col+spanW ≤ columns`；
  `spanW` 1..3、`spanH` 1..2；`colorARGB` alpha 固定 FF（接收方强制不透明）；
  `iconId` 全 0=无图标；`label` ≤48B；文字均 UTF-8。
- `row/col` 是 PC 编辑器拖放后**网格吸附的绝对坐标**，随 `tiles.json` 持久化；手机不重排。
  同板磁贴矩形不得重叠；未占用的单元格就是画布空格（手机按 `max(row+spanH)` 留白）。
- `liveKind`：0=静态、1=时钟、2=应用状态、3=系统指标、4=媒体、5=天气；
  `liveStyle`：0=图标+标题、1=大字、2=进度、3=媒体、4=状态徽标。
  0.42 中四个 live 字段恒 0（0.43 启用）；0.42 手机读到非 0 值时按静态回退渲染。
- 文档内不包含动作目标；手机不持久化 PC 绝对路径/URL/命令。

**TILE_ACTION**
- boardId/tileId 必须匹配 PC 当前布局；PC 校验后执行动作（应用启动/激活、文件或目录打开、
  URL 打开）。未知/已删除 id 回 `TILE_RESULT(NOT_FOUND)`，不执行任何命令。
- 应用语义：目标已有窗口且不在前台→激活/还原；已在前台→最小化（与任务栏单击一致）；
  未运行→启动。文件动作拒绝可执行/脚本扩展名（exe 请用应用磁贴）；URL 仅 http/https。
- `result`：`0`=OK、`1`=NOT_FOUND、`2`=DENIED、`3`=FAILED、`4`=BUSY；手机对非 0 弹 Toast。

**TILE_ICON_REQ / TILE_ICON**
- `iconId = MD5(图标来源描述)` 前 16B，32 位小写 hex 为手机磁盘缓存键；静态应用/文件/文件夹
  图标、URL favicon、自定义图、内置图标、媒体封面/天气条件图共用。
- `total`：完整 PNG 字节数，**0..524288（512KiB）**；正常图 1..512KiB，ERROR 时 total=0。
- `flags`：bit0=FIN、bit1=ERROR，其余位保留恒 0。ERROR 帧必须 FIN 且 data 为空，接收方
  本会话不再重试该 iconId。
- 单帧 data 上限 = 4096 − 16 − 4 − 1 = **4075B**；同一 iconId 的分片顺序发送，接收方按
  iconId 分组累积并校验总字节数与 `total` 一致；不同 iconId 可交错（各自缓冲）。
- 拉取模式：手机缓存命中不发请求；PC 端未知 iconId 回 ERROR；PC 端内存/磁盘缓存命中直接
  分帧回发。

**门控与兼容**
- 门控：HELLO.caps bit18（TILES）——**静态位**；PC 仅在手机声明 bit18 后推送 TILE_SYNC；
  手机组件按 PC 是否声明 bit18 灰显「PC 不支持」。
- 旧 PC 按「未知 type 丢弃」忽略 0x79–0x7D；旧手机忽略 caps 未知 bit 与未知 type；主版本仍为 2。
- **TILE_SYNC 文档 v1（分组）已退役**：本版双端统一 doc v2（自由画布），收到 v1 直接拒绝；
  0.42.0 未发布旧格式，无需迁移（用户确认无需向后兼容）。
- 安全：手机只发 id；PC 只执行当前配置内动作；文档/图标/文本全限长；TILE_SYNC 走 Control
  lane，TILE_ICON 走 Interactive lane，TILE_RESULT 走 Control lane。

### MSG_* (0x60–0x67)：消息中心（v2.0/0.40.0 新增，双向）

**单会话内文本与附件多路复用**；文本分帧可与其他类型交错，附件同一时刻只允许一个传输（统一附件队列在服务层，最多 8 项）。`MSG_FILE_*` 取代原 `FILE_*`，`tid` 扩为 `u32`，OFFER 单帧携带完整元数据与用途。

| type | 名称 | 方向 | payload |
| ---- | ---- | ---- | ---- |
| 0x60 | MSG_TEXT | 双向 | `[id:u64][sentAt:u64][total:u32][flags:u8][data:≤4070B]` |
| 0x61 | MSG_DELIVERED | 双向 | `[count:u8][id:u64 × count]`（count 1..32） |
| 0x62 | MSG_FILE_OFFER | 发起→接收 | `[id:u64][tid:u32][sentAt:u64][purpose:u8][nameLen:u8][name][size:u64][sha256:32B][captionLen:u8][caption]` |
| 0x63 | MSG_FILE_ACCEPT | 接收→发起 | `[tid:u32][result:u8]` |
| 0x64 | MSG_FILE_DATA | 发起→接收 | `[tid:u32][data:≤4092B]` |
| 0x65 | MSG_FILE_CANCEL | 双向 | `[tid:u32][reason:u8]` |
| 0x66 | MSG_FILE_RESULT | 接收→发起 | `[tid:u32][result:u8]` |
| 0x67 | MSG_TYPING | 双向 | `[typing:u8]`（预留，当前不发送、收到忽略） |

**MSG_TEXT**

- `id = (unix_ms << 16) | counter`，会话内唯一且非 0；接收端保留最近 1024 个 id 去重。
- `sentAt` 仅用于展示；排序以本地存储的 `localSeq` 为准。
- `total` 为完整 UTF-8 字节数（1..16384）；同一消息所有分片 `id/total/sentAt` 一致，且连续发送、不与其他 `MSG_TEXT` 交错。
- `flags` bit0=FIN；单帧 `data` ≤4070B 且不超过 `total`。非法/超时/同 id 内容不一致：丢弃并记录（不打印正文）。

**MSG_DELIVERED**

- 文本完整接收后发送；附件在 `MSG_FILE_RESULT(0)` 后发送。每帧最多 32 个 id，同一 id 不重复发送。
- 仅送达回执，无已读回执；本地未读仅由接收端 UI 清除。

**MSG_FILE_OFFER**

- `id`：聊天文件=消息 id；共享文件夹下载=0。
- `tid`：发送端自增 `u32`，统一附件队列内唯一。
- `purpose`：`0`=CHAT，`1`=FOLDER_DOWNLOAD。
- `name`/`caption` 各 ≤255B；文件名接收方须消毒并处理重名。
- `size`/`sha256`：源文件字节数与 SHA-256；接收方累计 DATA 字节 == size 即结束（无 FIN 位）。
- ACCEPT result：`0`=接受，`1`=拒绝，`2`=忙（已有传输）。
- RESULT result：`0`=校验通过，`1`=哈希不符，`2`=写入失败，`3`=已取消，`4`=大小不符。
- CANCEL reason：`0`=用户取消，`1`=源读取失败，`2`=接收端错误，`3`=超时。

时序：

```text
文本：
A: MSG_TEXT(id=1,total=12,FIN) ───────────────▶ B
B: MSG_DELIVERED(count=1,id=1) ◀──────────────

附件（A→B）：
A: MSG_FILE_OFFER(id=9,tid=3,purpose=CHAT,name,size,sha,caption) ▶ B
B: MSG_FILE_ACCEPT(tid=3,0) ◀────────────────
A: MSG_FILE_DATA(tid=3) × n ──────────────────▶ B
B: MSG_FILE_RESULT(tid=3,0) ◀─────────────────
B: MSG_DELIVERED(count=1,id=9) ◀──────────────
任一方可随时 MSG_FILE_CANCEL；断线时双方重置传输状态并删除未完成文件
```

- **两端均自动接收**（产品决策）：PC 存入设置目录，手机存入系统下载；ACCEPT 应在秒级返回，发起方应答超时 5s。
- `MSG_FILE_DATA` **不经**输入事件通道：安卓端直走 `RfcommServer.send`（阻塞写即天然背压），PC 端走 `SendAsync` 同理。
- 门控：HELLO.caps bit5 `ATTACHMENT`（附件）与 bit16 `CHAT`（文本）；两端按**对端** caps 门控入口。
- `FILE_*` 0x31–0x35 退役且永久保留，不得复用。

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
- 语义约束：AUDIO_DATA **不经**输入事件通道——PC 端走 `SendAsync`（与 MSG_FILE_DATA 同背压语义），
  手机端在 BT 读线程直收直喂有界队列（满则丢弃计数，绝不无界堆积）；音频帧与输入事件经同一
  RFCOMM 会话复用，发送侧串行化
- 路由模式（0.28.0）：PC 端可在**镜像模式**（采集系统默认端点，本机扬声器照常出声）与**驱动模式**
  （系统默认输出被接管到第三方虚拟声卡、本机静音）之间切换——**纯 PC 本地采集路由语义，不经协议通告**，
  AUDIO_* 帧/caps 位/版本号全部不变，手机端行为与展示逻辑无需感知
- 门控：HELLO.caps bit10（AUDIO）——**动态位**，仅当 PC 端 MF AAC 编码器可用时置位
  （Windows N 版无 Media Foundation → 无此位，手机端页面降级说明，同 bit6 ViGEm 模式）；
  手机端播放能力恒支持（MediaCodec AAC 全设备标配），两端 HELLO 均声明此位
- 兼容：旧 PC 按「未知 type 丢弃」忽略；旧手机忽略 caps 未知 bit；主版本仍为 1

### MIC_* (0x3F, 0x42–0x45)：手机麦克风输入（v1.10/0.33.0 新增）

**方向与 AUDIO_* 相反**：手机采集麦克风 → MediaCodec AAC-LC 编码 → RFCOMM 推送到 PC；
PC 用 Media Foundation AAC 解码 → 渲染到第三方虚拟声卡的**播放端点**（如 CABLE Input）→
会议/语音软件把该虚拟声卡的**录音端点**（如 CABLE Output）选为麦克风。**手机是唯一数据发送方**，
PC 只发控制/诊断帧。手机端以 MIC_REQ 控制启停，PC 以 MIC_STOP 通知失败/冲突。

| type | 名称 | 方向 | payload |
| ---- | ---- | ---- | ---- |
| 0x3F | MIC_REQ | 手机→PC | `[on:u8]` |
| 0x42 | MIC_CFG | 手机→PC | `[codec:u8][sampleRate:u32 LE][channels:u8][bitrateKbps:u16 LE][ascLen:u8][asc:ascLen B]` |
| 0x43 | MIC_DATA | 手机→PC | `[flags:u8][data:≤4094B]` |
| 0x44 | MIC_STAT | PC→手机 | `[bufferedMs:u16 LE][underrunCount:u16 LE][droppedFrames:u16 LE]` |
| 0x45 | MIC_STOP | PC→手机 | `[reason:u8]` |

> 载荷布局与 AUDIO_CFG/AUDIO_DATA/AUDIO_STAT **完全相同**（仅方向相反），编解码实现可镜像复用。
> 0x40/0x41 已被 PING/PONG 占用，故 MIC 家族取 0x3F 与 0x42–0x45（0x3F 紧邻 CLIPBOARD_PASTE_ACK）。

- MIC_REQ on：`1`=请求开启，`0`=请求关闭。PC 校验对端 caps.mic 后执行；on=1 后 PC 准备解码器与
  渲染端点并等待 MIC_CFG（**3 s 超时 → MIC_STOP(2)**）。on=0 后 PC 停渲染、还原默认录音设备
  （若启用自动接管），不回帧（手机已在关闭路径）。
- codec 枚举：`1`=AAC-LC（当前唯一；0 与未收录值按协议错误处理）
- sampleRate/channels：手机编码器实际参数（默认 48000/1；编码器不支持时按 48000→44100→32000
  回退并在 CFG 通告实际值）。PC 端以 WASAPI `AUTOCONVERTPCM` 适配虚拟声卡混音格式（48k 立体声
  float32 等），不做自写重采样
- bitrateKbps：默认 48（仅展示；实际帧长由 AAC 流自身决定）
- asc：MediaCodec 编码器产出的 AudioSpecificConfig（csd-0；48k mono AAC-LC 典型 `11 88`；
  ascLen 1..5，越界为协议错误）。编码器未给 csd-0 时手机端由参数确定性推导（与 PC
  `AacEncoder.BuildAsc` 同规则）
- MIC_DATA flags：保留位恒 0（连续流无 FIN 语义）；data 为**完整 AAC 帧**（一帧=1024 样本≈21.3 ms；
  48 kbps≈128 B/帧，约 46.9 帧/s）；单帧上限 = 4096 − 1(flags) = 4095B；连续流依赖 RFCOMM 可靠有序性，
  无序号/无重传
- MIC_CFG 必须出现在首帧 MIC_DATA 之前（RFCOMM 有序保证；PC 对 CFG 前的 DATA 丢弃计数）
- MIC_STAT：PC 端每秒回报一次**渲染侧**状态（仅诊断，手机 UI 展示，不参与流控）：
  bufferedMs=渲染端点当前缓冲毫秒；underrunCount=欠载累计；droppedFrames=抖动队列丢弃累计
- MIC_STOP reason：`1`=正常停止（PC 主动停：端点丢失等），`2`=启动失败（无端点/解码器/渲染
  初始化失败/CFG 超时），`3`=挂起（**保留**，当前不发送——麦克风与大块传输互斥未启用），
  `4`=端点冲突（与音频镜像/驱动模式共用同一虚拟声卡，继续渲染会形成回环啸叫）
- 语义约束：MIC_DATA **不经**输入事件通道——手机端直调 `RfcommServer.send`（阻塞写=天然背压，
  同 MSG_FILE_DATA/AUDIO_DATA 惯例），PC 侧 BT 读线程只入队（有界 drop-oldest，绝不无界堆积）；
  音频帧与输入事件经同一 RFCOMM 会话复用，发送侧串行化
- 交付语义：PC 端**本地路由**（渲染到哪个虚拟声卡、是否自动切换系统默认录音设备）不经协议通告；
  MIC_* 帧/caps 位/版本号全部不感知
- 门控：HELLO.caps bit13（MIC）——**动态位**，仅当 PC 端 MF AAC 解码器可用且能解析出
  「虚拟声卡渲染端点 + 对应录音端点」时置位（Windows N 版/未装 VB-CABLE → 无此位，手机端页面降级）；
  手机端具备 MediaCodec AAC 编码能力即声明此位
- 启用语义：**仅在手机端用户显式点按开启后发起**，不随连接自动开麦；断线/重连回落 IDLE
- 兼容：旧端按「未知 type 丢弃」忽略；旧手机忽略 caps 未知 bit；主版本仍为 1

### CLIPBOARD_IMAGE (0x3B) / CLIPBOARD_IMAGE_ACK (0x3C)：剪贴板图片同步（v1.8/0.30.0 新增；v3.0 退役）

PC 端检测到剪贴板里是**图片**（无可用文本时）即把其编码为 PNG 推送到手机；手机端按 id 累积、解码校验后
存入本地剪贴板历史并回 ACK。**PC 是唯一 CLIPBOARD_IMAGE 图片发送方**（手机→PC 的图片只经 v1.9 的
CLIPBOARD_PASTE 手动快捷粘贴，不进入同步链路；手机→PC 文本同步仍走 CLIPBOARD_SET）。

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
- 语义约束：CLIPBOARD_IMAGE **不经**输入事件通道——PC 端走 `SendAsync`（与 MSG_FILE_DATA/AUDIO_DATA 同背压
  语义），与文本 CLIPBOARD_SET、鼠标键盘事件经同一 RFCOMM 会话复用，**发送侧剪贴板帧统一串行化**
  （同一队列单消费者，避免两组分帧在链路上交错）
- 带宽互斥：单张图片推送期间 PC 端暂停音频镜像（`AUDIO_STOP(reason=3)` 挂起），推送结束后自动
  重发 AUDIO_CFG+DATA 恢复——与文件互传同机制
- 门控：HELLO.caps bit11（CLIPBOARD_IMAGE）——**静态位**，PC 端无条件置位；手机端未声明此位时
  PC 端**不推图片**（文本仍照推，旧 APK 行为零变化）
- 兼容：旧 PC（无此位）→ 手机不会收到图片帧；旧手机（无此位）→ PC 端跳过图片推送；未知 type 丢弃规则兜底

### CLIPBOARD_PASTE (0x3D) / CLIPBOARD_PASTE_ACK (0x3E)：手机→PC 快捷粘贴（v1.9/0.31.0 新增；v3.0 退役）

手机端剪贴板历史条目被点按时，把该条内容发给 PC；PC 写入系统剪贴板后立即向**当前前台焦点窗口**
注入 Ctrl+V（不切换前台窗口）。这是**用户手动动作**，与 PC→手机自动同步、手机端同步开关相互独立。

| type | 名称 | 方向 | payload |
| ---- | ---- | ---- | ---- |
| 0x3D | CLIPBOARD_PASTE | 手机→PC | `[id:u32 LE][kind:u8][total:u32 LE][flags:u8][data:≤4086B]` |
| 0x3E | CLIPBOARD_PASTE_ACK | PC→手机 | `[id:u32 LE][result:u8]` |

- id：手机端**会话内**自增（从 1 起，回绕跳过 0）；ACK 原样回显
- kind：`1`=TEXT（data 为 UTF-8 字节，必须按码点边界分帧）、`2`=IMAGE（data 为 PNG 原始字节）；
  其余值为协议错误
- total：本次内容的**完整字节数**；TEXT 1..524288（512 KiB），IMAGE 1..4194304（4 MiB）；
  越界为协议错误。每帧重复携带，接收方据此做分配前硬上限校验与进度展示
- flags：bit0 = FIN（最后分帧标记），单帧发送时 `flags=0x01`；其余位保留恒 0
- data：单帧上限 = 4096 − 4(id) − 1(kind) − 4(total) − 1(flags) = **4086B**
- 分帧：同一 id 的帧顺序发送、**不与其他 id 交错**（可与其他消息类型交错：接收方按 id 独立累积）；
  接收方收到**新 id** 而旧 id 尚未 FIN 时，为旧 id 回 ACK 4 并丢弃半成品（latest-wins）
- PC 端行为：FIN 且累计字节 == total 时，先写系统剪贴板（TEXT=CF_UNICODETEXT；
  IMAGE=CF_DIB + 注册格式 `"PNG"`），写入成功后 `SendInput` 注入 Ctrl+V（VK_V 0x56 + Ctrl，hold 30ms），
  最后回 ACK。**写入与按键注入串行执行**，保证不会粘贴到旧剪贴板内容
- 防回环：PC 程序化写入剪贴板后，本机剪贴板监听产生的同一内容变更不再回推手机（文本/图片均适用）
- ACK result：`0`=已写剪贴板且已注入 Ctrl+V（**不保证目标应用接受粘贴**，管理员窗口受 UIPI 限制），
  `1`=剪贴板写入/按键注入失败，`2`=超限/累计长度不符/参数不一致丢弃，`3`=图片解码失败，`4`=被新 id 取代
- 语义约束：CLIPBOARD_PASTE 从手机端专用发送线程直走 `RfcommServer.send`（阻塞写即背压，
  同 MSG_FILE_DATA 约定），与触摸板等输入事件按帧串行复用链路
- 门控：HELLO.caps bit12（CLIPBOARD_PASTE）——**静态位**；PC 端声明“可接收并执行快捷粘贴”，
  手机端声明“可发起快捷粘贴”。旧 PC 无此位 → 手机端 UI 禁用/提示；旧手机不会发送此消息
- 兼容：旧 PC 按「未知 type 丢弃」忽略 0x3D；主版本仍为 1

### FOLDER_* (0x46–0x4E)：PC 文件夹映射（v1.11/0.36.0 新增）

PC 端把用户配置的**共享文件夹**（最多 8 个，配置只存在于 PC `settings.json`）映射给手机画布组件。
手机端只读：浏览目录、PC 默认应用打开、资源管理器定位、下载到手机、预览图片/文本；
**不支持**上传/重命名/删除/新建。手机不持久化 PC 绝对路径，只持 `rootId`（16B）+ 相对路径。

| type | 名称 | 方向 | payload |
| ---- | ---- | ---- | ---- |
| 0x46 | FOLDER_SYNC | PC→手机 | `[count:u8][root × count]` |
| 0x47 | FOLDER_LIST_REQ | 手机→PC | `[reqId:u16][rootId:16B][startIndex:u16][pathLen:u16][relPath]` |
| 0x48 | FOLDER_LIST | PC→手机 | `[reqId][rootId:16B][startIndex][total][count][result][flags][entry × count]` |
| 0x49 | FOLDER_ACTION | 手机→PC | `[reqId:u16][rootId:16B][action:u8][pathLen:u16][relPath]` |
| 0x4A | FOLDER_RESULT | PC→手机 | `[reqId:u16][action:u8][result:u8]` |
| 0x4B | FOLDER_THUMB_REQ | 手机→PC | `[thumbId:16B]` |
| 0x4C | FOLDER_THUMB | PC→手机 | `[thumbId:16B][flags:u8][data:≤4079B]` |
| 0x4D | FOLDER_PREVIEW_REQ | 手机→PC | `[reqId:u16][rootId:16B][kind:u8][pathLen:u16][relPath]` |
| 0x4E | FOLDER_PREVIEW | PC→手机 | `[reqId:u16][kind:u8][total:u32][flags:u8][data:≤4088B]` |

**FOLDER_SYNC**
- `count`：0..8；>8 为协议错误。
- root 结构：`[id:16B][flags:u8][nameLen:u8][name:UTF-8 ≤64B][pathLen:u16][path:UTF-8 ≤400B][itemCount:u16]`
- flags：bit0 = 目录当前可用（存在且可读）；bit1 = PC 已允许手机写入（WRITABLE）；bit2 = 同步服务就绪（SYNC_READY）；其余位保留恒 0。v1.11 旧手机忽略 bit1/2。
- id：`MD5(规范化小写完整路径)` 前 16B（32 位小写 hex 为双端字符串键）——路径不变则跨会话稳定；
  路径变更即新 id，旧绑定失效（手机显示「文件夹不可用」，可在属性面板重选）。
- path：仅用于展示（PC 本地绝对路径，可被码点截断到 400B）；手机不用于任何文件操作。
- itemCount：根目录**可见直接子项**数（隐藏/系统/reparse 不计），饱和到 65535。
- **全量快照语义**：接收方整体替换；PC 在会话建立后发送一次（空列表也发），配置变化且已连接时重推。

**FOLDER_LIST_REQ / FOLDER_LIST**
- `startIndex`：排序后列表的起始下标，用于分页；`pathLen`/`relPath` 为相对 root 的路径
  （`/` 分隔，空串=root 本身；≤1024B，深度 ≤16，禁止绝对路径/盘符/`..`/ADS `:`）。
- 列表 header：`[reqId:u16][rootId:16B][startIndex:u16][total:u16][count:u16][result:u8][flags:u8]`
  （固定 26B）。`total` = 可显示条目总数（目录超过 5000 项时按 5000 截断）；`count` = 本帧条目数（≤200）。
- result：`0`=OK、`1`=NOT_FOUND、`2`=DENIED、`3`=FAILED、`4`=TOO_DEEP。
- flags：bit0 = 目录条目超 5000 已截断；其余位保留恒 0。
- entry：`[nameLen:u8][name:UTF-8 ≤255B][flags:u8][size:u64 LE][mtime:u32 LE 秒][thumbId:16B]`
  - entry flags：bit0 = 目录、bit1 = 有缩略图（图片/视频）、bit2 = 可图片预览、bit3 = 可文本预览。
  - size：文件字节数；目录=0。mtime：UTC Unix 秒；不可用=0。
  - thumbId：`MD5(完整路径|size|mtime秒)` 前 16B；无缩略图时全 0。
- 排序：目录优先，其后按名称 `OrdinalIgnoreCase`（同序用 `Ordinal` 兜底）；排序与分页按每次请求重新枚举，
  **不是事务快照**——两次分页之间文件变动可能导致条目位移（文档行为）。
- 单帧按字节装填：保证 payload ≤4096；`count` 与实际 entry 字节一致，接收方按 count 解析并校验无尾部剩余。

**FOLDER_ACTION / FOLDER_RESULT**
- action：`1`=OPEN（PC 默认应用打开文件/目录）、`2`=REVEAL（资源管理器选中文件；目录=打开）、
  `3`=DOWNLOAD（PC 发起 MSG_FILE_OFFER，手机自动接收）、`4`=OPEN_FOLDER（资源管理器打开目录）；
  `5`=PREVIEW 仅用于 FOLDER_RESULT 的预览错误回执。其余值为协议错误。
- result：`0`=OK、`1`=NOT_FOUND、`2`=DENIED（路径越界/权限/可执行文件被禁）、`3`=FAILED、
  `4`=BUSY（文件互传占用）、`5`=UNSUPPORTED（不支持的类型/目录不可下载）、`6`=TOO_LARGE。
- DOWNLOAD 的 `result=0` 仅表示**已受理**：文件传输结果由 MSG_FILE_RESULT 闭环；互传占用时回 BUSY。
- OPEN 默认拒绝可执行/脚本扩展名，除非 PC 设置开启「允许手机打开可执行文件」（见 §4.4 安全）。

**FOLDER_THUMB_REQ / FOLDER_THUMB**
- thumbId：16B，32 位小写 hex 字符串为手机磁盘缓存键；PC 每会话维护 thumbId→文件身份映射，
  未知 id 忽略并记日志。
- 缩略图：PC 经 Shell `IShellItemImageFactory` 生成 128×128 PNG（保持比例、透明背景），
  单张 ≤512KB；flags bit0=FIN，其余位保留恒 0；data 上限 = 4096 − 16 − 1 = **4079B**。
- 拉取模式：手机缓存命中不发请求；PC 端内存缓存命中直接分帧回发；失败负缓存避免重复提取。
- 同一 thumbId 的分帧顺序发送、不与其他图标交错。

**FOLDER_PREVIEW_REQ / FOLDER_PREVIEW**
- kind：`1`=IMAGE、`2`=TEXT；其余值为协议错误。
- IMAGE：PC 经 Shell 大缩略图（1280px，保持比例）编码 JPEG（质量 80），总字节 ≤2 MiB。
- TEXT：PC 读取文件 ≤128 KiB UTF-8（严格解码；含 NUL/非法 UTF-8 视为 UNSUPPORTED），
  保留原文换行；超长截断并在末帧置 truncated。
- 帧 header：`[reqId:u16][kind:u8][total:u32 LE][flags:u8]`（固定 8B）。
  - total：本次内容的完整字节数（1..2MiB）。每帧重复携带，接收方用于硬上限/进度/终态校验。
  - flags：bit0 = FIN；bit1 = TRUNCATED（仅末帧有意义）；其余位保留恒 0。
  - data 上限 = 4096 − 2 − 1 − 4 − 1 = **4088B**。
- 失败时 PC 回 `FOLDER_RESULT(reqId, action=5, result=1/2/5/6)`，不发送 PREVIEW 帧。
- 同一 reqId 的分帧顺序发送；手机只保留最新一次预览（新请求/取消/断线丢弃旧半包）。

**门控与兼容**
- 门控：HELLO.caps bit14（FOLDER）——**静态位**，PC 端无条件置位；手机端组件按 bit14 灰显降级。
- 旧 PC 按「未知 type 丢弃」忽略 0x46–0x4E；旧手机忽略 caps 未知 bit；主版本仍为 1。
- 安全：所有路径必须经 PC `FolderPathPolicy` 校验（root 前缀 + 拒绝 `..`/绝对路径/ADS/reparse）；
  目录枚举跳过 hidden/system/reparse；仅读；下载不执行；OPEN 可执行文件默认拒（PC 设置可开）。


### SYNC_* (0x68–0x78)：双向文件夹同步（v2.1/0.41.0 新增）

手机是唯一计划/冲突裁决方；PC 只提供 inventory、哈希与文件/目录原语。同一 PC root 全局串行同步。

| type | 名称 | 方向 | payload |
| ---- | ---- | ---- | ---- |
| 0x68 | SYNC_CHANGED | PC→手机 | `[rootId:16B][generation:u32]` |
| 0x69 | SYNC_BEGIN | 手机→PC | `[sessionId:u32][rootId:16B][flags:u8]` |
| 0x6A | SYNC_BEGIN_ACK | PC→手机 | `[sessionId:u32][rootId:16B][result:u8][generation:u32]` |
| 0x6B | SYNC_MANIFEST | PC→手机 | `[sessionId][generation][seq:u16][total:u16][flags:u8][count:u16][entry × count]` |
| 0x6C | SYNC_HASH_REQ | 手机→PC | `[sessionId][reqId:u16][count:u16][path × count]` |
| 0x6D | SYNC_HASH | PC→手机 | `[sessionId][reqId:u16][count:u16][item × count]` |
| 0x6E | SYNC_MKDIR | 手机→PC | `[sessionId][reqId:u16][count:u16][path × count]` |
| 0x6F | SYNC_DELETE | 手机→PC | `[sessionId][reqId:u16][count:u16][path × count]` |
| 0x70 | SYNC_OP_RESULT | PC→手机 | `[sessionId][reqId:u16][op:u8][result:u8][failed:u16]` |
| 0x71 | SYNC_PULL_REQ | 手机→PC | `[sessionId][xferId:u32][pathLen:u16][relPath][expectedSize:u64][expectedMtime:u64]` |
| 0x72 | SYNC_PULL_BEGIN | PC→手机 | `[sessionId][xferId][pathLen][relPath][size:u64][mtime:u64][sha256:32B][offset:u64]` |
| 0x73 | SYNC_PUSH_BEGIN | 手机→PC | `[sessionId][xferId][pathLen][relPath][size:u64][mtime:u64][sha256:32B][flags:u8]` |
| 0x74 | SYNC_FILE_ACCEPT | PC→手机 | `[sessionId][xferId][result:u8]` |
| 0x75 | SYNC_FILE_DATA | 双向 | `[sessionId][xferId][offset:u64][flags:u8][data:≤4079B]` |
| 0x76 | SYNC_FILE_RESULT | 双向 | `[sessionId][xferId][result:u8][detailLen:u8][detail]` |
| 0x77 | SYNC_END | 手机→PC | `[sessionId][result:u8][added:u32][updated:u32][deleted:u32][conflicts:u32][failed:u32]` |
| 0x78 | SYNC_CANCEL | 双向 | `[sessionId]` |

- rootId：同 `FOLDER_SYNC` root id（32 位小写 hex）；relPath：POSIX 风格相对路径，≤1024B、
  深度 ≤32，禁止空段/`.`/`..`/绝对路径/NUL。
- `SYNC_MANIFEST.flags`：bit0=FIN、bit1=TRUNCATED（扫描超限/跳过）、bit2=CASE_COLLISION；
  entry.flags bit0=目录。`total` 为 inventory 总条目数（≤20,000）；手机收齐连续且 FIN 后才规划。
- `SYNC_BEGIN.flags` V1 恒 0。`SYNC_BEGIN_ACK.result`：0=OK、1=DENIED、2=NOT_FOUND、3=BUSY、4=UNSUPPORTED。
- `SYNC_HASH` item：`[pathLen:u16][path][sha256:32B]`；未知/越界路径返回全 0 SHA。
- `SYNC_OP_RESULT`：op `1=MKDIR`、`2=DELETE`；result `0=OK`、`1=PARTIAL`、`2=DENIED`、`3=CHANGED`；
  `failed` 为失败条目数（delete 按“文件先于目录”由发送端排序，PC 允许幂等重试）。
- `SYNC_PULL_REQ` 的 expected 元数据用于检测 manifest 后的并发修改；`SYNC_PULL_BEGIN.offset` V1 恒 0
  （预留断点续传）；`SYNC_FILE_DATA.flags` bit0=FIN，单帧 data 上限 4079B。
- `SYNC_PUSH_BEGIN.flags` bit0=OVERWRITE 预留；`SYNC_FILE_ACCEPT.result`：0=OK、1=DENIED、2=BUSY、
  3=TOO_LARGE、4=CHANGED。
- `SYNC_FILE_RESULT.result`：0=OK、1=SHA 不符、2=IO/写入、3=SIZE、4=源已变化、5=DENIED、6=取消。
- `SYNC_END.result`：0=完成、1=中止（需重扫）、2=错误、3=已取消。
- PC 保留本次 manifest 快照（path→size/mtime）；push/delete/pull 前按快照校验当前状态，
  不一致返回 `CHANGED`，手机放弃当前计划并重新拉 manifest。

**门控与兼容**
- 门控：HELLO.caps bit17（FOLDER_SYNC）静态位；旧端无此位时忽略 0x68–0x78，同步页按 caps 降级。
- 同步能力不绑定链路；是否在 LAN/BT 建立会话由手机 profile 配置决定（默认 LAN 自动、BT 关）。
- 安全：PC 每个共享根必须显式开启「允许手机写入」（root flags bit1/bit2）；可执行/脚本上传默认拒绝；
  写入/删除仅在 root 内逐段 reparse 检查后执行。

### LAN_INFO (0x51) / LAN_INFO_REQ (0x52)：局域网端点（v1.12/0.37.0 新增）

```text
LAN_INFO (PC→手机):
[flags:u8][port:u16 LE][pcId:16B][nameLen:u8][name:UTF-8][addrCount:u8][ipv4:4B × n]

LAN_INFO_REQ (手机→PC): 空载荷
```

- flags：bit0 `LISTENING`（TCP 服务已绑定）；bit1 `PAIRING_ENABLED`（配对码已设置）；
  其余位保留必须为 0。`LISTENING=0` 时 `port=0` 且 `addrCount=0`；`LISTENING=1` 时 `port≠0`、
  `addrCount=1..4`。
- pcId：PC 稳定随机 16B（32 位小写 hex 表示），首启生成；设置重置后变化 → 手机视为新 PC。
- name：PC 机器名，UTF-8 ≤64B（按码点边界截断）。
- addr：PC 的局域网 IPv4，4B × n；排除回环/169.254/VPN；按 WiFi/以太网优先排序。
- 方向/触发：PC 在蓝牙握手完成后（对端声明 `caps.LAN`）发送；收到 `LAN_INFO_REQ` 后回复；
  PC 地址/端口/监听状态变化且蓝牙会话存在时主动重发。手机在局域网会话内收到即忽略。
- 兼容：旧端按未知 type 丢弃；旧端忽略 caps bit15；主版本仍为 1。

### PING (0x40) / PONG (0x41)：`ts:u64`（发送方毫秒时间戳）。PONG 必须逐字节回显 payload

### BYE (0x50)：`reason:u8`：`0`=正常，`1`=应用退出，`2`=会话被替换，`3`=版本不兼容，`4`=协议错误，`5`=传输切换（PC 因局域网会话建立而关闭蓝牙会话）

## 5. 连接时序

```text
配对（一次性） → RFCOMM 连接
  → 双方各自立即发送 HELLO（互不等待）
  → 各自校验对端 HELLO（版本/能力）；主版本不符 → BYE(3) + 断开
  → PC 发送 READY
  → 事件流（双向 PING 保活 ≥1s 间隔；手机→PC 输入事件）
  → 断线：PC 端退避重连；BYE 为优雅退出
```

局域网 TCP（v1.12/0.37.0）：

```text
手机主动连 PC:47821 → §1.1 认证前导（令牌或配对码）
  → 双方 HELLO/READY（帧流同 RFCOMM）
  → PC 在蓝牙会话内下发 LAN_INFO（地址/端口/pcId）
  → PC 收到局域网链路认证成功：对蓝牙会话发 BYE(5) 并关闭，暂停蓝牙重连
  → 局域网断线：双端心跳 15s 发现；PC 恢复蓝牙连接兜底；手机不回切（手动切换除外）
```

## 6. 兼容规则

- 未知 type：**丢弃该帧**（len 前置保证流不脱同步），记录日志
- 未知字段/扩展位：容忍（新版本可加 caps 位与 payload 尾部字段）
- caps 中未知 bit 置 0 处理
- 旧端收到 `LAN_INFO`/`LAN_INFO_REQ` 按未知 type 丢弃；`LAN_INFO` 仅在双方声明 `caps.LAN` 后发送；
  TCP 认证前导与 UDP 发现报文不是帧，旧端不感知

## 7. 测试向量

`test-vectors.json` 为双端共同验收基准：

```json
{ "version": 3, "vectors": [ { "name": "...", "desc": "...", "hex": "1800..." } ] }
```

- hex 为**完整帧**（含帧头）的十六进制串
- 双端单测要求：① 解码字段断言正确；② 以相同 seq 重新编码后与向量逐字节一致
- 局域网 TCP 认证前导：`lan-auth-vectors.json`（令牌/配对 proof、pairKey、AES-GCM 封装）
- 局域网 UDP 发现：`lan-discovery-vectors.json`（查询/应答/畸形样本）
- v3.0 已覆盖：CLIPBOARD_TABLE_SNAPSHOT（单页元数据）、TABLE_DELTA ADD、TABLE_ITEM_REQ、TABLE_ITEM FIN 文本、TABLE_OP PIN、PASTE_BY_ENTRY、APPLY_CONTENT
- 已覆盖：HELLO×2、READY、MOUSE_MOVE/BUTTON/SCROLL、KEY、TEXT（单帧 FIN + 两帧分帧）、HOTKEY×2（generic + Win+D）、HOTKEY_KEYS×2（Win+R 单步 + Ctrl+S→Ctrl+P 两步）、GAMEPAD_TAP×2（A 面键 + 十字→）、GAMEPAD_BTN×2、GAMEPAD_AXIS×2、CLIPBOARD_SET（中文）、CLIPBOARD_IMAGE×4（单帧 FIN / 两帧非 FIN+FIN / ACK 已入库）、CLIPBOARD_PASTE×4（文本单帧 FIN / 文本两帧非 FIN+FIN / 图片 FIN）、CLIPBOARD_PASTE_ACK（已执行）、MSG×10（TEXT 单帧 FIN / 同 id 两帧非 FIN+FIN、DELIVERED 批量、FILE_OFFER chat/folder、FILE_ACCEPT 忙、FILE_DATA、FILE_CANCEL、FILE_RESULT OK）、TASKBAR×9（SYNC 快照 / SYNC pinned / ACTION×3 / ICON_REQ / ICON 单帧 FIN / ICON 分帧非 FIN+FIN）、AUDIO×7（REQ 开启/关闭、CFG 44.1k 立体声 128kbps、DATA、STAT、STOP 正常/挂起）、MIC×7（REQ 开启/关闭、CFG 48k mono 48kbps asc=1188、DATA、STAT、STOP 失败/端点冲突）、FOLDER×13（SYNC 双 root/空、LIST_REQ、LIST OK/错误、ACTION 打开/下载、RESULT、THUMB_REQ/THUMB、PREVIEW_REQ/图片/文本截断）、TILE×6（SYNC 两片非 FIN+FIN、ACTION、RESULT 失败、ICON_REQ、ICON 单帧 FIN）、PING/PONG、BYE、LAN_INFO×2（监听中/未监听）+ LAN_INFO_REQ

> 上述 `CLIPBOARD_SET/IMAGE/PASTE` 向量是 **v1.x 历史兼容样本**，仅用于验证旧 ID 不被误认；
> v3.0 客户端不发送/不解码这些消息。当前剪贴板验收以 §8 的 `CLIPBOARD_TABLE_*` 向量为准。

## 8. 双剪贴板表（v3.0）

### 8.1 模型与权威规则

- `TableId`：PC=0，ANDROID=1。两张表**完全独立**：不合并、不跨表去重、各自 revision/id 空间。
- PC 表只由 PC 写，安卓表只由安卓写；对端只保存完整镜像。
- 每条：`id:u64`（源设备分配、持久化）、`kind`（1=文本 UTF-8 / 2=图片 PNG）、
  `flags bit0=PINNED`、`createdAtMs:u64`、`sizeBytes:u32`、`width/height:u16`、
  `sha256:32B`、`preview`（≤180 UTF-8 字节）。
- 每表上限：100 条 / 128 MiB / 置顶 20 条；单条文本 ≤512 KiB，图片 PNG ≤4 MiB。
- 表内按 SHA-256 去重；重复内容保留原 id、刷新时间并移到最新位置。排序为置顶优先、再时间倒序；
  “当前条目”仍是 created 最新的条目（置顶不改变当前）。
- 清空/删除只改该表历史，不改系统剪贴板、不动另一张表。

### 8.2 同步流程

1. 握手后双方各发自己**源表**的 `TABLE_SNAPSHOT`（14B 头 + 每条 60B + preview，单页≤16 条），
   并可用 `TABLE_OP(SYNC_REQ)` 请求对端重发。
2. 镜像按页累积到完整 total 后整体替换元数据；本地已有同 hash 正文则复用，
   缺失条目按队列逐条发 `TABLE_ITEM_REQ` 补全（一次一个请求）。
3. 源表每次变更递增 revision 并发送 `TABLE_DELTA`；同一批多帧可共享 revision。
   镜像发现 revision 跳号（> 本地+1）或收到 TRIM/RESET 时重拉快照。
4. 镜像端置顶/删除/清空发 `TABLE_OP`，源端执行并回 `TABLE_RESULT`，随后广播 DELTA。
5. 安卓两个表的行点按都发 `PASTE_BY_ENTRY`（PC 从自己的完整缓存解析并写剪贴板）；
   文本页草稿发 `APPLY_CONTENT`；PC 要求写入安卓剪贴板发 `APPLY_ENTRY`。
6. 旧安卓 v1 历史在首次 v3 握手后通过 `TABLE_IMPORT` 导入 PC 表，全部 ACK 后本地改名为 `.migrated`。

### 8.3 结果码

`0 OK / 1 NOT_FOUND / 2 DENIED / 3 BUSY / 4 TOO_LARGE / 5 STALE_REVISION /
6 UNSUPPORTED / 7 DECODE_FAILED / 8 SUPERSEDED / 9 DISABLED`

### 8.4 门控

- 双方 HELLO 必须声明 caps bit20 `CLIPBOARD_TABLES`；缺失时不建立表同步（旧功能其余不受影响）。
- 旧 v2 对端 `HELLO.ver=2` → `BYE(3)` 并断开；v3 不再解码/发送旧 CLIPBOARD_SET/IMAGE/PASTE 家族。
- Android 10+ 仅在 App 前台采集本机剪贴板；后台复制不会进入安卓表。
