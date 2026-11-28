# Foreground window poller (E2E): sample GetForegroundWindow/IsIconic/EnumWindows count.
# Output redirect to file (experience #53). ASCII only, CRLF.
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class FgPoll {
  public delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lp);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hWnd);
  [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr hWnd);
  [DllImport("user32.dll")] public static extern int GetWindowText(IntPtr hWnd, StringBuilder sb, int max);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumWindowsProc cb, IntPtr lp);
}
"@

$deadline = [DateTime]::Now.AddSeconds($args[0])
while ([DateTime]::Now -lt $deadline) {
  $fg = [FgPoll]::GetForegroundWindow()
  if ($fg -ne [IntPtr]::Zero) {
    $t = New-Object System.Text.StringBuilder 128
    [FgPoll]::GetWindowText($fg, $t, 128) | Out-Null
    $line = "{0:HH:mm:ss.fff} fg=0x{1:X} iconic={2} title={3}" -f [DateTime]::Now, $fg.ToInt64(), [FgPoll]::IsIconic($fg), $t.ToString()
    Write-Output $line
  } else {
    $line = "{0:HH:mm:ss.fff} fg=0x0" -f [DateTime]::Now
    Write-Output $line
  }
  Start-Sleep -Milliseconds 25
}
