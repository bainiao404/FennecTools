param(
    [string]$Exe,
    [string]$ConfigDir,
    [string]$QtBin = "D:\Qt\6.8.3\msvc2022_64\bin"
)

Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes

$ProjectRoot = Resolve-Path (Join-Path $PSScriptRoot "..\..")
if (-not $Exe) { $Exe = Join-Path $ProjectRoot "out\build\release\bin\FennecTools.exe" }
if (-not $ConfigDir) { $ConfigDir = Join-Path $ProjectRoot "out\negone-packages-probe" }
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
        $condition = [System.Windows.Automation.AndCondition]::new($nameCondition, $typeCondition)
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
    $condition = [System.Windows.Automation.AndCondition]::new($nameCondition, $typeCondition)
    try {
        return $Window.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $condition)
    } catch {
        return $null
    }
}

function Invoke-Element($Element) {
    if ($Element -eq $null) { return $false }
    try {
        $pattern = $Element.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)
        $pattern.Invoke()
        return $true
    } catch {
        return $false
    }
}

if (Get-Process FennecTools -ErrorAction SilentlyContinue) {
    throw "FennecTools.exe is already running; close it before running this probe"
}
if (-not (Test-Path $Exe)) { throw "missing executable: $Exe" }
if (Test-Path $ConfigDir) { Remove-Item -Recurse -Force $ConfigDir }
$addonDir = Join-Path $ConfigDir "addons\com.simpletouch.negone"
New-Item -ItemType Directory -Force -Path $addonDir | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $addonDir "widgets") | Out-Null
Copy-Item -Recurse (Join-Path $ProjectRoot "fennec_tests\fixtures\widget_packages\demo") `
    (Join-Path $addonDir "widgets\com.example.demo")
Set-Content -Path (Join-Path $ConfigDir "addons.json") -Encoding UTF8 `
    -Value '{ "version": 1, "addons": { "com.simpletouch.negone": { "enabled": true } } }'
Set-Content -Path (Join-Path $addonDir "widgets.json") -Encoding UTF8 -Value '{ "version": 1, "packages": { "com.example.demo": { "version": "1.0.0", "kind": "declarative", "enabled": true, "trusted": true, "permissions": ["host.query.device.status", "host.subscribe.device", "host.invoke.app.openPage", "files.read"], "roots": [] } } }'
Set-Content -Path (Join-Path $addonDir "layout.json") -Encoding UTF8 -Value '{ "version": 1, "activePage": 0, "columns": 6, "pages": [ { "items": [ { "id": "demo", "type": "com.example.demo.status", "x": 0, "y": 0, "w": 4, "h": 2, "config": { "label": "UIA 示例", "refreshMin": 5, "showDetail": true } } ] } ] }'

$process = Start-Process -FilePath $Exe -ArgumentList @(
    "--config-dir", $ConfigDir,
    "--instance-suffix", "negone-packages",
    "--addons-show", "com.simpletouch.negone"
) -WorkingDirectory $ProjectRoot -PassThru

$panel = Get-Window "负一屏" 20
Check ($panel -ne $null) "panel window created"
if ($panel -eq $null) {
    Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
    Write-Output ("RESULT: {0} failure(s)" -f $script:Failures)
    exit 1
}
Start-Sleep -Milliseconds 1000
Check ((Find-Name $panel "示例状态") -ne $null) "declarative package card registered"
Check ((Find-Name $panel "UIA 示例") -ne $null) "package config rendered"
Check ((Find-Name $panel "示例包资源") -ne $null) "package asset read through ctx.files"

Invoke-Element (Find-Button $panel "添加组件") | Out-Null
$gallery = Get-Window "组件库" 10
Check ($gallery -ne $null) "gallery window created"
if ($gallery -ne $null) {
    Check ((Find-Button $gallery "添加示例状态") -ne $null) "package widget listed in gallery"
    Check ((Find-Button $gallery "添加示例时钟") -ne $null) "second package widget listed in gallery"
    Invoke-Element (Find-Button $gallery "关闭") | Out-Null
    Start-Sleep -Milliseconds 500
}

Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 500
Write-Output ("RESULT: {0} failure(s)" -f $script:Failures)
if ($script:Failures -gt 0) { exit 1 }