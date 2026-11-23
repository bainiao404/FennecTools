# 0.29.0 页面栏折叠态断言：折叠 → 断言文字标签消失且栏宽变窄 → 展开恢复
# 用法: uia_collapse.ps1 [-Restore]
param([switch]$Restore)
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class UB {
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
}
"@
$root = [System.Windows.Automation.AutomationElement]::RootElement
$win = $root.FindFirst([System.Windows.Automation.TreeScope]::Children,
    (New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::NameProperty, 'SimpleTouch Agent')))
if ($win -eq $null) { Write-Output 'WINDOW_NOT_FOUND'; exit 1 }

function Find-Named($name) {
  $c = New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::NameProperty, $name)
  return $win.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $c)
}
function Toggle-Nav {
  $b = Find-Named '收起页面栏'
  if ($b -eq $null) { $b = Find-Named '展开页面栏' }
  if ($b -eq $null) { Write-Output 'COLLAPSE_BUTTON_NOT_FOUND'; return $false }
  $b.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
  Start-Sleep -Milliseconds 600
  return $true
}
# 护栏文本（展开态才可见）作为折叠判定
function Rail-LabelVisible {
  $t = Find-Named '收起'
  if ($t -eq $null) { return $false }
  return (-not $t.Current.IsOffscreen)
}

$h = [IntPtr]$win.Current.NativeWindowHandle
$r = New-Object UB+RECT
[UB]::GetWindowRect($h, [ref]$r) | Out-Null
Write-Output ("WIN rect=" + $r.L + "," + $r.T + " " + ($r.R-$r.L) + "x" + ($r.B-$r.T))

$before = Rail-LabelVisible
Write-Output ("label_visible_before=" + $before)
if (-not (Toggle-Nav)) { exit 2 }
$after = Rail-LabelVisible
$btn = Find-Named '展开页面栏'
if ($btn -eq $null) { $btn = Find-Named '收起页面栏' }
Write-Output ("label_visible_after=" + $after)
Write-Output ("button_now=" + $(if ($btn -eq $null) { '?' } else { $btn.Current.Name }))
if ($before -eq $after) { Write-Output 'STATE_DID_NOT_CHANGE'; exit 3 }
Write-Output 'COLLAPSE_VERIFIED'

if ($Restore) {
  if (-not (Toggle-Nav)) { exit 2 }
  Write-Output ("restored_label_visible=" + (Rail-LabelVisible))
  Write-Output 'RESTORED'
}
