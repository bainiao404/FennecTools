param(
  [string]$Action = 'dump',
  [string]$Button = '',
  [string]$Tab = ''
)
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
$root = [System.Windows.Automation.AutomationElement]::RootElement
$cond = New-Object System.Windows.Automation.PropertyCondition(
    [System.Windows.Automation.AutomationElement]::NameProperty, 'SimpleTouch Agent')
$win = $root.FindFirst([System.Windows.Automation.TreeScope]::Children, $cond)
if ($null -eq $win) { Write-Output 'WINDOW NOT FOUND'; exit 1 }
if ($Action -eq 'dump') {
  $all = $win.FindAll([System.Windows.Automation.TreeScope]::Descendants,
      [System.Windows.Automation.Condition]::TrueCondition)
  foreach ($e in $all) {
    $name = $e.Current.Name; $aid = $e.Current.AutomationId
    if (-not $name -and -not $aid) { continue }
    $patterns = @()
    foreach ($p in $e.GetSupportedPatterns()) { $patterns += $p.ProgrammaticName.Replace('PatternIdentifiers.Pattern','') }
    Write-Output ("{0}`tName='{1}'`tAid='{2}'`tClass='{3}'`tSel={4}`tPatterns={5}" -f `
      $e.Current.ControlType.ProgrammaticName, $name, $aid, $e.Current.ClassName,
      $e.Current.IsSelected, ($patterns -join ','))
  }
  exit 0
}
if ($Action -eq 'invoke') {
  $target = $null
  if ($Tab -ne '') {
    $tabCond = New-Object System.Windows.Automation.PropertyCondition(
        [System.Windows.Automation.AutomationElement]::NameProperty, $Tab)
    $tab = $win.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $tabCond)
    if ($null -eq $tab) { Write-Output "TAB NOT FOUND: $Tab"; exit 1 }
    $scope = $tab
  } else { $scope = $win }
  $btnCond = New-Object System.Windows.Automation.PropertyCondition(
      [System.Windows.Automation.AutomationElement]::NameProperty, $Button)
  $btn = $scope.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $btnCond)
  if ($null -eq $btn) { Write-Output "BUTTON NOT FOUND: $Button"; exit 1 }
  $invoke = $btn.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)
  $invoke.Invoke()
  Write-Output "INVOKED: $Button"
  exit 0
}
