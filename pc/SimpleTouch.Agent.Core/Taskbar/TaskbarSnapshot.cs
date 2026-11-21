using System.Buffers.Binary;
using System.Security.Cryptography;
using System.Text;
using SimpleTouch.Core.Protocol;

namespace SimpleTouch.Core.Taskbar;

/// <summary>
/// 任务栏快照 diff 与条目辅助（纯函数，协议 v1.6/0.24.0，平台无关可单测）。
/// </summary>
public static class TaskbarSnapshot
{
    /// <summary>
    /// 快照是否实质变化（增删/任一字段变化含顺序——手机按快照顺序渲染 dock）：
    /// PC 端轮询 diff 变化才发 SYNC（无变化零冗余帧，同 GAMEPAD_AXIS 同值跳过哲学）。
    /// </summary>
    public static bool HasChanged(IReadOnlyList<TaskbarItemInfo> oldSnapshot, IReadOnlyList<TaskbarItemInfo> newSnapshot)
        => oldSnapshot.Count != newSnapshot.Count || !oldSnapshot.SequenceEqual(newSnapshot);

    /// <summary>
    /// 标题按 UTF-8 <b>码点</b>边界截断到 [maxBytes]（emoji 代理对不拆半——UTF-16 char 迭代
    /// 按字节估算会低估增补字符，经验 #29 同源逻辑；PC 侧 char.IsSurrogatePair）。
    /// </summary>
    public static string TruncateTitle(string title, int maxBytes = Protocol.ProtocolConsts.Taskbar.TitleMaxBytes)
    {
        if (string.IsNullOrEmpty(title)) return string.Empty;
        var encoding = Encoding.UTF8;
        int total = 0;
        for (int i = 0; i < title.Length; i++)
        {
            int charLen = char.IsSurrogatePair(title, i) ? 2 : 1;
            int byteLen = encoding.GetByteCount(title, i, charLen);
            if (total + byteLen > maxBytes)
            {
                return i == 0 ? string.Empty : title[..i];
            }
            total += byteLen;
            if (charLen == 2) i++; // 跳过代理对低位
        }
        return title;
    }

    /// <summary>iconId 计算：MD5(UTF-8(小写规范化标识)) 前 16 字节 → 32 位小写 hex（双端缓存键统一小写）。</summary>
    public static string ComputeIconId(string identity)
    {
        var bytes = MD5.HashData(Encoding.UTF8.GetBytes(identity.ToLowerInvariant()));
        return Convert.ToHexString(bytes).ToLowerInvariant();
    }

    /// <summary>稳定条目 id（固定项）：UTF-8(.lnk 路径小写) MD5 前 8 字节为 u64（跨会话稳定）。</summary>
    public static long StableItemId(string path)
    {
        var hash = MD5.HashData(Encoding.UTF8.GetBytes(path.ToLowerInvariant()));
        return (long)BinaryPrimitives.ReadUInt64LittleEndian(hash);
    }
}
