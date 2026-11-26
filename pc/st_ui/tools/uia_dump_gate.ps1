Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes

$root = [System.Windows.Automation.AutomationElement]::RootElement
$children = $root.FindAll([System.Windows.Automation.TreeScope]::Children,
    [System.Windows.Automation.Condition]::TrueCondition)
Write-Output "top-level windows:"
foreach ($w in $children) {
    $name = $w.Current.Name
    if ($name) { Write-Output ("  [{0}] {1}" -f $w.Current.ClassName, $name) }
}

$cond = New-Object System.Windows.Automation.PropertyCondition(
    [System.Windows.Automation.AutomationElement]::NameProperty,
    "SimpleTouch Agent — Phase-0 Gate")
$win = $root.FindFirst([System.Windows.Automation.TreeScope]::Children, $cond)
if ($null -eq $win) {
    Write-Output "GATE WINDOW NOT FOUND"
    exit 1
}
Write-Output "GATE WINDOW FOUND"
$all = $win.FindAll([System.Windows.Automation.TreeScope]::Descendants,
    [System.Windows.Automation.Condition]::TrueCondition)
Write-Output ("descendants: {0}" -f $all.Count)
foreach ($e in $all) {
    $name = $e.Current.Name
    $aid = $e.Current.AutomationId
    if (-not $name -and -not $aid) { continue }
    $patterns = @()
    foreach ($p in $e.GetSupportedPatterns()) { $patterns += $p.ProgrammaticName.Replace("PatternIdentifiers.Pattern", "") }
    Write-Output ("{0}`tName='{1}'`tAid='{2}'`tClass='{3}'`tPatterns={4}" -f `
        $e.Current.ControlType.ProgrammaticName, $name, $aid, $e.Current.ClassName,
        ($patterns -join ","))
}