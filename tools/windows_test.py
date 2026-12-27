"""Launch Sudoku Windows tests through the SDK selected by app_build or sdk.json."""

import functools
import hashlib
import os
import re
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
    env = (options.pop("env", None) or os.environ).copy()
    if os.name != "nt":
        # The SDK's WSL bridge invokes python.exe by name.
        env["PATH"] = str(Path(windows_python()).parent) + os.pathsep + env.get("PATH", "")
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


def sdk_parts():
    """The SDK's own list of its tools, by name, and the module that knows where each is."""
    previous = sys.dont_write_bytecode
    sys.dont_write_bytecode = True  # The SDK archive is verified byte for byte.
    sys.path.insert(0, str(Path(launcher()["__file__"]).parent))
    try:
        import bootstrap
    finally:
        sys.path.pop(0)
        sys.dont_write_bytecode = previous
    return bootstrap, {
        p["name"]: p for p in bootstrap.components() + bootstrap.sources()
    }


def released(program, build=None):
    """Nothing when this is the Sudoku.exe that the build linked last from the files as they are, or else what is wrong."""
    program = Path(program)
    if program.name != "Sudoku.exe":
        return f"{program} is not Sudoku.exe"
    if not program.is_file():
        return f"{program} is not there: build it first"
    build_dir = (
        Path(build)
        if build is not None
        else Path(
            os.environ.get(
                "IMPOSSIBLE_BUILD",
                ROOT / "build" / ("windows" if os.name == "nt" else "linux"),
            )
        )
    )
    said = build_dir / "Sudoku.sha256"
    raw = said.read_text(encoding="utf-8").strip() if said.is_file() else ""
    match = re.fullmatch(r"([0-9a-f]{64})  Sudoku\.exe", raw)
    if not match or hashlib.sha256(program.read_bytes()).hexdigest() != match.group(1):
        return f"{program} is not what the build linked"
    sources = [ROOT / "CMakeLists.txt", ROOT / "sdk.json", ROOT / "app.json"]
    sources += [p for folder in ("src", "engine") for p in (ROOT / folder).iterdir()]
    newest = max(sources, key=lambda p: p.stat().st_mtime_ns)
    if newest.stat().st_mtime_ns > said.stat().st_mtime_ns:
        return f"{program} is older than {newest.relative_to(ROOT)}: build it again"
    return None


def native(path):
    """The path as Windows writes it."""
    if os.name == "nt":
        return str(path)
    return subprocess.check_output(["wslpath", "-w", str(path)], text=True).strip()


def build_client(folder):
    """Build the other side of the screen reader's bridge, uia-client.exe.

    It is an ordinary Windows program with the C library and COM, which the SDK's own programs may not have: the pinned
    compiler builds it by itself, as the SDK's bridge test does.
    """
    bootstrap, parts = sdk_parts()
    clang = bootstrap.home(parts["llvm-mingw"]) / "bin/x86_64-w64-mingw32-clang"
    client = Path(folder) / "uia-client.exe"
    subprocess.run(
        [
            clang.with_suffix(".exe") if os.name == "nt" else clang,
            *("-std=c23", "-O2", "-Wall", "-Wextra", "-Werror"),
            ROOT / "tests/uia_client.c",
            *("-lole32", "-loleaut32", "-luuid", "-luser32"),
            "-o",
            client,
        ],
        check=True,
    )
    return client
