param([string]$Text = 'focus-ok')

Add-Type @"
using System;
using System.Runtime.InteropServices;
public class TypeInput {
    [StructLayout(LayoutKind.Sequential)]
    public struct MouseInput {
        public int dx;
        public int dy;
        public uint mouseData;
        public uint flags;
        public uint time;
        public IntPtr extraInfo;
    }
    [StructLayout(LayoutKind.Sequential)]
    public struct KeyboardInput {
        public ushort wVk;
        public ushort wScan;
        public uint flags;
        public uint time;
        public IntPtr extraInfo;
    }
    [StructLayout(LayoutKind.Explicit)]
    public struct InputUnion {
        [FieldOffset(0)] public MouseInput mouse;
        [FieldOffset(0)] public KeyboardInput keyboard;
    }
    [StructLayout(LayoutKind.Sequential)]
    public struct Input {
        public uint type;
        public InputUnion u;
    }
    [DllImport("user32.dll", SetLastError = true)]
    public static extern uint SendInput(uint nInputs, Input[] pInputs, int cbSize);

    public const uint INPUT_KEYBOARD = 1;
    public const uint KEYEVENTF_KEYUP = 0x0002;
    public const uint KEYEVENTF_UNICODE = 0x0004;

    public static uint SendUnicode(string text) {
        var inputs = new Input[text.Length * 2];
        for (int i = 0; i < text.Length; i++) {
            inputs[i * 2].type = INPUT_KEYBOARD;
            inputs[i * 2].u.keyboard.wScan = text[i];
            inputs[i * 2].u.keyboard.flags = KEYEVENTF_UNICODE;
            inputs[i * 2 + 1].type = INPUT_KEYBOARD;
            inputs[i * 2 + 1].u.keyboard.wScan = text[i];
            inputs[i * 2 + 1].u.keyboard.flags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
        }
        uint sent = SendInput((uint)inputs.Length, inputs, Marshal.SizeOf(typeof(Input)));
        int err = Marshal.GetLastWin32Error();
        Console.WriteLine("cbSize=" + Marshal.SizeOf(typeof(Input)) + " err=" + err);
        return sent;
    }
}
"@

$sent = [TypeInput]::SendUnicode($Text)
Write-Output ("sent={0}/{1}" -f $sent, ($Text.Length * 2))