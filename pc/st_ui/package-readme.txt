SimpleTouch Agent 0.39.0 (Qt 6.8.3, protocol v1.12)
====================================================

Portable Windows x64 package. Extract to any folder and run SimpleTouchAgent.exe.
No installer and no administrator rights are required.

Requirements
------------
- Windows 10 19044+ or Windows 11, x64.
- For Bluetooth: the tablet must be paired in Windows first.
- For LAN: same private network, Windows Firewall may need the TCP 47821/UDP 47820
  rules; the agent listens on 47821 and discovers over 47820.
- For driver audio/microphone: VB-CABLE (or compatible virtual audio cable) installed.
- For the virtual Xbox pad: ViGEmBus driver installed separately.

Data
----
Settings, hotkeys, LAN tokens and route-recovery state live in:
  %LOCALAPPDATA%\SimpleTouch\Agent
Uninstalling/deleting the program folder does not remove this configuration.

First run
---------
1. Pair the Android tablet in Windows Bluetooth settings.
2. Start SimpleTouchAgent.exe.
3. Select the device and press "启动连接".
4. Optional: set the LAN pairing code in the settings page and connect the Android app
   over the local network.

Unsigned build / SmartScreen
----------------------------
This build is not Authenticode-signed (no code-signing certificate is available in the
build environment). Windows SmartScreen may show an "unknown publisher" warning.
The binaries are built locally from the source tree; verify the published SHA-256
checksum before running.

Licenses
--------
Qt 6.8.3 is dynamically linked under LGPL-3.0; see LICENSES/LGPL-3.0.txt.
ViGEmClient is MIT; see LICENSES/ViGEmClient.txt and THIRD-PARTY-NOTICES.md.
Windows Media Foundation provides the AAC codec; no third-party codec is bundled.

Troubleshooting
---------------
- "no AAC encoder/decoder": Windows N editions may need the Media Feature Pack.
- Mic/audio driver mode requires a virtual cable; run as the same Windows user.
- Logs are shown in the 日志 page; use "复制诊断信息" before reporting a problem.
- Reconnect uses the .NET-compatible backoff (1/2/4/8/15/30 s).