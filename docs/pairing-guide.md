# SimpleTouch 配对与首连指南

> 适用：Android 0.38.0 + PC Qt Agent 0.39.0（蓝牙 RFCOMM；旧 .NET Agent 在 `net` 分支）。
> 基线实测：Xiaomi Pad 5 Pro + Windows 10 19044 + Realtek BT。

## 原理

SimpleTouch 使用蓝牙经典 **RFCOMM 自定义服务**（UUID
`8b6d7c1a-2f4e-4c9b-9a3d-5e1f0a2b3c4d`）。Android 是服务端，PC 是客户端。

> **SDP 约束**：自定义服务记录只有在「手机 App 处于监听中」时配对，才会进入 Windows
> 的配对缓存。先配对再装 App 的机器，PC 端会报“找不到服务”，必须重新配对。

## 首次配对

1. **手机**：安装并打开 SimpleTouch → 点「启动监听」。
2. **手机**：在系统蓝牙设置中扫描并点击 PC，**由手机发起配对**（不要在 PC 端发起）。
   PC 弹出确认框时双方确认。配对完成后 RFCOMM 服务进入 Windows 缓存。
3. **PC（Qt UI）**：运行 `SimpleTouchAgent.exe`，在「连接」页选择目标设备
   （已配对设备名，或直接填蓝牙地址），点击「启动连接」。
   - 也可命令行验证：
     ```bat
     st_agent.exe --ping "你的手机蓝牙名" --count 5
     ```
   - 连接成功后手机状态变为「已连接」，HELLO 后即可使用触摸板/快捷键/文本/剪贴板。

> 配对时机错误时：手机删除与本机的配对 → 确认 App 正在监听 → 手机端重新发起配对。

## 日常使用

- 手机打开 App 即自动监听（前台服务保活，可回桌面/息屏）；PC 端启动 Agent 后在连接页点
  「启动连接」（自动化可用 `--autostart`）。
- 断线后 PC 按 1→2→4→8→15→30 s 退避重连，手机重新监听，恢复后无需手动操作。
- 退出：手机「停止监听」；PC UI「断开」或托盘退出。

## 局域网（可选）

- PC 设置页启用局域网服务（默认 TCP 47821，UDP 发现 47820），设置配对码。
- 手机连接页使用配对码配对；后续优先自动走局域网，断线回退蓝牙。
- 防火墙需放行 TCP 47821/UDP 47820；Qt 0.39 无防火墙 UI，需手动添加规则。
- 详见 [lan-channel-plan.md](lan-channel-plan.md) 与 [lan-acceptance.md](lan-acceptance.md)。

## 排障

| 症状 | 处置 |
|------|------|
| PC 报未找到已配对设备 | 蓝牙未开/未配对；检查设备名；UI 连接页可填蓝牙地址 |
| PC 报找不到 RFCOMM 服务 | 手机 App 未监听，或配对时未监听 → 重新配对（手机发起） |
| 反复失败 | 确认 Windows 蓝牙服务正常；用 `st_agent.exe --session --seconds 30` 看日志 |
| 重配对失败 | 顺序：手机删除配对 → App 监听 → 手机端蓝牙页发起配对 |
| 息屏/后台断连 | 申请电池优化白名单；MIUI 开启自启动/后台弹出界面 |
| PC 音频/麦克风不可用 | 安装 VB-CABLE；Windows N 版安装 Media Feature Pack |
| 手机看不到局域网 PC | 同私网、放行 UDP 47820，检查 PC 是否开启发现/配对码 |

## 基线

- PC：Win10 21H2 19044 x64；Qt 6.8.3；Realtek/UGREEN 蓝牙。
- 手机：Xiaomi Pad 5 Pro（M2105K81AC，Android 11/API 30）。
- 蓝牙触摸板延迟：P50 ≈ 17–27 ms / P95 ≈ 43–64 ms（历史基线，见 `docs/archive/m1-latency.md`）。