using System.Text;
using SimpleTouch.Core.Protocol;
using SimpleTouch.Core.Taskbar;
using Xunit;

namespace SimpleTouch.Agent.Tests;

/// <summary>任务栏快照 diff/标题截断/iconId 稳定 id 单测（纯函数，0.24.0）。</summary>
public class TaskbarSnapshotTests
{
    private static TaskbarItemInfo Item(long id, byte state, string title = "T") =>
        new(id, state, "0123456789abcdef0123456789abcdef", title);

    [Fact]
    public void HasChanged_增删与状态与顺序变化_检出()
    {
        var a = new[] { Item(1, ProtocolConsts.Taskbar.ItemState.Foreground), Item(2, ProtocolConsts.Taskbar.ItemState.Normal) };
        Assert.False(TaskbarSnapshot.HasChanged(a, a));
        // 完全相同内容的新实例：无变化（record 值相等）
        var a2 = new[] { Item(1, ProtocolConsts.Taskbar.ItemState.Foreground), Item(2, ProtocolConsts.Taskbar.ItemState.Normal) };
        Assert.False(TaskbarSnapshot.HasChanged(a, a2));
        // 删除条目
        Assert.True(TaskbarSnapshot.HasChanged(a, a[..1]));
        // 状态变化（前台切换）
        var fgSwitch = new[] { Item(1, ProtocolConsts.Taskbar.ItemState.Normal), Item(2, ProtocolConsts.Taskbar.ItemState.Foreground) };
        Assert.True(TaskbarSnapshot.HasChanged(a, fgSwitch));
        // 顺序变化（dock 渲染顺序即快照顺序）
        var reordered = new[] { Item(2, ProtocolConsts.Taskbar.ItemState.Normal), Item(1, ProtocolConsts.Taskbar.ItemState.Foreground) };
        Assert.True(TaskbarSnapshot.HasChanged(a, reordered));
        Assert.False(TaskbarSnapshot.HasChanged([], []));
    }

    [Fact]
    public void TruncateTitle_码点边界截断_emoji不拆半()
    {
        // 60 字节上限：中文 3B/字 → 恰好 20 字
        Assert.Equal(new string('中', 20), TaskbarSnapshot.TruncateTitle(new string('中', 21)));
        // emoji（4B/枚举）：14 枚 emoji=56B，第 15 枚放不下（60-56=4 恰好放得下？15×4=60 恰好=60 → 全保留）
        var emoji = string.Concat(Enumerable.Repeat("\U0001F600", 15)); // 😀 ×15 = 60B
        Assert.Equal(emoji, TaskbarSnapshot.TruncateTitle(emoji));
        var emojiOver = string.Concat(Enumerable.Repeat("\U0001F600", 16)); // 64B → 截到 15 枚
        Assert.Equal(emoji, TaskbarSnapshot.TruncateTitle(emojiOver));
        // 代理对不拆半：A + emoji 超限时截到 A
        var mixed = "A\U0001F600"; // 1+4=5B → 上限 4 时截到 "A"
        Assert.Equal("A", TaskbarSnapshot.TruncateTitle(mixed, 4));
        // 空与短串原样
        Assert.Equal(string.Empty, TaskbarSnapshot.TruncateTitle(""));
        Assert.Equal("ab", TaskbarSnapshot.TruncateTitle("ab", 4));
    }

    [Fact]
    public void ComputeIconId_小写规范化_同路径异大小写同键()
    {
        var id1 = TaskbarSnapshot.ComputeIconId(@"C:\Windows\System32\notepad.exe");
        var id2 = TaskbarSnapshot.ComputeIconId(@"c:\windows\SYSTEM32\NOTEPAD.EXE");
        Assert.Equal(id1, id2);
        Assert.Equal(32, id1.Length);
        Assert.Equal(id1, id1.ToLowerInvariant());
        // 双端同源：与 Android 侧 MD5 约定一致（UTF-8(小写标识) MD5 → hex）
        var expected = Convert.ToHexString(
            System.Security.Cryptography.MD5.HashData(Encoding.UTF8.GetBytes(@"c:\windows\system32\notepad.exe"))).ToLowerInvariant();
        Assert.Equal(expected, id1);
    }

    [Fact]
    public void StableItemId_路径小写稳定()
    {
        var id1 = TaskbarSnapshot.StableItemId(@"C:\Users\X\AppData\...\Paint.lnk");
        var id2 = TaskbarSnapshot.StableItemId(@"c:\users\x\appdata\...\PAINT.lnk");
        Assert.Equal(id1, id2);
        Assert.NotEqual(0L, id1);
    }
}
