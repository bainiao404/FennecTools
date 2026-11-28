# 局域网（TCP）直连通道设计方案

> 版本 **v1.3（2026-11-26 决策确认）**｜目标版本 **0.37.0 / 协议 v1.12**（additive）
>
> **决策确认记录（2026-11-26，用户选项确认；以此为准）**：
> - **D1** PC = TCP Server，手机 = TCP Client。
> - **D2** PC 用户自定义配对码 → 手机首次输入 → 双端保存 256-bit 设备令牌。
> - **D3** 手机启动且未连接时自动尝试连接：**局域网优先**（手机主动发起局域网连接）+ 蓝牙监听等待 PC 连接；
>   连接成功后保存当前方式，**不再自动切换（仅手动切换）**；断线同方式优先重连，多次失败接受蓝牙兜底。
> - **D4** 仅认证 + 令牌封装，业务帧不加密。
> - **D5** PC 局域网服务默认开 + 手机自动连接默认开。
> - **D6** 配对码 6–32 位 ASCII、默认 8 位、区分大小写。
> - **D7** 0.37.0 独立版本 / 协议 v1.12 / `feature/0.37.0-lan` / tag `0.37.0-done`。
> - **D8** 首次配对不弹 PC 二次确认（配对码即授权；PC 记录/通知/可移除）。
> - **D9/D10** 手机主动 UDP 广播发现（47820）+ **常驻周期扫描** + 蓝牙 `LAN_INFO` + 手动地址；
>   PC 发现服务默认开、可单独关；不做 mDNS。
>
> **修订记录**：
> - v1.2：新增手机主动发现（UDP 47820 查询/应答）与第二条防火墙规则。
> - v1.1：D1 改为 PC Server/手机 Client；D2 改为配对码 + 设备令牌（废弃蓝牙下发 PSK）。
>
> 关联：`docs/protocol.md`（协议唯一权威来源）、`docs/archive/initial-architecture-v0.2.md`
> §4/§11（`ITransport` 预留）、`docs/archive/feature-proposals-0.8.x.md` B1（局域网通道，
> 原文「WiFi 通道」）、`任务继承.md`
> 用法：**决策已确认（2026-11-26）**；按 §10 分阶段实施——先落 `docs/protocol.md` + 向量（三同步原则），
> 再从 P1 Android 纯重构开始。
>
> **命名约定（本次统一）**：功能/通道一律称「局域网」；代码标识统一 `Lan`/`LAN`/`lan`
> （`LanServer`/`LanClient`/`LanAuth`/`LanDiscovery`/`LAN_INFO`/`lanPort` 等），不再使用 WiFi/Wifi/wifi。
> 仅在描述物理网络介质时保留「WiFi/以太网」；Android 平台权限 `ACCESS_WIFI_STATE` 保持原名。
>
> 前置状态：工作树含 0.31.0–0.36.0 未提交改动，动工前须按 `任务继承.md` §1 先拆分提交并合 main，
> 再从 main 拉 `feature/0.37.0-lan`。

---

## 0. 一句话目标

**PC 监听 TCP、手机主动连入，把同一条 SimpleTouch 会话从蓝牙 RFCOMM 升级为局域网直连**：
业务帧（触摸板/快捷键/文本/文件/音频/麦克风/剪贴板/任务栏/文件夹）原样跑在局域网上
（吞吐从实测 95 KB/s 提升到 MB/s 量级）；蓝牙保留为**地址发现、首次配对引导与兜底**。

帧格式、全部业务消息、上层功能零改动；协议仅新增 caps **bit15 LAN**、`LAN_INFO`/`LAN_INFO_REQ`
两条配置消息与 `BYE(5) TRANSPORT_SWITCH`；首次配对的**认证前导**属于 TCP 传输层（不进帧流），
用「配对码 → 设备令牌」换取长期信任状态。

**范围**：

- ✅ PC 监听 TCP（默认 47821），手机作为客户端连接；双方处于同一局域网。
- ✅ PC 用户自定义配对码；手机首次配对输入配对码，通过后双端保存 256-bit 设备令牌；
  后续自动连接不再输入配对码。PC 可查看/移除已配对设备。
- ✅ 地址发现（三轨）：**手机主动 UDP 广播发现附近 PC（新增，主路径）**；蓝牙会话内 PC 下发
  `LAN_INFO`（辅助/兜底）；手机手动输入 `IP[:端口]`（最后兜底）。
- ✅ PC 端连接方式可配（自动 / 仅蓝牙 / 仅局域网）；手机端局域网开关与自动连接可关。
- ✅ PC 侧双源仲裁（局域网优先、蓝牙兜底、局域网认证成功即关闭蓝牙会话）、局域网心跳、断开自动回退。
- ✅ Windows 防火墙一次性放行助手（TCP 47821 + UDP 47820，UAC 提权 `netsh` + 手动命令复制）。
- ❌ 不做：手机监听 TCP；mDNS/Bonjour 发现（用自研 UDP 广播，零外部依赖）；载荷加密
  （D4，0.37.0 先只做认证与令牌封装）；多手机同时在线；每手机独立配对码；iOS/macOS 端。

---

## 1. 背景与现状

### 1.1 与既有设计的关系

- `ITransport` 从 M0 起预留局域网新实现，PC 的 `ProtocolSession`/业务处理零改动；
  本次按用户决定改为 **PC 做 Server**：新增「已接受 socket 的 TCP 实现」接入 `ITransport`。
- Android 侧原本只有 `RfcommServer`（监听端）；本次新增 `LanClient`（连接端），
  与 RFCOMM 共同实现「一条已建立链路」的抽象，`SessionController` 只认链路、不认传输。
- B1 原设想「PC 侧监听端口 + 手机端 IP 发现」本次落地；原「蓝牙下发 PSK」方案废弃。

### 1.2 可复用的既有基础

| 既有能力 | 复用方式 |
| --- | --- |
| PC `ITransport` / `ProtocolSession` / `AgentHost` 业务处理 | 新增 `TcpTransport`（server-accepted）；握手/会话/事件 switch 零改动 |
| Android `RfcommServer`/`RfcommChannel` | 抽 `:core:transport` 的 `LinkConnection`/`LinkListener`/`LinkInputChannel`；RFCOMM/TCP 各实现 |
| 现有 HELLO→READY、PING/PONG | TCP 认证通过后原样握手；PING 复用为局域网心跳 |
| 蓝牙配对链路 | 作为 **地址发现** 与 **兜底传输**；PC 在蓝牙会话内发 `LAN_INFO` |
| 局域网广播（新增） | 手机 UDP 查询 / PC UDP 应答，仅用于发现候选 PC；不承载会话，认证仍在 TCP |
| 前台服务 / PC 托盘 / 连接页 | 复用 connectedDevice 保活与 UI 壳；新增卡片/弹层 |
| 自动化入口（`auto_*` / `--send` / `--ping`） | 手机新增 `auto_lan_pair`；PC 新增 `--transport`/`--lan-port`/`--pair-code` |

### 1.3 硬约束与新代价（相对原方案）

- **Windows 防火墙**：PC 监听端口必须放行入站（原「手机 Server」方案没有这一成本）。
  本方案提供 PC UI 的「添加防火墙规则（管理员）」助手与手动命令，首次启用需一次 UAC。
- **首次配对依赖用户操作**：PC 端读出地址+配对码，手机输入配对码；配对码不经网络明文传输。
- **同一局域网**：AP 隔离/访客网络/不同 VLAN 会失败 → 回退蓝牙。
- **PC Agent 必须在运行**：局域网服务随 AgentHost 启停（现有「启动连接」语义）。
- **Android 保活**：局域网客户端重连/心跳依赖前台服务；深度 Doze 建议加电池白名单。

---

## 2. 方案总览

```text
                    ┌─────────────────── 蓝牙（地址发现 / 兜底）───────────────────┐
┌──────── PC（TCP Server）────────┐   RFCOMM（PC 为 Client，沿用现状）   ┌──── 手机（TCP Client）────┐
│ AgentHost                       │  HELLO / READY（双向）               │ SessionController          │
│  ├ LanServer :47821            │←───────────────────────────────────→│  ├ 蓝牙监听（常驻）         │
│  │   accept → 认证 → 会话        │  LAN_INFO（地址/端口/pcId/名称）     │  ├ LanClient（主动连接）   │
│  ├ 蓝牙 Client（可暂停）          │───────────────────────────────────→│  └ 配对/令牌/自动连接        │
│  └ 双源会话仲裁（局域网优先）       │  LAN_INFO_REQ（手机请求刷新）        │                            │
│                                 │←───────────────────────────────────│                            │
└─────────────────────────────────┘                                      └────────────────────────────┘
                 ▲                                                                    │
                 │                       ┌────────局域网直连（主通道）────────┐          │
                 └────────────────────── │ TCP 47821（PC Server）             │←─────────┘
                                         │ STL1 认证前导（令牌/配对码）         │
                                         │ HELLO→READY→业务帧（原样）          │
                                         └────────────────────────────────────┘
```

**主动发现（手机发起；D9/D10 已确认）**

- 触发：**「发现附近 PC」面板打开、配对/连接失败重试、以及后台周期扫描（默认 60 s，可关闭）**；
  向当前 WiFi/以太网子网广播地址 + `255.255.255.255` 发送 **UDP 查询（47820）**，监听约 1.2 s 收集应答。
- PC 的 `LanDiscoveryResponder`（随局域网服务启停，可单独关闭）单播应答：机器名、应答源 IP:TCP 端口、
  pcId、flags（监听中/可配对/该手机已配对）。
- 手机按 pcId 去重；结果用于：面板列表、已配对 PC 的地址/端口刷新、**无会话时**自动尝试局域网连接。
- 周期扫描**不会改变已建立的连接方式**（D3）；发现被防火墙/AP 隔离阻断时回落到蓝牙 `LAN_INFO`
  或手动输入地址。

**连接策略（D3，已确认）**

- **启动且未连接**：有已配对 PC → 先尝试局域网（缓存地址 + 发现结果，**局域网优先**）；
  同时进入蓝牙监听等待 PC 连接（蓝牙为 PC→手机方向，手机不能主动发起 RFCOMM）。
 局域网尝试窗口（约 6 s）内到达的蓝牙连接先拒绝（PC 自动退避重试），窗口结束仍无局域网才接受蓝牙。
- **连接成功后**：保存当前连接方式（`lastTransport`），**不再自动切换**；只响应手动切换。
- **断线**：同方式优先重连（局域网按 2/4/8/15/30 s 退避；蓝牙等待 PC 重连）；
 局域网多次失败（约 15 s 窗口）后接受蓝牙兜底；一旦蓝牙兜底成功，不再自动切回局域网。
- **周期发现**：仅更新地址/列表，不会把已建立的蓝牙会话切到局域网。
- **手动切换**：手机点「切换到局域网」→ 连接 → PC 顶替蓝牙会话；有音频/麦克风/文件互传时先二次确认。

**核心流程（PC「自动」模式 + 手机启动连接）**

1. **PC 启动 Agent**：`LanServer` 监听（若启用）；UDP 发现应答器启动（若启用）；蓝牙客户端循环连接手机（发现与兜底）。
2. **手机启动且未连接**：有已配对 PC → 先尝试局域网（局域网优先）；失败后进入蓝牙监听，等待 PC 的蓝牙连接。
3. **蓝牙握手后**：PC 向手机发 `LAN_INFO`（本机局域网 IPv4 列表、端口、pcId、机器名、是否监听/可配对）。
4. **手机**：已有令牌且自动连接 →局域网尝试（成功即保存 `lan`）；无令牌 → 面板「发现/配对」输入配对码 → 保存令牌；
   无蓝牙时用主动发现或手动地址；配对成功后该局域网链路成为会话（PC 顶替蓝牙）。
5. **连接成功后固定方式**：不再自动切换；需要局域网时由用户点「切换到局域网」。
6. **局域网断开**：心跳 15 s 内发现 → 同方式重试 → 失败后接受蓝牙兜底（PC 恢复蓝牙连接）；不回切。

**手动切换**：手机在蓝牙会话中点「切换到局域网」→ 尝试连接 → 成功后 PC 顶替蓝牙会话
（若音频/麦克风/文件互传进行中，手机先二次确认，切换会中断这些流）。

---

## 3. 核心决策

| # | 决策 | 结论（已确认） | 备选 | 说明 |
| --- | --- | --- | --- | --- |
| **D1** | TCP 角色 | ✅ **用户已确认：PC = TCP Server，手机 = TCP Client** | 手机 Server（原稿） | 代价是 Windows 防火墙与 PC 端口暴露；收益是 PC 作为固定监听端，手机重连/换网络后仍能直接找到它；本次按此实施 |
| **D2** | 首次配对与信任 | ✅ **用户已确认：PC 自定义配对码 → 手机首次输入 → 双端保存设备令牌** | 蓝牙下发 PSK（原稿） | 令牌为 32B 随机数，后续 HMAC 认证；配对码不落网络明文（PBKDF2 证明）；PC 可移除设备 |
| **D3** | 自动连接/切换策略 | ✅ **已确认：启动且未连接时自动尝试——局域网优先（手机主动发起局域网连接）+ 蓝牙监听等待 PC 连接；连接成功后保存当前方式，不再自动切换（仅手动）；断线同方式优先，多次失败接受蓝牙兜底** | 仅手动连接；常驻并发双链路 | 局域网优先保证首连质量；连上后不切换避免打断音频/文件；蓝牙兜底保留；周期发现只更新地址不换通道 |
| **D4** | 载荷加密 | ✅ **已确认：仅认证 + 令牌封装，业务帧保持明文**（依赖 WPA2/WPA3；开放网络建议「仅蓝牙」） | 本次加 AES-256-GCM 记录层 | 认证阻断局域网陌生人注入；加密可后续以认证前导 `ver=2` 平滑加，不再改消息层 |
| **D5** | 默认开关 | ✅ **已确认：PC 局域网服务默认启用（首次自动生成 8 位配对码）+ 手机自动连接默认开**；两端均可关闭 | 默认关闭需手动启用 | 开箱可用；端口有配对码+令牌保护；PC UI 显示状态与防火墙助手 |
| **D6** | 配对码规格 | ✅ **已确认：6–32 位 ASCII 字母/数字（区分大小写），默认随机 8 位**；用户可在 PC 设置中自定义；改码不影响已发令牌 | 固定 6 位数字 | ASCII 避免双端编码差异；PBKDF2+限流降低暴力风险；用户可改更长 |
| **D7** | 版本/兼容 | ✅ **已确认：协议 v1.12 additive；版本 0.37.0（独立分支/tag）** | 并入 1.0.0 + HID | 与 0.31–0.36 的未提交工作解耦；独立 tag 便于回滚 |
| **D8** | 首次配对是否需要 PC 端二次确认弹窗 | ✅ **已确认：不弹**——手机输入正确配对码即视为 PC 端授权；PC 记录/日志/通知「新设备已配对」，可在列表移除 | PC 弹窗「允许此设备？」 | 减少一次交互；配对码即授权；PC 设备簿可撤销 |
| **D9** | 地址发现 | ✅ **已确认：手机主动 UDP 广播发现（47820）为主 + 蓝牙 `LAN_INFO` + 手动 `IP[:端口]` 兜底；不做 mDNS** | 仅蓝牙+手动（v1.1） | 手机无需蓝牙即可发现附近 PC；UDP 应答仅作候选，认证仍在 TCP；PC 需多一条 UDP 防火墙规则 |
| **D10** | 发现默认与范围 | ✅ **已确认：PC 发现服务默认开（随局域网服务，可单独关）；手机默认常驻周期扫描（60 s，可关）+ 面板/失败即时扫描** | 仅按需扫描 | 发现更及时；周期扫描只在 `lanClientEnabled && listening` 时进行，只更新地址/列表，不改变已建立的连接方式 |

> **以上 D1–D10 已于 2026-11-26 由用户逐项确认**；实施中如需变更，先改本节并记录日期，再动代码。

---

## 4. 协议设计（v1.12，additive）

> 实施 P0 时先改 `docs/protocol.md` 与 `docs/protocol/test-vectors.json`（三同步原则）。
> 主版本 `PROTOCOL_VERSION` 仍为 1；旧端忽略未知 caps/type。

### 4.1 caps 位

| bit | 名称 | 值 | 语义 |
| --- | --- | --- | --- |
| 15 | LAN | `0x8000` | 支持局域网(TCP) 通道：**PC = 可提供 TCP 监听**；**手机 = 具备 TCP 客户端与配对能力**。静态位；当前是否可用由 `LAN_INFO.flags` 动态告知。 |

### 4.2 新增消息（走既有帧流；蓝牙/局域网会话内均可能出现，仅蓝牙方向有意义）

| type | 名称 | 方向 | payload | 说明 |
| --- | --- | --- | --- | --- |
| 0x51 | LAN_INFO | PC→手机 | 21 + nameLen + 4×n | PC 的局域网端点与配对状态（用于地址发现与 UI） |
| 0x52 | LAN_INFO_REQ | 手机→PC | 0 | 请求刷新 `LAN_INFO` |
| — | BYE(5) | 双向 | 1 | `TRANSPORT_SWITCH`：PC 切到局域网时关闭蓝牙会话的语义 |

**LAN_INFO**：

```text
[flags:u8][port:u16][pcId:16B][nameLen:u8][name:UTF-8][addrCount:u8][ipv4:4B × n]
```

- flags bit0 = `LISTENING`（PC 的局域网服务已绑定端口）；bit1 = `PAIRING_ENABLED`（配对码已设置）；
  其余位保留必须为 0。
- port：PC 的 TCP 监听端口（`LISTENING=0` 时为 0）；默认 47821。
- pcId：PC 的稳定随机 16B 身份（首启生成并持久化；设置重置后变化 → 手机视为新 PC）。
- name：PC 机器名（UTF-8，≤64B，按码点截断），用于手机 UI 与配对确认。
- addrCount：PC 的局域网 IPv4 个数 0..4；排除回环/169.254/VPN；按「WiFi/以太网优先」排序。
- 触发：蓝牙握手完成后（若对端声明 LAN）；收到 `LAN_INFO_REQ`；PC 地址/端口/监听状态变化且蓝牙会话存在时。

**LAN_INFO_REQ**：空载荷。

### 4.3 TCP 认证前导（传输层，不进帧流）

PC Server 接受连接后、任何 SimpleTouch 帧之前；**不发送配对码明文**。

**① ServerHello（S→C）**

```text
"STL1"(4B) | ver:u8=1 | flags:u8 | pcId:16B | nonceS:16B | nameLen:u8 | name:UTF-8
flags bit0 = PAIRING_ENABLED（PC 已设置配对码）
```

**② ClientAuth（C→S）**

```text
"STL1"(4B) | mode:u8 | nonceC:16B | deviceId:16B | nameLen:u8 | name:UTF-8 | proof:32B
mode: 1 = 令牌认证；2 = 配对
令牌: proof = HMAC-SHA256(token, "ST-AUTH-C" || nonceS || nonceC || deviceId)
配对: pairKey = PBKDF2-HMAC-SHA256(UTF8(code), salt = nonceS || nonceC, iterations = 120000, 32B)
      proof = HMAC-SHA256(pairKey, "ST-PAIR-C" || nonceS || nonceC || deviceId)
```

**③ ServerResult（S→C）**

成功：

```text
"STL1"(4B) | flags:u8 | proofS:32B | [配对时] gcmNonce:12B | wrappedToken:48B
令牌: proofS = HMAC-SHA256(token, "ST-AUTH-S" || nonceS || nonceC || deviceId)
配对: proofS = HMAC-SHA256(pairKey, "ST-PAIR-S" || nonceS || nonceC || deviceId)
flags bit0 = TOKEN_ISSUED（仅配对成功）
wrappedToken = AES-256-GCM(
    key  = HMAC-SHA256(pairKey, "ST-TOKEN-KEY" || nonceS || nonceC),  // 32B
    iv   = gcmNonce(12B),
    aad  = "ST-TOKEN" || pcId || deviceId || nonceS || nonceC,
    pt   = token(32B))  // 输出 32B 密文 + 16B tag
```

失败：

```text
"STL0"(4B) | code:u8    // 随后关闭连接
code: 1=认证失败（未知设备/令牌不匹配/配对码错误）
      2=配对未启用（PC 未设置配对码）
      3=配对尝试过多（限流）
      4=PC 忙（已有其他手机的会话）
      5=协议/版本错误
```

- **双端互认证**：手机拒绝伪造服务端（令牌 proofS / 配对 proofS 不通过即断开）；PC 拒绝无凭证客户端。
- **令牌不落网络明文**：配对成功后用配对码派生密钥 AES-GCM 封装；令牌 32B 随机，后续 HMAC 认证。
- **身份绑定**：令牌绑定 `pcId + deviceId`；手机对已配对 PC 先校验 ServerHello 的 `pcId`，不一致则
  不发送令牌证明，提示重新配对。
- **nonce**：两端各 16B，每次连接新生成（Java `SecureRandom` / .NET `RandomNumberGenerator`），防重放。
- **固定时间比较**：`MessageDigest.isEqual` / `CryptographicOperations.FixedTimeEquals`。
- **限流**：配对失败按 deviceId + 来源 IP 计数，5 次/10 min → 锁 10 min（code 3）；并发认证 ≤2。
- **超时**：连接 2 s、整个前导 5 s（含 PBKDF2 ~百 ms 级）；失败即关，PC 记原因，手机按错误码提示。
- **配对码不落日志**：PC 日志只记 `pairCode=****`；控制台/UI 本地显示供用户输入。
- `ver=1` 为后续加密协商（D4 若启用）预留；未知版本断开。
- PBKDF2 使用 ASCII 配对码（避免 JCE/.NET 的字符编码差异）；配对码校验见 D6。

### 4.4 BYE 原因

| 值 | 名称 | 语义 |
| --- | --- | --- |
| 0–4 | 既有 | NORMAL / APP_CLOSING / SESSION_REPLACED / VERSION_MISMATCH / PROTOCOL_ERROR |
| 5 | TRANSPORT_SWITCH | PC 因局域网会话建立而关闭蓝牙会话；手机不当作异常断开 |

### 4.5 双端持久化字段

**PC `config/settings.json`**（新增；旧文件缺键零扰动）：

```json
"connectionMode": "auto",          // auto | bt | lan
"lanServerEnabled": true,
"lanDiscoveryEnabled": true,      // UDP 47820 发现应答（随局域网服务启停；可单独关）
"lanPort": 47821,
"lanPairCode": "AB12CD34",        // 用户自定义；空=未启用配对（首次加载自动生成 8 位并落盘）
"lanPcId": "hex32",               // 16B 随机，首启生成
"lanPairedDevices": [
  { "deviceId": "hex32", "name": "Xiaomi Pad 5 Pro",
    "token": "base64 32B", "pairedAt": 0, "lastSeenAt": 0 }
]
```

> ⚠ `AgentSettings.Save` 是手写固定键集（经验 #63），读写两处必须同时加字段。
> 已配对设备上限 8，满时按 `lastSeenAt` LRU 淘汰并记日志。

**Android `settings.json`（v4 可加性，不 bump）**：

```json
"lanClientEnabled": true,
"lanAutoConnect": true,
"lanDiscoveryPeriodic": true,     // 后台每 60 s 扫描附近 PC；可关
"lanDeviceId": "hex32",           // 16B 随机，首用生成；PC 侧设备身份
"lastPcId": "hex32",
"lanPairs": [
  { "pcId": "hex32", "name": "DESKTOP-X",
    "addresses": ["192.168.1.10"], "port": 47821,
    "token": "base64 32B", "lastTransport": "lan", "lastUsedAt": 0 }
]
```

缺失 → 默认（true/true/true/空）；畸形 pair 跳过；上限 4 个 PC（LRU 淘汰）。
`lastTransport` = 上次成功连接方式（`lan`/`bt`），用于断线同方式优先与 UI 展示；启动仍局域网优先。
令牌/配对码均为明文存 app 私有目录/PC 配置目录（与蓝牙配对信任同级；D4 明示）。

### 4.6 兼容矩阵

| PC | 手机 | 结果 |
| --- | --- | --- |
| 新（LAN） | 新（LAN） | 蓝牙发现 → 配对 →局域网；可纯局域网手动配对 |
| 新 | 旧（无 LAN 位） | PC 不发 LAN_INFO；旧手机蓝牙照常；PC 的局域网服务空转（认证保护） |
| 旧（无 LAN 位） | 新 | 无 LAN_INFO；手机不能配对旧 PC（旧端无服务）；蓝牙照常 |
| 旧 | 旧 | 零变化 |

旧端收到 `LAN_INFO/LAN_INFO_REQ` 按未知 type 丢弃；手机不会对旧 PC 主动配对。
`BYE(5)` 对旧手机等同普通断开（仅日志差异）。

### 4.7局域网主动发现（UDP，非帧流）

**端口**：UDP **47820**（与 TCP 47821 分开）；仅 IPv4；不进入 `FrameCodec`。

**查询（手机 → 广播）**：

```text
"STD1"(4B) | ver:u8=1 | type:u8=1 | deviceId:16B | nameLen:u8 | name:UTF-8(≤64B)
```

**应答（PC → 单播）**：

```text
"STD1"(4B) | ver:u8=1 | type:u8=2 | pcId:16B | tcpPort:u16 | flags:u8 | nameLen:u8 | name:UTF-8(≤64B)
```

- flags bit0 `LISTENING`（TCP 服务已绑定）；bit1 `PAIRING_ENABLED`（配对码已设置）；
  bit2 `CLIENT_KNOWN`（PC 设备簿中存在查询里的 deviceId）；其余保留必须为 0。
- 应答的**源 IP 即 PC 可达地址**，TCP 端口取 `tcpPort`——手机显示 `源IP:tcpPort`。
- **广播目标**：手机对每个 WiFi/以太网网络计算 IPv4 子网广播地址，并额外发 `255.255.255.255`；
  用 `Network.bindSocket` 把 socket 绑定到对应网络（避免走蜂窝）。同一 socket 在 1.2 s 窗口内收应答。
- **时序**：手机发查询 → PC 随机延迟 0–120 ms 单播应答（避免多 PC 同时回包）→ 手机按 pcId 去重
  （多网卡/多次应答取首个），忽略 magic/版本/长度非法包。
- **限流**：PC 每来源 IP ≤5 次/s、全局 ≤50 次/s；无效包静默丢弃；应答不放大（包长与请求相近）。
- **触发**：手机默认**常驻周期扫描（60 s，`lanDiscoveryPeriodic` 可关）** + 「发现附近 PC」面板打开 +
  配对/连接失败重试时即时扫描；周期扫描只在 `lanClientEnabled && listening` 时进行，
  **只更新地址/列表，不改变已建立的连接方式**。PC 应答器随局域网服务启停；`lanDiscoveryEnabled=false`
  时不应答（仍可蓝牙/手动连接）。
- **安全**：发现层**不认证**，应答可伪造——它只负责把候选加入列表；配对码证明、设备令牌、
  会话认证全部在 TCP 前导完成。发现包不含配对码/令牌；查询含 deviceId（随机假名）与机型名，
  应答含机器名/pcId/端口，均为局域网可见信息；PC 可关闭发现。
- **兼容**：旧端无 UDP 发现；手机发现不到旧 PC 时仍可走蓝牙/手动（旧 PC 无局域网服务，实际也无法局域网连接）。
- **文档/向量**：`docs/protocol.md` §1.2；`docs/protocol/lan-discovery-vectors.json`
  （查询/应答、flags 组合、UTF-8 名称、畸形/截断样本）。

---

## 5. Android 端设计（TCP Client）

### 5.1 模块与抽象

新增 **`:core:transport`（纯 Kotlin，零 Android 依赖）**：

```kotlin
enum class LinkKind { BLUETOOTH, LAN }

interface LinkConnection {            // 一条已建立的会话链路
    val kind: LinkKind
    val peerLabel: String
    fun send(message: StMessage)      // 阻塞写、线程安全（沿用背压语义）
    fun close()
}

interface LinkListener {
    fun onLinkEstablished(link: LinkConnection): Boolean    // false=拒绝
    fun onFrame(link: LinkConnection, seq: Int, message: StMessage)
    fun onLinkClosed(link: LinkConnection, error: Exception?)
    fun onTransportFailed(kind: LinkKind, error: Exception) // 监听失败/连接失败
}

class LinkInputChannel(link: LinkConnection, cap: Capabilities) : InputChannel
```

- `LinkInputChannel` = 现 `RfcommChannel` 平移（16 ms 移动/轴值合并、单消费者按序、点按 45 ms 间隙、
  TEXT/CLIPBOARD_SET 码点分帧），构造参数改为 `LinkConnection`。
- **`:core:bluetooth`**：`RfcommServer` 实现 `LinkListener`，每个 accept 建 `RfcommLink`
  （自带 txSeq/写锁/close）；`RfcommServerListener`、`RfcommChannel.kt` 退役。
- **`:core:net`（新 Android library）**：`LanClient`（连接 + 认证前导 + `LanLink`）、
  `LanAuth`（令牌/配对证明、PBKDF2、AES-GCM 解封装）、`LanAddress` 解析/校验工具、
  **`LanDiscovery`（UDP 查询/应答编解码 + 子网广播地址计算，纯函数）+ `LanDiscoveryClient`
  （DatagramSocket/Network.bindSocket/1.2 s 收集窗口，Context 仅在此层）**。
- **`:app`**：`LanController`（配对簿/自动连接/退避/切换/主动发现/错误映射，注入 SettingsStore 与日志）+
  `SessionController` 双源仲裁 + UI。`LanServer` 不需要（手机是 Client），
  但 `LanClient`/`LanAuth`/`LanDiscovery` 均为纯 JVM 可测（loopback/编解码）。

### 5.2 `SessionController` 双源仲裁

```
start()
├─ btServer.start()                    既有 RFCOMM 监听（退避重听保留）
└─ lan.start()                        settings.lanClientEnabled && autoConnect/有配对
stop() 关闭两者 + activeLink
```

- **单会话不变量**：`activeLink` 唯一；`LinkInputChannel` 与所有 controller 的 `send` lambda
  统一读 `activeLink`，杜绝双发。
- **局域网链路建立**（手机自己发起，已认证）：
  - 无会话 → 直接接受；
  - 当前是蓝牙 → **接受局域网并把它设为 active**，旧蓝牙链路先不主动关（等 PC 的 `BYE(5)`；
    2 s 内未关闭则由手机关闭）；旧链路的 `onLinkClosed` 因身份不符**不清局域网状态**。
  - 当前是局域网（重连）→ 关闭旧局域网、接受新链路。
- **蓝牙链路建立**（PC 连入）：仅当无局域网会话**且不在「局域网优先/同方式重连」窗口**时接受；
  窗口内收到蓝牙连接 → `onLinkEstablished` 返回 false（关闭并日志，PC 自动退避重试）；
 局域网会话中/窗口结束前一律拒绝。
- **窗口**（D3）：
  - **启动**：有已配对 PC 且 `lanClientEnabled && lanAutoConnect` →局域网尝试窗口约 6 s
    （无配对/自动连接关则不等）；窗口结束才接受蓝牙。
  - **局域网断线**：同方式重试窗口约 15 s（3 次）；仍失败 → 允许蓝牙兜底。
  - 窗口状态由 `LanController` 暴露（`deferBluetoothUntil`），`SessionController` 只做门禁。
- **`onFrame(link, …)`**：PONG 等回包按收到的 link 回复；非 active 旧链路的帧只处理 `BYE(5)`
  与关闭，不转发业务。
- **`BYE(5)`**：记「PC 切换通道」，不把蓝牙断开当异常；若当前已是局域网则忽略。
- **状态/UI**：`status` 仍为 `已连接: <name>`；新增独立 `transport`（`局域网`/`蓝牙`/null），
  不拼进 status，避免现有 UI `removePrefix` 与 androidTest 断言回归。

### 5.3 `LanController`：配对簿、自动连接与切换

**配对簿**（来自 SettingsStore `lanPairs`）：

- 每个 PC 项：pcId、名称、地址列表、端口、令牌、最近使用时间。
- 上限 4；新增满时 LRU 淘汰；「忘记此 PC」删除令牌与地址（若为当前会话则断开）。

**连接策略**（D3 已确认）：

1. **启动且未连接**：若 `lanClientEnabled && lanAutoConnect` 且有配对 PC → **局域网优先**尝试：
   地址逐个（连接 2 s + 认证 5 s），窗口约 6 s；成功 → `lastTransport=lan`、进入会话、停止尝试；
   失败 → 进入蓝牙监听窗口（接受 PC 的 RFCOMM 连接；PC 自动退避重试）。
   - 手机**不能主动发起 RFCOMM**（蓝牙方向仍是 PC→手机）；「自动尝试蓝牙」= 保持监听等待 PC 连接。
   - 缓存地址连续失败 2 轮 → 触发一次主动发现刷新地址后重试。
2. **连接成功后**：保存 `lastTransport`（lan/bt）；**不再自动切换**；周期发现只更新地址/列表；
   仅响应用户点「切换到局域网」。
3. **断线**：
   - **局域网断**：同方式优先——按 2/4/8/15/30 s 退避重试局域网；约 15 s 窗口（3 次）失败后允许
     蓝牙兜底；一旦蓝牙兜底成功，不再自动切回局域网（手动切换除外）。
   - **蓝牙断**：等待 PC 重连（PC 的蓝牙循环）；不主动改局域网（手动切换除外）。
4. **配对成功后**：保存令牌；若该链路已建立则直接使用；后续启动按上述启动策略。

**主动发现**（D9/D10 已确认）：

```
LanDiscoveryClient.discover(timeoutMs = 1200):
  对每个 WiFi/以太网 Network：
    LinkProperties → 每个 IPv4 LinkAddress 计算子网广播地址；再加 255.255.255.255
    DatagramSocket.broadcast=true；Network.bindSocket(socket)
    发送查询 [STD1 ver1 type1 deviceId name]；同一 socket 收集应答
  合并所有网络应答 → 按 pcId 去重 → List<DiscoveredPc>(name, sourceIp, tcpPort, flags)
```

- 触发：**常驻周期 60 s（`lanDiscoveryPeriodic`，可关）** + 面板打开 + 配对/连接失败重试 +
  缓存地址失败 2 轮；仅在 `lanClientEnabled && listening` 时运行。
- **已配对 pcId** 的发现结果 → 刷新该配对的 `addresses/port/name`（发现的新地址优先）；
  若**当前无会话** → 可用新地址自动尝试局域网（仍属「未连接」，不算切换）；
  若已有会话 → **只更新地址/列表，不改变当前连接方式**。
- **蓝牙会话收到 `LAN_INFO`**：同上述「发现结果」处理——更新该 PC 的地址/端口/pcId；
  已有会话时不自动切换，仅提供「切换到局域网」入口（D3）。
- `flags.CLIENT_KNOWN=false` → 标记「PC 已无此配对，需重新配对」。
- 未配对结果 → 面板展示「配对」；`PAIRING_ENABLED=false` → 配对入口禁用并提示 PC 未启用配对。
- 周期扫描耗电/广播：仅在听服务期间；Doze 下可能被延迟（E2E 记录）。

**首次配对**（D2）：

```
用户：连接页「局域网直连」→「配对新 PC」（或点 BT 发现的 PC）
     → 弹层：PC 地址（IP[:端口]，可预填 LAN_INFO 的地址）、配对码（掩码输入）
     → 「连接并保存」
LanController：暂停自动循环 → LanClient.connect(地址, mode=配对, code)
     成功：ServerHello.pcId/name + 令牌（AES-GCM 解封装）
          → SettingsStore 保存 {pcId, name, addresses, port, token}
          → Toast「配对成功，后续启动将自动连接」→ 该链路成为会话（PC 已顶替蓝牙）
     失败：code 1/2/3/4 → 对应文案（配对码错误/PC 未启用/尝试过多/PC 正忙）
```

**错误与状态**：

- `code=1`（令牌失效/PC 已移除设备）→ 标记该配对「需重新配对」，UI 提示输入配对码。
- `pcId` 与已配对项不一致 → 视为不同 PC，不得发送令牌证明；提示重新配对或忘记旧项。
- **无会话时**地址不可达 → 退避重试 + 主动发现刷新地址；**已有会话时不再重试/切换**（D3），
  UI 只提供手动「切换到局域网」。

**切换**（仅手动）：`switchToLan()` → 确认（如有音频/麦克风/文件互传）→ 暂停周期重试 →
连接（令牌）→ 成功后 `SessionController` 接受并设为 active；PC 端顶替蓝牙。

### 5.4 监听/心跳/权限

- 局域网客户端不监听端口；`LanClient` 连接成功后的 `LanLink` 进入会话。
- **心跳（仅局域网）**：手机每 5 s 发 `PING(nowMs)`；收到任意入站帧刷新 `lastInboundAt`；
  >15 s 无入站 → 关闭链路，回退/重试。PC 侧同样每 5 s 发 PING；双方自动回 PONG。
- **前台服务**：仍 `connectedDevice`；通知文案追加当前通道（`·局域网` / `· 蓝牙`）。
- **权限（Manifest 新增，普通权限）**：
  ```xml
  <uses-permission android:name="android.permission.INTERNET" />
  <uses-permission android:name="android.permission.ACCESS_NETWORK_STATE" />
  ```
  `ACCESS_NETWORK_STATE` 仅用于 UI 判断局域网是否可用；不需要 `ACCESS_WIFI_STATE`/位置权限。
- 前台服务/省电：沿用既有白名单引导；E2E 测息屏 15 s。

### 5.5 连接页 UI（不新增抽屉页）

「状态主卡」下新增 `局域网直连` 卡（`MiCard`/`MiRow`）：

| 行 | 内容 |
| --- | --- |
| 状态 | `已连接 · DESKTOP-X（局域网）` / `已连接 · DESKTOP-X（蓝牙）` / `已配对 · DESKTOP-X · 点击连接` / `发现「DESKTOP-X」· 去配对` / `局域网未开启` / `未配对` |
| 开关 | `允许局域网连接`（`lanClientEnabled`，关闭即断开局域网、停自动连接与周期发现） |
| 开关 | `自动连接`（`lanAutoConnect`） |
| 开关 | `后台发现`（`lanDiscoveryPeriodic`，默认开，每 60 s 扫描；面板内显示「上次发现: N 秒前 / N 台」） |
| 操作 | **`发现附近 PC`** / `配对新 PC` / `切换到局域网`（蓝牙会话中可用）/ `管理已配对 PC` |
| 提示 | `首次配对请输入 PC 端显示的配对码；配对后自动保存，后续启动优先局域网、失败再等蓝牙。` |

- **发现弹层**：打开即扫描（1.2 s，进度指示）；列表行 = 名称 + `源IP:tcpPort` +
  `已配对`/`未配对` 徽标 + 动作（`连接`/`配对`）；已配对且 `CLIENT_KNOWN` 可直接连接；
  空态文案「未发现 PC：确认同一局域网、PC 已启动、防火墙/AP 隔离」；底部「手动输入地址」入口；
  提供刷新按钮；关闭弹层即取消**本次**扫描（后台周期扫描仍按开关运行）。
- 配对弹层：地址（`IP[:端口]`，预填发现结果/蓝牙 `LAN_INFO` 的地址）、配对码（掩码 + 显示切换）、
  「连接并保存」；错误文案按 §4.3 code 映射。
- 「管理已配对 PC」弹层：列表（名称/地址/上次连接方式/最近使用）、点按设为当前、忘记此 PC。
- 组件抽成 `LanCardState`/`LanDiscoverySheetState` 数据类参数化的纯 Composable，androidTest 可断言状态。
- 状态主卡副标题追加 `·局域网`/`· 蓝牙`；连接时长逻辑不变。
- 运行日志：`局域网连接 192.168.1.10:47821`、`配对成功（pcId=…）`、`配对失败 code=…`、
  `局域网认证失败`、`局域网心跳超时`、`PC 切换通道`、`周期发现 N 台 PC`、`局域网优先窗口…`。

### 5.6 自动化入口

- `adb shell am start … -e auto_lan_pair "192.168.1.10:47821|AB12CD34"`：启动后自动配对并保存
  （E2E 用；失败写日志）；已有令牌时 `-e auto_lan true` 直接自动连接。
- 既有 `auto_touchpad/auto_send/auto_audio/auto_mic` 无需改动：它们走 `activeLink`，
 局域网会话下自然生效。

---

## 6. PC 端设计（TCP Server）

### 6.1 分层与新增类

| 项目 | 新增 | 职责 |
| --- | --- | --- |
| `SimpleTouch.Agent.Core` | `Net/LanServer.cs` | `TcpListener`（0.0.0.0:port）accept 循环；每连接认证前导；限流；认证成功回调 `LinkHandle`；状态/错误 |
| | `Net/TcpTransport.cs` | `ITransport` 的 **server-accepted** 实现：`NetworkStream` 读写、NoDelay、单写锁、读循环复用既有 `FrameReader`（Stream 版）；`ConnectAsync` no-op |
| | `Net/LanAuth.cs` | 服务端令牌/配对校验、PBKDF2、AES-GCM 封装、错误码；纯函数 + 向量可测 |
| | `Net/LanDeviceBook.cs` | 已配对设备（deviceId→token/name/时间）读写/上限/移除；由 AgentSettings 落盘 |
| | `Net/LanAddresses.cs` | 本机局域网 IPv4 枚举/排序（WiFi/以太网优先，排除回环/APIPA/VPN） |
| | `Net/LanInfo.cs` | `LAN_INFO`/`LAN_INFO_REQ` 消息模型与序列化 |
| | `Net/SessionArbiter.cs` | 单会话 +局域网优先/蓝牙暂停/同设备替换/异设备拒绝（纯逻辑，单测重点） |
| | `Net/PairingCode.cs` | 配对码生成/校验（6–32 ASCII，默认 8 位随机） |
| | **`Net/LanDiscoveryResponder.cs`** | UDP 47820 查询应答：解析 deviceId、查设备簿、回 pcId/端口/flags/名称；随机延迟与限流；随局域网服务启停 |
| `SimpleTouch.Agent.Platform.Windows` | `WindowsFirewall.cs` | `netsh` 添加/查询/删除规则（**TCP 47821 + UDP 47820 两条**）；UAC 提权（`runas`）；手动命令文本 |
| `SimpleTouch.Agent.Host` | `AgentHost` 改造 | 局域网/蓝牙双源会话循环、仲裁、`LAN_INFO` 下发、心跳、设备簿/配对码/发现开关 API、状态事件 |
| `SimpleTouch.Agent` CLI | 参数 | `--transport auto|bt|lan`、`--lan-port <n>`、`--pair-code <code>`、`--no-lan-discovery`、`--list-lan-devices`、`--remove-lan-device <deviceId>`、`--forget-lan` |
| `SimpleTouch.Agent.Ui` | 连接页/VM | 局域网直连卡片（开关/发现开关/端口/配对码/地址/防火墙/设备簿/状态）、模式下拉、命令 |
| `SimpleTouch.Agent.Tests` | 新测试 | 认证向量、服务端 loopback、限流、设备簿、地址排序、发现应答/编解码/限流、仲裁、设置兼容 |

- `ITransport` **不改**（现有测试零扰动）；`LinkHandle(ITransport, TransportKind, deviceId, description)`
  作为会话来源标识。
- 局域网服务端在 `AgentHost` 启动时创建并绑定；`TcpTransport` 由 `LanServer` 在认证成功后创建，
  交给 AgentHost 会话循环。`ProtocolSession`/业务 switch 零改动。

### 6.2 `LanServer` 与认证

- `TcpListener` 绑定 `IPAddress.Any:port`；`accept` 后每连接：
  读取 ServerHello/ClientAuth（超时 5 s）→ 查设备簿/配对码 → 失败回 `STL0+code` 关闭；
  成功回 `STL1`（配对时含封装令牌）→ 创建 `TcpTransport` → `AgentHost` 会话。
- 并发认证 ≤2（信号量）；活动会话判定由 `SessionArbiter` 提供：
  - 已有其他 deviceId 的会话 → 回 code 4（忙）；
  - 同一 deviceId 重连 → 允许（AgentHost 会顶替旧会话，解决半开连接）。
- 配对成功：生成 32B 令牌，写入设备簿（加锁、落盘），回封装令牌；日志记设备名/deviceId 短哈希，
  不记令牌/配对码。
- 限流：配对失败 5 次/10 min → 10 min（code 3）；认证失败记 IP/deviceId 短哈希。
- 端口/绑定失败 → 状态事件（UI 显示「端口被占用」，建议改端口）；蓝牙不受影响。
- `LanInfo` 组装：flags+port+pcId+name+addresses；蓝牙会话内由 AgentHost 下发。

### 6.3 `LanDiscoveryResponder`（UDP 47820）

- `UdpClient` 绑定 `IPAddress.Any:47820`；接收循环解析查询
  `[STD1 ver1 type1 deviceId nameLen name]`；按 `deviceId` 查设备簿得 `CLIENT_KNOWN`；
  组装应答 `[STD1 ver1 type2 pcId tcpPort flags nameLen name]`，随机延迟 0–120 ms 后单播回源地址。
- flags = `LISTENING`（TCP 服务已绑定）| `PAIRING_ENABLED`（配对码非空）| `CLIENT_KNOWN`。
- 限流：每来源 IP ≤5 次/s、全局 ≤50 次/s；magic/版本/长度非法静默丢弃；不记录全量日志
  （仅首次/变化时记 `发现查询 ← IP → 已应答`）。
- 生命周期：随局域网服务启停；`lanDiscoveryEnabled=false` 时关闭 socket（PC 仍可被蓝牙/手动连接）。
- 手机默认每 60 s 周期查询会持续产生轻量请求；应答按「首次/变化」记日志，限流保证不刷屏。
- 端口冲突/绑定失败 → 状态事件（不影响 TCP 服务）；防火墙需 UDP 规则（§6.5）。

### 6.4 `AgentHost` 双源会话状态机

```text
RunAsync:
  lanServer.start()  if mode != bt && lanServerEnabled
  discovery.start()   if mode != bt && lanServerEnabled && lanDiscoveryEnabled
  btLoop.start()      if mode != lan && deviceName 有效
  loop:
    link = await _linkQueue.ReadAsync()          // BT 连接结果 /局域网已认证链路
    if link.Kind == LAN:
        _arbiter.BeginLan(link.deviceId)        // 同设备替换/异设备已由 Server 拒绝
        preempt current BT session: send BYE(5), cancel session CTS, close BT
        _btPaused = true
    else:
        if _btPaused || _arbiter.LanActive: dispose; continue   // 局域网优先
        _arbiter.BeginBt()
    handshake (HELLO/READY; PeerCaps)
    if link.Kind == BT && peer.caps.LAN: send LAN_INFO
    run session (taskbar/audio/clipboard/... hooks unchanged)
  on session end:
    _arbiter.End(link.Kind); _currentSession=null
    if link.Kind == LAN: _btPaused=false; resume btLoop (with backoff)
    else: (BT remains fallback; lan server仍在监听)
```

- **蓝牙循环**：沿用既有连接/退避；连接前/入队前检查 `_btPaused` 或 `LanActive`；
  被局域网抢占时取消当前连接尝试/会话；局域网结束后恢复。
- **局域网抢占蓝牙**：先对当前蓝牙会话发 `BYE(5)`，再取消/关闭；手机侧已把局域网设为 active，
  蓝牙断开只记录不报错。若局域网握手随后失败，PC 恢复蓝牙重连（手机重新接受）。
- **会话钩子顺序**：切换发生在会话建立前/抢占时，`OnSessionStarted/OnSessionEnded` 正常成对执行；
  音频/麦克风/文件随旧会话结束，手机端对应控制器回落（用户重新开启）。
- **`LAN_INFO`**：蓝牙握手完成后按 `PeerCaps.LAN` 发送；收到 `LAN_INFO_REQ` 回复；
 局域网服务状态/端口/地址变化且蓝牙会话存在时主动重发。
- **心跳（仅局域网）**：每 5 s 发 `PING`，任意入站帧刷新；>15 s 关闭传输（记录 RTT 每 30 s 汇总，
  作为局域网延迟证据）。
- **模式**：`auto` =局域网服务 + 蓝牙循环（局域网优先）；`bt` = 仅蓝牙（不开端口）；
  `lan` = 仅局域网服务（不连蓝牙，适合 PC 无蓝牙/用户强制）；模式变更下次启动生效。

### 6.5 PC 连接页 UI

「局域网直连」卡片（连接页，不需要新页面）：

| 区块 | 内容 |
| --- | --- |
| 开关/状态 | `启用局域网直连`；`监听中 0.0.0.0:47821` / `未启动` / `端口被占用` / `已连接：Xiaomi Pad 5 Pro（局域网）` |
| 发现 | `允许附近设备发现`（UDP 47820，随局域网服务；可单独关）；`发现服务: 监听中/已关闭/端口占用` |
| 连接信息 | 本机地址列表（`192.168.1.10:47821`，复制按钮；供手机手动输入） |
| 配对码 | 显示/复制/随机生成/编辑；`配对码=****` 日志；说明「手机首次配对时输入」 |
| 已配对设备 | 列表（名称/deviceId 短哈希/最近连接/移除）；`重置所有配对`（二次确认） |
| 防火墙 | 状态/「添加防火墙规则（管理员）」/「复制手动命令」；**一次添加 TCP 47821 + UDP 47820 两条规则**（规则名 `SimpleTouch LAN TCP` / `SimpleTouch LAN UDP`） |
| 连接方式 | 下拉 `自动（优先局域网）` / `仅蓝牙` / `仅局域网`（下次启动生效提示） |

- 现有「启动连接」按钮语义：启动 AgentHost（按模式开局域网服务 + 蓝牙循环）；断开停止两者。
  **`仅局域网` 模式不要求选择蓝牙设备**（Start 条件放宽；无设备时用已配对设备名/空名启动）。
- 设备列表为空但有已配对局域网设备时，把已配对设备名并入下拉（避免仅局域网模式无法启动）。
- 状态事件（监听/错误/客户端上下线/设备簿变化）经 Dispatcher 刷新；`TransportChanged` 事件供状态行。
- 托盘通知：「新设备已配对」「手机已通过局域网连接」「局域网断开，回退/等待蓝牙」。
- UIA：旧控件（设备下拉/刷新/启动连接/断开/诊断/重新配对）保持名称与位置层级；
  新控件有独立 `Name`，便于自动化脚本。

### 6.6 CLI / 自动化

```bash
dotnet run --project SimpleTouch.Agent -- "Xiaomi Pad 5 Pro" --transport auto
dotnet run --project SimpleTouch.Agent -- --transport lan                 # 仅局域网服务
dotnet run --project SimpleTouch.Agent -- "Xiaomi Pad 5 Pro" --lan-port 47821 --pair-code AB12CD34
dotnet run --project SimpleTouch.Agent -- --transport lan --no-lan-discovery   # 关闭 UDP 发现（防火墙测试）
dotnet run --project SimpleTouch.Agent -- --list-lan-devices
dotnet run --project SimpleTouch.Agent -- --remove-lan-device <deviceIdHex>
dotnet run --project SimpleTouch.Agent -- --forget-lan                    # 清空全部配对
```

- 启动时控制台打印（仅 stdout，不写日志文件）：
  `局域网直连: 监听 0.0.0.0:47821 地址=[192.168.1.10] 配对码=AB12CD34`；
  日志文件记 `pairCode=****`。
- 既有 `--send`/`--ping` 仍为蓝牙客户端模式（PC 现在是 TCP Server，不能作为局域网客户端）；
 局域网吞吐验收改用手机「文件」页/`auto_send`（走当前 activeLink），
 局域网 RTT 用 PC 心跳的 30 s RTT 汇总日志。
- E2E 断言关键字：`LAN_INFO addrs=… port=47821`、`局域网监听`、`发现服务: 监听`、
  `发现查询 ← 192.168.x.x`、`局域网配对成功 deviceId=…`、`连接通道:局域网`、`局域网认证失败 code=…`、
  `局域网心跳超时`、`回退蓝牙`、`BYE reason=5`。
- 参数解析沿用 `--send` 先例：`--transport/--lan-port/--pair-code/--remove-lan-device/--no-lan-discovery`
  的值/开关先从 argv 摘除，再做「设备名 = 首个非 `-` 参数」解析。

---

## 7. 安全性

**威胁模型**：局域网陌生人连接 PC 端口（注入/窃取）、伪造 PC（手机被引导连接假服务端）、
被动嗅探、重放、配对码暴力尝试。

| 控制 | 说明 |
| --- | --- |
| 配对码（PC 自定义） | 6–32 位 ASCII；默认随机 8 位；PC UI 本地显示，不写日志、不网络明文传输 |
| PBKDF2-HMAC-SHA256 | 120,000 次 + 双 nonce 盐；配对证明每次连接重新派生 |
| 设备令牌 | 32B 随机；配对成功后用 AES-256-GCM（配对码派生密钥）封装下发；后续 HMAC 认证 |
| 双端互认证 | 手机验 pcId + proofS；PC 验 deviceId + proof；常量时间比较；每次新 nonce 防重放 |
| 限流 | 配对失败 5 次/10 min 锁 10 min；并发认证 ≤2；单活动会话 |
| 设备管理 | PC 设备簿可移除；重置全部配对；令牌不落日志 |
| 端口暴露面 | 仅 PC 监听一个 TCP 端口；配对码+令牌强制；可一键关闭局域网服务或仅用蓝牙 |
| 防火墙 | 不静默改规则：UI 按钮 UAC 显式授权；可复制手动命令（TCP+UDP 两条） |
| 发现层 | UDP 发现不认证、可伪造/可被扫描：只做候选，配对码/令牌/会话认证在 TCP；不传配对码/令牌；PC 可关闭发现；限流防放大 |

**残余风险（D4 通过后的明示项）**：

1. **载荷明文**：键鼠事件、剪贴板文本、文件字节在局域网上可被同网嗅探；依赖 WPA2/WPA3。
   开放 WiFi/酒店网络请用「仅蓝牙」。后续可用 `ver=2` 前导协商 AES-256-GCM 记录层（消息层不变）。
2. **配对码离线暴力**：若攻击者完整抓取一次配对交换，可离线跑 PBKDF2（6 位数字空间 1e6）。
   缓解：默认 8 位、推荐更长；限流；配对后不再用配对码；令牌随 PC 端可移除/重置。
3. **令牌/配对码落盘明文**：PC 配置目录/手机 app 私有目录；与既有蓝牙配对信任同级。
4. **DoS**：单端口 + 认证超时 + 限流；恶意连接可低速占用认证槽（≤2），局域网影响有限。
5. **MITM**：认证可发现伪造端点，但明文帧可被透明代理读取/篡改（同风险 1）；D4 可解。
6. **多手机**：`auto` 模式单活动会话；第二台手机已配对但连接时收到 code 4（忙）；
   不实现会话抢占（同 deviceId 重连除外）。
7. **发现隐私/欺骗**：局域网内任意设备可看到查询/应答（deviceId 假名、机型名、PC 名/pcId/端口）；
   伪造应答只会让手机多一个候选（配对码/令牌验证会失败）；PC 可关闭发现；手机默认每 60 s 广播
   一次查询（`lanDiscoveryPeriodic` 可关）。

---

## 8. 失败模式与排障

| 现象 | 原因 | 行为/指引 |
| --- | --- | --- |
| 手机连不上 PC，端口无响应 | Windows 防火墙未放行 | PC 卡片「添加防火墙规则」/复制 netsh 命令（TCP+UDP）；确认网络专用/公用配置 |
| 「发现附近 PC」为空 | UDP 被防火墙/AP 隔离拦截；PC 发现关闭；PC Agent 未启动 | PC 卡片确认「发现服务: 监听中」；加 UDP 规则；蓝牙 `LAN_INFO`/手动地址兜底 |
| 周期发现耗电/Doze 延迟 | 每 60 s 广播查询；前台服务/白名单 | 关闭「后台发现」或降低频率需求时用面板手动扫描；E10/E2d 记录 |
| 手机连不上 PC，PC 显示未监听 | Agent 未启动 / 端口被占 / 服务被关 | 启动连接/换端口/开启局域网开关 |
| 配对码错误 | 输入错误/PC 改码 | 手机显示「配对码错误」；重试或看 PC 当前码 |
| 尝试过多（code 3） | 限流 | 等 10 min；PC 日志确认来源 |
| 令牌失败（code 1） | PC 移除设备/手机重装/pcId 变化 | 手机提示重新配对 |
| PC 忙（code 4） | 另一台手机在线 | 断开另一台或等其下线 |
| 手机有网络 但连不上 | 不同网段/AP 隔离/访客网络/VPN 路由 | 回退蓝牙；PC 卡片地址供手动核对；文档排查清单 |
| 手机换 IP/PC 换 IP | DHCP | 主动发现刷新地址；蓝牙会话的 `LAN_INFO` 刷新；手动重试/改地址 |
| 局域网会话突然断开 | WiFi/以太网断开/换网/Doze | 心跳 15 s 内发现；PC 恢复蓝牙；建议加白名单 |
| 切换后音频/文件中断 | 手动切换抢占蓝牙会话 | 手机切换前二次确认；自动连接只发生在未连接状态，连上后不自动切换 |
| 蓝牙关闭且未配局域网| 首次配对未完成 | 手动输入 PC 地址+配对码完成配对 |
| PC 仅局域网模式无法启动 | 无蓝牙设备可选 | Start 条件已放宽；用已配对设备名/空名启动 |

---

## 9. 测试与验收计划

### 9.1 单测 / JVM

| 端 | 用例 |
| --- | --- |
| PC | `LanAuthTests`（固定向量：配对/令牌/错误码/限流/封装令牌；测试客户端与 Server 对跑）；`LanServerTests`（loopback：配对→令牌→重连、错误码、同设备重连、异设备忙、并发/超时）；`LanDeviceBookTests`（上限/LRU/移除/落盘）；`LanAddressesTests`（筛选/排序）；**`LanDiscoveryTests`**（查询/应答编解码、deviceId 命中 CLIENT_KNOWN、flags、畸形/截断、限流、随机延迟边界）；`SessionArbiterTests`（局域网抢占/蓝牙暂停/同设备替换/异设备拒绝）；`PairingCodeTests`；`AgentSettingsTests` 扩展（新字段缺省/往返/旧文件零扰动）；`TcpTransportTests`（server-accepted 分帧/半包/并发写/EOF） |
| Android | `LanAuthTest`（与 PC 共读 `lan-auth-vectors.json`：PBKDF2/令牌/AES-GCM 解封装）；`LanClientTest`（loopback 测试服务端：配对成功/失败、令牌认证、错误码映射、超时）；**`LanDiscoveryTest`**（查询/应答编解码、子网广播地址计算/去重、超时/畸形过滤、结果排序、60 s 周期调度与「不换通道」）；`LanPairStoreTest`（序列化/上限/畸形跳过/`lastTransport`）；**`LanRetryPolicyTest`**（启动局域网优先窗口、蓝牙 defer/reject、局域网断线同方式 3 次、蓝牙兜底后不切回、手动切换确认）；`LinkInputChannelTest`（移动/轴值合并/点按间隙回归） |
| 协议 | `test-vectors.json` 增 `lan_info`/`lan_info_req`；新增 `docs/protocol/lan-auth-vectors.json`（code/pcId/deviceId/nonces/pairKey/proofs/wrappedToken 全字段）+ `docs/protocol/lan-discovery-vectors.json`（查询/应答）双端共读 |

### 9.2 真机 androidTest（新增约 12 例）

- 局域网卡片五态（未配对/已配对未连接/发现 PC/已连接/未开启）与三个开关（局域网/自动连接/后台发现）落盘回显；
- **发现弹层三态**（扫描中/有结果/空态）与结果行动作（已配对连接/未配对配对）；关闭即停止本次扫描；
- 配对弹层：地址校验、配对码输入、错误文案映射（用 fake controller）；
- 管理弹层：列表/上次连接方式/设为当前/忘记；
- `settings.json` 缺新字段（含 `lanDiscoveryPeriodic`/`lastTransport`）→ 默认值；读写往返不破坏既有字段。

### 9.3 真机 E2E（Pad 5 Pro + Win10）

| # | 场景 | 断言 |
| --- | --- | --- |
| E1 | 纯手动配对（两端蓝牙均关） | PC UI 地址/配对码 → 手机配对弹层输入 → PC 日志 `局域网配对成功` → 手机「已配对」；业务可用 |
| E2 | 蓝牙发现 + 配对 + 顶替 | 蓝牙会话收 `LAN_INFO` → 手机「去配对」/输入码 →局域网连接 → PC `BYE reason=5` → `连接通道:局域网`；手机状态 `局域网` |
| **E2b** | **主动发现（手动）** | 两端蓝牙均关 → 手机「发现附近 PC」→ **UDP 查询命中 PC**（名称/`源IP:47821`/未配对）→ 输入配对码 → 连接成功；PC 日志 `发现查询 ← IP` |
| **E2c** | **周期发现（新增）** | 手机先启动、PC 后启动（无会话）→ 手机周期扫描（≤60 s）→ 发现 PC → **自动局域网连接**（未连接状态，非切换）；PC 日志 `发现查询` |
| **E2d** | **发现换 IP** | 改 PC 地址/配对已存在 → 手机缓存地址失败 → 周期/失败触发发现同 pcId 新地址 → 更新并连上；不依赖蓝牙 |
| E3 | 配对码错误 + 限流 | code 1 ×5 → code 3；手机文案正确；正确码延迟后可配对 |
| E4 | 启动策略/不自动切换 | 双端重启后手机先尝试局域网成功 → `lastTransport=lan`，PC 蓝牙连接被延迟/拒绝并自动重试；`grep 连接通道:局域网`；蓝牙会话中周期发现到局域网**不自动切换**，手动切换后 `lastTransport=lan` |
| E5 | PC 移除设备/重置配对 | 手机 auth 失败 code 1 → 提示重新配对；重新配对成功 |
| E6 | 防火墙（TCP+UDP） | 未加规则：手机连不上/发现不到；PC UI 添加规则后 TCP+发现均可用；重启 PC 规则仍在 |
| E7 | 局域网断开回退 | 关中手机 WiFi → PC 心跳超时 → 手机同方式重试 3 次（日志）→ `回退蓝牙`；蓝牙成功后不回切局域网；手动「切换到局域网」可回 |
| E8 | PC 发现关闭 | PC `lanDiscoveryEnabled=false` → 手机发现不到；蓝牙 `LAN_INFO`/手动地址仍可配对/连接 |
| E9 | 吞吐/并发 | 20–50 MB 文件互传（手机文件页/auto_send）MB/s 对比 BT 95KB/s；音频 46–47 帧/s；剪贴板图片；触摸板 10+ move/s |
| E10 | 息屏/Doze | 息屏 15 s 后局域网触摸板 >5 move/s；白名单前后记录 |
| E11 | 旧版本兼容/蓝牙回归 | 旧 PC + 新手机：蓝牙全功能零回归；新 PC + 旧手机：不发/不配；蓝牙-only 全功能 |
| E12 | 多设备/忙 | 第二台已配对手机连接 → code 4（忙）；断开第一台后可连；同设备重连成功 |
| E13 | 多 PC 发现 | 同一局域网两台 PC 均应答 → 手机列表两行；配对 A 不影响 B；AP 隔离时发现为空且提示 |

### 9.4 验收门槛

- PC 单测全绿（预计 +45~55）；安卓 JVM 全绿（预计 +30~40）；真机 androidTest 全绿（+12）。
- E1–E13（含 E2b/E2c/E2d/E4/E7 的启动/不切换断言）全过；局域网文件吞吐 **≥5 MB/s**（目标 10+，记录环境）；
  PC 心跳 RTT P50/P95 记录。
- 蓝牙-only 模式全功能零回归（E11 为门禁）；防火墙（TCP+UDP）/端口/配对码/令牌/主动发现全链路可复现。

---

## 10. 实施阶段（决策已确认）

| 阶段 | 内容 | 门禁 |
| --- | --- | --- |
| **P0** | 协议落稿：`docs/protocol.md` v1.12（caps bit15 / `LAN_INFO` / `LAN_INFO_REQ` / BYE5 / 认证前导 / **§1.2 UDP 发现 STD1**）+ `test-vectors.json` + `lan-auth-vectors.json` + `lan-discovery-vectors.json` + 双端消息/常量骨架 | 双端 codec/向量绿；旧向量零变化 |
| **P1** | Android 纯重构：`:core:transport`、`RfcommServer`/`LinkInputChannel` 迁移、`SessionController` 双源骨架（**不加局域网行为**）；PC 侧保持不动 | 全量 JVM + 真机 androidTest 零回归；蓝牙 E2E 冒烟 |
| **P2** | PC `LanServer`/`TcpTransport`/`LanAuth`/设备簿/地址 + Android `LanClient`/`LanAuth`；双端 loopback 单测 | 认证向量与 loopback 全绿；PC↔手机手动 TCP 配对/令牌连通（蓝牙可关） |
| **P3** | `LAN_INFO/REQ` 地址发现 + 双端 settings/设备簿持久化 + PC/手机配对 UI | E1/E2 通过；配对码/令牌/移除/限流可复现 |
| **P4** | 主动发现：PC `LanDiscoveryResponder` + 手机 `LanDiscovery/LanClient` + **60 s 周期扫描** + 发现/配对 UI + UDP 防火墙 | E2b/E2c/E2d/E13 通过；发现编解码/调度/限流单测全绿 |
| **P5** | `SessionArbiter` + AgentHost 双源仲裁（局域网抢占/蓝牙暂停/恢复）+ 心跳 + `BYE(5)` + **手机启动局域网优先/蓝牙 defer/同方式重连/蓝牙兜底不切回/手动切换** | E3–E5/E7/E12 通过；`SessionArbiter`/`LanRetryPolicy` 单测全绿 |
| **P6** | PC 防火墙助手 + 端口/配对码/设备簿/发现 UI + CLI + 手机管理弹层/自动化入口 | E6/E8 通过；UIA 旧控件零回归 |
| **P7** | 全量回归 + E9–E11 + `docs/lan-acceptance.md` + `任务继承.md`/`功能建议表.md`/README 更新；versionCode 47 / 0.37.0 | 全绿后合 main → tag `0.37.0-done` |

预计工作量 **M–L（约 11–15 个工作日 + 2–3 天真机 E2E）**。P1（Android 纯重构）与 P5（PC 双源仲裁）
风险最高，必须各自单独提交、单独验收。发现功能（P4）可独立联调，不阻塞 P5。

---

## 11. 风险与备选

| 风险 | 缓解 |
| --- | --- |
| Windows 防火墙/UAC 阻断首次连接 | UI 助手 + 手动命令 + E6 门禁；文档明确「专用网络」建议 |
| PC 端口暴露被扫描/暴力配对 | 配对码默认 8 位 + PBKDF2 + 限流 + 令牌；可关闭服务；日志审计设备簿 |
| PC Agent 双源仲裁引入蓝牙回归 | `SessionArbiter` 纯逻辑单测 + P1/P4 分阶段 + 蓝牙-only 全量回归门禁 |
| 手机/PC 中途切换打断音频/文件 | **连上后不自动切换**；仅未连接时自动连接；手动切换前二次确认；切换后控制器回落 |
| 手机连接循环/周期发现耗电 | 重试退避 30 s 封顶；周期发现 60 s（可关）；有会话时只更新地址不换通道；前台服务 + 白名单 |
| Doze/厂商省电断局域网| 前台服务 + 白名单引导 + E10 实测记录 |
| 配对码离线暴力 | 默认 8 位、推荐更长；PBKDF2 120k；限流；令牌可移除/重置；D4 可加加密 |
| IP 变化/多网卡/AP 隔离 | **主动发现刷新地址** + `LAN_INFO` 多地址 + 手动地址兜底；蓝牙兜底；排障文档 |
| UDP 发现被防火墙/AP 隔离拦截 | 发现只做候选；蓝牙 `LAN_INFO`/手动地址兜底；PC UI 显示发现服务状态；E6/E13 门禁 |
| 发现包伪造/扫描 | 发现不认证、只做候选；配对码/令牌验证；限流防放大；PC 可关闭发现 |
| 半开连接导致「忙」 | 心跳 15 s + 同 deviceId 重连顶替 + E12 |
| 自定义认证实现出错 | 仅标准 HMAC/PBKDF2/AES-GCM + 常量时间比较；双端共读向量；代码评审 |

**备选（不实施）**：手机 Server（原稿）；mDNS/Bonjour 发现（用自研 UDP 广播）；
仅按需扫描（D10 备选，用户选择常驻周期扫描）；蓝牙下发 PSK（原稿）；
TLS-PSK（标准库无现成套件，违背零外部包约定）；多手机并发会话。

---

## 12. 版本、分支与文档清单

- 分支：`feature/0.37.0-lan`（自 main）；提交按 P0–P7 分阶段 Conventional Commits。
- 版本：`versionCode 47 / versionName "0.37.0"`；协议 v1.12（+发现协议 STD1）；tag `0.37.0-done`。
- 文档：
  - 新增 `docs/lan-channel-plan.md`（本文，审核记录回写 §3）；
  - 新增 `docs/lan-acceptance.md`（实施后）；
  - 更新 `docs/protocol.md`（§1 传输层双角色/认证前导/**§1.2 UDP 发现**、§3 消息表、§4 载荷、
    caps bit15、BYE 原因）、`docs/protocol/test-vectors.json`、`docs/protocol/lan-auth-vectors.json`、
    `docs/protocol/lan-discovery-vectors.json`；
  - 更新 `任务继承.md`（§1/§4/§6/§7）、`功能建议表.md`（B1 标记完成）、`README.md`（连接说明/防火墙）。
- 发布：无新增外部依赖（Android `java.net`/JCE；PC `System.Net.Sockets`/`Rfc2898DeriveBytes`/`AesGcm`）；
  PC 发布链不变（单文件自包含）；Android 无新运行时权限弹窗（INTERNET/ACCESS_NETWORK_STATE 普通权限）。

---

## 13. 决策确认记录（2026-11-26，全部确认）

| # | 决策 | 确认结果 |
| --- | --- | --- |
| D1 | TCP 角色 | PC = TCP Server；手机 = TCP Client |
| D2 | 首次配对与信任 | PC 自定义配对码 → 手机首次输入 → 双端保存 256-bit 设备令牌；后续令牌自动认证 |
| D3 | 自动连接/切换 | 启动且未连接：局域网优先（手机主动发起局域网连接）+ 蓝牙监听等待 PC；连接成功后保存方式、**不再自动切换（仅手动）**；断线同方式优先，3 次失败后接受蓝牙兜底、不回切 |
| D4 | 载荷加密 | 仅认证 + 令牌封装；业务帧不加密（后续 ver=2 可加） |
| D5 | 默认开关 | PC 局域网服务默认开（自动生成 8 位配对码）+ 手机自动连接默认开；两端可关 |
| D6 | 配对码 | 6–32 位 ASCII、默认 8 位、区分大小写 |
| D7 | 版本 | 0.37.0 / 协议 v1.12 / `feature/0.37.0-lan` / tag `0.37.0-done` |
| D8 | PC 二次确认 | 不弹；配对码即授权；PC 记录/通知/可移除 |
| D9 | 地址发现 | 手机主动 UDP 广播发现（47820）+ 蓝牙 `LAN_INFO` + 手动地址；不做 mDNS |
| D10 | 发现范围 | PC 发现服务默认开、可单独关；手机默认常驻周期扫描 60 s（可关）+ 面板/失败即时扫描；周期发现不改变已建立连接 |

**实施注意**：

1. **蓝牙方向不变**（PC → 手机 RFCOMM）；手机侧「自动尝试蓝牙」= 启动后保持 RFCOMM 监听，
   等待 PC 的蓝牙循环连接。若未来要手机主动发起蓝牙，需要 PC 侧新增 RFCOMM Server（不在本次范围）。
2. **启动局域网优先窗口**（约 6 s）内到达的蓝牙连接会被手机拒绝，PC 的蓝牙循环按既有退避重试；
   窗口结束仍无局域网才接受蓝牙。局域网断线后的同方式重试窗口约 15 s（3 次）。
3. 下一步：按 `任务继承.md` §1 先拆分提交 0.31.0–0.36.0 未提交工作 → 合 main →
   从 main 拉 `feature/0.37.0-lan` → 按 §10 从 P0（协议落稿+向量）开始。