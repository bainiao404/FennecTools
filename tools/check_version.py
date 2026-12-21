#!/usr/bin/env python3
"""Verify that FennecTools version metadata comes from the root VERSION file.

Checks the Android Gradle script, PC CMake project, generated resource/manifest
templates and the packaging script. Fails when a second hardcoded version can
silently drift from VERSION.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

SEMVER_RE = re.compile(r"^\d+\.\d+\.\d+$")


def read_version(root: Path) -> str:
    path = root / "VERSION"
    if not path.exists():
        raise SystemExit("check_version: missing VERSION")
    version = path.read_text(encoding="utf-8").strip()
    if not SEMVER_RE.match(version):
        raise SystemExit(f"check_version: invalid VERSION '{version}'")
    return version


def require(path: Path, pattern: str, description: str, errors: list[str]) -> None:
    text = path.read_text(encoding="utf-8", errors="ignore")
    if not re.search(pattern, text, re.MULTILINE):
        errors.append(f"{path}: {description}")


def forbid(path: Path, pattern: str, description: str, errors: list[str]) -> None:
    text = path.read_text(encoding="utf-8", errors="ignore")
    match = re.search(pattern, text, re.MULTILINE)
    if match:
        errors.append(f"{path}: {description} (found '{match.group(0).strip()}')")


def check(root: Path, version: str) -> list[str]:
    errors: list[str] = []
    android = root / "android/app/build.gradle.kts"
    require(android, r'rootProject\.file\("\.\./VERSION"\)', "must read ../VERSION", errors)
    require(android, r"versionName\s*=\s*fennecVersion", "must set versionName from VERSION", errors)
    require(android, r"versionCode\s*=\s*fennecVersionCode", "must derive versionCode from VERSION", errors)
    forbid(android, r'versionName\s*=\s*"\d+\.\d+\.\d+"', "hardcoded versionName", errors)

    cmake = root / "pc/CMakeLists.txt"
    require(cmake, r'file\(STRINGS.*VERSION.*FENNEC_VERSION', "must read root VERSION", errors)
    require(cmake, r"project\([^)]*VERSION\s+\$\{FENNEC_VERSION\}", "project() must use VERSION", errors)
    forbid(cmake, r"project\([^)]*VERSION\s+\d+\.\d+\.\d+", "hardcoded project version", errors)

    for name in ("agent.rc.in", "app.manifest.in"):
        path = root / "pc/fennec_ui" / name
        require(path, r"@FENNEC_VERSION_[A-Z]+@", "must contain a version placeholder", errors)
        forbid(path, r"(?<![\d.])0\.\d+\.\d+(?:\.\d+)?(?![\d.])", "hardcoded product version", errors)

    package = root / "pc/package.bat"
    require(package, r"VERSION", "must read VERSION", errors)
    forbid(package, r"\b0\.\d+\.\d+-win64\.zip\b", "hardcoded package version", errors)

    for source in ("pc/fennec_ui/shell/main.cpp", "pc/fennec_cli/main.cpp"):
        path = root / source
        require(path, r"#error.*FENNEC_APP_VERSION", "must fail when CMake version is missing", errors)
        forbid(path, r'#define\s+FENNEC_APP_VERSION\s+"', "hardcoded fallback version", errors)

    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    args = parser.parse_args()
    root = args.root.resolve()
    version = read_version(root)
    errors = check(root, version)
    if errors:
        print(f"[version] FAILED for {version}:")
        for item in errors:
            print(f"  - {item}")
        return 1
    print(f"[version] OK: all metadata derives from VERSION {version}")
    return 0


if __name__ == "__main__":
    sys.exit(main())