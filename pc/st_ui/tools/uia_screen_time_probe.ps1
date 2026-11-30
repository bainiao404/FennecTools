param(
    [string]$WindowName = "SimpleTouch Agent",
    [string]$ConfigPath = "out/e2e-screen/settings.json"
)

# Screen-time UIA probe (0.44.0). ASCII-only so Windows PowerShell 5.1 can load it
# without a BOM; the page is selected by nav index (time is the 7th row).
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes

$script:Failures = 0
function Check([bool]$condition, [string]$label) {
    if ($condition) { Write-Output "PASS  $label" }
    else { Write-Output "FAIL  $label"; $script:Failures++ }
}

if (-not [System.IO.Path]::IsPathRooted($ConfigPath)) {
    $ConfigPath = Join-Path (Get-Location).Path $ConfigPath
}
Write-Output "config: $ConfigPath"

$root = [System.Windows.Automation.AutomationElement]::RootElement
$cond = New-Object System.Windows.Automation.PropertyCondition(
    [System.Windows.Automation.AutomationElement]::NameProperty, $WindowName)
$win = $root.FindFirst([System.Windows.Automation.TreeScope]::Children, $cond)
Check ($null -ne $win) "window found: $WindowName"
if ($null -eq $win) { exit 1 }

function Get-All($rootElement) {
    return $rootElement.FindAll([System.Windows.Automation.TreeScope]::Descendants,
        [System.Windows.Automation.Condition]::TrueCondition)
}

function Find-Aid($rootElement, [string]$suffix) {
    foreach ($e in (Get-All $rootElement)) {
        $id = $e.Current.AutomationId
        if ($null -ne $id -and $id.EndsWith($suffix)) { return $e }
    }
    return $null
}

function Find-AidType($rootElement, [string]$suffix, $controlType) {
    foreach ($e in (Get-All $rootElement)) {
        $id = $e.Current.AutomationId
        if ($null -ne $id -and $id.EndsWith($suffix) -and
            $e.Current.ControlType -eq $controlType) { return $e }
    }
    return $null
}

function Toggle-State($element) {
    return $element.GetCurrentPattern(
        [System.Windows.Automation.TogglePattern]::Pattern).Current.ToggleState
}

function Select-NavIndex([int]$index) {
    $items = @()
    foreach ($e in (Get-All $win)) {
        if ($e.Current.ControlType -eq [System.Windows.Automation.ControlType]::ListItem -and
            $e.Current.AutomationId -like "*navList*") { $items += $e }
    }
    Check ($items.Count -ge ($index + 1)) "nav has at least $($index + 1) rows (got $($items.Count))"
    if ($items.Count -lt ($index + 1)) { return $false }
    $items[$index].GetCurrentPattern(
        [System.Windows.Automation.SelectionItemPattern]::Pattern).Select()
    Start-Sleep -Milliseconds 500
    return $true
}

if (-not (Select-NavIndex 6)) { exit 1 }

Check ($null -ne (Find-Aid $win "screenTimeValue")) "time: today duration exposed"
Check ($null -ne (Find-Aid $win "screenTimeChart")) "time: trend chart exposed"
Check ($null -ne (Find-Aid $win "screenTimeRanking")) "time: app ranking exposed"
Check ($null -ne (Find-Aid $win "screenTimeInputKey")) "time: input key count exposed"
Check ($null -ne (Find-Aid $win "screenTimeInputClick")) "time: input click count exposed"
Check ($null -ne (Find-Aid $win "screenTimeInputWheel")) "time: input wheel count exposed"
Check ($null -ne (Find-Aid $win "screenTimeInputMove")) "time: input move distance exposed"
Check ($null -ne (Find-Aid $win "screenTimeLimits")) "time: limits card exposed"
Check ($null -ne (Find-Aid $win "screenTimeSettingsButton")) "time: settings button exposed"
Check ($null -ne (Find-Aid $win "screenTimeAddLimitButton")) "time: add-limit button exposed"
Check ($null -ne (Find-Aid $win "screenTimeQuietCheck")) "time: quiet-hours switch exposed"
Check ($null -ne (Find-Aid $win "screenTimeQuietStart")) "time: quiet start edit exposed"
Check ($null -ne (Find-Aid $win "screenTimeQuietEnd")) "time: quiet end edit exposed"
Check ($null -ne (Find-Aid $win "screenTimeHeatRange")) "time: heat range control exposed"
Check ($null -ne (Find-Aid $win "screenTimeKeyboardHeat")) "time: keyboard heatmap exposed"
Check ($null -ne (Find-Aid $win "screenTimePointerHeat")) "time: pointer heatmap exposed"
Check ($null -ne (Find-Aid $win "screenTimePointerLayer")) "time: pointer layer control exposed"
Check ($null -ne (Find-Aid $win "screenTimeKeyboardHeatStats")) "time: keyboard heat stats exposed"
Check ($null -ne (Find-Aid $win "screenTimePointerHeatStats")) "time: pointer heat stats exposed"
Check ($null -ne (Find-Aid $win "screenTimeBreakReminders")) "time: break reminder card exposed"
Check ($null -ne (Find-Aid $win "screenTimeAddBreakReminder")) "time: add break reminder button exposed"

# Heatmap range and pointer layer are segmented buttons; order is stable.
function Get-SegmentButtons($rootElement) {
    $buttons = @()
    foreach ($e in (Get-All $rootElement)) {
        if ($e.Current.ControlType -eq [System.Windows.Automation.ControlType]::CheckBox) {
            $buttons += $e
        }
    }
    return $buttons
}
$range = Find-Aid $win "screenTimeHeatRange"
if ($null -ne $range) {
    $range_buttons = @(Get-SegmentButtons $range)
    Check ($range_buttons.Count -eq 3) "heat: 3 range options exposed"
    if ($range_buttons.Count -eq 3) {
        try {
            Check ((Toggle-State $range_buttons[0]) -eq [System.Windows.Automation.ToggleState]::On) "heat: today selected initially"
            $range_buttons[1].GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
            Start-Sleep -Milliseconds 400
            Check ((Toggle-State $range_buttons[1]) -eq [System.Windows.Automation.ToggleState]::On) "heat: 7-day range selectable"
            Check ((Toggle-State $range_buttons[0]) -eq [System.Windows.Automation.ToggleState]::Off) "heat: range is exclusive"
            $range_buttons[0].GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
            Start-Sleep -Milliseconds 300
        } catch {
            Check $false "heat: 7-day range selectable"
        }
    }
}
$layer = Find-Aid $win "screenTimePointerLayer"
if ($null -ne $layer) {
    $layer_buttons = @(Get-SegmentButtons $layer)
    Check ($layer_buttons.Count -eq 3) "heat: 3 pointer layers exposed"
    if ($layer_buttons.Count -eq 3) {
        try {
            Check ((Toggle-State $layer_buttons[2]) -eq [System.Windows.Automation.ToggleState]::On) "heat: combined layer selected initially"
            $layer_buttons[1].GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
            Start-Sleep -Milliseconds 300
            Check ((Toggle-State $layer_buttons[1]) -eq [System.Windows.Automation.ToggleState]::On) "heat: click layer selectable"
            $layer_buttons[2].GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
            Start-Sleep -Milliseconds 250
        } catch {
            Check $false "heat: click layer selectable"
        }
    }
}

$original = $null
if (Test-Path $ConfigPath) {
    try { $original = Get-Content $ConfigPath -Raw -Encoding UTF8 | ConvertFrom-Json } catch { }
}
$original_goal = 0
if ($null -ne $original -and $null -ne $original.screenTimeDailyGoalMinutes) {
    $original_goal = [int]$original.screenTimeDailyGoalMinutes
}
$original_quiet = $false
if ($null -ne $original -and $null -ne $original.screenTimeQuietEnabled) {
    $original_quiet = [bool]$original.screenTimeQuietEnabled
}
$original_heatmap = $true
if ($null -ne $original -and $null -ne $original.screenTimeInputHeatmapEnabled) {
    $original_heatmap = [bool]$original.screenTimeInputHeatmapEnabled
}
$original_break_minutes = 60
if ($null -ne $original -and $null -ne $original.screenTimeBreakReminders) {
    foreach ($rule in $original.screenTimeBreakReminders) {
        if ($rule.app -like "*notepad.exe") {
            $original_break_minutes = [int]$rule.minutes
        }
    }
}

# Continuous-use reminder dialog: verify prefill/edit/persist and restore.
$add_break = Find-Aid $win "screenTimeAddBreakReminder"
if ($null -ne $add_break) {
    $add_break.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    Start-Sleep -Milliseconds 600
    $dialog = Find-AidType $win "screenTimeBreakDialog" ([System.Windows.Automation.ControlType]::Window)
    Check ($null -ne $dialog) "break: dialog opened"
    if ($null -ne $dialog) {
        $break_list = Find-Aid $dialog "screenTimeBreakList"
        $break_minutes = Find-Aid $dialog "screenTimeBreakMinutes"
        Check ($null -ne $break_list) "break: app list exposed"
        Check ($null -ne $break_minutes) "break: threshold spin exposed"
        Check ($null -ne (Find-Aid $dialog "screenTimeBreakBrowse")) "break: browse button exposed"
        Check ($null -ne (Find-Aid $dialog "screenTimeBreakDelete")) "break: delete button exposed"
        Check ($null -ne (Find-Aid $dialog "screenTimeBreakSave")) "break: save button exposed"
                $test_break = $original_break_minutes + 1
        if ($test_break -gt 480) { $test_break = $original_break_minutes - 1 }
        if ($null -ne $break_minutes -and (Test-Path $ConfigPath)) {
            try {
                $break_range = $break_minutes.GetCurrentPattern(
                    [System.Windows.Automation.RangeValuePattern]::Pattern)
                Check ([math]::Abs($break_range.Current.Value - $original_break_minutes) -lt 1) "break: threshold prefilled"
                $break_range.SetValue($test_break)
                Start-Sleep -Milliseconds 200
                $break_save = Find-Aid $dialog "screenTimeBreakSave"
                if ($null -ne $break_save) {
                    $break_save.GetCurrentPattern(
                        [System.Windows.Automation.InvokePattern]::Pattern).Invoke()
                }
                Start-Sleep -Milliseconds 600
                $saved = Get-Content $ConfigPath -Raw -Encoding UTF8 | ConvertFrom-Json
                $found = $false
                foreach ($rule in $saved.screenTimeBreakReminders) {
                    if ($rule.app -like "*notepad.exe" -and [int]$rule.minutes -eq $test_break) {
                        $found = $true
                    }
                }
                Check $found "break: threshold persisted"
            } catch {
                Check $false "break: threshold persisted"
            }
            $open_dialog = Find-AidType $win "screenTimeBreakDialog" ([System.Windows.Automation.ControlType]::Window)
            if ($null -ne $open_dialog) {
                try {
                    $open_dialog.GetCurrentPattern(
                        [System.Windows.Automation.WindowPattern]::Pattern).Close()
                } catch { }
                Start-Sleep -Milliseconds 300
            }
            # Restore the seeded threshold.
            $add_break = Find-Aid $win "screenTimeAddBreakReminder"
            if ($null -ne $add_break) {
                $add_break.GetCurrentPattern(
                    [System.Windows.Automation.InvokePattern]::Pattern).Invoke()
                Start-Sleep -Milliseconds 600
                $restore_dialog = Find-AidType $win "screenTimeBreakDialog" ([System.Windows.Automation.ControlType]::Window)
                if ($null -ne $restore_dialog) {
                    $restore_minutes = Find-Aid $restore_dialog "screenTimeBreakMinutes"
                    if ($null -ne $restore_minutes) {
                        try {
                            $restore_range = $restore_minutes.GetCurrentPattern(
                                [System.Windows.Automation.RangeValuePattern]::Pattern)
                            $restore_range.SetValue($original_break_minutes)
                            Start-Sleep -Milliseconds 200
                            $restore_save = Find-Aid $restore_dialog "screenTimeBreakSave"
                            if ($null -ne $restore_save) {
                                $restore_save.GetCurrentPattern(
                                    [System.Windows.Automation.InvokePattern]::Pattern).Invoke()
                            }
                            Start-Sleep -Milliseconds 500
                            $saved = Get-Content $ConfigPath -Raw -Encoding UTF8 | ConvertFrom-Json
                            $restored = $false
                            foreach ($rule in $saved.screenTimeBreakReminders) {
                                if ($rule.app -like "*notepad.exe" -and [int]$rule.minutes -eq $original_break_minutes) {
                                    $restored = $true
                                }
                            }
                            Check $restored "break: threshold restored"
                        } catch {
                            Check $false "break: threshold restored"
                        }
                    }
                    $still_open = Find-AidType $win "screenTimeBreakDialog" ([System.Windows.Automation.ControlType]::Window)
                    if ($null -ne $still_open) {
                        try {
                            $still_open.GetCurrentPattern(
                                [System.Windows.Automation.WindowPattern]::Pattern).Close()
                        } catch { }
                    }
                }
            }
        }
    }
}

$settings = Find-Aid $win "screenTimeSettingsButton"
if ($null -ne $settings) {
    $settings.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    Start-Sleep -Milliseconds 700
    $dialog = Find-AidType $win "screenTimeSettingsDialog" ([System.Windows.Automation.ControlType]::Window)
    Check ($null -ne $dialog) "settings dialog opened"
    if ($null -ne $dialog) {
        Check ($null -ne (Find-Aid $dialog "screenTimeEnabled")) "settings: enabled switch"
        Check ($null -ne (Find-Aid $dialog "screenTimeInputStats")) "settings: input stats switch"
        Check ($null -ne (Find-Aid $dialog "screenTimeInputHeatmap")) "settings: heatmap switch"
        Check ($null -ne (Find-Aid $dialog "screenTimeIdle")) "settings: idle combo"
        Check ($null -ne (Find-Aid $dialog "screenTimeGoalMinutes")) "settings: goal spin"
        Check ($null -ne (Find-Aid $dialog "screenTimeRetention")) "settings: retention combo"
        Check ($null -ne (Find-Aid $dialog "dangerGhost")) "settings: clear-records button"

        $goal = Find-Aid $dialog "screenTimeGoalMinutes"
        if ($null -ne $goal) {
            try {
                $goal.SetFocus()
                $range = $goal.GetCurrentPattern(
                    [System.Windows.Automation.RangeValuePattern]::Pattern)
                $range.SetValue(120)
                Start-Sleep -Milliseconds 200
                $idleFocus = Find-Aid $dialog "screenTimeIdle"
                if ($null -ne $idleFocus) { $idleFocus.SetFocus() }
                Start-Sleep -Milliseconds 300
                Check ([math]::Abs($range.Current.Value - 120) -lt 1) "settings: goal value writable"
            } catch {
                Check $false "settings: goal value writable"
            }
        }

        $close = Find-Aid $dialog "screenTimeSettingsDialog.accent"
        if ($null -ne $close) {
            $close.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
            Start-Sleep -Milliseconds 500
        }
        Check ($null -eq (Find-AidType $win "screenTimeSettingsDialog" ([System.Windows.Automation.ControlType]::Window))) "settings dialog closed"
        if (Test-Path $ConfigPath) {
            try {
                $saved = Get-Content $ConfigPath -Raw -Encoding UTF8 | ConvertFrom-Json
                Check ([int]$saved.screenTimeDailyGoalMinutes -eq 120) "settings: goal persisted"
            } catch {
                Check $false "settings: goal persisted"
            }
        }
    }
}

# Restore the original goal so the probe is non-destructive.
$settings = Find-Aid $win "screenTimeSettingsButton"
if ($null -ne $settings) {
    $settings.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    Start-Sleep -Milliseconds 600
    $dialog = Find-AidType $win "screenTimeSettingsDialog" ([System.Windows.Automation.ControlType]::Window)
    if ($null -ne $dialog) {
        $goal = Find-Aid $dialog "screenTimeGoalMinutes"
        if ($null -ne $goal) {
            try {
                $goal.SetFocus()
                $goal.GetCurrentPattern(
                    [System.Windows.Automation.RangeValuePattern]::Pattern).SetValue(
                        $original_goal)
                $idleFocus = Find-Aid $dialog "screenTimeIdle"
                if ($null -ne $idleFocus) { $idleFocus.SetFocus() }
                Start-Sleep -Milliseconds 300
            } catch { }
        }
        $close = Find-Aid $dialog "screenTimeSettingsDialog.accent"
        if ($null -ne $close) {
            $close.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
            Start-Sleep -Milliseconds 400
        }
    }
}

$add = Find-Aid $win "screenTimeAddLimitButton"
if ($null -ne $add) {
    $add.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    Start-Sleep -Milliseconds 700
    $dialog = Find-AidType $win "screenTimeLimitDialog" ([System.Windows.Automation.ControlType]::Window)
    Check ($null -ne $dialog) "limit dialog opened"
    if ($null -ne $dialog) {
        Check ($null -ne (Find-Aid $dialog "screenTimeLimitList")) "limit: app list exposed"
        Check ($null -ne (Find-Aid $dialog "screenTimeLimitMinutes")) "limit: minutes spin exposed"
        Check ($null -ne (Find-Aid $dialog "screenTimeLimitEnabled")) "limit: enabled switch exposed"
        Check ($null -ne (Find-Aid $dialog "screenTimeLimitBrowse")) "limit: browse button exposed"
        try {
            $dialog.GetCurrentPattern(
                [System.Windows.Automation.WindowPattern]::Pattern).Close()
        } catch {
            $cancel = Find-Aid $dialog "QDialogButtonBox"
            if ($null -ne $cancel) {
                $cancel.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
            }
        }
        Start-Sleep -Milliseconds 500
        Check ($null -eq (Find-AidType $win "screenTimeLimitDialog" ([System.Windows.Automation.ControlType]::Window))) "limit dialog closed"
    }
}

# Quiet switch toggles settings immediately; restore the original value afterwards.
$quiet = Find-Aid $win "screenTimeQuietCheck"
if ($null -ne $quiet) {
    try {
        $toggle = $quiet.GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern)
        $toggle.Toggle()
        Start-Sleep -Milliseconds 500
        if (Test-Path $ConfigPath) {
            $saved = Get-Content $ConfigPath -Raw -Encoding UTF8 | ConvertFrom-Json
            Check ([bool]$saved.screenTimeQuietEnabled -ne $original_quiet) "quiet: switch persisted"
        }
        $state = $toggle.Current.ToggleState
        $wanted = if ($original_quiet) { [System.Windows.Automation.ToggleState]::On }
                  else { [System.Windows.Automation.ToggleState]::Off }
        if ($state -ne $wanted) {
            $toggle.Toggle()
        }
        Start-Sleep -Milliseconds 300
    } catch {
        Check $false "quiet: switch persisted"
    }
}

# Heatmap detail switch toggles settings immediately; restore the original value.
$settings = Find-Aid $win "screenTimeSettingsButton"
if ($null -ne $settings) {
    $settings.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    Start-Sleep -Milliseconds 600
    $dialog = Find-AidType $win "screenTimeSettingsDialog" ([System.Windows.Automation.ControlType]::Window)
    if ($null -ne $dialog) {
        $heat = Find-Aid $dialog "screenTimeInputHeatmap"
        if ($null -ne $heat -and (Test-Path $ConfigPath)) {
            try {
                $heat_toggle = $heat.GetCurrentPattern(
                    [System.Windows.Automation.TogglePattern]::Pattern)
                $heat_toggle.Toggle()
                Start-Sleep -Milliseconds 500
                $saved = Get-Content $ConfigPath -Raw -Encoding UTF8 | ConvertFrom-Json
                Check ([bool]$saved.screenTimeInputHeatmapEnabled -ne $original_heatmap) "heat: setting persisted"
                $heat_toggle.Toggle()
                Start-Sleep -Milliseconds 400
                $saved = Get-Content $ConfigPath -Raw -Encoding UTF8 | ConvertFrom-Json
                Check ([bool]$saved.screenTimeInputHeatmapEnabled -eq $original_heatmap) "heat: setting restored"
            } catch {
                Check $false "heat: setting persisted"
            }
        }
        $close = Find-Aid $dialog "screenTimeSettingsDialog.accent"
        if ($null -ne $close) {
            $close.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
            Start-Sleep -Milliseconds 400
        }
    }
}

Write-Output ("RESULT: {0} failure(s)" -f $script:Failures)
if ($script:Failures -gt 0) { exit 1 }
exit 0