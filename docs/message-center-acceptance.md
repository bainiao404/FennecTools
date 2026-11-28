# 0.40.0 消息中心验收报告

> 日期：2026-11-28 ｜ 版本：Android **0.40.0 (versionCode 49)** + PC Qt **0.40.0** ｜ 协议 **v2.0**
> 方案：[message-channel-plan.md](message-channel-plan.md) v0.3 ｜ 测试机：Xiaomi Pad 5 Pro（M2105K81AC，API 30，横屏）
> PC：Windows 10 19044 x64，Qt 6.8.3 / MSVC 2022；链路：LAN TCP（PC 192.168.98.155:47821）

## 1. 结论

P0–P5 全部完成。文本与附件双端互通、送达 ACK、自动接收与 SHA-256 校验、图片缩略图、
后台通知/未读、SQLite/Room 持久化、LAN 令牌自动重连、文件夹下载迁移均通过真机 E2E。
协议 v2.0 与 `MSG_*` 已替换旧 `FILE_*`，**0.40.0 双端 lockstep**；旧版对端会被 HELLO 拒绝。

## 2. 自动化结果

| 套件 | 结果 |
| ---- | ---- |
| PC `st_tests` | **170 cases / 9097 assertions**，0 失败（含附件队列回环、SQLite、ChatController、缩略图） |
| Android JVM | 全绿；新增 `:core:message` 10（文本分片/UTF-8/送达/去重） |
| Android androidTest | **222 通过 / 1 skipped / 0 失败**：app 51（含 ChatController 7）、core:storage 4、workspace 144、clipboard 14、audio 5、touchpad 3、core:net 1；最终构建后 app 套件 51/51 复跑通过 |
| PC UIA | `uia_m6_probe.ps1` 六个功能页（连接/设置/消息/共享/剪贴板/日志）0 失败；`uia_gate_probe.ps1` 0 失败；浅/深主题截图正常 |
| 构建 | PC Release + 便携 ZIP；Android `assembleDebug`；windeployqt 含 `sqldrivers/qsqlite.dll` |

## 3. 真机 E2E

### 3.1 连接与身份

1. 手机「发现附近 PC」识别 `DESKTOP-BOA23BV@192.168.98.155:47821`，配对码 `SZVPLD7Y` 配对成功，
   PC 颁发 256-bit 设备令牌。
2. 断线/重装 App/PC 重启后，手机用令牌自动重连：PC 日志 `authenticated device ... (token)`、
   `HELLO ver=2 caps=0x1ffff` / 手机 `caps=0x1fc20`。
3. 会话键：PC `lan:<deviceId>`，手机 `lan:<PC 名 (地址)>`；双方各自本地唯一。

### 3.2 文本

| 方向 | 内容 | 结果 |
| ---- | ---- | ---- |
| 手机 → PC | `Hello-from-Pad-P5-E2E-1` | PC SQLite 落库 `direction=In`，手机显示「已送达」 |
| PC → 手机 | `Reply-from-PC-P5-E2E-1` | 手机气泡「已接收」，PC DB `delivery=Delivered` |

送达 ACK 走 `MSG_DELIVERED`；未实现已读回执（按方案 D5）。

### 3.3 附件

| 方向 | 文件 / 字节 | SHA-256 | 结果 |
| ---- | ---- | ---- | ---- |
| 手机 → PC | `ST-E2E-photo.png` / 90,010 | `937632e5…f7e8ef` | PC 自动接收至 `Downloads/SimpleTouch/`，DB SHA 一致；生成 256px 缩略图 |
| PC → 手机 | `pc-e2e-photo.png` / 90,010 | `937632e5…f7e8ef` | 手机自动接收至 MediaStore Downloads，缩略图显示，回 `MSG_DELIVERED` |

- 附件单传输、队列上限 8、可取消；结果码 0 成功/1 哈希/2 IO/3 取消/4 尺寸。
- 手机端「聊天 / 文件」双 tab 均可见；文件 tab 展示附件历史。
- 收到图片使用内容 URI 打开（API 28 回退 FileProvider）。

### 3.4 通知与未读

1. 聊天页打开时按 Home 退后台，PC 发送文本。
2. 通知：channel `chat_messages`，标题 `SimpleTouch · SimpleTouch.PC`，正文固定
   **“收到一条新消息”**（不含消息内容），`contentIntent` 打开 App。
3. 后台期间 Room `unread_count=1`；回到 App（聊天页仍打开）后 ON_RESUME 自动 `markSeen`，
   `unread_count=0`，并取消该会话通知。
4. 会话列表按未读优先 + 最新时间排序；未读角标显示正常。

### 3.5 持久化与恢复

- Android：强制停止 / 覆盖安装（`adb install -r`）后历史仍在（Room `messages.db`），消息未重复、未丢失。
  卸载会清空应用私有数据（消息、配对令牌、设备身份），属于平台语义；本次 androidTest
  全量跑完后确实观察到新 deviceId 与空会话，需重新配对。
- PC：`messages.db` 独立 DB 线程；重启后会话/消息/附件路径/缩略图缓存可读。
- 附件事件滞后/对端切换时 `updateAttachment` 对已删除父消息安全跳过。

### 3.6 文件夹下载迁移

1. PC「共享」页配置共享根 `D:/Project/SimpleTouch/pc/out/share`（rootId
   `1d34af54628d1482c7878b20fc29cc22`），`FOLDER_SYNC roots=1`。
2. 手机画布 folder 组件（inline 模式，`tap=download`）列出 `e2e-folder.txt`。
3. 点按下载：PC 日志 `action=3` → 附件引擎 OFFER（purpose=FolderDownload）→ 手机接收；
   文件 32 B，SHA `5df8a6b5…10ce263` 与源一致。
4. Android `messages` 表数量不变（文件夹下载不写入会话），符合「聊天附件与共享下载分域」。

## 4. 本轮发现并修复的缺陷

| # | 症状 | 根因 | 修复 |
| - | ---- | ---- | ---- |
| 1 | PC 发送附件报「无法保存消息」，无任何传输 | 外发附件 SHA 为空，Qt 绑定 null `QByteArray` 为 SQL NULL，`sha256 BLOB NOT NULL` 使事务回滚 | 列改可空；SQL 错误写 `qWarning`；新增外发空 SHA 回归用例 |
| 2 | `updateAttachment` 对已不存在的父消息产生 FK 报错 | upsert 未先校验父消息 | 先 `hasMessage` 再写 |
| 3 | 聊天页打开/回到前台后未读仍为 1，通知不消失 | 仅在点选会话时标已读；无 ON_RESUME 处理 | 前台且会话打开时按未读快照补 `markSeen`，取消通知 |
| 4 | LAN 下共享文件夹「目录读取失败」 | Compose 主线程直接写 LAN Socket → `NetworkOnMainThreadException` | 文件夹请求改单线程发送器（保序），8s 超时兜底 |
| 5 | 顶部状态显示「监听中…等待 PC 连接」但 LAN 已连接 | RFCOMM 监听启动状态覆盖了已有 LAN 会话状态 | 仅在无活动链路时设置监听文案 |
| 6 | 文档/构建版本仍为 0.38/0.39、v1.12 | 未同步 bump | Android 49/0.40.0；PC 0.40.0；协议文案 v2.0/53 类 |

## 5. 已知限制

- **必须双端同升**：HELLO.ver=2，0.38/0.39 旧端会握手失败；回滚需两端一起回滚。
- **首连蓝牙**：Windows SDP 缓存无自定义 RFCOMM 记录时 PC 主动连接报
  `Service cannot be found`；需由手机发起配对，或使用 LAN。配对成功后重连正常。
- 通知正文不含消息内容，点击只打开 App（未直达对应会话）。
- 单会话 UI 载入最近 200 条（SQLite 保留全部历史）；反向加载更早消息尚未实现。
- 会话清空/导出未实现（方案 P1 列为后续）。
- 仅送达回执，无已读回执；无断点续传；附件单传输 + FIFO 8。
- 明文 LAN（无 TLS）；令牌以 Base64 保存在 PC `settings.json`（延续 0.37 决策）。
- PC GA 阻断项（签名、8h/24h、Win11、QtBluetooth 句柄）不变，见
  [pc/docs/m7-report.md](../pc/docs/m7-report.md)。

## 6. 复现

```bash
# PC
cd pc && build.bat release --test
out/build/release/bin/st_agent_ui.exe --autostart --config-dir out/ui-seed

# Android
cd android && JAVA_HOME="C:\Program Files\Android\Android Studio\jbr" ./gradlew testDebugUnitTest connectedDebugAndroidTest
```

配对：PC「设置 → 局域网直连」读取配对码；手机「连接 → 发现附近 PC → 配对」。

## 7. 发布物

| 产物 | 大小 | SHA-256 |
| ---- | ---- | ---- |
| `pc/out/SimpleTouchAgent-0.40.0-win64.zip` | 13,947,502 B | `547264BA1953613B81C2F95A0FFA1B0C4299FC3477DC84E61854ABCB90CBDC17` |
| `android/app/build/outputs/apk/release/app-release.apk` | 3,326,974 B | `903B16004245FB767D414F069ADF56CA177BA7870A80AFCA15C08C71A548796E` |

- PC ZIP 已包含 `sqldrivers/qsqlite.dll`，并裁掉其它 SQL 驱动；clean-PATH `--version`
  输出 `SimpleTouch Agent 0.40.0 (Qt 6.8.3, protocol v2.0)`。
- Android release 经 R8 混淆/资源收缩后构建成功，`versionCode=49` / `versionName=0.40.0`，
  签名证书 `CN=SimpleTouch, OU=Dev, O=bainiao404, C=CN`（本地 keystore）。