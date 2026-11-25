namespace SimpleTouch.Core.Protocol;

public abstract record ProtocolMessage;

public sealed record HelloMessage(int Version, int Caps, string Name) : ProtocolMessage;
public sealed record ReadyMessage : ProtocolMessage;
public sealed record MouseMoveMessage(short Dx, short Dy) : ProtocolMessage;
public sealed record MouseButtonMessage(byte Button, byte Action) : ProtocolMessage;
public sealed record MouseScrollMessage(sbyte Dx, sbyte Dy) : ProtocolMessage;
public sealed record KeyMessage(byte Code, byte Action, byte Mods) : ProtocolMessage;
public sealed record TextMessage(bool Fin, byte[] Data) : ProtocolMessage;
public sealed record HotkeyMessage(ushort PresetId) : ProtocolMessage;

/// <summary>HOTKEY_KEYS 单步：修饰键位掩码（KeyMods）+ Windows 虚拟键码（协议 v1.1/0.7.0）。</summary>
public sealed record HotkeyStep(byte Mods, ushort Vk);

/// <summary>自定义快捷键键序直传（协议 v1.1/0.7.0）：1..8 步，逐步 TapKey 注入。</summary>
public sealed record HotkeyKeysMessage(IReadOnlyList<HotkeyStep> Steps) : ProtocolMessage;

/// <summary>手柄按键单次点按（协议 v1.3/0.21.0）：Button 用 ProtocolConsts.GamepadButton（1..16），ViGEm 虚拟手柄注入。</summary>
public sealed record GamepadTapMessage(byte Button) : ProtocolMessage;

/// <summary>
/// 手柄按键按住式按下/抬起（协议 v1.4/0.22.0）：区别于 GAMEPAD_TAP 的合成单次点按，
/// down/up 由发送端显式成对发出（摇杆按住语义）；PC 端跟踪按下集合并注入虚拟手柄。
/// </summary>
public sealed record GamepadBtnMessage(byte Button, bool Down) : ProtocolMessage;

/// <summary>
/// 虚拟手柄左摇杆轴（协议 v1.5/0.23.0）：**状态帧**（每帧携带完整当前状态，发送侧 16ms
/// 合并限频）——X/Y 为 XInput sThumbLX/LY 同语义（0=居中，上推 Y 为正）。
/// </summary>
public sealed record GamepadAxisMessage(short X, short Y) : ProtocolMessage;
public sealed record ClipboardSetMessage(bool Fin, byte[] Data) : ProtocolMessage;

/// <summary>文件互传消息族（协议 v1.2/0.8.0，docs/protocol.md §4 FILE_*）。tid=传输 id，发起方分配。</summary>
public sealed record FileOfferMessage(byte TransferId, string Name, long Size, byte[] Sha256) : ProtocolMessage;
public sealed record FileAcceptMessage(byte TransferId, byte Result) : ProtocolMessage;
public sealed record FileDataMessage(byte TransferId, byte[] Data) : ProtocolMessage;
public sealed record FileCancelMessage(byte TransferId, byte Reason) : ProtocolMessage;
public sealed record FileResultMessage(byte TransferId, byte Result) : ProtocolMessage;

/// <summary>
/// 任务栏镜像消息族（协议 v1.6/0.24.0，docs/protocol.md §4 TASKBAR_*）。
/// PC→手机快照 + 手机→PC 动作 + 图标拉取（PC 是唯一快照/图标发送方）。
/// </summary>

/// <summary>任务栏条目：id 双语义（运行窗口=HWND u64；固定未运行项=PC 端 .lnk 稳定 id），手机原样回发。</summary>
public sealed record TaskbarItemInfo(long Id, byte State, string IconId, string Title);

/// <summary>任务栏快照（0x27，PC→手机）：**全量快照语义**——接收方整体替换当前列表。</summary>
public sealed record TaskbarSyncMessage(IReadOnlyList<TaskbarItemInfo> Items) : ProtocolMessage;

/// <summary>任务栏动作（0x28，手机→PC）：action 用 ProtocolConsts.Taskbar.Action（1=ACTIVATE 2=CLOSE 3=LAUNCH）。</summary>
public sealed record TaskbarActionMessage(long Id, byte Action) : ProtocolMessage;

/// <summary>图标请求（0x29，手机→PC）：PC 端回 TASKBAR_ICON 分帧 PNG；iconId 32 位小写 hex。</summary>
public sealed record TaskbarIconRequestMessage(string IconId) : ProtocolMessage;

/// <summary>图标数据（0x2A，PC→手机）：flags bit0=FIN（同 TEXT 风格），按 iconId 分组累积至 FIN。</summary>
public sealed record TaskbarIconMessage(string IconId, bool Fin, byte[] Data) : ProtocolMessage;

/// <summary>
/// 音频镜像消息族（协议 v1.7/0.26.0，docs/protocol.md §4 AUDIO_*）。
/// PC→手机 AAC 连续流 + 手机→PC 启停请求与状态回报（PC 是唯一数据发送方，手机以 REQ 控制启停）。
/// </summary>

/// <summary>音频镜像启停请求（0x36，手机→PC）：On=1 开启 / 0 关闭。</summary>
public sealed record AudioReqMessage(bool On) : ProtocolMessage;

/// <summary>
/// 音频流参数通告（0x37，PC→手机）：PC 收到 AUDIO_REQ(1) 后先发本帧再持续 AUDIO_DATA。
/// Codec 用 ProtocolConsts.Audio.CodecAacLc；Asc 为 AudioSpecificConfig（≤5B，手机作 MediaCodec csd-0）；
/// BitrateKbps 仅用于展示。
/// </summary>
public sealed record AudioCfgMessage(byte Codec, int SampleRate, byte Channels, ushort BitrateKbps, byte[] Asc) : ProtocolMessage;

/// <summary>AAC 音频帧（0x38，PC→手机）：连续流（flags 保留恒 0，无 FIN 语义），一帧=1024 样本。</summary>
public sealed record AudioDataMessage(byte[] Data) : ProtocolMessage;

/// <summary>播放缓冲状态回报（0x39，手机→PC）：每秒一次，仅诊断（PC 端记日志不参与流控）。</summary>
public sealed record AudioStatMessage(int BufferedMs, int UnderrunCount, int DroppedFrames) : ProtocolMessage;

/// <summary>音频流结束（0x3A，PC→手机）：Reason 用 ProtocolConsts.Audio.StopReason（1=正常 2=失败 3=挂起）。</summary>
public sealed record AudioStopMessage(byte Reason) : ProtocolMessage;

/// <summary>
/// 手机麦克风输入消息族（协议 v1.10/0.33.0，docs/protocol.md §4 MIC_*）。
/// 手机→PC AAC 连续流 + 手机启停请求；PC→手机渲染状态与停止通知（手机是唯一数据发送方）。
/// </summary>

/// <summary>麦克风启停请求（0x3F，手机→PC）：On=1 开启 / 0 关闭。</summary>
public sealed record MicReqMessage(bool On) : ProtocolMessage;

/// <summary>
/// 麦克风流参数通告（0x42，手机→PC）：手机启动编码器后、首帧 MIC_DATA 前发送。
/// Codec 用 ProtocolConsts.Mic.CodecAacLc；Asc 为编码器产出的 AudioSpecificConfig（≤5B，
/// PC 端作 MF 解码器 MF_MT_USER_DATA 尾部）；BitrateKbps 仅展示。
/// </summary>
public sealed record MicCfgMessage(byte Codec, int SampleRate, byte Channels, ushort BitrateKbps, byte[] Asc) : ProtocolMessage;

/// <summary>AAC 麦克风帧（0x43，手机→PC）：连续流（flags 保留恒 0），一帧=1024 样本。</summary>
public sealed record MicDataMessage(byte[] Data) : ProtocolMessage;

/// <summary>渲染侧状态回报（0x44，PC→手机）：每秒一次，仅诊断（手机 UI 展示）。</summary>
public sealed record MicStatMessage(int BufferedMs, int UnderrunCount, int DroppedFrames) : ProtocolMessage;

/// <summary>麦克风流结束（0x45，PC→手机）：Reason 用 ProtocolConsts.Mic.StopReason（1=正常 2=失败 3=挂起 4=冲突）。</summary>
public sealed record MicStopMessage(byte Reason) : ProtocolMessage;

/// <summary>
/// PC 文件夹映射消息族（协议 v1.11/0.36.0，docs/protocol.md §4 FOLDER_*）。
/// PC 端是唯一目录配置/数据源；手机端只读浏览、打开、下载、预览。
/// </summary>

/// <summary>共享文件夹快照条目：[Id] 32 位小写 hex（MD5(规范化小写完整路径) 前 16B）；[ItemCount] 可见直接子项数。</summary>
public sealed record FolderRootInfo(string Id, bool Available, string Name, string Path, int ItemCount);

/// <summary>共享文件夹快照（0x46，PC→手机）：**全量替换语义**；空列表也发送。</summary>
public sealed record FolderSyncMessage(IReadOnlyList<FolderRootInfo> Roots) : ProtocolMessage;

/// <summary>
/// 目录列表请求（0x47，手机→PC）：[ReqId][RootId][StartIndex][PathLen][RelativePath]。
/// RelativePath 为 root 内相对路径（"/" 分隔，空=root）；PC 端经 FolderPathPolicy 校验。
/// </summary>
public sealed record FolderListRequestMessage(ushort ReqId, string RootId, ushort StartIndex, string RelativePath) : ProtocolMessage;

/// <summary>目录条目：[Flags] 见 ProtocolConsts.Folder.EntryFlag*；[ThumbId] 32 位小写 hex，无缩略图=全 0。</summary>
public sealed record FolderEntryInfo(string Name, byte Flags, ulong Size, uint Mtime, string ThumbId);

/// <summary>
/// 目录列表（0x48，PC→手机）：[ReqId][RootId][StartIndex][Total][Count][Result][Flags] + Entry×Count。
/// Total=可显示条目总数（>5000 按 5000 截断，Flags.bit0=TRUNCATED）。
/// </summary>
public sealed record FolderListMessage(
    ushort ReqId, string RootId, ushort StartIndex, ushort Total, byte Result, byte Flags,
    IReadOnlyList<FolderEntryInfo> Entries) : ProtocolMessage;

/// <summary>
/// 文件/文件夹动作（0x49，手机→PC）：Action 用 ProtocolConsts.Folder.Action（1=OPEN 2=REVEAL
/// 3=DOWNLOAD 4=OPEN_FOLDER）。DOWNLOAD 由 PC 另起 FILE_OFFER。
/// </summary>
public sealed record FolderActionMessage(ushort ReqId, string RootId, byte Action, string RelativePath) : ProtocolMessage;

/// <summary>动作结果回执（0x4A，PC→手机）：Result 用 ProtocolConsts.Folder.Result（0..6）。</summary>
public sealed record FolderResultMessage(ushort ReqId, byte Action, byte Result) : ProtocolMessage;

/// <summary>缩略图请求（0x4B，手机→PC）：ThumbId 32 位小写 hex（16B）。</summary>
public sealed record FolderThumbRequestMessage(string ThumbId) : ProtocolMessage;

/// <summary>缩略图数据（0x4C，PC→手机）：PNG 分帧，Flags.bit0=FIN，data ≤4079B。</summary>
public sealed record FolderThumbMessage(string ThumbId, bool Fin, byte[] Data) : ProtocolMessage;

/// <summary>
/// 预览请求（0x4D，手机→PC）：Kind 用 ProtocolConsts.Folder.PreviewKind（1=IMAGE 2=TEXT）；
/// RelativePath 为 root 内相对路径。
/// </summary>
public sealed record FolderPreviewRequestMessage(ushort ReqId, string RootId, byte Kind, string RelativePath) : ProtocolMessage;

/// <summary>
/// 预览内容（0x4E，PC→手机）：[ReqId][Kind][Total][Flags][data]；Flags.bit0=FIN、
/// bit1=TRUNCATED（仅末帧）。IMAGE=JPEG、TEXT=UTF-8；Total 为完整字节数（≤2MiB / 128KiB）。
/// </summary>
public sealed record FolderPreviewMessage(
    ushort ReqId, byte Kind, int Total, bool Fin, bool Truncated, byte[] Data) : ProtocolMessage;

/// <summary>
/// 剪贴板图片（0x3B，PC→手机，协议 v1.8/0.30.0）：[id][total][flags][data]。
/// Id 会话内自增；Total=PNG 完整字节数（1..4MiB）；Fin=flags bit0。同一 id 的分帧不交错，
/// 新 id 到达即丢弃未完成旧 id（latest-wins）。
/// </summary>
public sealed record ClipboardImageMessage(uint Id, int Total, bool Fin, byte[] Data) : ProtocolMessage;

/// <summary>图片同步结果回报（0x3C，手机→PC）：Result 用 ProtocolConsts.ClipboardImage.Result（0..4）。</summary>
public sealed record ClipboardImageAckMessage(uint Id, byte Result) : ProtocolMessage;

/// <summary>
/// 快捷粘贴（0x3D，手机→PC，协议 v1.9/0.31.0）：[id][kind][total][flags][data]。
/// Kind 用 ProtocolConsts.ClipboardPaste（1=文本 UTF-8 / 2=图片 PNG）；Total=完整字节数；
/// Fin=flags bit0。PC 端累积至 FIN 后写剪贴板并注入 Ctrl+V，再回 ACK。
/// </summary>
public sealed record ClipboardPasteMessage(uint Id, byte Kind, int Total, bool Fin, byte[] Data) : ProtocolMessage;

/// <summary>快捷粘贴结果回报（0x3E，PC→手机）：Result 用 ProtocolConsts.ClipboardPaste.Result（0..4）。</summary>
public sealed record ClipboardPasteAckMessage(uint Id, byte Result) : ProtocolMessage;

/// <summary>
/// 局域网端点（0x51，PC→手机，协议 v1.12/0.37.0）：[flags][port:u16][pcId:16B][nameLen][name]
/// [addrCount][ipv4 4B × n]。PcId 用 32 位小写 hex；Addresses 用点分 IPv4；
/// flags 见 ProtocolConsts.Lan.Flag*（LISTENING/PAIRING_ENABLED）。
/// </summary>
public sealed record LanInfoMessage(
    byte Flags, ushort Port, string PcId, string Name, IReadOnlyList<string> Addresses) : ProtocolMessage;

/// <summary>局域网端点刷新请求（0x52，手机→PC）：空载荷。</summary>
public sealed record LanInfoRequestMessage : ProtocolMessage;

public sealed record PingMessage(long Timestamp) : ProtocolMessage;
public sealed record PongMessage(long Timestamp) : ProtocolMessage;
public sealed record ByeMessage(byte Reason) : ProtocolMessage;

/// <summary>兼容规则：未知 type 解码为 Unknown，由调用方丢弃（保留便于日志）。</summary>
public sealed record UnknownMessage(byte Type, byte[] Payload) : ProtocolMessage;

public sealed record ParsedFrame(byte Seq, ProtocolMessage Message);
