"""Exercise the shipped binaries on Windows or from WSL."""

import json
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
from tools.windows_test import capture_root, needs_windows, run_windows

BUILD = Path(os.environ.get("IMPOSSIBLE_BUILD", ROOT / "build/linux"))
CAPTURE = BUILD / "Sudoku-capture.exe"
RELEASE = BUILD / "Sudoku.exe"


def native(folder):
    if sys.platform == "win32":
        return str(folder)
    return subprocess.check_output(["wslpath", "-w", str(folder)], text=True).strip()


@needs_windows
class Window(unittest.TestCase):
    def test_events_and_layout(self):
        run_windows([BUILD / "window-tests.exe"], check=True)

    def test_scrolling(self):
        run_windows([BUILD / "scroll-tests.exe"], check=True)

    def test_replacing_and_pausing(self):
        run_windows([BUILD / "flow-tests.exe"], check=True)

    def test_puzzle_of_ones_own(self):
        run_windows([BUILD / "own-view-tests.exe"], check=True)

    def test_statistics_and_help(self):
        run_windows([BUILD / "reading-tests.exe"], check=True)

    def test_place(self):
        run_windows([BUILD / "place-tests.exe"], check=True)

    def test_keeping(self):
        run_windows([BUILD / "keeping-tests.exe"], check=True)

    def test_settings(self):
        run_windows([BUILD / "settings-tests.exe"], check=True)

    def test_parts(self):
        """Frames drawn in parts are those drawn whole, on a page, at each scale and in a contrast theme."""
        runs = [("100", "0"), ("150", "1"), ("300", "0"), ("125", "contrast")]
        with ThreadPoolExecutor(2) as pool:
            for run in [pool.submit(run_windows, [BUILD / "part-tests.exe", *r], check=True) for r in runs]:
                run.result()

    def test_scales(self):
        run_windows([BUILD / "scale-tests.exe"], check=True)

    def test_contrast(self):
        run_windows([BUILD / "contrast-tests.exe"], check=True)

    def test_contrast_colours_are_those_of_windows(self):
        """The table that contrast-tests draws with, against the themes on this machine."""
        windows = Path("C:/Windows" if sys.platform == "win32" else "/mnt/c/Windows")
        folder = windows / "Resources/Ease of Access Themes"
        table = re.findall(
            r'\{"(hc\w+\.theme)", (0x[^}]+)\}',
            (ROOT / "tests/themes.c").read_text(encoding="utf-8"),
        )
        self.assertEqual(
            {path.name for path in folder.glob("hc*.theme")},
            {name for name, _ in table},
        )
        order = [
            "Window",
            "WindowText",
            "HotTrackingColor",
            "GrayText",
            "Hilight",
            "HilightText",
            "ButtonFace",
            "ButtonText",
        ]
        for name, colours in table:
            with self.subTest(theme=name):
                said = dict(
                    re.findall(
                        r"^(\w+)=(\d+ \d+ \d+)\s*$",
                        (folder / name).read_text(encoding="latin-1"),
                        re.MULTILINE,
                    )
                )
                ours = [
                    tuple(int(colour, 16).to_bytes(3, "big"))
                    for colour in colours.split(", ")
                ]
                self.assertEqual(
                    [tuple(map(int, said[key].split())) for key in order], ours
                )

    @unittest.skipUnless(sys.platform.startswith("linux"), "WSL design checker")
    def test_components(self):
        for name in (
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
        ):
            with self.subTest(component=name):
                subprocess.run(
                    [
                        sys.executable,
                        ROOT / "tools/check_native.py",
                        "playing",
                        "--program",
                        CAPTURE.resolve(),
                        "--within",
                        name,
                    ],
                    cwd=ROOT,
                    check=True,
                )

    @unittest.skipUnless(sys.platform.startswith("linux"), "WSL design checker")
    def test_grid(self):
        subprocess.run(
            [
                sys.executable,
                ROOT / "tools/check_native.py",
                "playing",
                "all-notes",
                "clash",
                "colours-and-lock",
                "--program",
                CAPTURE.resolve(),
                "--within",
                "Sudoku grid",
            ],
            cwd=ROOT,
            check=True,
        )

    @unittest.skipUnless(sys.platform.startswith("linux"), "WSL design checker")
    def test_keys(self):
        subprocess.run(
            [
                sys.executable,
                ROOT / "tools/check_native.py",
                "playing",
                "all-notes",
                "colours-and-lock",
                "--program",
                CAPTURE.resolve(),
            ],
            cwd=ROOT,
            check=True,
        )

    def test_tool_states(self):
        layouts = json.loads((ROOT / "design/layout.json").read_bytes())
        result = run_windows(
            [CAPTURE, "--tool-states"], check=True, capture_output=True, text=True
        )
        states = {}
        for line in result.stdout.splitlines():
            name, *values = line.split()
            states[name] = list(map(int, values))
        covered = {
            "new-puzzle",
            "difficulty-menu",
            "more-menu",
            "statistics",
            "how-to-play",
            "settings",
        }
        self.assertEqual(states.keys(), layouts.keys() - covered)
        self.assertEqual(len(states), 8)
        for name, found in states.items():
            layout = layouts[name]
            expected = []
            for tool in ("Undo", "Redo", "Erase", "Notes", "Check", "Hint"):
                item = next(
                    i
                    for i in layout["items"]
                    if i["name"] == tool and i["box"][1] == 502
                )
                shown = item["ink"][0] != "rgba(255, 255, 255, 0.365)"
                expected.append(
                    shown + 2 * (shown and name != "paused") + 4 * bool(item["fill"][0])
                )
            self.assertEqual(found, expected, name)

    def test_capture(self):
        reference = json.loads((ROOT / "design/layout.json").read_bytes())["playing"][
            "items"
        ]
        start = next(
            i for i, item in enumerate(reference) if item["name"] == "Sudoku grid"
        )
        grid_names = [item["name"] for item in reference[start : start + 1 + 81 + 6]]
        key_names = [
            i["name"]
            for i in reference
            if 502 <= i["box"][1] < 614 and i["name"] != "symbol"
        ]
        self.assertEqual(len(key_names), 33)
        with tempfile.TemporaryDirectory(dir=capture_root()) as tmp:
            root = Path(tmp)
            for theme in ("dark", "light"):
                for repeat in range(2):
                    folder = root / f"{theme} {repeat}"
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
                            "win",
                            "Sudoku",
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
                            *key_names,
                            *grid_names,
                        ],
                    )
                    self.assertEqual(
                        sum(i["name"] == "symbol" for i in data["items"]), 10
                    )
                    for p in folder.iterdir():
                        self.assertEqual(
                            p.read_bytes(), (root / f"{theme} 0" / p.name).read_bytes()
                        )

                if sys.platform.startswith("linux"):
                    self.check_faults(folder / frame, data)

    def check_faults(self, path, data):
        from copy import deepcopy

        import numpy as np
        from PIL import Image

        from tools.check_native import design

        for name, field, bad in (
            ("Easy", "text", "Hard"),
            ("More", "box", [403, 34, 40, 36]),
            ("Pause (P)", "ink", "rgb(255, 0, 0)"),
            ("i", "box", [119, 634, 100, 3]),
            ("Sudoku", "box", [48, 9, 40.03, 16]),
            ("Sudoku", "text", "Puzzle"),
            ("win", "fill", ""),
        ):
            altered = deepcopy(data)
            next(i for i in altered["items"] if i["name"] == name)[field] = bad
            self.assertTrue(design.compare_layout(data, altered), (name, field))
        for name in ("win", "Sudoku"):
            missing = deepcopy(data)
            missing["items"] = [i for i in data["items"] if i["name"] != name]
            self.assertTrue(design.compare_layout(data, missing), name)

        with Image.open(path) as im:
            self.assertEqual(
                im.convert("RGBA")
                .getchannel("A")
                .crop((24, 76, 426, 494))
                .getextrema(),
                (255, 255),
            )
            frame = np.array(im.convert("RGB"))
        if path.name == "playing-light.png":
            for item in data["items"]:
                if item["name"] == "button":
                    x, y, w, h = item["box"]
                    mid = round(x + w / 2)
                    bottom = round(y + h)
                    self.assertLess(
                        int(frame[bottom, mid, 0]), int(frame[bottom + 2, mid, 0]) - 20
                    )
                    self.assertLess(
                        int(frame[round(y) - 1, mid, 0]),
                        int(frame[round(y) - 2, mid, 0]) - 5,
                    )
        want = json.loads(design.LAYOUT.read_text())["playing"]
        _, grid = design.part(frame, data, False, "Sudoku grid")
        moved = deepcopy(grid)
        next(i for i in moved["items"] if i["name"].startswith("Row 5, column 5,"))[
            "box"
        ][0] += 1
        self.assertFalse(design.compare_layout(grid, grid))
        self.assertTrue(design.compare_layout(grid, moved))
        moved = deepcopy(data)
        next(i for i in moved["items"] if i["name"] == "button")["box"][0] += 1
        self.assertTrue(design.compare_layout(data, moved))
        ref, layout = design.part(frame, want, False, "Pause (P)")
        for replacement in (frame[80:98, 250:268], frame[43:61, 413:431]):
            changed = frame.copy()
            changed[43:61, 250:268] = replacement
            got, _ = design.part(changed, want, False, "Pause (P)")
            self.assertTrue(design.compare_frame(ref, got, layout, (0, 0)))

    def test_refusal(self):
        with tempfile.TemporaryDirectory(dir=capture_root()) as tmp:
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
                [*flags, "--monitor"],
                [*flags, "--monitor", "123"],
                [*flags, "--monitor", "1,2x"],
                [*flags, "--monitor", "-9999999999,0"],
                [*flags, "--monitor", "0,0", "--monitor", "0,0"],
                ["--unknown", *flags[1:]],
                ["--design-state", "missing", *flags[2:]],
                [*flags[:3], "missing", *flags[4:]],
                [*flags[:2], *flags[:2], *flags[4:]],
            ]:
                self.assertEqual(run_windows([CAPTURE, *args]).returncode, 2, args)
            self.assertEqual(
                run_windows(
                    [CAPTURE, *flags[:-1], native(folder / "missing" / "out")]
                ).returncode,
                1,
            )
            self.assertEqual(run_windows([CAPTURE, *flags]).returncode, 1)
            self.assertFalse(list(folder.iterdir()))
            for name in ["layout.json", "playing-dark.png"]:
                p = folder / name
                p.write_bytes(b"existing")
                self.assertEqual(run_windows([CAPTURE, *flags]).returncode, 1)
                self.assertEqual(list(folder.iterdir()), [p])
                self.assertEqual(p.read_bytes(), b"existing")
                p.unlink()
