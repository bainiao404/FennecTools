# SimpleTouch 消息中心方案 v0.3（协议 v2.0，决策已确认）

> 状态：**决策已确认（2026-11-28），待实施** ｜ 日期：2026-11-28
> v0.3 按用户选项收敛：**协议 v2.0 统一 `MSG_*`**、**SQLite 双端存储**、**仅送达回执**、
> **文件页并入消息页的「文件」tab**、**多会话列表 + 未读排序**、**P0 含图片缩略图与通知**。
> 目标版本：Android / PC **0.40.0**，`HELLO.ver = 2`。
> 关联：[protocol.md](protocol.md)、[file-acceptance.md](file-acceptance.md)、
> [PC M4 报告](../pc/docs/m4-report.md)、[任务继承](../任务继承.md)

## 0. 摘要

新增双端「消息」页，接近聊天软件：会话列表、文本气泡、文件卡片、时间、发送/送达状态、
未读排序、图片缩略图、通知栏/托盘提醒、本地 SQLite 历史。

协议与文件传输一次性重构：

- **协议 v2.0**：`HELLO.ver=2`；统一 `MSG_*` 家族；**删除 `FILE_*`**；旧客户端握手拒绝。
- **消息与附件分层**：`MessageService` 管文本/消息状态；`AttachmentTransferService` 管通用附件
  （聊天与共享文件夹下载共用，统一队列 8、单传输）。
- **SQLite**：Android Room、PC QtSql/SQLite；会话/消息/附件三表；`localSeq` 排序、未读、
  缩略图缓存路径。
- **文件页并入**：独立「文件互传」页退役；消息页内提供「聊天 / 文件」tab，文件 tab 即
  QQ 式历史文件列表（发送、进度、打开、重试、取消）。
- **多会话**：领域按 peer 建会话；UI 会话列表按最近消息/未读排序；当前连接设备可自动置顶。

## 1. 已确认决策

| # | 决策 | 已选方案 | 说明 |
| --- | --- | --- | --- |
| D1 | 协议版本 | **HELLO.ver=2** | 干净重构；旧端 `BYE(3)`，不混用 |
| D2 | 文件协议 | **统一 `MSG_FILE_*`，删除 `FILE_*`** | 单轨，无兼容分支 |
| D3 | 文件接收 | **自动接收** | 气泡内可取消；协议保留拒绝/忙 |
| D4 | 文件页 | **并入消息页「文件」tab**；PC 共享目录保留「共享」页 | QQ 式历史文件入口 |
| D5 | 历史存储 | **SQLite**（Android Room / PC QtSql） | 会话/消息/附件三表，索引排序 |
| D6 | 回执 | **仅送达** | `MSG_DELIVERED` 批量确认；无已读回执 |
| D7 | 离线发送 | **不排队** | 断线禁用；失败可手动重试 |
| D8 | 附件队列 | **统一队列 8，底层单传输** | 聊天与共享文件夹下载共用 |
| D9 | P0 内容 | **文本 + 任意文件 + 图片缩略图 + 通知** | 缩略图本地生成；通知可设置开关 |
| D10 | 多会话 | **会话列表 + 未读排序** | 领域/存储/UI 均支持多 peer |
| D11 | 载荷加密 | **沿用现状** | LAN 仅认证，载荷明文；文档标注 |
| D12 | 命名 | **「消息」/「共享」** | 与现有中文 UI 一致 |
| D13 | 版本 | **0.40.0 + 协议 v2.0** | 双端 lockstep 发布 |

## 2. 目标与非目标

### 目标

- 会话列表、未读排序、当前连接设备自动置顶/新建会话。
- 文本双向：中文/emoji/多行，16 KiB，FIN 分帧，送达状态。
- 文件：选择/拖放/分享发起，队列 8，气泡进度、取消、重试、打开，SHA-256 校验。
- 图片：文件气泡内本地缩略图（发送源/接收完成后），不传缩略图字节。
- 通知：Android 系统通知、PC 托盘气泡；点击打开对应会话；设置可关闭。
- 本地 SQLite 历史；重启恢复会话/消息/未读/文件元数据。
- 「聊天 / 文件」双 tab：聊天流与文件历史同源，文件 tab 提供密集列表与操作。

### 非目标（P0）

- 不做服务端、多设备消息同步、离线补发。
- 不做已读回执（仅本地未读）。
- 不做端到端加密；沿用当前链路安全模型。
- 不做语音/视频/贴纸/撤回/编辑/群聊/typing。
- 不做远程缩略图传输（接收完成前文件卡占位，完成后本地生成）。
- 不做图片全屏查看器以外的编辑/相册管理（全屏查看可 P1）。

## 3. 协议 v2.0

### 3.1 版本与能力位

- `HELLO.ver = 2`；主版本不匹配 `BYE(3)`。
- 帧格式、分帧、seq、PING/PONG、BYE 不变。
- 现有非消息功能消息 ID 不变。
- `FILE_* 0x31–0x35` 退役并永久保留 ID。
- 能力位：

| bit | 名称 | 值 | 语义 |
| --- | --- | --- | --- |
| 5 | `ATTACH` | `0x20` | 支持 `MSG_FILE_*`（聊天附件 + 共享文件夹下载） |
| 16 | `CHAT` | `0x10000` | 支持 `MSG_TEXT` / `MSG_DELIVERED` / 聊天 UI |

其余位不变。`ATTACH`/`CHAT` 均为静态位；图片缩略图纯本地生成，不占用能力位。

### 3.2 消息类型

| type | 名称 | 方向 | payload | 说明 |
| --- | --- | --- | --- | --- |
| 0x60 | `MSG_TEXT` | 双向 | `[id:u64][sentAt:u64][total:u32][flags:u8][data≤4070]` | 文本分帧，FIN=bit0 |
| 0x61 | `MSG_DELIVERED` | 双向 | `[count:u8][id:u64 × count]` | 批量送达；count 1..32 |
| 0x62 | `MSG_FILE_OFFER` | 发起→接收 | 见 §3.5（≤553B） | 文件元数据 + 用途 |
| 0x63 | `MSG_FILE_ACCEPT` | 接收→发起 | `[tid:u32][result:u8]` | 0=接受 1=拒绝 2=忙 |
| 0x64 | `MSG_FILE_DATA` | 发起→接收 | `[tid:u32][data≤4092]` | 文件数据块 |
| 0x65 | `MSG_FILE_CANCEL` | 双向 | `[tid:u32][reason:u8]` | 取消 |
| 0x66 | `MSG_FILE_RESULT` | 接收→发起 | `[tid:u32][result:u8]` | 终态回执 |
| 0x67 | `MSG_TYPING` | 双向 | `[typing:u8]` | 预留 P1，不实现 |

### 3.3 `MSG_TEXT`

```text
 0        8       16       20       21                 21+n
┌────────┬────────┬────────┬────────┬──────────────────┐
│ id:u64 │sentAt:u64│total:u32│flags:u8│ data (UTF-8)  │
└────────┴────────┴────────┴────────┴──────────────────┘
```

- `id = (unix_ms << 16) | counter`；会话内唯一；接收端保留最近 1024 个 id 去重。
- `sentAt` 仅展示；排序用 SQLite `localSeq`。
- `total` 1..16384；所有分片一致；`flags` bit0 FIN。
- 同 id 分片连续，不与其他 `MSG_TEXT` 交错；可与其他类型交错。
- 非法/超时/重复 id 内容不同：丢弃并记录（不打印正文）。

### 3.4 `MSG_DELIVERED`

```text
[count:u8][id:u64][id:u64]...
```

- 文本完整接收后发送；文件在 `MSG_FILE_RESULT(0)` 后发送。
- 最多 32 个 id/帧；接收端对同一 id 不重复发送。
- 无已读回执；本地未读仅由接收端 UI 清除。
- 发送端状态：写入 FrameWriter → SENT；收到 → DELIVERED；失败 → FAILED。

### 3.5 `MSG_FILE_OFFER`

```text
[id:u64][tid:u32][sentAt:u64][purpose:u8][nameLen:u8][name:UTF-8]
[size:u64][sha256:32B][captionLen:u8][caption:UTF-8]
```

- `id`：聊天文件=消息 id；共享文件夹下载=0。
- `tid`：发送端自增；统一附件队列内唯一；`u32`。
- `purpose`：`0=CHAT`，`1=FOLDER_DOWNLOAD`。
- `name`/`caption` 各 ≤255B；文件名消毒沿用现有规则。
- 单帧含全部元数据；无 `CHAT_FILE` 前导、无第二套文件元数据。
- 自动接收：回 `MSG_FILE_ACCEPT(tid,0)`；忙回 2；非法/策略拒绝回 1。

### 3.6 `MSG_FILE_*` 传输

- `MSG_FILE_DATA` 走既有阻塞写背压；接收侧 4KB 流式落盘 + 增量 SHA-256。
- 单传输；队列在附件服务层，最多 8。
- `MSG_FILE_CANCEL` 任一方可发；断线清理 `.stpart`。
- `MSG_FILE_RESULT`：0=OK、1=SHA 不匹配、2=写盘失败、3=已取消、4=大小不符。
- 完成校验后原子改名；接收目录沿用设置；音频互斥逻辑不变。

### 3.7 时序

```text
文本：
A: MSG_TEXT(id=1,total=12,FIN) ───────────────▶ B
B: MSG_DELIVERED(count=1,id=1) ◀──────────────

文件（A→B）：
A: MSG_FILE_OFFER(id=9,tid=3,purpose=CHAT,name,size,sha,caption) ▶ B
B: MSG_FILE_ACCEPT(tid=3,0) ◀────────────────
A: MSG_FILE_DATA(tid=3) × n ──────────────────▶ B
B: MSG_FILE_RESULT(tid=3,0) ◀─────────────────
B: MSG_DELIVERED(count=1,id=9) ◀──────────────
```

## 4. 领域架构

### 4.1 分层

```text
UI (PC Qt / Android Compose)
  │ 只依赖 ChatController / ViewModel 状态
ChatController (平台适配层)
  ├─ ConversationList + 未读 + 通知路由
  ├─ MessageService (文本/送达/消息状态)
  ├─ ThumbnailService (本地缩略图)
  └─ SQLite Repository（会话/消息/附件）
AttachmentTransferService (通用附件引擎)
  ├─ 统一队列 8 + 单传输
  ├─ OFFER/ACCEPT/DATA/RESULT/取消
  └─ purpose=CHAT|FOLDER
```

- **MessageService**：会话内消息编排，跑在 Session core 线程（PC）/单线程调度器（Android）；
  负责文本、送达、消息状态；不碰 socket、不拥有附件队列。
- **AttachmentTransferService**：无聊天知识；接收 `AttachmentRequest{messageId,purpose,name,
  path/uri,size,sha,caption}` 与 `MSG_FILE_*`；拥有统一队列与单传输状态机；发 `TransferEvent`。
- **ChatController**：聚合当前会话、会话列表、未读、缩略图、通知；UI 只订阅它。
- **Session**：只负责链路状态与协议路由，不持有消息状态。
- **Repository**：SQLite 实现，独立线程/调度器，负责事务、迁移、查询。

### 4.2 领域模型

```text
Conversation {
  peerKey: String              // BT 地址或 LAN pcId
  peerName: String
  lastMessageAtMs: u64
  unreadCount: int
}

ChatMessage {
  id: u64
  peerKey: String
  direction: IN | OUT
  kind: TEXT | FILE
  sentAtMs: u64
  localSeq: u64
  text: String?
  attachment: AttachmentMeta?
  delivery: SENT | DELIVERED | FAILED
  transfer: QUEUED | SENDING | WAIT_ACCEPT | RECEIVING | COMPLETED | FAILED | CANCELLED
  seen: bool                   // 本地未读，不回执对端
}

AttachmentMeta {
  name, size, sha256, caption, localPath, mime,
  transferId, purpose: CHAT|FOLDER_DOWNLOAD,
  thumbnailPath: String?       // 本地缓存，可选
}
```

- 文本无 `transfer`；文件 `delivery` 与 `transfer` 分离。
- 消息 id+peerKey 唯一；文件夹下载不入聊天，不建消息（purpose 过滤）。
- `localSeq` 由 Repository 按会话递增；排序/分页用 `(peerKey, localSeq)`。

### 4.3 状态

```text
文本：QUEUED → SENDING → SENT → DELIVERED
                        └→ FAILED

文件：QUEUED → SENDING → WAIT_ACCEPT → RECEIVING → COMPLETED
          │         │            │             └→ FAILED/CANCELLED
          └─────────┴────────────┴→ FAILED（拒绝/忙/超时/断线）
```

- 文件完成且 SHA 通过：消息 DELIVERED；无 READ。
- 断线：进行中置 FAILED；历史保留；重连不自动补发。
- 失败消息提供手动「重试」（文本同 id 重发；文件重新入队）。

### 4.4 附件队列

- `AttachmentTransferService` 统一 FIFO 队列，最多 8；聊天与文件夹下载共用。
- 队首终态后启动下一个；文本不排队，可与文件并发。
- 取消队列项按 `tid` 移除；取消活动项等待 RESULT/CANCEL 终态。
- 队列状态持久化到消息 `QUEUED`；重启后不自动发送，可手动重试。

### 4.5 共享文件夹

- `FolderSession` DOWNLOAD 向附件服务入队，`purpose=FOLDER_DOWNLOAD`、`messageId=0`。
- 文件夹组件消费 `purpose=FOLDER` 的进度/终态；不写消息表、不进聊天。
- PC「共享」页保留共享根/可执行开关/保存目录；不显示传输历史。

### 4.6 模块落点

**PC**

```text
st_domain/messages/      ChatMessage、Conversation、MessageService、Repository 接口
st_domain/attachments/   AttachmentTransferService、TransferEvent
st_host/chat_controller/ SQLite Repository、会话列表、未读、通知、UIA 信号
st_host/thumbnails/      QImageReader 缩略图缓存
st_ui/messages_page/     会话列表 + 聊天/文件 tab + 输入条
st_ui/shared_page/       「共享」页
st_cli/                  --chat-text / --send-file
```

**Android**

```text
core/message/            ChatMessage/Conversation/MessageService/Repository 接口
core/attachments/        AttachmentTransferService
core/storage/            Room DB、DAO、迁移
feature/messages/        会话列表、聊天页、文件 tab
app/                     ChatController、通知、缩略图装配、Session 路由
feature/files/           退役（文件选择器迁入 feature/messages）
```

- PC 新增 `Qt6::Sql` + SQLite 驱动；Android 引入 Room + KSP。
- 旧 `FileTransferManager`/`FileTransferController` 状态机抽取为附件服务，不保留第二套。

## 5. SQLite 存储

### 5.1 表结构

```sql
PRAGMA user_version = 1;
PRAGMA journal_mode = WAL;

CREATE TABLE conversations (
  peer_key        TEXT PRIMARY KEY,
  peer_name       TEXT NOT NULL,
  last_message_at INTEGER NOT NULL,
  unread_count    INTEGER NOT NULL DEFAULT 0
);

CREATE TABLE messages (
  id             INTEGER PRIMARY KEY,      -- u64 < 2^63
  peer_key       TEXT NOT NULL,
  direction      INTEGER NOT NULL,         -- 0 IN, 1 OUT
  kind           INTEGER NOT NULL,         -- 0 TEXT, 1 FILE
  sent_at_ms     INTEGER NOT NULL,
  local_seq      INTEGER NOT NULL,
  text           TEXT,
  delivery       INTEGER NOT NULL,         -- 0 SENT,1 DELIVERED,2 FAILED
  transfer       INTEGER,                  -- NULL for text
  seen           INTEGER NOT NULL DEFAULT 0,
  FOREIGN KEY(peer_key) REFERENCES conversations(peer_key) ON DELETE CASCADE
);
CREATE INDEX idx_messages_peer_seq ON messages(peer_key, local_seq);
CREATE INDEX idx_conversations_recent ON conversations(last_message_at DESC);

CREATE TABLE attachments (
  message_id     INTEGER PRIMARY KEY,
  name           TEXT NOT NULL,
  size           INTEGER NOT NULL,
  sha256         BLOB NOT NULL,
  caption        TEXT,
  local_path     TEXT,
  mime           TEXT,
  transfer_id    INTEGER,
  purpose        INTEGER NOT NULL,         -- 0 CHAT,1 FOLDER
  thumbnail_path TEXT,
  FOREIGN KEY(message_id) REFERENCES messages(id) ON DELETE CASCADE
);
```

- PC：`%LOCALAPPDATA%\SimpleTouch\Agent\chat.db`；QtSql SQLite，Repository 专用线程，
  prepared statements，事务写入，`PRAGMA user_version` 迁移。
- Android：Room 数据库 `chat.db`；DAO 提供会话列表、消息分页、未读清零、文件 tab 查询；
  所有写操作在 IO dispatcher/事务内。
- 无 1000 条硬上限；SQLite 索引 + 分页；P1 提供清空会话/导出。
- 附件只存元数据/路径/缩略图路径，不复制文件字节；路径失效打开置灰。
- 启动/升级迁移失败：备份 DB 为 `.bak`，重建空库并提示；不静默丢历史（P0 至少日志）。

### 5.2 查询

- 会话列表：`ORDER BY unread_count > 0 DESC, last_message_at DESC`（未读优先）。
- 聊天页：按 `local_seq` 分页，最近 50 条，反向加载更早。
- 文件 tab：`WHERE peer_key=? AND kind=1 ORDER BY local_seq DESC`。
- 未读：打开会话 `seen=1` + `unread_count=0`（本地；不发回执）。
- 当前连接 peer 自动创建/置顶会话（无消息也可显示在列表顶部，标记「当前设备」）。

## 6. UI

### Android

- 抽屉：`连接 / 触摸板 / 文本 / 消息 / 音频 / 剪贴板 / 设置`；「消息」替换「文件互传」。
- **会话列表页**：按未读/最近排序；头像/设备名/最后一条摘要/时间/未读角标；当前设备置顶；
  点击进入聊天。
- **聊天页**：
  - 顶栏返回 + 设备名 + 连接状态；顶部 tab「聊天 / 文件」。
  - 聊天 tab：`LazyColumn` 气泡（左右）、日期分隔、时间、`✓`/`✓✓` 送达；文件气泡带缩略图/进度/
    取消/重试/打开；图片完成前占位、完成后本地缩略图。
  - 文件 tab：QQ 式密集列表（方向/名称/大小/状态/时间），支持发送、打开、重试、取消；
    与聊天气泡同源。
  - 底部输入：附件按钮、多行文本、发送；`imePadding`；空文本禁用；16 KiB 计数/超限提示。
- 通知：新消息在 App 非前台或非当前会话时发系统通知；点击打开对应会话；Android 13+
  `POST_NOTIFICATIONS` 权限；通知正文只显示「发来一条消息/文件」，不泄露内容。
- 设置页新增「消息通知」开关（默认开）。
- 缩略图：BitmapFactory 采样到 ≤256px，磁盘缓存；不阻塞 UI；失败回退文件图标。

### PC

- 侧栏：`连接 / 消息 / 共享 / 设置 / 剪贴板 / 日志 / 后续功能`（7 项）。
- 消息页两栏：
  - 左：会话列表（当前设备置顶、未读角标、最近时间）。
  - 右：聊天/文件 tab；聊天流气泡、文件卡进度/缩略图/打开/取消/重试；底部附件按钮、
    输入框、发送；消息区支持文件拖放（复用 `FileDropButton`）。
  - 文件 tab：表格（时间/方向/文件/大小/结果/操作），支持发送/打开/重试/取消。
- 通知：窗口非激活/最小化时托盘气泡；点击切到消息页对应会话；设置页「消息通知」开关。
- 缩略图：`QImageReader` 缩放 ≤256px，缓存 `%LOCALAPPDATA%\...\chat\thumbs`；文件完成前占位。
- 「共享」页：共享根、可执行开关、保存目录；无发送/进度/历史。
- AutomationId：`chatConversationList`、`chatMessageList`、`chatInput`、`chatSendButton`、
  `chatAttachButton`、`chatTabChat`、`chatTabFiles`、`chatFileTable`、`chatUnreadLabel`。

### 视觉

- 复用 MIUI tokens/PC QSS；气泡 20px 圆角、强调蓝、语义色、浅/深色主题。
- 图片缩略图圆角 10px；文件卡图标语义色；未读角标 accent。
- 通知使用系统/托盘原生样式，不自定义大图。

## 7. 自动化与验收

### 协议/单测

- 向量：删除 6 条 `FILE_*`；新增 `MSG_TEXT` 单帧/分片、`MSG_DELIVERED` 批量、`MSG_FILE_OFFER`
  chat/folder、`MSG_FILE_ACCEPT/DATA/CANCEL/RESULT`；HELLO.ver=2；目标约 **82 条**。
- 文本：中文/emoji 码点边界、16 KiB、缺 FIN、total 不符、重复 id。
- 附件：队列 8、单传输、取消、SHA、大小不符、写盘失败、断线清理、文件夹 purpose 过滤。
- SQLite：建库/迁移、会话排序、未读、消息分页、文件 tab、缩略图路径、事务/并发。
- 缩略图：图片解码/缩放/缓存命中/失败回退。
- v1 客户端握手拒绝；旧 `FILE_*` 不再解析。

### E2E

- 双端文本：中文/emoji/多行、送达 `✓✓`、空文本禁用。
- 16 KiB 分片，LAN 与 BT 各一次。
- 1KB/20MB 文件：进度、缩略图（图片）、SHA、打开、取消、重名、队列顺序。
- 图片：发送方立即缩略图、接收方完成后缩略图；点击打开。
- 文件 tab：历史列表、发送/打开/重试/取消与聊天气泡同步。
- 多会话：两台设备历史切换、未读排序、当前设备置顶、会话切换后历史/文件 tab 正确。
- 通知：后台 Android 通知点击进入会话；PC 托盘气泡点击切页；设置开关关闭后不再提醒。
- 文件夹下载：`purpose=FOLDER` 不进入聊天，文件夹组件进度正常。
- 断线/重连/重启：历史、未读、失败态恢复；50 次重连不重复/不丢。
- UIA/Compose：会话列表、tab、消息、文件表、输入条、通知跳转。

### 自动化入口

- Android：`-e auto_chat "文本"`、`-e auto_send <uri>`、`-e auto_select_chat <peer>`。
- PC：`--chat-text "文本"`、`--send-file <path>`、`--chat-peer <key>`。

### 性能

- LAN 文件吞吐不低于约 5 MiB/s；ACK/送达帧不阻塞控制车道。
- 1000 条会话消息滚动/分页无卡顿；SQLite 写事务不阻塞 UI。
- 缩略图后台生成，内存缓存有上限；大图不 OOM。

## 8. 分阶段实施

| 阶段 | 内容 | 产出 |
| --- | --- | --- |
| P0 ✅ | 协议 v2.0：ver/caps、`MSG_*` codec、模型、向量；删除 `FILE_*` | 已完成（2026-11-28）：双端 53 消息/82 向量绿；v1 拒绝 |
| P1 ✅ | PC 领域：SQLite Repository/迁移、MessageService、AttachmentTransferService、缩略图 | 已完成（2026-11-28）：167 cases/9056 断言，文本/附件回环 |
| P2 ✅ | Android 领域：Room/DAO/迁移、同构服务、附件服务重构 | 已完成（2026-11-28）：`:core:message` 10 JVM、`:core:storage` 4 androidTest、ChatController 6 androidTest |
| P3 ✅ | PC UI：会话列表 + 聊天/文件 tab + 拖放/缩略图/通知/共享页 | 已完成（2026-11-28）：170 cases/9097 断言；UIA m6 0 失败；浅/深截图 |
| P4 ✅ | Android UI：会话列表 + 聊天/文件 tab + 输入/通知 | 已完成（2026-11-28）：`feature:messages`；app 51 androidTest（ChatController 7）、真机视觉/通知/未读 |
| P5 ✅ | 文件夹下载迁移、全量 E2E、迁移/发布文档、性能/稳定性 | 已完成（2026-11-28）：[message-center-acceptance.md](message-center-acceptance.md)；androidTest 222/1 skip；文件夹下载 SHA 一致且不落会话 |

估算：约 **6–8 周**（1 名熟悉双端代码的开发者）；含 SQLite 双端、通知、缩略图、多会话。

## 9. 风险与处置

| 风险 | 处置 |
| --- | --- |
| v2 强制双端同升 | 发布说明 lockstep；握手拒绝旧端；保留 0.39 回滚包 |
| Room/KSP、QtSql 打包 | 早期 P0 验证构建/部署；windeployqt 检查 qsqlite 插件 |
| SQLite 迁移/损坏 | `user_version` 迁移；启动备份/重建提示；事务写入 |
| 附件引擎抽取回归 | 旧 FILE 测试改写；真机文件/文件夹 E2E |
| 通知权限/隐私 | 通知正文不含消息内容；设置开关；Android 13 权限引导 |
| 缩略图 OOM | 采样解码 ≤256px；LruCache 上限；失败回退图标 |
| 多会话排序/未读 | Repository 统一查询；androidTest/UIA 覆盖 |
| 明文隐私 | 文档标注；加密单独立项 |
| 队列/取消复杂 | 单传输 + FIFO 8；取消等待终态 |

## 10. 开工前检查

- [x] 确认协议 v2.0 向量改造范围（删除 `FILE_*`，新增 `MSG_*`）。
- [x] Android Room/KSP 与 PC QtSql/SQLite 构建可行性（P0 先验：Qt 6.8.3 提供 `Qt6Sql` + `sqldrivers/qsqlite.dll`；Android Room/KSP 在 P2 验证）。
- [x] 共享文件夹下载迁移到附件服务的接口清单（`AttachmentRequest.purpose=FolderDownload`，messageId=0，不落会话）。
- [x] 通知权限/托盘气泡/点击路由的实现点（Android `chat_messages` 渠道、正文脱敏；PC `QSystemTrayIcon` 气泡）。
- [x] 缩略图缓存目录与清理策略（PC `chat-thumbnails/` + prune 500；Android Compose 侧 ≤256px 预览，不落盘）。

> 本方案决策已确认；实施从 P0 开始。