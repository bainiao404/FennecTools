# 文件夹自动同步（双向镜像）设计方案

> 状态：**已确认（2026-11-28，D1–D16）**，待开工。目标版本 **0.41.0**，协议 **v2.1 additive**。
> 前置能力：[folder-widget-plan.md](folder-widget-plan.md)（0.36.0 只读共享文件夹）、
> [message-channel-plan.md](message-channel-plan.md)（v2.0 统一传输/持久化基础）。
> 本文决策已确认，按文末阶段计划实施。

## 1. 目标

把 PC「共享文件夹」与手机上一个用户选择的 SAF 目录建立**双向镜像同步**：

- 任一端新增、修改、重命名、删除文件，另一端自动跟随；
- 每 profile 可配置链路：**LAN 自动同步默认开启，蓝牙同步默认关闭**；蓝牙关闭时不在蓝牙链路建立同步（含手动），开启后允许并提示低速；
- App 连接服务存活期间自动同步（息屏/后台可继续）；
- 首次建立同步时两端目录**合并**，不做清空式初始化；
- 冲突采用**最新修改优先**；删除与修改冲突时**保留修改方**；
- 同步状态、进度、冲突记录可在手机「同步」页查看，可手动立即同步/取消；
- 完整复用现有路径沙箱、权限、安全模型，并新增 PC 侧**逐目录写入授权**。

## 2. 非目标

- 不做云同步、离线队列、跨公网/中继；不替代聊天附件、文件夹手动下载。
- 不做版本历史/多版本恢复；不做符号链接、ACL/ADS、设备文件同步。
- 不做手机后台常驻独立同步服务（App 进程/前台连接服务终止即停止）。
- 不做断点续传 V1（协议预留 offset，V1 中断后文件重新传输）。
- 不做手机与 PC 之外的第三端同步；同一 PC 根可在多台手机上各自建同步配置。

## 3. 已确认决策

| # | 决策 | 选择 |
| - | ---- | ---- |
| D1 | 同步方向 | **PC ↔ 手机双向** |
| D2 | 同步范围 | **整根目录 + 安全上限** |
| D3 | PC 删除 | **直接删除（严格镜像）** |
| D4 | 手机保存位置 | **SAF 用户选择目录**（持久 URI 授权） |
| D5 | 冲突策略 | **最新修改优先**（mtime；相同取 PC） |
| D6 | 删除 vs 修改 | **保留修改方**（删除侧重新创建，记录冲突） |
| D7 | 首次同步 | **两端合并** |
| D8 | 自动同步时机 | **连接服务存活即同步**（默认 LAN 自动、BT 关；息屏/后台允许） |
| D9 | 链路配置 | **每 profile 可配置**：LAN 自动同步默认开；蓝牙同步默认关，关闭时蓝牙下不建立同步（含手动），开启后允许手动/自动并提示低速 |
| D10 | PC 写入授权 | 每个共享目录独立「允许手机写入」开关，**默认关**；关闭时该根不可建同步 |
| D11 | 可执行文件上传 | 默认拒绝 `.exe/.bat/.cmd/.ps1/.vbs/.js/.dll/...`；PC 另有全局开关可放开 |
| D12 | 冲突平手/时间戳 | mtime 相同或手机 mtime 不可靠且内容不同 → PC 版本胜出 |
| D13 | 版本/协议 | Android/PC 0.41.0；协议 v2.1 additive，`HELLO.ver` 仍为 2，新增 caps bit17 |
| D14 | 冲突副本 | **可配置，默认不保留**；开启时败方存入排除同步的保留目录 |
| D15 | 批量删除保护 | **可配置，默认关闭**（纯严格镜像）；开启后可设阈值，超限在手机端批量确认 |
| D16 | 手机内容校验 | **每次同步扫描全量 SHA-256**，不依赖 mtime 判断手机侧变更 |

> 以上 D1–D16 已于 2026-11-28 由用户确认；实施按本文默认值执行。

## 4. 术语与模型

- **Root**：PC 共享文件夹，`rootId = MD5(规范化小写绝对路径)` 前 16B，沿用 v1.11。
- **Profile**：手机端一条同步配置 = `profileId + rootId + SAF treeUri + lanAuto + btSync
  + deleteGuard + keepConflictCopy`；同一手机上同一 root 至多一条 profile。
- **Inventory**：某端当前目录快照；条目为
  `(relativePath, isDir, size, mtimeMs)`。手机扫描额外为每个文件计算 `sha256`（D16）；
  PC manifest 不携带 SHA，按需通过 `SYNC_HASH_REQ`/传输开始帧计算。
- **Baseline**：上次成功同步后的共同状态，按路径保存**两端各自的 size/mtime** 与内容 SHA。
  这是判断“哪一端改过”的唯一依据，不依赖两端时钟一致。
- **Plan**：手机根据 PC inventory、手机 inventory、baseline 计算出的操作列表。
- **Conflict**：两端都修改、删除 vs 修改、首次同名不同内容等需要裁决的情况。
- **保留目录**：两端都排除 `.stsync/`、`.trash/`、`.stsync/conflicts/`（PC）与
  `.simpletouch-sync/`、`.simpletouch-trash/`、`.simpletouch-conflicts/`（手机目标树），
  避免扫描/删除自身临时文件与冲突副本。

## 5. 协议 v2.1（additive）

### 5.1 caps 与根标志

- `HELLO.caps` 新增 **bit17 `FOLDER_SYNC = 0x20000`**（静态位：PC 具备双向同步服务；
  手机具备 SAF 扫描/写入能力）。旧端无此位 → 同步页显示「PC 需升级」/PC 忽略同步帧。
- `FOLDER_SYNC`（0x46）root flags 增加：
  - bit1 `WRITABLE`：PC 已开启该根「允许手机写入」；
  - bit2 `SYNC_READY`：同步服务可用（目录存在、可读写、未超限）；
  - 其余保留。
- 只有同时具备 caps bit14（FOLDER）+ bit17、root flags bit0/1/2 的根才出现在手机「可添加同步」列表。
- `HELLO.ver` 保持 2；0.40 与 0.41 可正常互连，同步能力按 caps 协商，其他功能不受影响。
- 同步能力本身不绑定链路；是否在 LAN/BT 上建立会话由手机 profile 的 D9 配置决定，
  PC 只校验会话/root 权限。默认 LAN 自动、BT 关。

### 5.2 新增消息（0x68–0x78）

| type | 名称 | 方向 | 作用 |
| --- | --- | --- | --- |
| 0x68 | SYNC_CHANGED | PC→手机 | 根目录变更通知（触发自动同步） |
| 0x69 | SYNC_BEGIN | 手机→PC | 开始一次同步会话（rootId/sessionId） |
| 0x6A | SYNC_BEGIN_ACK | PC→手机 | 会话受理/拒绝 + 当前 generation |
| 0x6B | SYNC_MANIFEST | PC→手机 | PC inventory 分页 |
| 0x6C | SYNC_HASH_REQ | 手机→PC | 冲突路径批量 SHA-256 查询 |
| 0x6D | SYNC_HASH | PC→手机 | 冲突路径 SHA-256 响应 |
| 0x6E | SYNC_MKDIR | 手机→PC | PC 侧批量建目录 |
| 0x6F | SYNC_DELETE | 手机→PC | PC 侧批量删除 |
| 0x70 | SYNC_OP_RESULT | PC→手机 | 批量 mkdir/delete 结果 |
| 0x71 | SYNC_PULL_REQ | 手机→PC | 请求 PC→手机文件（带期望元数据） |
| 0x72 | SYNC_PULL_BEGIN | PC→手机 | 拉取开始（size/mtime/SHA/offset） |
| 0x73 | SYNC_PUSH_BEGIN | 手机→PC | 手机→PC 上传开始（path/size/mtime/SHA） |
| 0x74 | SYNC_FILE_ACCEPT | PC→手机 | 接受/拒绝上传 |
| 0x75 | SYNC_FILE_DATA | 双向 | 文件块（xferId + offset + FIN） |
| 0x76 | SYNC_FILE_RESULT | 双向 | 文件终态（校验/IO/取消/变更） |
| 0x77 | SYNC_END | 手机→PC | 会话结束与统计 |
| 0x78 | SYNC_CANCEL | 双向 | 取消会话/传输（手机主动取消，或 PC 关闭写入时中止） |

#### SYNC_CHANGED (0x68)

```text
┌─────────────────┬────────────────┐
│ rootId :16B     │ generation:u32 │
└─────────────────┴────────────────┘
```

PC watcher 检测到变化后 2 s 防抖发送。手机只对匹配 profile 的 rootId 触发一次 sync
begin（再防抖 3 s）；无 profile/未启用自动同步则忽略。generation 仅用于日志/去重。

#### SYNC_BEGIN (0x69) / SYNC_BEGIN_ACK (0x6A)

```text
BEGIN:     [sessionId:u32][rootId:16B][flags:u8]
BEGIN_ACK: [sessionId:u32][rootId:16B][result:u8][generation:u32]
```

- `result`: 0 OK、1 DENIED（未开写入/路径越界）、2 NOT_FOUND、3 BUSY（已有会话）、4 UNSUPPORTED。
- PC 只在 `WRITABLE + SYNC_READY` 时受理；**同一 root 全局同时只允许一个 sync session**
  （多台手机串行；第二台返回 BUSY，手机退避后重试）。
- `flags`：bit0 请求 hash（V1 恒 0，预留）。

#### SYNC_MANIFEST (0x6B)

```text
[sessionId:u32][generation:u32][seq:u16][total:u16][flags:u8][count:u16]
entry × count:
  [pathLen:u16][path:UTF-8][flags:u8][size:u64][mtimeMs:u64]
```

- `flags`: bit0 = FIN、bit1 = TRUNCATED（扫描超限/跳过）、bit2 = CASE_COLLISION；其余保留。
- entry.flags: bit0 = 目录；其余保留。
- `total` = 本次 inventory 总条目数（≤20,000）；`seq` 从 0 递增；`count` 按 4096B 装填。
- path = 相对 root 的 POSIX 风格路径（`/`），≤1024B、深度 ≤32；根目录本身不列条目。
- 不含 SHA：SHA 按需通过 `SYNC_HASH_REQ` 或传输开始帧获取，避免每次全盘读文件。
- PC 扫描发现大小写冲突、路径非法、符号链接/重解析点、超过上限时：
  - 跳过该条目；末端 manifest 的 TRUNCATED/CASE_COLLISION 标志置位，手机同步页提示；
  - 大小写冲突路径不参与自动操作，记冲突日志；TRUNCATED 时手机中止本次会话，不做部分同步。
- 手机收齐 `seq` 连续且 `FIN` 置位的全部 manifest 后才开始规划；缺页/超时作废本次会话。
- 手机不使用 `FOLDER_LIST` 复刻同步库存：新帧是“完整递归 inventory”，不是分页浏览。

#### Hash 查询 (0x6C/0x6D)

```text
HASH_REQ: [sessionId][reqId:u16][count:u16]
          path × count: [pathLen:u16][path]
HASH:     [sessionId][reqId:u16][count:u16]
          item × count: [pathLen:u16][path][sha256:32B]
```

- 手机在“两端都修改/首次同名不同内容”时批量请求 PC 侧 SHA；手机侧 SHA 在本地线程计算。
- 单帧按字节装填；count 最大按 4096B 容量；PC 对未知/越界路径返回全 0 SHA 并记录。
- SHA 相等 → 内容相同，只更新 baseline；否则进入 D5 最新修改裁决。

#### 目录/删除批量操作 (0x6E/0x6F/0x70)

```text
MKDIR/DELETE: [sessionId][reqId:u16][count:u16] path × count: [pathLen:u16][path]
OP_RESULT:    [sessionId][reqId:u16][op:u8][result:u8][failed:u16]
```

- `op`: 1=MKDIR、2=DELETE；`result`: 0 全成功、1 有失败、2 全部拒绝、3 CHANGED（快照校验失败，整批未执行）。
- 路径必须通过 PC 写入沙箱；目录删除只在空时成功；文件删除幂等（不存在按成功）。
- 手机收到部分失败时记录该批，下一次同步重放整批（mkdir/delete 幂等）；PC 日志保留逐路径失败原因。

#### 拉取 (0x71/0x72/0x75/0x76)

```text
PULL_REQ:   [sessionId][xferId:u32][pathLen:u16][path]
            [expectedSize:u64][expectedMtimeMs:u64]
PULL_BEGIN: [sessionId][xferId][pathLen:u16][path]
            [size:u64][mtimeMs:u64][sha256:32B][offset:u64]
FILE_DATA:  [sessionId][xferId][offset:u64][flags:u8][data≤4079B]
FILE_RESULT:[sessionId][xferId][result:u8][detailLen:u8][detail]
```

- `offset` V1 恒 0（预留断点续传）；`FILE_DATA.flags` bit0 = FIN。
- PC 收到 PULL_REQ 后重新读当前元数据；与 expected 不一致 → `FILE_RESULT(result=4 CHANGED)`，
  手机结束本次计划并重新拉 manifest。
- PC 发送前计算/取缓存 SHA；手机边写临时文件边累计 SHA，FIN 后校验 size/SHA 再原子替换。
- `result`: 0 OK、1 SHA 不符、2 IO/写入失败、3 SIZE 不符、4 源已变化、5 DENIED、6 取消。
- 单连接同一时刻一个活动 xfer；新 xfer 拒绝 BUSY。

#### 上传 (0x73/0x74/0x75/0x76)

```text
PUSH_BEGIN: [sessionId][xferId][pathLen][path][size:u64][mtimeMs:u64]
            [sha256:32B][flags:u8]
ACCEPT:     [sessionId][xferId][result:u8]   // 0 OK/1 DENIED/2 BUSY/3 TOO_LARGE/4 CHANGED
DATA/RESULT:同拉取
```

- 手机上传前计算本地 SHA（IO 线程；大文件显示“校验中”），`flags` bit0 预留 overwrite。
- PC 校验路径、可写授权、可执行扩展名、父目录、大小上限后 ACCEPT；写入
  `<root>/.stsync/<xferId>.part`，FIN 后校验 size/SHA，以
  `MoveFileEx(MOVEFILE_REPLACE_EXISTING)`（或“旧文件→备份、临时→目标、删备份”回退）
  原子替换目标，设置 mtime（若文件系统支持），并抑制此次写入触发的 watcher 事件 5s。
- PC 对 `.part` 不列 manifest；启动/新会话清理超过 24h 的孤儿 `.stsync`。
- 上传成功/失败均回 `SYNC_FILE_RESULT`；手机只有在成功后更新 baseline。

#### 会话结束/取消

```text
END:    [sessionId][result:u8][added:u32][updated:u32][deleted:u32][conflicts:u32][failed:u32]
CANCEL: [sessionId]
```

- `SYNC_CANCEL` 可双向发送：手机主动取消时 PC 释放会话并保留已提交文件；
  PC 关闭写入/删除根时向手机发 CANCEL，手机中止当前会话且不删除本地文件。
- 手机在计划执行完或主动取消时发送 `SYNC_END`；`result`: 0 完成、1 中止（需重扫）、2 错误、3 已取消。
  PC 释放会话并记录统计。
- 断线/超时（PC 30s 无帧、手机 60s 无 manifest/传输完成）自动清理会话与临时文件。

### 5.3 典型会话时序

```text
手机                                   PC
 |  SYNC_BEGIN(session, rootId)  ──────> |
 |  <──────  BEGIN_ACK(result, generation)|
 |  <──────  MANIFEST seq0..N(FIN)       |   PC 只发 inventory
 |  本地扫描 + baseline 比对 + 规划        |
 |  SYNC_HASH_REQ ─────────────────────> |
 |  <──────────────────────  SYNC_HASH    |
 |  SYNC_MKDIR / SYNC_DELETE ───────────> |
 |  <──────────────────  SYNC_OP_RESULT   |
 |  SYNC_PULL_REQ ──────────────────────> |
 |  <── PULL_BEGIN + FILE_DATA… ───────── |
 |  SYNC_FILE_RESULT ───────────────────> |
 |  SYNC_PUSH_BEGIN ────────────────────> |
 |  <──────────────────  FILE_ACCEPT      |
 |  FILE_DATA… ─────────────────────────> |
 |  <──────────────────  FILE_RESULT      |
 |  SYNC_END(stats) ────────────────────> |
```

- PC 不接收手机完整 inventory，也不计算合并计划；PC 只提供 PC inventory、哈希、
  文件拉取、上传落盘、目录/删除原语，**计划与冲突裁决由手机完成**。
- 每个远程操作都受当前会话的 root 授权/路径沙箱约束，PC 不信任手机传来的路径。

## 6. 同步算法

### 6.1 库存与 baseline

手机扫描自身 SAF 目录，PC 按需生成 manifest；手机将 PC manifest 与本地 inventory 按
**规范化路径键**合并：

- 路径键：`NFC(path.replace('\\','/'))`，PC 侧比较用大小写不敏感；
- 保留原始 path 用于显示/落地；若两端仅大小写/Unicode 归一化不同，按冲突处理，不自动覆盖；
- 目录条目同样参与比较；文件与目录同名冲突直接标为冲突并跳过。

Baseline 每路径记录：

```text
path, isDir,
pc_size, pc_mtime, pc_sha,
phone_size, phone_mtime, phone_sha,
phone_doc_uri, updated_at
```

两端“是否修改”：

- **PC 侧**：当前 `size/mtime` 与 baseline 对应端不一致视为可能修改；涉及删除/冲突裁决时
  用 `SYNC_HASH_REQ` 取 PC SHA 与 baseline 比对，避免“仅 mtime 变化”误判。
- **手机侧**：每次同步扫描对每个文件计算 SHA-256（D16），`current_sha != baseline.phone_sha`
  才算修改；不依赖 SAF mtime。新文件无 baseline，直接视为新增。
- **mtime 仅用于 D5 冲突裁决**；若手机 provider 返回的 mtime 为 0/明显不可靠，则内容不同时
  PC 胜出（D12），并在冲突记录中标注“手机时间戳不可靠”。
- 扫描期间文件被改动导致 size/SHA 前后不一致：跳过该文件并记失败，下一次同步重试。

### 6.2 合并矩阵

对每个路径（含目录）按以下规则生成操作；`P`=PC、`H`=手机：

| P | H | baseline | 条件 | 操作 |
| - | - | -------- | ---- | ---- |
| 有 | 无 | 无 | 新文件 | 上传 H→P（目录则 MKDIR） |
| 无 | 有 | 无 | 新文件 | 拉取 P→H |
| 有 | 有 | 无 | 内容相同（size/mtime 同，或手机 SHA 与 PC SHA 同） | 仅写 baseline |
| 有 | 有 | 无 | 内容不同 | D5：mtime 新者胜；平手/手机 mtime 不可靠→PC 胜 |
| 有 | 有 | 有 | 两端都未变（P 元数据未变、H SHA 未变） | 跳过 |
| 有 | 有 | 有 | P 变、H 未变 | 拉取 P→H |
| 有 | 有 | 有 | P 未变、H 变（SHA） | 上传 H→P |
| 有 | 有 | 有 | 两端都变 | 手机 SHA 与 PC SHA 相同→仅更新 baseline；否则 D5 |
| 无 | 有 | 有 | H SHA 未变 | 删除 H（严格镜像） |
| 无 | 有 | 有 | H SHA 变 | **保留 H**，上传 H→P（D6，记冲突） |
| 有 | 无 | 有 | PC 元数据/SHA 未变 | 删除 P（严格镜像） |
| 有 | 无 | 有 | PC 变 | **保留 P**，拉取 P→H（D6，记冲突） |
| 无 | 无 | 有 | — | 删除 baseline 记录 |

补充规则：

- **D6 优先于 D5**：删除与修改冲突时不按 mtime 删改，而是保留修改方并重建到删除侧。
- **目录**：先执行所有 MKDIR（父先于子），再文件传输，最后删除（文件先于目录，深路径先于浅路径）。
  目录删除只在该目录已无保留的子项且为空时执行；若子文件因 D6 被保留，则保留该目录并更新 baseline。
  空目录也参与同步。
- **改名**按“删除旧路径 + 新增新路径”处理；离线改名且旧路径在另一端被修改时，旧文件会按 D6 保留，
  可能产生旧+新两份，记入冲突日志（首版不做 rename 检测）。
- **mtime 平手/手机时间戳不可靠**且 SHA 不同：PC 胜（D12）。
- **冲突副本（D14）**：profile 开关默认关；开启时在覆盖前把败方保存到排除同步的保留目录
  （手机 `.simpletouch-conflicts/<timestamp>/<path>`，PC `<root>/.stsync/conflicts/<timestamp>/<path>`），
  冲突记录中给出副本位置；副本不参与后续同步，需用户手动清理。删除侧无文件可备份时不产生副本。
- **批量删除保护（D15）**：profile 开关默认关；开启后可设 100/500/1000/自定义阈值。
  计划中的删除条目数（文件+目录）达到阈值时，先暂停并展示数量/前 100 条路径，用户可选
  “确认本次删除”/“跳过删除继续同步”/“取消”。跳过删除时不更新被跳过路径的 baseline，
  下次同步会再次提示；默认关闭时为纯严格镜像。
- 每次操作成功后立即（批量事务）更新 baseline；会话中断时已完成的文件保留，下次重新扫描续做。
- 计划中所有路径在本地/PC 操作前再次校验父目录不是 symlink/reparse，拒绝越界。

### 6.3 首次同步

baseline 为空时执行同一矩阵的“无 baseline”分支：两端合并，同路径不同内容按 D5 最新修改；
不做“手机清空/PC 清空”。首次同步前 UI 明确提示这是**双向合并**，可能产生大量传输。

## 7. PC 端架构

### 7.1 模块

```text
st_domain/folders/
  folder_sync_models.h     SyncInventoryEntry / SyncSessionOptions / SyncResult
  folder_sync_worker.h/.cpp  清单扫描、SHA 缓存、文件读写、目录/删除（独立线程）
st_host/folders/
  folder_sync_service.h/.cpp 会话状态机、帧处理、pull/push 流控、watcher
  folder_sync_watcher.h/.cpp ReadDirectoryChangesW（每 writable root 一线程）
st_domain/folders/folder_session.*  扩展 FOLDER_SYNC flags/路由 SYNC_* 帧
st_ui/gate_window.*      共享页写入开关/同步状态
```

### 7.2 PC 扫描

- 独立 `FolderSyncWorker` 线程；`QDirIterator` 递归，跳过 hidden/system、symlink/reparse、
  `.stsync/.trash`，限制 20,000 条、深度 32、路径 1024B；空目录也生成条目。
- 生成 `generation`（watcher 递增）；manifest 按 4096B 装填分页，按路径排序（目录优先，
  OrdinalIgnoreCase 兜底 Ordinal）以便稳定分页/调试。
- 大小写冲突：PC 侧同一小写路径出现多个真实路径 → 该批路径全部跳过并标记 `CASE_COLLISION`，
  手机同步页显示失败原因，不做静默覆盖。
- SHA 缓存 key = `canonical path + size + mtimeMs`；只在 HASH_REQ/PULL_BEGIN 计算，避免全盘哈希。

### 7.3 Watcher

- 每个 `WRITABLE + SYNC_READY` 根一个阻塞线程 `ReadDirectoryChangesW`（子树监听，
  `FILE_NOTIFY_CHANGE_FILE_NAME|DIR_NAME|SIZE|LAST_WRITE`）。
- 变化 → 2s 防抖 → `SYNC_CHANGED(rootId, generation++)` 发给所有具备 sync caps 的会话。
- watcher 溢出/网络盘不支持：标记 dirty，下次 BEGIN 直接重新扫描；手机另有 10min 兜底轮询。
- 手机上传写入期间抑制该根 watcher 事件 5s，避免自触发循环；即使触发，baseline 比对会跳过。

### 7.4 PC 写入安全

- 配置（settings.json additive，不 bump 格式）：每个共享根新增 `sync_writable=false`；
  全局新增 `folderAllowSyncExecutable=false`。未知键保留/缺省安全值，沿用现有配置容错。
- 沿用并扩展 `FolderPathPolicy`：新增写模式校验（绝对路径/`..`/ADS/盘符/保留设备名/
  尾随空格点/非法字符/深度/长度），逐段拒绝 reparse point，父目录必须位于 root 内。
- 仅 `WRITABLE` 根可写；`SYNC_READY` 需目录可写。写入父目录按需创建（同样路径校验）。
- 默认拒绝可执行/脚本扩展名（与“打开可执行”独立开关 `folderAllowSyncExecutable`，默认 false）；
  拒绝时上传返回 DENIED，手机保留本地文件并记录失败。
- 单文件上限默认 4 GiB、单会话总传输上限 100 GiB（可配置）；磁盘剩余空间低于 512 MiB 时拒绝。
- PC 日志记录 sync 开始/结束、上传/删除路径与失败原因（不含文件内容）；不写聊天/剪贴板。
- PC 共享页对每个根提供「允许手机写入」开关（默认关）+ 醒目风险提示；关闭时：
  - 停止 watcher、root flags bit1 清 0；
  - 正在进行的 sync 会话收到 DENIED/CANCEL，手机配置显示「PC 已关闭写入」。

## 8. Android 端架构

### 8.1 模块

```text
core/sync/             Kotlin JVM：SyncModels、SyncPlanner（纯函数）、SyncPathPolicy、
                       SyncSession 协议模型（可单测，不依赖 Android）
core/storage/          Room：SyncDatabase v1（profiles/entries/conflicts/runs）
core/sync-android/     SAF：SyncTreeStore（扫描/写入/临时/重命名/删除）、LocalScanner
app/                   SyncController（会话/调度/通知/装配）、SessionController 帧路由
feature/sync/          Compose「同步」页 + 添加/编辑/冲突弹层
```

### 8.2 持久化（Room `sync.db` v1）

```text
sync_profiles(
  id TEXT PK, root_id TEXT UNIQUE, root_name TEXT, tree_uri TEXT,
  lan_auto INTEGER DEFAULT 1, bt_sync INTEGER DEFAULT 0,
  delete_guard INTEGER DEFAULT 0, delete_threshold INTEGER DEFAULT 1000,
  keep_conflict_copy INTEGER DEFAULT 0,
  created_at INTEGER, last_sync_at INTEGER, last_result INTEGER, last_error TEXT
)
sync_entries(
  profile_id TEXT, path TEXT, is_dir INTEGER,
  pc_size INTEGER, pc_mtime INTEGER, pc_sha BLOB,
  phone_size INTEGER, phone_mtime INTEGER, phone_sha BLOB,
  doc_uri TEXT, updated_at INTEGER,
  PRIMARY KEY(profile_id, path)
)
sync_conflicts(
  id INTEGER PK AUTOINCREMENT, profile_id, path,
  kind INTEGER, winner INTEGER, detail TEXT, at INTEGER
)
sync_runs(
  id INTEGER PK AUTOINCREMENT, profile_id, started_at, ended_at,
  result INTEGER, added INTEGER, updated INTEGER, deleted INTEGER,
  conflicts INTEGER, failed INTEGER, detail TEXT
)
```

- 独立数据库，不 bump 聊天 DB schema；启动时 `user_version=1`。
- baseline 更新按“每个成功文件一个事务”批量提交，保证崩溃后续传不丢已完成状态。
- profiles 最多 8；同一 root 只允许一个 profile；删除 profile 时清 entries/conflicts，目标目录文件**不删除**。
- 冲突记录最多保留 1000 条、运行记录 50 条，超出按时间清理。

### 8.3 SAF 目标目录

- 添加时 `ACTION_OPEN_DOCUMENT_TREE` + `takePersistableUriPermission(READ|WRITE)`；
  profile 保存 treeUri；授权丢失 → profile 标记 `PERMISSION_LOST`，同步暂停并提示重选。
- 扫描：`DocumentsContract` 逐级查询 children，跳过 `.simpletouch-sync/.simpletouch-trash/
  .simpletouch-conflicts`；记录 `documentId/docUri/size/lastModified`；空目录也入 inventory。
  **每个文件都在扫描阶段流式计算 SHA-256（D16）**，不依赖 lastModified 判断变更；
  UI 显示“校验中 x/y”，大目录/大文件会明显延长扫描时间。
- 下载：先在目标树 `.simpletouch-sync/<profileId>/` 写临时 document，FIN 后校验 size/SHA。
  覆盖已有文件时优先：目标 → `.backup`、临时 → 目标、删除 `.backup`；任一步失败则把 `.backup`
  改回目标，保证旧文件不丢。provider 不支持 rename 时降级为“复制旧文件到临时备份→覆盖写→
  成功后删备份”，失败则用备份恢复；不使用无备份的“先删后写”。
  mtime 通过 provider 支持时设置；不可靠时仅记录，冲突裁决按 D12 由 PC 胜出。
- 上传：`openInputStream(docUri)` 读取；扫描阶段已得到 SHA，上传前若 size/hash 变化则中止重扫。
- 删除：严格镜像删除；目录只删空目录；失败记录并下次重试。默认无回收站（D3）；
  D15 批量删除保护开启时，超阈值先暂停确认。删除/修改冲突由 D6 保护修改内容。
- 目标目录与其它目录重叠/嵌套：拒绝添加（比对 treeUri 与已有 profile 的文档树）。

### 8.4 SyncController 与会话

- 帧入口（BT/LAN 读线程）→ 主线程/IO 分发；所有 SAF/Room 操作在 IO，禁止主线程。
- 会话状态：

```text
IDLE → SCANNING → MANIFEST → PLANNING → TRANSFERRING → FINALIZING → IDLE
                    ↘ CONFLICT/ERROR/CANCELLED
```

- 会话启动条件：`caps.folder_sync` + root flags 满足，且 profile 允许当前链路：
  LAN 默认 `lanAuto=true`；BT 默认 `btSync=false`，蓝牙关闭时手动按钮也不可用。
  开启蓝牙同步后允许手动/自动，UI 显示“低速链路，大文件可能很慢”。
- 一个进程同一时刻一个 sync session；多 profile 排队；聊天附件优先：sync 在两个文件之间检查
  是否有聊天附件/音频活动，必要时短暂让行（不取消当前文件）。
- 自动触发（仅当当前链路被 profile 允许）：
  1. 连接成功/HELLO 后 3s（LAN 默认；BT 需显式开启）；
  2. 收到 `SYNC_CHANGED` 对应 root 后防抖 3s；
  3. App 回到前台且距上次同步 >5min；
  4. SAF `ContentObserver` 监测目标树变化（provider 支持时）防抖 5s；同步自身写入期间及结束后
     5s 抑制 observer，避免自触发；
  5. 兜底：连接存活期间每 10min 检查一次。
- 手动「立即同步」忽略防抖但遵守链路允许与单会话互斥。
- 传输阶段按需持有短时 `PARTIAL_WAKE_LOCK`；LAN 下可另持 WifiLock（若系统支持），
  会话结束/取消/断线立即释放，不常驻。
- 断线：当前文件中止；已提交 baseline 保留；发送方/接收方临时文件按 24h 清理策略。
- 通知：同步完成/冲突可选低优先级通知（独立 channel，不含文件名正文）；默认仅 UI 状态。

### 8.5 冲突裁决实现

- `SyncPlanner` 纯函数返回 `(operations, conflicts, stats)`；不做 I/O。
- 两端都修改 → 手机扫描已有 SHA；PC 侧批量 `SYNC_HASH_REQ`；SHA 相同只更新 baseline；
  不同按 mtime，平手/手机 mtime 不可靠 → PC 胜（D12）。
- 删除 vs 修改 → 先判断修改侧内容是否与 baseline SHA 相同：
  - 相同 = 仅元数据变化 → 视为未修改，按删除传播；
  - 不同 = 保留修改方，反向重建并写 conflict。
- 冲突记录表展示：路径、冲突类型、胜出端、两端 mtime、时间；默认不产生副本（D14）。
  `keepConflictCopy=true` 时败方另存到保留目录，并在冲突记录中给出位置。
- D15 开启时，删除计划超过阈值先进入 `WAITING_CONFIRM`，由 UI 选择确认/跳过/取消；
  默认关闭时为纯严格镜像。

## 9. UI

### 9.1 Android「同步」页（新抽屉页）

```text
同步
PC 共享文件夹与手机目录双向镜像 · LAN 自动默认开 · 蓝牙默认关闭 · 最新修改优先
[连接状态] [立即同步]

[当前任务]
  文档 ↔ Documents/SimpleTouch/文档
  传输中 12/87 · 3.4 MB/s · 当前：photos/2026/a.jpg
  [取消]

[同步配置]
  文档        Documents/SimpleTouch/文档     LAN 自动 · 蓝牙关 · 上次 14:32 · 已完成
  E2E素材     Download/Sync/E2E              LAN 自动 · 蓝牙关 · 等待链路 · 2 个冲突
  [添加同步目录]

[最近冲突] 2 条  >
  2026-11-28 14:35  PC 胜出  docs/plan.md（PC 14:35 > 手机 14:31）
```

- 顶部状态卡：未连接/等待允许的链路/同步中/已完成/失败/权限丢失；显示手动同步。
- 添加流程（底部弹层四步）：
  1. 选择 PC 根（仅 `SYNC_READY + WRITABLE`，显示名称/路径/项数）；
  2. 选择手机目录（SAF；显示 URI 尾段）；
  3. 链路与保护选项：`LAN 自动同步`（默认开）、`蓝牙同步`（默认关，警告低速）、
     `批量删除保护`（默认关，可选 100/500/1000/自定义）、`保留冲突副本`（默认关）；
  4. 确认风险：双向修改、首次合并、严格删除（开启保护时说明阈值）；创建。
- 编辑：更换本地目录、链路开关、批量删除保护、冲突副本、删除配置（不删文件）、查看冲突。
- D15 超阈值时暂停：显示删除数量/前 100 条路径，按钮「确认本次删除」/「跳过删除继续同步」/「取消」。
- 冲突列表可清空；开启 D14 时显示败方副本位置；无冲突空态。
- 文件夹画布组件：绑定 root 若已有 profile，表头增加小同步角标/状态（可选 P3 后续）。

### 9.2 PC「共享」页

- 共享文件夹表格新增「同步」列：`只读` / `双向`（可写）。
- 每行操作增加「允许手机写入…」开关/菜单；开启时二次确认：
  “手机将可创建、修改、删除该目录中的文件；仅对已配对设备生效。”
- 顶部状态卡显示：`双向同步：N 个目录开放 · 监视中` / `无写入授权`；
  watcher 异常/网络盘时显示“轮询兜底”。
- 关闭写入时立即停止 watcher，已连接手机的下一次 begin 被 DENIED；
  正在传输的会话安全取消（已写入文件不回滚，手机下次重新扫描）。
- 可执行上传被拒时，PC 日志记录路径/原因；手机同步页显示失败计数。
- D15 批量删除保护由手机 profile 控制并在手机确认；PC 不额外弹窗，只在日志记录删除批次。
- PC 不区分 LAN/BT 来源，按已认证会话 + root 写入授权受理同步；蓝牙低速由手机侧提示。

### 7.5 会话快照与并发修改

PC 在 `SYNC_MANIFEST` 发送完成后保留本次会话的 **manifest 快照**（path → size/mtime）。
之后每个写操作都先按快照校验当前状态：

- push：路径在快照中 → 当前 size/mtime 必须与快照一致；路径不在快照中 → 当前必须不存在。
  不一致返回 `SYNC_FILE_ACCEPT(result=CHANGED)`，不写入任何字节。
- delete：批量内每条路径都必须在快照中且当前 size/mtime 未变；否则整批拒绝并返回
  `SYNC_OP_RESULT(result=CHANGED)`，先不执行删除。
- mkdir：目标不存在则创建；已是目录则幂等成功；已是文件则 DENIED。
- pull：除 PULL_REQ 的 expected 外，也用快照校验；不一致返回 `FILE_RESULT(CHANGED)`。

手机收到任何 `CHANGED` 后中止当前计划、发送 `SYNC_END(aborted)`，1s 后重新拉 manifest；
不使用过期快照继续覆盖。PC watcher 仍正常发送 `SYNC_CHANGED`，但并发正确性以此快照校验为准。

## 10. 限制与默认值

| 项 | 默认 |
| --- | --- |
| 最大 profile 数 | 8 |
| 单根 manifest 条目 | 20,000（超出截断并报错，不自动部分同步） |
| 路径长度/深度 | 1024B / 32 |
| 单文件大小 | 4 GiB |
| 单会话总传输 | 100 GiB |
| 单块数据 | 4079B（4096 payload − 17B header） |
| 并发文件传输 | 1/会话；多 profile 串行 |
| 链路 | LAN 自动默认开；蓝牙同步默认关（关闭时含手动） |
| 手机扫描 | 每次全量 SHA-256（D16） |
| 批量删除保护 | 默认关；开启后 100/500/1000/自定义阈值，手机确认 |
| 冲突副本 | 默认关；开启时存保留目录，不参与同步 |
| 同步触发 | 允许的链路 + 服务存活；`SYNC_CHANGED` + 10min 兜底 |
| 临时文件保留 | 24h（`.stsync/.simpletouch-sync`） |
| 磁盘保留空间 | PC/手机均至少 512MiB 可用 |
| 隐藏/系统/符号链接 | 跳过 |

## 11. 错误、恢复与边界

- **断线/超时**：清理会话与在途文件；baseline 已提交内容保留；下次全量扫描后继续。
- **无断点续传**：中断文件重新传输（协议 offset 预留 v2 后续）。
- **手机 mtime 不可靠**（SAF provider 返回 0/不准）：修改判断仍由全量 SHA 完成（D16），
  不受影响；仅 D5 冲突裁决无法比较新旧，按 D12 由 PC 胜出并标注时间戳不可靠。
- **全量哈希开销**：每次扫描读完全部文件；大目录首次同步前可能长时间停留在“校验中”。
  UI 必须显示进度，传输/扫描期间按需持有 wake lock；不因耗时静默降级为 mtime。
- **大小写/Unicode 冲突**：不自动覆盖；PC 扫描标记 `CASE_COLLISION`，手机显示需重命名。
- **路径非法/超限**：跳过并计数；不中断整个会话；UI 显示“N 项跳过”。
- **PC 磁盘满/权限拒绝**：该文件失败，保留手机侧原文件；不再向 PC 重试直到下次会话。
- **SAF 写入失败**：保留旧文件，不更新 baseline；失败重试下次。
- **PC 关闭写入/删除根**：手机端 profile 进入 `ROOT_DISABLED`，不删除本地文件，提示处理。
- **程序崩溃**：临时文件 24h 后清理；baseline 一致，重新扫描即可。
- **时钟偏差**：D5 依赖 mtime；设备时间需开启自动同步；平手/手机 mtime 不可靠时 PC 胜。
  冲突日志保留两端 mtime，便于人工复核。
- **同文件被两端同时改名**：按删除+新增处理，可能产生旧+新两份并按 D6 保留旧修改；记冲突。

## 12. 安全与隐私

- 双向同步使手机获得 PC 共享根的写权限，必须逐根显式开启；默认只读、关闭后不可建同步。
- 仅已配对/令牌认证的 LAN/BT 会话；蓝牙同步默认关闭，开启后才接受 sync 帧，降低暴露面。
- PC 写入沙箱：root 前缀、逐段 reparse 检查、拒绝绝对路径/`..`/ADS/设备名/非法字符；
  上传临时文件在 root 内，FIN 校验后才替换目标。
- 可执行/脚本默认拒绝上传；开关独立、默认关；拒绝原因回手机。
- 路径/文件名仅用于同步，不进入聊天/剪贴板；日志不记录文件内容。
- 删除严格镜像；D15 批量保护默认关闭，开启后手机确认；D6 保留修改方是删除传播的唯一例外。
- 冲突副本（D14）存入保留目录，不参与同步；关闭时只保留冲突日志。
- 不加密静态文件；LAN/BT 通道仍为明文（延续既有决策）；敏感目录建议用户自行评估。

## 13. 测试计划

### 13.1 自动化

- 协议：新增 17 类帧的编码/解码/边界（空 manifest、最后分页、超大路径、错误 result）；
  `docs/protocol/test-vectors.json` 增补双向 manifest、hash、pull/push、mkdir/delete、cancel。
- `SyncPlanner` 纯函数：完整 6.2 矩阵、全量 SHA 变更判断、目录排序、删除/修改、mtime 平手/
  不可靠时 PC 胜、首次合并、大小写/Unicode、冲突统计、D14 副本、D15 阈值暂停、幂等重跑。
- PC：扫描（隐藏/链接/上限/大小写）、路径写策略、`.part` 原子替换、SHA、watcher 防抖/抑制、
  OP 批量结果、pull/push 流控、会话快照校验（并发修改拒绝）、断线清理、BT/LAN 会话均可受理。
- Android：Room 迁移/事务、SAF TreeStore（假 DocumentProvider + 真机）、全量 SHA 扫描/写入/
  删除/重命名回退、Profile 持久授权、链路开关、ContentObserver、删除确认状态机。
- UI：添加流程、链路开关（LAN 默认开/BT 默认关）、权限丢失、进度、取消、冲突列表/副本、
  批量删除确认、PC 写入开关。
- 回归：0.40 旧端无 caps bit17 时同步页隐藏；FOLDER_* 浏览/下载/聊天/剪贴板/音频不受影响。

### 13.2 真机 E2E（LAN 主链路 + BT 开关）

1. PC 根开启写入 + 手机 SAF 目录；首次双向合并（两端各有文件）。
2. PC 新增/修改/改名/删除 → 手机；手机新增/修改/改名/删除 → PC；手机侧全量 SHA 校验。
3. 两端同时改同一文件 → mtime 新者胜；强制平手/手机 mtime=0 → PC 胜；冲突记录。
4. PC 删除 + 手机修改 → 手机保留并回传；手机删除 + PC 修改 → PC 保留并回传。
5. D14 关闭：无副本；开启：败方副本落在保留目录且不参与同步。
6. D15 关闭：删除立即传播；开启低阈值：超限暂停，确认/跳过/取消行为正确。
7. 两端都删除 → baseline 清除；空目录创建/删除。
8. 中文/长路径/深层目录/2000 文件初始同步；大文件（≥1GB）；取消/断线/杀 App 后重扫。
9. PC watcher 变更通知自动触发；10min 兜底；PC 网络盘/关闭写入/DENIED。
10. 聊天附件与同步并发：聊天优先，sync 让行；音频/麦克风不受影响。
11. 可执行上传拒绝、symlink/路径逃逸拒绝、大小写冲突、SAF 权限丢失。
12. 重启 PC/手机、令牌重连后 profile/baseline 恢复，不重复传输已完成文件。
13. 两台手机同步同一 PC 根：root 级串行，后到者 BUSY 退避后成功，内容不交叉覆盖。
14. BT 默认关：蓝牙链路不建立同步且手动禁用；开启后小文件手动/自动同步成功，UI 警告低速。
15. 会话中途在 PC 修改同一文件/新增同名文件：push/delete 被 CHANGED 拒绝，手机重拉 manifest 后按新状态处理，不覆盖并发修改。

### 13.3 性能/稳定性

- 2000 文件/10GB 初始同步吞吐（LAN ≥4 MiB/s 目标）与 UI 不 ANR。
- 手机全量 SHA 扫描 2000 文件/10GB 的耗时、耗电、进度反馈；大文件扫描取消。
- 30min 持续小文件变更浸泡；内存/句柄稳定；watcher 溢出回退。
- manifest 20k 条目内存/分页；Room 批量事务耗时；SAF 扫描 5k 文件耗时。

## 14. 实施阶段

| 阶段 | 内容 | 门禁 |
| ---- | ---- | ---- |
| P0 | 协议 v2.1：帧/caps/root flags/向量；0.40 兼容性回归 | 双端 codec/向量绿；旧端忽略 sync |
| P1 | PC：SyncWorker/扫描/写入沙箱/watcher/流控；共享页写入开关 | PC 单测；Loopback pull/push/delete |
| P2 | Android：core:sync planner + Room + SAF TreeStore/全量 SHA 扫描 + SyncController | JVM planner 矩阵；Room/androidTest |
| P3 | UI：同步页/添加流程/链路开关/删除保护/冲突副本；PC 共享页状态；自动触发/通知 | UIA/Compose 测试；真机页面 |
| P4 | 全量 E2E、性能、文档/版本 0.41.0（versionCode 50） | 验收报告 + 回归 |

建议双端 0.41.0 同发；sync 为可选能力，不与 0.40 强制 lockstep。

## 15. 已确认项与残余风险

以下决策已确认并纳入实施：D1–D16（含链路开关、PC 逐目录写入、可执行拒绝、冲突副本、
批量删除保护、手机全量 SHA、0.41.0/协议 v2.1）。

残余风险（接受并监控，不再作为待审项）：

1. **全量 SHA 开销**：手机每次扫描读取全部文件，大目录首同步慢、耗电高；UI 必须显示进度，
   不静默降级；后续版本可评估“provider 可靠时按 mtime 缓存”的优化。
2. **严格删除**：D15 默认关闭，误删仍会双端传播；D6/冲突日志/PC 写入授权为兜底。
3. **PC 写入授权**：仅逐目录开关，无全局总开关/设备白名单；依赖配对令牌与最小授权。
4. **手机 mtime 不可靠**：变更检测由 SHA 保证；冲突裁决无法比较新旧时 PC 胜。
5. **SAF provider 差异**：rename/原子写/mtime 支持不一致；采用备份+回退，仍可能有 provider
   特定行为（云盘目录尤其明显）。
6. **蓝牙链路**：默认关闭；开启后吞吐低、后台耗电高，仅建议小目录/手动使用。
7. **协议编号**：0x68–0x78 与 caps bit17 已确认；后续功能不得复用该区间。
8. **多手机同根**：PC root 级串行，避免交叉覆盖；不同手机仍是独立 baseline/冲突视图。

> 方案已按确认项更新。待最终开工指令后按 P0–P4 实施 0.41.0。