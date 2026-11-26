using System.Security.Cryptography;

namespace SimpleTouch.Core.Net;

/// <summary>
/// PC 配对码（协议 v1.12/0.37.0）：6–32 位 ASCII 字母/数字，区分大小写。
/// 默认生成 8 位，避开易混淆字符（0/O/1/I）。
/// </summary>
public static class LanPairingCode
{
    public const int MinLength = 6;
    public const int MaxLength = 32;
    public const int DefaultLength = 8;

    private const string Alphabet = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";

    /// <summary>仅允许 ASCII 字母/数字，长度 6..32。</summary>
    public static bool IsValid(string? code) =>
        code is { Length: >= MinLength and <= MaxLength } &&
        code.All(c => c is >= '0' and <= '9' or >= 'A' and <= 'Z' or >= 'a' and <= 'z');

    /// <summary>生成 8 位随机配对码（无歧义字母表）。</summary>
    public static string Generate()
    {
        var chars = new char[DefaultLength];
        var bytes = RandomNumberGenerator.GetBytes(DefaultLength);
        for (var i = 0; i < chars.Length; i++)
            chars[i] = Alphabet[bytes[i] % Alphabet.Length];
        return new string(chars);
    }
}