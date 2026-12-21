# FennecTools 架构与约定

> 基线：0.51.0 ｜ 协议 v4.0 ｜ 本文只写结构与规则，功能细节见根 README。

## 1. 依赖方向

**Android**：`app → feature → core`，feature 之间禁止生产依赖。

```
:app                 组合根：AppContainer、SessionController/Pipeline、LAN、Settings、
                     MainActivity/导航/连接与设置页面
:core:protocol       纯 Kotlin：帧/消息/编解码/常量（无 Android）
:core:transport      链路抽象 + KeyboardLinkPort（无 Android）
:core:net            LAN TCP 客户端/认证/发现
:core:bluetooth      RFCOMM 服务端
:core:message        聊天模型/文本服务（纯 Kotlin）
:core:storage        Room（消息/同步库）
:core:attachments    附件传输引擎
:core:sync           同步计划器 + SAF/Room 编排
:core:workspace      画布模型/端口/serde/几何/资源 + Folder/Tile 控制器 + 图标缓存
:core:clipboard      采集/双表同步/持久化/粘贴帧/缩略图
:core:chat           ChatController + FileTransferController
:core:audio          音频/麦克风控制器 + 纯数学
:core:designsystem   MIUI 令牌与壳层组件
:feature:*           只放 Compose UI 与 UI 状态
```

**PC**：`fennec_protocol ← fennec_transport ← fennec_domain ← fennec_platform/host ← fennec_ui`。

- `fennec_protocol` 必须保持 Qt-free，且不包含其他 fennec 模块。
- `fennec_domain` 只依赖 protocol 与端口，不得 include transport。
- `fennec_ui` 不得 include platform/transport。
- 分层门禁：`python pc/tools/check_layers.py --strict`（已接入 CTest）。

## 2. 目录约定

### Android

```
app/       组合根与壳层（Session/连接/设置/页面）
core/      protocol/{frame,message,codec,consts}；其他模块按领域单包
feature/   仅 Compose UI；workspace 目前仍为单包，后续按 canvas/widgets/sheets 分包
```

- 包名与模块路径一致：`com.fennectools.core.*`、`com.fennectools.feature.*`、`com.fennectools.app`。
- 文件 = 主声明；后缀：`*Screen`、`*Sheet`/`*Dialog`、`*Card`/`*Section`/`*Row`、
  `*Controller`、`*Store`、`*Port`、`*State`、`*Codec`、`*Format`/`*Math`、`*Assembler`。
  不再新增 `*Page`/`*Pane`/`*Manager`/`*Helper`/`*Util`。
- 资源前缀：`ic_mi_*`（designsystem）、`ic_wk_*`（workspace）。
- 架构门禁：`python android/tools/check_architecture.py`（模块边 + 包路径）。

### PC

```
fennec_ui/{shell,pages,components}  fennec_host/{app,connection,clipboard,files,tiles,
screen_time,chat,audio,settings}    fennec_domain/{core,input,clipboard,audio,folders,
messages,taskbar,tiles,screen_time,config,ports}  fennec_platform/{win,input,clipboard,
taskbar,folder,audio,gamepad,crypto,probes}       fennec_addon_negone/{panel,widgets,packages}
```

- 文件名 snake_case；类名 PascalCase；一文件一主类。
- 后缀：`_page/_window/_widget/_dialog/_controller/_service/_session/_store/_repository/
  _port/_probe/_codec/_model/_worker`；测试统一 `*_test.cpp`。
- 头文件路径镜像命名空间：`fennec/<module>/...`。

## 3. 运行身份与兼容

| 项 | 0.51.0 值 | 兼容策略 |
|---|---|---|
| Android applicationId | `com.fennectools.app` | 断代：需卸载重装/重配对 |
| PC 模块/命名空间 | `fennec_*` / `fennec::` | 源码级断代 |
| 协议 | v4.0；`FTL1/FTL0/FTD1`；`FT-*` 认证域 | 旧 v3 客户端 BYE(3) |
| RFCOMM | 服务名 `FennecTools` + 新 UUID | 需重新配对 |
| 插件 ABI | `com.fennectools.addon/2.0`、`com.fennectools.widget/2.0` | 旧 DLL 隔离不加载 |
| PC 数据 | `%LOCALAPPDATA%\FennecTools\Agent` | 首次启动复制旧 SimpleTouch 数据 |
| Android 数据 | 新 appId 独立目录 | 不做迁移，文档明示 |

版本号唯一来源是仓库根 `VERSION`；Android Gradle 与 PC CMake/RC/manifest/package.bat
都从它派生，禁止再写死版本。门禁：`python tools/check_version.py`。

## 4. 线程与状态

- PC：`CoreExecutor` 单写者拥有 Session/服务状态；RX/注入/剪贴板/任务栏/音频/麦克风各自
  投递消息；`FrameWriter` 分 Control/Realtime/Interactive/Bulk 四车道。
- Android：Compose State 只在主线程更新；协议/存储控制器在工作线程或会话读线程运行；
  `SessionPipeline` 统一注册帧路由与生命周期收尾。

## 5. 变更规则

1. 协议先行：先改 `docs/protocol.md` + 向量，再改双端实现。
2. 结构先行：新代码按上述依赖/目录/命名放置；新增跨模块耦合必须先过架构门禁。
3. 文档只写一处当前状态：版本与计数不复制到多处。
4. 删除前归档：历史资料先复制到本地 `_dev/archive/<日期>/` 再提交删除。