# M6 — Full Qt UI pages + UIA

Date: 2026-11-27. Scope: replace the remaining placeholder Qt pages with the M4/M5
capability surfaces and extend UIA regression. Written while `pc/` was untracked; it has since
been merged to `main` (`fdf3a73`).

## Delivered

### Connection / settings

- Settings page content wrapped in a `QScrollArea`; the audio/mic/LAN cards no longer
  clip at 720p.
- Added `打开配置文件夹` next to the config path.
- Connection page keeps the M2/M3 controls (device/address/reconnect/LAN status/
  paired devices/transport selector).

### Files page (`page-2`, UIA `*fileSendButton` …)

- Actions: `发送文件到手机…` (`QFileDialog`), `取消传输`; current transfer label +
  progress bar.
- Shared folders card:
  - table (name/path/status), add/rename/remove/open-in-Explorer/refresh;
  - executable-open checkbox (persisted as `folderAllowOpenExecutable`);
  - max 8 roots; add validates absolute existing directory and duplicate root id;
  - changes persist, notify the active Session (`FOLDER_SYNC` refresh) immediately.
- Receive save directory card: shows/enables `fileSaveDirectory` (empty = Downloads/
  SimpleTouch) and persists changes.
- History table: in-memory last 100 transfers (time/direction/name/size/result),
  fed by session progress signals; file send also drives the live progress UI.

### Clipboard page (`page-3`)

- Status card: monitor ready state, switches, current clipboard text/image preview.
- Settings card:
  - text / image / push-on-connect toggles persist and are applied to the active
    Session immediately;
  - image max KB choices 512/1024/2048/4096 (protocol hard cap 4 MiB);
  - `立即推送当前剪贴板` force-reads text then image and pushes through the session
    (echo/last-sent suppression bypassed for the explicit action).
- Records table: last 50 text/image push/paste records, updated from session signals
  (`发送中 → 成功/失败`, phone `CLIPBOARD_PASTE_ACK` shown as `已粘贴`).

### Logs / roadmap

- Logs page: `清空`, `打开配置目录`, `复制诊断信息` (AppController summary: link/LAN/
  paired devices/folders/hotkeys/gamepad/audio/mic/clipboard).
- Roadmap page text now reflects M6 completion and actual remaining candidates.

### Domain / host plumbing

- `Session`:
  - `setClipboardSettings(text/push/image/maxKb)`, `pushClipboardNow()`,
    `setFileSaveDirectory`, `cancelFileTransfer`, `sendFile` already existed,
    `notifyFolderRootsChanged`;
  - signals: `fileTransferProgress`, `clipboardPushStarted/Finished`,
    `clipboardPasteApplied`;
  - clipboard text/image gating now honours the toggles (previously the settings were
    saved but not applied).
- `LinkRunner` / `LanSessionRunner`: store settings before a session exists, apply on
  link creation, expose UI commands and forward progress signals.
- `AppController`: file/clipboard histories, shared-folder CRUD, save-dir management,
  clipboard snapshot reads, diagnostics summary.
- `AgentSettings`: additive `clipboardImageEnabled`, `clipboardImageMaxKb`,
  `fileSaveDirectory`.

## UIA

- New `st_ui/tools/uia_m6_probe.ps1`:
  - selects each nav page through `SelectionItemPattern`;
  - checks 30+ AutomationIds across connection/settings/files/clipboard/logs;
  - passes at `QT_SCALE_FACTOR=1`, `1.25`, `1.5`, `2.0` (0 failures each).
- Existing `uia_gate_probe.ps1` still passes (0 failures) including custom-title-bar
  NCHITTEST/maximize/restore checks.

## Real-device E2E

- File send: `--send-file` (same AppController API as the page button) sent 1024 bytes
  over Bluetooth: `OFFER → ACCEPTED → 1024/1024 → Completed`; Files page history row
  `发送 · test_send.bin · 成功`; progress showed 100%.
- Clipboard:
  - UIA toggled `文本同步` off → `settings.json clipboardTextEnabled=false`, toggled
    back on;
  - `立即推送当前剪贴板` produced a new `CLIPBOARD_SET` log/frame;
  - autostart already produced a push record `文本 · 成功`.
- Shared folders: config with `M4 Root` rendered in the table with `可用` status.
- Native `QFileDialog` opens from the send button (dialog identified by UIA); the
  actual file-selection automation was replaced by `--send-file` because the Windows
  native dialog's filename edit is not UIA-pattern writable in this environment.

## Tests

- `st_tests`: **126 cases / 2412 assertions**, all green.
- Added: clipboard text toggle suppression, push-on-connect disabled, forced
  `pushClipboardNow`, M6 settings round-trip fields.

## Limitations / follow-ups

- File/clipboard histories are process-memory only (100 / 50 entries), matching the
  .NET UI behavior; no persistence.
- Rename shared folder is a simple display-name prompt; paths themselves are immutable
  (remove + add to move a root).
- No hotkey editing table or full log level filter; no bundled diagnostic ZIP
  (`复制诊断信息` copies a summary only). LAN firewall UI remains unimplemented in Qt.
- Native file dialog selection is manual; headless automation uses `--send-file`.
- Folder browsing is still the Android-side flow; the PC page exposes root management
  and Explorer opening, matching the .NET FilesView.