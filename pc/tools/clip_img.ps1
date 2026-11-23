# 0.30.0 剪贴板图片 E2E：把指定图片文件放进 Windows 剪贴板（作为注册格式 PNG + CF_DIB）。
# 用法: clip_img.ps1 -Path D:\path\img.png [-Mode png|dib]
#   png = 只放注册格式 "PNG"（走应用直给 PNG 的路径，保真含 alpha）
#   dib = 只放 CF_DIB（走 DIB→PNG 转换路径）
param(
    [Parameter(Mandatory = $true)][string]$Path,
    [ValidateSet('png', 'dib')][string]$Mode = 'png'
)

Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing

if (-not (Test-Path $Path)) { Write-Output "FILE_NOT_FOUND: $Path"; exit 1 }

function Set-ClipboardPng([string]$file) {
    $bytes = [System.IO.File]::ReadAllBytes($file)
    $ms = New-Object System.IO.MemoryStream(,$bytes)
    $dataObj = New-Object System.Windows.Forms.DataObject
    $dataObj.SetData('PNG', $false, $ms)
    [System.Windows.Forms.Clipboard]::SetDataObject($dataObj, $true)
    Write-Output ("SET_PNG bytes=" + $bytes.Length)
}

function Set-ClipboardDib([string]$file) {
    $img = [System.Drawing.Image]::FromFile($file)
    try {
        # Image 对象直接放到剪贴板 → Windows 以 CF_DIB 提供（32bpp BI_RGB）
        [System.Windows.Forms.Clipboard]::SetImage($img)
        Write-Output ("SET_DIB size=" + $img.Width + "x" + $img.Height)
    } finally {
        $img.Dispose()
    }
}

# STA 需要：PowerShell 默认 MTA，剪贴板 API 在 MTA 下可能抛
try {
    if ($Mode -eq 'png') { Set-ClipboardPng $Path } else { Set-ClipboardDib $Path }
} catch {
    Write-Output ("FAILED: " + $_.Exception.Message)
    exit 2
}