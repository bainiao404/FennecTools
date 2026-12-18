param(
    [string]$WindowName = "SimpleTouch Agent"
)

# Tile editor UIA probe (0.42.0): selects the 6th nav row (磁贴) by index, so the script
# itself stays ASCII-only and works with Windows PowerShell 5.1 (no UTF-8 BOM needed).

Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes

$script:Failures = 0
function Check([bool]$condition, [string]$label) {
    if ($condition) { Write-Output "PASS  $label" }
    else { Write-Output "FAIL  $label"; $script:Failures++ }
}

$root = [System.Windows.Automation.AutomationElement]::RootElement
$cond = New-Object System.Windows.Automation.PropertyCondition(
    [System.Windows.Automation.AutomationElement]::NameProperty, $WindowName)
$win = $root.FindFirst([System.Windows.Automation.TreeScope]::Children, $cond)
Check ($null -ne $win) "window found: $WindowName"
if ($null -eq $win) { exit 1 }

function Get-All {
    return $win.FindAll([System.Windows.Automation.TreeScope]::Descendants,
        [System.Windows.Automation.Condition]::TrueCondition)
}

function Find-Aid([string]$suffix) {
    foreach ($e in (Get-All)) {
        $aid = $e.Current.AutomationId
        if ($aid.EndsWith($suffix)) { return $e }
    }
    return $null
}

function Find-Name([string]$name) {
    foreach ($e in (Get-All)) {
        if ($e.Current.Name -eq $name) { return $e }
    }
    return $null
}

function Invoke-Button($element, [string]$label) {
    if ($null -eq $element) { return $false }
    try {
        $element.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
        Start-Sleep -Milliseconds 350
        return $true
    } catch {
        Write-Output "FAIL  $label (invoke)"
        $script:Failures++
        return $false
    }
}

function Select-NavIndex([int]$index) {
    $items = @()
    foreach ($e in (Get-All)) {
        if ($e.Current.ControlType -eq [System.Windows.Automation.ControlType]::ListItem -and
            $e.Current.AutomationId -like "*navList*") {
            $items += $e
        }
    }
    Check ($items.Count -ge ($index + 1)) "nav has at least $($index + 1) rows (got $($items.Count))"
    if ($items.Count -lt ($index + 1)) { return $false }
    $items[$index].GetCurrentPattern(
        [System.Windows.Automation.SelectionItemPattern]::Pattern).Select()
    Start-Sleep -Milliseconds 500
    return $true
}

if (-not (Select-NavIndex 5)) { exit 1 }

$boardList = Find-Aid "tileBoardList"
Check ($null -ne $boardList) "tile: board list exposed"
if ($null -ne $boardList) {
    $boardItems = @()
    foreach ($e in (Get-All)) {
        if ($e.Current.ControlType -eq [System.Windows.Automation.ControlType]::ListItem -and
            $e.Current.AutomationId -like "*tileBoardList*") {
            $boardItems += $e
        }
    }
    Check ($boardItems.Count -ge 1) "tile: at least one board row ($($boardItems.Count))"
}
Check ($null -ne (Find-Aid "tileNewBoard")) "tile: new-board button"
Check ($null -ne (Find-Aid "tileAddButton")) "tile: add-tile button"
Check ($null -ne (Find-Aid "tileSaveButton")) "tile: save/push button"
Check ($null -ne (Find-Aid "tileCanvasScroll")) "tile: canvas scroll area"
Check ($null -ne (Find-Name "撤销")) "tile: undo toolbar button"
Check ($null -ne (Find-Name "重做")) "tile: redo toolbar button"
Check ($null -ne (Find-Name "网格参考线")) "tile: grid toolbar button"
Check ($null -eq (Find-Aid "tileAddGroup")) "tile: legacy add-group button absent"
Check ($null -eq (Find-Aid "tileGroupTitle")) "tile: legacy group headers absent"

# 0.47 palette: add button opens the searchable palette; close button returns.
$add = Find-Aid "tileAddButton"
if (Invoke-Button $add "tile: open add palette") {
    Check ($null -ne (Find-Aid "tilePalette")) "tile: palette opened"
    Check ($null -ne (Find-Aid "tilePaletteSearch")) "tile: palette search exposed"
    $close = Find-Name "关闭添加磁贴"
    Check ($null -ne $close) "tile: palette close button"
    if ($null -ne $close) {
        Invoke-Button $close "tile: close add palette" | Out-Null
        Start-Sleep -Milliseconds 250
        $palette = Find-Aid "tilePalette"
        if ($null -eq $palette) {
            Check $true "tile: palette closed"
        } else {
            Check ($palette.Current.IsOffscreen) "tile: palette closed"
        }
    }
}

$tiles = @()
foreach ($e in (Get-All)) {
    if ($e.Current.AutomationId -like "*TileButton") { $tiles += $e }
}
Check ($tiles.Count -ge 1) "tile: canvas exposes tile buttons ($($tiles.Count))"

if ($tiles.Count -ge 1) {
    $tiles[0].GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    Start-Sleep -Milliseconds 400
    $label = Find-Aid "tileLabelEdit"
    Check ($null -ne $label) "tile: inspector label edit exposed after selecting a tile"
    if ($null -ne $label) {
        $value = $label.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).Current.Value
        Check (-not [string]::IsNullOrWhiteSpace($value)) "tile: selected tile label is readable"
    }
    Check ($null -ne (Find-Name "在 PC 上试运行")) "tile: action test-run affordance"
}

Write-Output ("RESULT: {0} failure(s)" -f $script:Failures)
if ($script:Failures -gt 0) { exit 1 }
exit 0