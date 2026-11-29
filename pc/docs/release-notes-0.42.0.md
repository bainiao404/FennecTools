# 0.42.0 发布说明 —— 画布磁贴板（协议 v2.2）

> 日期：2026-11-30 ｜ Android 0.42.0 (versionCode 51) + PC Qt 0.42.0 ｜ 协议 v2.2 additive
> 验收：[../docs/tile-board-acceptance.md](../docs/tile-board-acceptance.md) ｜ 设计：[../docs/tile-board-plan.md](../docs/tile-board-plan.md)

## 亮点

- **PC 端磁贴编辑器**：导航新增「磁贴」页。多板库、自由画布 + 网格吸附（2–6 列）、
  1×1 / 2×1 / 1×2 / 2×2 磁贴、拖放到任意空格（占用/越界拒绝）、板重命名/复制/删除/设为默认；
  右侧属性面板编辑标题/尺寸/颜色/图标/动作；「保存并下发」原子写 `tiles.json`
  并立即向已连接手机推送。**无分组/组标题**（2026-11-30 设计修订）。
- **手机画布磁贴板组件**：新增 `TileBoard`（磁贴板），属性面板可绑定某块板或
  「跟随 PC 默认板」；按 PC 下发的绝对 row/col/span 渲染（空格保留、网格参考线），
  背景色/图标/自动黑或白文字；内部横/纵滚动；点按 300ms 去抖后回发 `boardId+tileId`。
  磁贴板尺寸上限放宽到全屏（最小 0.18×0.12，默认 0.62×0.45）。
- **动作**：启动应用/激活或最小化窗口、打开文件或文件夹、打开网址（仅 http/https）。
  目标、校验与执行全部在 PC；手机不接受/不发送路径或命令，只发稳定 id。
- **图标**：应用/文件/文件夹从 Windows Shell 提取（`TILE_ICON` 分帧、≤512KiB）；
  手机磁盘缓存 `tile_icons/` 跨会话复用，懒加载 + 5s REQ 去重；URL/内置图标暂以
  首字母色块占位。
- **兼容**：settings.json 仍为 **v4 不 bump**；旧 APK 静默丢弃 `tileboard` 组件，
  其余方案不受影响；旧 PC 无 `caps.tiles` 时组件灰显「PC 不支持磁贴板」。

## 协议 v2.2（additive，HELLO.ver 仍为 2）

| 消息 | 方向 | 说明 |
| ---- | ---- | ---- |
| `TILE_SYNC 0x79` | PC→手机 | 全量布局文档分片 `[rev][total][offset][flags][data≤4085]`，≤128KiB |
| `TILE_ACTION 0x7A` | 手机→PC | `[16B boardId][u16 tileId]` |
| `TILE_RESULT 0x7B` | PC→手机 | 0=OK / 1=NOT_FOUND / 2=DENIED / 3=FAILED / 4=BUSY |
| `TILE_ICON_REQ 0x7C` | 手机→PC | `[16B iconId]` 懒加载 |
| `TILE_ICON 0x7D` | PC→手机 | `[16B iconId][total][flags][data≤4075]`，FIN/ERROR |

caps 新增 bit18 `TILES=0x40000`。TILE_SYNC 布局文档升级为 **doc v2（自由画布，扁平磁贴）**：
`[ver=2][defaultBoardId][boardCount]` + board `[id,name,columns,tileCount]` + tile
`[id,row,col,spanW,spanH,color,iconId,label,live*]`；无分组层，row/col 为 PC 拖放吸附后
持久化的绝对坐标。共享向量 91 条（TILE_* 文档 v2）。0.43 预留 `TILE_STATE 0x7E` 与
caps bit19 `TILE_LIVE`。

## 安全

- 应用动作只接受 PC 配置内的 exe/AUMID；文件动作拒绝可执行/脚本扩展名（与文件夹
  上传拒绝表同源）；URL 仅 http/https；手机侧传入的 id 不在当前布局内返回 NOT_FOUND。
- 文档/名称/标题/标签/图标/分片总量均限长；Android 端逐 iconId 累积校验，失败集合
  本会话不再重试。

## 测试

- PC：**208 cases / 9428 assertions，0 失败**。
- Android JVM：**317 tests，0 失败**；androidTest：**242 tests，0 失败，2 skipped**。
- PC UIA：`uia_tile_probe.ps1` 12/12、`uia_m6_probe.ps1` 33/33。
- 真机 LAN E2E：TILE_SYNC rev8 / 2 板 / 6 磁贴；PC 拖放「计算器」到空格并保存后手机热更新，
  空格保留；拖到占用格被拒绝；冷启动重连恢复；记事本/资源管理器/GitHub 动作均 `result=0`；
  记事本真实图标命中缓存并渲染。
  详见 [../docs/tile-board-acceptance.md](../docs/tile-board-acceptance.md)。

## 已知限制

- 动态磁贴（时钟/系统指标/媒体/天气）为 **0.43.0** 内容；0.42 读取 `live*` 字段但按静态渲染。
- 无分组/组标题（自由画布修订）；磁贴位置由 PC 拖放决定，允许空格；同板不允许重叠。
- URL/内置图标当前为首字母色块，未抓取 favicon；应用/文件/文件夹图标依赖 Shell 提取，
  个别目标可能回退占位。
- 手机不持久化 PC 布局；断线显示未连接，重连全量同步。
- PC 编辑器画布为项目首次自绘拖拽；高 DPI 下已用 UIA 校验当前缩放的按钮可达性，
  更极端缩放仍未逐一回归。

## 升级

- Android：覆盖安装 0.42.0；已有方案/设置保留。
- PC：替换 `SimpleTouchAgent.exe` 与依赖 DLL；`tiles.json`/`tile-icons/` 位于
  `%LOCALAPPDATA%\SimpleTouch\Agent`，首次打开「磁贴」页自动创建空板。
  旧 0.41 手机连接仍可正常使用其余功能，但不会显示磁贴板。