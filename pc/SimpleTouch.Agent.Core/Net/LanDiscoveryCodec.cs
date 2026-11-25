using System.Text;
using SimpleTouch.Core.Protocol;

namespace SimpleTouch.Core.Net;

/// <summary>UDP 主动发现查询（手机→广播，协议 v1.12 §1.2）：deviceId + 机型名。</summary>
public sealed record LanDiscoveryQuery(string DeviceId, string Name);

/// <summary>UDP 主动发现应答（PC→单播）：pcId + TCP 端口 + flags + 机器名。</summary>
public sealed record LanDiscoveryReply(string PcId, ushort Port, byte Flags, string Name)
{
    public bool Listening => (Flags & ProtocolConsts.Lan.FlagListening) != 0;
    public bool PairingEnabled => (Flags & ProtocolConsts.Lan.FlagPairingEnabled) != 0;
    public bool ClientKnown => (Flags & ProtocolConsts.Lan.FlagClientKnown) != 0;
}

/// <summary>
/// UDP 主动发现报文编解码（PC 端；与 Android 共读 docs/protocol/lan-discovery-vectors.json）。
/// 严格校验 magic/版本/长度/UTF-8/名称上限；多字节端口 LE。
/// </summary>
public static class LanDiscoveryCodec
{
    private static readonly UTF8Encoding StrictUtf8 = new(encoderShouldEmitUTF8Identifier: false, throwOnInvalidBytes: true);

    public static byte[] EncodeQuery(string deviceIdHex, string name)
    {
        var deviceId = ParseHex16(deviceIdHex, "deviceId");
        var nameBytes = ClampName(name);
        var data = new byte[4 + 1 + 1 + deviceId.Length + 1 + nameBytes.Length];
        var span = data.AsSpan();
        Encoding.ASCII.GetBytes(ProtocolConsts.Lan.DiscoveryMagic, span);
        span[4] = ProtocolConsts.Lan.DiscoveryVersion;
        span[5] = ProtocolConsts.Lan.DiscoveryType.Query;
        deviceId.CopyTo(span[6..]);
        span[22] = (byte)nameBytes.Length;
        nameBytes.CopyTo(span[23..]);
        return data;
    }

    public static bool TryDecodeQuery(ReadOnlySpan<byte> data, out LanDiscoveryQuery? query, out string? error)
    {
        query = null;
        error = null;
        if (!CheckHeader(data, ProtocolConsts.Lan.DiscoveryType.Query, minLength: 23, out error)) return false;
        var nameLen = data[22];
        if (nameLen > ProtocolConsts.Lan.MaxNameBytes)
        {
            error = "name 超长";
            return false;
        }
        if (data.Length != 23 + nameLen)
        {
            error = $"长度不符（期望 {23 + nameLen}，实际 {data.Length}）";
            return false;
        }
        if (!TryDecodeName(data[23..], out var name, out error)) return false;
        query = new LanDiscoveryQuery(Convert.ToHexString(data[6..22]).ToLowerInvariant(), name);
        return true;
    }

    public static byte[] EncodeReply(string pcIdHex, ushort port, byte flags, string name)
    {
        var pcId = ParseHex16(pcIdHex, "pcId");
        if ((flags & ~ProtocolConsts.Lan.DiscoveryFlagsMask) != 0)
            throw new ArgumentOutOfRangeException(nameof(flags), "发现应答 flags 含保留位");
        var nameBytes = ClampName(name);
        var data = new byte[4 + 1 + 1 + pcId.Length + 2 + 1 + 1 + nameBytes.Length];
        var span = data.AsSpan();
        Encoding.ASCII.GetBytes(ProtocolConsts.Lan.DiscoveryMagic, span);
        span[4] = ProtocolConsts.Lan.DiscoveryVersion;
        span[5] = ProtocolConsts.Lan.DiscoveryType.Reply;
        pcId.CopyTo(span[6..]);
        span[22] = (byte)(port & 0xFF);
        span[23] = (byte)(port >> 8);
        span[24] = flags;
        span[25] = (byte)nameBytes.Length;
        nameBytes.CopyTo(span[26..]);
        return data;
    }

    public static bool TryDecodeReply(ReadOnlySpan<byte> data, out LanDiscoveryReply? reply, out string? error)
    {
        reply = null;
        error = null;
        if (!CheckHeader(data, ProtocolConsts.Lan.DiscoveryType.Reply, minLength: 26, out error)) return false;
        var nameLen = data[25];
        if (nameLen > ProtocolConsts.Lan.MaxNameBytes)
        {
            error = "name 超长";
            return false;
        }
        if (data.Length != 26 + nameLen)
        {
            error = $"长度不符（期望 {26 + nameLen}，实际 {data.Length}）";
            return false;
        }
        var flags = data[24];
        if ((flags & ~ProtocolConsts.Lan.DiscoveryFlagsMask) != 0)
        {
            error = "flags 含保留位";
            return false;
        }
        if (!TryDecodeName(data[26..], out var name, out error)) return false;
        reply = new LanDiscoveryReply(
            Convert.ToHexString(data[6..22]).ToLowerInvariant(),
            (ushort)(data[22] | (data[23] << 8)),
            flags,
            name);
        return true;
    }

    private static bool CheckHeader(ReadOnlySpan<byte> data, byte expectedType, int minLength, out string? error)
    {
        error = null;
        if (data.Length < minLength)
        {
            error = "报文过短";
            return false;
        }
        if (!data[..4].SequenceEqual(Encoding.ASCII.GetBytes(ProtocolConsts.Lan.DiscoveryMagic)))
        {
            error = "magic 非法";
            return false;
        }
        if (data[4] != ProtocolConsts.Lan.DiscoveryVersion)
        {
            error = "版本不符";
            return false;
        }
        if (data[5] != expectedType)
        {
            error = "type 不符";
            return false;
        }
        return true;
    }

    private static bool TryDecodeName(ReadOnlySpan<byte> bytes, out string name, out string? error)
    {
        name = "";
        error = null;
        try
        {
            name = StrictUtf8.GetString(bytes);
            return true;
        }
        catch (DecoderFallbackException)
        {
            error = "name 非 UTF-8";
            return false;
        }
    }

    /// <summary>UTF-8 名称截断到 ≤64B（不切断码点）。</summary>
    public static byte[] ClampName(string name)
    {
        var bytes = Encoding.UTF8.GetBytes(name);
        if (bytes.Length <= ProtocolConsts.Lan.MaxNameBytes) return bytes;
        var len = ProtocolConsts.Lan.MaxNameBytes;
        while (len > 0 && (bytes[len] & 0xC0) == 0x80) len--;
        return bytes[..len];
    }

    private static byte[] ParseHex16(string hex, string field)
    {
        byte[] bytes;
        try { bytes = Convert.FromHexString(hex); }
        catch (FormatException) { throw new ArgumentException($"{field} 必须是 32 位 hex", field); }
        if (bytes.Length != ProtocolConsts.Lan.PcIdBytes)
            throw new ArgumentException($"{field} 必须是 {ProtocolConsts.Lan.PcIdBytes} 字节", field);
        return bytes;
    }
}