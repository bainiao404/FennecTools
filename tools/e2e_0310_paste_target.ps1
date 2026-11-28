Add-Type -AssemblyName System.Windows.Forms
$out = 'D:\Project\SimpleTouch\tools\e2e_0310_target.txt'
[IO.File]::WriteAllText($out, '')
$form = New-Object System.Windows.Forms.Form
$form.Text = 'SimpleTouch E2E Paste Target'
$form.Width = 900
$form.Height = 420
$box = New-Object System.Windows.Forms.TextBox
$box.Multiline = $true
$box.Dock = 'Fill'
$form.Controls.Add($box)

$timer = New-Object System.Windows.Forms.Timer
$timer.Interval = 300
$timer.Add_Tick({
    try { [IO.File]::WriteAllText($out, $box.Text) } catch { }
})
$timer.Start()

$form.Add_Shown({
    $form.Activate()
    $box.Focus()
})
[System.Windows.Forms.Application]::Run($form)