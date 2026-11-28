# 0.41.0 发布说明 —— 双向文件夹自动同步（协议 v2.1）

> 日期：2026-11-28 ｜ Android 0.41.0 (versionCode 50) + PC Qt 0.41.0 ｜ 协议 v2.1 additive
> 方案：[folder-sync-plan.md](../../docs/folder-sync-plan.md)

## 新增

- **PC ↔ 手机双向文件夹同步**：PC 共享根 ↔ 手机 SAF 目录；首次两端合并，冲突最新修改优先
  （平手/手机时间戳不可靠时 PC 胜），删除严格镜像、删除/修改保留修改方。
- **协议 v2.1**：`SYNC_*` 0x68–0x78（变更通知/清单/哈希/目录/删除/拉取/上传/文件块/终态/取消），
  caps bit17 `FOLDER_SYNC`；`FOLDER_SYNC` root flags bit1 `WRITABLE`、bit2 `SYNC_READY`。
  `HELLO.ver` 仍为 2，0.40 对端可互连但不支持同步。
- **PC 端**：manifest 快照 + 写入沙箱 + 逐目录「允许手机写入」（默认关）+ 可执行上传默认拒；
  `ReadDirectoryChangesW` watcher（每可写根一线程，写回抑制 5s）；共享页状态列 `只读/双向`。
- **Android 端**：新「同步」页（链路开关、批量删除保护、冲突副本、立即同步/取消/冲突记录）；
  `core:sync` 纯 Kotlin 三路合并计划器 + `sync.db` Room baseline/conflicts/runs；
  SAF 目标目录（持久授权、备份替换、全量 SHA 扫描）。
- **批量删除保护 / 冲突副本**：默认关闭；开启后按阈值在手机端确认，冲突副本落在排除同步的
  保留目录（PC `.stsync/conflicts/`、手机 `.simpletouch-conflicts/`）。

## 安全与限制

- PC 写入授权逐目录默认关闭；仅已配对设备；可执行/脚本上传默认拒绝（PC 设置可放开）。
- 同步触发：默认 LAN 自动；蓝牙默认关闭（开启后手动/自动均可，UI 提示低速）。
- 手机侧每次扫描全量 SHA-256；大目录/大文件首同步耗时长，UI 显示进度。
- 单 PC root 全局串行同步；单文件 ≤4GiB；manifest ≤20,000 条；路径 ≤1024B / 深度 ≤32。
- 0.40 对端互连正常，但同步页会显示「PC 需升级」；同步能力按 caps 协商，不影响其他功能。

## UI 微调（2026-11-28，连接页）

- 标题栏 `v0.41.0` 与连接状态去掉浅色药丸底，改为纯文字（浅/深色一致）。
- 状态卡「启动连接 / 断开连接」合并为一个按钮，移到卡片右上角；按钮随链路状态在
  「启动连接（主色）/ 断开连接（红描边）」间切换，放弃重连后自动复位。
- 卡片右下角原先固定的「断线按 1→2→4→8→15→30 s 退避重连」改为**实时重试倒计时**
  （`LinkRunner::retryScheduled/retryCleared` → `AppController` → 每秒刷新，显示
  「第 N/M 次重试 · Xs 后」，无待重试时留空）。
- 其余页面/控件未改动。

## 验收热修（真机 E2E，2026-11-28）

双向同步在真机验收中发现并修复 18 项缺陷（详见 [folder-sync-acceptance.md](../../docs/folder-sync-acceptance.md) §4），
其中影响最大的三条：

- **PC `syncReady` 未赋值** → 所有 `SYNC_BEGIN` 被 DENIED（同步完全不可用）。
- **SAF `renameTo` 不跨目录** → 下载文件滞留临时目录却被记为已同步，下一轮误判「手机已删除」→ **误删 PC 文件**；
  改为 `DocumentsContract.moveDocument` + 校验失败回滚，且失败会话不写 baseline。
- **状态机 phase 与中文文案混用** → `SYNC_MANIFEST` 到齐也不继续（卡死在「接收 PC 清单」）。

其余包含：PEER caps 被蓝牙监听重置、会话结束不发 `SYNC_END`（PC 会话残留 Busy）、
push offset 异步游标竞态、停滞看门狗、HASH 分批按响应尺寸、删除保护按钮重叠/跳过不清基线、删除阈值 100/500/1000 可选。

## 测试

- PC：`build.bat release --test` —— 184 cases / 9238 assertions（含 sync codec、扫描/沙箱、
  FOLDER_SYNC root flags、SYNC 向量）。
- Android：`:core:protocol` + `:core:sync` JVM 全绿；`:core:storage` Room androidTest 覆盖
  profile/baseline/conflict/run；`:app` ChatController 原有用例保持。
- E2E/真机验收见 [../../docs/folder-sync-acceptance.md](../../docs/folder-sync-acceptance.md)。
