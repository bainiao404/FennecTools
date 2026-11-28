Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
$out = 'D:\Project\SimpleTouch\tools\e2e_0310_image_target.txt'
[IO.File]::WriteAllText($out, 'start')
$form = New-Object System.Windows.Forms.Form
$form.Text = 'SimpleTouch E2E Image Target'
$form.Width = 900
$form.Height = 500
$box = New-Object System.Windows.Forms.RichTextBox
$box.Dock = 'Fill'
$form.Controls.Add($box)

$timer = New-Object System.Windows.Forms.Timer
$timer.Interval = 300
$timer.Add_Tick({
    try {
        $hasPict = $box.Rtf.Contains('\pict')
        $img = [System.Windows.Forms.Clipboard]::GetImage()
        $dim = if ($img) { "$($img.Width)x$($img.Height)" } else { 'none' }
        [IO.File]::WriteAllText($out, "hasPict=$hasPict clipboard=$dim rtfLen=$($box.Rtf.Length)")
    } catch { }
})
$timer.Start()

$form.Add_Shown({
    $form.Activate()
    $box.Focus()
})
[System.Windows.Forms.Application]::Run($form)