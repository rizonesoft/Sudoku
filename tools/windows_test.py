"""Launch Sudoku Windows tests through the SDK selected by app_build or sdk.json."""

import functools
import os
import runpy
import shutil
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
# Windows and WSL always have it. GitHub's Linux has not, and its Windows runs these tests beside it.
needs_windows = unittest.skipUnless(
    os.name == "nt" or shutil.which("wslpath"), "starts a program of Windows"
)


@functools.cache
def launcher():
    if sdk := os.environ.get("IMPOSSIBLE_SDK_DIR"):
        folder = Path(sdk)
    else:
        # The standalone frame checker has no build environment.
        repo = Path(os.environ.get("IMPOSSIBLE_SDK_REPO", ROOT.parent / "SDK"))
        sys.path.insert(0, str(repo / "tools"))
        try:
            import app_build
        finally:
            sys.path.pop(0)
        folder = app_build.sdk_at(app_build.pinned(ROOT))
    return runpy.run_path(str(folder / "tools/private_desktop.py"))


@functools.cache
def windows_python():
    if os.name == "nt":
        return sys.executable
    if python := shutil.which("python.exe"):
        return python

    # WSL can have Windows PATH import disabled.
    def wsl(path):
        return subprocess.check_output(["wslpath", "-u", path], text=True).strip()

    where = shutil.which("where.exe") or wsl(r"C:\Windows\System32\where.exe")
    return wsl(
        subprocess.check_output([where, "python.exe"], text=True).splitlines()[0]
    )


def run_windows(command, **options):
    sdk = launcher()
    env = os.environ.copy()
    if os.name != "nt":
        # The SDK's WSL bridge invokes python.exe by name.
        env["PATH"] = str(Path(windows_python()).parent) + os.pathsep + env["PATH"]
    return sdk["run"](command, env=env, force_private=True, **options)


@functools.cache
def capture_root():
    """The SDK publishes atomically on a local Windows drive, never a WSL UNC path."""
    if os.name == "nt":
        return None
    result = run_windows(
        [windows_python(), "-I", "-c", "import tempfile; print(tempfile.gettempdir())"],
        check=True,
        capture_output=True,
        text=True,
        timeout=15,
    )
    return Path(
        subprocess.check_output(
            ["wslpath", "-u", result.stdout.strip()], text=True, timeout=5
        ).strip()
    )
