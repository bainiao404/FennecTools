param(
    [string]$WindowName = "SimpleTouch Agent"
)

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

function Find-Aid([string]$suffix) {
    $all = $win.FindAll([System.Windows.Automation.TreeScope]::Descendants,
        [System.Windows.Automation.Condition]::TrueCondition)
    foreach ($e in $all) {
        $aid = $e.Current.AutomationId
        if ($aid -eq $suffix -or $aid.EndsWith(".$suffix")) { return $e }
    }
    return $null
}

function Select-Page([string]$name) {
    $all = $win.FindAll([System.Windows.Automation.TreeScope]::Descendants,
        [System.Windows.Automation.Condition]::TrueCondition)
    foreach ($e in $all) {
        if ($e.Current.ControlType -eq [System.Windows.Automation.ControlType]::ListItem -and
            $e.Current.Name -eq $name) {
            try {
                $e.GetCurrentPattern(
                    [System.Windows.Automation.SelectionItemPattern]::Pattern).Select()
                Start-Sleep -Milliseconds 350
                return
            } catch {
                Check $false "select page '$name': $($_.Exception.Message)"
                return
            }
        }
    }
    Check $false "nav item '$name' found"
}

Select-Page "连接"
Check ($null -ne (Find-Aid "statusLabel")) "connection: statusLabel"
Check ($null -ne (Find-Aid "startButton")) "connection: startButton"
Check ($null -ne (Find-Aid "stopButton")) "connection: stopButton"

Select-Page "设置"
Check ($null -ne (Find-Aid "settingsOpenConfigButton")) "settings: open config button"
Check ($null -ne (Find-Aid "sensitivitySlider")) "settings: sensitivity slider"
Check ($null -ne (Find-Aid "audioModeCombo")) "settings: audio mode combo"
Check ($null -ne (Find-Aid "audioBitrateCombo")) "settings: audio bitrate combo"
Check ($null -ne (Find-Aid "micAutoCheck")) "settings: mic auto takeover"
Check ($null -ne (Find-Aid "micRenderCombo")) "settings: mic render combo"
Check ($null -ne (Find-Aid "modeCombo")) "settings: LAN mode combo"

Select-Page "文件"
Check ($null -ne (Find-Aid "fileSendButton")) "files: send button"
Check ($null -ne (Find-Aid "fileCancelButton")) "files: cancel button"
Check ($null -ne (Find-Aid "fileProgressBar")) "files: progress bar"
Check ($null -ne (Find-Aid "sharedFolderAddButton")) "files: add shared folder"
Check ($null -ne (Find-Aid "sharedFolderTable")) "files: shared folder table"
Check ($null -ne (Find-Aid "folderExecCheck")) "files: executable checkbox"
Check ($null -ne (Find-Aid "fileSaveDirLabel")) "files: save directory label"
Check ($null -ne (Find-Aid "fileHistoryTable")) "files: history table"

Select-Page "剪贴板"
Check ($null -ne (Find-Aid "clipboardStatusLabel")) "clipboard: status label"
Check ($null -ne (Find-Aid "clipboardTextCheck")) "clipboard: text switch"
Check ($null -ne (Find-Aid "clipboardImageCheck")) "clipboard: image switch"
Check ($null -ne (Find-Aid "clipboardPushCheck")) "clipboard: push-on-connect switch"
Check ($null -ne (Find-Aid "clipboardMaxCombo")) "clipboard: max KB combo"
Check ($null -ne (Find-Aid "clipboardPushNowButton")) "clipboard: push-now button"
Check ($null -ne (Find-Aid "clipboardRecordsTable")) "clipboard: records table"

Select-Page "日志"
Check ($null -ne (Find-Aid "logClearButton")) "logs: clear button"
Check ($null -ne (Find-Aid "logOpenConfigButton")) "logs: open config button"
Check ($null -ne (Find-Aid "logCopyDiagButton")) "logs: copy diagnostics button"
Check ($null -ne (Find-Aid "logText")) "logs: text view"

Write-Output ("RESULT: {0} failure(s)" -f $script:Failures)
if ($script:Failures -gt 0) { exit 1 }
exit 0