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

---

# 0.31.0 附录：手机快捷粘贴到 PC（CLIPBOARD_PASTE，协议 v1.9）

> 日期：2026-11-24 ｜ 环境：Win10 21H2 (19044) + Ryzen 7 5700G / Xiaomi Pad 5 Pro (API 30, 2560×1600)
> 结论：**双端落地，协议 v1.9 additive；PC 211 单测 + 安卓 JVM 545 项 + 真机 clipboard 14/14 全绿；E2E 闭环**

## A1. 产品决策（经用户确认）

- 支持 **文本 + 图片** 历史条目；点按条目 = **直接快捷粘贴到 PC 光标处**；
- 原「复制到手机 / 存相册 / 删除」移入 **长按菜单**；
- 显示 **发送进度 + 成功/失败 Toast**（PC→手机 ACK）。

## A2. 协议增量（v1.9，主版本仍为 1）

```text
CLIPBOARD_PASTE      0x3D  手机→PC
  [id:u32][kind:u8][total:u32][flags:u8][data:≤4086B]
  kind 1=TEXT(UTF-8) / 2=IMAGE(PNG)；total 文本≤512KB、图片≤4MB；flags bit0=FIN

CLIPBOARD_PASTE_ACK  0x3E  PC→手机
  [id:u32][result:u8]
  0=已写剪贴板并注入 Ctrl+V，1=写入/注入失败，2=超限/长度不符，3=图片解码失败，4=被新 id 取代
```

- caps bit12 `CLIPBOARD_PASTE (0x1000)` 静态位：PC 声明“可接收并执行”，手机声明“可发起”。
- 旧 PC 按未知 type 丢弃；新手机按 peer caps 门控（UI 提示 Agent < 0.31.0）。
- 同一 id 分帧顺序发送；新 id 到达时 PC 丢弃旧半包回 ACK 4（latest-wins）。

## A3. 实现要点

**PC**
- `ClipboardPasteReceiver`（Core）：BT 读线程只累积；写剪贴板 + `TapKey(0x56, Ctrl, 30ms)` + ACK 走
  单链任务串行（保证先写后按、两次请求不乱序）；文本 `SetText`、图片 `SetImage`。
- `WindowsClipboard.SetImage`：PNG → `GdiPng.PngToDib` → `CF_DIB` + 注册格式 `"PNG"`。
  同时写 `"PNG"` 的目的：保 alpha，并让剪贴板监听读回**原始 PNG 字节**，防回环指纹可精确匹配。
- `GdiPng.PngToDib`：HGLOBAL + `CreateStreamOnHGlobal` 内存流 → `GdipCreateBitmapFromStream` →
  GDI+ BMP 编码 → 剥 14B `BITMAPFILEHEADER`（注意**不能按 bfOffBits 切**，bfOffBits 已越过
  BITMAPINFOHEADER）。GDI+ 仍进程级单例永不 Shutdown。
- `ClipboardSyncService.NotePhonePushedContent` 泛化防回环：文本按内容、图片按 PNG 指纹
  （长度+首尾 32B），快捷粘贴写剪贴板前登记，监听随后的事件不再回推手机。
- PC UI 剪贴板页文案更新；对端能力行显示“快捷粘贴 ✓/✗”。

**Android**
- `ClipboardPasteFrames`（纯 JVM）：文本按 UTF-8 码点边界 4086B/帧（复用 `TextFrameSplitter`
  新增 `reservedBytes`），图片按 4086B 分块；每帧带完整 total，末帧 FIN。
- `ClipboardController`：专用 `simpletouch-clipboard-paste` 发送线程（阻塞写=背压，避免大图阻塞历史落盘）；
  代际号 + 自增 id 实现新请求取代旧请求；32KB 节流进度；全部发出后进入“等待 PC 确认”，15s ACK 超时；
  断线清理并提示。
- `ClipboardScreen`：点按=快捷粘贴；长按 `DropdownMenu`（复制到手机 / 存相册 / 删除）；
  进度行“正在发送图片到 PC… xKB / yKB”+「取消」；等待 ACK 时显示“等待 PC 确认粘贴…”；
  未连接/旧 PC 给出明确降级提示。
- Toast 由 `SimpleTouchApp` 用 Application context 在主线程弹出（ok=SHORT，失败=LONG）。

## A4. 自动化验证

| 项 | 结果 |
| --- | --- |
| `dotnet build SimpleTouch.slnx`（Debug/Release） | **0 警告 0 错误** |
| PC 单测 | **211/211 绿**（186 存量 + 25 新：编解码/接收器/PNG→DIB/防回环） |
| 安卓 JVM | **545 项 0 失败**（debug+release 双跑；protocol 33 / clipboard 38 / workspace 460 / audio 14） |
| 安卓 androidTest | clipboard **14/14**（真机 Pad 5 Pro） |
| 安卓 release | `:app:assembleRelease` 成功（R8/资源收缩） |
| 版本 | Android 42 / 0.31.0；PC Agent & UI csproj 0.31.0 |

关键单测：
- `ClipboardPaste_向量逐字节一致` / `值域校验`（id=0、kind、total、ACK result）
- `文本单帧_写剪贴板后注入CTRLV并回ACK0` / `连续两次请求_串行按序应用`
- `新id取代未完成旧id_旧回ACK4新正常执行` / `累计长度不符_回ACK2且不写剪贴板`
- `图片解码失败_ACK3且不注入` / `图片系统写入失败_ACK1且不注入`
- `PngToDib_合法PNG_输出DIB头字段正确` / `PngToDib_与DibToPng回环_尺寸一致`
- `防回环_快捷粘贴写入的图片不回推`
- Android `ClipboardPasteFramesTest`：多帧码点边界、图片块、上限拒绝
- Android `ClipboardScreenTest`：点按=粘贴、长按菜单、未连接/旧 PC 提示、进度/取消/等待 ACK

## A5. 真机 E2E（Pad 5 Pro，2026-11-24，PC Agent 控制台 + 自建 WinForms 粘贴目标）

| # | 项目 | 证据 |
| --- | --- | --- |
| ① | **文本快捷粘贴** | 手机点 21 字符文本条目 → PC `CLIPBOARD_PASTE id=1 kind=TEXT 63B` → WinForms 文本框内容**逐字一致**；PC 日志 `写入 PC 剪贴板（文本 21 字符）并注入 Ctrl+V` |
| ② | **图片快捷粘贴** | 点 4KB 图片（514×274）→ PC `id=2 kind=IMAGE 4438B` → RichTextBox `\pict=True`，剪贴板图片 514×274；`Get-Clipboard` 图片尺寸一致 |
| ③ | **防回环** | 图片粘贴后 PC 日志 `剪贴板变更与手机端推送内容相同（Image），跳过回推`；文本粘贴后同理（Text）；手机历史保持 10 条不增 |
| ④ | **发送进度 + 取消** | 3.4MB 图片点按后截图 `正在发送图片到 PC… 215KB / 3394KB` + 「取消」；点取消后进度行立即消失、目标窗口无粘贴、PC 无新 `写入 Ctrl+V` |
| ⑤ | **取代（latest-wins）** | 大图发送中点另一条：PC `id=6 被新 id=7 取代，丢弃半成品（2398482B）`；再点 400KB 文本：`id=8 被新 id=9 取代（359568B）` → `id=9 TEXT 400008B 写入并注入`，目标内容为 400KB 文本 |
| ⑥ | **长按菜单** | 文本行菜单「复制到手机剪贴板 / 删除」；图片行菜单「保存到相册 / 删除」（UIAutomator 实机断言） |
| ⑦ | **回归** | PC→手机文本推送 400008 字符/98 帧、3.7MB 图片 916 帧 ACK0；触摸板点按→`BUTTON btn=0 down/up` 正常 |
| ⑧ | **设置无扰动** | E2E 前后 `settings.json` 逐字段一致（已备份 `tools/settings_backup_0.31.0_pretest.json`） |

## A6. 开发期抓出的真问题

1. **.NET 10 托管 `IStream.Write` 崩进程**：`System.Runtime.InteropServices.ComTypes.IStream.Write`
   调用直接 `0xC0000005`（单测必崩）。改成“PNG 字节拷入 HGLOBAL → `CreateStreamOnHGlobal`
   直接以该内存为流”规避（同 0.26.0 经验 #56 的 COM 互操作雷同源）。
2. **BMP 文件头剥离位置**：CF_DIB 必须从 `BITMAPINFOHEADER` 开始；按 `bfOffBits` 切会把 info header
   一起切掉只剩像素（测试实测 `width=-1`）。正确做法固定剥 14B `BITMAPFILEHEADER`。
3. **进度截图与 UIAutomator**：发送中界面持续重组，`uiautomator dump` 报 “could not get idle state”；
   E2E 改为 `screencap` 立即抓图（无需 idle）。

## A7. 已知限制

- ACK=0 仅表示“剪贴板已写 + Ctrl+V 已注入”，**不保证目标应用接受粘贴**；管理员权限前台窗口受 UIPI
  限制，注入可能静默失败（`TapKey` 无返回值）。
- 图片经 CF_DIB 写入在部分应用可能丢 alpha；同时写了注册 PNG 格式，支持 PNG 的应用可保真。
- 大图发送（3.4MB ≈ 8–18s，实测蓝牙上行波动）期间音频镜像可能受带宽影响；提供进度与取消。
- 手机端手动快捷粘贴**不受**“剪贴板同步”开关影响（开关只管 PC→手机自动接收）。
- 快捷粘贴仅针对当前**前台焦点**，不切换 PC 窗口。

## A8. 定点回归清单（0.31.0 起）

```bash
cd pc
dotnet build SimpleTouch.slnx -c Release                       # 0 警告
dotnet test SimpleTouch.Agent.Tests/SimpleTouch.Agent.Tests.csproj   # 211/211
cd ../android
export JAVA_HOME="C:\Program Files\Android\Android Studio\jbr"
./gradlew test --rerun                                          # 545 项（双跑）
./gradlew :feature:clipboard:connectedDebugAndroidTest          # 14 例 UI
./gradlew :app:assembleRelease                                  # R8 回归
# 真机：文本/图片快捷粘贴（PC 日志 CLIPBOARD_PASTE + ACK0）、大图进度/取消、新请求取代（ACK4）、
#       防回环（跳过回推）、长按菜单、PC→手机 0.30.0 文本/图片推送回归
```

## 0.32.0 附录：MIUI 视觉改版与深色主题（2026-11-25）

剪贴板页随 0.32.0 P3/P6 改版，**协议 v1.9、控制器、历史持久化与交互语义全部不变**：

- 视觉：活动进度卡（接收/快捷粘贴：图标+标题+百分比+纯红取消+4dp 进度）→ 历史标题 +
  纯红清空 → 全部/文本/图片 `MiChip` 筛选 → 单卡列表（56dp 缩略位/分隔线 84dp 缩进/
  「最新」标签/链接蓝链）→ 页脚一次性操作说明；深色主题下走 `MiToken.Dark*` 槽位。
- 行为：点按=快捷粘贴到 PC、长按菜单（复制/存相册/删除）、清空二次确认、筛选、进度/取消
  均保持；testTag 与 `SemanticsActions` 测试路径不变。
- 回归：clipboard androidTest **14/14**；P7 复测筛选/图片空态/长按菜单/清空确认取消
  （历史仍 24 条）；点按粘贴未复测（会向 PC 焦点窗口注入 Ctrl+V，行为路径零改动，
  沿用 0.31.0 验收）。
- 截图：`docs/ui-redesign-shots/p3-clipboard*.png`；深色版 `p6-*` 未归档剪贴板内容截图（含用户历史文本）。