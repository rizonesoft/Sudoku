"""Sudoku is within its limits of time and memory, and each planted fault is found by the name of its limit."""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools import latency, measure
from tools.windows_test import (
    capture_root,
    launcher,
    native,
    needs_windows,
    released,
)

BUILD = Path(
    os.environ.get(
        "IMPOSSIBLE_BUILD",
        ROOT / "build" / ("windows" if os.name == "nt" else "linux"),
    )
)


def sdk():
    """The two modules of the SDK that hold the limits of every program."""
    sys.path.insert(0, str(Path(launcher()["__file__"]).parent))
    try:
        import app_json
        import program_limits
    finally:
        sys.path.pop(0)
    return app_json, program_limits


def tool(name, *arguments):
    done = subprocess.run(
        [sys.executable, "-B", ROOT / "tools" / name, *map(str, arguments)],
        check=False,
        capture_output=True,
        text=True,
        timeout=700,
    )
    return done.returncode, done.stdout + done.stderr


@needs_windows
class Planted(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory(
            dir=capture_root(), ignore_cleanup_errors=True
        )
        cls.addClassCleanup(cls.temp.cleanup)

    def program(self, fault):
        copy = Path(self.temp.name) / f"planted-{fault}.exe"
        if not copy.exists():
            shutil.copyfile(BUILD / "planted.exe", copy)
        return copy

    def test_an_input_that_is_late(self):
        """Each kind alone, and one frame of eight for all of them."""
        for kind, (name, _) in latency.KINDS.items():
            if kind == "burst":
                continue  # a press again
            with self.subTest(kind):
                code, said = tool(
                    *("latency.py", "--planted", "--kind", kind),
                    *("--program", self.program({"menu": "click"}.get(kind, kind))),
                )
                self.assertEqual(code, 1, said)
                self.assertIn(f"TOO SLOW: from {name}: ", said)
        code, said = tool(
            "latency.py", "--planted", "--program", self.program("seldom")
        )
        self.assertEqual(code, 1, said)
        self.assertIn("TOO SLOW: from ", said)

    def test_a_late_start(self):
        code, said = tool(
            *("measure.py", "--planted", "--starts", 4),
            *("--program", self.program("start")),
        )
        self.assertEqual(code, 1, said)
        self.assertIn("the window took", said)
        self.assertNotIn("private", said.splitlines()[-1])

    def test_too_much_memory(self):
        code, said = tool(
            *("measure.py", "--planted", "--starts", 4),
            *("--program", self.program("heavy")),
        )
        self.assertEqual(code, 1, said)
        for which in ("new", "kept"):
            for name in ("private bytes", "private working set"):
                self.assertIn(f"{which}: {name} are ", said)

    def test_what_is_lost_and_what_never_rests(self):
        """The limits of app.json, held by the SDK's own check."""
        _, limits = sdk()
        held = json.loads((ROOT / "app.json").read_text(encoding="utf-8"))["limits"]
        faults = {
            "memory": "memory_growth_kb",
            "handle": "handle_growth",
            "window": "user_growth",
            "restless": "idle_ms",
        }

        def look(fault):
            found = limits.measure(self.program(fault), only="resources", limits=held)
            names = [n for n in held if not n.endswith("_ms") or n == "idle_ms"]
            return limits.judge(found, {n: held[n] for n in names})

        with ThreadPoolExecutor(2) as pool:
            for (fault, name), wrong in zip(
                faults.items(), pool.map(look, faults), strict=True
            ):
                with self.subTest(fault):
                    self.assertTrue(
                        any(limits.SAID[name] in line for line in wrong), wrong
                    )
                    others = {"memory_growth_kb", "handle_growth"} - {name}
                    if fault == "window":
                        others = set()  # it has memory and handles of its own
                    for other in others:
                        self.assertFalse(
                            any(limits.SAID[other] in line for line in wrong), wrong
                        )

    def test_a_program_that_grew(self):
        _, limits = sdk()
        held = json.loads((ROOT / "app.json").read_text(encoding="utf-8"))["limits"]
        size = -(-(BUILD / "Sudoku.exe").stat().st_size // 1024)
        own = {"file_kb": held["file_kb"]}
        self.assertEqual(limits.judge({"file_kb": size}, own), [])
        wrong = limits.judge({"file_kb": size * 6 // 5}, own)
        self.assertEqual(len(wrong), 1)
        self.assertIn(limits.SAID["file_kb"], wrong[0])


@needs_windows
class Program(unittest.TestCase):
    def test_inputs(self):
        code, said = tool("latency.py", "--program", BUILD / "Sudoku.exe")
        self.assertEqual(code, 0, said)
        self.assertEqual(said.count("from "), len(latency.KINDS))

    def test_start_and_memory(self):
        code, said = tool("measure.py", "--program", BUILD / "Sudoku.exe")
        self.assertEqual(code, 0, said)
        self.assertIn("within every limit", said)

    def test_only_what_was_built_is_measured(self):
        with tempfile.TemporaryDirectory() as folder:
            program = Path(folder) / "Sudoku.exe"
            self.assertIn("build it first", released(program))
            shutil.copyfile(BUILD / "planted.exe", program)
            self.assertIn("not what the build linked", released(program))
            shutil.copyfile(BUILD / "Sudoku.sha256", program.with_suffix(".sha256"))
            self.assertIn("not what the build linked", released(program))
            for name in ("latency.py", "measure.py"):
                code, said = tool(name, "--program", program)
                self.assertEqual(code, 2, said)
                self.assertIn("not measured", said)
            shutil.copyfile(BUILD / "Sudoku.exe", program)
            self.assertIsNone(released(program))
            os.utime(program.with_suffix(".sha256"), (1, 1))
            self.assertIn("build it again", released(program))


class NotMeasured(unittest.TestCase):
    """What gave no numbers is neither a pass nor a fault that was found."""

    def ends(self, module, **result):
        with (
            mock.patch("tools.windows_test.released", return_value=None),
            mock.patch("tools.windows_test.run_windows", **result),
            mock.patch("tools.windows_test.build_client", return_value=Path("x")),
            mock.patch("sys.stderr"),
            mock.patch("sys.argv", [module.__name__, "--program", str(ROOT / "x.exe")]),
        ):
            return module.main()

    @needs_windows
    def test_ends(self):
        def done(code, said):
            return {"return_value": subprocess.CompletedProcess([], code, said, "why")}

        late = {"side_effect": subprocess.TimeoutExpired("x", 1)}
        for module, mark in ((latency, "TIMES"), (measure, "FOUND")):
            for result in (
                *(late, done(2, ""), done(0, "")),
                *(done(0, f'{mark} {{"hover": [1.0, '), done(1, f"{mark} {{}}")),
            ):
                self.assertEqual(self.ends(module, **result), 2, (mark, result))

    def test_rest(self):
        """One tick that Windows charges to a program at rest is none of its work; a tick in every look is."""
        for used, want in (
            ((1, 1, 1, 1), 0),
            ((1, 1, 1, 3, 3, 3), 0),
            ((1, 1, 1, 2, 2, 5, 5, 5), 0),
            ((1, 2, 2, 2, 3, 3, 6, 6, 7), 1),
        ):
            app = SimpleNamespace(processor=iter(used).__next__)
            with mock.patch.object(measure.time, "sleep"):
                self.assertEqual(measure.rest(app), want, used)

    @needs_windows
    def test_a_program_without_a_window(self):
        code, said = tool(
            *("latency.py", "--planted", "--program"), BUILD / "engine-tests.exe"
        )
        self.assertEqual(code, 2, said)


class Limits(unittest.TestCase):
    def test_absurd_limits_are_refused_by_name(self):
        app_json, limits = sdk()
        good = json.loads((ROOT / "app.json").read_text(encoding="utf-8"))
        self.assertEqual(self.faults(app_json, good), [])
        self.assertFalse(app_json.missing_limits(good["limits"]))
        for name, value in good["limits"].items():
            with self.subTest(name):
                held = dict(good["limits"])
                del held[name]
                self.assertEqual(app_json.missing_limits(held), [name])
                for wrong in (-1, 1.5, "50", True, None):
                    held[name] = wrong
                    said = self.faults(app_json, {**good, "limits": held})
                    self.assertTrue(any(name in line for line in said), (wrong, said))
                del held[name]
                held[name + "s"] = value
                said = self.faults(app_json, {**good, "limits": held})
                self.assertTrue(any(name + "s" in line for line in said), said)
                if name in limits.LIMITS:  # more than all programs hold
                    held = {**good["limits"], name: value + 1}
                    said = self.faults(app_json, {**good, "limits": held})
                    self.assertTrue(any(name in line for line in said), said)

    @staticmethod
    def faults(app_json, data):
        return [f"{where}: {what}" for where, what in app_json.validate_data(data)]


@needs_windows
class OwnPuzzle(unittest.TestCase):
    """The kept puzzle of whoever runs the tools stays as it is, however a run ends."""

    def gone(self, program):
        """No program of the run goes on: Windows gives up the file of one only when it has ended."""
        end = time.monotonic() + 20
        while True:
            try:
                program.rename(program.with_suffix(".was"))
                break
            except PermissionError:
                self.assertLess(time.monotonic(), end, "it still runs")
                time.sleep(0.2)
        program.with_suffix(".was").rename(program)

    def test_it_stays(self):
        with tempfile.TemporaryDirectory(
            dir=capture_root(), ignore_cleanup_errors=True
        ) as folder:
            kept = Path(folder) / "Sudoku/puzzle.sdk"
            kept.parent.mkdir()
            kept.write_bytes(b"the puzzle of a person")
            os.utime(kept, ns=(10**18, 10**18))
            env = {**os.environ, "LOCALAPPDATA": native(folder)}
            if os.name != "nt":
                env["WSLENV"] = f"{env.get('WSLENV', '')}:LOCALAPPDATA".strip(":")
            planted = Path(folder) / "planted-hover.exe"
            shutil.copyfile(BUILD / "planted.exe", planted)
            command = [sys.executable, "-B", str(ROOT / "tools/latency.py")]
            command += ["--planted", "--kind"]
            for more, code, limit in (
                (["press", "--program", str(planted)], 0, 200),
                (["hover", "--program", str(planted)], 1, 200),
                (["hover", "--program", str(planted)], None, 6),
            ):
                done = subprocess.Popen(
                    command + more,
                    env=env,
                    stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL,
                )
                try:
                    self.assertEqual(done.wait(limit), code)
                except subprocess.TimeoutExpired:
                    self.assertIsNone(code)
                    done.terminate()  # stopped half way
                    done.wait(30)
                self.gone(planted)
                self.assertEqual(kept.read_bytes(), b"the puzzle of a person")
                self.assertEqual(kept.stat().st_mtime_ns, 10**18)
                self.assertEqual(os.listdir(kept.parent), ["puzzle.sdk"])


if __name__ == "__main__":
    unittest.main()
