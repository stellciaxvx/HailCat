#!/usr/bin/env python3
"""Bump the HailCat version string everywhere it appears.

Single source of truth: the FW_VERSION macro in src/cyd_config.h. Nothing else
stores the version, so the script reads the current value from there and rewrites
every location that mirrors it.

Usage:
    python3 tools/bump_version.py 0.2.0            set an explicit version
    python3 tools/bump_version.py 0.2.0 --dry-run  show the diff, write nothing
    python3 tools/bump_version.py --bump patch     increment patch/minor/major
    python3 tools/bump_version.py --show           print the current version

Runs on system Python 3; standard library only.
"""

from __future__ import annotations

import argparse
import difflib
import re
import sys
from pathlib import Path
from typing import NoReturn

REPO = Path(__file__).resolve().parent.parent

# (path, regex with exactly one capture group, format template)
#
# Group 1 must span the WHOLE version token, including any leading 'v', because the
# substitution replaces only that group. The template then renders the token in the
# form that location needs: 'v{v}' for C macros and README text, '{v}' for the bare
# form the Wigle CSV header requires (a 'v' there would break the machine-parsed field).
TARGETS = [
    ("src/cyd_config.h",           r'#define FW_VERSION "(v?\d+\.\d+\.\d+)"',        'v{v}'),
    ("README.md",                  r'Version \*\*(v?\d+\.\d+\.\d+)\*\* \(HailCat\)', 'v{v}'),
    ("README.md",                  r'HailCat (v?\d+\.\d+\.\d+)',                     'v{v}'),
    ("src/wifi/deauth_detect.cpp", r'// HailCat (v?\d+\.\d+\.\d+) UPGRADE',          'v{v}'),
    ("src/recon/wardriving.cpp",   r'release=(v?\d+\.\d+\.\d+)',                     '{v}'),
]

VERSION_ARG = re.compile(r'^v?(\d+)\.(\d+)\.(\d+)$')
FW_VERSION_LINE = re.compile(r'#define FW_VERSION "v(\d+)\.(\d+)\.(\d+)"')


def die(msg: str) -> NoReturn:
    print(f"error: {msg}", file=sys.stderr)
    sys.exit(1)


def read_current() -> tuple[int, int, int]:
    cfg = REPO / "src/cyd_config.h"
    if not cfg.is_file():
        die(f"{cfg} is missing; cannot read the current version")
    m = FW_VERSION_LINE.search(cfg.read_text())
    if not m:
        die('no \'#define FW_VERSION "vX.Y.Z"\' line found in src/cyd_config.h')
    return (int(m.group(1)), int(m.group(2)), int(m.group(3)))


def parse_target(raw: str) -> tuple[int, int, int]:
    m = VERSION_ARG.match(raw.strip())
    if not m:
        die(f"'{raw}' is not a valid version; expected X.Y.Z or vX.Y.Z")
    return (int(m.group(1)), int(m.group(2)), int(m.group(3)))


def increment(cur: tuple[int, int, int], part: str) -> tuple[int, int, int]:
    major, minor, patch = cur
    if part == "major":
        return (major + 1, 0, 0)
    if part == "minor":
        return (major, minor + 1, 0)
    return (major, minor, patch + 1)


def substitute(rx: re.Pattern[str], template: str, text: str, bare: str) -> tuple[str, int]:
    """Replace only the version captured in group 1, leaving the rest of the match intact."""
    replacement = template.format(v=bare)

    def repl(m: re.Match[str]) -> str:
        whole = m.group(0)
        head = whole[: m.start(1) - m.start(0)]
        tail = whole[m.end(1) - m.start(0):]
        return head + replacement + tail

    return rx.subn(repl, text)


def rewrite(new: tuple[int, int, int]) -> list[tuple[Path, str, str]]:
    """Apply every target; return [(path, old_text, new_text)] for files that changed."""
    bare = "%d.%d.%d" % new

    grouped: dict[str, list[tuple[str, str]]] = {}
    for rel, pattern, template in TARGETS:
        grouped.setdefault(rel, []).append((pattern, template))

    changed = []
    for rel, patterns in grouped.items():
        path = REPO / rel
        if not path.is_file():
            die(f"{rel} is missing (looked for {path})")
        text = path.read_text()
        updated = text
        for pattern, template in patterns:
            rx = re.compile(pattern)
            hits = rx.findall(updated)
            if not hits:
                die(f"version pattern not found in {rel}: {pattern}\n"
                    "       a location stopped matching, which is the drift this script exists to prevent")
            updated, n = substitute(rx, template, updated, bare)
            if n != len(hits):
                die(f"{rel}: replaced {n} of {len(hits)} matches for {pattern}")
        if updated != text:
            changed.append((path, text, updated))
    return changed


def main() -> int:
    ap = argparse.ArgumentParser(description="Update the HailCat version string everywhere it appears.")
    ap.add_argument("version", nargs="?", help="new version, X.Y.Z or vX.Y.Z")
    ap.add_argument("--bump", choices=("patch", "minor", "major"), help="increment the current version")
    ap.add_argument("--show", action="store_true", help="print the current version and exit")
    ap.add_argument("--dry-run", action="store_true", help="print a unified diff, write nothing")
    args = ap.parse_args()

    current = read_current()

    if args.show:
        print("current version: v%d.%d.%d (bare %d.%d.%d)" % (current + current))
        return 0

    if args.bump:
        if args.version:
            die("pass either an explicit version or --bump, not both")
        target = increment(current, args.bump)
    elif args.version:
        target = parse_target(args.version)
    else:
        ap.error("give a version (X.Y.Z) or --bump patch|minor|major, or use --show")

    if target == current:
        print("Already at v%d.%d.%d: nothing to update." % target)
        return 0

    changed = rewrite(target)
    old_s = "v%d.%d.%d" % current
    new_s = "v%d.%d.%d" % target

    if not changed:
        print("Already at %s: nothing to update." % new_s)
        return 0

    for path, old, new_text in changed:
        rel = path.relative_to(REPO)
        if args.dry_run:
            sys.stdout.writelines(
                difflib.unified_diff(
                    old.splitlines(True), new_text.splitlines(True),
                    fromfile=str(rel), tofile=str(rel),
                )
            )
        else:
            path.write_text(new_text)
            print(f"  updated {rel}")

    verb = "would update" if args.dry_run else "updated"
    print(f"\n{verb} {len(changed)} file(s): {old_s} -> {new_s}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
