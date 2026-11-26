using System.Net;
using System.Security.Cryptography;
using System.Text;
using SimpleTouch.Core.Protocol;

namespace SimpleTouch.Core.Net;

/// <summary>局域网认证失败（客户端侧）：Code 对应 docs/protocol.md §1.1。</summary>
public sealed class LanAuthException : Exception
{
    public byte Code { get; }

    public LanAuthException(byte code, string message) : base(message) => Code = code;
}

/// <summary>服务端认证选项（PC = TCP Server）。</summary>
public sealed record LanAuthServerOptions(
    byte[] PcId,
    string PcName,
    Func<string?> PairingCodeProvider,
    LanDeviceBook Devices,
    Func<string?> ActiveDeviceIdProvider,
    LanAuthLimiter Limiter,
    Func<long>? NowMs = null);

/// <summary>客户端认证选项（Android = TCP Client；PC 测试客户端同构）。</summary>
public sealed record LanAuthClientOptions(
    byte[] DeviceId,
    string DeviceName,
    byte[]? Token,
    string? PairingCode,
    string? ExpectedPcId = null);

public sealed record LanAuthServerResult(
    bool Success,
    byte Error,
    string DeviceId,
    string DeviceName,
    bool Pairing,
    byte[]? IssuedToken,
    string? FailureReason);

public sealed record LanAuthClientResult(
    string PcId,
    string PcName,
    bool TokenIssued,
    byte[]? Token);

/// <summary>
/// 配对失败限流：同一来源 IP + deviceId 在 10 min 内失败 5 次 → 拒绝（code 3），
/// 直到最早失败滑出窗口。时间源可注入（单测确定性）。
/// </summary>
public sealed class LanAuthLimiter
{
    public const int MaxFailures = 5;
    public const long WindowMs = 10 * 60 * 1000;

    private readonly object _gate = new();
    private readonly Dictionary<string, Queue<long>> _failures = [];
    private readonly Func<long> _nowMs;

    public LanAuthLimiter(Func<long>? nowMs = null) =>
        _nowMs = nowMs ?? (() => DateTimeOffset.UtcNow.ToUnixTimeMilliseconds());

    public bool IsLimited(string key)
    {
        lock (_gate)
        {
            if (!_failures.TryGetValue(key, out var q)) return false;
            Prune(q);
            return q.Count >= MaxFailures;
        }
    }

    public void RecordFailure(string key)
    {
        lock (_gate)
        {
            if (!_failures.TryGetValue(key, out var q))
            {
                q = new Queue<long>();
                _failures[key] = q;
            }
            q.Enqueue(_nowMs());
            Prune(q);
        }
    }

    public void Reset(string key)
    {
        lock (_gate) _failures.Remove(key);
    }

    private void Prune(Queue<long> q)
    {
        var now = _nowMs();
        while (q.Count > 0 && now - q.Peek() > WindowMs) q.Dequeue();
    }
}

/// <summary>
/// 局域网 TCP 认证前导（协议 v1.12/0.37.0，docs/protocol.md §1.1）：
/// ServerHello / ClientAuth（令牌或配对）/ ServerResult；通过后才进入 §2 帧流。
/// 同时提供 PC 测试用客户端实现（Android 端为独立 Kotlin 实现，共用向量）。
/// </summary>
public static class LanAuth
{
    /// <summary>HMAC-SHA256(key, domain || nonceS || nonceC || deviceId)。</summary>
    public static byte[] HmacProof(byte[] key, string domain, byte[] nonceS, byte[] nonceC, byte[] deviceId) =>
        HMACSHA256.HashData(key, Concat(Encoding.ASCII.GetBytes(domain), nonceS, nonceC, deviceId));

    /// <summary>PBKDF2-HMAC-SHA256(UTF8(code), nonceS||nonceC, 120000, 32)。</summary>
    public static byte[] PairKey(string code, byte[] nonceS, byte[] nonceC) =>
        Rfc2898DeriveBytes.Pbkdf2(
            Encoding.UTF8.GetBytes(code),
            Concat(nonceS, nonceC),
            ProtocolConsts.Lan.PairingPbkdf2Iterations,
            HashAlgorithmName.SHA256,
            32);

    /// <summary>HMAC-SHA256(pairKey, "ST-TOKEN-KEY" || nonceS || nonceC)。</summary>
    public static byte[] TokenKey(byte[] pairKey, byte[] nonceS, byte[] nonceC) =>
        HMACSHA256.HashData(pairKey, Concat(Encoding.ASCII.GetBytes("ST-TOKEN-KEY"), nonceS, nonceC));

    /// <summary>AES-256-GCM 封装令牌（32B 密文 + 16B tag = 48B）。</summary>
    public static byte[] WrapToken(
        byte[] tokenKey, byte[] gcmNonce, byte[] pcId, byte[] deviceId,
        byte[] nonceS, byte[] nonceC, byte[] token)
    {
        if (token.Length != 32) throw new ArgumentException("令牌必须 32 字节", nameof(token));
        var aad = Concat(Encoding.ASCII.GetBytes("ST-TOKEN"), pcId, deviceId, nonceS, nonceC);
        var output = new byte[token.Length + 16];
        using var gcm = new AesGcm(tokenKey, 16);
        gcm.Encrypt(gcmNonce, token, output.AsSpan(0, token.Length), output.AsSpan(token.Length, 16), aad);
        return output;
    }

    /// <summary>AES-256-GCM 解封装令牌；tag 校验失败抛 <see cref="CryptographicException"/>。</summary>
    public static byte[] UnwrapToken(
        byte[] tokenKey, byte[] gcmNonce, byte[] pcId, byte[] deviceId,
        byte[] nonceS, byte[] nonceC, byte[] wrapped)
    {
        if (wrapped.Length != 48) throw new ArgumentException("封装令牌必须 48 字节", nameof(wrapped));
        var aad = Concat(Encoding.ASCII.GetBytes("ST-TOKEN"), pcId, deviceId, nonceS, nonceC);
        var token = new byte[32];
        using var gcm = new AesGcm(tokenKey, 16);
        gcm.Decrypt(
            gcmNonce,
            wrapped.AsSpan(0, 32),
            wrapped.AsSpan(32, 16),
            token,
            aad);
        return token;
    }

    // ---------- 服务端（PC） ----------

    public static async Task<LanAuthServerResult> ServerHandshakeAsync(
        Stream stream, LanAuthServerOptions options, IPEndPoint? remote, CancellationToken ct)
    {
        if (options.PcId.Length != ProtocolConsts.Lan.PcIdBytes)
            throw new ArgumentException("PcId 必须 16 字节", nameof(options));
        var pcNameBytes = Encoding.UTF8.GetBytes(options.PcName);
        if (pcNameBytes.Length > ProtocolConsts.Lan.MaxNameBytes)
            throw new ArgumentException($"PC 名称超过 {ProtocolConsts.Lan.MaxNameBytes} 字节", nameof(options));

        var nonceS = RandomNumberGenerator.GetBytes(16);
        var pairingCode = options.PairingCodeProvider();
        var pairingEnabled = !string.IsNullOrEmpty(pairingCode);
        var hello = Concat(
            Encoding.ASCII.GetBytes(ProtocolConsts.Lan.InfoMagic),
            [ProtocolConsts.Lan.PrefaceVersion, pairingEnabled ? ProtocolConsts.Lan.FlagPairingEnabled : (byte)0],
            options.PcId,
            nonceS,
            [(byte)pcNameBytes.Length],
            pcNameBytes);
        await WriteAsync(stream, hello, ct).ConfigureAwait(false);

        var magic = await ReadExactlyAsync(stream, 4, ct).ConfigureAwait(false);
        if (!magic.AsSpan().SequenceEqual(Encoding.ASCII.GetBytes(ProtocolConsts.Lan.InfoMagic)))
            return await FailAsync(stream, ProtocolConsts.Lan.AuthError.Protocol, "客户端 magic 非法", ct);

        var mode = (await ReadExactlyAsync(stream, 1, ct).ConfigureAwait(false))[0];
        var nonceC = await ReadExactlyAsync(stream, 16, ct).ConfigureAwait(false);
        var deviceId = await ReadExactlyAsync(stream, ProtocolConsts.Lan.DeviceIdBytes, ct).ConfigureAwait(false);
        var (deviceName, _) = await ReadNameAsync(stream, ct).ConfigureAwait(false);
        var proof = await ReadExactlyAsync(stream, 32, ct).ConfigureAwait(false);
        var deviceIdHex = Convert.ToHexString(deviceId).ToLowerInvariant();
        var limiterKey = $"{remote?.Address}|{deviceIdHex}";

        if (options.Limiter.IsLimited(limiterKey))
            return await FailAsync(stream, ProtocolConsts.Lan.AuthError.RateLimited, "配对失败次数过多", ct);

        var activeDevice = options.ActiveDeviceIdProvider();
        if (!string.IsNullOrEmpty(activeDevice) &&
            !string.Equals(activeDevice, deviceIdHex, StringComparison.OrdinalIgnoreCase))
            return await FailAsync(stream, ProtocolConsts.Lan.AuthError.Busy, "PC 已有其他设备会话", ct);

        if (mode == ProtocolConsts.Lan.ModeToken)
        {
            var paired = options.Devices.TryGet(deviceIdHex);
            if (paired is null || paired.Token.Length != 32)
            {
                options.Limiter.RecordFailure(limiterKey);
                return await FailAsync(stream, ProtocolConsts.Lan.AuthError.AuthFailed, "未知设备令牌", ct);
            }
            var expected = HmacProof(paired.Token, "ST-AUTH-C", nonceS, nonceC, deviceId);
            if (!CryptographicOperations.FixedTimeEquals(expected, proof))
            {
                options.Limiter.RecordFailure(limiterKey);
                return await FailAsync(stream, ProtocolConsts.Lan.AuthError.AuthFailed, "令牌证明不匹配", ct);
            }
            var proofS = HmacProof(paired.Token, "ST-AUTH-S", nonceS, nonceC, deviceId);
            await WriteAsync(stream, Concat(
                Encoding.ASCII.GetBytes(ProtocolConsts.Lan.InfoMagic), [0], proofS), ct).ConfigureAwait(false);
            options.Devices.Touch(deviceIdHex, Now(options));
            options.Limiter.Reset(limiterKey);
            return new LanAuthServerResult(true, 0, deviceIdHex, deviceName, false, null, null);
        }

        if (mode != ProtocolConsts.Lan.ModePairing)
            return await FailAsync(stream, ProtocolConsts.Lan.AuthError.Protocol, "客户端 mode 非法", ct);

        if (!pairingEnabled)
            return await FailAsync(stream, ProtocolConsts.Lan.AuthError.PairingDisabled, "PC 未设置配对码", ct);

        var pairKey = PairKey(pairingCode!, nonceS, nonceC);
        var expectedPair = HmacProof(pairKey, "ST-PAIR-C", nonceS, nonceC, deviceId);
        if (!CryptographicOperations.FixedTimeEquals(expectedPair, proof))
        {
            options.Limiter.RecordFailure(limiterKey);
            return await FailAsync(stream, ProtocolConsts.Lan.AuthError.AuthFailed, "配对码错误", ct);
        }

        var token = RandomNumberGenerator.GetBytes(32);
        var proofPairS = HmacProof(pairKey, "ST-PAIR-S", nonceS, nonceC, deviceId);
        var tokenKey = TokenKey(pairKey, nonceS, nonceC);
        var gcmNonce = RandomNumberGenerator.GetBytes(12);
        var wrapped = WrapToken(tokenKey, gcmNonce, options.PcId, deviceId, nonceS, nonceC, token);
        await WriteAsync(stream, Concat(
            Encoding.ASCII.GetBytes(ProtocolConsts.Lan.InfoMagic),
            [(byte)1], proofPairS, gcmNonce, wrapped), ct).ConfigureAwait(false);
        options.Devices.AddOrUpdate(deviceIdHex, deviceName, token, Now(options));
        options.Limiter.Reset(limiterKey);
        return new LanAuthServerResult(true, 0, deviceIdHex, deviceName, true, token, null);
    }

    private static async Task<LanAuthServerResult> FailAsync(Stream stream, byte code, string reason, CancellationToken ct)
    {
        await WriteAsync(stream, Concat(
            Encoding.ASCII.GetBytes(ProtocolConsts.Lan.ErrorMagic), [code]), ct).ConfigureAwait(false);
        return new LanAuthServerResult(false, code, "", "", false, null, reason);
    }

    // ---------- 客户端（Android / PC 测试同构） ----------

    public static async Task<LanAuthClientResult> ClientHandshakeAsync(
        Stream stream, LanAuthClientOptions options, CancellationToken ct)
    {
        if (options.DeviceId.Length != ProtocolConsts.Lan.DeviceIdBytes)
            throw new ArgumentException("DeviceId 必须 16 字节", nameof(options));
        var deviceNameBytes = Encoding.UTF8.GetBytes(options.DeviceName);
        if (deviceNameBytes.Length > ProtocolConsts.Lan.MaxNameBytes)
            throw new ArgumentException($"设备名称超过 {ProtocolConsts.Lan.MaxNameBytes} 字节", nameof(options));

        var magic = await ReadExactlyAsync(stream, 4, ct).ConfigureAwait(false);
        if (!magic.AsSpan().SequenceEqual(Encoding.ASCII.GetBytes(ProtocolConsts.Lan.InfoMagic)))
            throw new LanAuthException(ProtocolConsts.Lan.AuthError.Protocol, "ServerHello magic 非法");
        var ver = (await ReadExactlyAsync(stream, 1, ct).ConfigureAwait(false))[0];
        if (ver != ProtocolConsts.Lan.PrefaceVersion)
            throw new LanAuthException(ProtocolConsts.Lan.AuthError.Protocol, $"不支持的认证前导版本 {ver}");
        var flags = (await ReadExactlyAsync(stream, 1, ct).ConfigureAwait(false))[0];
        if ((flags & ~ProtocolConsts.Lan.FlagPairingEnabled) != 0)
            throw new LanAuthException(ProtocolConsts.Lan.AuthError.Protocol, "ServerHello flags 保留位非 0");
        var pcId = await ReadExactlyAsync(stream, ProtocolConsts.Lan.PcIdBytes, ct).ConfigureAwait(false);
        var nonceS = await ReadExactlyAsync(stream, 16, ct).ConfigureAwait(false);
        var (pcName, _) = await ReadNameAsync(stream, ct).ConfigureAwait(false);
        var pcIdHex = Convert.ToHexString(pcId).ToLowerInvariant();

        if (!string.IsNullOrEmpty(options.ExpectedPcId) &&
            !string.Equals(options.ExpectedPcId, pcIdHex, StringComparison.OrdinalIgnoreCase))
            throw new LanAuthException(ProtocolConsts.Lan.AuthError.AuthFailed, "PC 身份与已配对记录不一致");

        var mode = options.Token is { Length: 32 }
            ? ProtocolConsts.Lan.ModeToken
            : ProtocolConsts.Lan.ModePairing;
        if (mode == ProtocolConsts.Lan.ModePairing && string.IsNullOrEmpty(options.PairingCode))
            throw new LanAuthException(ProtocolConsts.Lan.AuthError.AuthFailed, "缺少配对码");
        if (mode == ProtocolConsts.Lan.ModeToken)
            options = options with { Token = options.Token!.ToArray() };

        var nonceC = RandomNumberGenerator.GetBytes(16);
        var key = mode == ProtocolConsts.Lan.ModeToken
            ? options.Token!
            : PairKey(options.PairingCode!, nonceS, nonceC);
        var domain = mode == ProtocolConsts.Lan.ModeToken ? "ST-AUTH-C" : "ST-PAIR-C";
        var proof = HmacProof(key, domain, nonceS, nonceC, options.DeviceId);
        await WriteAsync(stream, Concat(
            Encoding.ASCII.GetBytes(ProtocolConsts.Lan.InfoMagic),
            [mode], nonceC, options.DeviceId, [(byte)deviceNameBytes.Length], deviceNameBytes, proof),
            ct).ConfigureAwait(false);

        var resultMagic = await ReadExactlyAsync(stream, 4, ct).ConfigureAwait(false);
        if (resultMagic.AsSpan().SequenceEqual(Encoding.ASCII.GetBytes(ProtocolConsts.Lan.ErrorMagic)))
        {
            var code = (await ReadExactlyAsync(stream, 1, ct).ConfigureAwait(false))[0];
            throw new LanAuthException(code, $"PC 拒绝认证（code={code}）");
        }
        if (!resultMagic.AsSpan().SequenceEqual(Encoding.ASCII.GetBytes(ProtocolConsts.Lan.InfoMagic)))
            throw new LanAuthException(ProtocolConsts.Lan.AuthError.Protocol, "ServerResult magic 非法");

        var resultFlags = (await ReadExactlyAsync(stream, 1, ct).ConfigureAwait(false))[0];
        if ((resultFlags & ~1) != 0)
            throw new LanAuthException(ProtocolConsts.Lan.AuthError.Protocol, "ServerResult flags 保留位非 0");
        var proofS = await ReadExactlyAsync(stream, 32, ct).ConfigureAwait(false);
        var expectedS = HmacProof(
            key, mode == ProtocolConsts.Lan.ModeToken ? "ST-AUTH-S" : "ST-PAIR-S", nonceS, nonceC, options.DeviceId);
        if (!CryptographicOperations.FixedTimeEquals(expectedS, proofS))
            throw new LanAuthException(ProtocolConsts.Lan.AuthError.AuthFailed, "PC 认证证明不匹配");

        byte[]? issuedToken = null;
        if ((resultFlags & 1) != 0)
        {
            if (mode != ProtocolConsts.Lan.ModePairing)
                throw new LanAuthException(ProtocolConsts.Lan.AuthError.Protocol, "令牌认证不应下发新令牌");
            var gcmNonce = await ReadExactlyAsync(stream, 12, ct).ConfigureAwait(false);
            var wrapped = await ReadExactlyAsync(stream, 48, ct).ConfigureAwait(false);
            var tokenKey = TokenKey(key, nonceS, nonceC);
            issuedToken = UnwrapToken(tokenKey, gcmNonce, pcId, options.DeviceId, nonceS, nonceC, wrapped);
        }
        return new LanAuthClientResult(pcIdHex, pcName, issuedToken is not null, issuedToken);
    }

    // ---------- 流读写/拼接 ----------

    private static long Now(LanAuthServerOptions options) =>
        options.NowMs?.Invoke() ?? DateTimeOffset.UtcNow.ToUnixTimeMilliseconds();

    private static async Task WriteAsync(Stream stream, byte[] data, CancellationToken ct)
    {
        await stream.WriteAsync(data, ct).ConfigureAwait(false);
        await stream.FlushAsync(ct).ConfigureAwait(false);
    }

    private static async Task<byte[]> ReadExactlyAsync(Stream stream, int count, CancellationToken ct)
    {
        var buffer = new byte[count];
        var total = 0;
        while (total < count)
        {
            var n = await stream.ReadAsync(buffer.AsMemory(total, count - total), ct).ConfigureAwait(false);
            if (n == 0) throw new EndOfStreamException("认证前导流提前结束");
            total += n;
        }
        return buffer;
    }

    private static async Task<(string Value, byte[] Bytes)> ReadNameAsync(Stream stream, CancellationToken ct)
    {
        var len = (await ReadExactlyAsync(stream, 1, ct).ConfigureAwait(false))[0];
        if (len > ProtocolConsts.Lan.MaxNameBytes)
            throw new InvalidDataException($"名称长度 {len} 超过 {ProtocolConsts.Lan.MaxNameBytes}");
        var bytes = await ReadExactlyAsync(stream, len, ct).ConfigureAwait(false);
        return (Encoding.UTF8.GetString(bytes), bytes);
    }

    private static byte[] Concat(params byte[][] parts)
    {
        var length = parts.Sum(p => p.Length);
        var output = new byte[length];
        var offset = 0;
        foreach (var part in parts)
        {
            part.CopyTo(output, offset);
            offset += part.Length;
        }
        return output;
    }
}