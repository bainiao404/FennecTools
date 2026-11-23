# 0.30.0 验收报告：剪贴板同步（PC → 手机，文本 + 图片）

> 日期：2026-11-24 ｜ 环境：Win10 21H2 (19044) + Ryzen 7 5700G / Xiaomi Pad 5 Pro (API 30, 2560×1600)
> 结论：**双端落地，协议 v1.8 additive；PC 186/186 + 安卓 JVM 278 + 真机 androidTest 全绿；E2E 八项闭环**

## 1. 改动概览

| 项 | 0.29.0 | 0.30.0 |
| --- | --- | --- |
| 协议 | v1.7 | **v1.8**：CLIPBOARD_IMAGE(0x3B)/ACK(0x3C) + caps bit11；**文本路径 0x30 零变更** |
| PC 监听 | `GetClipboardSequenceNumber` 1s 轮询 | **WM_CLIPBOARDUPDATE 事件驱动（message-only 窗口）**，失败降级 250ms 轮询 |
| PC 内容 | 仅 CF_UNICODETEXT | 文本优先 → 注册格式 PNG → CF_DIB→PNG 转换 |
| 推送 | 每次变更各起 `Task.Run`（可交错） | **单队列单消费者串行**（文本+图片同源发出）+ latest-wins |
| 连接行为 | 无 | **补推当前剪贴板**（可关） |
| PC UI | 五页 | **六页**（新增「剪贴板」：状态/开关/立即推送/推送记录） |
| 手机 UI | 仅「文本」页只读展示 | **新「剪贴板」抽屉页**：历史 50 条（文本+图片缩略图）、点按复制/存相册、长按删、清空 |
| 手机持久化 | 无 | `clipboard-history.json` + `filesDir/clipboard/*.png`（重启保留，超限裁剪） |
| 版本 | versionCode 40 | **41 / 0.30.0** |

设计决策（经用户审核批准）：手机端**不自动写系统剪贴板**（避免覆盖用户自己的剪贴板内容），改为
历史列表 + 点按复制；图片点按 = **存相册**（不尝试 content:// URI 置入剪贴板——Android 不保证向
粘贴方授予 URI 权限）。

## 2. 协议增量（详见 docs/protocol.md §4）

```text
CLIPBOARD_IMAGE  0x3B  PC→手机  [id:u32][total:u32][flags:u8][data ≤4087B]
CLIPBOARD_IMAGE_ACK 0x3C 手机→PC [id:u32][result:u8]
```

- `total` = PNG 完整字节数（1..4 MiB，越界即协议错误）；每帧重复携带（进度 + 分配前硬校验）
- flags bit0 = FIN（同 TEXT 风格）；同一 id 分帧不交错；**新 id 到达丢弃未完成旧图**（latest-wins）
- ACK result：`0`已入库 `1`解码失败 `2`超限/长度不符 `3`被新图取代 `4`本端已关闭
- caps bit11 CLIPBOARD_IMAGE（**静态位**，PC 无条件置位）；手机端 HELLO 0.30.0 起声明
- 图片传输期间音频镜像挂起（`AUDIO_STOP(reason=3)`），结束自动恢复（语义扩写为「大块传输互斥」）

新增向量 4 条：`clipboard_image_single_fin` / `clipboard_image_chunk_first` / `clipboard_image_chunk_fin` /
`clipboard_image_ack`。

## 3. 实施要点与取舍

1. **所有剪贴板帧（文本 + 图片）走同一串行队列**——修掉 M3 起潜伏的缺陷：旧实现每次变更各起一个
   `Task.Run` 发分帧，两次快速复制会让两组 `CLIPBOARD_SET` 在链路上交错，接收方单缓冲拼接必串味。
   单测 `并发两次复制_帧序列不交错` 直接守这条线。
2. **latest-wins 合并**：队列里只保留最新待发内容；正在发图时的新内容排在其后（不切半张图）。
3. **DIB → PNG 纯函数**（`WindowsClipboard.DibToPng`，internal + 单测）：支持 24/32bpp BI_RGB 与
   BI_BITFIELDS；`biHeight<0` 判 top-down 否则逐行翻转；**32bpp 全图 alpha 恒 0 时强制不透明**
   （截屏工具的经典缺陷，否则得到一张全透明图）；8bpp 调色板/RLE/JPEG 明确不支持。
4. **GDI+ 助手抽取**（`Platform.Windows/Imaging/GdiPng.cs`）：任务栏图标与剪贴板图片共用一份
   P/Invoke（原先任务栏里那份 `EnsureGdiplus`/`EncodePng` 迁出）。GDI+ 是进程级单例，**永不 Shutdown**。
5. **手机端条目 id 一律本地自增**：PC 的图片消息 id 只用于文件名与 ACK。若直接把消息 id 当条目 id，
   会与文本条目的本地自增 id 撞车（两者都从 1 起）→ LazyColumn key 重复 → 进程崩溃。
   另外载入历史时做一次**幂等归一化**（重分配 1..n），旧版本落盘的重复 id 也自动修好。
6. **能力门控双层**：文本受 PC 开关；图片还要求对端 caps bit11 —— 旧 APK 收不到图片帧，
   不会出现「PC 说发了、手机没反应」。
7. **手机端关闭时每 id 只回一次 ACK 4**（`disabledAckSentFor` 守卫）：否则 917 帧的图片会换回
   917 个 ACK 帧，白白占用链路。同类"整轮丢弃"路径都应对**轮次**（id）而非每帧做应答。

## 4. 自动化验证

| 项 | 结果 |
| --- | --- |
| `dotnet build SimpleTouch.slnx` | **0 警告 0 错误**（TreatWarningsAsErrors） |
| PC 单测 | **186/186 绿**（159 存量 + 27 新：协议 4 / DIB 8 / 推送服务 14 / 设置 7 …） |
| 安卓 JVM | **278 绿**（protocol 28 + clipboard 13 + workspace 230 + audio 7）；`clipboard` 26 计含 debug+release 双跑 |
| 安卓 androidTest | clipboard **8/8** + touchpad 3/3 + workspace 全绿（新增页不回归既有手势/画布） |
| PC UIA | 六页齐全 `连接 \| 设置 \| 文件 \| 剪贴板 \| 日志 \| 后续功能`；剪贴板页三开关 + 上限下拉 + 立即推送（未连接禁用）+ 记录表 5 列；`TogglePattern` 改开关即时落盘 |

关键单测清单：

| 用例 | 守护的行为 |
| --- | --- |
| `并发两次复制_帧序列不交错` | 串行队列（旧实现必失败） |
| `latest_wins_队列中只发最新一条` | 合并策略 |
| `对端无图片caps_不推图并记失败` | caps 门控（旧 APK 不会收到图） |
| `文本超512KB_跳过推送` / `图片超设置上限_跳过推送` | 上限守卫 |
| `防回环_手机推来的同内容不回推` | 防回环（加锁版） |
| `未连接时不推送_连接后补推当前剪贴板` | 补推 |
| `断线时未完成图片记为失败` | 状态收尾 |
| `Dib24_底朝上_输出合法PNG且尺寸正确` | DIB 行序 |
| `Dib32_alpha全0_强制不透明仍能出PNG` | 32bpp alpha 缺陷 |
| `相邻去重_同尺寸同字节数的图片视为同一张` | 历史去重 |
| `数量上限_超出淘汰最旧且返回淘汰项` / `图片体积超限_按最旧淘汰图片` | 裁剪与文件清理 |

## 5. 真机 E2E（Pad 5 Pro，2026-11-24）

| # | 项目 | 证据 |
| --- | --- | --- |
| ① | **文本即时性** | `Set-Clipboard` → 179ms 内 PC 日志 `推送 CLIPBOARD_SET`（旧 1s 轮询上限）；手机列表即时出现 |
| ② | 图片 PNG 路径 | 600×400 / 106603B / 27 帧 → `CLIPBOARD_IMAGE_ACK id=1 result=0`；手机条目「图片 600×400 · 104KB」 |
| ②b | 图片 **DIB 路径** | `-Mode dib`（只给 CF_DIB）→ 转换 106282B / 600×400 / 27 帧 → ACK 0 |
| ③ | 大图 + 音频互斥 | 3.6MB(1200×900, 917 帧, 33s)：`剪贴板图片开始 → 音频流挂起（AUDIO_STOP SUSPENDED）` → `剪贴板图片结束 → 自动恢复音频流` → 46 帧/s 恢复；ACK 0 |
| ④ | 连接补推 | 先复制再连：`剪贴板: 连接时补推当前内容（文本 20 字符）`；断开重连后同样补推 |
| ⑤ | 双端开关 | 手机设置关 → PC `CLIPBOARD_IMAGE_ACK id=3 result=4（手机端已关闭图片同步）`；PC 关图片 → 日志 `剪贴板: 图片同步已关闭，跳过推送` + settings 落盘 false |
| ⑥ | 存相册 | 点图片 → `/sdcard/Pictures/SimpleTouch/SimpleTouch_clip_6_*.png`（106603B 与源一致） |
| ⑦ | 持久化 | force-stop 重启 → 历史 10 条仍在（含图片）；`clipboard-history.json` 结构正确 |
| ⑧ | 回归 | 触摸板 5 move/s；音频 46-47 帧/s；「文本」页 PC 剪贴板内容照常显示；点文本条目→粘贴到文本页草稿得到**精确一致**内容 |

补充：清空（二次确认）→ 列表 0 条 + 空态 + `filesDir/clipboard` 清空 + `history.json` 为空数组。

## 6. E2E 抓出的三个真 bug（已修）

1. **音频误启动**：`SetBulkBusy(false)` 在「本就没在流送」时也无条件 `StartStream`——每推一张剪贴板
   图片就会凭空给手机开音频流。修复：`_resumeAfterBusy` 仅在 ①传输开始时正在流送 或 ②传输期间
   收到 `AUDIO_REQ on` 时置位；`AUDIO_REQ off` 清除。
2. **LazyColumn key 重复崩溃**：图片条目直接沿用 PC 消息 id（从 1 起），与文本条目本地 id 撞车 →
   `IllegalArgumentException: Key "1" was already used` 直接杀进程。修复：条目 id 一律本地自增 +
   载入历史时幂等归一化 + UI key 用 `kind_id` 复合（双保险）。
3. **工具脚本编码**：`pc/tools/clip_img.ps1` 无 BOM UTF-8 → PS5 按 ANSI 读中文注释解析失败
   （经验 #25 的老坑重演）→ 改存 UTF-8 with BOM。

## 7. 已知限制

- **手机端不自动写系统剪贴板**（用户决策）：粘贴需点到「剪贴板」页选一次；换来的是不覆盖手机
  自身剪贴板内容。若未来改为自动写入，Android 13+ 会弹系统复制预览条。
- **手机→PC 的自动同步不可行**：Android 10+ `getPrimaryClip()` 仅前台 App 或默认 IME 可读
  （官方文档明确），后台读到 `null`。手机→PC 仍是「文本」页手动按钮（M3 行为不变）。
- **图片传输占用链路**：3.6MB ≈ 33s（≈110KB/s，与文件互传同量级），期间音频挂起；默认上限
  2048KB 时典型耗时 ≈17s。设置页可选 512/1024/2048/4096。
- 24bpp DIB 无 alpha 通道，透明图片经该路径会丢透明；Snipping Tool / 浏览器直给 `PNG` 格式
  的路径保真。
- PC 推送记录仅内存 50 条（不落盘）；手机历史落盘但图片总量 >16MB 时按最旧淘汰。
- **人工复核项**：托盘/标题栏视觉、真实应用间粘贴观感、Snipping Tool 截图路径、150% DPI 下新页布局。

## 8. 定点回归清单（后续改动剪贴板时重跑）

```bash
cd pc
dotnet build SimpleTouch.slnx                                   # 0 警告
dotnet test SimpleTouch.Agent.Tests/SimpleTouch.Agent.Tests.csproj   # 186/186
cd ../android
export JAVA_HOME="C:\Program Files\Android\Android Studio\jbr"
./gradlew :core:protocol:test :feature:clipboard:test --rerun   # 协议向量 + 历史逻辑
./gradlew :feature:clipboard:connectedDebugAndroidTest          # 8 例 UI
# 真机：文本延迟（Set-Clipboard → grep 推送 CLIPBOARD_SET）、图片（clip_img.ps1 -Mode png|dib）、
#       大图音频互斥（SUSPENDED→恢复）、双端开关（ACK result=4 / 跳过推送）、存相册、持久化
```