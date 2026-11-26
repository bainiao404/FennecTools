# SimpleTouch Agent — C++/Qt6 (pc)

Phase-0 skeleton for the **B 兼容重设计** rewrite. The wire protocol is frozen at v1.12;
this tree currently contains the protocol layer, PC agent core and the Qt UI shell.

> The legacy .NET PC agent is preserved on the `net` branch. `main` now carries this
> Qt/C++ implementation under `pc/`.

## Status

- [x] D1 skeleton: CMake presets, `st_protocol` static library, `st_agent` CLI
- [x] D2 test wiring: doctest + QtCore JSON vector loader + CTest
- [x] D3–D4 protocol: constants, typed messages, codec, frame reader, text splitter
- [x] 78 shared vectors decode → re-encode byte-identically
- [x] D5 RFCOMM: paired-device discovery + direct `connectToService` + handshake + `--ping`
- [~] D6–D7 vertical slice: SendInput mouse/click/text verified; Chinese/visual text pending
- [x] D8 clipboard/taskbar probes: event monitor + text/image read/write; 13 windows/7 pins/20 icons
- [x] D9 audio: A0 loopback+encode 47.0fps / A1 IPolicyConfig set+restore / A2 decode+render+capture
- [x] G-C UI/UIA: 20/20 UIA checks, custom title bar, tray, single instance
- [x] G-D packaging: windeployqt 26MB trimmed, clean-PATH launch
- [x] D10 gate report: `docs/phase0-report.md` (all Phase-0 gates pass)
- [x] M1 architecture: CoreExecutor (single writer + timer heap), four-lane QoS
      `FrameWriter`, dedicated `InjectWorker` (55ms tap gap), core-thread `Session`,
      RFCOMM `IFrameSink` with partial-write continuation
- [x] M1 report: `docs/m1-report.md` (real tablet move/click/text, BYE, release-all)
- [x] M2 batch 1: HOTKEY/HOTKEY_KEYS with media scan-code routing, `hotkeys.json`
      under `%LOCALAPPDATA%\SimpleTouch\Agent` (`--config-dir`, legacy import),
      clipboard text sync both directions with echo suppression
- [x] M2 gamepad: ViGEm Xbox 360 virtual pad (`third_party/vigem/ViGEmClient.dll`,
      MIT), GAMEPAD_TAP/BTN/AXIS, dynamic caps bits 0x1C0, release-all on disconnect
- [x] M2 reconnect: `st_host/LinkRunner` with per-link stack, .NET backoff
      (1/2/4/8/15/30s), generation-guarded teardown, async RFCOMM discovery
- [x] M2 UI shell: `st_host/AppController` + settings.json + real connection page,
      tray state/menu, logs, `--autostart`, `--gate` UIA regression mode
- [x] M2 report: `docs/m2-report.md` (hotkeys, clipboard, gamepad, reconnect, UI E2E)
- [x] M3 LAN crypto/auth: CNG HMAC/PBKDF2(120k)/AES-256-GCM, `STL1`/`STL0` token and
      pairing preface, device book (max 8 LRU), auth/rate limiters
- [x] M3 server/transport: threaded `LanServer` on 47821, `TcpTransport` frame IO,
      UDP `STD1` discovery responder on 47820 with jitter and 5/s + 50/s limits
- [x] M3 LAN sessions: `LanSessionRunner` + 5s/15s heartbeat, LAN_INFO/LAN_INFO_REQ,
      BYE(5) preemption of Bluetooth, BT fallback, LAN-only mode
- [x] M3 settings/UI: `connectionMode`/`lanServerEnabled`/`lanDiscoveryEnabled`/
      `lanPort`/`lanPairCode`/`lanPcId`/`lanPairedDevices`, settings-page LAN card,
      connection-page LAN status/address/transport
- [x] M3 report: `docs/m3-report.md` (real Android pairing/token/BYE(5)/input E2E)
- [x] M4 clipboard images/paste: `IClipboardPort` image read/write/change, PC→phone
      `CLIPBOARD_IMAGE` chunks + ACK, phone→PC `CLIPBOARD_PASTE` text/image →
      clipboard → Ctrl+V → ACK, echo suppression/latest-wins
- [x] M4 files: `FileTransferManager` SHA-256 pre-hash/OFFER/ACCEPT/DATA/RESULT,
      `.stpart` receive/rename/cancel/unique names, completion-paced send
- [x] M4 taskbar: STA-thread snapshot/diff, pinned+UWP ids, Shell PNG icons,
      ACTIVATE/CLOSE/LAUNCH and `TASKBAR_*` session wiring
- [x] M4 folders: `sharedFolders` settings, FOLDER_SYNC/list/action/thumb/preview,
      path sandbox/reparse rejection, image thumbnails/JPEG previews/text preview
- [x] M4 report: `docs/m4-report.md` (Android image/paste/file/taskbar/folder E2E)
- [x] M5 audio mirror: reusable WASAPI loopback + MF AAC-LC engine, `AUDIO_*` session
      state machine, dynamic `caps.AUDIO`, wall-clock pacing and drop counters
- [x] M5 driver mode: IPolicyConfig default-output takeover, restore on stop/failure,
      `audio-route-state.json` crash recovery, settings-page audio card
- [x] M5 bulk suspension: file/clipboard image busy → `AUDIO_STOP(3)`, resume CFG/DATA;
      `AUDIO_REQ on=0` sends no STOP
- [x] M5 microphone: endpoint pairing, 32-frame queue, MF AAC-LC decode + WASAPI render
      to CABLE Input, MIC_STAT/STOP, optional default-capture takeover, bidirectional
      loopback rejection, dynamic `caps.MIC`
- [x] M5 report: `docs/m5-report.md` (47 fps mirror, driver route, mic RMS E2E)
- [x] M6 files page: send/cancel/progress, shared-root CRUD + executable gate, save-dir
      selector, in-memory transfer history
- [x] M6 clipboard page: text/image/push-on-connect toggles, image KB cap, current
      clipboard preview, force push, 50-entry push/paste records
- [x] M6 settings/logs: scrollable settings, open config folder, log clear, diagnostic
      summary copy; road-map copy updated
- [x] M6 UIA: `uia_m6_probe.ps1` across all six pages; passes at 100/125/150/200% scale
- [x] M6 report: `docs/m6-report.md` (file/clipboard E2E, UIA, DPI)
- [x] M7 fuzz: deterministic frame/codec/text-splitter fuzz (400k streams over 100
      repeats, 0 failures)
- [x] M7 soak: optional `ST_SOAK_SECONDS` endurance test; 120 s run stable (memory
      +3.9 MB, handles unchanged)
- [x] M7 reconnect: real Android app force-stop/restart **50/50 reconnects**
- [x] M7 security review: auth/rate/path/logs/diagnostics audit + documented gaps
- [x] M7 packaging: portable ZIP (12.6 MB), version resource + PerMonitorV2 manifest,
      licenses/notices, clean-PATH `--version`/smoke, SHA-256
- [x] M7 report: `docs/m7-report.md` (hardening complete; GA gate blocked on Qt BT
      handle growth, 8h/24h runs, signing, Win11 clean machine)

M1–M7 hardening complete. GA pending the blockers listed in `docs/m7-report.md`.

## Recent M7 results

- `st_tests`: **130 cases / 8739 assertions** pass; fuzz filter repeated 100× (400k
  random streams, 800k decode attempts, 80k UTF-8 split cases) with 0 failures.
- 120 s soak: 5,715 audio frames @47.6 fps, 1,200 mouse moves, 120 PINGs; private
  bytes 3.0→6.9 MB, handles 213→213.
- Reconnect: 50 app restarts reconnected 50/50; but native handles grew ~8 per
  reconnect (QtBluetooth/WinRT). Reuse of one `QBluetoothSocket` crashes on the second
  connect — reverted. This blocks the GA handle-growth gate.
- Portable package: `out/SimpleTouchAgent-0.39.0-win64.zip` (12.6 MB), SHA-256
  `D51157B6…D4F0`; clean-PATH `--version` and `--smoke 8` both PASS, including a real
  phone connection.
- Security: PBKDF2/HMAC/AES-GCM/constant-time/rate limiting/path sandbox verified;
  token plaintext, unsigned binary, missing firewall UI and missing DPAPI documented.

## Recent M6 results

- `st_tests`: **126 cases / 2412 assertions** pass, including clipboard toggles,
  forced push-now, and M6 settings round-trip.
- Files: 1 KB Bluetooth send completed end-to-end (`OFFER → ACCEPTED → 1024/1024 →
  Completed`); history row rendered `发送 · test_send.bin · 成功`. Shared root table
  showed the configured M4 root as available.
- Clipboard: UIA toggle persisted `clipboardTextEnabled=false/true`; push-now produced
  a `CLIPBOARD_SET`; record table showed a successful text push.
- `uia_m6_probe.ps1`: 30+ AutomationIds across six pages, 0 failures at
  `QT_SCALE_FACTOR=1/1.25/1.5/2`; existing gate UIA probe still 0 failures.

## Recent M5 results

- `st_tests`: **122 cases / 2305 assertions** pass, including AUDIO/MIC caps,
  REQ/CFG/DATA/STOP paths, clipboard-image + file-transfer suspension/resume, and
  endpoint-pairing vectors.
- Real Android over Bluetooth: mirror UI 47 fps / 64 ms buffer; PC `--probe mirror`
  46.5 fps. Driver mode switched default output to `CABLE Input` and restored Realtek
  on stop; hard-kill recovery worked from `audio-route-state.json`.
- Phone microphone: 46 fps, 95 ms PC render buffer; `--probe mic-level` measured RMS
  96.9 on `CABLE Output` while streaming and 0.0 after stopping the phone mic.
  Default-capture auto-takeover and crash recovery verified; both audio↔mic conflict
  directions rejected with STOP reason 2/4.
- Clipboard image transfer during mirror produced `AUDIO_STOP(3)` then resumed with a
  fresh `AUDIO_CFG` after the image ACK.

## Recent M4 results

- `st_tests`: **111 cases / 1875 assertions** pass, including image chunking/ACK,
  paste text/image/supersede, file SHA/rename/busy, taskbar sync/action/icon and
  folder path/sort/list/preview.
- Android over LAN: PC image → phone clipboard (`CLIPBOARD_IMAGE_ACK 0`); phone text
  paste → PC `Get-Clipboard = AfterPhone`; phone image paste → PC 64×64 clipboard
  image; phone file → `Downloads\SimpleTouch` with identical SHA-256.
- Taskbar `SYNC items=18`, real icon PNG frames, and phone LAUNCH opened a pinned
  Command Prompt. Folder root listed `sub/hello.txt/pic.png` from the inline widget.
- M4 fixed: file hash compare signed/unsigned mismatch, folder canonical prefix
  separator mismatch, taskbar QTimer cross-thread construction, taskbar caps gate
  (Android consumes sync without advertising bit9).

## Recent M3 results

- `st_tests`: **95 cases / 1474 assertions** pass, including LAN auth vectors,
  slow-client preamble regression, discovery flags, TCP frame echo, auth-only
  close, LAN session handshake and settings round-trip.
- Python loopback E2E against the real UI: pairing → AES-GCM token unwrap →
  settings.json token persisted → token reconnect → PONG; UDP discovery reply
  `flags=0x07` (LISTENING|PAIRING_ENABLED|CLIENT_KNOWN).
- Real Android 0.38.0 over WiFi: pairing succeeded, token auto-reconnect worked,
  touchpad `MOUSE_MOVE` and TEXT (`TEXT injected: 7 chars`) flowed over TCP.
- Bluetooth → LAN manual switch: phone logged `PC 切换通道（BYE reason=5，旧链路
  关闭）`; PC logged `LAN preempted Bluetooth; BT paused` and resumed listening.
- M3 found a real interop bug: the auth `read_exact` treated a 500 ms
  `waitForReadyRead` slice as fatal, so Android's PBKDF2 prep failed with code 5.
  Now it waits the full 5 s deadline (regression test with a 900 ms client delay).
  Also fixed a reentrant teardown crash when Android's auth-only pairing socket
  closed during `LanSessionRunner::start()`, and stopped leaking authenticated
  transports after each LAN session.

## Recent M2 results

- HOTKEY through the phone: 音量+ / 音量− moved PC volume 14% → 16% → 14%;
  `--probe hotkey` reproduced 14→16→14 through real SendInput scan-code routing.
- Clipboard PC→phone: `PC2PHONE_M2_OK` / `AfterPhone` appeared in the phone text
  page preview and its log (`PC 剪贴板同步 (14 字符)`).
- Clipboard phone→PC: text sheet "发送到 PC 剪贴板" produced
  `[session] CLIPBOARD_SET ← phone (14 chars)` and `Get-Clipboard = Phone2PC_M2_OK`.
- Gamepad `--probe gamepad`: XInputGetState observed A down/up, tap B, left stick
  `(20000,-15000)` and center, releaseAll cleared buttons/triggers/stick.
- Phone log after connect: `HELLO: SimpleTouch.PC ver=1 caps=0xdbff` — dynamic
  GAMEPAD/GAMEPAD_BTN/GAMEPAD_AXIS bits (0xDA3F + 0x1C0).
- Reconnect: killed the phone app mid-session; `LinkRunner` retried at 1s/2s,
  re-handshook on attempt 3, then touchpad moved the cursor `468,624 → 1011,624`;
  `link stats: attempts=3 reconnects=1 lastDelay=2000ms`.
- UI (`--autostart` + UIA): status reached `已连接: M2105K81AC`; Invoke 断开 →
  `已停止`; Invoke 启动连接 → reconnected; slider 100→150 persisted as
  `moveScale=1.5`; single-instance activation kept one process; `--gate` probe 20/20.
- M2 found `CoreExecutor::isCoreThread()` was always false (thread id never recorded
  after `start()`), fixed; text push must not be gated by the peer CLIPBOARD caps bit
  (Android HELLO caps 0xFC20 lacks it, matching .NET text semantics).

## Recent M1 results

- `st_tests`: **78 cases / 1162 assertions** pass; `--selftest`: 78 vectors, 0 failed.
- Real tablet via new kernel: touchpad moved the PC cursor `(932,500) → (1701,500)`;
  click down/up; text sheet produced 7 × `TEXT injected: 1 chars`; timer stop sent
  `BYE(Normal)` (phone: `PC 优雅断开 (reason=0)`) and writer stats showed 0 errors.
- `--ping` through the Control lane: min 31ms avg 56ms p50 61ms p95 80ms (n=5).
- `--probe input` on real SendInput: tap held 63ms, Shift released in 0ms,
  Chinese text `中文注入 ✓ 测试` round-tripped through a probe EDIT control.
- M1 found two real bugs: FrameWriter's double-lock on loop exit (abort) and
  `QBluetoothSocket::write()` emitting `bytesWritten` synchronously (re-entrant
  `pumpWrite` → stack overflow); both fixed and re-verified on device.
- Details and limitations: `docs/m1-report.md`.

## Build

```bat
cd pc
build.bat            :: release
build.bat debug      :: debug
build.bat release --test
package.bat          :: portable ZIP + SHA-256, clean-PATH smoke
```

Requires VS 2022 (vcvars64), CMake ≥3.25, Ninja, Qt 6.8.3 at `D:/Qt/6.8.3/msvc2022_64`.

## Run

```bat
set PATH=D:\Qt\6.8.3\msvc2022_64\bin;%PATH%
out\build\release\bin\st_agent.exe --version
out\build\release\bin\st_agent.exe --selftest
out\build\release\bin\st_agent.exe --ping "Xiaomi Pad 5 Pro" --count 10
out\build\release\bin\st_agent.exe --session --seconds 60 [--move-scale 1.0] [--reconnect 5] [--config-dir dir]
out\build\release\bin\st_agent.exe --probe clipboard --seconds 15 --out out\probe
out\build\release\bin\st_agent.exe --probe clipboard --set-text "hello" --seconds 3
out\build\release\bin\st_agent.exe --probe clipboard --set-png shot.png --seconds 3
out\build\release\bin\st_agent.exe --probe taskbar --out out\probe-taskbar
out\build\release\bin\st_agent.exe --probe audio --seconds 10 --out out\audio
out\build\release\bin\st_agent.exe --probe mirror --seconds 10 [--bitrate 128] [--driver] [--virtual "CABLE Input"]
out\build\release\bin\st_agent.exe --probe mic-level --seconds 5 [--capture "CABLE Output"]
out\build\release\bin\st_agent.exe --probe route [--set "CABLE Input"] [--restore] [--keep]
out\build\release\bin\st_agent.exe --probe decode --frames out\audio\a0.frames --asc 1190
out\build\release\bin\st_agent.exe --probe input [--tap-gap-ms 55] [--skip-text]
out\build\release\bin\st_agent.exe --probe hotkey [--config-dir <dir>]
out\build\release\bin\st_agent.exe --probe volume
out\build\release\bin\st_agent.exe --probe gamepad
out\build\release\bin\st_agent_ui.exe --smoke 60 [--config-dir dir]
out\build\release\bin\st_agent_ui.exe --autostart --smoke 30 [--config-dir dir] [--send-file path]
out\build\release\bin\st_agent_ui.exe --gate --smoke 60        :: Phase-0 UIA regression
out\build\release\bin\st_agent_ui.exe --grab out\ui\gate.png
powershell -File st_ui\tools\uia_agent_probe.ps1
powershell -File st_ui\tools\uia_gate_probe.ps1
powershell -File st_ui\tools\uia_m6_probe.ps1
out\build\release\bin\st_tests.exe
```

`--selftest` locates `docs/protocol/test-vectors.json` by walking up from the current
directory / executable directory.

## Layout

```
st_protocol/include/st/protocol/   constants.h messages.h codec.h frame_reader.h text_splitter.h
st_protocol/src/                   codec.cpp frame_reader.cpp text_splitter.cpp
st_transport/                      RFCOMM transport + FrameWriter (4-lane QoS, bounded queues)
st_domain/                         CoreExecutor, Session, InjectWorker, HotkeyMap,
                                   AgentSettings, config paths, input/clipboard/gamepad ports
st_platform/                       Windows SendInput, clipboard/DIB + threaded clipboard port,
                                   taskbar/Shell, audio A0/A1/A2 probes + mirror/mic engines,
                                   input probe window
st_ui/                             Qt Widgets Phase-0 gate shell + UIA probe scripts
st_tests/                          doctest: protocol vectors, DIB, core/writer/inject/session tests
st_host/                           AppController host services + LinkRunner (per-link stack/backoff)
st_cli/                            QCoreApplication CLI (--ping/--session/--probe/--selftest)
third_party/doctest/               vendored doctest v2.4.11 (MIT)
third_party/vigem/                 ViGEmClient.dll (MIT, extracted from NuGet costura)
tools/text_probe.ps1               focused-window probe for text injection (dev only)
docs/phase0-report.md              Phase-0 results and limitations
docs/m1-report.md                  M1 kernel architecture results
docs/m2-report.md                  M2 batch 1 (hotkeys/clipboard text) results
docs/m5-report.md                  M5 audio mirror/mic results
docs/m6-report.md                  M6 full UI/UIA results
docs/m7-report.md                  M7 hardening/GA readiness results
docs/release-notes-0.39.0.md       release notes and known limitations
```

Protocol layer is Qt-free; tests use QtCore only to parse the shared JSON vectors.