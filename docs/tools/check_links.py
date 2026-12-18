#!/usr/bin/env python3
"""Check relative Markdown links in the SimpleTouch repository.

Rules:
  * only repository-relative links are validated; http(s)/mailto/anchor links are skipped
  * links pointing into the ignored local archive `_dev/` are rejected (not portable)
  * fenced code blocks and inline code are ignored
  * the default scan covers tracked Markdown; `--all` also includes untracked files

Usage:
    python -I docs/tools/check_links.py
    python -I docs/tools/check_links.py --all
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path
from urllib.parse import unquote, urlsplit

FENCE_RE = re.compile(r"^```.*?^```", re.MULTILINE | re.DOTALL)
INLINE_CODE_RE = re.compile(r"`[^`\n]*`")
LINK_RE = re.compile(r"!?\[[^\]]*]\(\s*<?([^)\s>]+)>?(?:\s+\"[^\"]*\")?\s*\)")
SKIP_SCHEMES = ("http://", "https://", "mailto:", "tel:", "data:")


def tracked_markdown(root: Path, include_untracked: bool) -> list[Path]:
    def git(*args: str) -> list[str]:
        out = subprocess.run(
            ["git", "-C", str(root), *args],
            check=True,
            capture_output=True,
            text=True,
            encoding="utf-8",
        ).stdout
        return [line for line in out.splitlines() if line.strip()]

    names = git("ls-files", "--", "*.md")
    if include_untracked:
        names += git("ls-files", "--others", "--exclude-standard", "--", "*.md")
    return [root / name for name in sorted(set(names))]


def strip_code(text: str) -> str:
    return INLINE_CODE_RE.sub("", FENCE_RE.sub("", text))


def check_file(path: Path, root: Path) -> list[tuple[int, str, str]]:
    problems: list[tuple[int, str, str]] = []
    text = strip_code(path.read_text(encoding="utf-8", errors="replace"))
    for lineno, line in enumerate(text.splitlines(), 1):
        for match in LINK_RE.finditer(line):
            raw = match.group(1).strip()
            target = raw.split("#", 1)[0].split("?", 1)[0]
            if not target or target.startswith(SKIP_SCHEMES) or target.startswith("//"):
                continue
            if "/_dev/" in target or target.startswith("_dev/"):
                problems.append((lineno, raw, "link into ignored _dev archive"))
                continue
            clean = unquote(target)
            resolved = (root / clean.lstrip("/")) if clean.startswith("/") else (path.parent / clean)
            if not resolved.exists():
                problems.append((lineno, raw, "missing target"))
    return problems


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--all",
        action="store_true",
        help="also scan untracked Markdown files",
    )
    parser.add_argument(
        "--root",
        type=Path,
        default=Path(__file__).resolve().parents[2],
        help="repository root (default: parent of docs/tools/)",
    )
    args = parser.parse_args()
    root = args.root.resolve()

    files = tracked_markdown(root, args.all)
    broken = 0
    for path in files:
        if not path.exists():
            print(f"[links] missing file: {path.relative_to(root).as_posix()}")
            broken += 1
            continue
        for lineno, target, reason in check_file(path, root):
            print(f"[links] {path.relative_to(root).as_posix()}:{lineno}: {target} ({reason})")
            broken += 1

    print(f"[links] scanned {len(files)} Markdown file(s); {broken} problem(s)")
    return 1 if broken else 0


if __name__ == "__main__":
    sys.exit(main())