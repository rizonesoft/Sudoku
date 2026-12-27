"""Sudoku is within its limits of time and memory, and each planted fault is found by the name of its limit."""

import json
import os
import shutil
import signal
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
from tools import latency, measure, soak
from tools.windows_test import (
    capture_root,
    launcher,
    native,
    needs_windows,
    released,
    run_windows,
    windows_python,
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


def kill_tree(proc):
    """Terminate a process and all descendants on both Linux/WSL and Windows."""
    if proc.poll() is not None:
        return
    if os.name == "nt":
        subprocess.run(
            ["taskkill.exe", "/F", "/T", "/PID", str(proc.pid)],
            check=False,
            capture_output=True,
            creationflags=subprocess.CREATE_NO_WINDOW,
        )
    else:
        try:
            os.killpg(proc.pid, signal.SIGTERM)
            proc.wait(timeout=5)
        except (ProcessLookupError, subprocess.TimeoutExpired):
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
    try:
        proc.wait(timeout=10)
    except subprocess.TimeoutExpired:
        pass


def tool(name, *arguments):
    proc = subprocess.Popen(
        [sys.executable, "-B", ROOT / "tools" / name, *map(str, arguments)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        start_new_session=(os.name != "nt"),
        creationflags=subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0,
    )
    try:
        out, err = proc.communicate(timeout=700)
    except subprocess.TimeoutExpired:
        kill_tree(proc)
        raise
    return proc.returncode, out + err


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
                self.assertIn(", the limit is 50", said)
        code, said = tool(
            "latency.py", "--planted", "--program", self.program("seldom")
        )
        self.assertEqual(code, 1, said)
        self.assertIn("TOO SLOW: from ", said)
        self.assertIn(", the limit is 50", said)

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
            for scale in ("100%", "300%"):
                for name in ("private bytes", "private working set"):
                    self.assertIn(f"{which} ({scale}): {name} are ", said)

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
        own = {"file_kb": held["file_kb"]}
        original = BUILD / "Sudoku.exe"
        grown = Path(self.temp.name) / "grown.exe"
        shutil.copyfile(original, grown)
        extra = (original.stat().st_size // 5) + 1024
        with grown.open("ab") as handle:
            handle.write(b"\0" * extra)
        self.assertEqual(
            limits.judge(limits.measure(original, only="start", limits=held), own), []
        )
        wrong = limits.judge(limits.measure(grown, only="start", limits=held), own)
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
            folder = Path(folder)
            other = folder / "planted.exe"
            shutil.copyfile(BUILD / "planted.exe", other)
            self.assertIn("is not Sudoku.exe", released(other))
            program = folder / "Sudoku.exe"
            self.assertIn("build it first", released(program))
            shutil.copyfile(BUILD / "planted.exe", program)
            self.assertIn("not what the build linked", released(program))
            # Even with a matching fabricated Sudoku.sha256 beside it, the build's authoritative file rejects it.
            import hashlib

            fake = hashlib.sha256(program.read_bytes()).hexdigest()
            (folder / "Sudoku.sha256").write_text(
                f"{fake}  Sudoku.exe\n", encoding="utf-8"
            )
            self.assertIn("not what the build linked", released(program))
            for name in ("latency.py", "measure.py"):
                code, said = tool(name, "--program", program)
                self.assertEqual(code, 2, said)
                self.assertIn("not measured", said)
            shutil.copyfile(BUILD / "Sudoku.exe", program)
            self.assertIsNone(released(program))
            # A stale authoritative digest in build/ is refused.
            fake_build = folder / "build"
            fake_build.mkdir()
            shutil.copyfile(BUILD / "Sudoku.sha256", fake_build / "Sudoku.sha256")
            os.utime(fake_build / "Sudoku.sha256", (1, 1))
            self.assertIn("build it again", released(program, build=fake_build))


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
        # NoPicture, incomplete counts, and wrong window size must return exit 2, never 1.
        self.assertEqual(
            self.ends(latency, **done(0, 'TIMES {"no picture": "a hover to its picture"}')),
            2,
        )
        self.assertEqual(
            self.ends(latency, **done(0, 'TIMES {"window": [450, 656]}')),
            2,
        )
        self.assertEqual(
            self.ends(
                latency,
                **done(
                    0,
                    f'TIMES {{"window": {json.dumps(latency.EXPECTED_WINDOW)}, "hover": [1.0]}}',
                ),
            ),
            2,
        )

    def test_timing_tools_request_normal_priority(self):
        with tempfile.TemporaryDirectory() as tmp:
            fake_exe = Path(tmp) / "Sudoku.exe"
            fake_exe.write_bytes(b"fake")
            stop = subprocess.CompletedProcess([], 2, "", "stop")
            with (
                mock.patch("tools.windows_test.released", return_value=None),
                mock.patch("tools.windows_test.build_client", return_value=Path("x")),
                mock.patch(
                    "tools.windows_test.launcher",
                    return_value={"__file__": str(ROOT / "sdk/tools/private_desktop.py")},
                ),
                mock.patch("tools.windows_test.windows_python", return_value="python.exe"),
                mock.patch("tools.windows_test.native", side_effect=lambda p: str(p)),
                mock.patch("tools.windows_test.run_windows", return_value=stop) as run_win,
                mock.patch("sys.stderr"),
            ):
                with mock.patch("sys.argv", ["measure.py", "--program", str(fake_exe)]):
                    self.assertEqual(measure.main(), 2)
                self.assertIs(run_win.call_args.kwargs.get("normal_priority"), True, "measure.py")
                run_win.reset_mock()

                with mock.patch("sys.argv", ["latency.py", "--program", str(fake_exe)]):
                    self.assertEqual(latency.main(), 2)
                self.assertIs(run_win.call_args.kwargs.get("normal_priority"), True, "latency.py")
                run_win.reset_mock()

                code, _ = soak.run_one(fake_exe, minutes=1, seed=1, planted=True)
                self.assertEqual(code, 2)
                self.assertIs(run_win.call_args.kwargs.get("normal_priority"), True, "soak.py")

    def test_verify_isolation_checks_live_env_and_fresh_lock(self):
        if os.name == "nt":
            from tools import drive as drive_mod
        else:
            fake_win = SimpleNamespace(
                WinDLL=lambda *a, **k: mock.MagicMock(),
                Structure=object,
                c_void_p=int,
                c_size_t=int,
                c_int64=int,
                c_uint64=int,
                POINTER=lambda x: x,
                byref=lambda x: x,
            )
            fake_wt = SimpleNamespace(
                HANDLE=int,
                LPCWSTR=str,
                DWORD=int,
                BOOL=int,
                LONG=int,
                HWND=int,
                LPWSTR=str,
                UINT=int,
                WPARAM=int,
                LPARAM=int,
                HRGN=int,
                POINT=object,
                RECT=object,
                FILETIME=object,
            )
            with mock.patch.dict(sys.modules, {"ctypes.wintypes": fake_wt}):
                with mock.patch("ctypes.WinDLL", create=True, return_value=mock.MagicMock()):
                    import importlib

                    sys.modules.pop("tools.drive", None)
                    drive_mod = importlib.import_module("tools.drive")
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp) / "iso"
            (home / "Sudoku").mkdir(parents=True)
            kept = home / "Sudoku/puzzle.sdk"
            lock = home / "Sudoku/puzzle.sdk.lock"
            kept.write_bytes(b"preexisting")

            app = object.__new__(drive_mod.Sudoku)
            app.home = home
            app.kept = kept
            app.lock = lock
            app._had_kept = True
            app._isolation_checked = False
            app.process = SimpleNamespace(_handle=123)
            app.stop = mock.Mock()

            def fail_wait(fn, msg, timeout=15):
                if not fn():
                    raise drive_mod.Failed(msg)
                return True

            app.wait = fail_wait
            # Mismatched live process PEB env stops process and raises Failed.
            with mock.patch.object(
                drive_mod,
                "read_process_env",
                return_value={"LOCALAPPDATA": str(Path(tmp) / "other"), "USERPROFILE": str(home)},
            ):
                with self.assertRaisesRegex(drive_mod.Failed, "LOCALAPPDATA"):
                    app.verify_isolation()
            app.stop.assert_called_once()

            # Matching env but no lock created by THIS launch fails even though puzzle.sdk exists.
            app.stop.reset_mock()
            with mock.patch.object(
                drive_mod,
                "read_process_env",
                return_value={"LOCALAPPDATA": str(home), "USERPROFILE": str(home)},
            ):
                with self.assertRaisesRegex(drive_mod.Failed, "lock file"):
                    app.verify_isolation()
            app.stop.assert_called_once()

            # Fresh lock created by THIS launch passes.
            app.stop.reset_mock()
            lock.write_bytes(b"")
            with mock.patch.object(
                drive_mod,
                "read_process_env",
                return_value={"LOCALAPPDATA": str(home), "USERPROFILE": str(home)},
            ):
                app.verify_isolation()
            self.assertTrue(app._isolation_checked)
            app.stop.assert_not_called()

    def test_one_start_verifies_isolation_before_listen_and_restored_board(self):
        events = []
        sig = tuple(f"Row 1, column {c}, 1, fixed" for c in range(1, 10))
        restored_names = {s: True for s in sig}
        restored_names["Notes"] = True
        restored_names["Undo"] = True
        restored_names["Redo"] = True

        class FakeSudoku:
            def __init__(self, program, client, home, quick=False):
                self.started = time.perf_counter()
                events.append(("init", quick, client is None))

            def first_frame(self):
                events.append(("first_frame",))
                return 42.0

            def verify_isolation(self):
                events.append(("verify_isolation",))

            def listen(self, client):
                events.append(("listen",))

            def wait(self, fn, msg, timeout=60):
                if not fn():
                    raise RuntimeError(msg)

            def names(self):
                return self._names

            def stop(self):
                events.append(("stop",))

        FakeSudoku._names = restored_names
        fake_drive = SimpleNamespace(Sudoku=FakeSudoku, Failed=RuntimeError)
        with tempfile.TemporaryDirectory() as tmp:
            kept = Path(tmp) / "kept.sdk"
            kept.write_bytes(b"saved")
            with mock.patch.dict(sys.modules, {"drive": fake_drive}):
                app, shown, _ready = measure.one_start(
                    Path(tmp) / "Sudoku.exe",
                    Path(tmp) / "uia.exe",
                    Path(tmp) / "h1",
                    kept,
                    expected_sig=sig,
                )
            self.assertEqual(shown, 42.0)
            self.assertEqual(
                events,
                [("init", True, True), ("first_frame",), ("verify_isolation",), ("listen",)],
            )
            # Wrong restored board signature or missing Undo fails with Failed.
            FakeSudoku._names = {"Notes": True, "Undo": False, **{f"Row 1, column {c}, empty": True for c in range(1, 10)}}
            with mock.patch.dict(sys.modules, {"drive": fake_drive}):
                with self.assertRaisesRegex(RuntimeError, "not restored"):
                    measure.one_start(
                        Path(tmp) / "Sudoku.exe",
                        Path(tmp) / "uia.exe",
                        Path(tmp) / "h2",
                        kept,
                        expected_sig=sig,
                    )

    def test_select_slowest_kept_picks_slowest_fixture(self):
        self.assertEqual(
            measure.FIXTURE_NAMES,
            (
                "easy_history",
                "medium_history",
                "hard_history",
                "expert_history",
                "master_history",
                "master_hint_restart",
                "daily_history",
                "entered_test_game",
                "entered_hard_search",
            ),
        )
        candidates = [(n, Path(f"{n}.sdk"), (n,)) for n in measure.FIXTURE_NAMES]
        timings = {n: 200.0 + i * 10.0 for i, n in enumerate(measure.FIXTURE_NAMES)}
        timings["daily_history"] = 512.5
        name, path, sig, table = measure.select_slowest_kept(
            candidates, lambda n, _p, _s: timings[n]
        )
        self.assertEqual(name, "daily_history")
        self.assertEqual(path, Path("daily_history.sdk"))
        self.assertEqual(sig, ("daily_history",))
        self.assertEqual(table, timings)

    def test_busy_starts_not_measured(self):
        _, limits = sdk()
        found = {
            "starts": [400.0] * 4,
            "pages": [500.0] * 4,
            "new": {
                "100%": {"private bytes": 10_000_000, "private working set": 8_000_000},
                "300%": {"private bytes": 25_000_000, "private working set": 22_000_000},
                "processor seconds at rest": 0.0,
            },
            "kept": {
                "100%": {"private bytes": 10_000_000, "private working set": 8_000_000},
                "300%": {"private bytes": 25_000_000, "private working set": 22_000_000},
                "processor seconds at rest": 0.0,
            },
        }
        with self.assertRaises(limits.NotMeasured):
            measure.check_busy(found, [20.0] * 10, limits.too_busy)
        self.assertEqual(measure.cpu_busy_pct((0, 0, 0), (20, 80, 20)), 80.0)
        self.assertEqual(measure.cpu_busy_pct((10, 10, 10), (10, 10, 10)), 0.0)
        with self.assertRaises(limits.NotMeasured):
            measure.check_busy(found, [1.0] * 10, limits.too_busy, busy_pct=65.0)
        # Quiet machine still reports a slow start instead of raising NotMeasured.
        measure.check_busy(found, [1.0] * 10, limits.too_busy, busy_pct=20.0)

    def test_planted_measure_forwards_flag_and_skips_busy_refusal(self):
        _, limits = sdk()
        found = {
            "starts": [400.0] * 4,
            "pages": [500.0] * 4,
            "new": {
                "100%": {"private bytes": 10_000_000, "private working set": 8_000_000},
                "300%": {"private bytes": 25_000_000, "private working set": 22_000_000},
                "processor seconds at rest": 0.0,
            },
            "kept": {
                "100%": {"private bytes": 10_000_000, "private working set": 8_000_000},
                "300%": {"private bytes": 25_000_000, "private working set": 22_000_000},
                "processor seconds at rest": 0.0,
            },
        }
        measure.check_busy(found, [20.0] * 10, limits.too_busy, busy_pct=85.0, planted=True)
        with self.assertRaises(limits.NotMeasured):
            measure.check_busy(found, [20.0] * 10, limits.too_busy, busy_pct=0.0, planted=False)
        with self.assertRaises(limits.NotMeasured):
            measure.check_busy(found, [1.0] * 10, limits.too_busy, busy_pct=65.0, planted=False)
        with tempfile.TemporaryDirectory() as tmp:
            fake_exe = Path(tmp) / "Sudoku.exe"
            fake_exe.write_bytes(b"fake")
            stop = subprocess.CompletedProcess([], 2, "", "stop")
            with (
                mock.patch("tools.windows_test.released", return_value=None),
                mock.patch("tools.windows_test.build_client", return_value=Path("x")),
                mock.patch(
                    "tools.windows_test.launcher",
                    return_value={"__file__": str(ROOT / "sdk/tools/private_desktop.py")},
                ),
                mock.patch("tools.windows_test.windows_python", return_value="python.exe"),
                mock.patch("tools.windows_test.native", side_effect=lambda p: str(p)),
                mock.patch("tools.windows_test.run_windows", return_value=stop) as run_win,
                mock.patch("sys.stderr"),
            ):
                with mock.patch("sys.argv", ["measure.py", "--planted", "--program", str(fake_exe)]):
                    self.assertEqual(measure.main(), 2)
                self.assertIn("--planted", run_win.call_args.args[0])
                run_win.reset_mock()

                with mock.patch("sys.argv", ["measure.py", "--program", str(fake_exe)]):
                    self.assertEqual(measure.main(), 2)
                self.assertNotIn("--planted", run_win.call_args.args[0])

    def test_measure_inside_requires_private_job(self):
        fake_pd = SimpleNamespace(
            require_private_job=mock.Mock(side_effect=RuntimeError("not private"))
        )
        fake_pl = SimpleNamespace(NotMeasured=RuntimeError, too_busy=mock.Mock())
        with (
            mock.patch.dict(
                sys.modules,
                {"private_desktop": fake_pd, "program_limits": fake_pl},
            ),
            mock.patch("sys.path", list(sys.path)),
        ):
            options = SimpleNamespace(sdk=str(ROOT))
            with self.assertRaisesRegex(RuntimeError, "not private"):
                measure.inside(options)
        fake_pd.require_private_job.assert_called_once_with()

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
                elif name in limits.ROOM:  # excessive file_kb or private_kb
                    excess = 2 * value + limits.ROOM[name] + 1
                    wrong = limits.judge({name: value}, {name: excess})
                    self.assertEqual(len(wrong), 1, wrong)
                    self.assertIn(limits.SAID[name], wrong[0])

    def test_boundary_limits_are_strict(self):
        def sample(starts, pages, private_bytes=10_000_000):
            return {
                "starts": starts,
                "pages": pages,
                "new": {
                    "100%": {
                        "private bytes": private_bytes,
                        "private working set": 8_000_000,
                    },
                    "300%": {
                        "private bytes": 25_000_000,
                        "private working set": 22_000_000,
                    },
                    "processor seconds at rest": 0.0,
                },
                "kept": {
                    "100%": {
                        "private bytes": 10_000_000,
                        "private working set": 8_000_000,
                    },
                    "300%": {
                        "private bytes": 25_000_000,
                        "private working set": 22_000_000,
                    },
                    "processor seconds at rest": 0.0,
                },
            }

        wrong = measure.judge(sample([100.0, 100.0, 300.0, 300.0], [500.0] * 4))
        self.assertTrue(any("the window took" in line for line in wrong), wrong)
        self.assertEqual(
            measure.judge(sample([100.0, 100.0, 299.9, 300.0], [500.0] * 4)), []
        )
        wrong = measure.judge(sample([100.0] * 4, [500.0, 500.0, 2000.0, 2000.0]))
        self.assertTrue(any("the puzzle took" in line for line in wrong), wrong)
        wrong = measure.judge(sample([100.0] * 4, [500.0] * 4, private_bytes=40_000_000))
        self.assertTrue(any("private bytes" in line for line in wrong), wrong)
        self.assertEqual(
            measure.judge(sample([100.0] * 4, [500.0] * 4, private_bytes=39_999_999)),
            [],
        )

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
                    start_new_session=(os.name != "nt"),
                    creationflags=subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0,
                )
                try:
                    self.assertEqual(done.wait(limit), code)
                except subprocess.TimeoutExpired:
                    self.assertIsNone(code)
                    kill_tree(done)
                self.gone(planted)
                self.assertEqual(kept.read_bytes(), b"the puzzle of a person")
                self.assertEqual(kept.stat().st_mtime_ns, 10**18)
                self.assertEqual(os.listdir(kept.parent), ["puzzle.sdk"])

    def test_isolation_lock_contention_proves_process_uses_isolated_lock(self):
        probe_script = r"""
import ctypes, os, subprocess, sys, tempfile, time
from ctypes import wintypes as w
from pathlib import Path

root, exe_path = Path(sys.argv[1]), Path(sys.argv[2])
sys.path.insert(0, str(root / "tools"))
import drive

k = ctypes.WinDLL("kernel32", use_last_error=True)
k.CreateFileW.argtypes = [w.LPCWSTR, w.DWORD, w.DWORD, ctypes.c_void_p, w.DWORD, w.DWORD, w.HANDLE]
k.CreateFileW.restype = w.HANDLE
k.CloseHandle.argtypes = [w.HANDLE]
u = ctypes.WinDLL("user32", use_last_error=True)
u.PostMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]
u.GetWindowThreadProcessId.argtypes = [w.HWND, ctypes.POINTER(w.DWORD)]
u.GetClassNameW.argtypes = [w.HWND, w.LPWSTR, ctypes.c_int]
u.IsWindowVisible.argtypes = [w.HWND]

def find_window(pid):
    found = []
    cls = ctypes.create_unicode_buffer(64)
    @ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
    def cb(hwnd, _lp):
        owner = w.DWORD()
        u.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        u.GetClassNameW(hwnd, cls, 64)
        if owner.value == pid and cls.value == "ImpossibleSDK.Window" and u.IsWindowVisible(hwnd):
            found.append(hwnd)
            return False
        return True
    u.EnumWindows(cb, 0)
    return found[0] if found else None

with tempfile.TemporaryDirectory(prefix="sudoku-lock-probe-") as tmp:
    iso = Path(tmp)
    sdir = iso / "Sudoku"
    sdir.mkdir()
    lock_path = sdir / "puzzle.sdk.lock"
    kept_path = sdir / "puzzle.sdk"
    # Hold the isolated lock exclusively (dwShareMode=0).
    h_lock = k.CreateFileW(str(lock_path), 0xC0000000, 0, None, 2, 0x80, None)
    invalid = ctypes.c_void_p(-1).value
    assert h_lock and h_lock != invalid, f"CreateFileW failed: {ctypes.get_last_error()}"
    env = {**os.environ, "LOCALAPPDATA": str(iso), "USERPROFILE": str(iso)}
    proc = subprocess.Popen([str(exe_path)], env=env, cwd=str(iso))
    try:
        # Verify live process PEB env matches iso while blocked on lock.
        live_env = drive.read_process_env(int(proc._handle))
        want = drive._norm_win_path(iso)
        for key in ("LOCALAPPDATA", "USERPROFILE"):
            got = live_env.get(key, "")
            assert drive._norm_win_path(got) == want, f"{key}={got!r} != {want!r}"
        # While lock is held exclusively, Sudoku.exe must NOT create puzzle.sdk.
        time.sleep(0.8)
        assert not kept_path.exists(), "puzzle.sdk created despite exclusive lock held!"
        # Release the exclusive lock and confirm Sudoku.exe creates puzzle.sdk and opens.
        k.CloseHandle(h_lock)
        h_lock = None
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline and not kept_path.exists():
            time.sleep(0.05)
        assert kept_path.exists(), "puzzle.sdk was not created after releasing isolated lock!"
        deadline = time.monotonic() + 15
        hwnd = None
        while time.monotonic() < deadline and hwnd is None:
            hwnd = find_window(proc.pid)
            time.sleep(0.05)
        assert hwnd is not None, "window did not appear after lock release"
        u.PostMessageW(hwnd, 0x0010, 0, 0)
        assert proc.wait(15) == 0
        assert drive.lock_state(lock_path) != "held", "lock remained held after close"
    finally:
        if h_lock:
            k.CloseHandle(h_lock)
        if proc.poll() is None:
            proc.kill()
            proc.wait(5)
print("LOCK_CONTENTION_OK")
"""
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
            done = run_windows(
                [windows_python(), "-B", "-c", probe_script, native(ROOT), native(BUILD / "Sudoku.exe")],
                env=env,
                capture_output=True,
                text=True,
                timeout=120,
            )
            self.assertEqual(done.returncode, 0, f"{done.stdout}\n{done.stderr}")
            self.assertIn("LOCK_CONTENTION_OK", done.stdout)
            self.assertEqual(kept.read_bytes(), b"the puzzle of a person")
            self.assertEqual(kept.stat().st_mtime_ns, 10**18)
            self.assertEqual(os.listdir(kept.parent), ["puzzle.sdk"])


if __name__ == "__main__":
    unittest.main()
