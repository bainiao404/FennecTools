param(
    [string]$OutFile = "D:\Project\SimpleTouch\pc\out\text_probe.txt",
    [int]$Seconds = 90
)

Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing

$form = New-Object System.Windows.Forms.Form
$form.Text = "ST Text Probe"
$form.Width = 720
$form.Height = 220
$form.StartPosition = "CenterScreen"
$form.TopMost = $true

$box = New-Object System.Windows.Forms.TextBox
$box.Multiline = $true
$box.Dock = "Fill"
$box.Font = New-Object System.Drawing.Font("Consolas", 14)
$form.Controls.Add($box)

$box.Add_TextChanged({
    try {
        [System.IO.File]::WriteAllText($OutFile, $box.Text, [System.Text.Encoding]::UTF8)
    } catch {}
})

$form.Add_Shown({
    $form.Activate()
    $box.Focus()
    Set-Content -Path $OutFile -Value "" -Encoding UTF8
})

$timer = New-Object System.Windows.Forms.Timer
$timer.Interval = $Seconds * 1000
$timer.Add_Tick({ $form.Close() })
$timer.Start()

[void]$form.ShowDialog()