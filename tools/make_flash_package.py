"""
Post-build hook: refresh flash_package/ when firmware.bin is regenerated.

Copies firmware.bin under the release name for this environment and builds
the merged single-file image (bootloader + partitions + boot_app0 + firmware)
using esptool's merge_bin.

Wired up via extra_scripts in platformio.ini.
"""

Import("env")  # noqa: F821  (provided by PlatformIO/SCons)

import os
import shutil
import subprocess

# ── Environment → release artifact basename ────────────────────────────────
RELEASE_NAMES = {
    "esp32-cyd": "HailCat-CYD",
    "esp32-cyd-hat": "HailCat-CYD-HAT",
    "esp32-e32r28t": "HailCat-E32R28T",
    "esp32-e32r35t": "HailCat-E32R35T",
}

# ── Flash offsets (must match huge_app.csv) ────────────────────────────────
OFF_BOOTLOADER = "0x1000"
OFF_PARTITIONS = "0x8000"
OFF_BOOT_APP0 = "0xe000"
OFF_FIRMWARE = "0x10000"


def _copy(src, dst_name, out_dir):
    if not os.path.isfile(src):
        print(f"[flash_package] MISSING: {src}")
        return False
    dst = os.path.join(out_dir, dst_name)
    shutil.copy2(src, dst)
    print(f"[flash_package] {dst_name}  ({os.path.getsize(dst):,} bytes)")
    return True


def package(env):
    env_name = env["PIOENV"]
    release = RELEASE_NAMES.get(env_name)
    if release is None:
        print(f"[flash_package] unknown env '{env_name}', skipping")
        return

    project_dir = env.subst("$PROJECT_DIR")
    build_dir = env.subst("$BUILD_DIR")
    pkg_dir = env.subst("$PROJECT_PACKAGES_DIR")
    out_dir = os.path.join(project_dir, "flash_package")

    firmware = os.path.join(build_dir, "firmware.bin")
    bootloader = os.path.join(build_dir, "bootloader.bin")
    partitions = os.path.join(build_dir, "partitions.bin")
    boot_app0 = os.path.join(
        pkg_dir, "framework-arduinoespressif32", "tools", "partitions", "boot_app0.bin"
    )

    os.makedirs(out_dir, exist_ok=True)

    # 1. Plain firmware under its release name
    ok = _copy(firmware, f"{release}.bin", out_dir)

    # 2. Shared boot files (identical across envs; last build wins).
    #    These may be absent on a firmware-only relink, so track success.
    ok &= _copy(bootloader, "bootloader.bin", out_dir)
    ok &= _copy(partitions, "partitions.bin", out_dir)

    # 3. Merged single-file image — only if every input is present.
    #    A partial rebuild can leave bootloader.bin/partitions.bin missing from
    #    BUILD_DIR, in which case the previously written copies in flash_package/
    #    are still valid and the -FULL variant is simply skipped this run.
    if not os.path.isfile(boot_app0):
        print("[flash_package] boot_app0.bin not found; skipping -FULL variant")
        return
    if not ok:
        print("[flash_package] inputs incomplete this run; "
              "skipping -FULL variant (existing one left untouched)")
        return

    esptool = os.path.join(pkg_dir, "tool-esptoolpy", "esptool.py")
    merged = os.path.join(out_dir, f"{release}-FULL.bin")
    cmd = [
        env.subst("$PYTHONEXE"),
        esptool,
        "--chip",
        "esp32",
        "merge_bin",
        "-o",
        merged,
        "--flash_mode",
        "dio",
        "--flash_freq",
        "40m",
        "--flash_size",
        "4MB",
        OFF_BOOTLOADER,
        bootloader,
        OFF_PARTITIONS,
        partitions,
        OFF_BOOT_APP0,
        boot_app0,
        OFF_FIRMWARE,
        firmware,
    ]
    result = subprocess.run(cmd, capture_output=True, text=True)
    if result.returncode == 0 and os.path.isfile(merged):
        print(
            f"[flash_package] {release}-FULL.bin  "
            f"({os.path.getsize(merged):,} bytes)"
        )
    else:
        print("[flash_package] merge_bin FAILED:")
        print(result.stdout)
        print(result.stderr)


# ── Register the packaging hook on the firmware binary target ──────────────
#
# Do NOT call package(env) at import time. PlatformIO executes extra_scripts at
# SCons configure time -- before compilation -- so an import-time call would
# package the PREVIOUS build's firmware.bin. AddPostAction attaches to the
# actual .bin target, so the hook runs after the binary is regenerated.
#
# "${PROGNAME}.bin" resolves to firmware.bin for this project.
env.AddPostAction(                       # noqa: F821
    "$BUILD_DIR/${PROGNAME}.bin",
    lambda *args, **kwargs: package(env),
)
