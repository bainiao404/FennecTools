# M7 — Hardening + GA readiness

Date: 2026-11-27. Scope: fuzz, soak/reconnect stress, security review, portable ZIP, release
checklist. At the time of the M7 runs `pc/` was untracked; it has since been committed and
merged to `main` (`fdf3a73`, `68637f9`, `96a33f3`), with the old .NET agent frozen on `net`.

**Status: hardening complete; GA gate NOT fully closed.** Two blockers remain:
1. QtBluetooth/WinRT native handle growth on repeated reconnects (~8 handles/cycle).
2. 8h soak and 24h fuzz were not run (short deterministic runs only); no Authenticode
   certificate / Win11 clean-machine test.

## Fuzz

`st_tests/fuzz_test.cpp` (deterministic xorshift, no external corpus):

- FrameReader: 4,000 random streams, each up to 6,000 bytes; asserts buffered ≤ 4100,
  malformed prefixes clear, valid frames counted.
- Codec: 8,000 random byte slices up to 5,200 B; on successful decode the re-encoded
  frame is byte-identical.
- Text splitter: 800 random valid UTF-8 strings up to 3,000 codepoints; every chunk
  ≤ 4095 B and reassembly equals the source.
- Ran the whole fuzz filter **100 times** (400k streams / 800k decode attempts /
  80k split cases): **0 failures**.
- Full suite after M7 additions: **130 cases / 8739 assertions**.

Not run: libFuzzer/AFL 24h; no coverage-guided corpus. A future CI nightly job should
wrap the same entry points.

## Soak

Optional gated test: `ST_SOAK_SECONDS=N st_tests.exe -tc="*soak*"` (default skipped).

120 s run (fake link, real Session/CoreExecutor/FrameWriter/InjectWorker):

- 5,715 AUDIO_DATA frames (~47.6 fps), 1,200 MOUSE_MOVE, 120 PING;
- private bytes 3.0 MB → 6.9 MB (+3.9 MB, mostly first-use allocators);
- process handles 213 → 213;
- clean BYE/close, no dropped audio frames.

Not run: 8h. The test is repeatable on a self-hosted runner.

## Reconnect stress

Real Android 0.38.0 over Bluetooth, app force-stopped/restarted 50 times while the PC
`LinkRunner` retried with the .NET backoff table:

- **50/50 reconnects succeeded**, each followed by HELLO/READY and clipboard/taskbar sync.
- Working set ~93–100 MB after the run; UI remained responsive.
- **Handle count grew ~8 per reconnect** (20-cycle controlled run: 1,596 → 1,766;
  50-cycle run: ~1,590 → 2,004; idle 30 s reclaimed only ~13). Functionality was stable
  but the GA “handles +<5%” gate is not met.
- Attempted mitigations:
  - deferring transport deletion to the next event-loop turn — no effect;
  - reusing one `QBluetoothSocket` across reconnects — **crash** in the Qt WinRT backend
    on the second `connectToService`; reverted.
- Conclusion: likely a Qt 6.8.3 `QBluetoothSocket`/WinRT backend handle retention, not a
  SimpleTouch object leak (all per-link objects are destroyed each cycle). Options for
  GA: native `WSASocket(BTHPROTO_RFCOMM)` transport (plan §5.2 fallback) or a Qt patch;
  neither is done.

## Security review

Checked:

- LAN auth: PBKDF2-SHA256 120k, domain-separated HMAC, AES-256-GCM token wrap, random
  nonces, constant-time proof compare; pairing failure limiter 5/10 min, auth
  concurrency ≤2, 5 s handshake deadline.
- No token/pairing-code/clipboard-content values in log calls (lengths/counts only).
- File/folder paths: absolute/relative traversal/ADS/reparse checks, root sandbox,
  4 MiB image and 512 KiB text caps, executable open deny-by-default.
- Single-instance local socket and per-user config under `%LOCALAPPDATA%`.
- Diagnostics summary contains connection/settings metadata, no tokens or clipboard.

Open security gaps (documented in release notes):

- LAN device tokens are Base64 in `settings.json` (same as .NET 0.37 oracle). DPAPI
  wrapping from the plan is **not implemented** because it would break oracle config
  interchange; needs a migration format decision.
- No Authenticode signing certificate: package is unsigned, SmartScreen warning expected.
- Qt build has no Windows Firewall rule UI; LAN listens on 0.0.0.0:47821 and discovery
  on UDP 47820. Users must allow it manually.
- Logs are UI-memory only (no file rotation/redaction pipeline); diagnostics bundle ZIP
  is not implemented (summary copy only).

## Portable package

`package.bat` builds `out/SimpleTouchAgent-0.39.0-win64.zip` from the release build:

- `SimpleTouchAgent.exe` (st_agent_ui), `ViGEmClient.dll`, windeployqt Qt DLLs/plugins,
  Chinese/English Qt catalogs only, `LICENSES/LGPL-3.0.txt`,
  `LICENSES/ViGEmClient.txt`, `THIRD-PARTY-NOTICES.md`, `README.txt`, DLL manifest.
- Embedded Windows manifest: Common Controls v6, `longPathAware`, UTF-8 code page,
  PerMonitorV2, Windows 10/11 `supportedOS`; version resource 0.39.0.0.
- Clean-PATH test (`PATH=C:\Windows\System32;C:\Windows`): `--version` and `--smoke 2`
  both pass from the staged directory.
- Size: **12.6 MB ZIP** (≤60 MB DoD), 28 MB extracted; SHA-256 written to
  `SimpleTouchAgent-0.39.0-win64.zip.sha256`.
- Signing: not performed (no certificate). `README.txt` states the SmartScreen risk.

## Release checklist

| Item | Result |
|------|--------|
| Protocol vectors / 130 cases | PASS |
| Fuzz short deterministic (100 repeats) | PASS (24h not run) |
| Soak 120s | PASS (8h not run) |
| 50 reconnects | PASS functionally; handle-growth gate FAIL |
| Security auth/rate/path review | PASS with documented gaps |
| UIA six pages 100/125/150/200% | PASS (M6, gate probe 0) |
| Manifest/version resource | PASS |
| Portable ZIP + clean PATH | PASS (12.6 MB) |
| Licenses/notices/source offer | PASS (LGPL text + ViGEm MIT) |
| Authenticode signature | **BLOCKED — no certificate** |
| Win11 clean machine | NOT RUN |
| Firewall automation UI | NOT IMPLEMENTED |
| 8h/24h CI gates | NOT RUN |

## Recommended next actions before declaring GA

1. Decide QtBluetooth handle leak: native RFCOMM transport fallback or upstream Qt fix;
   rerun 50× with `<5%` handles.
2. Run 8h soak and 24h coverage-guided fuzz on a self-hosted runner.
3. Acquire a code-signing certificate and timestamp; sign the ZIP contents.
4. Resolve LAN token at-rest storage (DPAPI with backward-compatible migration).
5. Add firewall rule UI or document manual rules in the installer-less README.
6. Clean Win10 19044 + Win11 VM smoke (no Qt/MSVC on PATH).