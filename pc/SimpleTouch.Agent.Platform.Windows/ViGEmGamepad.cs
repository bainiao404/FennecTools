using Nefarius.ViGEm.Client;
using Nefarius.ViGEm.Client.Targets;
using Nefarius.ViGEm.Client.Targets.Xbox360;
using SimpleTouch.Core;
using SimpleTouch.Core.Protocol;

namespace SimpleTouch.Platform.Windows;

/// <summary>
/// ViGEm 虚拟 Xbox 360 手柄封装（协议 v1.3/0.21.0 GAMEPAD_TAP + v1.4/0.22.0 GAMEPAD_BTN 注入）：
/// 构造期探测 ViGEmBus——未装驱动/初始化失败一律 <see cref="Available"/>=false 静默降级
/// （握手 caps 不含 GAMEPAD 位，手机端手柄入口灰显，其余注入功能零影响）。
/// Tap = down → 保持 → up，经锁串行化防连发吞步（同 WindowsInputInjector.TapKey 机制，
/// ViGEm 每次提交全量报告，同毫秒 down/up 会被 XInput 轮询吞步）。
/// Btn = 按住式按下/抬起（GAMEPAD_BTN，摇杆按住语义）：显式成对调用，跟踪按下集合，
/// 断线由 <see cref="ReleaseAll"/> 复位（防卡键）；与 Tap 共用同一把锁（Tap 临界区 30ms，
/// Btn 临界区微秒级，最坏等待可忽略）——同按钮混绑时 Tap 抬起后若仍处按住态则重新按下。
/// LT/RT 为数字按压（按下=扳机轴拉满 255，抬起=0），面键/肩键/摇杆键/十字键走 SetButtonState。
/// 原生 ViGEmClient.dll 经 Costura 由 NuGet 包自动内嵌/装载，无需单独分发。
/// </summary>
public sealed class ViGEmGamepad : IDisposable
{
    /// <summary>GAMEPAD_TAP down 保持时长（对齐 HOTKEY_KEYS holdMs=30；ViGEm 提交报告后 XInput 轮询消费）。</summary>
    private const int HoldMs = 30;

    private readonly object _tapLock = new();

    /// <summary>GAMEPAD_BTN 仍处于按下态的按键集合（ReleaseAll 复位与 Tap 守护的依据）。</summary>
    private readonly HashSet<byte> _held = new();

    /// <summary>GAMEPAD_AXIS 最后轴值（ReleaseAll 复位依据；0,0=居中）。</summary>
    private short _axisX;
    private short _axisY;

    private ViGEmClient? _client;
    private IXbox360Controller? _controller;

    /// <summary>ViGEmBus 就绪且虚拟手柄已挂载；false=未装驱动/初始化失败（降级灰显）。</summary>
    public bool Available { get; }

    public ViGEmGamepad()
    {
        try
        {
            // 构造即 alloc+connect：驱动缺失/版本不符在此抛异常（VigemBusNotFoundException 等）
            _client = new ViGEmClient();
            _controller = _client.CreateXbox360Controller();
            _controller.AutoSubmitReport = true; // 每次状态变更即提交报告（包默认值，显式声明防包行为变化）
            _controller.Connect();               // 工厂不自动插拔：显式挂载到总线
            // 注意：UserIndex 在 XInput 子系统首次上报前访问会抛 Xbox360UserIndexNotReportedException
            // （挂载成功 ≠ 立即可读）——构造期日志不读它，Tap 注入也不依赖（按 button 状态直接提交报告）
            Available = true;
            Log.Info("ViGEm 虚拟 Xbox 360 手柄就绪");
        }
        catch (Exception ex)
        {
            Log.Info($"ViGEm 初始化失败（未安装 ViGEmBus 驱动或服务未运行）: {ex.GetType().Name} {ex.Message}");
            _controller = null;
            _client = null;
            Available = false;
        }
    }

    /// <summary>手柄按键单次点按：down → 保持 HoldMs → up（调用方在线程池执行，内部阻塞+串行化）。</summary>
    public void Tap(byte button)
    {
        if (!Available || _controller is null) return;
        if (!ProtocolConsts.GamepadButton.IsValid(button))
        {
            Log.Warn($"未收录的手柄按键: 0x{button:X2}（协议校验已拦，防御兜底）");
            return;
        }

        lock (_tapLock)
        {
            SetButton(button, pressed: true);
            Thread.Sleep(Math.Clamp(HoldMs, 10, 200));
            SetButton(button, pressed: false);
            // Tap 守护：该按钮正被 GAMEPAD_BTN 按住时恢复按下态（Tap 的 up 不得破坏按住语义）
            if (_held.Contains(button)) SetButton(button, pressed: true);
        }
    }

    /// <summary>
    /// 手柄按键按住式按下/抬起（GAMEPAD_BTN，摇杆语义）：瞬时注入+按下集合跟踪，
    /// 调用方可内联执行（单流有序，不串行化阻塞）；重复 down/up 幂等。
    /// </summary>
    public void Btn(byte button, bool down)
    {
        if (!Available || _controller is null) return;
        if (!ProtocolConsts.GamepadButton.IsValid(button))
        {
            Log.Warn($"未收录的手柄按键: 0x{button:X2}（协议校验已拦，防御兜底）");
            return;
        }

        lock (_tapLock)
        {
            SetButton(button, pressed: down);
            if (down) _held.Add(button); else _held.Remove(button);
        }
    }

    /// <summary>
    /// 虚拟手柄左摇杆轴（GAMEPAD_AXIS 状态帧，摇杆轴模式）：直接提交轴值（AutoSubmitReport），
    /// 跟踪最后值供断线复位归零（防推杆卡死）；调用方可内联执行（高频状态帧）。
    /// </summary>
    public void Axis(short x, short y)
    {
        if (!Available || _controller is null) return;
        lock (_tapLock)
        {
            _controller.SetAxisValue(Xbox360Axis.LeftThumbX, x);
            _controller.SetAxisValue(Xbox360Axis.LeftThumbY, y);
            _axisX = x;
            _axisY = y;
        }
    }

    /// <summary>
    /// 复位虚拟手柄全部按下态与轴值（断线兜底，对齐 ReleaseAllKeys 防卡键——
    /// LT/RT 扳机轴同步归零、左摇杆轴回中，0.23.0 补轴复位）。
    /// </summary>
    public void ReleaseAll()
    {
        if (!Available || _controller is null) return;
        lock (_tapLock)
        {
            foreach (var button in _held) SetButton(button, pressed: false);
            _held.Clear();
            if (_axisX != 0 || _axisY != 0)
            {
                _controller.SetAxisValue(Xbox360Axis.LeftThumbX, 0);
                _controller.SetAxisValue(Xbox360Axis.LeftThumbY, 0);
                _axisX = 0;
                _axisY = 0;
            }
        }
    }

    public void Dispose()
    {
        _controller?.Disconnect();
        _controller = null;
        _client?.Dispose();
        _client = null;
    }

    /// <summary>协议 button 枚举 → Xbox 360 报告字段（扳机=轴值，其余=按钮位）；AutoSubmitReport 下每次变更即提交。</summary>
    private void SetButton(byte button, bool pressed)
    {
        var c = _controller!;
        switch (button)
        {
            case ProtocolConsts.GamepadButton.A: c.SetButtonState(Xbox360Button.A, pressed); break;
            case ProtocolConsts.GamepadButton.B: c.SetButtonState(Xbox360Button.B, pressed); break;
            case ProtocolConsts.GamepadButton.X: c.SetButtonState(Xbox360Button.X, pressed); break;
            case ProtocolConsts.GamepadButton.Y: c.SetButtonState(Xbox360Button.Y, pressed); break;
            case ProtocolConsts.GamepadButton.Lb: c.SetButtonState(Xbox360Button.LeftShoulder, pressed); break;
            case ProtocolConsts.GamepadButton.Rb: c.SetButtonState(Xbox360Button.RightShoulder, pressed); break;
            case ProtocolConsts.GamepadButton.Back: c.SetButtonState(Xbox360Button.Back, pressed); break;
            case ProtocolConsts.GamepadButton.Start: c.SetButtonState(Xbox360Button.Start, pressed); break;
            case ProtocolConsts.GamepadButton.Ls: c.SetButtonState(Xbox360Button.LeftThumb, pressed); break;
            case ProtocolConsts.GamepadButton.Rs: c.SetButtonState(Xbox360Button.RightThumb, pressed); break;
            case ProtocolConsts.GamepadButton.Lt: c.SetSliderValue(Xbox360Slider.LeftTrigger, pressed ? byte.MaxValue : (byte)0); break;
            case ProtocolConsts.GamepadButton.Rt: c.SetSliderValue(Xbox360Slider.RightTrigger, pressed ? byte.MaxValue : (byte)0); break;
            case ProtocolConsts.GamepadButton.DpadUp: c.SetButtonState(Xbox360Button.Up, pressed); break;
            case ProtocolConsts.GamepadButton.DpadDown: c.SetButtonState(Xbox360Button.Down, pressed); break;
            case ProtocolConsts.GamepadButton.DpadLeft: c.SetButtonState(Xbox360Button.Left, pressed); break;
            case ProtocolConsts.GamepadButton.DpadRight: c.SetButtonState(Xbox360Button.Right, pressed); break;
            default:
                Log.Warn($"未收录的手柄按键: 0x{button:X2}（IsValid 已校验，此分支为防御兜底）");
                return;
        }
    }
}
