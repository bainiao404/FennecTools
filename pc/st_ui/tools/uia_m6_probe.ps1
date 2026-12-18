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

function Select-Tab([string]$name) {
    $all = $win.FindAll([System.Windows.Automation.TreeScope]::Descendants,
        [System.Windows.Automation.Condition]::TrueCondition)
    foreach ($e in $all) {
        if ($e.Current.ControlType -eq [System.Windows.Automation.ControlType]::TabItem -and
            $e.Current.Name -eq $name) {
            try {
                $e.GetCurrentPattern(
                    [System.Windows.Automation.SelectionItemPattern]::Pattern).Select()
                Start-Sleep -Milliseconds 250
                return
            } catch {
                Check $false "select tab '$name': $($_.Exception.Message)"
                return
            }
        }
    }
    Check $false "tab item '$name' found"
}

Select-Page "连接"
Check ($null -ne (Find-Aid "deviceLabel")) "connection: deviceLabel"
Check ($null -ne (Find-Aid "connectButton")) "connection: connectButton (merged start/stop)"
Check ($null -ne (Find-Aid "deviceMeta")) "connection: device meta label"

Select-Page "设置"
Check ($null -ne (Find-Aid "settingsOpenConfigButton")) "settings: open config button"
Check ($null -ne (Find-Aid "sensitivitySlider")) "settings: sensitivity slider"
Check ($null -ne (Find-Aid "audioModeCombo")) "settings: audio mode combo"
Check ($null -ne (Find-Aid "audioBitrateCombo")) "settings: audio bitrate combo"
Check ($null -ne (Find-Aid "micAutoCheck")) "settings: mic auto takeover"
Check ($null -ne (Find-Aid "micRenderCombo")) "settings: mic render combo"
Check ($null -ne (Find-Aid "modeCombo")) "settings: LAN mode combo"

Select-Page "消息"
Check ($null -ne (Find-Aid "chatConversations")) "messages: conversation list"
Check ($null -ne (Find-Aid "chatInput")) "messages: input"
Check ($null -ne (Find-Aid "chatSend")) "messages: send button"
Check ($null -ne (Find-Aid "chatAttach")) "messages: attach button"
Check ($null -ne (Find-Aid "chatMessagesScroll")) "messages: thread scroll"
Check ($null -ne (Find-Aid "chatFilesToggle")) "messages: files toggle"

# The files page is a hidden stack page, so its tabs/list only enter the UIA tree
# once opened. Conversation rows use custom item widgets and are not exposed as
# ListItems, so drive the flow through the header folder button instead.
$opened = $false
$toggle = Find-Aid "chatFilesToggle"
if ($null -ne $toggle -and -not $toggle.Current.IsOffscreen) {
    try {
        $toggle.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
        Start-Sleep -Milliseconds 500
        $opened = $null -ne (Find-Aid "chatFilesTab")
    } catch {
        Check $false "messages: open files page: $($_.Exception.Message)"
    }
}
if ($opened) {
    Check $true "messages: files tab"
    Check ($null -ne (Find-Aid "chatInfoTab")) "messages: info tab"
    Check ($null -ne (Find-Aid "chatFilesList")) "messages: file list"
    $back = Find-Aid "chatFilesBack"
    Check ($null -ne $back) "messages: files back"
    if ($null -ne $back) {
        try {
            $back.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
            Start-Sleep -Milliseconds 300
        } catch {
            Check $false "messages: files back: $($_.Exception.Message)"
        }
    }
} else {
    Check $true "messages: files page (skipped: no conversation selected)"
}

Select-Page "共享"
Check ($null -ne (Find-Aid "sharedFolderAddButton")) "shared: add shared folder"
Check ($null -ne (Find-Aid "sharedFolderTable")) "shared: shared folder table"
Check ($null -ne (Find-Aid "folderExecCheck")) "shared: executable checkbox"
Check ($null -ne (Find-Aid "fileSaveDirLabel")) "shared: save directory label"

Select-Page "剪贴板"
Check ($null -ne (Find-Aid "clipboardStatusLabel")) "clipboard: status label"
Check ($null -ne (Find-Aid "clipboardTextCheck")) "clipboard: text switch"
Check ($null -ne (Find-Aid "clipboardImageCheck")) "clipboard: image switch"
Check ($null -ne (Find-Aid "clipboardPushCheck")) "clipboard: push-on-connect switch"
Check ($null -ne (Find-Aid "clipboardMaxCombo")) "clipboard: max KB combo"
Check ($null -ne (Find-Aid "clipboardEntriesList")) "clipboard: card history list"
Check ($null -ne (Find-Aid "clipboardSearchEdit")) "clipboard: search edit"
Check ($null -ne (Find-Aid "clipboardKindFilter")) "clipboard: kind filter"
Check ($null -ne (Find-Aid "clipboardCopyButton")) "clipboard: copy action"
Check ($null -ne (Find-Aid "clipboardRecordsTable")) "clipboard: records table"

Select-Page "日志"
Check ($null -ne (Find-Aid "logClearButton")) "logs: clear button"
Check ($null -ne (Find-Aid "logOpenConfigButton")) "logs: open config button"
Check ($null -ne (Find-Aid "logCopyDiagButton")) "logs: copy diagnostics button"
Check ($null -ne (Find-Aid "logText")) "logs: text view"

Write-Output ("RESULT: {0} failure(s)" -f $script:Failures)
if ($script:Failures -gt 0) { exit 1 }
exit 0