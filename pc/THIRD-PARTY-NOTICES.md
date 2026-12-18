# Third-party notices

SimpleTouch Agent (Qt/C++ PC client) dynamically links the following components.

## Qt 6.8.3 — LGPL-3.0

- Modules used: QtCore, QtGui, QtWidgets, QtNetwork, QtBluetooth, QtSvg.
- License: GNU Lesser General Public License v3.0. The full text is in
  `LICENSES/LGPL-3.0.txt`.
- Qt is used as dynamically linked shared libraries. No static linking.
- Qt source code: https://download.qt.io/official_releases/qt/6.8/6.8.3/submodules/
  (or written offer on request). Replaceable Qt DLLs are shipped in the application
  directory.

## ViGEmClient — MIT

- File: `ViGEmClient.dll`, used for the virtual Xbox 360 controller.
- License text: `LICENSES/ViGEmClient.txt`.
- The ViGEmBus kernel driver is **not** bundled; users install it separately and its
  license applies.

## Windows Media Foundation AAC

- AAC-LC encode/decode uses the built-in Windows Media Foundation transforms. No
  third-party codec binaries are redistributed.

## QuickJS-ng — MIT

- Vendored source under `third_party/quickjs` (QuickJS-ng v0.18.0), statically
  compiled into the negative-one-screen add-on for declarative JavaScript widgets.
- Includes a hard 16MB heap limit and interrupt-based 150ms execution timeout.
- License text: `LICENSES/quickjs-ng.txt`.

## miniz — MIT

- Vendored source under `third_party/miniz`, statically compiled into the
  negative-one-screen add-on for safe ZIP widget-package extraction.
- License text: `LICENSES/miniz.txt`.

## doctest

- Test-only, not shipped in the release package (v2.4.11, MIT).