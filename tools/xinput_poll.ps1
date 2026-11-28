# XInputGetState poll for gamepad E2E assertion
Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public struct XINPUT_STATE {
  public uint dwPacketNumber;
  public ushort wButtons;
  public byte bLeftTrigger;
  public byte bRightTrigger;
  public short sThumbLX;
  public short sThumbLY;
  public short sThumbRX;
  public short sThumbRY;
}
public class XInput {
  [DllImport("xinput1_4.dll")] public static extern int XInputGetState(uint dwUserIndex, ref XINPUT_STATE pState);
}
"@
$deadline = (Get-Date).AddSeconds(35)
$last = @{}
$found = $false
while ((Get-Date) -lt $deadline) {
  for ($u = 0; $u -lt 4; $u++) {
    $st = New-Object XINPUT_STATE
    $r = [XInput]::XInputGetState($u, [ref]$st)
    if ($r -eq 0) {
      if (-not $found) { Write-Host "DETECTED user$u"; $found = $true }
      $cur = "$($st.wButtons),$($st.bLeftTrigger),$($st.bRightTrigger)"
      if ($last["u$u"] -cne $cur) {
        Write-Host "$(Get-Date -Format HH:mm:ss.fff) user$u wButtons=0x$('{0:X4}' -f $st.wButtons) LT=$($st.bLeftTrigger) RT=$($st.bRightTrigger)"
        $last["u$u"] = $cur
      }
    }
  }
  Start-Sleep -Milliseconds 15
}
Write-Host "POLL-DONE"
