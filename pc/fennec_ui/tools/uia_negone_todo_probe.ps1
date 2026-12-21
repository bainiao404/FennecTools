param(
    [string]$Exe,
    [string]$ConfigDir,
    [string]$QtBin = "D:\Qt\6.8.3\msvc2022_64\bin"
)
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
Add-Type -AssemblyName System.Windows.Forms

$ProjectRoot = Resolve-Path (Join-Path $PSScriptRoot "..\..")
if (-not $Exe) { $Exe = Join-Path $ProjectRoot "out\build\release\bin\FennecTools.exe" }
if (-not $ConfigDir) { $ConfigDir = Join-Path $ProjectRoot "out\negone-todo-uia-probe" }
if (Test-Path $QtBin) { $env:PATH = "$QtBin;$env:PATH" }
$Config = $ConfigDir

Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class TodoWin {
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll")] public static extern bool AttachThreadInput(uint a, uint b, bool attach);
    [DllImport("user32.dll")] public static extern bool BringWindowToTop(IntPtr h);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint dx, uint dy, uint d, UIntPtr e);
}
"@

$script:Failures = 0
function Check([bool]$condition, [string]$label) {
    if ($condition) { Write-Output "PASS  $label" } else { Write-Output "FAIL  $label"; $script:Failures++ }
}
function Get-Panel([int]$timeoutSeconds = 20) {
    $end = (Get-Date).AddSeconds($timeoutSeconds)
    do {
        $cond = [System.Windows.Automation.AndCondition]::new(
            [System.Windows.Automation.PropertyCondition]::new(
                [System.Windows.Automation.AutomationElement]::NameProperty, "负一屏"),
            [System.Windows.Automation.PropertyCondition]::new(
                [System.Windows.Automation.AutomationElement]::ControlTypeProperty,
                [System.Windows.Automation.ControlType]::Window))
        $found = [System.Windows.Automation.AutomationElement]::RootElement.FindFirst(
            [System.Windows.Automation.TreeScope]::Descendants, $cond)
        if ($null -ne $found) { return $found }
        Start-Sleep -Milliseconds 250
    } while ((Get-Date) -lt $end)
    return $null
}
function All-Desc($root) {
    return $root.FindAll([System.Windows.Automation.TreeScope]::Descendants,
        [System.Windows.Automation.Condition]::TrueCondition)
}
function Find-All-Aid($root, [string]$suffix) {
    $out = @()
    foreach ($e in (All-Desc $root)) {
        if ($e.Current.AutomationId -like ('*.' + $suffix)) { $out += $e }
    }
    return $out
}
function Find-All-Name($root, [string]$name) {
    $out = @()
    foreach ($e in (All-Desc $root)) {
        if ($e.Current.Name -eq $name) { $out += $e }
    }
    return $out
}
function Find-Window([string]$name) {
    $cond = [System.Windows.Automation.AndCondition]::new(
        [System.Windows.Automation.PropertyCondition]::new(
            [System.Windows.Automation.AutomationElement]::NameProperty, $name),
        [System.Windows.Automation.PropertyCondition]::new(
            [System.Windows.Automation.AutomationElement]::ControlTypeProperty,
            [System.Windows.Automation.ControlType]::Window))
    return [System.Windows.Automation.AutomationElement]::RootElement.FindFirst(
        [System.Windows.Automation.TreeScope]::Descendants, $cond)
}
function List-Items($root) {
    $out = @()
    foreach ($e in (All-Desc $root)) {
        if ($e.Current.ControlType -eq [System.Windows.Automation.ControlType]::ListItem -and
            $e.Current.AutomationId -like '*.negoneTodoList') { $out += $e }
    }
    return $out
}
function Activate($element) {
    $handle = [IntPtr]$element.Current.NativeWindowHandle
    $fg = [TodoWin]::GetForegroundWindow(); $a = 0; $b = 0
    $ta = [TodoWin]::GetWindowThreadProcessId($fg, [ref]$a)
    $tb = [TodoWin]::GetWindowThreadProcessId($handle, [ref]$b)
    [TodoWin]::AttachThreadInput($ta, $tb, $true) | Out-Null
    [TodoWin]::BringWindowToTop($handle) | Out-Null
    [TodoWin]::SetForegroundWindow($handle) | Out-Null
    [TodoWin]::AttachThreadInput($ta, $tb, $false) | Out-Null
    Start-Sleep -Milliseconds 250
}
function Mouse-Click([int]$x, [int]$y) {
    [TodoWin]::SetCursorPos($x, $y) | Out-Null
    Start-Sleep -Milliseconds 150
    [TodoWin]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
    [TodoWin]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 500
}
function Mouse-RightClick([int]$x, [int]$y) {
    [TodoWin]::SetCursorPos($x, $y) | Out-Null
    Start-Sleep -Milliseconds 150
    [TodoWin]::mouse_event(0x0008, 0, 0, 0, [UIntPtr]::Zero)
    [TodoWin]::mouse_event(0x0010, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 600
}
function Mouse-Drag([int]$x1, [int]$y1, [int]$x2, [int]$y2) {
    [TodoWin]::SetCursorPos($x1, $y1) | Out-Null
    Start-Sleep -Milliseconds 150
    [TodoWin]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 200
    for ($i = 1; $i -le 8; $i++) {
        $x = [int]($x1 + ($x2 - $x1) * $i / 8)
        $y = [int]($y1 + ($y2 - $y1) * $i / 8)
        [TodoWin]::SetCursorPos($x, $y) | Out-Null
        Start-Sleep -Milliseconds 60
    }
    Start-Sleep -Milliseconds 200
    [TodoWin]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 700
}
function Find-MenuItem([string]$name) {
    $end = (Get-Date).AddSeconds(5)
    do {
        $cond = [System.Windows.Automation.AndCondition]::new(
            [System.Windows.Automation.PropertyCondition]::new(
                [System.Windows.Automation.AutomationElement]::NameProperty, $name),
            [System.Windows.Automation.PropertyCondition]::new(
                [System.Windows.Automation.AutomationElement]::ControlTypeProperty,
                [System.Windows.Automation.ControlType]::MenuItem))
        $found = [System.Windows.Automation.AutomationElement]::RootElement.FindFirst(
            [System.Windows.Automation.TreeScope]::Descendants, $cond)
        if ($null -ne $found) { return $found }
        Start-Sleep -Milliseconds 150
    } while ((Get-Date) -lt $end)
    return $null
}
function Click-Element($element) {
    $r = $element.Current.BoundingRectangle
    Mouse-Click ([int]($r.Left + $r.Width / 2)) ([int]($r.Top + $r.Height / 2))
}
function Hover-Element($element) {
    $r = $element.Current.BoundingRectangle
    $x = [int]($r.Left + $r.Width / 2); $y = [int]($r.Top + $r.Height / 2)
    [TodoWin]::SetCursorPos($x, $y) | Out-Null
    Start-Sleep -Milliseconds 200
    [TodoWin]::SetCursorPos($x + 2, $y) | Out-Null
    Start-Sleep -Milliseconds 600
}
function Click-Rect($rect) {
    Mouse-Click ([int]($rect.Left + $rect.Width / 2)) ([int]($rect.Top + $rect.Height / 2))
}
function Add-Todo($inputElement, $addButton, [string]$text) {
    $inputElement.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).SetValue($text)
    $addButton.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    Start-Sleep -Milliseconds 500
}

if (Test-Path $Config) { Remove-Item -Recurse -Force $Config }
New-Item -ItemType Directory -Force -Path (Join-Path $Config "addons\com.simpletouch.negone") | Out-Null
Set-Content -Path (Join-Path $Config "addons.json") -Encoding UTF8 -Value '{ "version": 1, "addons": { "com.simpletouch.negone": { "enabled": true } } }'
$layout = @{
    version = 1; activePage = 0; pages = @(@{
        items = @(
            @{ id = "todo-a"; type = "todo"; x = 0; y = 0; w = 4; h = 2; config = @{} },
            @{ id = "todo-b"; type = "todo"; x = 0; y = 2; w = 4; h = 2; config = @{} }
        )
    })
} | ConvertTo-Json -Depth 10
Set-Content -Path (Join-Path $Config "addons\com.simpletouch.negone\layout.json") -Encoding UTF8 -Value $layout

$process = Start-Process -FilePath $Exe -ArgumentList @(
    "--config-dir", $Config, "--instance-suffix", "todo-uia",
    "--addons-show", "com.simpletouch.negone") -PassThru
$panel = Get-Panel 20
Check ($null -ne $panel) "panel created"
if ($null -eq $panel) { Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue; exit 1 }
Start-Sleep -Milliseconds 800
Activate $panel

Check ((Find-All-Aid $panel "negoneTodoList").Count -eq 0) "two todo lists start empty"
Check ((Find-All-Aid $panel "negoneTodoInput").Count -eq 2) "two add inputs"
Check ((Find-All-Aid $panel "negoneTodoFilter").Count -eq 6) "three filter chips per widget"

# Configure the vertical height of the bottom widget (no overlap with the top one).
$configButtons = @(Find-All-Name $panel "配置 待办" |
    Sort-Object { $_.Current.BoundingRectangle.Top })
Check ($configButtons.Count -eq 2) "two todo config buttons"
if ($configButtons.Count -eq 2) {
    Activate $panel
    Click-Element $configButtons[1]
    $dialog = Find-Window "配置 · 待办"
    Check ($null -ne $dialog) "todo config dialog opens"
    if ($null -ne $dialog) {
        $combo = @(All-Desc $dialog | Where-Object {
            $_.Current.ControlType -eq [System.Windows.Automation.ControlType]::ComboBox })[0]
        Check ($null -ne $combo) "height field exposed"
        if ($null -ne $combo) {
            Check ($combo.Current.Name -eq "竖向网格高度（格）") "height field labelled"
            Click-Element $combo
            Start-Sleep -Milliseconds 600
            $three = @(All-Desc ([System.Windows.Automation.AutomationElement]::RootElement) |
                Where-Object {
                    $_.Current.ProcessId -eq $process.Id -and
                    $_.Current.ControlType -eq [System.Windows.Automation.ControlType]::ListItem -and
                    $_.Current.Name -eq "3" })[0]
            Check ($null -ne $three) "height option 3 exposed"
            if ($null -ne $three) { Click-Element $three }
            else { [System.Windows.Forms.SendKeys]::SendWait("{ESC}") }
        }
        $ok = @(Find-All-Name $dialog "确定")[0]
        if ($null -ne $ok) { Click-Element $ok }
        else { [System.Windows.Forms.SendKeys]::SendWait("{ESC}") }
        Start-Sleep -Milliseconds 1800
        $layoutPath = Join-Path $Config "addons\com.simpletouch.negone\layout.json"
        $layout = Get-Content $layoutPath -Raw -Encoding UTF8 | ConvertFrom-Json
        $todoB = @($layout.pages[0].items | Where-Object { $_.id -eq "todo-b" })[0]
        Check ($todoB.h -eq 3) "configured todo height persisted ($($todoB.h))"
    }
}

$inputElement = (Find-All-Aid $panel "negoneTodoInput")[0]
$addButton = (Find-All-Aid $panel "negoneTodoAdd")[0]
Add-Todo $inputElement $addButton "milk"
$items = List-Items $panel
Check ($items.Count -eq 2) "one add shows in both widgets (global share)"
Check (@($items | Where-Object { $_.Current.Name -like "*milk*" }).Count -eq 2) "row name contains milk"

Add-Todo $inputElement $addButton "report"
Add-Todo $inputElement $addButton "checkup"
Check ((List-Items $panel).Count -eq 6) "three adds x two widgets"

# Switch the first widget to 全部 (physical chip click; fall back to UIA Invoke).
$allChips = @(Find-All-Aid $panel "negoneTodoFilter" |
    Where-Object { $_.Current.Name -eq "筛选 全部" } |
    Sort-Object { $_.Current.BoundingRectangle.Top })
Activate $panel
Click-Rect $allChips[0].Current.BoundingRectangle
Start-Sleep -Milliseconds 500
$total = (List-Items $panel).Count
if ($total -ne 5) {
    try { $allChips[0].GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke() } catch {}
    Start-Sleep -Milliseconds 500
    $total = (List-Items $panel).Count
}
Check ($total -eq 6) "全部 filter still shows all rows ($total)"

# Click the first row's checkbox (x = row left + 14).
$milk = @(List-Items $panel | Where-Object { $_.Current.Name -like "*milk*" } |
    Sort-Object { $_.Current.BoundingRectangle.Top })[0]
$r = $milk.Current.BoundingRectangle
Activate $panel
Mouse-Click ([int]($r.Left + 14)) ([int]($r.Top + $r.Height / 2))
Start-Sleep -Milliseconds 500
$names = @(List-Items $panel | ForEach-Object { $_.Current.Name })
Check (($names -join "|") -match "\[x\] milk") "checkbox click marks milk done"
Check ((List-Items $panel).Count -eq 5) "全部 filter keeps completed row visible"

# Star: click the star zone of the report row (row left + 34).
$report = @(List-Items $panel | Where-Object { $_.Current.Name -like "*report*" } |
    Sort-Object { $_.Current.BoundingRectangle.Top })[0]
$r = $report.Current.BoundingRectangle
Activate $panel
Mouse-Click ([int]($r.Left + 34)) ([int]($r.Top + $r.Height / 2))
Start-Sleep -Milliseconds 500
$names = @(List-Items $panel | ForEach-Object { $_.Current.Name })
Check (($names -join "|") -match "report · 重要") "star click marks report important"

# Due date via row context menu: 截止日期 -> 明天.
$report = @(List-Items $panel | Where-Object { $_.Current.Name -like "*report*" } |
    Sort-Object { $_.Current.BoundingRectangle.Top })[0]
$r = $report.Current.BoundingRectangle
Activate $panel
Mouse-RightClick ([int]($r.Left + 120)) ([int]($r.Top + $r.Height / 2))
$dueItem = Find-MenuItem "截止日期"
Check ($null -ne $dueItem) "context menu has 截止日期"
if ($null -ne $dueItem) {
    Hover-Element $dueItem
    $tomorrow = Find-MenuItem "明天"
    Check ($null -ne $tomorrow) "due submenu opens"
    if ($null -ne $tomorrow) { Click-Element $tomorrow }
}
Start-Sleep -Milliseconds 500
$names = @(List-Items $panel | ForEach-Object { $_.Current.Name })
Check (($names -join "|") -match "report · 重要 · 明天") "due date shown in row"

# Due chip click: open the date menu on the chip itself and clear the date.
$report = @(List-Items $panel | Where-Object { $_.Current.Name -like "*report*" } |
    Sort-Object { $_.Current.BoundingRectangle.Top })[0]
$r = $report.Current.BoundingRectangle
Activate $panel
Mouse-Click ([int]($r.Right - 39)) ([int]($r.Top + $r.Height / 2))
$clearDue = Find-MenuItem "清除日期"
Check ($null -ne $clearDue) "due chip opens date menu"
if ($null -ne $clearDue) { Click-Element $clearDue }
Start-Sleep -Milliseconds 500
$names = @(List-Items $panel | ForEach-Object { $_.Current.Name })
Check (-not (($names -join "|") -match "report · 重要 · 明天")) "due chip clear removes date"

# Drag report below checkup in the first widget (全部 filter).
$rows = @(List-Items $panel | Sort-Object { $_.Current.BoundingRectangle.Top })
$report = @($rows | Where-Object { $_.Current.Name -like "*report*" })[0]
$checkup = @($rows | Where-Object { $_.Current.Name -like "*checkup*" } |
    Sort-Object { $_.Current.BoundingRectangle.Top })[0]
$rr = $report.Current.BoundingRectangle
$cr = $checkup.Current.BoundingRectangle
Activate $panel
Mouse-Drag ([int]($rr.Left + 120)) ([int]($rr.Top + $rr.Height / 2)) `
    ([int]($cr.Left + 120)) ([int]($cr.Top + $cr.Height - 3))
$order = @(Get-Content (Join-Path $Config "addons\com.simpletouch.negone\todo.json") -Raw -Encoding UTF8 |
    ConvertFrom-Json).items | ForEach-Object { $_.text }
Check (($order -join ",") -eq "milk,checkup,report") "drag reorder persisted ($($order -join ','))"

# Clear completed via overflow menu, then Ctrl+Z restores it.
$overflow = @(Find-All-Aid $panel "negoneTodoOverflow" |
    Sort-Object { $_.Current.BoundingRectangle.Top })[0]
Activate $panel
Click-Element $overflow
Start-Sleep -Milliseconds 600
$clear = Find-MenuItem "清除已完成 (1)"
Check ($null -ne $clear) "overflow menu has clear completed"
if ($null -ne $clear) { Click-Element $clear }
Start-Sleep -Milliseconds 500
Check ((List-Items $panel).Count -eq 4) "clear completed removes done row"
$firstRow = @(List-Items $panel | Sort-Object { $_.Current.BoundingRectangle.Top })[0]
$fr = $firstRow.Current.BoundingRectangle
Activate $panel
Mouse-Click ([int]($fr.Left + 120)) ([int]($fr.Top + $fr.Height / 2))
[System.Windows.Forms.SendKeys]::SendWait("^z")
Start-Sleep -Milliseconds 600
$names = @(List-Items $panel | ForEach-Object { $_.Current.Name })
Check (($names -join "|") -match "\[x\] milk") "Ctrl+Z restores cleared item"

# Persistence: close and reopen.
Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
Wait-Process -Id $process.Id -Timeout 5 -ErrorAction SilentlyContinue
Start-Sleep -Seconds 1
$todoJson = Join-Path $Config "addons\com.simpletouch.negone\todo.json"
Check (Test-Path $todoJson) "todo.json persisted"
$saved = Get-Content $todoJson -Raw -Encoding UTF8 | ConvertFrom-Json
Check ($saved.items.Count -eq 3) "todo.json has 3 items"
Check (($saved.items | Where-Object { $_.text -eq "milk" }).done) "done state persisted"

# Forced close marks the add-on disabled in addons.json and leaves runtime.lock;
# clear both so the restart exercises normal re-enable instead of the crash-loop guard.
Set-Content -Path (Join-Path $Config "addons.json") -Encoding UTF8 -Value '{ "version": 1, "addons": { "com.simpletouch.negone": { "enabled": true } } }'
Remove-Item -Force -ErrorAction SilentlyContinue (Join-Path $Config "addons\com.simpletouch.negone\runtime.lock")

Start-Sleep -Milliseconds 500
$process = Start-Process -FilePath $Exe -ArgumentList @(
    "--config-dir", $Config, "--instance-suffix", "todo-uia2",
    "--addons-show", "com.simpletouch.negone") -PassThru
$panel = Get-Panel 20
Check ($null -ne $panel) "panel recreated"
if ($null -ne $panel) {
    Start-Sleep -Milliseconds 800
    Activate $panel
    $total = (List-Items $panel).Count
    Check ($total -eq 4) "rows restored after restart (2 active x2 widgets)"
}
Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue

Write-Output "RESULT: $script:Failures failure(s)"
exit $script:Failures