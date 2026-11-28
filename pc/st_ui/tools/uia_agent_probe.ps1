param(
    [string]$WindowName = "SimpleTouch Agent"
)

Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes

$script:Failures = 0
function Check([bool]$condition, [string]$label) {
    if ($condition) { Write-Output "PASS  $label" }
    else { Write-Output "FAIL  $label"; $script:Failures++ }
}

$root = [System.Windows.Automation.AutomationElement]::RootElement
$cond = New-Object System.Windows.Automation.PropertyCondition(
    [System.Windows.Automation.AutomationElement]::NameProperty, $WindowName)
$win = $root.FindFirst([System.Windows.Automation.TreeScope]::Children, $cond)
Check ($null -ne $win) "window found: $WindowName"
if ($null -eq $win) { exit 1 }

function Find-Aid([string]$suffix) {
    $all = $win.FindAll([System.Windows.Automation.TreeScope]::Descendants,
        [System.Windows.Automation.Condition]::TrueCondition)
    foreach ($e in $all) {
        if ($e.Current.AutomationId -like "*$suffix") { return $e }
    }
    return $null
}

function Find-Button([string]$name) {
    $c = New-Object System.Windows.Automation.AndCondition(
        (New-Object System.Windows.Automation.PropertyCondition(
            [System.Windows.Automation.AutomationElement]::NameProperty, $name)),
        (New-Object System.Windows.Automation.PropertyCondition(
            [System.Windows.Automation.AutomationElement]::ControlTypeProperty,
            [System.Windows.Automation.ControlType]::Button)))
    return $win.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $c)
}

$status = Find-Aid "deviceLabel"
Check ($null -ne $status) "device label exposed"
if ($null -ne $status) {
    Write-Output "      status='$($status.Current.Name)'"
    Check ($status.Current.Name -notmatch "等待连接|连接中|重连中") "autostart reached connected state"
}

$device = Find-Aid "deviceEdit"
if ($null -ne $device) {
    try {
        $value = $device.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern)
        Write-Output "      device='$($value.Current.Value)'"
        Check ($value.Current.Value -ne "") "device name loaded from settings"
    } catch { Check $false "device ValuePattern failed: $($_.Exception.Message)" }
}

$stop = Find-Button "断开"
$start = Find-Button "启动连接"
Check ($null -ne $stop) "stop button exposed"
Check ($null -ne $start) "start button exposed"

if ($null -ne $stop) {
    $stop.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    Start-Sleep -Milliseconds 1500
    $status = Find-Aid "deviceLabel"
    Write-Output "      after stop='$($status.Current.Name)'"
    Check ($status.Current.Name -like "*等待连接*") "stop button left connected state"
    $start = Find-Button "启动连接"
    Check ($start.Current.IsEnabled) "start button enabled after stop"
}

if ($null -ne $start) {
    $start.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    Start-Sleep -Seconds 5
    $status = Find-Aid "deviceLabel"
    Write-Output "      after start='$($status.Current.Name)'"
    Check ($status.Current.Name -notmatch "等待连接|连接中|重连中") "start button reconnected"
}

Write-Output ("RESULT: {0} failure(s)" -f $script:Failures)
if ($script:Failures -gt 0) { exit 1 }
exit 0