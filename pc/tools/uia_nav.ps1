# 0.29.0 页面栏驱动：列出页面项 → 按名称选中 → 折叠/展开并复述状态
# 用法: uia_nav.ps1 [-Select 设置] [-ToggleCollapse] [-Dump]
param(
    [string]$Select = '',
    [switch]$ToggleCollapse,
    [switch]$Dump
)
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
$root = [System.Windows.Automation.AutomationElement]::RootElement
$win = $root.FindFirst([System.Windows.Automation.TreeScope]::Children,
    (New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::NameProperty, 'SimpleTouch Agent')))
if ($win -eq $null) { Write-Output 'WINDOW_NOT_FOUND'; exit 1 }

$tabCond = New-Object System.Windows.Automation.PropertyCondition(
    [System.Windows.Automation.AutomationElement]::ControlTypeProperty,
    [System.Windows.Automation.ControlType]::TabItem)
$items = $win.FindAll([System.Windows.Automation.TreeScope]::Descendants, $tabCond)
$names = @()
foreach ($i in $items) { $names += $i.Current.Name }
Write-Output ("PAGES: " + ($names -join ' | '))

if ($Dump) {
    $all = $win.FindAll([System.Windows.Automation.TreeScope]::Descendants, [System.Windows.Automation.Condition]::TrueCondition)
    foreach ($e in $all) {
        $n = $e.Current.Name
        if ($n -ne $null -and $n -ne '') {
            Write-Output ($e.Current.ControlType.ProgrammaticName + " | enabled=" + $e.Current.IsEnabled + " | " + $n)
        }
    }
}

if ($Select -ne '') {
    $target = $null
    foreach ($i in $items) { if ($i.Current.Name -eq $Select) { $target = $i; break } }
    if ($target -eq $null) { Write-Output "TAB_NOT_FOUND: $Select"; exit 2 }
    $sel = $target.GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern)
    $sel.Select()
    Write-Output ("SELECTED: " + $Select)
}

if ($ToggleCollapse) {
    $btnCond = New-Object System.Windows.Automation.PropertyCondition(
        [System.Windows.Automation.AutomationElement]::NameProperty, '收起页面栏')
    $btn = $win.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $btnCond)
    if ($btn -eq $null) {
        $btnCond2 = New-Object System.Windows.Automation.PropertyCondition(
            [System.Windows.Automation.AutomationElement]::NameProperty, '展开页面栏')
        $btn = $win.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $btnCond2)
    }
    if ($btn -eq $null) { Write-Output 'COLLAPSE_BUTTON_NOT_FOUND'; exit 3 }
    $btn.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    Write-Output 'COLLAPSE_TOGGLED'
}
