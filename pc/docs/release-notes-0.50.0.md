# 0.50.0 发布说明 —— 剪贴板 v3 双表 + 负一屏组件包

> 日期：2026-12-19 ｜ PC Qt **0.50.0** ｜ Android **0.48.0** ｜ 协议 **v3.0**
>
> 本说明同时汇总 0.45–0.50 的能力；0.39–0.44 的逐版本记录见同目录历史发布说明。

## 亮点

### 剪贴板 v3（双表）

- PC 表 / 安卓表**独立**：两端各自持有完整历史，源设备权威；切换表只影响 UI 与粘贴目标，
  不再互相覆盖。
- 文本 + 图片双向同步；历史持久化（`table.json` + 内容文件），支持置顶、删除、复制到手机、
  存相册、手机点条目=PC 光标处快捷粘贴。
- 旧 v1/v2 剪贴板消息退役；协议 v3 新增 `CLIPBOARD_TABLE_*`（0x80–0x8E）与 caps
  bit20 `CLIPBOARD_TABLES`；`HELLO.ver=3`，与 v2 客户端不兼容（BYE 3）。

### 负一屏与自定义组件包

- 负一屏组件模块化：`WidgetDescriptor/WidgetProvider/WidgetRegistry` 统一内置 17 个组件。
- 声明式组件包：`widget.json` + `render(ctx)` JSON UI 树，QuickJS-ng 引擎（150ms 看门狗、
  16MB 堆 / 1MB 栈上限），host/HTTPS 白名单与本地文件沙箱。
- 包管理器：`widgets.json` 启用/信任/权限/授权目录，文件夹或 ZIP（miniz）导入、权限审批、
  删除/重载、组件库搜索。
- 原生组件包：`st_widget_api` v1（QPluginLoader、原生信任勾选、API 版本拒绝）。
- 0.50 负一屏剪贴板组件改版：PC/安卓双 tab 与计数、行自绘与省略、置顶强调、时间格式统一、
  可配置默认表/历史行数/图片行/时间显示。

### 消息中心与磁贴板

- 消息中心（0.46 UX）：会话列表、文本 + 任意文件、SQLite `messages.db`、图片缩略图、
  后台通知（正文不含消息内容）、送达/取消/重名处理、深链与断线重连。
- 磁贴板（0.47 静态体验）：PC 缩略图板库/深色 WYSIWYG 画布/调色板拖放/属性面板/撤销重做/
  草稿自动保存；Android 运行态板头、按压缩放、空态说明、真实编辑预览。
- favicon 公共服务 `st_favicon`：网页搜索/书签/URL 快捷方式图标；失败回退中性图形，
  不再使用标题首字占位。

### 画布与客户端

- Android 画布：剪贴板组件改内嵌列表、文件夹组件四模式、磁贴板组件、触摸板可移除/恢复、
  磁贴无图标时不再绘制标题首字。
- 双端 UI 与协议保持 v3.0 一致；版本号 Android 0.48.0（versionCode 53）。

## 协议 v3.0

- 帧格式与传输层不变（RFCOMM / TCP、四级 QoS）。
- 剪贴板家族重写：`CLIPBOARD_TABLE_SYNC/REQ/SNAPSHOT/META/...` 0x80–0x8E，caps bit20。
- 旧 `CLIPBOARD_SET 0x30` / `CLIPBOARD_IMAGE 0x3B` / `CLIPBOARD_PASTE 0x3C` 等 ID 永久保留、
  不再发送/解码；详细定义与历史标注见 [`../../docs/protocol.md`](../../docs/protocol.md)。

## 测试与打包

- PC：**340 cases / 10627 assertions，0 失败**（`build.bat release --test`，2026-12-19）。
- 分层门禁：`python tools/check_layers.py --strict` 零违规。
- 便携包：`package.bat` 生成 `out/SimpleTouchAgent-0.50.0-win64.zip`（15,850,924 bytes，
  SHA256 `054D123150A1B17F1FB544E223F2071B1EFE0AB74761BA5884E3B0849488560A`）+ `.sha256`
  （clean-PATH `--version`/`--addons-check`/`--smoke`）；发布包不含签名证书。

## 升级

- PC：替换程序目录；`%LOCALAPPDATA%\SimpleTouch\Agent` 下的设置、消息库、剪贴板表、磁贴与
  屏幕时间数据保留。
- Android：升级到 0.48.0；旧剪贴板历史按 v1 兼容路径读入一次，随后走 v3 双表。
- 协议 v3 与 v2 不兼容，两端需同时升级。

## 已知限制

- 未做 Authenticode 签名；QtBluetooth 重连句柄增长、8h/24h 长跑与 Win11 干净机未验。
- LAN 令牌 Base64 明文；无防火墙规则 UI；需手动放行 TCP 47821/UDP 47820。
- 日志仅 UI 内存，无诊断 ZIP；文件夹 IO 在 core 线程同步，视频仅缩略图。
- 磁贴 `live*` 字段随协议透传，当前画布按静态渲染；动态磁贴能力后续版本继续演进。