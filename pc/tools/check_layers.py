#!/usr/bin/env python3
"""Compile-time layering guard for the pc/ Qt agent.

The dependency skeleton is documented in the local dev plan
(_dev/docs/qt-rewrite-plan-v2.md §3.1, not tracked):
    fennec_protocol <- fennec_transport <- fennec_domain <- fennec_platform/fennec_host <- fennec_ui

This script parses #include lines (not CMake link lines) and rejects edges that
would let infrastructure leak into the core or the UI:

  * fennec_protocol must stay Qt-free and must not include another fennec module.
  * fennec_domain may use fennec_protocol + ports; it must not include fennec/transport.
  * fennec_ui must not include fennec/platform or fennec/transport.
  * Qt Widgets is allowed only in fennec_ui/fennec_cli; Windows headers are allowed only
    in fennec_platform and the Windows shell in fennec_ui.

Usage:
    python tools/check_layers.py            # report; exit 0
    python tools/check_layers.py --strict   # exit 1 on unbaselined violations

KNOWN_DEBT is a ratchet: remove entries as the corresponding refactor lands.
CI should run --strict once the current debt is resolved.
"""

from __future__ import annotations

import argparse
import os
import re
import sys
from collections import defaultdict
from pathlib import Path

MODULES = (
    "fennec_protocol",
    "fennec_transport",
    "fennec_domain",
    "fennec_platform",
    "fennec_host",
    "fennec_ui",
    "fennec_cli",
)

# module -> set of fennec modules it may include (besides itself)
ALLOWED: dict[str, set[str]] = {
    "fennec_protocol": set(),
    "fennec_transport": {"fennec_protocol"},
    "fennec_domain": {"fennec_protocol"},
    "fennec_platform": {"fennec_domain", "fennec_protocol"},
    "fennec_host": {"fennec_domain", "fennec_protocol", "fennec_transport", "fennec_platform"},
    "fennec_ui": {"fennec_host", "fennec_domain", "fennec_protocol"},
    "fennec_cli": set(MODULES),
}

# Current, explicitly owned exceptions. Key: (module, include path) -> reason.
# Empty after S2A: Session now depends on fennec::domain::IMessageSender.
KNOWN_DEBT: dict[tuple[str, str], str] = {}

INCLUDE_RE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]')

QT_MODULE_RE = re.compile(r"^(?:Qt[^/]+/|Q[A-Z])")
WINDOWS_HEADERS = {"windows.h", "Windows.h"}


def module_of(include: str) -> str | None:
    if not include.startswith("fennec/"):
        return None
    parts = include.split("/")
    if len(parts) < 2:
        return None
    candidate = "fennec_" + parts[1]
    return candidate if candidate in MODULES else None


def check_include(module: str, include: str) -> str | None:
    """Return a human-readable violation reason, or None when allowed."""
    target = module_of(include)
    if target is not None and target != module:
        if target not in ALLOWED.get(module, set()):
            return f"{module} -> {target}"

    if include in WINDOWS_HEADERS and module not in {"fennec_platform", "fennec_ui", "fennec_cli"}:
        return f"{module} -> Windows SDK"

    if module == "fennec_protocol" and QT_MODULE_RE.match(include):
        return "fennec_protocol -> Qt"

    if module in {"fennec_domain", "fennec_transport", "fennec_platform", "fennec_host"}:
        if QT_MODULE_RE.match(include) and (
            include.startswith("QWidget")
            or include.startswith("QApplication")
            or include.startswith("QtWidgets/")
        ):
            return f"{module} -> Qt Widgets"
    return None


def scan(root: Path) -> tuple[list[tuple[str, str, str, str]], list[tuple[str, str, str]]]:
    violations: list[tuple[str, str, str, str]] = []
    known: list[tuple[str, str, str]] = []
    for module in MODULES:
        base = root / module
        if not base.is_dir():
            continue
        for path in sorted(base.rglob("*")):
            if path.suffix not in {".h", ".hpp", ".c", ".cc", ".cpp"}:
                continue
            rel = path.relative_to(root).as_posix()
            try:
                lines = path.read_text(encoding="utf-8", errors="ignore").splitlines()
            except OSError as exc:  # pragma: no cover - filesystem guard
                violations.append((module, rel, "<unreadable>", str(exc)))
                continue
            for lineno, line in enumerate(lines, 1):
                match = INCLUDE_RE.match(line)
                if not match:
                    continue
                include = match.group(1)
                reason = check_include(module, include)
                if reason is None:
                    continue
                location = f"{rel}:{lineno}"
                debt_reason = KNOWN_DEBT.get((module, include))
                if debt_reason is not None:
                    known.append((location, include, debt_reason))
                else:
                    violations.append((module, location, include, reason))
    return violations, known


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--strict",
        action="store_true",
        help="exit 1 when an unbaselined dependency violation is found",
    )
    parser.add_argument(
        "--root",
        type=Path,
        default=Path(__file__).resolve().parents[1],
        help="pc/ root (default: parent of tools/)",
    )
    args = parser.parse_args()

    violations, known = scan(args.root)
    if known:
        print(f"[layers] {len(known)} known baseline exception(s):")
        for location, include, reason in known:
            print(f"  - {location}: {include}  ({reason})")
    if violations:
        print(f"[layers] {len(violations)} disallowed include edge(s):")
        by_module: dict[str, list[tuple[str, str, str]]] = defaultdict(list)
        for module, location, include, reason in violations:
            by_module[module].append((location, include, reason))
        for module in MODULES:
            items = by_module.get(module)
            if not items:
                continue
            print(f"  {module}:")
            for location, include, reason in items:
                print(f"    - {location}: {include}  [{reason}]")
        if args.strict:
            print("[layers] FAILED (--strict)")
            return 1
        print("[layers] report-only; pass --strict to gate CI")
        return 0
    print(f"[layers] OK: no disallowed include edges ({len(known)} baseline)")
    return 0


if __name__ == "__main__":
    sys.exit(main())