"""Run the isolated file fault fixture and its process tests on Windows."""

import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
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
        [cmake, "--build", folder, "--target", "storage-fixture", "--parallel", "4"],
        check=True,
    )
    return folder / "storage-fixture.exe"


class FileStorage(unittest.TestCase):
    def test_windows_transactions(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = build(Path(tmp))
            app = (
                Path(os.environ.get("IMPOSSIBLE_BUILD", ROOT / "build/linux"))
                / "Sudoku.exe"
            )
            if os.name == "nt":
                command = [sys.executable, HERE / "transactions.py", exe, app]
            else:

                def win(p):
                    return subprocess.check_output(
                        ["wslpath", "-w", str(p)], text=True
                    ).strip()

                python = shutil.which("python.exe")
                if not python:
                    where = (
                        shutil.which("where.exe")
                        or subprocess.check_output(
                            ["wslpath", "-u", r"C:\Windows\System32\where.exe"],
                            text=True,
                        ).strip()
                    )
                    py = subprocess.check_output(
                        [where, "python.exe"], text=True
                    ).splitlines()[0]
                    python = subprocess.check_output(
                        ["wslpath", "-u", py], text=True
                    ).strip()
                command = [python, win(HERE / "transactions.py"), win(exe), win(app)]
            result = subprocess.run(
                command, check=True, stdout=subprocess.PIPE, text=True
            )
            self.assertEqual(result.stdout.strip(), "Passed 18 Windows storage tests")
