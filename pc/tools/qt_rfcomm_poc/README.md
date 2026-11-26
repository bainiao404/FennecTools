# Qt6 Bluetooth RFCOMM POC（SimpleTouch PC 端重构可行性验证）

**结论：Qt6 QtBluetooth RFCOMM 客户端路线可行。** 已于 2026-11-26 在本机
（Win10 21H2 19044 + Ryzen 7 5700G + Realtek 802.11ac 蓝牙适配器）对真机
（Xiaomi Pad 5 Pro，M2105K81AC，Android 11）打通全链路：

```
设备发现（Classic/已配对）→ 直连 connectToService(address, serviceUuid)
→ RFCOMM CONNECTED → HELLO 握手（手机回 ver=1 caps=0xFC20 'M2105K81AC'）
→ READY → PING/PONG 逐字节回显 → POC SUCCESS（exit 0）
```

## 关键发现（重构方案必须吸收）

| # | 发现 | 影响 |
|---|------|------|
| 1 | **`QBluetoothServiceDiscoveryAgent` 在 Qt 6.8.3 Windows 后端实际不可用**：对 3 台设备的 SDP 查询全部瞬时 finished 且零结果、无 errorOccurred | 服务发现 agent 不能用——产品代码应跳过它，直接 `QBluetoothSocket::connectToService(deviceAddress, serviceUuid)`（内部会完成 SDP 解析，实测可用） |
| 2 | **直连路径一次成功**：地址+自定义 UUID（`8b6d7c1a-2f4e-4c9b-9a3d-5e1f0a2b3c4d`）直接建连 | 与 .NET 侧 `GetRfcommServicesAsync` 恒 0 的坑（任务继承.md 经验 #1）同构——两套栈都印证「Windows 上对自定义 SPP UUID 走直连/selector 路径，不走常规服务枚举」 |
| 3 | Classic 设备发现只返回**已配对设备**（3 台：平板+耳机+手环），且与产品配对流程（手机端发起配对）完全吻合 | 无阻碍；`QBluetoothDeviceDiscoveryAgent::ClassicMethod` 可直接用于设备选择 UI |
| 4 | Qt 6.8.3 与最初 API 假设的差异：信号名 `serviceDiscovered`（Qt5 叫 serviceFound）；三处 `errorOccurred` 均单参数（errorString() 另取）；`QBluetoothLocalDevice::allDevices()` | 迁移时按 6.8.3 真实 API 面，无坑但需注意 |
| 5 | 手机端 HELLO caps=0xFC20 正常回包，PING/PONG 字节级回显正确 | 协议层无栈相关假设，Qt 网络字节序处理无异常 |
| 6 | **`QBluetoothSocket::bytesToWrite()` 恒 0**（Win32 后端疑似同步直写 OS socket） | 产品代码**不能靠 bytesToWrite 做背压/流控**——须用 bytesWritten 信号或自建有界队列（音频/文件路径必须） |
| 7 | **moc 坑**：`slots:` 区段内（下一个 access label 之前）出现 `enum class` 声明 → moc "Parse error"，报错行还指到后面误导排查 | 类成员区的 access label 必须显式写全（enum/成员放 `private:` 下）；已最小复现 |

## Bench 数据（`bench` 模式，真机 Xiaomi Pad 5 Pro，两轮）

| 轮 | PING/PONG RTT（n=30） | 吞吐 PC→手机（8s 泵送 4094B 帧） |
|----|----------------------|--------------------------------|
| 1 | min=7ms avg=37.9ms p50=30ms p95=94ms max=155ms | — |
| 2 | min=7ms avg=68.0ms p50=46ms p95=191ms max=255ms | **72.3 KiB/s**（18 帧/s，4KB 帧） |

- 两轮 p50/p95 波动符合 0.26.1 已知结论（WiFi 2.4GHz 共存干扰主导 BT 链路质量）；min=7ms 两轮一致，为链路真实下限。
- 吞吐 72 KiB/s 与 .NET 侧应用级基线（0.8.0 文件互传 95 KB/s，含落盘+SHA）同量级——瓶颈在链路而非栈。
- 对产品需求余量：音频镜像 ≈16–24 KiB/s（128kbps AAC + 帧开销）⇒ ~4× 余量；剪贴板图片 4MB ≈ 57s 与 0.30.0 E2E 实测（3.6MB/33s）同量级。
- 泵送实现：type=0x7F 未知帧（协议 §6 兼容规则：丢弃该帧、流不脱同步）——零副作用测传输层吞吐。

## 环境与复现

- Qt：**6.8.3 LTS**（`D:\Qt\6.8.3\msvc2022_64`，aqt 免登录安装，`--modules qtconnectivity`）
  - 注意：Qt **6.12.x** 在 aqt/官方 qtsdkrepository 中目录缺失（404，疑似新分发基建未上架）；6.8.3 镜像路径全通
  - 镜像：清华 `mirrors.tuna.tsinghua.edu.cn/qt`（阿里云备用）——`download.qt.io` 直连在国内不稳
- 工具链：VS 2022 Community（cl 14.37）+ Windows SDK 22621 + pip 版 CMake 4.4.5/Ninja
- 构建：`build.bat`（内部先 vcvars64 再 cmake+ninja）
- 运行：`PATH=D:\Qt\6.8.3\msvc2022_64\bin` 下执行 `build\qt_rfcomm_poc.exe`（QCoreApplication，无需 platform 插件）
- 前置：手机 App 处于监听态（杀 App 重启即回监听）；停用 .NET Agent（`taskkill /F /IM SimpleTouch.Agent.Ui.exe`）避免会话抢占

## 退出码

| 码 | 含义 |
|----|------|
| 0 | 成功：对端 HELLO 收到 + PONG 回显一致 |
| 10 | 无蓝牙适配器/被关/设备发现空 |
| 11 | SDP 全 miss 且直连未尝试/失败 |
| 12 | RFCOMM 连接失败（服务路径+直连回退均失败） |
| 13/14 | 对端 HELLO / PONG 超时（12s） |
| 15 | 交换中途 socket 错误或帧长 >4096 失步 |

## 遗留

- QBluetoothSocket 吞吐/延迟未测（POC 只验证连接语义）；若做音频镜像（16ms 轴值/46fps AAC 帧）需另行压测
- `QBluetoothDeviceDiscoveryAgent` 45s 截止为保险值；实测配对设备枚举秒级完成
- POC 期间 PC Agent 已停止、手机 App 已重启（无数据变更）
