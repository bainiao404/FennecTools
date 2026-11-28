# 0.41.0 文件夹自动同步（双向镜像）验收报告

> 日期：2026-11-28 ｜ 版本：Android **0.41.0 (versionCode 50)** + PC Qt **0.41.0** ｜ 协议 **v2.1**
> 方案：[folder-sync-plan.md](folder-sync-plan.md)（D1–D16）｜ 测试机：Xiaomi Pad 5 Pro（M2105K81AC，API 30）
> PC：Windows 10 19044 x64，Qt 6.8.3 / MSVC 2022；链路：LAN TCP（PC 192.168.98.155:47824）

## 1. 结论

双向同步全链路在真机跑通：首次合并、PC watcher 自动跟随、手机侧上传、严格镜像删除、最新修改优先的
冲突处理、冲突副本、批量删除保护（确认/跳过）、断线重连后自动同步、稳态零操作对账均通过。

验收过程**发现并修复 18 个实现缺陷**（其中 3 个会导致数据丢失或功能完全不可用，见 §4），
协议 v2.1 字节布局与 PC/Android 互通无需变更。**结论：0.41.0 可发布**。

遗留事项见 §5（蓝牙链路本次未建立、手机侧自动同步依赖 10min 兜底轮询、大目录性能）。

## 2. 自动化结果

| 套件 | 结果 |
| ---- | ---- |
| PC `st_tests` | **184 cases / 9238 assertions**，0 失败（含 sync codec、扫描/沙箱、SYNC 向量） |
| PC UIA | `uia_gate_probe.ps1` / `uia_m6_probe.ps1` 0 失败（共享页新增写入开关/状态列不破坏既有控件树） |
| Android JVM | **386 tests / 0 失败**：`:core:protocol` 51（含 `SyncCodecTest` 13、85 条共享向量）、`:core:sync` 计划器 14、workspace 250、其余各模块 |
| Android androidTest | **227 通过 / 2 skipped / 0 失败**（app 52（含 `SyncTreeStoreDeleteTest` SAF 删除原语）、workspace 144、clipboard 14、audio 5、touchpad 3、storage 6（含 `SyncDatabaseTest` 2）、core:net 1、**feature:sync 2**（新增删除保护 UI）） |
| 构建 | Android `assembleRelease`（50/0.41.0，3.49MB）；PC Release + 便携 ZIP `SimpleTouchAgent-0.41.0-win64.zip`（14,013,607B，SHA256 `097694AE…F354A`） |

## 3. 真机 E2E

### 3.1 环境与配对

1. 手机 `发现附近 PC` 扫描到 `DESKTOP-BOA23BV@192.168.98.155:47824`，输入配对码配对成功。
2. PC 共享根：`SyncE2E → C:/SyncE2E/pcroot`（共享页勾选「允许手机写入」）；手机目标：
   `/sdcard/st-sync-e2e`（SAF 目录选择器，持久授权）。
3. 注意（MIUI DocumentsUI 特性）：目录选择器的列表/网格行**不响应 `input tap`/`swipe`/`motionevent`**
   注入，只能用无障碍 `ACTION_CLICK`；确认目录后还有一次 MIUI 隐私授权弹窗（需点「允许」）。
   验收用 debug-only `SafPickProxyActivity` + instrumentation 驱动完成（脚本见 §6）。

### 3.2 首次合并（D7）

| 侧 | 初始内容 |
| ---- | ---- |
| PC | `a.txt`、`docs/b.txt`、`stale.txt` |
| 手机 | `c.txt` |

首轮同步后：手机得到 `a.txt`/`docs/b.txt`/`stale.txt`，PC 得到 `c.txt`；
再跑一轮计划 0 操作（稳态），日志 `END result=0 added=0 updated=0 deleted=0`。

### 3.3 PC→手机自动跟随（D8，watcher）

改写 PC `a.txt`（`pc-a-v2`）→ PC `[folder-watcher] changed` → 2s 防抖 `SYNC_CHANGED` →
手机 3s 防抖 BEGIN → 手机 `a.txt` 内容变为 `pc-a-v2`（无需手动操作）。

### 3.4 手机→PC（D8）

改写手机 `c.txt`（`phone-c-v2`）→ 「立即同步」→ PC `c.txt` 变为 `phone-c-v2`（PUSH ok）。
手机侧无 watcher，自动同步依赖 10min 兜底轮询（§5 遗留）。

### 3.5 删除严格镜像（D3）

删 PC `stale.txt` → watcher → 手机 `stale.txt` 被删除（缓存失效 + 严格镜像）。
批量场景：PC 删 120 个 `bulk/*` 文件 → 手机提示「将删除 121 项」（含目录），确认前不执行（详见 §3.8）。

### 3.6 冲突：最新修改优先（D5/D12）

| 场景 | PC mtime vs 手机 mtime | 结果 |
| ---- | ---- | ---- |
| 两侧同改，手机更新 | 1795833790748 < 1795833793000 | 手机胜：PC `a.txt` 变为手机内容；冲突记录 `kind=0 winner=1` |
| 两侧同改，PC 更新 | 1795833830661 > 1795833830000 | PC 胜：手机 `a.txt` 变为 PC 内容；冲突记录 `winner=0` |

### 3.7 冲突副本（D14）

开启「保留冲突副本」后构造 PC 胜冲突：手机侧保存败方副本
`.simpletouch-conflicts/1795834231694/phone_a.txt`（内容为手机旧版本），冲突表 `copy_path` 记录该 URI。

### 3.8 批量删除保护（D15）

- 阈值选择：100/500/1000 三档 chips（新增）；本次用 100 验证 121 项批量删除，用 1 验证单项删除。
- 触发与计数：PC 删除 120 个 `bulk/*` → 手机提示「将删除 121 项」（含目录），阈值 100 生效；
  确认前手机文件保持不动，状态/文案正确。
- 确认执行：单项场景（阈值临时 1）由真机驱动用例用无障碍 `ACTION_CLICK` 点「确认本次删除」，
  手机 `a.txt`/`c.txt` 被删除、PC 端 `END deleted=2`；`SyncTreeStore.delete` 原语另由
  `SyncTreeStoreDeleteTest` 覆盖。
- 「跳过删除」保留文件且**不清基线**（下一轮仍会再次提示，不再反向上传）。
- 确认 UI 为模态 `AlertDialog`（标题「确认批量删除」）。首版行内并排按钮在注入点击下
  「确认」会落到「跳过」，已改为对话框（破坏性操作也更适合模态确认）。
  `feature:sync` UI 测试覆盖对话框结构与三档 chips；对话框按钮的**点到点执行**建议发布前手动点一次
  （本机注入点击在对话框窗口存在坐标偏移，自动化只能验证结构）。

### 3.9 重连与连接即同步（D8）

杀 App → 改 PC 文件 → 重启 App：自动重连（令牌）+ 连接后自动同步（HELLO→onConnected→pendingAutoSync
在 Room profile 加载完成后补触发），PC 端记录新会话 `added=1`，手机文件更新。

### 3.10 蓝牙链路（D9）

本次未建立蓝牙链路（WLAN 直连为验收主链路）。D9 的链路门控（LAN 默认自动、蓝牙默认关闭，
关闭时手动/自动均不建立同步）由 `SyncController.autoAllowed/manualAllowed` 实现，
已在计划的链路矩阵中说明，建议后续在 BT 环境补一次冒烟。

## 4. 验收中发现并修复的缺陷

| # | 缺陷 | 影响 | 修复 |
| - | ---- | ---- | ---- |
| 1 | PC `AppController` 构造 `FolderRoot` 未设 `syncReady`（默认 false），`handleBegin` 要求 writable && syncReady | **所有 BEGIN 被 DENIED，同步完全不可用** | `roots` lambda 计算 `syncReady = sync_writable && dir && writable` |
| 2 | Android `startListening()`（启动/退避重试蓝牙监听）无条件清空 `peerCaps` | 已建立的 LAN 会话能力被抹掉 → 同步页误报「PC 需升级」 | 仅无活动链路时清空 |
| 3 | `updateStatus(profileId, phase, message)` 的 phase 被塞入中文文案；`onManifestComplete` 比较 `"MANIFEST"` | **清单到齐也不继续，同步卡死** | 拆分 token/display：`updateStatus(profile, token, display, message)` |
| 4 | `SyncTreeStore.replaceFromTemp` 用 `renameTo`（SAF 只改显示名，不换目录） | 下载文件滞留 `.simpletouch-sync/`，却被记为已同步 → 下一轮误判「手机删除」→ **误删 PC 文件（数据丢失）** | 用 `DocumentsContract.moveDocument` 跨目录移动，`renameDocument` 改名，失败回退复制并清理残留 |
| 5 | 失败操作不计数，收尾照写 baseline | 落盘失败仍算成功 → 连锁误删 | `failedOps` 计数；失败会话不写 baseline、不发 DONE |
| 6 | 会话结束不发 `SYNC_END` | PC 会话不释放，下一轮 BEGIN 一直 Busy | 收尾发送 END（DONE/ABORTED） |
| 7 | PC push offset 校验用异步回填的 `push_.written` | LAN 高速连发时误判 `offset gap` | 新增 core 线程同步推进的 `push_.received` 做 offset 校验 |
| 8 | `clearRuntime()` 不释放 `running` | 会话中断后手动同步被永久忽略 | 清理时释放 |
| 9 | 无停滞看门狗（MANIFEST/传输阶段可无限等待） | 卡死后无自愈 | 按阶段阈值（BEGIN 10s / MANIFEST 30s / 传输 120s）检查 `lastProgressAt`，超时 CANCEL+清理；`WAITING_CONFIRM` 不介入 |
| 10 | 冲突副本文件名前缀用胜方 | 语义误导（存的是败方内容） | 前缀改为败方 `phone_` |
| 11 | 添加目录表单标签硬编码「手机目录未选择」 | 选了目录仍显示未选择 | 显示已选目录名；未选时「创建同步」禁用 |
| 12 | `startExecution` 把手机扫描写入 `lastPcEntries` | 哈希重规划用错清单 | 移除该赋值 |
| 13 | 删除阈值不可配（固定 1000） | D15 要求 100/500/1000 可选 | 新增阈值 chips（添加表单 + profile 卡片） |
| 14 | 删除保护「确认/跳过」行内按钮在注入点击下互相串（点确认触发跳过） | 点确认实际跳过 | 改模态 `AlertDialog`（标题「确认批量删除」）+ `feature:sync` UI 测试锁定结构 |
| 15 | 「跳过删除」仍落 `baselineDeletes` | 保留的文件被当新增反向上传 | 跳过时保留基线 |
| 16 | HASH 请求按请求尺寸分批，PC 响应帧超上限后编码失败且静默 | 手机停在 HASH 120s 超时 | 按响应尺寸（pathLen+path+32B SHA）分批 |
| 17 | 手机侧 `SyncTreeStore.delete` 失败不计入 `failedOps` | 删除失败仍显示「已完成」 | 建目录/删除失败计数 |
| 18 | `SYNC_CHANGED` 仅活跃会话发送；手机缺 10min 兜底 | PC 改动需重连才同步 | `FolderSyncSession::notifyRootsChanged(path)` 无会话也发；手机增加 10min 轮询 |

## 5. 遗留与建议

1. **蓝牙链路门控**（D9）未在真机 BT 环境回归；实现已在，建议补一次冒烟。
2. 手机侧改动无 watcher，自动跟随依赖 **10min 兜底轮询**（D8 语义为「连接存活即同步」，
   实际手机侧最大延迟 10min；如需更快可评估定期扫描前台化或 MediaStore 监听）。
3. 大目录性能：本次 120 小文件拉取约 2 分钟（SAF 每文件 5-6 次 IPC），可考虑批量建目录/合并校验。
4. 阈值仅 100/500/1000 三档（D15 提过「自定义」，暂未提供输入框）。
5. PC 端 `.stsync/` 在失败中断时可能留下 `.part` 临时文件（已列入保留目录，不参与同步；
   建议下次 BEGIN 时清理该会话的临时文件）。

## 6. 复现脚本（本机 MIUI 环境）

- SAF 授权（DocumentsUI 不吃注入点击）：debug-only `SafPickProxyActivity`
  + instrumentation 无障碍驱动选择 `/sdcard/st-sync-e2e` 并点「允许」。
- 删除确认/开关等 Compose 控件：用 `ACTION_CLICK` 无障碍动作；标签与阈值 chips 的绑定由
  `feature:sync` 的 `SyncScreenGuardTest` 覆盖。
- 端到端日志：PC 侧 `[folder-sync] BEGIN/MANIFEST/HASH_REQ/PUSH/DELETE/END`；手机侧
  `log()` 运行日志（连接页日志卡）+ `sync.db`（profiles/entries/conflicts/runs）。
