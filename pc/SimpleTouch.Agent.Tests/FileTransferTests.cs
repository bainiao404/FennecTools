using System.Buffers.Binary;
using SimpleTouch.Core;
using SimpleTouch.Core.FileTransfer;
using SimpleTouch.Core.Protocol;
using Xunit;

namespace SimpleTouch.Agent.Tests;

/// <summary>内存环回传输对：一端 SendFrameAsync 即投递到对端 FrameReceived（await Task.Yield 让出调度）。</summary>
internal sealed class LoopbackTransport : ITransport
{
    private LoopbackTransport? _peer;

    public event Action<ParsedFrame>? FrameReceived;
    public event Action<Exception?>? Disconnected;

    public Task ConnectAsync(CancellationToken ct = default) => Task.CompletedTask;

    public async Task SendFrameAsync(byte type, byte seq, ReadOnlyMemory<byte> payload, CancellationToken ct = default)
    {
        var frame = new byte[ProtocolConsts.FrameHeaderSize + payload.Length];
        BinaryPrimitives.WriteUInt16LittleEndian(frame, (ushort)payload.Length);
        frame[2] = type;
        frame[3] = seq;
        payload.CopyTo(frame.AsMemory(ProtocolConsts.FrameHeaderSize));
        await Task.Yield(); // 让出执行：与真实 BT 链路的异步投递节奏一致
        _peer?.FrameReceived?.Invoke(FrameCodec.Decode(frame));
    }

    public Task StartReceivingAsync(CancellationToken ct = default) => Task.CompletedTask;

    public ValueTask DisposeAsync()
    {
        Disconnected?.Invoke(null);
        return ValueTask.CompletedTask;
    }

    public static (LoopbackTransport A, LoopbackTransport B) CreatePair()
    {
        var a = new LoopbackTransport();
        var b = new LoopbackTransport();
        a._peer = b;
        b._peer = a;
        return (a, b);
    }
}

public class FileTransferTests
{
    private static string TempRoot()
    {
        var root = Path.Combine(Path.GetTempPath(), $"st-file-{Guid.NewGuid():N}");
        Directory.CreateDirectory(root);
        return root;
    }

    private static (FileTransferManager A, FileTransferManager B, ProtocolSession SA, ProtocolSession SB) BuildPair(string root)
    {
        var (tA, tB) = LoopbackTransport.CreatePair();
        var sA = new ProtocolSession(tA);
        var sB = new ProtocolSession(tB);
        var mgrA = new FileTransferManager(sA, () => Path.Combine(root, "unused"));
        var mgrB = new FileTransferManager(sB, () => Path.Combine(root, "recv"));
        sA.MessageReceived += m => mgrA.HandleFrame(m);
        sB.MessageReceived += m => mgrB.HandleFrame(m);
        return (mgrA, mgrB, sA, sB);
    }

    /// <summary>接收方向 Active 且已有数据落地（给取消/忙测试一个确定的推进点）。</summary>
    private static Task WhenReceivingStarted(FileTransferManager mgrB)
    {
        var tcs = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        mgrB.TransferUpdated += p =>
        {
            if (p.Direction == FileTransferDirection.Receive && p.State == FileTransferState.Active && p.BytesDone > 0)
                tcs.TrySetResult();
        };
        return tcs.Task;
    }

    [Fact]
    public async Task 端到端_发送接收_校验通过并落盘()
    {
        var root = TempRoot();
        try
        {
            var (mgrA, mgrB, _, _) = BuildPair(root);
            var src = Path.Combine(root, "测试文档.txt");
            var content = string.Join("\n", Enumerable.Range(0, 2000).Select(i => $"第{i}行 SimpleTouch 文件互传 你好"));
            await File.WriteAllTextAsync(src, content);

            var final = await mgrA.SendFileAsync(src);

            Assert.Equal(FileTransferState.Completed, final.State);
            var received = Path.Combine(root, "recv", "测试文档.txt");
            Assert.True(File.Exists(received), "接收文件应已落盘");
            Assert.Equal(await File.ReadAllTextAsync(src), await File.ReadAllTextAsync(received));
            Assert.Empty(Directory.GetFiles(Path.Combine(root, "recv"), "*.stpart"));
        }
        finally { Directory.Delete(root, true); }
    }

    [Fact]
    public async Task 端到端_空文件_立即完成()
    {
        var root = TempRoot();
        try
        {
            var (mgrA, mgrB, _, _) = BuildPair(root);
            var src = Path.Combine(root, "empty.bin");
            await File.WriteAllBytesAsync(src, Array.Empty<byte>());

            var final = await mgrA.SendFileAsync(src);

            Assert.Equal(FileTransferState.Completed, final.State);
            var received = Path.Combine(root, "recv", "empty.bin");
            Assert.True(File.Exists(received));
            Assert.Equal(0, new FileInfo(received).Length);
        }
        finally { Directory.Delete(root, true); }
    }

    [Fact]
    public async Task 端到端_重名避让_第二次加序号()
    {
        var root = TempRoot();
        try
        {
            var (mgrA, mgrB, _, _) = BuildPair(root);
            var src = Path.Combine(root, "same.txt");
            await File.WriteAllTextAsync(src, "v1");
            Assert.Equal(FileTransferState.Completed, (await mgrA.SendFileAsync(src)).State);
            await File.WriteAllTextAsync(src, "v2 content longer");
            Assert.Equal(FileTransferState.Completed, (await mgrA.SendFileAsync(src)).State);

            var recvDir = Path.Combine(root, "recv");
            Assert.True(File.Exists(Path.Combine(recvDir, "same.txt")));
            Assert.True(File.Exists(Path.Combine(recvDir, "same (1).txt")));
            Assert.Equal("v1", await File.ReadAllTextAsync(Path.Combine(recvDir, "same.txt")));
        }
        finally { Directory.Delete(root, true); }
    }

    [Fact]
    public async Task 接收方取消_发送方终态Cancelled且无半成品()
    {
        var root = TempRoot();
        try
        {
            var (mgrA, mgrB, _, _) = BuildPair(root);
            var src = Path.Combine(root, "big.bin");
            var data = new byte[2 * 1024 * 1024];
            new Random(42).NextBytes(data);
            await File.WriteAllBytesAsync(src, data);

            var sendTask = mgrA.SendFileAsync(src);
            await WhenReceivingStarted(mgrB).WaitAsync(TimeSpan.FromSeconds(10));
            mgrB.Cancel();

            var result = await sendTask.WaitAsync(TimeSpan.FromSeconds(10));
            Assert.Equal(FileTransferState.Cancelled, result.State);
            Assert.Empty(Directory.GetFiles(Path.Combine(root, "recv")));
        }
        finally { Directory.Delete(root, true); }
    }

    [Fact]
    public async Task 忙_发送中收到新OFFER_回BUSY()
    {
        var root = TempRoot();
        try
        {
            var (mgrA, mgrB, sA, sB) = BuildPair(root);
            var src = Path.Combine(root, "big.bin");
            var data = new byte[2 * 1024 * 1024];
            new Random(7).NextBytes(data);
            await File.WriteAllBytesAsync(src, data);

            var busyTcs = new TaskCompletionSource<FileAcceptMessage>(TaskCreationOptions.RunContinuationsAsynchronously);
            sB.MessageReceived += m =>
            {
                if (m is FileAcceptMessage a && a.Result == ProtocolConsts.FileTransfer.AcceptResult.Busy)
                    busyTcs.TrySetResult(a);
            };

            var sendTask = mgrA.SendFileAsync(src);
            await WhenReceivingStarted(mgrB).WaitAsync(TimeSpan.FromSeconds(10));

            // 并发 OFFER 直接注入 mgrA 的帧入口（同会话第二传输）
            mgrA.HandleFrame(new FileOfferMessage(9, "other.bin", 100, new byte[32]));
            var busy = await busyTcs.Task.WaitAsync(TimeSpan.FromSeconds(5));
            Assert.Equal(9, busy.TransferId);

            mgrB.Cancel();
            var result = await sendTask.WaitAsync(TimeSpan.FromSeconds(10));
            Assert.Equal(FileTransferState.Cancelled, result.State);
        }
        finally { Directory.Delete(root, true); }
    }

    [Fact]
    public async Task 已有传输时SendFileAsync抛异常()
    {
        var root = TempRoot();
        try
        {
            var (mgrA, mgrB, _, _) = BuildPair(root);
            var src = Path.Combine(root, "big.bin");
            var data = new byte[2 * 1024 * 1024];
            new Random(3).NextBytes(data);
            await File.WriteAllBytesAsync(src, data);

            var sendTask = mgrA.SendFileAsync(src);
            await WhenReceivingStarted(mgrB).WaitAsync(TimeSpan.FromSeconds(10));

            await Assert.ThrowsAsync<InvalidOperationException>(() => mgrA.SendFileAsync(src));

            mgrB.Cancel();
            await sendTask.WaitAsync(TimeSpan.FromSeconds(10));
        }
        finally { Directory.Delete(root, true); }
    }

    // ---------------------------------------------------------------- 编解码负例

    [Fact]
    public void FILE_DATA_空数据块_编码抛异常()
    {
        Assert.Throws<InvalidOperationException>(() =>
            FrameCodec.Encode(new FileDataMessage(1, Array.Empty<byte>()), 0));
    }

    [Fact]
    public void FILE_DATA_数据块超4095_编码抛异常()
    {
        Assert.Throws<InvalidOperationException>(() =>
            FrameCodec.Encode(new FileDataMessage(1, new byte[ProtocolConsts.FileTransfer.MaxChunkDataBytes + 1]), 0));
    }

    [Fact]
    public void FILE_OFFER_文件名超255字节_编码抛异常()
    {
        var msg = new FileOfferMessage(1, new string('文', 90), 10, new byte[32]); // 270 字节
        Assert.Throws<InvalidOperationException>(() => FrameCodec.Encode(msg, 0));
    }

    [Fact]
    public void FILE_OFFER_摘要长度错误_编码抛异常()
    {
        var msg = new FileOfferMessage(1, "a.txt", 10, new byte[31]);
        Assert.Throws<InvalidOperationException>(() => FrameCodec.Encode(msg, 0));
    }

    [Fact]
    public void FILE_OFFER_向量字段断言()
    {
        var frame = FrameCodec.Decode(Convert.FromHexString(
            "34003110010AE68AA5E5918A2E7478740010000000000000E3B0C44298FC1C149AFBF4C8996FB92427AE41E4649B934CA495991B7852B855"));
        var offer = Assert.IsType<FileOfferMessage>(frame.Message);
        Assert.Equal(1, offer.TransferId);
        Assert.Equal("报告.txt", offer.Name);
        Assert.Equal(4096, offer.Size);
        Assert.Equal(32, offer.Sha256.Length);
    }

    // ---------------------------------------------------------------- 工具函数

    [Fact]
    public void 消毒_保留正常文件名()
    {
        Assert.Equal("报告.txt", FileTransferManager.SanitizeFileName("报告.txt"));
        Assert.Equal("plain.bin", FileTransferManager.SanitizeFileName("plain.bin"));
    }

    [Fact]
    public void 消毒_替换非法字符()
    {
        Assert.Equal("a_b_c_d.txt", FileTransferManager.SanitizeFileName("a<b>c|d.txt"));
        // "e:" 被视为盘符成分剥除（Path.GetFileName 语义），残余非法字符 :*? 逐个替换
        Assert.Equal("f_g_h.txt", FileTransferManager.SanitizeFileName("e:f*g?h.txt"));
    }

    [Fact]
    public void 消毒_剥目录成分与空回退()
    {
        Assert.Equal("passwd", FileTransferManager.SanitizeFileName("../etc/passwd"));
        Assert.Equal("evil.txt", FileTransferManager.SanitizeFileName("..\\evil.txt"));
        Assert.Equal("file", FileTransferManager.SanitizeFileName(""));
        Assert.Equal("file", FileTransferManager.SanitizeFileName(".."));
    }

    [Fact]
    public void 消毒_UTF8字节截断到255()
    {
        var raw = new string('文', 100); // 300 字节
        var sanitized = FileTransferManager.SanitizeFileName(raw);
        Assert.InRange(sanitized.Length, 1, 85);
        Assert.InRange(System.Text.Encoding.UTF8.GetByteCount(sanitized), 1, ProtocolConsts.FileTransfer.MaxNameBytes);
    }

    [Fact]
    public void 消毒_截断不跨码点边界()
    {
        // emoji（4 字节/码点）与汉字混合：截断必须停在码点边界且 ≤255 字节
        var raw = string.Concat(Enumerable.Repeat("\U0001F600", 63)) + new string('文', 10); // 252 + 30 字节
        var sanitized = FileTransferManager.SanitizeFileName(raw);
        Assert.InRange(System.Text.Encoding.UTF8.GetByteCount(sanitized), 1, ProtocolConsts.FileTransfer.MaxNameBytes);
    }

    [Fact]
    public void 重名避让_追加序号()
    {
        var dir = TempRoot();
        try
        {
            var existing = Path.Combine(dir, "doc.txt");
            File.WriteAllText(existing, "x");
            var unique = FileTransferManager.UniquePath(dir, "doc.txt");
            Assert.Equal("doc (1).txt", Path.GetFileName(unique));
        }
        finally { Directory.Delete(dir, true); }
    }
}
