"""The endurance run finds a program that takes no input, one that loses its puzzle, and each limit by its name."""

import json
import os
import shutil
import sys
import tempfile
import types
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT), str(ROOT / "tools")]
from tools import soak
from tools.windows_test import build_client, capture_root, needs_windows

BUILD = Path(
    os.environ.get(
        "IMPOSSIBLE_BUILD",
        ROOT / "build" / ("windows" if os.name == "nt" else "linux"),
    )
)
LOOK = {
    "private bytes": 9_000_000,
    "private working set": 5_000_000,
    "kernel handles": 90,
    "GDI objects": 20,
    "USER objects": 5,
    "frame time": 10.0,
    "late frames": 14.0,
}


class Limits(unittest.TestCase):
    def test_what_grew_is_named(self):
        self.assertEqual(soak.grown(LOOK, LOOK), [])
        for name, allowed, fault in (
            ("private bytes", 9_180_000, 9_180_001),
            ("kernel handles", 92, 93),  # two may come and go
            ("GDI objects", 22, 23),
            ("USER objects", 7, 8),
            ("frame time", 11.0, 11.1),
        ):
            with self.subTest(name):
                self.assertEqual(soak.grown(LOOK, {**LOOK, name: allowed}), [])
                [wrong] = soak.grown(LOOK, {**LOOK, name: fault})
                self.assertTrue(wrong.startswith(f"{name} grew"), wrong)
                self.assertEqual(soak.grown({**LOOK, name: fault}, LOOK), [])

    def test_a_late_frame_in_any_look(self):
        self.assertEqual(soak.too_late([LOOK, {**LOOK, "late frames": 50}]), [])
        [wrong] = soak.too_late([LOOK, {**LOOK, "late frames": 50.1}, LOOK])
        self.assertTrue(wrong.startswith("frame time"), wrong)

    def test_a_control_names_one_fault_alone(self):
        for expected, wrong, right in (
            (None, [], True),
            (None, ["private bytes grew"], False),
            ("private bytes", ["private bytes grew"], True),
            ("private bytes", [], False),
            ("private bytes", ["kernel handles grew"], False),
            ("private bytes", ["private bytes grew", "frame time grew"], False),
        ):
            self.assertEqual(soak.verdict(expected, wrong), right, wrong)


class Repaints(unittest.TestCase):
    """200 repaints, up to three rounds, and no verdict from a computer that is too busy."""

    def ends(self, seconds, waits):
        rounds = iter([s for s in seconds for _ in range(200)])
        app = types.SimpleNamespace(repaint=lambda: next(rounds))
        drive = types.ModuleType("drive")
        drive.NotMeasured = type("NotMeasured", (Exception,), {})
        with (
            mock.patch.dict(sys.modules, drive=drive),
            mock.patch.object(soak, "waits", return_value=waits),
        ):
            try:
                times, frames = soak.repaints(app)
            except drive.NotMeasured:
                return "not measured"
        return round(times[0]), frames

    def test_rounds(self):
        self.assertEqual(self.ends([0.010], 0), (10, 200))
        self.assertEqual(self.ends([0.060, 0.012], 0), (12, 400))
        self.assertEqual(self.ends([0.070, 0.060, 0.080], 0), (60, 600))
        self.assertEqual(self.ends([0.070, 0.060, 0.080], 11), "not measured")
        self.assertEqual(self.ends([0.010], 11), (10, 200))


class Ends(unittest.TestCase):
    def run_it(self, steady, returning, *more):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        out = Path(folder.name) / "soak.json"
        found = {"steady": steady, "returning": returning}
        with (
            mock.patch.object(soak, "start", lambda *a: found[a[4]]),
            mock.patch("tools.windows_test.build_client", return_value=Path("x")),
            mock.patch("builtins.print"),
            mock.patch.object(
                sys,
                "argv",
                ["soak", "--program", __file__, "--seed", "7", "--json", str(out)],
            ),
        ):
            code = soak.main()
        return code, json.loads(out.read_text()) if out.exists() else None

    def test_exit_codes(self):
        steady = {
            "wrong": [],
            "first": LOOK,
            "last": LOOK,
            "frames": 4200,
            "saves": 900,
            "done": {"digit": 40, "undo": 30},
            "machine": "a processor",
        }
        back = {"wrong": [], "starts": 10}
        code, said = self.run_it(steady, back)
        self.assertEqual((code, said["tool"], said["wrong"]), (0, "soak", []))
        rows = dict(said["rows"])
        self.assertEqual(rows["Seen"], "4200 frames and 900 saves")
        self.assertEqual(rows["Private bytes"], "9.00 MB, at the end 9.00 MB")
        for one, other, want in (
            ({**steady, "wrong": ["x"]}, back, 1),
            (steady, {**back, "wrong": ["x"]}, 1),
            ({"wrong": [], "not measured": "busy"}, back, 2),
            ({"wrong": [], "not measured": "busy"}, {"wrong": ["x"]}, 1),
        ):
            self.assertEqual(self.run_it(one, other), (want, None))


@needs_windows
class Planted(unittest.TestCase):
    def found(self, fault, run):
        with tempfile.TemporaryDirectory(
            dir=capture_root(), ignore_cleanup_errors=True
        ) as folder:
            program = Path(folder) / f"planted-{fault}.exe"
            shutil.copyfile(BUILD / "planted.exe", program)
            client = build_client(Path(folder))
            return soak.start(program, client, 0.3, 5, run)["wrong"]

    def test_input_is_ignored(self):
        [wrong] = self.found("deaf", "steady")
        self.assertIn("by_mouse: square", wrong)
        self.assertIn("was not chosen by the mouse", wrong)

    def test_the_puzzle_is_lost(self):
        [wrong] = self.found("fresh", "returning")
        self.assertIn("is not the one that it kept", wrong)


if __name__ == "__main__":
    unittest.main()
