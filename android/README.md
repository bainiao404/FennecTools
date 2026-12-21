# FennecTools Android 客户端

> 版本 **0.51.0**（versionCode 5100）｜ applicationId `com.fennectools.app` ｜ 协议 **v4.0**
> ｜ Kotlin / Jetpack Compose / Gradle
>
> 协议规范见 [`../docs/protocol.md`](../docs/protocol.md)；架构规则见
> [`../docs/architecture.md`](../docs/architecture.md)。

## 模块（21 个 + build-logic）

| 模块 | 类型 | 职责 |
|---|---|---|
| `:app` | application | AppContainer/会话/前台服务/导航/连接与设置页面 |
| `:core:protocol` | JVM | 帧编解码、消息、常量（无 Android 依赖） |
| `:core:transport` | JVM | 链路抽象、KeyboardLinkPort |
| `:core:net` | Android | 局域网 TCP 客户端、认证、UDP 发现 |
| `:core:bluetooth` | Android | RFCOMM 服务端 |
| `:core:message` | JVM | 聊天模型/文本服务 |
| `:core:storage` | Android+Room | 消息/同步数据库 |
| `:core:attachments` | Android | 附件传输引擎 |
| `:core:sync` | Android | 同步计划器 + SAF/Room 编排 |
| `:core:workspace` | Android | 画布模型/端口/serde/几何/资源 + Folder/Tile 控制器/图标缓存 |
| `:core:clipboard` | Android | 剪贴板采集/双表同步/持久化/粘贴帧/缩略图 |
| `:core:chat` | Android | ChatController + FileTransferController |
| `:core:audio` | Android | 音频/麦克风控制器 + 纯数学 |
| `:core:designsystem` | Compose | MIUI 设计令牌、MiTheme、壳层组件与 `ic_mi_*` |
| `:feature:touchpad` | Compose | 触摸板手势表面 |
| `:feature:keyboard` | Compose | 自研 IME 与文本注入 UI |
| `:feature:messages` | Compose | 消息中心 UI |
| `:feature:sync` | Compose | 文件夹同步页 UI |
| `:feature:workspace` | Compose | 画布/组件编辑器与运行态 UI |
| `:feature:audio` | Compose | 音频镜像/麦克风 UI |
| `:feature:clipboard` | Compose | 剪贴板 v3 双表 UI |

依赖方向：`app → feature → core`；feature 之间禁止生产依赖；`core:protocol/transport/message`
保持无 Android 依赖。门禁：`python -I tools/check_architecture.py`。

## 构建与测试

```bash
cd android

./gradlew assembleDebug          # JDK 17
./gradlew test                   # JVM 单测（debug+release）
./gradlew connectedDebugAndroidTest
./gradlew test lint detekt assembleDebug   # 完整门禁
```

- 最近验证：2026-12-22，`test lint detekt assembleDebug assembleDebugAndroidTest` 0 失败；
  真机 `connectedDebugAndroidTest` 全绿。
- Release 需要 `android/keystore/keystore.properties`，缺失即失败（禁止 debug 签名冒充 release）。
- Room schema 导出在 `core/storage/schemas/`；detekt baseline 在 `config/detekt/baseline.xml`。
- 版本号来自仓库根 `VERSION`；APK 输出 `app/build/outputs/apk/*/FennecTools-<ver>.apk`。

## 源集

- `main`：生产代码与资源。
- `test`：纯 JVM 单测（模型/协议/计划器/策略）。
- `androidTest`：Compose/仪器测试，按所属模块放置（core 的控制器测试在 core 模块）。
- `debug`：仅 `:app` 的 SAF 验收辅助 Acceptance Activity 与 manifest。

## 相关文档

- [协议](../docs/protocol.md)｜[配对](../docs/pairing-guide.md)｜[架构](../docs/architecture.md)
- [文档索引](../docs/README.md)