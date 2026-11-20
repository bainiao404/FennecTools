# GetAsyncKeyState poll for held-key E2E assertion (VK passed as arg, default 0x57=W)
param([int]$Vk = 0x57, [int]$Seconds = 20)
Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public class Kbd {
  [DllImport("user32.dll")] public static extern short GetAsyncKeyState(int vKey);
}
"@
$deadline = (Get-Date).AddSeconds($Seconds)
$down = $false
while ((Get-Date) -lt $deadline) {
  $pressed = ([Kbd]::GetAsyncKeyState($Vk) -band 0x8000) -ne 0
  if ($pressed -ne $down) {
    Write-Host "$(Get-Date -Format HH:mm:ss.fff) VK=0x$('{0:X2}' -f $Vk) $(if ($pressed) { 'DOWN' } else { 'UP' })"
    $down = $pressed
  }
  Start-Sleep -Milliseconds 15
}
Write-Host "KEY-POLL-DONE"
