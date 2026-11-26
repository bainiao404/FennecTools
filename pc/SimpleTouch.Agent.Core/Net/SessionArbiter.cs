namespace SimpleTouch.Core.Net;

/// <summary>会话链路类型（0.37.0 P5 双源仲裁）。</summary>
public enum SessionLinkKind
{
    Bluetooth,
    Lan,
}

/// <summary>
/// 单会话仲裁（纯逻辑）：局域网优先、蓝牙仅在没有局域网会话时进入。
/// AgentHost 在 <c>_sessionLock</c> 内调用；不负责传输关闭/抢占，只维护状态。
/// </summary>
public sealed class SessionArbiter
{
    public SessionLinkKind? Active { get; private set; }
    public bool LanActive => Active == SessionLinkKind.Lan;
    public bool BtActive => Active == SessionLinkKind.Bluetooth;
    public string? LanDeviceId { get; private set; }

    /// <summary>局域网接入：返回是否应抢占当前蓝牙会话（由调用方发送 BYE(5) 并取消）。</summary>
    public bool BeginLan(string deviceId)
    {
        var preempt = Active == SessionLinkKind.Bluetooth;
        Active = SessionLinkKind.Lan;
        LanDeviceId = deviceId;
        return preempt;
    }

    /// <summary>蓝牙接入：局域网会话存在时一律拒绝。</summary>
    public bool TryBeginBluetooth()
    {
        if (Active is not null) return false;
        Active = SessionLinkKind.Bluetooth;
        LanDeviceId = null;
        return true;
    }

    /// <summary>会话结束；仅当结束的类型仍是当前类型时清空（旧链路清理不覆盖新会话）。</summary>
    public void End(SessionLinkKind kind)
    {
        if (Active != kind) return;
        Active = null;
        if (kind == SessionLinkKind.Lan) LanDeviceId = null;
    }
}