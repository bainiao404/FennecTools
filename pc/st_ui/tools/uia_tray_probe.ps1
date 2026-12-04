param(
    [string]$Exe,
    [string]$ConfigDir,
    [string]$QtBin = "D:\Qt\6.8.3\msvc2022_64\bin"
)

Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes

$PcRoot = Resolve-Path (Join-Path $PSScriptRoot "..\..")
if (-not $Exe) { $Exe = Join-Path $PcRoot "out\build\release\bin\st_agent_ui.exe" }
if (-not $ConfigDir) { $ConfigDir = Join-Path $PcRoot "out\tray-e2e" }
if (Test-Path $QtBin) { $env:PATH = "$QtBin;$env:PATH" }

$script:Failures = 0
function Check([bool]$condition, [string]$label) {
    if ($condition) { Write-Output "PASS  $label" }
    else { Write-Output "FAIL  $label"; $script:Failures++ }
}

function Get-AppWindow([int]$TimeoutSeconds = 10) {
    $end = (Get-Date).AddSeconds($TimeoutSeconds)
    do {
        $cond = New-Object System.Windows.Automation.PropertyCondition(
            [System.Windows.Automation.AutomationElement]::NameProperty, "SimpleTouch Agent")
        $found = [System.Windows.Automation.AutomationElement]::RootElement.FindFirst(
            [System.Windows.Automation.TreeScope]::Children, $cond)
        if ($null -ne $found) { return $found }
        Start-Sleep -Milliseconds 250
    } while ((Get-Date) -lt $end)
    return $null
}

function Invoke-CloseButton($Win) {
    $all = $Win.FindAll([System.Windows.Automation.TreeScope]::Descendants,
                        [System.Windows.Automation.Condition]::TrueCondition)
    foreach ($element in $all) {
        if ($element.Current.AutomationId -like "*closebtn") {
            $element.GetCurrentPattern(
                [System.Windows.Automation.InvokePattern]::Pattern).Invoke()
            return
        }
    }
    throw "closeButton not found in the UI Automation tree"
}

function Find-Aid($Win, [string]$Suffix) {
    $all = $Win.FindAll([System.Windows.Automation.TreeScope]::Descendants,
                        [System.Windows.Automation.Condition]::TrueCondition)
    foreach ($element in $all) {
        if ($element.Current.AutomationId -like "*$Suffix") { return $element }
    }
    return $null
}

function Find-Button($Win, [string]$Name) {
    $cond = New-Object System.Windows.Automation.AndCondition(
        (New-Object System.Windows.Automation.PropertyCondition(
            [System.Windows.Automation.AutomationElement]::NameProperty, $Name)),
        (New-Object System.Windows.Automation.PropertyCondition(
            [System.Windows.Automation.AutomationElement]::ControlTypeProperty,
            [System.Windows.Automation.ControlType]::Button)))
    return $Win.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $cond)
}

function Get-WindowState($Win) {
    return $Win.GetCurrentPattern(
        [System.Windows.Automation.WindowPattern]::Pattern).Current.WindowVisualState
}

function Wait-WindowGone([int]$TimeoutSeconds = 6) {
    $end = (Get-Date).AddSeconds($TimeoutSeconds)
    do {
        if ($null -eq (Get-AppWindow 0)) { return $true }
        Start-Sleep -Milliseconds 250
    } while ((Get-Date) -lt $end)
    return $false
}

function Show-Memory($Process, [string]$Label) {
    $Process.Refresh()
    Write-Output ("      {0}: workingSet={1:N0} private={2:N0}" -f
        $Label, $Process.WorkingSet64, $Process.PrivateMemorySize64)
}

if (Get-Process st_agent_ui -ErrorAction SilentlyContinue) {
    throw "st_agent_ui.exe is already running; close it before running this probe"
}
if (-not (Test-Path $Exe)) { throw "missing executable: $Exe" }
New-Item -ItemType Directory -Force -Path $ConfigDir | Out-Null

# 1. Normal launch on the screen-time page -> close button -> process alive, window
#    gone, memory released. The restored window must come back on the same page.
$proc = Start-Process -FilePath $Exe -ArgumentList @("--config-dir", $ConfigDir, "--page", "6") `
    -WorkingDirectory $PcRoot -PassThru
$win = Get-AppWindow 15
Check ($null -ne $win) "main window created"
if ($null -eq $win) {
    Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
    Write-Output ("RESULT: {0} failure(s)" -f $script:Failures)
    exit 1
}
Start-Sleep -Milliseconds 800
Show-Memory $proc "before close"
$before = $proc.WorkingSet64

$maximize = Find-Button $win "最大化"
Check ($null -ne $maximize) "maximize button exposed"
if ($null -ne $maximize) {
    $maximize.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    Start-Sleep -Milliseconds 600
    Check ((Get-WindowState $win) -eq "Maximized") "window maximized before close"
}

Invoke-CloseButton $win
Check (Wait-WindowGone 6) "close button removed the main window"
Check (-not $proc.HasExited) "process survives in background mode"
Start-Sleep -Milliseconds 1200
Show-Memory $proc "after background"
$after = $proc.WorkingSet64
Check ($after -lt $before) "background released working-set memory"

# 2. Second launch activates the primary and rebuilds the window.
$secondary = Start-Process -FilePath $Exe -ArgumentList @("--config-dir", $ConfigDir) `
    -WorkingDirectory $PcRoot -PassThru
$restored = Get-AppWindow 15
Check ($null -ne $restored) "second launch restored the main window"
if ($null -ne $restored) {
    Check ((Get-WindowState $restored) -eq "Maximized") `
        "restored window kept maximized state"
    Check ($null -ne (Find-Aid $restored "screenTimeValue")) `
        "restored window kept the screen-time page"
    Invoke-CloseButton $restored
    Start-Sleep -Milliseconds 800
    Check (Wait-WindowGone 6) "restored window can enter background again"
}
Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
Stop-Process -Id $secondary.Id -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 500

# 3. --background starts with services only (no top-level window).
$bg = Start-Process -FilePath $Exe `
    -ArgumentList @("--background", "--smoke", "30", "--config-dir", $ConfigDir) `
    -WorkingDirectory $PcRoot -PassThru
Start-Sleep -Seconds 2
Check ($null -eq (Get-AppWindow 0)) "background launch has no main window"
Check (-not $bg.HasExited) "background launch keeps the process alive"
$bgSecondary = Start-Process -FilePath $Exe -ArgumentList @("--config-dir", $ConfigDir) `
    -WorkingDirectory $PcRoot -PassThru
$bgWindow = Get-AppWindow 15
Check ($null -ne $bgWindow) "second launch restored a --background instance"
if ($null -ne $bgWindow) {
    Invoke-CloseButton $bgWindow
    Start-Sleep -Milliseconds 800
    Check (Wait-WindowGone 6) "background instance returns to tray on close"
}
Stop-Process -Id $bg.Id -Force -ErrorAction SilentlyContinue
Stop-Process -Id $bgSecondary.Id -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 500

# 4. LAN-only autostart: the listening service must survive UI destruction.
$lanDir = Join-Path $PcRoot "out\tray-e2e-lan"
New-Item -ItemType Directory -Force -Path $lanDir | Out-Null
@{
    connectionMode = "lan"
    lanServerEnabled = $true
    lanPort = 47826
    lanPairedDevices = @()
} | ConvertTo-Json | Set-Content -Path (Join-Path $lanDir "settings.json") -Encoding UTF8
$lanProc = Start-Process -FilePath $Exe `
    -ArgumentList @("--autostart", "--smoke", "40", "--config-dir", $lanDir) `
    -WorkingDirectory $PcRoot -PassThru
Start-Sleep -Seconds 3
Check (Test-NetConnection -ComputerName 127.0.0.1 -Port 47826 `
    -InformationLevel Quiet -WarningAction SilentlyContinue) "LAN service listening before close"
$lanWindow = Get-AppWindow 10
Check ($null -ne $lanWindow) "LAN instance window created"
if ($null -ne $lanWindow) {
    Invoke-CloseButton $lanWindow
    Start-Sleep -Seconds 2
    Check (Test-NetConnection -ComputerName 127.0.0.1 -Port 47826 `
        -InformationLevel Quiet -WarningAction SilentlyContinue) `
        "LAN service still listening in background"
    Check (-not $lanProc.HasExited) "LAN instance process survives background"
}
Stop-Process -Id $lanProc.Id -Force -ErrorAction SilentlyContinue

Write-Output ("RESULT: {0} failure(s)" -f $script:Failures)
if ($script:Failures -gt 0) { exit 1 }
exit 0
