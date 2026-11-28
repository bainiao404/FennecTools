param([string]$Title = 'SimpleTouch E2E Paste Target')

Add-Type @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class FgFocus {
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint pid);
    [DllImport("user32.dll")] public static extern bool AttachThreadInput(uint idAttach, uint idAttachTo, bool fAttach);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool BringWindowToTop(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hWnd, int nCmdShow);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowText(IntPtr hWnd, StringBuilder text, int count);
    [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
}
"@

$proc = Get-Process | Where-Object { $_.MainWindowTitle -eq $Title } | Select-Object -First 1
if (-not $proc) { Write-Output 'TARGET_NOT_FOUND'; exit 1 }
$hwnd = $proc.MainWindowHandle
[void][FgFocus]::ShowWindow($hwnd, 9) # SW_RESTORE
$fg = [FgFocus]::GetForegroundWindow()
$fgPid = 0
$fgThread = [FgFocus]::GetWindowThreadProcessId($fg, [ref]$fgPid)
$curThread = [FgFocus]::GetCurrentThreadId()
[void][FgFocus]::AttachThreadInput($curThread, $fgThread, $true)
[void][FgFocus]::BringWindowToTop($hwnd)
$ok = [FgFocus]::SetForegroundWindow($hwnd)
[void][FgFocus]::AttachThreadInput($curThread, $fgThread, $false)
Start-Sleep -Milliseconds 400
$sb = New-Object System.Text.StringBuilder 256
[void][FgFocus]::GetWindowText([FgFocus]::GetForegroundWindow(), $sb, 256)
Write-Output ("set={0} foreground={1}" -f $ok, $sb.ToString())