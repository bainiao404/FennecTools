#!/usr/bin/env python3
"""Android module/package architecture guard for FennecTools.

Checks:
  1. Gradle module graph: app -> feature/core, feature -> core, core -> core only.
  2. No dependency cycles.
  3. Kotlin package declarations match the source directory below src/main/kotlin.

Run from the repository root or from android/:
    python -I android/tools/check_architecture.py
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

INCLUDE_RE = re.compile(r'"(:[A-Za-z0-9_.:-]+)"')
DEP_RE = re.compile(
    r"\b(implementation|api|compileOnly|runtimeOnly)\s*\(\s*project\(\s*\"(:[^\"]+)\"",
)
PACKAGE_RE = re.compile(r"^\s*package\s+([A-Za-z0-9_.]+)\s*$", re.MULTILINE)
TEST_CONFIGS = ("testImplementation", "androidTestImplementation", "debugImplementation")


def module_kind(module: str) -> str:
    if module == ":app":
        return "app"
    if module.startswith(":feature:"):
        return "feature"
    if module.startswith(":core:"):
        return "core"
    return "other"


def module_dir(module: str) -> Path:
    return Path(*module.lstrip(":").split(":"))


def read_modules(root: Path) -> list[str]:
    settings = (root / "settings.gradle.kts").read_text(encoding="utf-8")
    match = re.search(r"include\((.*?)\)", settings, re.DOTALL)
    if not match:
        raise SystemExit("check_architecture: cannot find include(...) in settings.gradle.kts")
    return sorted(set(INCLUDE_RE.findall(match.group(1))))


def read_edges(root: Path, modules: list[str]) -> tuple[dict[str, set[str]], dict[str, set[str]]]:
    main: dict[str, set[str]] = {m: set() for m in modules}
    tests: dict[str, set[str]] = {m: set() for m in modules}
    for module in modules:
        build_file = root / module_dir(module) / "build.gradle.kts"
        if not build_file.exists():
            continue
        for line in build_file.read_text(encoding="utf-8").splitlines():
            dep = DEP_RE.search(line)
            if dep:
                target = dep.group(2)
                if target in main:
                    main[module].add(target)
                continue
            for config in TEST_CONFIGS:
                if config in line:
                    for target in INCLUDE_RE.findall(line):
                        if target in tests:
                            tests[module].add(target)
    return main, tests


def cycle_path(graph: dict[str, set[str]]) -> list[str] | None:
    state: dict[str, int] = {}
    stack: list[str] = []

    def visit(node: str) -> list[str] | None:
        state[node] = 1
        stack.append(node)
        for nxt in sorted(graph.get(node, ())):
            if state.get(nxt, 0) == 1:
                start = stack.index(nxt)
                return stack[start:] + [nxt]
            if state.get(nxt, 0) == 0:
                found = visit(nxt)
                if found:
                    return found
        stack.pop()
        state[node] = 2
        return None

    for node in sorted(graph):
        if state.get(node, 0) == 0:
            found = visit(node)
            if found:
                return found
    return None


def check_graph(root: Path) -> int:
    modules = read_modules(root)
    main, tests = read_edges(root, modules)
    violations: list[str] = []
    notes: list[str] = []

    for module in modules:
        kind = module_kind(module)
        for target in sorted(main[module]):
            target_kind = module_kind(target)
            if kind == "app":
                continue
            if kind == "feature" and target_kind != "core":
                violations.append(f"{module} -> {target}: feature modules may only depend on :core:*")
            elif kind == "core" and target_kind != "core":
                violations.append(f"{module} -> {target}: core modules may only depend on :core:*")
        if kind == "feature":
            for target in sorted(tests[module]):
                if module_kind(target) == "feature":
                    notes.append(f"{module} -> {target}: test-only cross-feature dependency")

    found_cycle = cycle_path(main)
    if found_cycle:
        violations.append("dependency cycle: " + " -> ".join(found_cycle))

    for item in notes:
        print(f"[architecture] note: {item}")
    if violations:
        print(f"[architecture] {len(violations)} violation(s):")
        for item in violations:
            print(f"  - {item}")
        return 1
    print(f"[architecture] OK: {len(modules)} modules, no forbidden main edges/cycles")
    return 0


def check_packages(root: Path) -> int:
    violations: list[str] = []
    for kotlin_root in sorted(root.glob("*/src/main/kotlin")) + sorted(
        root.glob("*/*/src/main/kotlin")
    ):
        for path in kotlin_root.rglob("*.kt"):
            text = path.read_text(encoding="utf-8", errors="ignore")
            match = PACKAGE_RE.search(text)
            if not match:
                violations.append(f"{path.relative_to(root)}: missing package declaration")
                continue
            expected = path.parent.relative_to(kotlin_root).as_posix().replace("/", ".")
            actual = match.group(1)
            if actual != expected:
                violations.append(
                    f"{path.relative_to(root)}: package '{actual}' does not match directory '{expected}'"
                )
    if violations:
        print(f"[architecture] {len(violations)} package violation(s):")
        for item in violations:
            print(f"  - {item}")
        return 1
    print("[architecture] OK: Kotlin package declarations match source paths")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--root",
        type=Path,
        default=Path(__file__).resolve().parents[1],
        help="android/ root (default: parent of tools/)",
    )
    parser.add_argument("--skip-packages", action="store_true")
    args = parser.parse_args()
    root = args.root.resolve()
    if not (root / "settings.gradle.kts").exists():
        print(f"[architecture] not an Android project root: {root}")
        return 2
    rc = check_graph(root)
    if not args.skip_packages:
        rc |= check_packages(root)
    return rc


if __name__ == "__main__":
    sys.exit(main())