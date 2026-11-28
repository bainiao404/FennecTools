# PC UI restyle — MIUI design language

Date: 2026-11-27. Scope: visual rebuild of the Qt Widgets shell (six pages) to match
[`design/pc-ui-mockup`](../../design/pc-ui-mockup/). No protocol, controller or transport
behavior changed.

## Delivered

- **Shell**: 44px custom title bar (logo/version/status text/window controls), 224px rail
  (collapsible to 76px, SVG nav icons, footer connection card), 1280×820 default window.
- **Pages**:
  - Connection: status hero, target-device form, live activity table, LAN card, capability
    card, first-pairing hint.
  - Settings: two-column card layout (pointer, audio, microphone, LAN, config, about);
    MIUI switch/slider/row styling.
  - Files: send drop-zone card, progress card, transfer history, shared folders, save dir.
  - Clipboard: current-content preview, sync switches, push-now action, records table.
  - Logs: dark console card, session info card.
  - Roadmap: GA/HID/diagnostics cards.
- **Design system**: `pc/st_ui/tokens` live in the Qt stylesheet (`kQss`), 68 generated SVG
  icons in `st_ui/icons/` + `ui.qrc`, runtime tinting via `QSvgRenderer`, `Qt6::Svg` linked.
- **Theme**: light/dark QSS built from one token table; title-bar sun/moon toggle, preference
  persisted via `QSettings` (`SimpleTouch/AgentUi`); `--theme dark|light` for screenshots.
- **File drag & drop**: `FileDropButton` accepts local file URLs on the files-page drop zone,
  highlights on drag-over, validates connection/in-flight state, then uses the same send path
  as the file picker.
- **Test hooks**: `--page <0..5>` to open a page; `--theme` to force a theme; `--grab` unchanged.

## Compatibility

- Existing `objectName`/AutomationId values were preserved for all functional controls.
- `uia_gate_probe.ps1`: **0 failures**.
- `uia_m6_probe.ps1` (six pages, 30+ AutomationIds): **0 failures**.
- `st_tests`: **130 cases / 8739 assertions**, all pass; release build `/W4 /WX` clean.

## Known gaps

- Visual pass at 125/150/200% DPI and on Win11 still needs manual review.
- Empty tables show no designed empty-state illustration yet.
- Drag & drop sends one file per drop; multi-file queueing is not implemented.

## Files

- `pc/st_ui/gate_window.cpp` / `.h` — shell, light/dark QSS, six page builders, drag-drop
  button, UIA labels.
- `pc/st_ui/main.cpp` — `--page` / `--theme` test entries.
- `pc/st_ui/ui.qrc`, `pc/st_ui/icons/*.svg` — icon resources.
- `pc/st_ui/tools/gen_icons.mjs` — regenerates icons from the Vue mockup catalog.
- `pc/CMakeLists.txt` — `Qt6::Svg` + AUTORCC.

## 0.40.0 UI detail alignment (2026-11-28)

Compared the Qt implementation against `design/pc-ui-mockup` page by page and fixed the
token/component-level differences. Functional information architecture changed only where
0.40.0 already required it (消息/共享 replace the old 文件 page).

**Shell / design system**

- Type scale: section titles 17px, row titles 14px, row subs / page subtitle 12–13px,
  inputs/combos 13px; row min-height 56px and card-head padding aligned.
- Card elevation: subtle `QGraphicsDropShadowEffect` on cards/sidebar status/tip cards,
  matching the mockup's `--shadow-card`; tip/roadmap radius 20px.
- Rail: added `功能页` group label; footer card shadow.
- Title bar: SVG minimize/maximize/close icons with hover states, separator before window
  buttons, 38px window buttons; status pill 12px. Fixed `WM_NCHITTEST`: the old hard-coded
  caption zone swallowed mouse clicks on the theme toggle (UIA Invoke worked, real clicks did
  not); interactive title-bar buttons now return HTCLIENT via `childAt()`.
- Page headers now have a right-side action slot; Settings “打开配置目录”, Clipboard
  “立即推送”, Logs “清空/配置目录/复制诊断”, Connection “启动/断开连接” moved/added there.

**Pages**

- Settings: group titles moved outside cards (`输入与指针/音频输出/麦克风输入/局域网直连/
  配置文件/关于`); connection mode and audio output mode use MIUI segmented controls
  (auto/仅蓝牙/仅局域网, 镜像/驱动) instead of full-width combos; all rows use design
  icon/title/sub hierarchy.
- Connection: hero gradient + 48px device icon + status dot; target-device card is a
  two-column form (name/address/mode/retries, save action); LAN card gained pair-code/
  discovery/paired-count stat strip and copy/manage actions; capability card now lists
  Bluetooth/LAN/ViGEm/AAC-mic; “最近活动” is a headerless mini-log with colored result.
- Clipboard: page-header push action; current-clipboard preview + character metadata;
  image-limit row uses icon/title/sub + inline selector.
- Logs: header actions, level chips + search, colored console (`QTextEdit` HTML spans),
  separate diagnostic-summary card.
- Roadmap: six real candidate cards (3×2) with bullets/source footer + accent note.
- Shared: folder rows use 56px height, folder icon and colored availability status.

**Verification**

- `build.bat release --test`: 170 cases / 9097 assertions.
- `uia_m6_probe.ps1`: 0 failures; `uia_gate_probe.ps1`: 0 failures.
- Light/dark captures: `pc/out/e2e_ui/final-*.png`.

**Deliberate gaps** (not copied because the mockup uses demo data / features that do not exist):
hero latency/throughput/session metrics, clipboard rich record rows and per-record actions,
shared-page transfer history/send drop-zone (removed by 0.40 IA), log level-count card.
