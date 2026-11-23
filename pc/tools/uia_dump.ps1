
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
$root = [System.Windows.Automation.AutomationElement]::RootElement
$win = $root.FindFirst([System.Windows.Automation.TreeScope]::Children, (New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::NameProperty, 'SimpleTouch Agent')))
if ($win -eq $null) { Write-Output 'WINDOW_NOT_FOUND'; exit 1 }
$all = $win.FindAll([System.Windows.Automation.TreeScope]::Descendants, [System.Windows.Automation.Condition]::TrueCondition)
foreach ($e in $all) {
  $n = $e.Current.Name
  if ($n -ne $null -and $n -ne '') { Write-Output ($e.Current.ControlType.ProgrammaticName + " | enabled=" + $e.Current.IsEnabled + " | " + $n) }
}
