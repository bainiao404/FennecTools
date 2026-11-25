using System.Text.Json;
using SimpleTouch.Core.Net;
using SimpleTouch.Core.Protocol;
using Xunit;

namespace SimpleTouch.Agent.Tests;

public class LanAuthTests
{
    private static string FindProtocolFile(string name)
    {
        var dir = new DirectoryInfo(AppContext.BaseDirectory);
        while (dir is not null)
        {
            var candidate = Path.Combine(dir.FullName, "docs", "protocol", name);
            if (File.Exists(candidate)) return candidate;
            dir = dir.Parent;
        }
        throw new FileNotFoundException($"未找到 docs/protocol/{name}（自 {AppContext.BaseDirectory} 向上查找）");
    }

    private static byte[] Hex(string value) => Convert.FromHexString(value);

    [Fact]
    public void 认证向量_令牌证明与配对密钥_AES封装()
    {
        using var doc = JsonDocument.Parse(File.ReadAllText(FindProtocolFile("lan-auth-vectors.json")));
        var vectors = doc.RootElement.GetProperty("vectors");

        var tokenVector = vectors.EnumerateArray().First(v => v.GetProperty("name").GetString() == "token_auth");
        var token = Hex(tokenVector.GetProperty("tokenHex").GetString()!);
        var pcId = Hex(tokenVector.GetProperty("pcIdHex").GetString()!);
        var deviceId = Hex(tokenVector.GetProperty("deviceIdHex").GetString()!);
        var nonceS = Hex(tokenVector.GetProperty("nonceSHex").GetString()!);
        var nonceC = Hex(tokenVector.GetProperty("nonceCHex").GetString()!);
        Assert.Equal(
            Hex(tokenVector.GetProperty("proofClientHex").GetString()!),
            LanAuth.HmacProof(token, "ST-AUTH-C", nonceS, nonceC, deviceId));
        Assert.Equal(
            Hex(tokenVector.GetProperty("proofServerHex").GetString()!),
            LanAuth.HmacProof(token, "ST-AUTH-S", nonceS, nonceC, deviceId));

        var pairing = vectors.EnumerateArray().First(v => v.GetProperty("name").GetString() == "pairing");
        var code = pairing.GetProperty("code").GetString()!;
        var pairKey = LanAuth.PairKey(code, nonceS, nonceC);
        Assert.Equal(Hex(pairing.GetProperty("pairKeyHex").GetString()!), pairKey);
        Assert.Equal(
            Hex(pairing.GetProperty("proofClientHex").GetString()!),
            LanAuth.HmacProof(pairKey, "ST-PAIR-C", nonceS, nonceC, deviceId));
        Assert.Equal(
            Hex(pairing.GetProperty("proofServerHex").GetString()!),
            LanAuth.HmacProof(pairKey, "ST-PAIR-S", nonceS, nonceC, deviceId));

        var tokenKey = LanAuth.TokenKey(pairKey, nonceS, nonceC);
        Assert.Equal(Hex(pairing.GetProperty("tokenKeyHex").GetString()!), tokenKey);
        var issued = Hex(pairing.GetProperty("issuedTokenHex").GetString()!);
        var gcmNonce = Hex(pairing.GetProperty("gcmNonceHex").GetString()!);
        var wrapped = LanAuth.WrapToken(tokenKey, gcmNonce, pcId, deviceId, nonceS, nonceC, issued);
        Assert.Equal(Hex(pairing.GetProperty("wrappedTokenHex").GetString()!), wrapped);
        Assert.Equal(issued, LanAuth.UnwrapToken(tokenKey, gcmNonce, pcId, deviceId, nonceS, nonceC, wrapped));
    }

    [Fact]
    public void 限流_五次失败后锁定_窗口滑出后解除()
    {
        long now = 1_000_000;
        var limiter = new LanAuthLimiter(() => now);
        const string key = "192.168.1.20|00112233445566778899aabbccddeeff";
        for (var i = 0; i < LanAuthLimiter.MaxFailures - 1; i++)
        {
            limiter.RecordFailure(key);
            Assert.False(limiter.IsLimited(key));
        }
        limiter.RecordFailure(key);
        Assert.True(limiter.IsLimited(key));

        now += LanAuthLimiter.WindowMs + 1;
        Assert.False(limiter.IsLimited(key));
    }

    [Fact]
    public void 限流_成功认证重置()
    {
        var limiter = new LanAuthLimiter(() => 1_000);
        limiter.RecordFailure("k");
        limiter.RecordFailure("k");
        limiter.Reset("k");
        Assert.False(limiter.IsLimited("k"));
    }
}