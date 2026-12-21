# FennecTools 文档索引

> 基线：Android **0.48.0** ｜ PC **0.50.0** ｜ 协议 **v3.0** ｜ 最后整理：2026-12-19
>
> 本文件是仓库文档的唯一入口。**当前有效文档入库**；开发期计划、验收证据、截图、设计样板
> 与已过时的历史资料放入本地 `_dev/`（已在 `.gitignore` 忽略），其中明确过期的历史档放入
> `_dev/archive/<日期>/`，不随仓库分发。

## 当前文档

| 文档 | 状态 | 说明 |
|---|---|---|
| [`protocol.md`](protocol.md) | **权威** | 线协议 v3.0：帧/消息/caps/分帧/认证；任何协议变更先改本文与 `protocol/*.json` |
| [`pairing-guide.md`](pairing-guide.md) | 当前 | 蓝牙 RFCOMM / 局域网配对与首连操作指南 |
| [`protocol/test-vectors.json`](protocol/test-vectors.json) | 权威 | 双端编解码共用测试向量（version 3） |
| [`protocol/lan-auth-vectors.json`](protocol/lan-auth-vectors.json) | 权威 | LAN 认证向量（PBKDF2/HMAC/AES-GCM） |
| [`protocol/lan-discovery-vectors.json`](protocol/lan-discovery-vectors.json) | 权威 | LAN UDP 发现向量 |
| [`../README.md`](../README.md) | 当前 | 项目总览、功能、架构、构建入口 |
| [`../android/README.md`](../android/README.md) | 当前 | Android 模块/构建/测试/源集 |
| [`../pc/README.md`](../pc/README.md) | 当前 | PC 构建/运行/测试/打包/CLI/目录 |
| [`../pc/docs/README.md`](../pc/docs/README.md) | 当前 | PC 发布说明索引（0.50 当前 + 0.39–0.44 历史） |
| [`../pc/docs/release-notes-0.50.0.md`](../pc/docs/release-notes-0.50.0.md) | 当前 | 0.50 当前版本说明（含 0.45–0.50 摘要） |
| [`../pc/THIRD-PARTY-NOTICES.md`](../pc/THIRD-PARTY-NOTICES.md) | 合规 | 第三方组件许可声明（随发布包分发） |
| [`../pc/st_ui/package-readme.txt`](../pc/st_ui/package-readme.txt) | 合规 | 便携包内 `README.txt` |

## 历史与本地归档

- `pc/docs/release-notes-0.39.0.md` ～ `0.44.0.md`：历史版本记录，保留在仓库但**不代表当前实现**；
  入口见 [`pc/docs/README.md`](../pc/docs/README.md)。
- `_dev/docs/`：开发期计划/验收/里程碑（未跟踪）。
- `_dev/pc/docs/`：PC Phase-0/M1–M7/负一屏报告（未跟踪）。
- `_dev/archive/<日期>/`：本次及以后明确过期的文档/资源归档（未跟踪）。

## 维护规则

1. **协议先行**：协议行为变更必须先改 `protocol.md` 与对应测试向量，再改双端代码。
2. **当前状态只写一处**：根 README 只保留项目级状态；Android/PC 细节写各自 README；
   发布历史写 `pc/docs/`。避免同一条版本号在多个文档中互相矛盾。
3. **不硬编码易过期计数**：测试数量写“命令 + 最后验证日期”，不要在多处复制。
4. **链接必须可解析**：相对链接只指向仓库内文件；指向 `_dev` 的资料请写纯文本说明，
   不要写成 Markdown 链接。提交前在仓库根运行 `python -I docs/tools/check_links.py`
   （加 `--all` 可包含未跟踪文档）。
5. **历史资料不重新入库**：计划/验收/截图/设计样板默认进 `_dev`；只有对外发布文档
   （协议、配对指南、发布说明、许可）才入库。
6. **清理前先归档**：删除任何文档/资源前，先复制到 `_dev/archive/<日期>/`，再提交删除。