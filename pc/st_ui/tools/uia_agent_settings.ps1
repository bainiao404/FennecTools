param([string]$WindowName = "SimpleTouch Agent", [double]$Value = 150)
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
$root = [System.Windows.Automation.AutomationElement]::RootElement
$cond = New-Object System.Windows.Automation.PropertyCondition(
    [System.Windows.Automation.AutomationElement]::NameProperty, $WindowName)
$win = $root.FindFirst([System.Windows.Automation.TreeScope]::Children, $cond)
if ($null -eq $win) { Write-Output "FAIL window"; exit 1 }

$settingsCond = New-Object System.Windows.Automation.AndCondition(
    (New-Object System.Windows.Automation.PropertyCondition(
        [System.Windows.Automation.AutomationElement]::NameProperty, "设置")),
    (New-Object System.Windows.Automation.PropertyCondition(
        [System.Windows.Automation.AutomationElement]::ControlTypeProperty,
        [System.Windows.Automation.ControlType]::ListItem)))
$settings = $win.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $settingsCond)
if ($null -eq $settings) { Write-Output "FAIL settings item"; exit 1 }
$settings.GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern).Select()
Start-Sleep -Milliseconds 400

$all = $win.FindAll([System.Windows.Automation.TreeScope]::Descendants,
    [System.Windows.Automation.Condition]::TrueCondition)
$slider = $null
foreach ($e in $all) {
    if ($e.Current.AutomationId -like "*sensitivitySlider") { $slider = $e; break }
}
if ($null -eq $slider) { Write-Output "FAIL slider"; exit 1 }
$range = $slider.GetCurrentPattern([System.Windows.Automation.RangeValuePattern]::Pattern)
Write-Output "before=$($range.Current.Value)"
$range.SetValue($Value)
Start-Sleep -Milliseconds 500
Write-Output "after=$($range.Current.Value)"
exit 0