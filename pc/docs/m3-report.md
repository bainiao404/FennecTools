# M3 — LAN (TCP) transport, discovery and dual-transport arbitration

Date: 2026-11-27. Scope: protocol v1.12 LAN channel parity in `pc/` while keeping
the RFCOMM path intact. Written while `pc/` was untracked; it has since been merged to `main`
(`fdf3a73`), with the old .NET agent frozen on `net`.

## Delivered

### Crypto / authentication

- `st_platform/lan_crypto`: CNG `BCryptHash` (HMAC-SHA256), PBKDF2-HMAC-SHA256
  (120 000 iterations), AES-256-GCM seal/unseal, `BCryptGenRandom`, constant-time
  compare. Validated against `docs/protocol/lan-auth-vectors.json`.
- `st_host/lan_auth`: blocking server/client preface (`STL1`/`STL0`) with token and
  pairing-code modes, mutual HMAC proofs, server-issued 32 B token wrapped by
  AES-GCM, busy / pairing-disabled / rate-limit / protocol codes, 5 s overall
  deadline.
- Supporting models: `LanPairingCode` (6–32 alphanumeric, 8-char unambiguous
  generator), `LanDeviceBook` (8 devices, LRU by `lastSeenAt`, 32 B tokens),
  `LanAuthLimiter` (5 failures / 10 min), `LanAddresses` (WiFi→Ethernet order,
  loopback/link-local/virtual filtered, max 4).

### TCP transport and server

- `st_transport/lan/TcpTransport`: frame reader + `IFrameSink`, partial-write
  continuation, peer-close/error edges, thread-affine socket.
- `st_host/LanServer`: `QTcpServer` on a dedicated thread (default 47821);
  serialized auth on that thread; authenticated transports live on the same thread;
  `disposeTransport()` queued for teardown; same-device reconnect allowed,
  different device rejected with `Busy`.
- `Read exact` waits across the whole preamble deadline instead of aborting on a
  single 500 ms `waitForReadyRead` slice (see bugs).

### UDP discovery

- `st_host/LanDiscoveryResponder`: binds UDP 47820, validates `STD1` queries,
  per-source 5/s + global 50/s limiter, 0–120 ms randomized unicast reply with
  LISTENING / PAIRING_ENABLED / CLIENT_KNOWN flags, name clamped to 64 UTF-8 bytes.
- Discovery starts/stops with the LAN server and can be disabled independently.

### Settings and device book

- `AgentSettings` additive LAN keys: `connectionMode`, `lanServerEnabled`,
  `lanDiscoveryEnabled`, `lanPort`, `lanPairCode`, `lanPcId`,
  `lanPairedDevices[] {deviceId,name,token(base64),pairedAt,lastSeenAt}`.
  Unknown top-level keys are still preserved; invalid values fall back; book is
  capped at 8 by newest `lastSeenAt`.
- PC identity (`lanPcId`) and pairing code are generated on first run and persisted.
- Token issuance and token reconnect persist `lastSeenAt` back to settings.json.

### Session / arbitration / UI

- `Session`: LAN heartbeat (PING every 5 s, close after 15 s without inbound),
  `BYE(5) TRANSPORT_SWITCH`, LAN_INFO advertisement after handshake when the peer
  declares `caps.LAN`, and reply to every `LAN_INFO_REQ`.
- `LinkRunner`: latest `LanInfo` snapshot stored and applied to BT sessions;
  `stopForTransportSwitch()` sends BYE(5).
- `LanSessionRunner`: per-link FrameWriter + Session over an authenticated
  `TcpTransport`, pre-session frame buffering, generation-guarded teardown,
  transport disposal callback, heartbeat enabled.
- `AppController` now owns LanServer, discovery responder, LanSessionRunner and
  the device book:
  - `auto` starts LAN services and Bluetooth, LAN preempts BT with BYE(5), LAN
    close resumes BT; `bt` starts neither TCP nor discovery; `lan` starts only the
    LAN side and accepts an empty Bluetooth device name.
  - LAN_INFO snapshot refresh on listen/port/pair-code changes; pairing,
    discovery, port and mode toggles persisted and applied at runtime.
  - Pairing-code edit/regenerate, paired-device list/remove, active LAN device name
    and current transport exposed to the Qt UI.
- Qt shell: connection page shows LAN listening state, addresses, PC ID and active
  transport; settings page has mode, server/discovery toggles, port, pairing code,
  paired-device list and remove; LAN-only start no longer requires a Bluetooth
  device.

## Verification

- `st_tests`: **95 cases / 1474 assertions, all green**. LAN-specific:
  - auth vectors / crypto: 2 cases (24 assertions)
  - discovery, pairing code, device book, limiter, address order: 7 cases
  - server auth loopback: pairing, token reconnect, busy, wrong-code limit,
    slow-client 900 ms (regression for the 500 ms slice bug)
  - TcpTransport bidirectional frames; discovery reply/flags/malformed input
  - auth-only connection runner failure without crash
  - LAN session handshake + MOUSE_MOVE over TCP
  - settings round-trip/malformed entries; Session LAN_INFO and heartbeat
- Python loopback E2E against the real `st_agent_ui` (port 47991):
  pairing → token decode → settings token persisted → token reconnect → PONG →
  UDP discovery reply `flags=0x07`.
- Real Android 0.38.0 cross-end (same WiFi, 192.168.98.0/24):
  - first pairing after PC identity change, Android showed
    `LAN 配对成功: DESKTOP-BOA23BV`;
  - token reconnect and touchpad `MOUSE_MOVE`, TEXT `lan-e2e` → PC
    `TEXT injected: 7 chars`;
  - Bluetooth session → manual LAN switch: Android log
    `PC 切换通道（BYE reason=5，旧链路关闭）`; PC logged
    `LAN preempted Bluetooth; BT paused`;
  - force-stop App / relaunch: LAN session closed, token auto reconnect restored;
  - LAN_INFO over Bluetooth: PC logged `LAN_INFO sent flags=3 port=47821 addresses=1`,
    Android showed the paired PC endpoint.
- Windows firewall rules `SimpleTouch LAN TCP` (47821) and
  `SimpleTouch LAN UDP` (47820) already exist from the .NET agent; inbound worked.
  Automatic rule creation is not wired into the Qt UI yet — document the manual
  `netsh advfirewall firewall add rule ...` commands for fresh machines.

## Bugs found and fixed

1. **Auth read aborted after 500 ms.** `read_exact` treated a 500 ms
   `waitForReadyRead` timeout as fatal, so the server rejected any client whose
   PBKDF2/UI work exceeded 500 ms. The Android client failed pairing with code 5
   while the PC saw EOF. Fixed by looping until the overall deadline; regression
   test uses a 900 ms pre-auth delay. This was a real cross-end blocker hidden by
   fast loopback clients.
2. **Reentrant teardown during `LanSessionRunner::start()`.** Android's pairing
   flow authenticates, then closes the socket. The disconnect callback finalized
   the runner while `start()` was still polling the transport, nulling
   `transport_`/`session_` under it; `start()` then dereferenced null and the
   process crashed. Fixed with a `starting_` deferral: disconnect/session-close
   during startup is recorded (`pending_end_reason_`) and cleaned up once by
   `start()`; AppController's failure path also tolerates an already-released
   runner.
3. **Authenticated transports accumulated after each LAN session.** Added a
   disposal callback from `LanSessionRunner` to
   `LanServer::disposeTransport()` so the server thread deletes stopped transports.
4. **LAN-only UI start was gated on a Bluetooth device.** Start now accepts an
   empty device in `lan` mode; `auto`/`bt` still require one.
5. **Session log said `local stop` for BYE(5)**, obscuring transport-switch
   diagnosis; now logged as `transport switch`.

## Remaining / follow-ups

- Automatic firewall rule creation with UAC prompt; currently only manual commands
  (rules already present on this machine, so E2E passed).
- Periodic LAN_INFO refresh when the PC's IPv4 set changes without a port/listen
  transition (currently refreshed on listen/pair-code/server changes).
- UIA regression for the new LAN controls (settings card / paired list) has not
  been added; existing `--gate` 20/20 path is untouched.
- Fresh-PC test where no firewall rule pre-exists.
- M2 manual walkthrough items remain: HOTKEY_KEYS custom button, phone joystick
  gamepad key / axis modes.