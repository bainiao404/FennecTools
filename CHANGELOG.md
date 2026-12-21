# Changelog

FennecTools 版本历史。0.39–0.50 的详细原文已归档到本地
`_dev/archive/2026-12-22/pc-release-notes/`（不随仓库分发）。

## 0.51.0（2026-12-22）— FennecTools 品牌与架构断代

**命名/身份**
- 项目更名为 **FennecTools**；Android applicationId/namespace 改为 `com.fennectools.app`，
  APK 输出 `FennecTools-0.51.0.apk`。
- PC 模块/目录/命名空间改为 `fennec_*` / `fennec::`；可执行文件为 `FennecTools.exe`、
  `FennecToolsCli.exe`、`FennecToolsTests.exe`；包名 `FennecTools-0.51.0-win64.zip`。
- 版本号唯一来源为仓库根 `VERSION`；Gradle/CMake/RC/manifest/package.bat 全部派生。

**协议 v4.0 / 插件 ABI v2**
- `HELLO.ver=4`；LAN magic `FTL1/FTL0/FTD1`；认证域 `FT-AUTH-*`/`FT-PAIR-*`/`FT-TOKEN*`；
  RFCOMM 服务名 `FennecTools` + 新 UUID；旧 v3 客户端 `BYE(3)`。
- 插件 IID `com.fennectools.addon/2.0`、`com.fennectools.widget/2.0`；内置 add-on ID
  `com.fennectools.negone`；旧 DLL 隔离不加载。
- 测试向量、LAN 认证/发现向量全部重算。

**Android 架构**
- 领域层从 UI feature 下沉：新增 `:core:workspace`、`:core:clipboard`、`:core:chat`、
  `:core:audio`；`:core:sync` 转 Android 库并吸收同步控制器；删除 `:feature:files`。
- `AppContainer` 接管 Application 装配；`KeyboardLinkPort` 取代全局通道持有者；
  抽出 `RelistenPolicy`/`LanPriorityPolicy`。
- 依赖规则 `app → feature → core`，新增架构门禁与 detekt baseline。

**PC 架构**
- `fennec_ui` 按 shell/pages/components 落目录；`fennec_host` 按 app/connection/
  clipboard/files/tiles/screen_time/chat/audio/settings 落目录。
- 删除未引用的 `ClipboardSession`（619 行）；插件 API/组件包文档并入 `docs/`。

**发布物**
- Android：`FennecTools-0.51.0.apk`（versionCode 5100）。
- PC：`FennecTools-0.51.0-win64.zip`（15,855,020 bytes，SHA-256
  `29C3DEC1D7476DB5B547F84CA056CD6CBE71956DB558A5EECA2388BB6D72AF05`）。

**迁移说明**
- Android：新 applicationId，需卸载旧 App、重装、重新配对/启用输入法/授予 SAF。
- PC：首次启动把 `%LOCALAPPDATA%\SimpleTouch\Agent` 复制到
  `%LOCALAPPDATA%\FennecTools\Agent`；旧 LAN 令牌因协议 v4 失效。
- 负一屏内置 add-on 的启用状态与数据目录自动迁到新 ID；旧原生插件需按 ABI v2 重编译。

## 0.50.0（2026-12-19）

剪贴板 v3 双表（PC 表/安卓表独立、持久化、置顶、手机点按=PC 光标粘贴）；负一屏自定义
组件包（声明式 JS / 原生 DLL，QuickJS-ng）；磁贴板视觉与 favicon；网页搜索建议、书签
收藏、系统资源组件；输入钩子线程化；UI 高度可配置。

## 0.44.0（2026-12-08）

PC 屏幕时间：使用统计、应用排行、7 天/24 小时趋势、限额与连续使用提醒、键鼠聚合与
热点图；本地 SQLite，不产生协议流量。

## 0.42.0（2026-12-04）

磁贴板：PC 自由画布编辑器 + 手机画布组件渲染/动作回发；协议 v2.2 `TILE_*`。

## 0.41.0（2026-12-02）

双向文件夹自动同步：首次合并、冲突最新修改优先、删除保护；协议 v2.1 `SYNC_*`。

## 0.40.0（2026-11-30）

消息中心：PC ↔ 手机文本 + 任意文件，SQLite/Room 持久化、未读排序、通知、送达/取消；
协议 v2.0 `MSG_*`。

## 0.39.0（2026-11-27）

首个 Qt/C++ PC Agent：单写者内核、RFCOMM、热键、剪贴板、任务栏、文件、音频镜像/
麦克风、八页 UI；取代 .NET 实现（冻结在 `net` 分支）。