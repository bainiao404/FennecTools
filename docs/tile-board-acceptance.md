# 0.42.0 画布磁贴板验收报告

> 日期：2026-11-30 ｜ Android **0.42.0**（versionCode 51）+ PC Qt **0.42.0** ｜ 协议 **v2.2 additive**
> 范围：0.42.0 静态底座（PC 编辑多板/自由画布网格吸附/磁贴，手机画布绑定/展示/点按）；
> 动态磁贴（时钟/指标/媒体/天气）属 0.43.0。**无分组**（用户 2026-11-30 修订）。
> 设计基线：[tile-board-plan.md](tile-board-plan.md)

## 1. 结论

0.42.0 静态磁贴板**通过验收**：PC「磁贴」页可创建多板、在自由画布上拖放磁贴并网格吸附，
配置尺寸/颜色/图标/动作并保存下发；手机画布磁贴板组件可绑定指定板或跟随默认板，按 PC 下发的
绝对 row/col/span 精确渲染（含空格），点按只回发 `boardId+tileId`，PC 执行应用/文件/URL 动作
并回执；断线/重连/冷启动/热更新均正常。

已知限制（不阻断 0.42.0）：

- 无分组/组标题（0.42.0 修订）；磁贴位置由 PC 拖放决定，允许空格；同板不允许重叠。
- 内置图标（URL/`builtin:*`）目前渲染为**首字母色块**，未抓取 favicon；应用/文件/文件夹图标走
  Windows Shell 提取（正常时显示真实图标）。
- 动态磁贴字段随文档透传但 0.42 按静态回落；实际动态渲染在 0.43.0。

## 2. 自动化测试

| 套件 | 结果 | 说明 |
| ---- | ---- | ---- |
| PC `st_tests` | **208 cases / 9428 assertions，0 失败** | 含 `tile_codec_test` / `tile_layout_test`（自由坐标/空隙保留/重叠修复/拖放落位）/ `tile_session_test`；共享向量 91 条（TILE_* 文档 v2） |
| Android JVM | **317 tests，0 失败** | 协议 `TileCodecTest`（doc v2/分片/图标/动作/回执/边界）+ workspace `TileBoardModelTest`（绑定归一化/per-type 尺寸/落位/去重/caps） |
| Android androidTest | **242 tests，0 失败，2 skipped** | 新增 `TileBoardControllerTest`（分片重组/新 revision/畸形文档/断线/结果码）、`TileIconStoreTest`（落盘/缓存/REQ 去重/ERROR/直拷刷新）、WorkspaceScreen 磁贴自由坐标/默认板/不存在/未连接/caps/桌面 serde |
| PC UIA | **tile 12/12 + m6 33/33，0 失败** | `uia_tile_probe.ps1`：板列表 2 行、画布 5 磁贴、加磁贴/保存按钮、旧分组按钮/组标题不存在、选中磁贴后标题可读；`uia_m6_probe.ps1` 在 8 页导航下全绿 |

## 3. 真机 E2E（Windows 10 + Xiaomi Pad 5 Pro，LAN 直连）

环境：PC `st_agent_ui 0.42.0 --config-dir out/ui-seed --autostart`（LAN 47824，配对码
`SZVPLD7Y`）；Android release 0.42.0（versionCode 51）。

- **同步**：HELLO 后 PC 发 `TILE_SYNC rev=8 bytes=321 chunks=1`；手机渲染 2 块板/6 磁贴。
- **自由画布拖放**：PC 编辑器把「计算器」从 (r1,c1) 拖到空格 (r2,c0)，网格吸附高亮后释放；
  `保存并下发` → `tiles.json revision=8`，手机立即重排并保留 r1c1/r2c1 空格，无需重连。
- **占用格拒绝**：把 GitHub 拖到「资源管理器」占据的 (r0,c2)，释放后磁贴不动（状态栏提示），
  `tiles.json` 未变化。
- **冷启动/重连**：覆盖安装 release + 恢复 settings 后冷启动，LAN 令牌自动重连，磁贴板再次
  全量同步并渲染；断线期间手机显示「未连接」，重连后恢复。
- **动作**（PC 日志 `TILE_ACTION ... result=0`）：
  - 记事本：启动/激活（应用磁贴）；
  - 资源管理器：打开 `C:\Windows`（文件夹磁贴）；
  - GitHub：打开 `https://github.com`（URL 磁贴）。
- **图标**：记事本真实 Shell 图标（`08ba7a56…`，20 190 B）命中磁盘缓存后显示；
  GitHub（URL）为首字母色块占位。
- **画布留白/滚动**：手机按绝对 row/col 渲染并显示网格参考线；「设置」在 r3c2，落在磁贴板
  可视区外时通过内部纵向滚动可见；横向超宽自动横向滚动。
- **持久化**：手机 settings.json（v4，不 bump）保留 `type:"tileboard", id:1,
  rect{0.2,0.08,0.62,0.45}, config:{}`；PC `tiles.json` version=2 + revision 记录每个磁贴
  `row/col`，未知键保留，旧 `groups` 键保存时清除。

## 4. 验收中发现的问题（均已定位/处理）

1. **手写 seed `tiles.json` 反斜杠转义错误**（E2E 数据，非产品 bug，复现两次）：
   `"C:\\Windows\\System32\notepad.exe"` 中 `\n` 被 JSON 解析成换行，动作查找失败
   （`result=1`）且图标提取失败（iconId 变成 newline 源对应的 `c535b676`）。改用 PC 编辑器
   保存（QJsonDocument 正确转义），或在生成脚本里用 `chr(92)` 拼接路径而非依赖字符串字面量，
   之后动作 `result=0`、图标正常（`08ba7a56`）。教训：E2E 直接注入 JSON 必须检查解析后
   是否含控制字符，不要手拼路径。
2. **root 直拷 settings.json 未 chown**（E2E  harness，非产品 bug）：文件属主为 root/其他 uid 时
   App 读取失败并静默回退出厂方案，表现为画布空白。`chown` 为应用 uid（本例 10769:10769）后
   冷启动恢复正常。后续注入统一 `su -c 'chown $(stat -c %u dir):$(stat -c %g dir) file'`。
3. **Android 测试断言修正**（测试代码）：板名不在画布渲染（组标题才渲染）、磁贴板运行态外层
   不挂点击（灰显由内容区提示表达）、畸形分片日志文案为「分片起点异常」；修正后全绿。

产品代码未发现阻断缺陷。PC 端临时诊断日志保留在 `[tile] app target missing` 分支，便于后续
排查目标失效；成功动作仅记录 kind。

## 5. 复现命令

```bat
cd pc
build.bat release --test
out\build\release\bin\st_agent_ui.exe --config-dir out\ui-seed --autostart

cd ..\android
gradlew.bat testDebugUnitTest
gradlew.bat connectedDebugAndroidTest
gradlew.bat :app:assembleRelease
adb install -r app\build\outputs\apk\release\app-release.apk
```

PC UIA：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File pc/st_ui/tools/uia_tile_probe.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File pc/st_ui/tools/uia_m6_probe.ps1
```

## 6. 交付物

- 协议 v2.2：`TILE_SYNC 0x79` / `TILE_ACTION 0x7A` / `TILE_RESULT 0x7B` / `TILE_ICON_REQ 0x7C` /
  `TILE_ICON 0x7D`，caps bit18 `TILES`；**TILE_SYNC 文档 v2**（扁平自由画布，无分组）与
  向量见 [protocol.md](protocol.md) / [test-vectors.json](protocol/test-vectors.json)。
- Android：`core/protocol/TileDocument.kt`、`app/TileBoardController.kt`、`app/TileIconStore.kt`、
  `feature/workspace/TileBoardWidget.kt`（绝对坐标+网格参考线）及模型/serde/几何/属性面板/picker。
- PC：`st_protocol/tile_document`、`st_domain/tiles`（version=2 row/col 持久化 + 网格校验）、
  `st_platform/tile_icons|tile_actions|tile_apps`、`st_ui/tile_editor_page`（QDrag 吸附）、
  UIA `uia_tile_probe.ps1`。
- 动态磁贴（0.43.0）：`TILE_STATE 0x7E` + caps bit19 `TILE_LIVE` 已预留，尚未实现。