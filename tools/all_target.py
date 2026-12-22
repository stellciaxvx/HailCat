"""
Builds all targets build env and refreshes flash_package/

Usage:
    pio run -t all
"""

Import("env")  # noqa: F821

import subprocess
import sys

ENVS = ["esp32-cyd", "esp32-cyd-hat", "esp32-e32r28t", "esp32-e32r35t"]


def build_all(source, target, env):  # noqa: ARG001
    project_dir = env.subst("$PROJECT_DIR")
    pio_exe = env.subst("$PYTHONEXE")
    cmd = [pio_exe, "-m", "platformio", "run"]
    for e in ENVS:
        cmd += ["-e", e]

    print(f"[all] building {len(ENVS)} environments: {', '.join(ENVS)}")
    result = subprocess.run(cmd, cwd=project_dir)
    if result.returncode != 0:
        print("[all] build FAILED", file=sys.stderr)
        env.Exit(1)  # noqa: F821
    print("[all] all environments built; flash_package/ refreshed")


env.AddCustomTarget(  # noqa: F821
    name="all",
    dependencies=None,
    actions=[build_all],
    title="Build all environments",
    description="Build all four board targets and refresh flash_package/",
    always_build=True,
)
