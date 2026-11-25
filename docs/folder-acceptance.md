# 0.36.0 画布「文件夹」组件验收

> 日期：2026-11-26 ｜ 设备：Xiaomi Pad 5 Pro（M2105K81AC，Android 11/API 30）+ Win10 21H2 19044 ｜
> 协议 v1.11（FOLDER_* 0x46–0x4E，caps bit14）｜ 设计：[docs/folder-widget-plan.md](folder-widget-plan.md)

## 1. 自动化结果

| 套件 | 结果 |
| ---- | ---- |
| PC 单测（xUnit） | **274/274** 全绿（+29：FolderTests 路径/列表/预览/配置/identity + 服务快照热推送） |
| 协议共享向量 | **75 条**（+13 FOLDER），双端解码→同 seq 重编码逐字节一致 |
| 安卓 JVM（debug+release） | 全绿；workspace 新增 FolderModel 6 + FolderFormat 6 |
| 安卓 androidTest | **210/210**：workspace **144**（+22 文件夹用例）+ app **44**（+4 FolderThumbStore）+ clipboard 14 + touchpad 3 + audio 5 |
| PC 构建 | `dotnet build SimpleTouch.slnx` 0 警告 0 错误 |
| APK 构建 | `assembleDebug` 成功；`versionName 0.36.0 / versionCode 46` |

## 2. E2E（真机 + Win10）

测试配置：PC 共享文件夹 2 个（`docs`「文档」、`.e2e_folders`「E2E素材」，后者含
`hello.txt`/`photo.png`/`big.bin`(1MB)/`large.bin`(21MB)/`sub/中文.txt`）。
手机端测试方案「文件夹E2E」：dock/card/shortcut 顶部各一，inline 左侧 0.4×0.4。

| 项 | 结果 |
| --- | --- |
| 连接/FOLDER_SYNC | 握手 caps=0x7C20（含 bit14）；`FOLDER_SYNC count=2` |
| dock 渲染/点按 | 磁贴「文档 22 项 / E2E素材 4 项」；点按打开浏览弹层（root chips+面包屑+列表） |
| card 渲染/点按 | 「文档 · PC 文件夹 · 22 项」；点按打开弹层（起点=绑定文档） |
| shortcut 点按 | `FOLDER_ACTION action=4 result=0`；PC 资源管理器打开；TASKBAR_SYNC 19→21 |
| inline 浏览 | 进入 `sub`（`FOLDER_LIST path="sub"`）；表头菜单「← 返回上级」回根；「↻ 刷新」重新列表 |
| 文本预览 | `FOLDER_PREVIEW req=3 kind=2 bytes=32`；手机显示「子目录中文文本预览 OK」逐字一致 |
| 图片预览 | `FOLDER_PREVIEW req=8 kind=1 bytes=57976`；手机图片预览面板（1280px JPEG） |
| 缩略图 | `FOLDER_THUMB thumb=d734052d… bytes=6236`；手机 `files/folder_thumbs/d734….png` 6236B；重启后磁盘缓存命中（无新 REQ） |
| 下载 | 长按 big.bin → 下载：`FOLDER_ACTION action=3 result=0` → `FILE_OFFER` → 完成；手机 `Download/big (1).bin` 1048576B，**SHA-256 = fbbab289…2fab7c83 与源文件一致** |
| 大文件确认 | large.bin 21.0MB → 确认弹层「蓝牙传输预计约 3 分钟」；取消不传输 |
| PC 打开 | 长按 hello.txt →「在 PC 上打开」：`FOLDER_ACTION action=1 result=0`；PC 记事本窗口 `hello.txt - 记事本` 出现（TASKBAR_SYNC 19→20） |
| 弹层导航 | 点按 `protocol` 目录进入（`FOLDER_LIST path="protocol"`），弹层「←」返回根；root chip 切到 E2E素材 |
| 配置持久化 | PC settings.json 写入 2 个 `sharedFolders`（id/name/path），Agent/UI 重启后卡片与 FOLDER_SYNC 保持 |
| 配置热变更（单元） | `WindowsFolderService` 快照测试：OnSessionStarted 推 1 root；`NotifyRootsChanged` 后推 2 roots（AgentHost.SetSharedFolders 接线） |

## 3. E2E 抓出并修复的问题

### #71 画布内嵌组件边缘分体按钮收不到点按

- 现象：inline 模式表头左侧「←」/右侧「↻」在真机（`adb input tap`）与 Compose 测试
  （`performClick`/`performTouchInput`）均不触发；中间标题点按正常。x=100/1025（widget
  左右边缘附近）不进 `Row.pointerInput`，中心 x≈500 正常；日志证明边缘 down 未到达行级手势。
- 影响：子目录无法返回、无法刷新（点标题的 root 下拉可用）。
- 处理：表头收敛为**单一命中区**——整行标题点击打开菜单（返回上级 / 切换文件夹 / 刷新），
  移除左右分体按钮；真机验证进入 sub → 标题菜单 → 返回上级成功。
- 结论：画布叠放 + 最少触摸目标扩张 + 边缘小控件组合在真机/测试环境均不稳；
  画布内交互优先「整块命中 + 菜单分支」，并保留 semantics OnClick 供测试/无障碍
  （本实现为行/标题级 semantics）。

## 4. 遗留人工项

- PC WPF「添加文件夹…」原生 FolderBrowserDialog 的自动选择路径（本次用配置文件与 UIA
  验证卡片渲染/行/按钮可见；UIA 自动重命名因 DataGrid 选中绑定未生效未闭环）。
- 真实手指手感：dock 磁贴横向滚动、inline 小行滚动/长按菜单、预览面板缩放观感。
- 管理员窗口 OPEN/REVEAL 的 UIPI 限制（既有）。
- 超长中文文件名（>255B UTF-8）跳过提示；网络共享盘慢枚举观感。

## 5. 清理

E2E 使用的 `.e2e_folders`、`large.bin`、手机 `Download/big (1).bin` 已清理；PC/手机
settings 已恢复原用户数据（手机从备份 tar 恢复：settings.json + clipboard-history.json + clipboard/）。