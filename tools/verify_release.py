#!/usr/bin/env python3
"""Verify a HailCat release before publishing.

Read-only: this script never writes, builds, or deletes anything. It reads the
working tree, the PlatformIO build outputs, and git's ignore rules, and nothing
else. Safe to run at any point, including in CI.

Usage:
    python3 tools/verify_release.py            # verify the version in the source
    python3 tools/verify_release.py 0.2.0      # verify an explicit version
    python3 tools/verify_release.py --quiet    # print only FAIL and WARN lines

Passing an explicit version is the stronger check: the build tooling derives its
expectation from src/cyd_config.h, so a verifier that reads the same file cannot
detect a mismatch between the two. Without an argument the version is read from
the source and reported as self-referential.

Exit codes: 0 = no failures, 1 = at least one failure, 2 = bad usage or input.
Warnings never affect the exit code.
"""

import argparse
import hashlib
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# Keep in sync with RELEASE_NAMES in tools/make_flash_package.py.
# Do not import from that module: it calls Import("env") at module level, which
# only exists inside SCons, so importing it from here fails.
BOARDS = [
    ("esp32-cyd",     "HailCat-CYD"),
    ("esp32-cyd-hat", "HailCat-CYD-HAT"),
    ("esp32-e32r28t", "HailCat-E32R28T"),
    ("esp32-e32r35t", "HailCat-E32R35T"),
]

# The five locations tools/bump_version.py manages: same patterns, same order.
# The third field is the expected form (the Wigle CSV field stays bare).
VERSION_LOCATIONS = [
    ("src/cyd_config.h",           r'#define FW_VERSION "(v?\d+\.\d+\.\d+)"',        True),
    ("README.md",                  r'Version \*\*(v?\d+\.\d+\.\d+)\*\* \(HailCat\)', True),
    ("README.md",                  r'HailCat (v?\d+\.\d+\.\d+)',                     True),
    ("src/wifi/deauth_detect.cpp", r'// HailCat (v?\d+\.\d+\.\d+) UPGRADE',          True),
    ("src/recon/wardriving.cpp",   r'release=(v?\d+\.\d+\.\d+)',                     False),
]

UPSTREAM_BASE = "v3.4.0"

# v-tokens that are legitimately not this fork's version, with their context.
# Everything else must be the target version, so a bump that misses a location
# is still caught.
#   v3.4.0  upstream HaleHound-CYD base (FW_UPSTREAM_BASE, main.ino changelog, README)
#   v2.5.0  upstream history range quoted in the README
#   v2.7.0  upstream HaleHound release note in a source comment
#   v1.0.4  Nordic bluetooth-numbers-database version (third-party data)
ALLOWED_V_TOKENS = {UPSTREAM_BASE, "v2.5.0", "v2.7.0", "v1.0.4"}

PACKAGE_DIR = ROOT / "flash_package"
INSTRUCTIONS = ROOT / "FLASH_INSTRUCTIONS.txt"
APP_OFFSET = 0x10000
ESP_IMAGE_MAGIC = 0xE9
REF_BOOTLOADER_SIZE = 17_536
REF_PARTITIONS_SIZE = 3_072

PASS, FAIL, WARN = "PASS", "FAIL", "WARN"
RUN_ALL_FIX = "run `pio run -t all`"

_bytes_cache = {}


def read_bytes(path):
    """Read a file once per run; returns None when it is missing or unreadable."""
    key = str(path)
    if key not in _bytes_cache:
        try:
            _bytes_cache[key] = path.read_bytes()
        except OSError:
            _bytes_cache[key] = None
    return _bytes_cache[key]


def sha256(data):
    return hashlib.sha256(data).hexdigest()


class Report:
    """Collects one row per check and prints them in order."""

    def __init__(self):
        self.rows = []

    def add(self, code, status, message, details=(), fix=None):
        self.rows.append((code, status, message, list(details), fix))

    def emit(self, quiet):
        for code, status, message, details, fix in self.rows:
            if status == PASS and quiet:
                continue
            print(f"[{status}] {code:<3} {message}")
            for detail in details:
                print(f"       {detail}")
            if status == FAIL and fix:
                print(f"       fix: {fix}")
        passed = sum(1 for r in self.rows if r[1] == PASS)
        failed = sum(1 for r in self.rows if r[1] == FAIL)
        warned = sum(1 for r in self.rows if r[1] == WARN)
        print()
        print(
            f"{passed} passed, {failed} failed, "
            f"{warned} warning{'s' if warned != 1 else ''}"
        )
        return failed


# ── C1 — version consistency across the 5 managed locations ────────────────

def check_version_locations(target, report):
    details = []
    for rel, pattern, wants_v in VERSION_LOCATIONS:
        expected = f"v{target}" if wants_v else target
        path = ROOT / rel
        data = read_bytes(path)
        if data is None:
            details.append(f"{rel}: file not found")
            continue
        found = re.findall(pattern, data.decode("utf-8", "replace"))
        if not found:
            details.append(f"{rel}: no match for /{pattern}/ — was the line edited?")
        elif len(found) > 1:
            details.append(f"{rel}: pattern matches {len(found)} times: {found}")
        elif found[0] != expected:
            details.append(f"{rel}: found {found[0]!r}, expected {expected!r}")

    config = read_bytes(ROOT / "src/cyd_config.h")
    text = config.decode("utf-8", "replace") if config else ""
    base = re.search(r'FW_UPSTREAM_BASE\s+"([^"]+)"', text)
    if not base:
        details.append('src/cyd_config.h: FW_UPSTREAM_BASE not found')
    elif UPSTREAM_BASE not in base.group(1):
        details.append(
            f"src/cyd_config.h: FW_UPSTREAM_BASE is {base.group(1)!r}, "
            f"expected it to still read {UPSTREAM_BASE!r}"
        )

    if details:
        report.add("C1", FAIL, "version inconsistent across the 5 managed locations",
                   details, "run `python3 tools/bump_version.py <version>` and rebuild")
    else:
        report.add("C1", PASS,
                   f"version consistent across 5 locations (v{target}); "
                   f"upstream base still {UPSTREAM_BASE}")


# ── C2 — no stale version anywhere in tracked files ────────────────────────

def check_stale_versions(target, report):
    allowed = ALLOWED_V_TOKENS | {f"v{target}"}
    token = re.compile(r'v\d+\.\d+\.\d+')
    files = [ROOT / "README.md", INSTRUCTIONS]
    files += sorted(p for p in (ROOT / "src").rglob("*") if p.is_file())

    details = []
    for path in files:
        data = read_bytes(path)
        if data is None:
            continue
        try:
            text = data.decode("utf-8")
        except UnicodeDecodeError:
            continue                        # not a source file
        for lineno, line in enumerate(text.splitlines(), 1):
            for found in token.findall(line):
                if found not in allowed:
                    rel = path.relative_to(ROOT)
                    details.append(f"{rel}:{lineno}: {found}")

    if details:
        report.add("C2", FAIL,
                   f"{len(details)} stale version token(s) that are not v{target}",
                   details, "run `python3 tools/bump_version.py <version>` and rebuild")
    else:
        report.add("C2", PASS,
                   f"no stale version tokens outside v{target} and the upstream/history ones")


# ── C3 — all 8 artifacts present, nothing stale ────────────────────────────

def expected_artifacts(target):
    names = {"bootloader.bin", "partitions.bin"}
    for _, stem in BOARDS:
        names.add(f"{stem}-v{target}.bin")
        names.add(f"{stem}-v{target}-FULL.bin")
    return names


def check_artifact_set(target, report):
    expected = expected_artifacts(target)
    try:
        present = {p.name for p in PACKAGE_DIR.iterdir() if p.is_file()}
    except OSError:
        report.add("C3", FAIL, f"cannot read {PACKAGE_DIR.relative_to(ROOT)}/",
                   [], RUN_ALL_FIX)
        return

    missing = sorted(expected - present)
    unexpected_bins = sorted(n for n in present - expected if n.endswith(".bin"))
    unexpected_other = sorted(n for n in present - expected if not n.endswith(".bin"))

    details = [f"missing: {n}" for n in missing]
    for name in unexpected_bins:
        other = re.search(r'-v(\d+\.\d+\.\d+)', name)
        why = f"version v{other.group(1)}" if other else "not a release artifact name"
        details.append(f"unexpected: {name} ({why})")
    for name in unexpected_other:
        details.append(f"unexpected non-.bin file: {name}")

    if missing or unexpected_bins:
        summary = []
        if missing:
            summary.append(f"{len(missing)} missing artifact(s)")
        if unexpected_bins:
            summary.append(f"{len(unexpected_bins)} unexpected .bin file(s)")
        report.add("C3", FAIL, "flash_package/ does not hold the expected 8 + 2 files: "
                   + ", ".join(summary), details, RUN_ALL_FIX)
    elif unexpected_other:
        report.add("C3", WARN, "artifact set complete, but flash_package/ holds "
                   "unexpected non-.bin file(s)", details)
    else:
        report.add("C3", PASS, f"all 8 artifacts for v{target} present, plus the 2 shared files")


# ── C4 — plain artifacts match their builds ────────────────────────────────

def build_bin(env):
    return ROOT / ".pio" / "build" / env / "firmware.bin"


def check_hashes(target, report):
    details = []
    for env, stem in BOARDS:
        artifact = PACKAGE_DIR / f"{stem}-v{target}.bin"
        built = build_bin(env)
        got, want = read_bytes(artifact), read_bytes(built)
        if got is None:
            details.append(f"{stem}: {artifact.relative_to(ROOT)} is missing")
            continue
        if want is None:
            details.append(f"{stem}: .pio/build/{env}/firmware.bin is missing")
            continue
        if got != want:
            details.append(
                f"{stem}: mismatch — artifact {len(got):,} bytes sha256 {sha256(got)[:16]}…, "
                f"build {len(want):,} bytes sha256 {sha256(want)[:16]}…"
            )
    if details:
        report.add("C4", FAIL, "plain artifacts do not match their builds",
                   details, RUN_ALL_FIX)
    else:
        report.add("C4", PASS, "each plain .bin is byte-identical to its firmware.bin (sha256)")


# ── C5 — merged images embed the current firmware at 0x10000 ───────────────

def check_embedded_firmware(target, report):
    details = []
    for _, stem in BOARDS:
        full = read_bytes(PACKAGE_DIR / f"{stem}-v{target}-FULL.bin")
        plain = read_bytes(PACKAGE_DIR / f"{stem}-v{target}.bin")
        if full is None:
            details.append(f"{stem}: {stem}-v{target}-FULL.bin is missing")
            continue
        if plain is None:
            details.append(f"{stem}: {stem}-v{target}.bin is missing")
            continue
        if full[APP_OFFSET:] != plain:
            details.append(
                f"{stem}: bytes at 0x10000 do not match the plain artifact "
                f"({max(0, len(full) - APP_OFFSET):,} vs {len(plain):,} bytes)"
            )
    if details:
        report.add("C5", FAIL, "merged images do not embed the current firmware at 0x10000",
                   details, RUN_ALL_FIX)
    else:
        report.add("C5", PASS, "each -FULL.bin embeds its plain firmware at 0x10000")


# ── C6 — merged image structure ────────────────────────────────────────────

def check_merge_structure(target, report):
    details = []
    for _, stem in BOARDS:
        name = f"{stem}-v{target}-FULL.bin"
        full = read_bytes(PACKAGE_DIR / name)
        if full is None:
            details.append(f"{stem}: {name} is missing")
            continue
        plain = read_bytes(PACKAGE_DIR / f"{stem}-v{target}.bin")
        problems = []
        if len(full) <= APP_OFFSET:
            problems.append(f"size {len(full):,} is too small to hold a firmware at 0x10000")
        else:
            if full[0] != 0xFF:
                problems.append(f"offset 0 is 0x{full[0]:02X}, expected 0xFF")
            if full[APP_OFFSET] != ESP_IMAGE_MAGIC:
                problems.append(
                    f"offset 0x10000 is 0x{full[APP_OFFSET]:02X}, expected 0xE9"
                )
        if plain is not None and len(full) < APP_OFFSET + len(plain):
            problems.append(
                f"size {len(full):,} < 0x10000 + {len(plain):,} = {APP_OFFSET + len(plain):,}"
            )
        details.extend(f"{stem}: {p}" for p in problems)
    if details:
        report.add("C6", FAIL, "merged image structure is wrong", details, RUN_ALL_FIX)
    else:
        report.add("C6", PASS, "merged images start 0xFF, carry 0xE9 at 0x10000, size fits")


# ── C7 — shared boot files intact ──────────────────────────────────────────

def check_shared_files(report):
    details = []
    sizes = {}
    for name, reference in (("bootloader.bin", REF_BOOTLOADER_SIZE),
                            ("partitions.bin", REF_PARTITIONS_SIZE)):
        data = read_bytes(PACKAGE_DIR / name)
        if data is None:
            details.append(f"{name}: missing")
            continue
        if not data:
            details.append(f"{name}: empty")
            continue
        sizes[name] = len(data)
        if len(data) != reference:
            details.append(f"{name}: {len(data):,} bytes (reference {reference:,})")

    missing = [d for d in details if "missing" in d or "empty" in d]
    if missing:
        report.add("C7", FAIL, "shared boot files are missing or empty",
                   details, "rebuild with `pio run -t all` — flash_package/ is "
                            "gitignored, git cannot restore them")
    elif details:
        report.add("C7", WARN, "shared boot files present, but a size differs from the "
                   "reference", details + ["a different bootloader is normal across "
                                           "PlatformIO versions"])
    else:
        report.add("C7", PASS, f"bootloader.bin {sizes['bootloader.bin']:,} bytes, "
                   f"partitions.bin {sizes['partitions.bin']:,} bytes, both non-empty")


# ── C8 — FLASH_INSTRUCTIONS.txt is current and tracked ─────────────────────

def check_instructions(target, report):
    problems = []
    tracking = "ok"                 # "ok" | "ignored" | "unknown"
    data = read_bytes(INSTRUCTIONS)
    if data is None:
        report.add("C8", FAIL, "FLASH_INSTRUCTIONS.txt is missing from the repository root",
                   ["it must be at the root, not in flash_package/"], RUN_ALL_FIX)
        return

    text = data.decode("ascii", "replace")
    if f"v{target}" not in text:
        problems.append(f"does not contain the target version v{target}")
    full_name = f"{BOARDS[0][1]}-v{target}-FULL.bin"
    if full_name not in text:
        problems.append(f"does not name an artifact, e.g. {full_name}")

    bad = next(((i, b) for i, b in enumerate(data) if b != 0x0A and not 0x20 <= b <= 0x7E), None)
    if bad:
        offset, byte = bad
        line = data[:offset].count(b"\n") + 1
        problems.append(f"not pure ASCII: byte 0x{byte:02X} at offset {offset:,} (line {line})")

    try:
        result = subprocess.run(
            ["git", "check-ignore", "-v", INSTRUCTIONS.name],
            cwd=ROOT, capture_output=True, text=True,
        )
    except OSError:
        result = None
    if result is None or result.returncode not in (0, 1):
        tracking = "unknown"
    elif result.returncode == 0:
        tracking = "ignored"
        problems.append(f"is gitignored: {result.stdout.strip()}")

    if problems:
        report.add("C8", FAIL, "FLASH_INSTRUCTIONS.txt is not current or not tracked",
                   problems,
                   "fix the .gitignore pattern, then `git add FLASH_INSTRUCTIONS.txt`"
                   if tracking == "ignored" else RUN_ALL_FIX)
    elif tracking == "unknown":
        report.add("C8", WARN, "FLASH_INSTRUCTIONS.txt looks current, but git could not "
                   "confirm it is not ignored", [f"`git check-ignore {INSTRUCTIONS.name}` "
                                                 f"did not run"])
    else:
        report.add("C8", PASS, f"FLASH_INSTRUCTIONS.txt is current for v{target}, "
                   f"pure ASCII, and not gitignored")


# ── C9 — firmware identity reached the binary ──────────────────────────────

def check_identity(target, report):
    details = []
    warned = []
    for env, stem in BOARDS:
        elf = ROOT / ".pio" / "build" / env / "firmware.elf"
        wanted = f"{stem} v{target}"
        if not elf.is_file():
            if build_bin(env).is_file():
                warned.append(f"{stem}: no firmware.elf — could not check (strings on a "
                              f"stripped .bin is not reliable)")
            else:
                warned.append(f"{stem}: no build output at all")
            continue
        try:
            result = subprocess.run(["strings", str(elf)],
                                    capture_output=True, text=True)
            found = wanted in result.stdout
        except OSError:
            found = wanted.encode() in read_bytes(elf)      # fallback: raw scan
        if not found:
            details.append(f"{stem}: {wanted!r} not found in firmware.elf")
    if details:
        report.add("C9", FAIL, "firmware identity string is missing from the build",
                   details + warned, RUN_ALL_FIX)
    elif warned:
        report.add("C9", WARN, "identity string could not be checked for every board",
                   warned)
    else:
        report.add("C9", PASS, "every .elf carries its 'HailCat-<BOARD> v<version>' string")


# ── C10 — build freshness ─────────────────────────────────────────────────

def check_freshness(report):
    config = ROOT / "src" / "cyd_config.h"
    try:
        config_mtime = config.stat().st_mtime
    except OSError:
        report.add("C10", FAIL, "cannot stat src/cyd_config.h", [], None)
        return

    details = []
    warned = False
    for env, stem in BOARDS:
        built = build_bin(env)
        try:
            built_mtime = built.stat().st_mtime
        except OSError:
            details.append(f"{stem}: no .pio/build/{env}/firmware.bin")
            warned = True
            continue
        if built_mtime < config_mtime:
            details.append(f"{stem}: firmware.bin is older than src/cyd_config.h — "
                           f"the artifacts may be stale")
            warned = True
    if warned:
        report.add("C10", WARN, "at least one build output is older than src/cyd_config.h",
                   details, RUN_ALL_FIX)
    else:
        report.add("C10", PASS, "every firmware.bin is newer than src/cyd_config.h")


# ── main ───────────────────────────────────────────────────────────────────

def parse_version(raw):
    """Accept 0.2.0 or v0.2.0; return the bare X.Y.Z form or None."""
    stripped = raw.strip()
    if stripped[:1] in ("v", "V"):
        stripped = stripped[1:]
    if not re.fullmatch(r"\d+\.\d+\.\d+", stripped):
        return None
    return stripped


def resolve_version(explicit):
    config = ROOT / "src" / "cyd_config.h"
    data = read_bytes(config)
    if data is None:
        sys.exit(f"error: cannot read {config}")
    found = re.search(r'#define FW_VERSION "(v?\d+\.\d+\.\d+)"',
                      data.decode("utf-8", "replace"))
    if not found:
        sys.exit('error: no `#define FW_VERSION "vX.Y.Z"` in src/cyd_config.h')
    if explicit is None:
        target = parse_version(found.group(1))
        print(f"verifying v{target} read from src/cyd_config.h — self-referential; "
              f"pass the version explicitly to check against a different one")
    else:
        target = explicit
        source = parse_version(found.group(1))
        note = "matches the source" if source == target else f"source says v{source}"
        print(f"verifying v{target} (explicit argument; {note})")
    return target


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="Verify a HailCat release before publishing (read-only).",
    )
    parser.add_argument("version", nargs="?",
                        help="version to verify, e.g. 0.2.0 or v0.2.0 "
                             "(default: FW_VERSION from src/cyd_config.h)")
    parser.add_argument("-q", "--quiet", action="store_true",
                        help="print only FAIL and WARN lines")
    args = parser.parse_args(argv)

    if args.version is not None and parse_version(args.version) is None:
        parser.exit(2, f"error: invalid version {args.version!r} — expected X.Y.Z "
                       f"or vX.Y.Z (e.g. 0.2.0)\n")

    target = resolve_version(parse_version(args.version) if args.version else None)

    report = Report()
    check_version_locations(target, report)      # C1
    check_stale_versions(target, report)         # C2
    check_artifact_set(target, report)           # C3
    check_hashes(target, report)                 # C4
    check_embedded_firmware(target, report)      # C5
    check_merge_structure(target, report)        # C6
    check_shared_files(report)                   # C7
    check_instructions(target, report)           # C8
    check_identity(target, report)               # C9
    check_freshness(report)                      # C10

    failed = report.emit(args.quiet)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
