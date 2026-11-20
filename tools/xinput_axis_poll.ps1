# XInputGetState poll for gamepad AXIS E2E assertion (prints sThumb changes)
param([int]$Seconds = 35)
Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public struct XINPUT_STATE2 {
  public uint dwPacketNumber;
  public ushort wButtons;
  public byte bLeftTrigger;
  public byte bRightTrigger;
  public short sThumbLX;
  public short sThumbLY;
  public short sThumbRX;
  public short sThumbRY;
}
public class XInput2 {
  [DllImport("xinput1_4.dll")] public static extern int XInputGetState(uint dwUserIndex, ref XINPUT_STATE2 pState);
}
"@
$deadline = (Get-Date).AddSeconds($Seconds)
$last = @{}
$found = $false
while ((Get-Date) -lt $deadline) {
  for ($u = 0; $u -lt 4; $u++) {
    $st = New-Object XINPUT_STATE2
    $r = [XInput2]::XInputGetState($u, [ref]$st)
    if ($r -eq 0) {
      if (-not $found) { Write-Host "DETECTED user$u"; $found = $true }
      $cur = "$($st.sThumbLX),$($st.sThumbLY)"
      if ($last["u$u"] -cne $cur) {
        Write-Host "$(Get-Date -Format HH:mm:ss.fff) user$u sThumbLX=$($st.sThumbLX) sThumbLY=$($st.sThumbLY)"
        $last["u$u"] = $cur
      }
    }
  }
  Start-Sleep -Milliseconds 15
}
Write-Host "AXIS-POLL-DONE"
