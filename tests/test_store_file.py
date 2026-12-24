"""Run the isolated file fault fixture and its process tests on Windows."""

import os
import re
import subprocess
import sys
import tempfile
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.windows_test import launcher, needs_windows, run_windows, windows_python

HERE = ROOT / "tests/storage"


def build(folder):
    sdk = Path(os.environ["IMPOSSIBLE_SDK_DIR"])
    previous = sys.dont_write_bytecode
    sys.dont_write_bytecode = True  # The SDK archive is verified byte for byte.
    sys.path.insert(0, str(sdk / "tools"))
    try:
        import bootstrap
    finally:
        sys.path.pop(0)
        sys.dont_write_bytecode = previous
    parts = {p["name"]: p for p in bootstrap.components() + bootstrap.sources()}

    def tool(name):
        return bootstrap.home(parts[name]) / parts[name]["probe"]

    cmake = tool("cmake")
    subprocess.run(
        [
            cmake,
            "-S",
            HERE,
            "-B",
            folder,
            "-G",
            "Ninja",
            f"-DIMPOSSIBLE_SDK_DIR={sdk}",
            f"-DCMAKE_TOOLCHAIN_FILE={sdk}/cmake/toolchain.cmake",
            f"-DCMAKE_MAKE_PROGRAM={tool('ninja')}",
            f"-DIMPOSSIBLE_LLVM={bootstrap.home(parts['llvm-mingw'])}",
            f"-DIMPOSSIBLE_LLVM_RUNTIMES={bootstrap.home(parts['llvm-runtimes'])}",
            f"-DPython3_EXECUTABLE={sys.executable}",
            "-DCMAKE_BUILD_TYPE=Release",
        ],
        check=True,
    )
    subprocess.run(
        [
            cmake,
            "--build",
            folder,
            "--target",
            "storage-fixture",
            "close-fixture",
            "--parallel",
            "2",
        ],
        check=True,
    )
    # The other side of the screen reader's bridge is an ordinary Windows program with the C library and COM, which
    # the SDK's own programs may not have: the pinned compiler builds it by itself, as the SDK's bridge test does.
    clang = bootstrap.home(parts["llvm-mingw"]) / "bin/x86_64-w64-mingw32-clang"
    subprocess.run(
        [
            clang.with_suffix(".exe") if os.name == "nt" else clang,
            *("-std=c23", "-O2", "-Wall", "-Wextra", "-Werror"),
            ROOT / "tests/uia_client.c",
            *("-lole32", "-loleaut32", "-luuid", "-luser32"),
            "-o",
            folder / "uia-client.exe",
        ],
        check=True,
    )
    return folder / "storage-fixture.exe"


@needs_windows
class FileStorage(unittest.TestCase):
    def test_windows_transactions(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = build(Path(tmp))
            app = (
                Path(os.environ.get("IMPOSSIBLE_BUILD", ROOT / "build/linux"))
                / "Sudoku.exe"
            )

            def native(path):
                if os.name == "nt":
                    return str(path)
                return subprocess.check_output(
                    ["wslpath", "-w", str(path)], text=True
                ).strip()

            # As many as the file has, so that none is left out unseen.
            names = re.findall(
                r"^    def (test_\w+)",
                (HERE / "transactions.py").read_text(encoding="utf-8"),
                re.M,
            )
            # Each test has a folder of its own, so the half that a screen reader's client asks runs beside the other.
            asked = [name for name in names if "client" in name]
            halves = asked, [name for name in names if name not in asked]

            def play(half):
                # Keep the controller, its window and all concurrent writers on one desktop.
                command = [
                    windows_python(),
                    "-B",
                    native(HERE / "transactions.py"),
                    native(exe),
                    native(app),
                    native(launcher()["__file__"]),
                    *(f"Transactions.{name}" for name in half),
                ]
                return run_windows(command, capture_output=True, text=True, timeout=900)

            with ThreadPoolExecutor(2) as both:
                results = list(both.map(play, halves))
            for result in results:
                sys.stderr.write(result.stderr)
            for half, result in zip(halves, results):
                result.check_returncode()
                self.assertEqual(
                    result.stdout.strip(), f"Passed {len(half)} Windows storage tests"
                )
