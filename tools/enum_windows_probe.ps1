# Step 0 spike: verify EnumWindows from ZCode-derived shell can see real desktop windows.
# Read-only probe. ASCII only, CRLF line endings (experience #25/#52).
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class WinEnumProbe {
  public delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lp);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumWindowsProc cb, IntPtr lp);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hWnd);
  [DllImport("user32.dll")] public static extern int GetWindowText(IntPtr hWnd, StringBuilder sb, int max);
  [DllImport("user32.dll")] public static extern int GetClassName(IntPtr hWnd, StringBuilder sb, int max);
  [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr hWnd);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
}
"@

$found = New-Object System.Collections.ArrayList
$cb = [WinEnumProbe+EnumWindowsProc]{ param($h, $l)
  if ([WinEnumProbe]::IsWindowVisible($h)) {
    $t = New-Object System.Text.StringBuilder 256
    [WinEnumProbe]::GetWindowText($h, $t, 256) | Out-Null
    $c = New-Object System.Text.StringBuilder 256
    [WinEnumProbe]::GetClassName($h, $c, 256) | Out-Null
    if ($t.Length -gt 0) {
      [void]$found.Add("cls=" + $c.ToString() + " | ttl=" + $t.ToString().Substring(0, [Math]::Min(40, $t.Length)) + " | iconic=" + [WinEnumProbe]::IsIconic($h))
    }
  }
  $true
}
[WinEnumProbe]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null

Write-Output ("TOTAL_VISIBLE_WITH_TITLE=" + $found.Count)
$fg = [WinEnumProbe]::GetForegroundWindow()
Write-Output ("HAS_FOREGROUND=" + ($fg -ne [IntPtr]::Zero))

Write-Output "--- shell/system windows ---"
$found | Where-Object { $_ -match "Shell_|Progman|WorkerW" } | Select-Object -First 5 | ForEach-Object { Write-Output $_ }

Write-Output "--- sample app windows (non-shell) ---"
$found | Where-Object { $_ -notmatch "Shell_|Progman|WorkerW|Windows.Input|MSCTF|ApplicationFrame| Windows.IO" } | Select-Object -First 12 | ForEach-Object { Write-Output $_ }
