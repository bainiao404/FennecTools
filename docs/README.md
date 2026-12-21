# FennecTools 文档索引

> 基线：0.51.0 ｜ 协议 v4.0 ｜ 最后整理：2026-12-22
>
> 本文件是仓库文档的唯一入口。当前有效文档入库；开发期计划、验收证据、截图与历史
> 资料放在本地 `_dev/`（已忽略），过期历史档放 `_dev/archive/<日期>/`。

## 当前文档

| 文档 | 状态 | 说明 |
|---|---|---|
| [`protocol.md`](protocol.md) | **权威** | 线协议 v4.0：帧/消息/caps/认证/LAN；变更先改本文与向量 |
| [`protocol/test-vectors.json`](protocol/test-vectors.json) | 权威 | 双端编解码共用向量（version 4） |
| [`protocol/lan-auth-vectors.json`](protocol/lan-auth-vectors.json) | 权威 | LAN 认证向量（PBKDF2/HMAC/AES-GCM，FT-* 域） |
| [`protocol/lan-discovery-vectors.json`](protocol/lan-discovery-vectors.json) | 权威 | LAN UDP 发现向量（FTD1） |
| [`architecture.md`](architecture.md) | 当前 | 双端模块图、依赖/命名规范、运行身份与兼容策略 |
| [`pairing-guide.md`](pairing-guide.md) | 当前 | 蓝牙 RFCOMM / 局域网配对与首连 |
| [`widget-packages.md`](widget-packages.md) | 当前 | 负一屏自定义组件包（声明式 JS / 原生 ABI v2） |
| [`../README.md`](../README.md) | 当前 | 项目总览、快速开始、已知限制 |
| [`../CHANGELOG.md`](../CHANGELOG.md) | 当前 | 0.39–0.51 版本历史 |
| [`../android/README.md`](../android/README.md) | 当前 | Android 模块/构建/测试 |
| [`../pc/README.md`](../pc/README.md) | 当前 | PC 构建/运行/测试/打包/CLI |
| [`../pc/THIRD-PARTY-NOTICES.md`](../pc/THIRD-PARTY-NOTICES.md) | 合规 | 第三方组件许可声明 |
| [`../pc/fennec_ui/package-readme.txt`](../pc/fennec_ui/package-readme.txt) | 合规 | 便携包内 `README.txt` |
| [`tools/check_links.py`](tools/check_links.py) | 工具 | 相对链接检查；拒绝指向 `_dev` 的链接 |

## 维护规则

1. **协议先行**：协议行为变更先改 `protocol.md` 与向量，再改双端代码。
2. **当前状态只写一处**：版本与测试计数不复制到多个文档；构建命令写各端 README。
3. **链接必须可解析**：提交前在仓库根运行
   `python -I docs/tools/check_links.py`（`--all` 含未跟踪文档）。
4. **历史不重新入库**：计划/验收/截图/旧发布说明默认进 `_dev`；只有对外发布文档
   （协议、配对、组件包、发布说明、许可）入库。
5. **删除前先归档**：任何文档/资源删除前先复制到 `_dev/archive/<日期>/`。