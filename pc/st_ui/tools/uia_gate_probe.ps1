param(
    [string]$WindowName = "SimpleTouch Agent — Phase-0 Gate"
)

Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes

$script:Failures = 0
function Check([bool]$condition, [string]$label) {
    if ($condition) {
        Write-Output "PASS  $label"
    } else {
        Write-Output "FAIL  $label"
        $script:Failures++
    }
}

function Find-GateWindow {
    $root = [System.Windows.Automation.AutomationElement]::RootElement
    $cond = New-Object System.Windows.Automation.PropertyCondition(
        [System.Windows.Automation.AutomationElement]::NameProperty, $WindowName)
    return $root.FindFirst([System.Windows.Automation.TreeScope]::Children, $cond)
}

function Find-ByAid([System.Windows.Automation.AutomationElement]$root, [string]$suffix) {
    $all = $root.FindAll([System.Windows.Automation.TreeScope]::Descendants,
        [System.Windows.Automation.Condition]::TrueCondition)
    foreach ($e in $all) {
        if ($e.Current.AutomationId -like "*$suffix") { return $e }
    }
    return $null
}

function Find-ByNameType([System.Windows.Automation.AutomationElement]$root, [string]$name,
                         [System.Windows.Automation.ControlType]$type) {
    $cond = New-Object System.Windows.Automation.AndCondition(
        (New-Object System.Windows.Automation.PropertyCondition(
            [System.Windows.Automation.AutomationElement]::NameProperty, $name)),
        (New-Object System.Windows.Automation.PropertyCondition(
            [System.Windows.Automation.AutomationElement]::ControlTypeProperty, $type)))
    return $root.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $cond)
}

$win = Find-GateWindow
Check ($null -ne $win) "window found: $WindowName"
if ($null -eq $win) { exit 1 }

# Reset to the connection page (previous probe run may have left another page selected).
$conn = Find-ByNameType $win "连接" ([System.Windows.Automation.ControlType]::ListItem)
if ($null -ne $conn) {
    $conn.GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern).Select()
    Start-Sleep -Milliseconds 300
}

$start = Find-ByAid $win "connectButton"
Check ($null -ne $start) "connect button exposed (AutomationId contains connectButton)"
if ($null -ne $start) {
    $invoke = $start.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)
    $invoke.Invoke()
    Start-Sleep -Milliseconds 400
}

$status = Find-ByAid $win "deviceLabel"
Check ($null -ne $status -and $status.Current.Name -like "*Gate Peer*") `
    "device label updated after Invoke (Name='$($status.Current.Name)')"

$build = Find-ByAid $win "buildLabel"
Check ($null -ne $build -and $build.Current.Name -eq "Phase-0 Gate OK") `
    "build label readable (Name='$($build.Current.Name)')"

$lan = Find-ByAid $win "lanCheck"
Check ($null -ne $lan) "LAN checkbox exposed"
if ($null -ne $lan) {
    $toggle = $lan.GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern)
    $before = $toggle.Current.ToggleState
    $toggle.Toggle()
    Start-Sleep -Milliseconds 200
    $after = $toggle.Current.ToggleState
    Check ($before -ne $after) "LAN checkbox TogglePattern changed ($before -> $after)"
}

$table = Find-ByNameType $win "运行日志" ([System.Windows.Automation.ControlType]::Table)
Check ($null -ne $table) "log table exposed as Table (Name=运行日志)"
if ($null -ne $table) {
    try {
        $grid = $table.GetCurrentPattern([System.Windows.Automation.GridPattern]::Pattern)
        $cell = $grid.GetItem(0, 1)
        Check ($null -ne $cell -and $cell.Current.Name -eq "启动连接") `
            "grid cell (0,1) readable after Invoke (Name='$($cell.Current.Name)')"
    } catch {
        Check $false "GridPattern cell read failed: $($_.Exception.Message)"
    }
}

$settings = Find-ByNameType $win "设置" ([System.Windows.Automation.ControlType]::ListItem)
Check ($null -ne $settings) "nav item 设置 exposed as ListItem"
if ($null -ne $settings) {
    $sel = $settings.GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern)
    $sel.Select()
    Start-Sleep -Milliseconds 300
    Check ($sel.Current.IsSelected) "nav item 设置 SelectionItemPattern.Select works"
    $slider = Find-ByAid $win "sensitivitySlider"
    Check ($null -ne $slider -and $slider.Current.Name -eq "指针灵敏度") `
        "settings page control exposed after select (slider Name='$($slider.Current.Name)')"
}

$logText = Find-ByAid $win "logText"
if ($null -eq $logText) {
    $logs = Find-ByNameType $win "日志" ([System.Windows.Automation.ControlType]::ListItem)
    if ($null -ne $logs) {
        $logs.GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern).Select()
        Start-Sleep -Milliseconds 300
        $logText = Find-ByAid $win "logText"
    }
}
Check ($null -ne $logText -and $logText.Current.Name -eq "运行日志文本") `
    "log text edit exposed after selecting 日志 (Name='$($logText.Current.Name)')"


# ---- native window / custom title bar checks ----
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class Win32Gate {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll")] public static extern IntPtr GetWindowLongPtrW(IntPtr hWnd, int nIndex);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hWnd, out RECT rect);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr hWnd, out RECT rect);
    [DllImport("user32.dll")] public static extern bool IsZoomed(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
}
"@

$hwnd = [IntPtr]$win.Current.NativeWindowHandle
Check ($hwnd -ne [IntPtr]::Zero) "native window handle available"

$style = [Win32Gate]::GetWindowLongPtrW($hwnd, -16).ToInt64()
Check (($style -band 0x00CF0000) -eq 0x00CF0000) "WS_OVERLAPPEDWINDOW retained (style=0x$($style.ToString('X')))"

$wr = New-Object Win32Gate+RECT
$cr = New-Object Win32Gate+RECT
[void][Win32Gate]::GetWindowRect($hwnd, [ref]$wr)
[void][Win32Gate]::GetClientRect($hwnd, [ref]$cr)
$ww = $wr.Right - $wr.Left; $wh = $wr.Bottom - $wr.Top
$cw = $cr.Right - $cr.Left; $ch = $cr.Bottom - $cr.Top
Check ([Math]::Abs($ww - $cw) -le 1 -and [Math]::Abs($wh - $ch) -le 1) `
    "client area reclaims full window (window=${ww}x${wh} client=${cw}x${ch})"

$maxButton = Find-ByNameType $win "最大化" ([System.Windows.Automation.ControlType]::Button)
Check ($null -ne $maxButton) "maximize button exposed"
if ($null -ne $maxButton) {
    $maxButton.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    Start-Sleep -Milliseconds 400
    Check ([Win32Gate]::IsZoomed($hwnd)) "maximize Invoke -> IsZoomed"
    $maxButton = Find-ByNameType $win "最大化" ([System.Windows.Automation.ControlType]::Button)
    if ($null -ne $maxButton) {
        $maxButton.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
        Start-Sleep -Milliseconds 400
    }
    Check (-not [Win32Gate]::IsZoomed($hwnd)) "restore Invoke -> not zoomed"
}

[void][Win32Gate]::GetWindowRect($hwnd, [ref]$wr)
$x = $wr.Left + [int](($wr.Right - $wr.Left) / 2)
$y = $wr.Top + 20
$lp = [IntPtr](($y -shl 16) -bor ($x -band 0xFFFF))
$hit = [Win32Gate]::SendMessage($hwnd, 0x84, [IntPtr]::Zero, $lp).ToInt64()
Check ($hit -eq 2) "WM_NCHITTEST title center -> HTCAPTION (got $hit)"

$lp2 = [IntPtr]((($wr.Top + [int](($wr.Bottom - $wr.Top) / 2)) -shl 16) -bor (($wr.Left + 2) -band 0xFFFF))
$hit2 = [Win32Gate]::SendMessage($hwnd, 0x84, [IntPtr]::Zero, $lp2).ToInt64()
Check ($hit2 -eq 10) "WM_NCHITTEST left edge -> HTLEFT (got $hit2)"


Write-Output ("RESULT: {0} failure(s)" -f $script:Failures)
if ($script:Failures -gt 0) { exit 1 }
exit 0