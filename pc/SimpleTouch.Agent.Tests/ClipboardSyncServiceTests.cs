using System.Collections.Concurrent;
using System.Text;
using SimpleTouch.Core;
using SimpleTouch.Core.Clipboard;
using SimpleTouch.Core.Protocol;
using Xunit;

namespace SimpleTouch.Agent.Tests;

/// <summary>
/// 剪贴板推送服务（0.30.0）：串行队列不交错、latest-wins、caps 门控、超限跳过、ACK 更新记录。
/// 用假 sender 收集发出帧，不依赖真实链路与剪贴板。
/// </summary>
public class ClipboardSyncServiceTests
{
    /// <summary>假发送器：记录帧并可在发送中注入延迟（模拟慢链路，暴露交错问题）。</summary>
    private sealed class FakeSender
    {
        public readonly ConcurrentQueue<ProtocolMessage> Frames = new();
        public readonly ConcurrentQueue<string> Timeline = new();
        public int DelayMs { get; set; }

        public async Task SendAsync(ProtocolMessage message, CancellationToken ct)
        {
            Timeline.Enqueue($"{DateTime.UtcNow.Ticks}:{message.GetType().Name}");
            if (DelayMs > 0) await Task.Delay(DelayMs, ct);
            Frames.Enqueue(message);
        }

        public List<ProtocolMessage> Snapshot() => Frames.ToArray().ToList();
    }

    private static ClipboardSnapshot Text(string s) => new(ClipboardKind.Text, s, null);

    /// <summary>构造一个「有内容的小 PNG」快照（内容任意，服务不解码）。</summary>
    private static ClipboardSnapshot Image(int bytes = 9000)
    {
        var png = new byte[bytes];
        png[0] = 0x89; png[1] = 0x50; png[2] = 0x4E; png[3] = 0x47;
        return new ClipboardSnapshot(ClipboardKind.Image, null, png, 100, 80);
    }

    private static int AllCaps =>
        ProtocolConsts.CapsBits.TextInject | ProtocolConsts.CapsBits.Clipboard | ProtocolConsts.CapsBits.ClipboardImage;

    [Fact]
    public async Task 文本推送_单帧FIN与多帧FIN()
    {
        var sender = new FakeSender();
        var service = new ClipboardSyncService(() => ClipboardSnapshot.None, sender.SendAsync);
        try
        {
            service.SetPeerCaps(AllCaps);
            service.OnClipboardChanged(Text("hello"));
            await service.WhenIdleAsync();

            var frames = sender.Snapshot();
            Assert.Single(frames);
            var clip = Assert.IsType<ClipboardSetMessage>(frames[0]);
            Assert.True(clip.Fin);
            Assert.Equal("hello", Encoding.UTF8.GetString(clip.Data));

            Assert.Single(service.Records);
            Assert.Equal(ClipboardPushState.Delivered, service.Records[0].State);
            Assert.Equal(5, service.Records[0].TextChars);
        }
        finally
        {
            await service.DisposeAsync();
        }
    }

    [Fact]
    public async Task 长文本_按码点边界分帧且仅末帧FIN()
    {
        var sender = new FakeSender();
        var service = new ClipboardSyncService(() => ClipboardSnapshot.None, sender.SendAsync);
        try
        {
            service.SetPeerCaps(AllCaps);
            var longText = string.Concat(Enumerable.Repeat("剪贴板同步测试", 400)); // ≈ 8400B（> 单帧 4095B）
            service.OnClipboardChanged(Text(longText));
            await service.WhenIdleAsync();

            var frames = sender.Snapshot().Cast<ClipboardSetMessage>().ToList();
            Assert.True(frames.Count > 1, $"应分帧，实际 {frames.Count} 帧");
            for (var i = 0; i < frames.Count; i++)
                Assert.Equal(i == frames.Count - 1, frames[i].Fin);
            var joined = string.Concat(frames.Select(f => Encoding.UTF8.GetString(f.Data)));
            Assert.Equal(longText, joined);
        }
        finally
        {
            await service.DisposeAsync();
        }
    }

    [Fact]
    public async Task 并发两次复制_帧序列不交错()
    {
        // 关键回归：0.29.x 每次变更各起 Task.Run，两组分帧会交错 → 手机端拼接串味
        var sender = new FakeSender { DelayMs = 5 };
        var service = new ClipboardSyncService(() => ClipboardSnapshot.None, sender.SendAsync);
        try
        {
            service.SetPeerCaps(AllCaps);
            var first = string.Concat(Enumerable.Repeat("A", 9000));  // 3 帧
            var second = string.Concat(Enumerable.Repeat("B", 9000)); // 3 帧
            service.OnClipboardChanged(Text(first));
            service.OnClipboardChanged(Text(second)); // 快速第二次复制
            await service.WhenIdleAsync();

            var frames = sender.Snapshot().Cast<ClipboardSetMessage>().ToList();
            // latest-wins：第一份可能被第二份替换（若尚未开始）；无论哪种，链路里只能出现一种内容
            var payloads = frames.Select(f => Encoding.UTF8.GetString(f.Data)).ToList();
            var distinctChars = payloads.SelectMany(p => p).Distinct().ToList();
            Assert.Single(distinctChars); // 全 A 或全 B，绝不交错
            Assert.True(frames[^1].Fin);
            // 中间帧不得出现 FIN（若被判为最后一帧则说明序列被切断）
            for (var i = 0; i < frames.Count - 1; i++) Assert.False(frames[i].Fin);
        }
        finally
        {
            await service.DisposeAsync();
        }
    }

    [Fact]
    public async Task latest_wins_队列中只发最新一条()
    {
        var sender = new FakeSender { DelayMs = 30 };
        var service = new ClipboardSyncService(() => ClipboardSnapshot.None, sender.SendAsync);
        try
        {
            service.SetPeerCaps(AllCaps);
            service.OnClipboardChanged(Text("first"));
            await Task.Delay(5); // 让第一条进入发送
            service.OnClipboardChanged(Text("second"));
            service.OnClipboardChanged(Text("third"));
            await service.WhenIdleAsync();

            var contents = sender.Snapshot().Cast<ClipboardSetMessage>()
                .Select(f => Encoding.UTF8.GetString(f.Data)).ToList();
            Assert.Equal(new[] { "first", "third" }, contents); // second 被 third 覆盖
        }
        finally
        {
            await service.DisposeAsync();
        }
    }

    [Fact]
    public async Task 图片推送_分帧且末帧FIN_总字节数与total一致()
    {
        var sender = new FakeSender();
        var service = new ClipboardSyncService(() => ClipboardSnapshot.None, sender.SendAsync);
        try
        {
            service.SetPeerCaps(AllCaps);
            var snapshot = Image(9000);
            service.OnClipboardChanged(snapshot);
            await service.WhenIdleAsync();

            var frames = sender.Snapshot().Cast<ClipboardImageMessage>().ToList();
            Assert.True(frames.Count >= 3, $"9000B 应至少 3 帧，实际 {frames.Count}");
            Assert.All(frames, f => Assert.Equal(9000, f.Total));
            Assert.Single(frames.Select(f => f.Id).Distinct());
            for (var i = 0; i < frames.Count; i++) Assert.Equal(i == frames.Count - 1, frames[i].Fin);
            Assert.Equal(9000, frames.Sum(f => f.Data.Length));

            var rec = Assert.Single(service.Records);
            Assert.Equal(ClipboardPushState.Sent, rec.State); // 等待 ACK
            Assert.Equal(snapshot.Width, rec.Width);

            // ACK 已入库 → Delivered
            service.OnImageAck(frames[0].Id, ProtocolConsts.ClipboardImage.Result.Ok);
            Assert.Equal(ClipboardPushState.Delivered, service.Records[0].State);
        }
        finally
        {
            await service.DisposeAsync();
        }
    }

    [Fact]
    public async Task 对端无图片caps_不推图并记失败()
    {
        var sender = new FakeSender();
        var service = new ClipboardSyncService(() => ClipboardSnapshot.None, sender.SendAsync);
        try
        {
            // 仅文本 caps（0.29.x 及更早 APK 的形态）
            service.SetPeerCaps(ProtocolConsts.CapsBits.Clipboard | ProtocolConsts.CapsBits.TextInject);
            service.OnClipboardChanged(Image());
            await service.WhenIdleAsync();

            Assert.Empty(sender.Snapshot());
            var rec = Assert.Single(service.Records);
            Assert.Equal(ClipboardPushState.Failed, rec.State);
            Assert.Contains("不支持", rec.Detail);
        }
        finally
        {
            await service.DisposeAsync();
        }
    }

    [Fact]
    public async Task 图片超设置上限_跳过推送()
    {
        var sender = new FakeSender();
        var service = new ClipboardSyncService(() => ClipboardSnapshot.None, sender.SendAsync) { ImageMaxKb = 512 };
        try
        {
            service.SetPeerCaps(AllCaps);
            service.OnClipboardChanged(Image(600 * 1024));
            await service.WhenIdleAsync();
            Assert.Empty(sender.Snapshot());
            Assert.Equal(ClipboardPushState.Failed, Assert.Single(service.Records).State);
        }
        finally
        {
            await service.DisposeAsync();
        }
    }

    [Fact]
    public async Task 文本超512KB_跳过推送()
    {
        var sender = new FakeSender();
        var service = new ClipboardSyncService(() => ClipboardSnapshot.None, sender.SendAsync);
        try
        {
            service.SetPeerCaps(AllCaps);
            // 中文 3 字节/字符 → 180k 字符 ≈ 540KB
            service.OnClipboardChanged(Text(new string('剪', 180_000)));
            await service.WhenIdleAsync();
            Assert.Empty(sender.Snapshot());
            Assert.Equal(ClipboardPushState.Failed, Assert.Single(service.Records).State);
        }
        finally
        {
            await service.DisposeAsync();
        }
    }

    [Fact]
    public async Task 开关关闭_不推送()
    {
        var sender = new FakeSender();
        var service = new ClipboardSyncService(() => ClipboardSnapshot.None, sender.SendAsync)
        {
            TextEnabled = false,
        };
        try
        {
            service.SetPeerCaps(AllCaps);
            service.OnClipboardChanged(Text("blocked"));
            await service.WhenIdleAsync();
            Assert.Empty(sender.Snapshot());
        }
        finally
        {
            await service.DisposeAsync();
        }
    }

    [Fact]
    public async Task 防回环_手机推来的同内容不回推()
    {
        var sender = new FakeSender();
        var service = new ClipboardSyncService(() => ClipboardSnapshot.None, sender.SendAsync);
        try
        {
            service.SetPeerCaps(AllCaps);
            service.NotePhonePushedText("from-phone");
            service.OnClipboardChanged(Text("from-phone"));
            await service.WhenIdleAsync();
            Assert.Empty(sender.Snapshot());
        }
        finally
        {
            await service.DisposeAsync();
        }
    }

    [Fact]
    public async Task 防回环_快捷粘贴写入的图片不回推()
    {
        var sender = new FakeSender();
        var service = new ClipboardSyncService(() => ClipboardSnapshot.None, sender.SendAsync);
        try
        {
            service.SetPeerCaps(AllCaps);
            var pasted = Image(9000);
            service.NotePhonePushedContent(pasted); // 手机快捷粘贴写剪贴板前登记
            service.OnClipboardChanged(pasted);    // 监听随后捕获到同图
            await service.WhenIdleAsync();
            Assert.Empty(sender.Snapshot());

            // 不同图片仍正常推送（防回环不误伤）
            service.OnClipboardChanged(Image(9001));
            await service.WhenIdleAsync();
            var frames = sender.Snapshot();
            Assert.NotEmpty(frames);
            Assert.IsType<ClipboardImageMessage>(frames[0]);
        }
        finally
        {
            await service.DisposeAsync();
        }
    }

    [Fact]
    public async Task 未连接时不推送_连接后补推当前剪贴板()
    {
        var sender = new FakeSender();
        var current = Text("already-copied");
        var service = new ClipboardSyncService(() => current, sender.SendAsync);
        try
        {
            service.OnClipboardChanged(Text("while-disconnected"));
            await Task.Delay(50);
            Assert.Empty(sender.Snapshot()); // 未连接：不入队

            service.OnSessionStarted(AllCaps); // PushOnConnect 默认 true → 补推 current
            await service.WhenIdleAsync();

            var frames = sender.Snapshot().Cast<ClipboardSetMessage>().ToList();
            Assert.Single(frames);
            Assert.Equal("already-copied", Encoding.UTF8.GetString(frames[0].Data));
        }
        finally
        {
            await service.DisposeAsync();
        }
    }

    [Fact]
    public async Task 补推开关关闭_连接时不补推()
    {
        var sender = new FakeSender();
        var service = new ClipboardSyncService(() => Text("already-copied"), sender.SendAsync)
        {
            PushOnConnect = false,
        };
        try
        {
            service.OnSessionStarted(AllCaps);
            await Task.Delay(80);
            Assert.Empty(sender.Snapshot());
        }
        finally
        {
            await service.DisposeAsync();
        }
    }

    [Fact]
    public async Task 记录环形上限50条()
    {
        var sender = new FakeSender();
        var service = new ClipboardSyncService(() => ClipboardSnapshot.None, sender.SendAsync);
        try
        {
            service.SetPeerCaps(AllCaps);
            for (var i = 0; i < ClipboardSyncService.MaxRecords + 10; i++)
            {
                service.OnClipboardChanged(Text($"item-{i}"));
                await service.WhenIdleAsync();
            }
            Assert.Equal(ClipboardSyncService.MaxRecords, service.Records.Count);
            // 最新一条在末尾（内部按时间正序存储；UI 侧自行倒序）
            Assert.Equal("item-59".Length, service.Records[^1].TextChars);
        }
        finally
        {
            await service.DisposeAsync();
        }
    }

    [Fact]
    public async Task 断线时未完成图片记为失败()
    {
        var sender = new FakeSender { DelayMs = 20 };
        var service = new ClipboardSyncService(() => ClipboardSnapshot.None, sender.SendAsync);
        try
        {
            service.SetPeerCaps(AllCaps);
            service.OnClipboardChanged(Image(60_000)); // 多帧，够慢
            await Task.Delay(30);
            service.OnSessionEnded();
            await Task.Delay(150);
            var record = service.Records.LastOrDefault(r => r.Kind == ClipboardKind.Image);
            Assert.NotNull(record);
            Assert.Equal(ClipboardPushState.Failed, record!.State);
            Assert.Equal("连接断开", record.Detail);
        }
        finally
        {
            await service.DisposeAsync();
        }
    }
}