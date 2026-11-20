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

public sealed record PingMessage(long Timestamp) : ProtocolMessage;
public sealed record PongMessage(long Timestamp) : ProtocolMessage;
public sealed record ByeMessage(byte Reason) : ProtocolMessage;

/// <summary>兼容规则：未知 type 解码为 Unknown，由调用方丢弃（保留便于日志）。</summary>
public sealed record UnknownMessage(byte Type, byte[] Payload) : ProtocolMessage;

public sealed record ParsedFrame(byte Seq, ProtocolMessage Message);
