FennecTools 0.51.0 (Qt 6.8.3, protocol v4.0 dual clipboard tables)
================================================================

Portable Windows x64 package. Extract to any folder and run FennecTools.exe.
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
Settings, hotkeys, LAN tokens, message history (messages.db), chat thumbnails, tile
boards (tiles.json + tile-icons/), clipboard tables and images, screen-time history
(screen_time.db), negative-one-screen widget packages/data, and route-recovery state
live in:
  %LOCALAPPDATA%\FennecTools\Agent
Uninstalling/deleting the program folder does not remove this configuration.

0.51 highlights
---------------
- Clipboard v3: independent PC and Android tables, text + images, persistent history,
  pinned entries, phone tap = paste at the PC cursor.
- Negative-one-screen custom widget packages: declarative JSON/JS (QuickJS-ng) or
  native fennec_widget_api DLLs, with a package manager for trust/permissions.
- Tile boards now use neutral geometric fallback icons instead of first-letter badges.
- Optional favicon service for URL/search/bookmark shortcuts.

Protocol v4.0 is required: peers on v3 or earlier are rejected with BYE(3), so upgrade
both the PC agent and the Android app together. The Android application ID changed to
com.fennectools.app: uninstall the old app, install the new one and re-pair. Existing
PC settings/history are copied once from %LOCALAPPDATA%\SimpleTouch\Agent.

First run
---------
1. Pair the Android tablet in Windows Bluetooth settings.
2. Start FennecTools.exe.
3. Select the device and press "启动连接".
4. Optional: set the LAN pairing code in the settings page and connect the Android app
   over the local network.
5. Open the "磁贴" page to build Win10-style tile boards; "保存并下发" pushes them to a
   connected phone immediately.
6. Open the "时间" page for PC screen time (PC-only): today/week usage, per-app daily
   limits with notifications, and quiet-hours reminders; an input card counts physical
   keys/clicks/wheel/mouse movement. Keyboard and mouse heatmaps show per-key totals and
   a coarse 128x72 virtual-desktop grid (no key content/sequences, raw coordinates or
   paths; injected phone/automation input excluded). Optional per-app continuous-use
   reminders (off by default) notify once when an app has been in the foreground for
   a configured 1-480 minutes; switching apps or going idle restarts the timer. Data
   stays local and reminders only notify; they never close/minimize apps.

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
miniz and QuickJS-ng are MIT; notices are included in THIRD-PARTY-NOTICES.md and
LICENSES/. Windows Media Foundation provides the AAC codec; no third-party codec is
bundled.

Troubleshooting
---------------
- "no AAC encoder/decoder": Windows N editions may need the Media Feature Pack.
- Mic/audio driver mode requires a virtual cable; run as the same Windows user.
- Logs are shown in the 日志 page; use "复制诊断信息" before reporting a problem.
- Reconnect uses a 1/2/4/8/15/30 s backoff.