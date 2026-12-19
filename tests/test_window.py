"""Exercise the shipped binaries on Windows or from WSL."""

import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.windows_test import run_windows

BUILD = Path(os.environ.get("IMPOSSIBLE_BUILD", ROOT / "build/linux"))
CAPTURE = BUILD / "Sudoku-capture.exe"
RELEASE = BUILD / "Sudoku.exe"


def native(folder):
    if sys.platform == "win32":
        return str(folder)
    return subprocess.check_output(["wslpath", "-w", str(folder)], text=True).strip()


class Window(unittest.TestCase):
    def test_events_and_layout(self):
        run_windows([BUILD / "window-tests.exe"], check=True)

    @unittest.skipUnless(sys.platform.startswith("linux"), "WSL design checker")
    def test_pause_symbol(self):
        subprocess.run(
            [
                sys.executable,
                ROOT / "tools/check_native.py",
                "playing",
                "--program",
                CAPTURE.resolve(),
                "--within",
                "Pause (P)",
            ],
            cwd=ROOT,
            check=True,
        )

    def test_capture(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for theme in ("dark", "light"):
                for repeat in range(2):
                    folder = root / f"{theme} {repeat}"
                    folder.mkdir()
                    flags = [
                        "--design-state",
                        "playing",
                        "--theme",
                        theme,
                        "--out",
                        native(folder),
                    ]
                    run_windows([CAPTURE, *flags], check=True)
                    frame = f"playing-{theme}.png"
                    self.assertEqual(
                        {p.name for p in folder.iterdir()}, {frame, "layout.json"}
                    )
                    self.assertTrue(
                        (folder / frame).read_bytes().startswith(b"\x89PNG")
                    )
                    data = json.loads((folder / "layout.json").read_bytes())["playing"]
                    self.assertEqual(data["size"], [450, 656])
                    self.assertEqual(
                        [i["name"] for i in data["items"] if i["name"] != "symbol"],
                        [
                            "Difficulty",
                            "Easy",
                            "02:38",
                            "Pause (P)",
                            "New puzzle",
                            "More",
                            "Row 5, column 6",
                            "bar",
                            "i",
                            "38 to go",
                        ],
                    )
                    self.assertEqual(
                        sum(i["name"] == "symbol" for i in data["items"]), 4
                    )
                    for p in folder.iterdir():
                        self.assertEqual(
                            p.read_bytes(), (root / f"{theme} 0" / p.name).read_bytes()
                        )

    def test_refusal(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            flags = [
                "--design-state",
                "playing",
                "--theme",
                "dark",
                "--out",
                native(folder),
            ]
            self.assertEqual(run_windows([RELEASE, *flags]).returncode, 2)
            for args in [
                [],
                flags[:-1],
                flags + flags,
                ["--unknown", *flags[1:]],
                ["--design-state", "missing", *flags[2:]],
                [*flags[:3], "missing", *flags[4:]],
                [*flags[:2], *flags[:2], *flags[4:]],
            ]:
                self.assertEqual(run_windows([CAPTURE, *args]).returncode, 2, args)
            self.assertEqual(
                run_windows(
                    [CAPTURE, *flags[:-1], native(folder / "missing")]
                ).returncode,
                1,
            )
            self.assertFalse(list(folder.iterdir()))
            for name in ["layout.json", "playing-dark.png"]:
                p = folder / name
                p.write_bytes(b"existing")
                self.assertEqual(run_windows([CAPTURE, *flags]).returncode, 1)
                self.assertEqual(list(folder.iterdir()), [p])
                self.assertEqual(p.read_bytes(), b"existing")
                p.unlink()
