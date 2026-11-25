using System.Text;
using SimpleTouch.Core.Protocol;

namespace SimpleTouch.Core.Clipboard;

/// <summary>
/// CLIPBOARD_PASTE (0x3D) 接收器（协议 v1.9/0.31.0，手机→PC 快捷粘贴）。
/// <para>
/// 职责：按 id 累积手机发来的文本/图片分帧 → FIN 且长度校验通过 → 写 PC 剪贴板 → 注入 Ctrl+V → 回 ACK。
/// </para>
/// <para>
/// 线程模型：<see cref="HandleFrame"/> 在 WinRT 接收线程调用，只做内存累积与 ACK 回发；
/// 剪贴板写入（可能自旋等待）与 SendInput（TapKey 内部 sleep holdMs）在串行任务链上执行，
/// 保证“先写剪贴板、再注入 Ctrl+V”，且两次粘贴请求不会乱序。
/// </para>
/// <para>
/// latest-wins：新 id 到达而旧 id 尚未 FIN 时，旧 id 回 ACK 4 并丢弃半成品（剪贴板语义只关心最新内容）。
/// </para>
/// </summary>
public sealed class ClipboardPasteReceiver
{
    /// <summary>Ctrl+V 的 Windows 虚拟键码。</summary>
    public const ushort VkV = 0x56;

    /// <summary>Ctrl+V 按住时长（ms）；与 HOTKEY_KEYS 单步同量级。</summary>
    public const int PasteHoldMs = 30;

    private readonly Action<string> _setText;
    private readonly Func<byte[], ClipboardImageWriteResult> _setImage;
    private readonly Action _paste;
    private readonly Action<uint, byte> _ack;
    private readonly Action<ClipboardSnapshot> _noteEcho;

    private readonly object _applyGate = new();
    private Task _applyTail = Task.CompletedTask;

    // 接收状态（仅接收线程访问）
    private uint _activeId;
    private byte _activeKind;
    private int _activeTotal;
    private MemoryStream? _buffer;

    /// <param name="setText">写文本剪贴板（失败抛异常）；调用方一般为 WindowsClipboard.SetText。</param>
    /// <param name="setImage">写图片剪贴板（返回 Ok/DecodeFailed/WriteFailed）。</param>
    /// <param name="paste">注入 Ctrl+V（阻塞；内部串行化）。</param>
    /// <param name="ack">回发 CLIPBOARD_PASTE_ACK（id, result）。</param>
    /// <param name="noteEcho">程序化写入前登记内容，供 ClipboardSyncService 防回环。</param>
    public ClipboardPasteReceiver(
        Action<string> setText,
        Func<byte[], ClipboardImageWriteResult> setImage,
        Action paste,
        Action<uint, byte> ack,
        Action<ClipboardSnapshot> noteEcho)
    {
        _setText = setText;
        _setImage = setImage;
        _paste = paste;
        _ack = ack;
        _noteEcho = noteEcho;
    }

    /// <summary>接收线程入口：累积分帧；FIN 后入串行任务链提交。</summary>
    public void HandleFrame(ClipboardPasteMessage message)
    {
        // 新 id 到达：旧半成品 latest-wins 丢弃并回 ACK 4
        if (_buffer is not null && message.Id != _activeId)
        {
            Log.Warn($"CLIPBOARD_PASTE id={_activeId} 被新 id={message.Id} 取代，丢弃半成品（{_buffer.Length}B）");
            var oldId = _activeId;
            ResetBuffer();
            Ack(oldId, ProtocolConsts.ClipboardPaste.Result.Superseded);
        }

        if (message.Id != _activeId)
        {
            _activeId = message.Id;
            _activeKind = message.Kind;
            _activeTotal = message.Total;
        }
        else if (message.Kind != _activeKind || message.Total != _activeTotal)
        {
            // 同一 id 的 kind/total 必须一致（发送端/链路异常）
            Log.Warn($"CLIPBOARD_PASTE id={message.Id} kind/total 变化（{_activeKind}/{_activeTotal} → {message.Kind}/{message.Total}），丢弃");
            ResetBuffer();
            Ack(message.Id, ProtocolConsts.ClipboardPaste.Result.Dropped);
            return;
        }

        _buffer ??= new MemoryStream(Math.Min(_activeTotal, 64 * 1024));
        _buffer.Write(message.Data);
        if (_buffer.Length > _activeTotal)
        {
            Log.Warn($"CLIPBOARD_PASTE id={message.Id} 累计 {_buffer.Length}B > total {_activeTotal}B，丢弃");
            ResetBuffer();
            Ack(message.Id, ProtocolConsts.ClipboardPaste.Result.Dropped);
            return;
        }
        if (!message.Fin) return;

        var id = _activeId;
        var kind = _activeKind;
        var total = _activeTotal;
        var bytes = _buffer.ToArray();
        ResetBuffer();
        if (bytes.Length != total)
        {
            Log.Warn($"CLIPBOARD_PASTE id={id} 长度不符（{bytes.Length} ≠ {total}），丢弃");
            Ack(id, ProtocolConsts.ClipboardPaste.Result.Dropped);
            return;
        }

        Log.Info($"CLIPBOARD_PASTE id={id} kind={(kind == ProtocolConsts.ClipboardPaste.KindText ? "TEXT" : "IMAGE")} {total}B，写入剪贴板并注入 Ctrl+V");
        EnqueueApply(id, kind, bytes);
    }

    /// <summary>等待串行应用链清空（单测/自动化断言用）。</summary>
    public Task WhenIdleAsync()
    {
        lock (_applyGate) return _applyTail;
    }

    private void EnqueueApply(uint id, byte kind, byte[] bytes)
    {
        lock (_applyGate)
        {
            _applyTail = _applyTail.ContinueWith(
                _ => Apply(id, kind, bytes),
                CancellationToken.None,
                TaskContinuationOptions.DenyChildAttach,
                TaskScheduler.Default);
        }
    }

    private void Apply(uint id, byte kind, byte[] bytes)
    {
        var result = ProtocolConsts.ClipboardPaste.Result.WriteFailed;
        try
        {
            if (kind == ProtocolConsts.ClipboardPaste.KindText)
            {
                var text = Encoding.UTF8.GetString(bytes);
                // 防回环：先登记再由剪贴板监听捕获（文本）
                _noteEcho(new ClipboardSnapshot(ClipboardKind.Text, text, null));
                _setText(text);
                _paste();
                result = ProtocolConsts.ClipboardPaste.Result.Ok;
                Log.Info($"CLIPBOARD_PASTE id={id} → 已写 PC 剪贴板（文本 {text.Length} 字符）并注入 Ctrl+V");
            }
            else
            {
                var png = bytes;
                // 防回环：图片指纹（长度+首尾哈希）在写前登记
                _noteEcho(new ClipboardSnapshot(ClipboardKind.Image, null, png));
                var write = _setImage(png);
                if (write == ClipboardImageWriteResult.Ok)
                {
                    _paste();
                    result = ProtocolConsts.ClipboardPaste.Result.Ok;
                    Log.Info($"CLIPBOARD_PASTE id={id} → 已写 PC 剪贴板（图片 {png.Length}B）并注入 Ctrl+V");
                }
                else
                {
                    result = write == ClipboardImageWriteResult.DecodeFailed
                        ? ProtocolConsts.ClipboardPaste.Result.DecodeFailed
                        : ProtocolConsts.ClipboardPaste.Result.WriteFailed;
                    Log.Warn($"CLIPBOARD_PASTE id={id} 图片写入失败（{write}）");
                }
            }
        }
        catch (Exception ex)
        {
            Log.Warn($"CLIPBOARD_PASTE id={id} 写入/注入异常: {ex.Message}");
            result = ProtocolConsts.ClipboardPaste.Result.WriteFailed;
        }
        Ack(id, result);
    }

    private void Ack(uint id, byte result)
    {
        try
        {
            _ack(id, result);
        }
        catch (Exception ex)
        {
            Log.Warn($"CLIPBOARD_PASTE_ACK id={id} 回发失败: {ex.Message}");
        }
    }

    private void ResetBuffer()
    {
        _buffer?.Dispose();
        _buffer = null;
    }
}