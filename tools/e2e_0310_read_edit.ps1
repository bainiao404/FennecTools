Add-Type @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class ChildText {
    public delegate bool EnumProc(IntPtr hWnd, IntPtr lParam);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr hWnd, EnumProc cb, IntPtr lParam);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassName(IntPtr hWnd, StringBuilder sb, int max);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr SendMessage(IntPtr hWnd, uint msg, IntPtr wParam, StringBuilder lParam);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowText(IntPtr hWnd, StringBuilder sb, int max);
}
"@

$fg = [ChildText]::GetForegroundWindow()
$formTitle = New-Object System.Text.StringBuilder 256
[void][ChildText]::GetWindowText($fg, $formTitle, 256)
Write-Output ("foreground=[" + $formTitle.ToString() + "]")
$found = $null
$cb = [ChildText+EnumProc]{
    param($h, $l)
    $cls = New-Object System.Text.StringBuilder 256
    [void][ChildText]::GetClassName($h, $cls, 256)
    if ($cls.ToString().StartsWith('WindowsForms10.EDIT')) {
        $script:found = $h
    }
    return $true
}
[void][ChildText]::EnumChildWindows($fg, $cb, [IntPtr]::Zero)
if ($found) {
    $sb = New-Object System.Text.StringBuilder 2048
    [void][ChildText]::SendMessage($found, 0x000D, [IntPtr]2048, $sb) # WM_GETTEXT
    Write-Output ("edit=[" + $sb.ToString() + "]")
} else {
    Write-Output 'EDIT_NOT_FOUND'
}