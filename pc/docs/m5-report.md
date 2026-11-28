# M5 — Audio mirror + microphone (protocol AUDIO_* / MIC_*)

Date: 2026-11-27. Scope: PC→phone audio mirror, driver-mode default-output takeover,
bulk-transfer suspension, and phone→PC microphone delivery. Cross-end verified with
Android 0.38.0 over Bluetooth. Written while `pc/` was untracked; it has since been merged to
`main` (`fdf3a73`).

## Delivered

### Reusable audio engines

- `st_platform/audio_capture` — WASAPI loopback capture + Media Foundation AAC-LC:
  - default render (`GetDefaultAudioEndpoint`) or explicit render endpoint (`GetDevice`);
  - PCM16 conversion for float32/pcm16/pcm32/pcm24 mix formats;
  - 1024-sample AAC frames, negotiable 96–256 kbps, ASC built locally;
  - PCM ring with congestion drop-oldest keeping two frames, zero-padded underruns;
  - `audio_encoder_available()` for dynamic HELLO caps.
- `st_platform/audio_mic` — MF AAC-LC decoder + WASAPI render:
  - 12-byte HEAACWAVEINFO + ASC input type, PCM16 output fallback selection;
  - one fresh `IMFSample`/`IMemoryBuffer` per `ProcessOutput` (decoder reuse bug #70);
  - shared-mode render with `AUTOCONVERTPCM|SRC_DEFAULT_QUALITY`, fallback same-rate
    channel/float conversion; 200 ms endpoint buffer, padding in ms;
  - `measureCaptureLevel()` diagnostic and `audio_decoder_available()` probe.

### Audio mirror (M5-1/M5-2)

- `AudioStreamService` runs the capture/encode loop on a dedicated `QThread`:
  - config callback fires after capture open, before frames;
  - wall-clock pacing (1024/48 kHz = 21.3 ms), >3 frame resync;
  - generation guards for stop/restart and queued callbacks.
- `Session` state machine: `AUDIO_REQ on/off`, `AUDIO_CFG`, `AUDIO_DATA`,
  `AUDIO_STOP(1/2/3)`, 4095-byte cap, Interactive lane, drop counter, CFG-before-DATA
  gate, dynamic `caps.AUDIO`.
- Bulk mutual exclusion:
  - file transfer progress (post-core turn so `isBusy()` is terminal-accurate) and
    clipboard image push both call `updateAudioSuspend()`;
  - suspend stops the port and sends `AUDIO_STOP(SUSPENDED)`; resume restarts capture
    and resends `AUDIO_CFG`; `AUDIO_REQ on=0` sends no STOP; explicit off cancels
    auto-resume.

### Driver mode (M5-3)

- `AudioStreamService` selects virtual render endpoint (explicit id/name → first
  suspected virtual), applies `AudioOutputRouter` (IPolicyConfig) before capture, and
  restores previous default on explicit stop/session end/failure.
- Suspend keeps the route applied (no default flapping during file transfer).
- `audio-route-state.json` persists previous/target before switching; startup
  `recoverStale()` restores after a hard kill. Verified with a real `CABLE Input`.
- Settings: `audioBitrateKbps`, `audioOutputMode` (mirror/driver),
  `audioVirtualDevice`; settings page audio card with mode/bitrate/virtual-device
  combos.

### Microphone uplink (M5-4)

- `MicStreamService` + `MicRenderWorker`:
  - MIC_REQ resolves render/capture endpoint pair (preferred → exact name →
    Input/Output swap → vendor keyword overlap);
  - 32-frame AAC queue (≈680 ms), 100 ms target buffer, 180 ms hard cap with
    drop-oldest, 5 ms loop (2 ms with partial write), silence keep-alive and
    underrun rising-edge counter;
  - 3 s MIC_CFG timeout; MIC_STAT every second; MIC_STOP(1/2/3/4).
- `Session` handles `MIC_REQ/CFG/DATA/STAT/STOP`, requires peer `caps.Mic`, and adds
  `caps.Mic` only when both the MF decoder and an endpoint pair are available.
- Optional default-capture takeover (`micAutoTakeover`, default off) via
  `MicInputRouter`/`audio-route-state-mic.json`; failure never blocks streaming;
  restore on stop/failure/exit and startup crash recovery.
- Bidirectional loopback guards:
  - mic start rejected `MIC_STOP(4)` when audio mirror/driver is capturing the same
    render endpoint;
  - audio start rejected `AUDIO_STOP(2)` when the mic is rendering to the endpoint
    about to be captured.
- Settings: `micAutoTakeover`, `micPreferredRender`, `micPreferredCapture`; settings
  page mic card with auto-takeover checkbox and render/capture selectors.

### Diagnostics / CLI

- `--probe mirror [--seconds N] [--bitrate N] [--driver] [--virtual name]` — capture/
  encode frame-rate probe, optional driver takeover + restore.
- `--probe mic-level [--seconds N] [--capture name]` — records a capture endpoint and
  prints frame count/RMS (used to prove the mic cable path).

## Tests

- `st_tests`: **122 cases / 2305 assertions**, all green.
- Added: audio caps dynamic, AUDIO_REQ/CFG/DATA/OFF/Failed, clipboard image and file
  transfer suspend/resume, MIC caps/REQ/CFG/DATA/STAT/STOP and peer-caps rejection,
  endpoint pairing pure functions (eight vectors).

## Real-device E2E (Android 0.38.0, Bluetooth)

- Mirror: PC `--probe mirror` 46.5 fps / 233 frames in 5 s (no drops; 46.33 fps with
  audio playing); phone UI showed 47 fps, 64 ms buffer, 500+ frames received.
- Driver: PC default output switched to `CABLE Input`, capture 46.36 fps, and restored
  to Realtek speakers on stop. Kill-at-stream left the state file; restarting the agent
  restored the previous default.
- Suspend: setting a 137 KB clipboard image during mirror produced
  `audio suspended → AUDIO_STOP(3) → CLIPBOARD_IMAGE_ACK → resume AUDIO_CFG`.
- Mic: phone UI reported 46 fps / 95 ms PC render buffer / 1 underrun / 0 dropped.
  PC `--probe mic-level` on `CABLE Output` measured **RMS 96.9 while streaming** and
  **0.0 after stopping the phone mic**.
- Mic auto-takeover: default capture became `CABLE Output`; stopping restored the
  UGREEN microphone. Hard kill left the state file; restart logged
  `recovered stale default-capture takeover` and restored the UGREEN mic.
- Conflict: with driver audio active, phone mic start was rejected with
  `MIC_STOP(4)` and the phone displayed the endpoint-conflict hint; with mic active,
  audio driver start was rejected with `AUDIO_STOP(2)`.

## Limitations / follow-ups

- File-transfer suspension is covered by a unit test and shares the progress path with
  the real clipboard-image E2E; a separate real file-send run was not repeated in M5.
- Audio endpoint removal mid-stream reports STOP(2) and does not auto-restart.
- Mic auto-takeover defaults off; meeting apps must select `CABLE Output` manually
  unless the setting is enabled. Mic status labels in the settings page are snapshot
  values, not live-updating.
- Mic render fallback without `AUTOCONVERTPCM` requires the same sample rate as the
  endpoint mix format (no built-in resampler).
- Qt clipboard/file/folder pages remain placeholders; M6 owns full-page UI/UIA.