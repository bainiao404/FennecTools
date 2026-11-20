namespace SimpleTouch.Core;

/// <summary>
/// 输入注入抽象（方案文档 §6）：Windows 用 SendInput 实现；macOS/Linux 后续各加实现。
/// hidUsage 采用 USB HID Usage ID（Keyboard 页 0x07），与协议 KEY 消息同词表。
/// </summary>
public interface IInputInjector
{
    void MouseMove(short dx, short dy);
    void MouseButton(byte button, bool down);
    void MouseScroll(int dx, int dy); // dy 正值=向上滚动
    void KeyPress(byte hidUsage, bool down, byte mods);
    void Text(string text);           // Unicode 直注（含代理对字符）

    /// <summary>组合键整段注入（HOTKEY 映射用）：修饰键+VK 按下 → holdMs → 按相反序抬起。调用方须在线程池执行（内部阻塞）。</summary>
    void TapKey(ushort vk, byte mods, int holdMs);

    /// <summary>手柄按键单次点按（GAMEPAD_TAP，协议 v1.3/0.21.0）：down → holdMs → up 注入虚拟手柄（ViGEm）。调用方须在线程池执行（内部阻塞）。</summary>
    void TapGamepad(byte button);

    /// <summary>手柄按键按住式按下/抬起（GAMEPAD_BTN，协议 v1.4/0.22.0）：显式成对调用，内部跟踪按下集合；瞬时调用可内联执行。</summary>
    void GamepadBtn(byte button, bool down);

    /// <summary>虚拟手柄左摇杆轴（GAMEPAD_AXIS，协议 v1.5/0.23.0）：状态帧直接提交（高频，发送侧已 16ms 限频）；可内联执行。</summary>
    void GamepadAxis(short x, short y);

    /// <summary>虚拟手柄是否就绪（ViGEmBus 驱动已装）；false 时握手 caps 不含 GAMEPAD 位（降级灰显）。</summary>
    bool GamepadAvailable { get; }

    /// <summary>抬起全部仍处于按下态的按键（会话断开时防按住型语义——摇杆——卡键，0.14.0）。</summary>
    void ReleaseAllKeys();

    /// <summary>复位虚拟手柄全部按下态（GAMEPAD_BTN 按住集合，会话断开时防按住卡键，0.22.0）。</summary>
    void ReleaseAllGamepad();
}
