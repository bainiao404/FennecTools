param(
    [string]$Exe,
    [string]$ConfigDir,
    [string]$QtBin = "D:\Qt\6.8.3\msvc2022_64\bin"
)

Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes

$ProjectRoot = Resolve-Path (Join-Path $PSScriptRoot "..\..")
if (-not $Exe) { $Exe = Join-Path $ProjectRoot "out\build\release\bin\FennecTools.exe" }
if (-not $ConfigDir) { $ConfigDir = Join-Path $ProjectRoot "out\negone-uia-probe" }
if (Test-Path $QtBin) { $env:PATH = "$QtBin;$env:PATH" }

$script:Failures = 0
function Check([bool]$Condition, [string]$Label) {
    if ($Condition) { Write-Output "PASS  $Label" }
    else { Write-Output "FAIL  $Label"; $script:Failures++ }
}

function Get-Window([string]$Title, [int]$TimeoutSeconds = 15) {
    $end = (Get-Date).AddSeconds($TimeoutSeconds)
    do {
        $nameCondition = [System.Windows.Automation.PropertyCondition]::new(
            [System.Windows.Automation.AutomationElement]::NameProperty, $Title)
        $typeCondition = [System.Windows.Automation.PropertyCondition]::new(
            [System.Windows.Automation.AutomationElement]::ControlTypeProperty,
            [System.Windows.Automation.ControlType]::Window)
        $condition = [System.Windows.Automation.AndCondition]::new(
            $nameCondition, $typeCondition)
        try {
            $found = [System.Windows.Automation.AutomationElement]::RootElement.FindFirst(
                [System.Windows.Automation.TreeScope]::Descendants, $condition)
        } catch {
            $found = $null
        }
        if ($found -ne $null) { return $found }
        Start-Sleep -Milliseconds 250
    } while ((Get-Date) -lt $end)
    return $null
}

function Find-Name($Window, [string]$Name) {
    $condition = [System.Windows.Automation.PropertyCondition]::new(
        [System.Windows.Automation.AutomationElement]::NameProperty, $Name)
    try {
        return $Window.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $condition)
    } catch {
        return $null
    }
}

function Find-Button($Window, [string]$Name) {
    $nameCondition = [System.Windows.Automation.PropertyCondition]::new(
        [System.Windows.Automation.AutomationElement]::NameProperty, $Name)
    $typeCondition = [System.Windows.Automation.PropertyCondition]::new(
        [System.Windows.Automation.AutomationElement]::ControlTypeProperty,
        [System.Windows.Automation.ControlType]::Button)
    $condition = [System.Windows.Automation.AndCondition]::new(
        $nameCondition, $typeCondition)
    try {
        return $Window.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $condition)
    } catch {
        return $null
    }
}

function Invoke-Element($Element) {
    if ($Element -eq $null) { return $false }
    $pattern = $Element.GetCurrentPattern(
        [System.Windows.Automation.InvokePattern]::Pattern)
    $pattern.Invoke()
    return $true
}

if (Get-Process FennecTools -ErrorAction SilentlyContinue) {
    throw "FennecTools.exe is already running; close it before running this probe"
}
if (-not (Test-Path $Exe)) { throw "missing executable: $Exe" }
if (Test-Path $ConfigDir) { Remove-Item -Recurse -Force $ConfigDir }
New-Item -ItemType Directory -Force -Path $ConfigDir | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $ConfigDir "addons\com.fennectools.negone") | Out-Null
Set-Content -Path (Join-Path $ConfigDir "addons.json") -Encoding UTF8 -Value '{ "version": 1, "addons": { "com.fennectools.negone": { "enabled": true } } }'
Set-Content -Path (Join-Path $ConfigDir "addons\com.fennectools.negone\layout.json") -Encoding UTF8 -Value '{ "version": 1, "activePage": 0, "pages": [ { "items": [] } ] }'

$process = Start-Process -FilePath $Exe -ArgumentList @(
    "--config-dir", $ConfigDir,
    "--instance-suffix", "negone-uia",
    "--addons-show", "com.fennectools.negone"
) -WorkingDirectory $ProjectRoot -PassThru

$panel = Get-Window "负一屏" 20
Check ($panel -ne $null) "panel window created"
if ($panel -eq $null) {
    Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
    Write-Output ("RESULT: {0} failure(s)" -f $script:Failures)
    exit 1
}
Start-Sleep -Milliseconds 800

Check ((Find-Name $panel "负一屏网格") -ne $null) "panel grid exposed"
Check ((Find-Name $panel "媒体控制 卡片") -eq $null) "media card absent initially"

$addWidget = Find-Button $panel "添加组件"
Check ($addWidget -ne $null) "add-widget button exposed"
Invoke-Element $addWidget | Out-Null
$gallery = Get-Window "组件库" 10
Check ($gallery -ne $null) "gallery window created"
if ($gallery -ne $null) {
    $addMedia = Find-Button $gallery "添加媒体控制"
    Check ($addMedia -ne $null) "media gallery entry exposed"
    Invoke-Element $addMedia | Out-Null
    Start-Sleep -Milliseconds 900
    Check ((Find-Name $panel "媒体控制 卡片") -ne $null) "media card added"
    $closeGallery = Find-Button $gallery "关闭"
    Invoke-Element $closeGallery | Out-Null
    Start-Sleep -Milliseconds 500
}

$addPage = Find-Button $panel "添加页面"
Check ($addPage -ne $null) "add-page button exposed"
Invoke-Element $addPage | Out-Null
Start-Sleep -Milliseconds 700
Check ((Find-Button $panel "第 2 页") -ne $null) "second page dot created"

$settings = Find-Button $panel "负一屏设置"
Check ($settings -ne $null) "settings button exposed"
Invoke-Element $settings | Out-Null
$settingsDialog = Get-Window "负一屏设置" 10
Check ($settingsDialog -ne $null) "settings dialog created"
if ($settingsDialog -ne $null) {
    $closeSettings = Find-Button $settingsDialog "关闭"
    Invoke-Element $closeSettings | Out-Null
    Start-Sleep -Milliseconds 400
}

Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 500
Write-Output ("RESULT: {0} failure(s)" -f $script:Failures)
if ($script:Failures -gt 0) { exit 1 }
exit 0
