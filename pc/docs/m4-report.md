# M4 — Batch capabilities (clipboard images/paste, files, taskbar, folders)

Date: 2026-11-27. Scope: protocol v1.12 batch features on the Qt/C++ agent. Core
capabilities are implemented and cross-end verified against Android 0.38.0; the Qt
clipboard/file/folder pages are still placeholders (tracked below). No commits requested.

## Delivered

### Clipboard images (E6)

- `IClipboardPort` extended with image read/write/change callbacks (PNG bytes), write
  completion callback, and `WindowsClipboardPort` worker wiring.
- `Session` pushes local image changes as `CLIPBOARD_IMAGE`:
  - gated by peer `caps.CLIPBOARD_IMAGE`, PC image toggle, local max (default 2 MiB)
    and protocol 4 MiB;
  - unique non-zero id, 4087-byte chunks, FIN on the last frame;
  - latest-wins while a push is in flight, 32 KiB progress logging;
  - echo suppression via image fingerprint (length + first/last 32 B);
  - `CLIPBOARD_IMAGE_ACK` accepted and logged; connect-time push falls back from text
    to image when the PC clipboard has no text.
- Windows monitor already preferred `"PNG"` then `CF_DIB`; image now reaches the domain.

### Quick paste (E7)

- `Session` accumulates `CLIPBOARD_PASTE` by id with kind/total validation, total/max
  bounds, latest-wins supersede (ACK 4), overflow/length mismatch drops (ACK 2/3).
- Serial apply queue: text/image → `IClipboardPort` write → on write completion inject
  `Ctrl+V` (`VK 0x56`, 30 ms hold) → `CLIPBOARD_PASTE_ACK` (0/1/3).
- Programmatic write is registered for echo suppression before the clipboard write.

### File transfer (E8)

- `st_domain/files/FileTransferManager`:
  - send: sanitized name → background SHA-256 pre-hash → `FILE_OFFER` → 5 s
    `FILE_ACCEPT` → completion-driven 4095-byte `FILE_DATA` chunks → 30 s
    `FILE_RESULT`;
  - receive: auto-accept when idle, `.stpart` in Downloads/SimpleTouch, streaming
    SHA-256, length checks, size-mismatch `FILE_RESULT`, rename on success, delete on
    failure/cancel/hash mismatch;
  - single transfer concurrency, `FILE_CANCEL` both directions, unique `name (n).ext`,
    filename sanitization (path stripping/invalid chars/UTF-8 255-byte clamp),
    thread-safe lifetime guard for the pre-hash worker.
- Session dispatches all `FILE_*` frames; folder DOWNLOAD can start a send.

### Taskbar mirror (E10)

- `st_platform/windows_taskbar_service` on a dedicated STA thread:
  - 1 s poll: EnumWindows z-order + pinned `*.lnk` (30 s cache), cloak/toolwindow/
    owner/shell filters, UWP child pid fallback, pinned-first ordering, max 32;
  - states foreground/minimized/normal/pinned-not-running; title 60-byte code-point
    truncation; iconId MD5 first 16 B hex; stable pinned id MD5(lnk lower) first 8 B LE;
  - diff-only `TASKBAR_SYNC` emission, `TASKBAR_ICON_REQ` → 64 px Shell PNG chunks,
    negative cache; ACTIVATE (foreground→minimize/restore+AttachThreadInput), CLOSE
    (`WM_CLOSE`), LAUNCH (`ShellExecuteW`), stale-id rejection.
- Session sends snapshots/icons and dispatches actions. Android 0.38 consumes taskbar
  frames without advertising the caps bit, so PC sends taskbar data regardless of peer
  caps (old APKs drop unknown types).

### Folder mapping (E9)

- `AgentSettings` additive `sharedFolders[]` (`id/name/path`, max 8, sanitized,
  MD5(normalized lowercase path) first 16 B) + `folderAllowOpenExecutable`.
- `st_domain/folders/FolderSession`:
  - `FOLDER_SYNC` full snapshot with availability/itemCount; resend on session start;
  - list: relative-path validation (absolute/drive/ADS/`..`/empty segments/trailing
    dot or space/segment >255 B/depth >16/1024 B total), canonical path inside root,
    per-segment reparse rejection, hidden/symlink filtering, dirs-first name sort,
    5000 entry cap, 200-entry/4096 B packing, paging, thumb/preview flags;
  - actions OPEN/REVEAL/DOWNLOAD/OPEN_FOLDER with executable deny-by-default,
    folder-only download rejection, busy download result;
  - thumbnails: lagging thumbId→path map, 128 px PNG via `QImageReader`, 512 KiB cap,
    completion-paced 4079 B frames, in-memory positive/negative cache;
  - previews: image JPEG ≤1280 px/q80/2 MiB, strict UTF-8 text ≤128 KiB with
    codepoint truncation and NUL rejection, 4088 B frames, error `FOLDER_RESULT`
    action 5.
- `st_platform/folder_shell`: ShellExecute open/reveal + QImageReader thumbnail/JPEG.
- `FolderHost` callbacks are supplied by `AppController` and passed through both
  `LinkRunner` and `LanSessionRunner` into `Session`.

## Verification

- `st_tests`: **111 cases / 1875 assertions, all green**.
  - clipboard image chunking/caps gate;
  - paste text/image/supersede acknowledgements;
  - file receive SHA/rename/hash mismatch/busy, send hash/offer/stream/result,
    sanitize/unique path;
  - taskbar model diff/truncation/hash ids, session sync/action/icon round-trip;
  - folder sync/list sorting/thumb metadata, path escape deny, OPEN/download/preview.
- Real Android 0.38.0 over LAN:
  - PC image copy → phone clipboard image `图片 64×64`, `CLIPBOARD_IMAGE_ACK 0`;
  - phone clipboard text tap → PC `Get-Clipboard = AfterPhone`, `CLIPBOARD_PASTE_ACK 0`;
  - phone image tap → PC clipboard `hasImage=True 64×64`, ACK 0;
  - phone file (Chinese content) → PC `Downloads\SimpleTouch\st_m4.txt`, SHA-256
    identical, `.stpart` absent;
  - taskbar: `TASKBAR_SYNC items=18`, icon cache cleared → real `TASKBAR_ICON` PNG
    frames (up to 11 KB/3 frames), phone LAUNCH of a pinned Command Prompt verified
    in the PC log; closed the launched window afterwards;
  - folder: `FOLDER_SYNC roots=1`, inline widget listed 3 entries
    (`sub/hello.txt/pic.png`), PC `LIST entries=3 used=135 bytes`;
  - the Android debug instrumentation used to capture a folder-send failure was
    reverted and the clean debug APK restored; app data/settings were backed up and
    restored around the reinstall.

## Bugs found and fixed

1. **File SHA comparison used signed/unsigned iterators.** `std::equal` compared
   `char` hash bytes with `uint8_t` expected bytes; hashes >=0x80 failed despite equal
   hex. Switched to `memcmp`; regression receive test now passes.
2. **Folder root prefix check used `QDir::separator()` against canonical `/` paths**,
   so every file action/list under a root was `Denied` while root listing worked.
   Normalize both sides via `fromNativeSeparators` and compare
   case-insensitively on Windows.
3. **Taskbar worker's QTimer was constructed on the main thread**, causing
   `QObject::startTimer: Timers cannot be started from another thread` and no
   snapshots. Create the timer inside the worker thread (`initialize`).
4. **Taskbar snapshots were gated on peer `caps.TASKBAR`**, but Android 0.38.0
   consumes `TASKBAR_SYNC` without advertising bit9. Removed the gate (old APKs drop
   unknown types; PC-side capability remains static).
5. Android folder sheet retained a stale `FOLDER_LIST` error after reconnect and
   only sent requests once the app was restarted; confirmed PC path with a fresh
   connection. This is an Android controller/UI-cache behavior, not a PC frame issue.

## Known limitations / follow-ups

- Qt clipboard/file/folder pages are still placeholder tables; M4 UI (history,
  send button/progress, folder root editor, clipboard image toggles) remains.
- Folder roots and `folderAllowOpenExecutable` are configured through
  `settings.json` (`sharedFolders`), not yet the Qt settings UI.
- Folder list/thumbnail/preview work runs synchronously on the core thread for this
  slice; a worker/queue is needed for huge directories and slow Shell thumbnails.
- Video thumbnails/previews are not produced (QImageReader images only); Android
  shows placeholders for unsupported media.
- Audio/file mutual-suspend (plan §5.9) lands with M5 audio.
- Qt file page E2E, PC→phone send UI, and UIA regression for the new pages remain.