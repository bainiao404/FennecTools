namespace SimpleTouch.Core;

/// <summary>剪贴板内容类型（0.30.0 起支持图片）。</summary>
public enum ClipboardKind
{
    /// <summary>无文本也无图片（剪贴板为空或只有不支持的类型）。</summary>
    None = 0,
    Text = 1,
    Image = 2,
}

/// <summary>
/// 剪贴板内容快照（0.30.0）。Text 与 Png 互斥：读取端按「文本优先」策略只填其一
/// （见 WindowsClipboard.ReadContent），因此 <see cref="ClipboardSnapshot.Kind"/> 即决定哪一项非空。
/// </summary>
/// <param name="Kind">内容类型。</param>
/// <param name="Text">文本内容（Kind=Text 时非空）。</param>
/// <param name="Png">PNG 字节（Kind=Image 时非空）。</param>
/// <param name="Width">图片像素宽（Kind=Image）。</param>
/// <param name="Height">图片像素高（Kind=Image）。</param>
public sealed record ClipboardSnapshot(ClipboardKind Kind, string? Text, byte[]? Png, int Width = 0, int Height = 0)
{
    public static readonly ClipboardSnapshot None = new(ClipboardKind.None, null, null);
}

/// <summary>图片写剪贴板结果（0.31.0 快捷粘贴：区分“PNG 无法解码”与“系统剪贴板写入失败”）。</summary>
public enum ClipboardImageWriteResult
{
    Ok = 0,
    DecodeFailed = 1,
    WriteFailed = 2,
}

/// <summary>
/// 剪贴板抽象（方案文档 §6）：Windows 原生实现；macOS/Linux 后续各加实现。
/// 文本以 UTF-16 字符串传递，分帧由协议层负责（CLIPBOARD_SET，TextFrameSplitter）。
/// 0.30.0：监听事件由「文本变更」升级为「内容快照变更」（含图片），并暴露监听方式供 UI 展示。
/// 0.31.0：新增 <see cref="SetImage"/>（手机快捷粘贴把历史图片写回 PC 剪贴板）。
/// </summary>
public interface IClipboard
{
    /// <summary>写入文本剪贴板（阻塞，内部自旋等待剪贴板可用）。</summary>
    void SetText(string text);

    /// <summary>
    /// 写入图片剪贴板（PNG 字节，阻塞）。成功返回 <see cref="ClipboardImageWriteResult.Ok"/>；
    /// PNG 无法解码返回 DecodeFailed；系统剪贴板被占用/写入失败返回 WriteFailed（不抛异常）。
    /// </summary>
    ClipboardImageWriteResult SetImage(byte[] png);

    /// <summary>读取文本剪贴板；剪贴板非文本内容时返回 null。</summary>
    string? GetText();

    /// <summary>读取当前剪贴板内容快照（文本优先，其次图片；都没有返回 <see cref="ClipboardSnapshot.None"/>）。</summary>
    ClipboardSnapshot ReadContent();

    /// <summary>开始监听剪贴板变更（触发 <see cref="ContentChanged"/>）。幂等。</summary>
    void StartMonitoring();

    /// <summary>
    /// 监听实现方式："event"=WM_CLIPBOARDUPDATE 事件驱动（延迟 &lt;100ms）、
    /// "poll"=降级轮询 250ms（消息窗口创建失败时）。未启动时为 "off"。
    /// </summary>
    string MonitorMode { get; }

    /// <summary>剪贴板内容变更通知（事件/轮询线程触发；事件内不要做长阻塞操作）。</summary>
    event Action<ClipboardSnapshot>? ContentChanged;
}