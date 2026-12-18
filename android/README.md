# SimpleTouch Android 客户端

> 版本 **0.48.0**（versionCode 53）｜ 协议 **v3.0** ｜ 技术栈 Kotlin / Jetpack Compose / Gradle
>
> 协议规范见 [`../docs/protocol.md`](../docs/protocol.md)；项目总览见 [`../README.md`](../README.md)。

## 模块

Gradle 共 18 个模块 + `build-logic` 组合构建（convention plugins）：

| 模块 | 类型 | 职责 |
|---|---|---|
| `:app` | application | 会话/前台服务/导航壳层/端口装配；`debug` 源集含 SAF 验收辅助 Activity |
| `:core:protocol` | JVM | 帧编解码、消息、常量（纯 Kotlin） |
| `:core:transport` | JVM | 链路抽象（`LinkConnection`/`LinkListener`/`LinkInputChannel`） |
| `:core:net` | Android | 局域网 TCP 客户端、认证、UDP 发现 |
| `:core:bluetooth` | Android | RFCOMM 服务端 |
| `:core:message` | JVM | 消息模型、文本分片、送达状态 |
| `:core:storage` | Android + Room | `messages.db`（Room/KSP，schema 入库） |
| `:core:attachments` | Android | 附件队列（聊天 + 文件夹下载共用） |
| `:core:sync` | JVM | 双向文件夹同步三路合并/计划 |
| `:core:designsystem` | Compose | MIUI 设计令牌、`MiTheme`、壳层组件与 `ic_mi_*` |
| `:feature:touchpad` | Compose | 触摸板手势表面（`TouchpadGestureArea`） |
| `:feature:keyboard` | Compose | 自研 IME 与文本注入 |
| `:feature:files` | Compose | 文件传输状态模型（UI 已并入消息/工作台） |
| `:feature:messages` | Compose | 消息中心 UI |
| `:feature:workspace` | Compose | 画布工作台：触摸板 + 组件编辑器/运行态 |
| `:feature:sync` | Compose | 文件夹同步页 |
| `:feature:audio` | Compose | 音频镜像/麦克风 UI |
| `:feature:clipboard` | Compose | 剪贴板 v3 双表 UI 与状态 |

模块依赖方向：`app → feature/* → core/*`；`core:protocol` 不依赖 Android。

## 构建与测试

```bash
cd android

# Debug APK（JDK 17）
./gradlew assembleDebug

# 全部 JVM 单测（debug + release；纯 JVM 模块只跑一次）
./gradlew test

# 真机/模拟器仪器测试（按需指定模块）
./gradlew connectedDebugAndroidTest
./gradlew :feature:workspace:connectedDebugAndroidTest
```

- 最近验证（2026-12-19）：`./gradlew test` **494 用例**（debug+release 共 860 次执行），0 失败；
  workspace 仪器测试 **160/160**。
- Release 构建要求 `android/keystore/keystore.properties` 存在，否则 Gradle 在任务图阶段直接失败
  （禁止 debug 签名冒充 release）。签名目录已忽略、不入库。
- Room schema 导出在 `core/storage/schemas/`，属于有意跟踪的生成物。
- 本地开发目录 `local.properties`、`keystore/`、`build/`、`.gradle/`、`.kotlin/` 均被忽略。

## 源集

所有模块使用默认 source set，无自定义 `sourceSets`/`srcDir`：

- `main`：生产代码与资源
- `test`：JVM 单测（`core:*`、部分 `feature:*`）
- `androidTest`：Compose/仪器测试（`app`、`core:net`、`core:storage`、`core:attachments`、
  `feature:sync`、`feature:touchpad`、`feature:messages`、`feature:workspace`、
  `feature:audio`、`feature:clipboard`）
- `debug`：仅 `app` 的 SAF 验收辅助 Activity 与 manifest

## 相关文档

- 协议：[`../docs/protocol.md`](../docs/protocol.md)
- 配对：[`../docs/pairing-guide.md`](../docs/pairing-guide.md)
- 文档索引：[`../docs/README.md`](../docs/README.md)
- 开发期计划/验收：本地 `_dev/docs/`（未跟踪，不随仓库分发）