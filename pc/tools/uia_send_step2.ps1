
param([string]$Mode = 'send')
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
$root = [System.Windows.Automation.AutomationElement]::RootElement
$app = $root.FindFirst([System.Windows.Automation.TreeScope]::Children, (New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::NameProperty, 'SimpleTouch Agent')))
if ($app -eq $null) { Write-Output 'APP_NOT_FOUND'; exit 1 }
$dlgCond = New-Object System.Windows.Automation.AndCondition(
  (New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ControlTypeProperty, [System.Windows.Automation.ControlType]::Window)),
  (New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::NameProperty, '选择要发送到手机的文件')))
$dlgs = $app.FindAll([System.Windows.Automation.TreeScope]::Descendants, $dlgCond)
Write-Output ("DIALOGS=" + $dlgs.Count)
if ($dlgs.Count -eq 0) { exit 1 }
$dlg = $dlgs[0]
if ($Mode -eq 'cancel') {
  $close = $dlg.FindFirst([System.Windows.Automation.TreeScope]::Descendants, (New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::NameProperty, '取消')))
  if ($close -ne $null) { $close.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke(); Write-Output 'CANCELLED' }
  exit 0
}
$editCond = New-Object System.Windows.Automation.AndCondition(
  (New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ControlTypeProperty, [System.Windows.Automation.ControlType]::Edit)),
  (New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::NameProperty, '文件名(N):')))
$edit = $dlg.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $editCond)
if ($edit -eq $null) {
  $combo = $dlg.FindFirst([System.Windows.Automation.TreeScope]::Descendants, (New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::NameProperty, '文件名(N):')))
  if ($combo -ne $null) { $edit = $combo.FindFirst([System.Windows.Automation.TreeScope]::Descendants, (New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ControlTypeProperty, [System.Windows.Automation.ControlType]::Edit))) }
}
if ($edit -eq $null) { Write-Output 'EDIT_NOT_FOUND'; exit 1 }
$edit.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).SetValue('D:\Project\SimpleTouch\tools\e2e_audio_tone.wav')
Write-Output 'VALUE_SET'
Start-Sleep -Milliseconds 400
$open = $dlg.FindFirst([System.Windows.Automation.TreeScope]::Descendants, (New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::NameProperty, '打开(O)')))
if ($open -eq $null) { Write-Output 'OPEN_NOT_FOUND'; exit 1 }
$open.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
Write-Output 'OPEN_CLICKED'
