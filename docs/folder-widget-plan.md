# 0.36.0 画布「文件夹」组件（PC 共享文件夹映射）设计方案

> 状态：已实施（2026-11-26）｜ 协议：v1.11 additive（FOLDER_* 0x46–0x4E，caps bit14）｜ 验收：[docs/folder-acceptance.md](folder-acceptance.md)

## 1. 目标

手机画布新增一个组件，映射 PC 端配置的多个自定义文件夹：手机只读浏览、在 PC 上打开/定位、
下载到手机、预览图片/文本。目录**只在 PC 端配置并按 settings.json 保存**；手机不提供
目录增删改入口，也不持久化 PC 绝对路径（只持 rootId + 相对路径）。

## 2. 产品决策（用户确认）

1. **四种呈现方式同时实现**，属性面板自选：
   - `dock`：全部文件夹磁贴（横向滚动）；点按=打开浏览弹层，长按=PC 资源管理器打开
   - `card`：单文件夹卡片（`folderId` 绑定，null=跟随第一个）；点按=浏览，长按=PC 打开
   - `inline`：组件内嵌列表（表头菜单：返回上级/切换文件夹/刷新；文件点按按 `tapAction`，长按菜单）
   - `shortcut`：仅文件夹磁贴；点按=PC 资源管理器打开（不浏览）
2. 文件动作全支持：PC 默认应用打开 / 下载到手机 / 资源管理器定位 / 手机预览图片与文本。
3. PC 配置入口：**「文件」页「共享文件夹」卡片**（添加/重命名/移除/打开/刷新，最多 8 个）。
4. 图片/视频显示真实缩略图（拉取模式 + 双端缓存）；其他类型用扩展名徽标。

## 3. 协议 v1.11

| type | 名称 | 方向 | 说明 |
| --- | --- | --- | --- |
| 0x46 | FOLDER_SYNC | PC→手机 | 根快照（全量替换；空列表也发） |
| 0x47 | FOLDER_LIST_REQ | 手机→PC | rootId + 相对路径 + startIndex 分页 |
| 0x48 | FOLDER_LIST | PC→手机 | 目录条目（按字节装填分帧） |
| 0x49 | FOLDER_ACTION | 手机→PC | OPEN/REVEAL/DOWNLOAD/OPEN_FOLDER |
| 0x4A | FOLDER_RESULT | PC→手机 | 动作结果（下载后续走 FILE_*） |
| 0x4B/0x4C | FOLDER_THUMB_REQ/THUMB | 拉取 | 128px PNG 分帧，thumbId=MD5(路径\|size\|mtime) |
| 0x4D/0x4E | FOLDER_PREVIEW_REQ/PREVIEW | 拉取 | 图片 1280px JPEG / 文本 ≤128KB UTF-8 |

- caps：bit14 = 0x4000 FOLDER，**静态位**（目录枚举/ShellExecute/Shell 缩略图无外部依赖）。
- rootId = MD5(规范化小写完整路径) 前 16B；手机以 32 位小写 hex 为键。
- 列表排序：目录优先→名称 OrdinalIgnoreCase→Ordinal；隐藏/系统/reparse 跳过；最多 5000 项。
- 门控：旧 PC 无 bit14 → 组件灰显「PC 不支持」；旧手机忽略 caps 未知位/未知 type。

## 4. 安全（PC 端强校验）

- 只读；root 仅来自 PC 配置；rootId 必须 ∈ 当前配置。
- `FolderPathPolicy`：拒绝绝对路径/盘符/ADS `:`/`..`/空段/超长；`GetFullPath` 前缀校验
  （分隔符边界、忽略大小写）；root 内逐段拒绝 reparse point（junction/symlink 防逃逸）。
- OPEN 默认拒绝可执行/脚本扩展名（.exe/.msi/.bat/.cmd/.ps1/.vbs/.js/.lnk/.reg/.jar 等）；
  PC 文件页可显式开启「允许手机打开可执行文件」（默认关），否则回 DENIED。
- 下载/预览走同一路径校验；预览内容有类型上限与 `total` 硬校验。

## 5. 落地代码

**PC**
- `Core/Config/AgentSettings.cs`（`sharedFolders` + `folderAllowOpenExecutable`，手工键集同步）
- `Core/Folders/FolderIdentity.cs` / `FolderPathPolicy.cs` / `FolderText.cs` / `FolderConfigSanitizer.cs`
- `Platform.Windows/Folders/WindowsFolderService.cs`（同步/列表/动作/缩略图 worker/预览 worker）
- `Platform.Windows/Imaging/ShellImageExtractor.cs` + `GdiPng.EncodeJpegFromPargb`
- `Host/AgentHost.cs`（caps / 会话级服务 / 消息分发 / `SetSharedFolders` 热推送）
- `Ui/ViewModels/MainViewModel.cs` + `Views/FilesView.xaml`（共享文件夹卡片）
- `Tests/FolderTests.cs`（路径/列表/预览/配置/identity/服务快照热推送）

**Android**
- `core/protocol`：FOLDER 常量/消息/编解码 + `Capabilities.folder`
- `app/FolderController.kt`（根/列表分页/动作/预览分帧解码/reqId 超时）+ `FolderThumbStore.kt`
- `SessionController`（帧路由/缩略图分帧/断线清理/HELLO caps）+ `SimpleTouchApp`（仓库与 Toast）
- `feature/workspace`：`CanvasWidget.Folder` + `FolderConfig` + `WorkspaceJson`（type=folder，v4 不 bump）
  + `FolderWidget`（四模式）+ `FolderBrowserSheet`（含预览 pane）+ `FolderPreviewPanel`
  + `WidgetFactory`/`WorkspaceGeometry`/`SchemeOps`/`WidgetCapabilities`/`AddWidgetPicker`/
  `WidgetPropertySheet` 适配

## 6. 交互细节

- 浏览弹层：root chips / 面包屑返回 / 刷新 / 分页加载 / 空态/错误/截断提示 /
  长按动作菜单 / 下载进度横幅（来自 FILE_* RECEIVE 状态，可取消）。
- 大文件下载（≥20MB）确认（按 BT 实测 ~95KB/s 估算时长）。
- 内嵌列表表头**单一命中区**：点标题打开菜单（返回上级 / 切换文件夹 / 刷新）——
  E2E 实测边缘分体按钮在画布叠放/触摸目标扩张环境下收不到点按，故收敛为一个命中区。
- 属性面板：模式 4 chips、card/inline 文件夹选择（跟随第一个/各 root）、文件点按动作 3 chips。

## 7. 已知限制

- 目录最多 8 个、单目录 5000 项、单条目名称 ≤255B（超长名跳过）。
- 视频只出缩略图，不做流播放；文本预览 ≤128KB、图片预览 1280px JPEG。
- 分页非事务快照（翻页期间文件变动可能位移）。
- PC 配置目录仍是 exe 同级 `config/settings.json`（既有非原子写/只读安装目录限制）。
- OPEN 受 Windows UIPI/前台限制；可执行文件默认禁止打开。