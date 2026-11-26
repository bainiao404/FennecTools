# 0.37.0 局域网（LAN/TCP）通道验收

> 验收日期：2026-11-26 ｜ 分支 `feature/0.37.0-lan` ｜ 协议 v1.12 ｜ 版本 0.37.0（versionCode 47）
> 环境：Xiaomi Pad 5 Pro（Android 11 / MIUI，1600×2560）＋ Windows 10 21H2（19044），同一
> 192.168.98.0/24 局域网；PC 蓝牙适配器与手机已系统配对；无额外路由器隔离。
> 设计依据：[lan-channel-plan.md](lan-channel-plan.md) v1.3（D1–D10）；协议：[protocol.md](protocol.md) v1.12。

## 1. 结论

局域网直连主链路（配对码→设备令牌、UDP 主动发现、60 s 周期扫描、局域网优先双源仲裁、
BYE(5) 切换、心跳、断线同方式重试/蓝牙兜底、防火墙助手、仅局域网模式）已完成并通过
单元/仪器/E2E 验收。文件传输实测 **约 5.4 MB/s**（20 MiB / 3.87 s，SHA-256 一致），
显著高于蓝牙约 95 KB/s；局域网触摸板 6 move/s；息屏 15 s 会话保持。

**未覆盖**：E13 多 PC 发现（仅一台 PC）、旧手机 + 新 PC（无旧 APK）、非管理员 UAC 弹窗
实机操作、局域网下音频/剪贴板与文件传输并发长跑；列入 §6 遗留。

## 2. 回归与测试

| 项 | 结果 |
| --- | --- |
| PC xUnit | **315/315** 通过（协议向量/认证/服务器/发现/仲裁/会话 HELLO 早到/设置/防火墙命令） |
| Android JVM | **314/314** 通过（含 core:net LAN 认证/客户端/发现/重试策略） |
| Android 真机 androidTest | **211 例：210 通过 + 1 条件跳过**（app 44、core:net 1 跳过、audio 5、clipboard 14、touchpad 3、workspace 144） |
| 全量构建 | `dotnet build SimpleTouch.slnx` 0 警告/0 错误；`:app:assembleDebug` 成功 |
| 版本 | Android versionCode 47 / versionName 0.37.0；PC 控制台/WPF 0.37.0 |

`LanCrossEndTest` 为参数门控的跨端测试（需 PC `lan_probe`），本次计入跳过，不计失败。

## 3. E2E 场景矩阵

| # | 场景 | 结果 | 证据/说明 |
| --- | --- | --- | --- |
| E1 | 纯手动配对（无蓝牙会话） | ✅ | PC 控制台以不存在的 BT 设备名启动（仅 LAN 服务）；手机手动地址/配对码→令牌；P3/P4 两轮均通过 |
| E2 | 蓝牙发现 + 配对 + LAN 顶替 | ✅ | 蓝牙会话/启动 LAN 接入时 PC 日志 `已向蓝牙会话发送 BYE(5)` → `连接通道:局域网`；手机顶栏切至局域网 |
| E2b | 主动发现（手动） | ✅ | UDP 查询命中 `DESKTOP-BOA23BV 192.168.98.155:47821`，预填地址/端口配对成功 |
| E2c | 周期发现自动连接 | ✅ | 手机先启动、PC 后以 `--transport lan` 启动：下一次 60 s 扫描（07:54:42 查询）后自动 `连接通道:局域网` |
| E2d | 发现换 IP/陈旧地址 | ✅ | 注入 `192.168.99.99` 旧地址 → 周期发现刷新为 `192.168.98.155`（旧地址保留回退），随后自动连接成功 |
| E3 | 错误配对码 + 限流 | ✅ | 错误码每次 `code=1`，第 6 次 `code=3`；手机错误文案「配对码错误或设备未授权」 |
| E4 | 启动策略/不自动切换 | ✅ | 启动令牌 LAN 优先（PC `连接通道:局域网`，BT defer/暂停）；BT 兜底后周期发现不自动切回 |
| E5 | PC 移除设备/重置配对 | ✅ | PC 清空设备簿后手机 token 连接被拒 `code=1`，手机显示「PC 已无此设备令牌，请重新配对」；发现 `CLIENT_KNOWN=false` 可重新配对 |
| E6 | 防火墙（TCP+UDP） | ✅ | CLI/UI 添加→查询（TCP 47821/UDP 47820 Allow private,domain）→移除→再加；发现与 TCP 均可用 |
| E7 | 局域网断开回退 | ✅ | 杀 PC 3 s 内重启：2 s 同方式重试回 LAN；杀超过 15 s：BT 兜底 `连接通道:蓝牙`，不自动切回 |
| E8 | PC 发现关闭 | ✅ | PC `lanDiscoveryEnabled=false` 时手机发现空态「未发现 PC」；蓝牙/手动地址仍可配对 |
| E9 | 吞吐/并发 | ⚠️ 部分 | 20 MiB 文件 LAN→PC：`FILE_OFFER 20971520 字节` → 完成 3.87 s ≈ **5.17 MiB/s（5.42 MB/s）**，SHA-256 一致；LAN 触摸板 6 move/s；音频/剪贴板并发长跑未复测 |
| E10 | 息屏/Doze | ✅ | 息屏 15 s（`mWakefulness=Asleep`）无断线、心跳 RTT 52–76 ms；唤醒后触摸板 6 move/s；息屏中直接手势受系统锁屏限制未注入 |
| E11 | 旧版本兼容/蓝牙回归 | ⚠️ 部分 | 新手机 + 0.36.0 PC（旧 tag 构建）：蓝牙握手成功、触摸板 3 move/s；旧手机 + 新 PC 无旧 APK 未测 |
| E12 | 多设备/忙 | ✅ | 手机 LAN 会话中第二 deviceId 配对 → `AUTH_ERROR code=4`（PC 忙）；同设备 token 重连 P2/P5 单测与重连 E2E 通过 |
| E13 | 多 PC 发现 | ❌ 未执行 | 仅一台 PC；编解码/去重/排序有 JVM 单测，双 PC/AP 隔离留 P7 后续 |

## 4. 关键实测数据

- **吞吐**：20 MiB（20,971,520 B）手机→PC，OFFER 07:45:22.756 → 完成 07:45:26.623
  = 3.867 s ≈ **5.17 MiB/s（5.42 MB/s）**；PC 自动接收并 SHA-256 校验一致（`p7_20m (1).bin`）。
- **心跳**：局域网 5 s PING，6 次汇总 `RTT avg=63–76 ms / min 0–16 ms / max 94–141 ms`；
  15 s 无入站关闭逻辑生效（息屏测试未触发）。
- **切换**：BT→LAN 手动切换 PC 日志 `已向蓝牙会话发送 BYE(5)（局域网切换）` →
  `蓝牙尝试/会话被局域网切换取消` → `连接通道:局域网`。
- **断线策略**：LAN 断线 2/4/8 s 同方式重试；耗尽后手机 `btFallback=true`，周期发现不再自动切换；
  `lastTransport` 落盘 `lan`/`bt`。
- **发现限流**：第二设备错误配对 5 次 → 第 6 次 `code=3`（10 min 窗口）。

## 5. 协议/安全核对

- 帧格式/消息层复用；`LAN_INFO(0x51)`/`LAN_INFO_REQ(0x52)`、`BYE(5)` 与 caps bit15 已双端落地。
- TCP 认证前导：ServerHello/ClientAuth/ServerResult；PBKDF2-HMAC-SHA256 120k；双方 HMAC 证明；
  AES-256-GCM 封装 32B 令牌（AAD pcId+deviceId+双 nonce）；令牌/配对码不落日志。
- UDP 发现不认证，仅提供候选；`STD1` 严格长度/UTF-8/flags；每源 5/s、全局 50/s。
- 配对失败按 deviceId+来源限流（5 次/10 min → code 3）；并发认证 ≤2；认证前导 5 s 超时。
- Windows 防火墙仅私网/域规则；公共网络需用户切换（UI 已提示）。

## 6. 遗留与后续

1. **E13 多 PC/AP 隔离**：需第二台 PC 或第二台 PC 的发现应答模拟；当前仅单 PC。
2. **E11 旧手机 + 新 PC**：需 0.36.0 release APK；新 PC 对无 LAN caps 的旧手机会跳过 LAN_INFO，
   预期蓝牙零回归，但未实机复测。
3. **E9 并发长跑**：LAN 文件传输 + 音频 46 帧/s + 剪贴板图片 + 触摸板 10+ move/s 同会话未完整复测；
   文件互传与音频互斥逻辑沿用既有实现。
4. **UAC 非管理员路径**：提权子进程与 2 s 刷新已实现，当前会话为管理员，未在真实 UAC 弹窗实测。
5. **息屏中触摸**：锁屏策略限制 adb 注入；仅验证会话保持与唤醒后触摸板。
6. **PC UI UIA**：模式下拉 ListItem 在本 WPF 环境不支持 SelectionItemPattern，自动化需坐标点击；
   已通过 ToString 修正可读名称（经验 #75）。

## 7. 复现命令摘要

```bash
# PC（管理员）
SimpleTouch.Agent.exe --firewall-add
SimpleTouch.Agent.exe --transport lan
SimpleTouch.Agent.exe --list-lan-devices
# 手机（配对后）
adb shell am start -n com.simpletouch.app/.MainActivity -e auto_send file:///data/user/0/com.simpletouch.app/files/file.bin
# 忙断言（第二 deviceId）
dotnet run --project pc/tools/lan_busy_probe -- 192.168.98.155 <pair-code>
```

日志：`pc/SimpleTouch.Agent/bin/Debug/net10.0-windows10.0.19041.0/logs/agent-*.log`；
手机运行日志见连接页卡内（最多 200 条）。