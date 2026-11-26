# M1 报告 — 内核架构化（CoreExecutor / QoS writer / injection 线程）

> 日期：2026-11-27
> 范围：`pc/`（未提交）；设备：Xiaomi Pad 5 Pro（M2105K81AC，Android 11）+ Win10 19044 x64
> 计划依据：[docs/qt-rewrite-plan-v2.md](../../docs/qt-rewrite-plan-v2.md) §3.3/§4.1/§4.2/§5.4、§7.3 M1

## 结论

M1 退出闸门全部满足：

| DoD | 证据 |
|-----|------|
| 真平板控制 Qt Agent 鼠标 | 触摸板滑动光标 `(932,500) → (1701,500)`；点按注入 `MOUSE_BUTTON 0 down/up` |
| 文本注入 | 真机文本弹层逐字到达 PC：**7 × `TEXT injected: 1 chars`**；`--probe input` 中文 9 字符逐字符回读一致 |
| `--ping` RTT | 5 次：min 31 / avg 56.0 / p50 61 / p95 80 ms（QoS Control 车道，0 写错误） |
| 协议向量 | 78/78 byte-exact（`--selftest` 不变） |
| 无卡键 | 断线/停止都执行 `ReleaseAllKeys`；`--probe input` 实测 Shift 按下后释放 0ms；杀手机 App 后 `releaseAll=queued`、进程退出 |

## 落地结构

```text
UI/CLI thread                    Core thread (CoreExecutor)
  transport signals  ──post──►   Session（唯一状态写者）
                                   ├─ 定时器：5s 握手超时（core 定时器堆）
                                   ├─ 发送：FrameWriter.send(msg, lane)
                                   └─ 输入：InjectWorker.mouse*/key/text
                                        ▲
RX: socket readyRead ──decode──► frameReceived ──post──► core
TX: FrameWriter thread ──IFrameSink::writeFrame──► socket thread（Qt 亲和）
```

### CoreExecutor（`st_domain/core_executor.*`）

- 单线程串行队列 + 定时器堆；`post`/`postAfter`/`cancel`/`flush`（barrier）/`stop`。
- `stop()` 取消定时器、拒绝新任务、排空已入队任务后退出；`flush()` 提供测试/关闭栅栏。
- 任务预算警告：>2ms 打印 `[core] slow task`（M1 后 Session 关闭不再阻塞，实测无警告）。
- 78 向量测试外的 6 个执行器用例：FIFO、定时器顺序/取消、stop 排空、core 线程拒 flush、
  `run()` 自持线程。

### FrameWriter（`st_transport/frame_writer.*`）

四车道 QoS，已按计划实现边界与调度：

| 车道 | 上限 | 行为 |
|------|------|------|
| Control | 64 帧 | 严格优先、burst ≤8 帧防饿死、满则 `Backpressured`（不丢弃） |
| Realtime | 软积压 3 / 硬 128 | 超软积压丢最旧，完成回调 `Dropped` |
| Interactive | 64 帧 / 256KiB | 满则 `Busy` |
| Bulk | 128 帧 / 512KiB + 信用 8 | 信用在入队预留、写成功回填；耗尽 `Busy` |

- 调度：Control 绝对优先（连续 8 帧后让位）；其余 Realtime:Interactive:Bulk = 4:2:1 加权轮转。
- 部分写：`IFrameSink` 语义为「整帧写完才 completion」；RFCOMM sink 内部保留剩余字节，
  `bytesWritten` 续写，绝不让半帧上链路。
- 断链：在飞与排队帧统一 `LinkDown` 完成，writer 停止接收。
- 指标：每车道排队/发送/丢弃/最大深度、backpressure/busy/writeErrors/timeouts/credit；
  `--ping`/`--session` 退出时打印。

### InjectWorker（`st_domain/inject_worker.*`）

- 独立注入线程，RX/core 只入队；HID/文本/鼠标全串行。
- **55ms 点按兜底**：同键 down→up 不足 55ms 时在注入线程补齐（不阻塞 core/RX）。
- 文本按 4096 UTF-16 码元分块，分块间检查 abort；断线/停止先清空陈旧队列再释放按键。
- 统计：posted/executed/dropped/tapGap/tapGapMs/releaseAll/textChunks/maxQueue。
- 6 个用例：双点按间隔、异键不拉伸、4096 分块、releaseAllNow 丢弃排队按下、
  stop 释放并拒绝后续、flush 顺序。

### Session（`st_domain/session.*`）

- 不再直接持有 transport：由宿主把 `frameReceived`/`disconnected` 桥接为 core 任务。
- HELLO/READY/PING/PONG/BYE 走 Control 车道；Control 满时 20ms 重试（最多 5 次）。
- 5s 握手超时（与 .NET `HandshakeAsync` 一致）；版本不符发 `BYE(VersionMismatch)`。
- TEXT 累积（1MiB 上限）、UTF-8 按帧重组、中文/代理对交给 InjectWorker。
- 关闭：发 `BYE(Normal)` → `releaseAllAsync()`（不阻塞 core）→ 宿主排空 writer（≤500ms）
  → 关链路 → 停止 core/注入线程。
- 7 个会话用例：握手、PING、缩放、UTF-8 重组、版本失配、BYE/断线释放、stop 幂等。

### RFCOMM 接入（`st_transport/rfcomm_transport.*`）

- `RfcommTransport` 实现 `IFrameSink`：writer 线程调用 `writeFrame`，用 queued invoke
  把实际写入投到 socket 所属线程（Qt socket 线程亲和）。
- 写路径：整帧写 + 部分写保留剩余 + `bytesWritten` 续写；断开/错误/停止统一以
  `LinkDown` 完成在飞帧。
- **真机 bug（已修）**：Windows 后端在 `write()` 内**同步**发 `bytesWritten`；旧实现
  `pumpWrite` 重入时 offset 未推进，重复写同一帧 → 无限递归 0xC00000FD。加
  `pumping_`/`retry_requested_` 护栏后 `--ping` 5 次 0 错误。

## 测试

```text
st_tests: 57 cases / 612 assertions, 0 failed
  core_executor        6
  frame_writer         7
  inject_worker        6
  session              7
  既有 protocol/DIB/向量 31
--selftest: 78 vectors, 0 failed
```

CTest `windows-msvc-release` 100% 通过（Qt PATH/插件环境由 CMake 注入）。

## 真机 E2E

**蓝牙会话（新内核）**

```text
[session] HELLO sent caps=0xda3f
[session] peer HELLO: M2105K81AC ver=1 caps=0xfc20
触摸板滑动 → PC 光标 932,500 → 1701,500（43 个 MOUSE_MOVE）
点按 → MOUSE_BUTTON 0 action=0/1
文本弹层输入 M1Hello → 7 × TEXT injected: 1 chars（逐字实时镜像）
--seconds 8 到期：
[session] totals: moves=0 buttons=0 keys=0 releaseAll=queued
[session] closed: local stop
tx stats: control=3 frames/34 B ... writeErrors=0 timeouts=0 credit=8
inject stats: posted=2 executed=2 ... releaseAll=2
手机端 UI 日志：PC 优雅断开 (reason=0)
```

**杀 App 断链**：`am force-stop` 后 PC 收到 `Remote host closed connection`，
`releaseAll=queued`，注入线程执行释放，进程退出；writer 无 pending 卡死。

**Windows 输入探针 `--probe input`（真实 SendInput）**

```text
[input] tap: held=63ms (target>=55) queued=yes flush=yes -> PASS
[input] shift release: pressed=yes released=yes call=ok in 0ms -> PASS
[input] unicode text: sent=9 chars received=9 chars -> PASS
```

探针创建自有 Win32 EDIT 窗口并先确认其为前台，点击落在窗口中心、文本回读校验，
避免把测试输入打进未知应用；结束后恢复光标/前台窗口。

## 已知限制（不属于 M1 退出闸门）

1. **中文经蓝牙真机未人工键入**：手机弹层对组词中的拼音不同步（产品既有语义），
   adb 只能 ASCII；中文路径已由 `--probe input` + Session UTF-8 单测覆盖。
2. **RFCOMM 线程模型**：Qt socket 必须留在创建线程，因此 TX 调度在 FrameWriter 线程、
   实际 `write()` 在 socket 线程（两次线程跳转），不是计划表里的「RX/TX 各自一线程」。
   真实吞吐/QoS 压力下若出现 RX 饥饿，再启用计划 §5.2 的 Win32 RFCOMM 双线程回退实现。
3. **Interactive 同流不交错**与 Bulk ACK 回填尚未接服务；M1 只提供 `stream` 维度之外的
   整车道 FIFO，API 预留后续扩展。
4. 无自动重连/退避、无 LAN 仲裁、无热键/手柄/剪贴板——M2/M3 范围。
5. `--session` 关闭仍是 CLI 内「core flush + 泵事件」的同步收尾；UI 宿主将改为异步状态机。

## 下一步（M2）

- 完整输入：HOTKEY/HOTKEY_KEYS（TapKey 串行化、扫描码路由）、手柄 GAMEPAD_TAP/BTN/AXIS、
  滚轮/摇杆按住语义；断线 `ReleaseAllGamepad`。
- 剪贴板文本同步/快捷粘贴，接入 EchoRegistry 防回环。
- 断线重连与托盘/连接页状态投影；开始把 CLI 组合根抽为 `st_host AppController`。