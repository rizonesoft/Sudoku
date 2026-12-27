"""Native Windows process checks. Each test owns an isolated local app data root."""

import contextlib
import ctypes
import errno
import ctypes.wintypes
import hashlib
import itertools
import json
import os
import random
import re
import runpy
import shutil
import statistics
import subprocess
import sys
import tempfile
import time
import unittest
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def nearby(folder):
    """The programs, copied to a folder of Windows: hundreds of starts out of WSL's file share take many minutes."""
    exe, app = Path(sys.argv.pop(1)), Path(sys.argv.pop(1))
    beside = ("live-window.exe", "Sudoku-capture.exe")
    for file in (*exe.parent.glob("*.exe"), app, *map(app.with_name, beside)):
        if file.exists():  # a test that needs one that is not there says so
            shutil.copyfile(file, Path(folder.name, file.name))
    return Path(folder.name, exe.name), Path(folder.name, app.name)


programs = tempfile.TemporaryDirectory(ignore_cleanup_errors=True)
EXE, APP = nearby(programs)
desktop = runpy.run_path(sys.argv.pop(1))
native = runpy.run_path(str(Path(__file__).resolve().parents[1] / "native_input.py"))
HOSTED = native["hosted"](os.environ, os.name)
current = desktop["current_desktop_name"]()
if (
    not current
    or current != os.getenv("IMPOSSIBLE_PRIVATE_DESKTOP_NAME")
    or current == desktop["input_desktop_name"]()
):
    raise SystemExit("Storage tests require the SDK private desktop")

NEW, RESTORED, WRITTEN, QUARANTINED, FUTURE, RETRY, INVALID = range(7)


PLACE, sealed, without_place = (
    native[name] for name in ("PLACE", "sealed", "without_place")
)

RESET = "Reset statistics? This clears all times and counts, also the days in a row."
REPLACES = "This replaces your current puzzle and its time."


class Transactions(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.path = self.root / "Sudoku" / "puzzle.sdk"
        self.env = dict(
            os.environ, LOCALAPPDATA=str(self.root), USERPROFILE=str(self.root)
        )

    def start(self, mode="save", seed=1, fault=0):
        p = subprocess.Popen(
            [EXE, mode, str(seed), str(fault), str(self.path.parent)],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            env=self.env,
            cwd=self.root,
        )
        self.addCleanup(self.stop, p)
        return p

    def stop(self, p):
        if p.poll() is None:
            subprocess.run(
                ["taskkill.exe", "/F", "/T", "/PID", str(p.pid)],
                check=False,
                capture_output=True,
            )
            p.wait(timeout=10)
        p.stdout.close()
        p.stdin.close()

    def line(
        self, p, limit=60
    ):  # a busy machine is slow, and one that hangs is still found
        deadline = time.monotonic() + limit
        os.set_blocking(p.stdout.fileno(), False)
        try:
            while not p.stdout.peek(1) and p.poll() is None:
                if time.monotonic() >= deadline:
                    self.fail("fixture status timeout")
                time.sleep(0.005)
        finally:
            os.set_blocking(p.stdout.fileno(), True)
        line = p.stdout.readline()
        self.assertTrue(line, f"missing status, exit {p.poll()}")
        return line

    def read(self, p):
        row = list(map(int, self.line(p).split()))
        self.assertEqual(len(row), 18)
        return row

    def finish(self, p):
        p.stdin.close()
        p.wait(timeout=15)
        rows = []
        while line := p.stdout.readline():
            rows.append(list(map(int, line.split())))
        self.assertEqual(p.wait(timeout=15), 0)
        self.assertTrue(rows)
        return rows

    def call(self, *args):
        return self.finish(self.start(*args))

    def test_save(self):
        opened, saved = self.call("save")
        self.assertEqual(opened[:4], [NEW, 0, 1, 1])
        self.assertEqual(saved[:4], [WRITTEN, 0, 1, 0])
        self.assertEqual(saved[10:13], [1, 1, 1])
        self.assertEqual(self.call("open")[0][:4], [RESTORED, 0, 1, 0])

    def test_faults(self):
        self.call("save")
        original = self.path.read_bytes()
        for fault in [1, 3, 4, 5, 6, 8, 9]:
            p = self.start("retry", 2, fault)
            self.assertEqual(self.read(p)[0], RESTORED)
            failure = self.read(p)
            self.assertEqual(failure[:4], [RETRY, 7 if fault == 8 else 4, 1, 1], fault)
            self.assertEqual(failure[9], 2)
            if fault == 9:
                self.assertEqual(failure[16], len(original) // 2)
                self.assertEqual(failure[10:13], [1, 0, 0])
            self.assertEqual(self.path.read_bytes(), original)
            retried = self.finish(p)[0]
            self.assertEqual(retried[:4], [WRITTEN, 0, 1, 0])
            self.assertNotEqual(self.path.read_bytes(), original)
            if fault == 6:
                self.assertEqual(retried[15], 1)
            self.path.write_bytes(original)
        for fault in [2, 7]:
            result = self.call("save", 3, fault)[1]
            self.assertEqual(result[0], WRITTEN)
            self.assertGreater(
                result[10] if fault == 2 else result[14], 1 if fault == 2 else 0
            )

    def test_unresolved(self):
        self.call("save")
        original = self.path.read_bytes()
        p = self.start("retry-open", 2, 8)
        self.assertEqual(self.read(p)[:3], [RETRY, 7, 0])
        self.assertEqual(self.read(p)[0], INVALID)
        self.assertEqual(self.path.read_bytes(), original)
        self.assertEqual(self.finish(p)[0][6], 1)

    def test_damage(self):
        self.path.parent.mkdir()
        for n, damaged in enumerate([b"garbage", b"SDKU" + bytes([1]) + bytes(525000)]):
            self.path.write_bytes(damaged)
            result = self.call("open")[0]
            self.assertEqual(result[:6], [QUARANTINED, 0, 1, 1, 1, 0])
            self.assertFalse(self.path.exists())
            backup = Path(str(self.path) + ".damaged" + (f".{n}" if n else ""))
            self.assertEqual(backup.read_bytes(), damaged)
            self.assertEqual(self.call("open")[0][0], NEW)
        self.assertEqual(Path(str(self.path) + ".damaged").read_bytes(), b"garbage")

    def test_removal(self):
        """What docs/guide/files.md says to delete is all that there is."""
        guide = Path(__file__).parents[2] / "docs/guide/files.md"
        steps = guide.read_text(encoding="utf-8").split("How do I remove")[1]
        program = re.search(r"2\. Delete `([\w.]+)`", steps)[1]
        told = re.search(
            r"3\. In `%LOCALAPPDATA%\\(\w+)`, delete `(\S+)`, `(\S+)`, `(\S+)`, and `\4\.(\d+)` to `\4\.(\d+)`, "
            r"where they are there\. .* such as `(\S+)`: after `imtx-` come (\d+), (\d+) and (\d+) of the signs "
            r"0 to 9 and a to f\.",
            steps,
        )
        folder, names, aside = told[1], told.group(2, 3, 4), told[4]
        numbers = range(int(told[5]), int(told[6]) + 1)
        parts = "-".join(f"[0-9a-f]{{{n}}}" for n in told.group(8, 9, 10))
        staged = re.escape(f"{names[0]}.imtx-") + parts + re.escape(".part")
        self.assertRegex(told[7], f"^{staged}$")  # the name that the guide shows

        def named(name):
            """Whether the guide says to delete it."""
            return (
                name in names
                or name in {f"{aside}.{n}" for n in numbers}
                or re.fullmatch(staged, name)
            )

        self.assertIn("4. Delete that folder if it is empty now.", steps)
        downloads = self.root / "Downloads"  # the program stands among other files
        downloads.mkdir()
        shutil.copy(APP, downloads)
        (downloads / "letter.txt").write_text("mine")
        self.path.parent.mkdir()
        for _ in range(2):
            self.path.write_bytes(b"garbage")
            self.assertEqual(self.call("open")[0][0], QUARANTINED)
        self.assertEqual(self.call("save")[1][0], WRITTEN)
        kept = {p.name for p in self.path.parent.iterdir()}
        self.assertLessEqual(
            {"puzzle.sdk", "puzzle.sdk.damaged", "puzzle.sdk.damaged.1"}, kept
        )
        # While the program is open it writes the file again.
        p = self.start("wait", 2)
        self.assertEqual(self.read(p)[0], RESTORED)
        self.path.unlink()
        self.assertEqual(self.finish(p)[0][0], WRITTEN)
        self.assertTrue(self.path.exists())
        (downloads / program).unlink()
        # A file of the player's or of another program stays, and without one the folder goes too.
        folder = self.root / folder
        # A program that ends inside a save leaves its own file there, and nobody else knows its name.
        self.path = folder / "puzzle.sdk"
        self.assertEqual(self.call("save")[1][0], WRITTEN)
        p = self.start("restart-crash", 1, 1)
        self.read(p)
        self.read(p)
        self.stop(p)
        left = [p.name for p in folder.iterdir() if ".imtx-" in p.name]
        self.assertEqual(len(left), 1)
        self.assertRegex(left[0], f"^{staged}$")
        (folder / "puzzle.sdk.damaged.9999").touch()
        stage = "puzzle.sdk.imtx-00000001-0000000000000001-00000001"
        mine = dict.fromkeys(
            (
                "a.ico",
                "puzzle backup.sdk",
                "puzzle.sdk.backup",
                "puzzle.sdk.damaged.backup",
                "puzzle.sdk.damaged.0",
                "puzzle.sdk.damaged.01",
                "puzzle.sdk.damaged.1.old",
                "puzzle.sdk.damaged.10000",
                "puzzle.sdk.imtx-notes.part",
                "puzzle.sdk.imtx-notes.txt",
                f"{stage}0.part",
                f"{stage[:-1]}.part",
                f"{stage[:-1]}g.part",
                f"{stage}.part.old",
            ),
            b"mine",
        )
        for name, data in mine.items():
            (folder / name).write_bytes(data)
        for path in folder.iterdir():
            if named(path.name):
                path.unlink()
        self.assertEqual({p.name: p.read_bytes() for p in folder.iterdir()}, mine)
        for name in mine:
            (folder / name).unlink()
        folder.rmdir()
        self.assertEqual([p.name for p in downloads.iterdir()], ["letter.txt"])
        self.assertEqual(list(self.root.iterdir()), [downloads])
        self.assertEqual(self.call("open")[0][:4], [NEW, 0, 1, 1])

    def test_future(self):
        self.call("save")
        p = self.start("wait", 2)
        self.assertEqual(self.read(p)[0], RESTORED)
        future = b"SDKU" + bytes([2]) + bytes(525000)
        self.path.write_bytes(future)
        self.assertEqual(self.finish(p)[0][:4], [FUTURE, 0, 1, 1])
        self.assertEqual([r[0] for r in self.call("save")], [FUTURE, INVALID])
        self.assertEqual(self.path.read_bytes(), future)
        self.assertFalse(Path(str(self.path) + ".damaged").exists())

    def test_extensions(self):
        self.call("save")
        p = self.start("wait", 2)
        self.read(p)
        extra = b"XY" + bytes([3, 0]) + b"abc"
        data = bytearray(self.path.read_bytes() + extra)
        data[5] = 7
        data[8:12] = len(data).to_bytes(4, "little")
        data[12:16] = zlib.crc32(data[:12] + data[16:]).to_bytes(4, "little")
        self.path.write_bytes(data)
        self.assertEqual(self.finish(p)[0][0], WRITTEN)
        updated = self.path.read_bytes()
        self.assertEqual(updated[5], 7)
        self.assertTrue(updated.endswith(extra))
        self.assertEqual(self.call("open")[0][9], 2)

    def test_edit_retry(self):
        self.call("save")
        for fault in (3, 4, 5, 9):
            original = self.path.read_bytes()
            p = self.start("edit-retry", 1, fault)
            self.assertEqual(self.read(p)[0], RESTORED)
            failed = self.read(p)
            self.assertEqual((failed[3], failed[8]), (1, 1))
            self.assertEqual(self.path.read_bytes(), original)
            self.assertEqual(self.finish(p)[0][:4], [WRITTEN, 0, 1, 0])
            self.assertEqual(self.call("open")[0][8], 1)
            self.assertEqual(self.call("undo")[1][8], 0)

    def test_restart(self):
        """The new file is the moment of a restart: all of the old session before it, all of the new one after it."""
        self.call("save", 3)
        self.finish(self.start("play"))
        extra = b"XY" + bytes([3, 0]) + b"abc"
        data = bytearray(self.path.read_bytes() + extra)
        data[5] = 7
        data[8:12] = len(data).to_bytes(4, "little")
        data[12:16] = zlib.crc32(data[:12] + data[16:]).to_bytes(4, "little")
        original = bytes(data)
        restarted = set()
        for fault in (3, 4, 5, 6, 9):  # flush, close, replace, cleanup, a full disk
            for mode in ("restart", "restart-cancel"):
                self.path.write_bytes(original)
                p = self.start(mode, 1, fault)
                self.assertEqual(self.read(p)[7:9], [1, 1])
                failed = self.read(p)
                # The program has a move that the file has not, and neither loses anything.
                self.assertEqual(
                    (failed[0], failed[3], failed[7:9]), (RETRY, 1, [1, 2]), fault
                )
                self.assertEqual(self.path.read_bytes(), original)
                saved = self.finish(p)[0]
                self.assertEqual(saved[:4], [WRITTEN, 0, 1, 0])
                opened = self.call("open")[0]
                left = [0, 0] if mode == "restart" else [1, 2]
                self.assertEqual(
                    (opened[0], opened[6:10]), (RESTORED, [3, *left, 3]), mode
                )
                kept = self.path.read_bytes()
                self.assertTrue(kept.endswith(extra))
                if mode == "restart":
                    restarted.add(kept)
        self.assertEqual(len(restarted), 1)
        for stage in (1, 2, 3, 4):  # the program ends inside the save
            self.path.write_bytes(original)
            p = self.start("restart-crash", 1, stage)
            self.read(p)
            self.assertEqual(self.read(p)[17], stage)
            self.stop(p)
            self.assertEqual(
                self.path.read_bytes(), max(restarted) if stage == 4 else original
            )
            opened = self.call("open")[0]
            self.assertEqual(
                (opened[0], opened[7:9]), (RESTORED, [0, 0] if stage == 4 else [1, 1])
            )

        # It ends right after the program itself has the new session.
        self.path.write_bytes(original)
        p = self.start("restart-ended", 1)
        self.assertEqual(self.read(p)[7:9], [1, 1])
        self.assertEqual(self.read(p)[7:9], [0, 0])
        self.stop(p)
        self.assertEqual(self.path.read_bytes(), max(restarted))
        opened = self.call("open")[0]
        self.assertEqual((opened[0], opened[6:10]), (RESTORED, [3, 0, 0, 3]))

    def settings(self):
        p = self.start("settings-are")
        self.read(p)
        p.stdin.close()
        self.rest = self.line(p)  # a sum of everything else in the file
        return p.wait(timeout=15) - 1000

    def test_settings(self):
        """Each of the seven is read by a new process, also when the first save of two fails. The second
        seven are the same ones, turned in the window while a puzzle of one's own is typed."""
        self.finish(self.start("play"))
        original, bits = self.path.read_bytes(), lambda i: 1 << (i + 1) if i else 2
        first = self.settings()
        self.assertEqual(
            first, 0b11110100
        )  # as a new file has them: only Check as I go is off
        rest = self.rest
        for turn, which in ((t, t % 7) for t in range(14)):
            for fault in (3, 5, 9):  # flush, replace, a full disk
                self.path.write_bytes(original)
                p = self.start("settings", turn + 1, fault)
                self.read(p)
                self.assertEqual(self.read(p)[0], RETRY, (which, fault))
                self.assertEqual(self.path.read_bytes(), original)
                self.assertEqual(self.finish(p)[0][0], WRITTEN)
                self.assertEqual(
                    self.settings(), first ^ bits(which) ^ bits((which + 1) % 7)
                )
                self.assertEqual(self.rest, rest)

    def test_setting_over(self):
        """A setting that is saved while the program ends, or into a file that is another one by then."""
        self.finish(self.start("play"))
        original, bits = self.path.read_bytes(), lambda i: 1 << (i + 1) if i else 2
        first = self.settings()
        rest = self.rest
        for turn, which in (
            (t, t % 7) for t in range(14)
        ):  # the second seven during an entry
            for stage in (1, 2, 3, 4):
                self.path.write_bytes(original)
                p = self.start("setting-crash", turn + 1, stage)
                self.read(p)
                self.assertEqual(self.read(p)[17], stage)
                self.stop(p)
                self.assertEqual(self.path.read_bytes() == original, stage < 4)
                self.assertEqual(
                    self.settings(), first ^ (bits(which) if stage == 4 else 0)
                )
                self.assertEqual(self.rest, rest)
            newer, damaged = bytearray(original), bytearray(original)
            newer[4] = 2
            damaged[40] ^= 1
            for other, result in (
                (bytes(newer), FUTURE),
                (bytes(damaged), QUARANTINED),
                (original[:100], QUARANTINED),
                (None, WRITTEN),
            ):
                self.path.write_bytes(original)
                p = self.start("setting-over", turn + 1)
                self.read(p), self.read(p)
                backups = set(self.path.parent.glob("*.damaged*"))
                if other is None:
                    self.path.unlink()
                else:
                    self.path.write_bytes(other)
                self.assertEqual(self.finish(p)[0][0], result, which)
                if result == FUTURE:  # what a newer Sudoku wrote stays as it is
                    self.assertEqual(self.path.read_bytes(), other)
                    continue
                self.assertEqual(self.settings(), first ^ bits(which))
                self.assertEqual(self.rest, rest)
                new = set(self.path.parent.glob("*.damaged*")) - backups
                self.assertEqual(
                    [f.read_bytes() for f in new],
                    [other] if result == QUARANTINED else [],
                )

    def test_settings_while_open(self):
        """Another process reads each of the seven while the dialog that turned it is still open, in play and
        while a puzzle of one's own is typed."""
        bits = lambda i: 1 << (i + 1) if i else 2
        more = (0x12, 0x27, 0x28, 0x23, 0x0D)  # Alt, the More menu and its last entry
        own = (0x12, 0x28, 0x23, 0x0D, 0x09, 0x20)  # the last of Difficulty, and Start
        self.finish(self.start("play"))
        original, first = self.path.read_bytes(), self.settings()
        rest = self.rest
        for entry in (False, True):
            self.path.write_bytes(original)
            ui, windows, app = self.open_window(APP)

            def send(*keys, window=windows[0], ui=ui):
                for key in keys:
                    for message in (0x104, 0x105) if key == 0x12 else (0x100, 0x101):
                        self.assertTrue(
                            ui.SendMessageTimeoutW(
                                window, message, key, 0, 2, 15000, None
                            )
                        )

            if entry:
                send(*own, 0x35)
            send(
                *more, 0x09, 0x28, 0x23, 0x0D
            )  # the last entry of the theme's menu, Dark
            expected = first ^ bits(0)
            self.assertEqual(self.settings(), expected, entry)
            for i in range(1, 7):
                send(0x09, 0x20)
                expected ^= bits(i)
                self.assertEqual(self.settings(), expected, (entry, i))
                self.assertEqual(self.rest, rest)  # the 5 went into the entry
            send(0x20)
            self.assertEqual(self.settings(), expected ^ bits(6), entry)
            send(0x20, 0x1B)
            if not entry:  # as it would have changed the puzzle that is played
                send(0x35)
                self.assertEqual(self.settings(), expected)
                self.assertNotEqual(self.rest, rest)
            self.assertTrue(
                ui.SendMessageTimeoutW(windows[0], 0x10, 0, 0, 2, 15000, None)
            )
            self.assertEqual(app.wait(timeout=15), 0)
            self.assertEqual(self.settings(), expected)

    def test_frame_theme(self):
        """What Windows draws of the window has the theme that is chosen in Settings, at once and after a restart."""
        import winreg
        from ctypes import wintypes as w

        with winreg.OpenKey(
            winreg.HKEY_CURRENT_USER,
            r"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize",
        ) as key:
            try:
                windows_dark = not winreg.QueryValueEx(key, "AppsUseLightTheme")[0]
            except FileNotFoundError:
                windows_dark = False
        dwm = ctypes.WinDLL("dwmapi")

        def dark(window):
            value = w.BOOL()
            got = dwm.DwmGetWindowAttribute(w.HWND(window), 20, ctypes.byref(value), 4)
            self.assertEqual(got, 0)
            return bool(value.value)

        def send(window, *keys):
            for key in keys:
                first = 0x104 if key == 0x12 else 0x100
                for message in (first, first + 1):
                    self.assertTrue(
                        ui.SendMessageTimeoutW(window, message, key, 0, 2, 15000, None)
                    )

        shown = [windows_dark, False, True]  # system, light, dark
        self.finish(self.start("play"))
        theme = 0
        for chosen in (2, 1, 0, 1, 2):
            ui, windows, app = self.open_window(APP)
            self.assertEqual(dark(windows[0]), shown[theme])
            # Alt, the More menu, its last entry, and in Settings the button of the theme.
            send(windows[0], 0x12, 0x27, 0x28, 0x23, 0x0D, 0x09, 0x28)
            send(windows[0], 0x24, *[0x28] * chosen, 0x0D)
            self.assertEqual(dark(windows[0]), shown[chosen], (theme, chosen))
            self.assertEqual(self.settings() & 3, chosen)
            theme = chosen
            send(windows[0], 0x1B)
            self.assertTrue(
                ui.SendMessageTimeoutW(windows[0], 0x10, 0, 0, 2, 15000, None)
            )
            self.assertEqual(app.wait(timeout=15), 0)

    def test_hidden_time(self):
        """The time that nobody sees goes on over a restart, and it is what the statistics get."""
        self.finish(self.start("save"))
        half = self.finish(self.start("timed", 1))
        self.assertEqual(half[-1][17], 20)
        clues = self.finish(self.start("timed", 2))
        self.assertGreater(clues[-1][17], half[-1][17])
        self.assertEqual(self.settings() >> 7 & 1, 1)  # and it is shown again

    def test_reset(self):
        self.finish(self.start("play"))
        original = self.path.read_bytes()
        for fault in (3, 4, 5, 6, 9):  # flush, close, replace, cleanup, a full disk
            self.path.write_bytes(original)
            p = self.start("reset", 1, fault)
            self.read(p)
            failed = self.read(p)
            self.assertEqual((failed[0], failed[3]), (RETRY, 0), fault)
            counted = self.path.read_bytes()
            self.assertNotEqual(counted, original)
            self.assertEqual(self.finish(p)[0][:4], [WRITTEN, 0, 1, 0])
            self.assertEqual(
                self.call("cleared")[1][7:9], [1, 1]
            )  # hint and history stay
        for stage in (1, 2, 3, 4):  # the program ends inside the save
            self.path.write_bytes(original)
            p = self.start("reset-crash", 1, stage)
            self.read(p)
            self.assertEqual(self.read(p)[17], stage)
            self.stop(p)
            p = self.start("cleared")
            self.read(p)
            p.stdin.close()
            self.assertEqual(p.wait(timeout=15), 0 if stage == 4 else 40)
        # The file is another one when Reset is pressed.
        self.path.write_bytes(original)
        p = self.start("reset-over")
        self.read(p), self.read(p)
        counted = self.path.read_bytes()
        self.finish(p)
        newer = bytearray(counted)
        newer[4] = 2
        damaged = bytearray(counted)
        damaged[40] ^= 1
        for other, result in (
            (bytes(newer), FUTURE),
            (bytes(damaged), QUARANTINED),
            (counted[:100], QUARANTINED),
            (original, WRITTEN),
            (None, WRITTEN),
        ):
            self.path.write_bytes(original)
            p = self.start("reset-over")
            self.read(p), self.read(p)
            backups = set(self.path.parent.glob("*.damaged*"))
            if other is None:
                self.path.unlink()
            else:
                self.path.write_bytes(other)
            self.assertEqual(self.finish(p)[0][0], result)
            if result == FUTURE:
                self.assertEqual(self.path.read_bytes(), other)
                continue
            self.call("cleared")
            new = set(self.path.parent.glob("*.damaged*")) - backups
            self.assertEqual(
                [f.read_bytes() for f in new], [other] if result == QUARANTINED else []
            )

    def test_replace(self):
        self.finish(self.start("play"))
        # With what a newer Sudoku has put behind it, which stays through each of these.
        extra = b"XY" + bytes([3, 0]) + b"abc"
        data = bytearray(self.path.read_bytes() + extra)
        data[5] = 7
        data[8:12] = len(data).to_bytes(4, "little")
        data[12:16] = zlib.crc32(data[:12] + data[16:]).to_bytes(4, "little")
        original = bytes(data)
        for seed in (1, 2, 4):  # a new puzzle, that of an older day and one's own
            for fault in (5,) if seed == 2 else (3, 4, 5, 6, 9):
                self.path.write_bytes(original)
                p = self.start("replace", seed, fault)
                self.read(p)
                failed = self.read(p)
                self.assertEqual((failed[0], failed[3]), (RETRY, 1), fault)
                self.assertEqual(self.path.read_bytes(), original)
                self.assertEqual(self.finish(p)[0][:4], [WRITTEN, 0, 1, 0])
                self.assertTrue(self.path.read_bytes().endswith(extra))
                opened = self.call("open")[0]
                self.assertEqual((opened[0], opened[7:9]), (RESTORED, [0, 0]))
        self.path.write_bytes(original)
        self.finish(self.start("replace", 3))  # the old puzzle is not made once more
        # The program ends inside the save of a new puzzle, and of one's own, which has no seed.
        for seed, stage in itertools.product((1, 4), (1, 2, 3, 4)):
            self.path.write_bytes(original)
            p = self.start("replace-crash", seed, stage)
            self.read(p)
            self.assertEqual(self.read(p)[17], stage)
            self.stop(p)
            self.assertTrue(self.path.read_bytes().endswith(extra))
            opened = self.call("open")[0]
            self.assertEqual(
                (opened[0], opened[6:9]),
                (RESTORED, [4242 * (seed == 1), 0, 0] if stage == 4 else [1, 1, 1]),
            )

    def test_made_once(self):
        """Every save, hint and credit of a Master puzzle and of today's uses the proof, and none makes it again."""
        for seed in (1, 2):
            self.finish(self.start("played", seed))

    def test_play(self):
        p = self.start("play")
        self.assertEqual(self.read(p)[0], NEW)
        self.assertEqual(self.read(p)[7:9], [1, 0])
        self.assertEqual(self.call("open")[0][7:9], [1, 0])
        self.assertEqual(self.finish(p)[0][7:9], [1, 1])
        self.assertEqual(self.call("undo")[1][7:9], [1, 0])
        self.assertEqual(self.call("open")[0][7:9], [1, 0])

    def test_close_orders(self):
        expected = {}
        for seed in (1, 2):
            self.call("save", seed)
            expected[seed] = self.path.read_bytes()
            self.path.unlink()
        for order in ((1, 2), (2, 1)):
            writers = {}
            for seed in order:
                writers[seed] = self.start("wait", seed)
                self.assertEqual(self.read(writers[seed])[0], NEW)
            for seed in order:
                self.assertEqual(self.finish(writers[seed])[0][0], WRITTEN)
                self.assertEqual(self.path.read_bytes(), expected[seed])
                self.assertEqual(self.call("open")[0][6], seed)
            self.path.unlink()

    def test_interruption(self):
        kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel.CreateJobObjectW.restype = ctypes.c_void_p
        kernel.AssignProcessToJobObject.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
        kernel.TerminateJobObject.argtypes = [ctypes.c_void_p, ctypes.c_uint]
        kernel.CloseHandle.argtypes = [ctypes.c_void_p]
        rng = random.Random(811)
        for replacing in [False, True]:
            old = None
            if replacing:
                self.call("save", 1)
                old = self.path.read_bytes()
            self.assertEqual(self.call("large", 2)[-1][0], WRITTEN)
            new = self.path.read_bytes()
            self.assertGreater(len(new), 480000)
            seen = set()
            stages = [1, 2, 3, 4] * 25
            rng.shuffle(stages)
            for attempt, stage in enumerate(stages + [0] * 100):
                if replacing:
                    self.path.write_bytes(old)
                else:
                    self.path.unlink(missing_ok=True)
                p = self.start("crash", 2, stage)
                job = kernel.CreateJobObjectW(None, None)
                self.assertTrue(job)
                try:
                    self.assertTrue(
                        kernel.AssignProcessToJobObject(job, int(p._handle))
                    )
                    self.assertEqual(self.read(p)[0], RESTORED if replacing else NEW)
                    self.assertEqual(self.read(p)[8], 1000)
                    p.stdin.close()
                    if stage:
                        observed = self.read(p)
                        self.assertEqual(observed[17], stage)
                        self.assertEqual(
                            observed[10:13], [int(stage > i) for i in (1, 2, 3)]
                        )
                        self.assertEqual(
                            bool(list(self.path.parent.glob("*.part"))), stage < 4
                        )
                        seen.add(stage)
                    time.sleep(rng.uniform(0, 0.004))
                    self.assertTrue(kernel.TerminateJobObject(job, 55))
                    self.assertEqual(p.wait(timeout=10), 55)
                finally:
                    kernel.CloseHandle(job)
                actual = self.path.read_bytes() if self.path.exists() else None
                self.assertTrue(actual in (old, new), f"partial save at {attempt}")
                if stage:
                    self.assertTrue(
                        actual == (new if stage == 4 else old), (attempt, stage)
                    )
                seen.add("old" if actual == old else "new")
                if list(self.path.parent.glob("*.part")):
                    seen.add("abandoned")
                self.assertEqual(self.call("save", 3)[-1][0], WRITTEN)
                self.assertFalse(list(self.path.parent.glob("*.part")))
                self.stop(p)
            self.assertEqual(seen, {"old", "new", 1, 2, 3, 4, "abandoned"})

    def test_sharing_and_failed_move(self):
        import _winapi

        self.call("save")
        original = self.path.read_bytes()
        for data, sharing in [(original, 0), (b"damaged", 3)]:
            self.path.write_bytes(data)
            handle = _winapi.CreateFile(str(self.path), 0x80000000, sharing, 0, 3, 0, 0)
            try:
                p = self.start("retry-open")
                self.assertEqual(
                    self.read(p)[:5], [RETRY, 4 if sharing else 5, 0, 0, 0], sharing
                )
                self.assertEqual(self.read(p)[0], INVALID)
            finally:
                _winapi.CloseHandle(handle)
            self.assertEqual(self.path.read_bytes(), data)
            retried = self.finish(p)[0]
            self.assertEqual(retried[0], RESTORED if not sharing else QUARANTINED)
            self.assertEqual(retried[4], bool(sharing))

    def test_read_failure(self):
        import msvcrt

        self.call("save")
        original = self.path.read_bytes()
        # The header is accessible, but the body cannot be read.
        with self.path.open("r+b") as stream:
            stream.seek(32)
            msvcrt.locking(stream.fileno(), msvcrt.LK_NBLCK, 1)
            p = self.start("retry-open")
            self.assertEqual(self.read(p)[:5], [RETRY, 4, 0, 0, 0])
            self.assertEqual(self.read(p)[0], INVALID)
        self.assertEqual(self.path.read_bytes(), original)
        self.assertEqual(self.finish(p)[0][0], RESTORED)

    def test_startup_recovery(self):
        import _winapi

        self.call("save")
        original = self.path.read_bytes()
        handle = _winapi.CreateFile(str(self.path) + ".lock", 0x40000000, 0, 0, 3, 0, 0)
        try:
            p = self.start("startup")
            time.sleep(2.4)
            self.assertIsNone(p.poll())
        finally:
            _winapi.CloseHandle(handle)
        self.assertEqual(self.finish(p)[0][:4], [RESTORED, 0, 1, 0])
        self.assertEqual(self.path.read_bytes(), original)

    def test_lock_timeout(self):
        import _winapi

        self.call("save")
        original = self.path.read_bytes()
        handle = _winapi.CreateFile(str(self.path) + ".lock", 0x40000000, 0, 0, 3, 0, 0)
        try:
            p = self.start("retry-open")
            self.assertEqual(self.read(p)[:5], [RETRY, 8, 0, 0, 0])
            self.assertEqual(self.read(p)[0], INVALID)
        finally:
            _winapi.CloseHandle(handle)
        self.assertEqual(self.path.read_bytes(), original)
        self.assertEqual(self.finish(p)[0][0], RESTORED)

    def test_first_write_failure(self):
        for fault in (1, 3, 4, 5, 6, 9):
            p = self.start("retry", 2, fault)
            self.assertEqual(self.read(p)[0], NEW)
            self.assertEqual(self.read(p)[:4], [RETRY, 4, 1, 1])
            self.assertFalse(self.path.exists())
            self.assertEqual(self.finish(p)[0][0], WRITTEN)
            self.assertEqual(self.call("open")[0][9], 2)
            self.path.unlink()
            # Nobody has done anything yet, and that is what the file says when it can be written.
            p = self.start("first", 2, fault)
            self.assertEqual(self.read(p)[0], NEW)
            self.assertEqual(self.read(p)[:4], [RETRY, 4, 1, 1])
            self.assertFalse(self.path.exists())
            self.assertEqual(self.finish(p)[0][0], WRITTEN)
            self.fresh()
            self.path.unlink()

    def test_folder_failure(self):
        self.path.parent.write_bytes(b"occupied")
        p = self.start("retry-open")
        self.assertEqual(self.read(p)[0], RETRY)
        self.assertEqual(self.read(p)[0], INVALID)
        self.assertEqual(self.path.parent.read_bytes(), b"occupied")
        self.path.parent.unlink()
        self.assertEqual(self.finish(p)[0][0], NEW)

    def test_read_only(self):
        self.call("save")
        original = self.path.read_bytes()
        self.path.chmod(0o444)
        try:
            p = self.start("retry", 2)
            self.assertEqual(self.read(p)[0], RESTORED)
            self.assertEqual(self.read(p)[0:4:3], [RETRY, 1])
            self.assertEqual(self.path.read_bytes(), original)
        finally:
            self.path.chmod(0o666)
        self.assertEqual(self.finish(p)[0][0], WRITTEN)
        self.assertEqual(self.call("open")[0][9], 2)

    def test_capture_output(self):
        folder = self.path.parent / "capture"
        folder.parent.mkdir()
        frame, layout = folder / "playing-dark.png", folder / "layout.json"
        for output in (1, 2):
            for fault in (1, 3, 4, 5, 9):
                with self.subTest(output=output, fault=fault):
                    self.assertEqual(self.start("capture", output, fault).wait(15), 1)
                    self.assertEqual(list(folder.parent.iterdir()), [])
            # The SDK retries a positive short write. Both files must be complete.
            self.assertEqual(self.start("capture", output, 2).wait(15), 0)
            self.assertEqual(frame.read_bytes(), b"frame")
            self.assertEqual(layout.read_bytes(), b"layout")
            frame.unlink()
            layout.unlink()
            folder.rmdir()

        import msvcrt

        folder.mkdir()
        for target in (frame, layout):
            with target.open("w+b") as f:
                f.write(b"existing")
                f.seek(0)
                msvcrt.locking(f.fileno(), msvcrt.LK_NBLCK, 8)
                self.assertEqual(self.start("capture").wait(15), 1)
                self.assertEqual(list(folder.iterdir()), [target])
            self.assertEqual(target.read_bytes(), b"existing")
            target.unlink()

    def key(self, ui, hwnd, key):
        down = ui.SendMessageTimeoutW(hwnd, 0x100, key, 0, 2, 15000, None)
        self.assertTrue(down)
        # The window can be closed by the key that went down.
        up = ui.SendMessageTimeoutW(hwnd, 0x101, key, 0, 2, 15000, None)
        self.assertTrue(up or not ui.IsWindow(hwnd))

    def close(self, ui, hwnd):
        self.assertTrue(ui.SendMessageTimeoutW(hwnd, 0x10, 0, 0, 2, 15000, None))

    def test_window_startup_failure(self):
        self.path.parent.write_bytes(b"blocked")
        for close in (True, False):
            ui, windows, app = self.open_window(APP)
            time.sleep(1)  # the retries are over, and the window says so
            self.assertIsNone(app.poll())
            if close:
                self.close(ui, windows[0])
            else:
                self.key(ui, windows[0], 27)
            self.assertEqual(app.wait(15), 1)
            self.assertEqual(self.path.parent.read_bytes(), b"blocked")
        # What docs/guide/files.md says to do then: rename that file, and nothing of it is lost.
        self.path.parent.rename(self.root / "Sudoku.old")
        ui, windows, app = self.open_window(APP)
        self.close(ui, windows[0])
        self.assertEqual(app.wait(15), 0)
        self.assertEqual((self.root / "Sudoku.old").read_bytes(), b"blocked")

    def test_kept(self):
        """Each kind of step is there after its process was ended, and can be undone there."""
        for kind in range(1, 9):
            with self.subTest(kind=kind):
                self.path.unlink(missing_ok=True)
                p = self.start("keep", kind)
                self.read(p)
                self.line(p)
                self.stop(p)
                for mode in ("same", "found", "same"):
                    p = self.start(mode, kind)
                    self.read(p)
                    p.stdin.close()
                    self.assertEqual(p.wait(timeout=30), 0, (mode, p.stdout.read()))

    def hold(self, path):
        """Keep every other program away from a file."""
        kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel.CreateFileW.restype = ctypes.c_void_p
        handle = kernel.CreateFileW(str(path), 0x80000000, 0, None, 4, 0x80, None)
        self.assertNotEqual(handle, ctypes.c_void_p(-1).value)
        held = [handle]

        def release():
            while held:
                kernel.CloseHandle(ctypes.c_void_p(held.pop()))

        self.addCleanup(release)
        return release

    def elapsed(self):
        return int.from_bytes(self.path.read_bytes()[221:229], "little")

    def fresh(self):
        """The file of a new player: Easy as the grade says too, with nothing done, chosen or counted."""
        data = self.path.read_bytes()
        self.assertEqual(data[16:19], bytes(3))  # made here, Easy, not counted
        self.assertEqual(data[39:45], bytes([0, 1, 1, 1, 1, 1]))
        self.assertEqual(data[23:39], bytes(16))  # no day and no days in a row
        self.assertEqual(data[61:231], bytes(170))  # no statistics, time, hint
        clues, board = data[231:312], data[318:804]
        self.assertEqual(data[312:316], bytes(4))  # no steps
        self.assertEqual(board[::6], clues)
        for i in range(81):  # no colour, note or excluded note
            self.assertEqual(board[1 + 6 * i : 6 + 6 * i], bytes(5))
        self.call("grade")
        self.assertEqual(self.path.read_bytes(), data)
        return clues

    def test_first_play(self):
        """A new player: an Easy puzzle of its own, with nothing done and nothing counted."""
        seen = []
        for _ in range(2):
            self.path.unlink(missing_ok=True)
            ui, windows, app = self.open_window(APP)
            seen.append(self.fresh())
            self.close(ui, windows[0])
            self.assertEqual(app.wait(15), 0)
            time.sleep(0.05)
        self.assertNotEqual(*seen)

    def test_time_is_kept(self):
        """Hidden, paused or asked to end, the time is in the file before the process is ended.

        Play never waits for the file (design/SPEC.md): one that somebody holds just then, a virus scanner too, gets
        the time of the pause at the next try, five seconds later. Only the end of the session waits for it."""
        self.call("save", 1)
        original = self.path.read_bytes()

        def minimise(ui, hwnd):
            ui.ShowWindow(hwnd, 6)

        def end(ui, hwnd):
            self.assertTrue(ui.SendMessageTimeoutW(hwnd, 0x11, 0, 0, 2, 15000, None))

        def pause(ui, hwnd):
            self.key(ui, hwnd, ord("P"))

        def lock(ui, hwnd):
            self.assertTrue(ui.SendMessageTimeoutW(hwnd, 0x2B1, 7, 0, 2, 15000, None))

        for hide, held in (
            (minimise, False),
            (end, False),
            (pause, False),
            (lock, False),
            (minimise, True),
        ):
            with self.subTest(hide=hide.__name__, held=held):
                self.path.write_bytes(original)
                ui, windows, app = self.open_window(APP)
                time.sleep(0.3)
                self.assertEqual(self.elapsed(), 123)  # nothing runs before a move
                self.key(ui, windows[0], ord("5"))
                started = self.elapsed()
                self.assertLess(started, 200)
                time.sleep(1.2)
                release = self.hold(self.path) if held else None
                hide(ui, windows[0])
                if held:
                    release()
                    self.assertEqual(self.elapsed(), started)
                kept = self.elapsed()
                tries = time.monotonic() + (0 if hide is end else 8)
                while kept == started and time.monotonic() < tries:
                    time.sleep(0.05)
                    kept = self.elapsed()
                self.assertGreater(kept, started + 1100)
                self.assertLess(kept, started + 4000)
                if hide is not end:
                    time.sleep(0.4)
                self.stop(app)
                self.assertEqual(self.elapsed(), kept)
                self.assertEqual(self.call("open")[0][8], 1)

    def test_slow_start(self):
        """The window does not wait for a file that is held, tells of it, and reads it when it is free."""
        self.call("save", 1)
        original = self.path.read_bytes()
        guard = next(self.path.parent.glob("*.lock"), Path(str(self.path) + ".lock"))
        release = self.hold(guard)
        ui, windows, app = self.open_window(APP)
        self.key(ui, windows[0], ord("5"))
        self.close(
            ui, windows[0]
        )  # nothing was read, so nothing is asked and nothing is written
        self.assertEqual(app.wait(15), 0)
        self.assertEqual(self.path.read_bytes(), original)
        release()
        release = self.hold(self.path)
        ui, windows, app = self.open_window(APP)
        time.sleep(1.5)
        self.key(ui, windows[0], ord("5"))
        self.key(ui, windows[0], 13)  # Try again, in vain
        time.sleep(1.5)
        self.assertIsNone(app.poll())
        release()
        self.assertEqual(self.path.read_bytes(), original)
        self.key(ui, windows[0], 13)
        time.sleep(1.5)
        self.assertEqual(without_place(self.path.read_bytes()), without_place(original))
        self.key(ui, windows[0], ord("5"))
        self.close(ui, windows[0])
        self.assertEqual(app.wait(15), 0)
        self.assertEqual(self.call("open")[0][8], 1)

    def test_first_frame(self):
        """The file is held for three seconds. The window is painted long before that, and has the puzzle after."""
        self.call("save", 1)
        original = self.path.read_bytes()
        guard = next(self.path.parent.glob("*.lock"), Path(str(self.path) + ".lock"))
        took = []
        while (
            len(took) < 3
        ):  # the computer may be busy with others: then all of it is done once more
            self.path.write_bytes(original)
            release = self.hold(guard)
            began = time.monotonic()
            ui, windows, app = self.open_window(APP, painted=True)
            took.append(time.monotonic() - began)
            time.sleep(max(0, began + 3 - time.monotonic()))
            release()
            end = time.monotonic() + 10
            while self.path.read_bytes() == original:
                self.assertLess(time.monotonic(), end, "the puzzle did not come")
                self.key(ui, windows[0], ord("5"))
                time.sleep(0.1)
            self.close(ui, windows[0])
            self.assertEqual(app.wait(15), 0)
            self.assertEqual(self.call("open")[0][8], 1)
            if took[-1] < 0.6:
                return
        self.fail(
            f"the first frame of a start that is held for three seconds took {took} seconds"
        )

    def test_damaged_before_a_new_start(self):
        """Its copy is kept, and the puzzle that nothing was written of is still to be saved."""
        self.call("save", 1)
        original = self.path.read_bytes()
        damaged = bytearray(original)
        damaged[40] ^= 1
        p = self.start("again-unwritten", 1)
        self.read(p)
        self.path.write_bytes(damaged)
        self.finish(p)
        self.assertEqual(without_place(self.path.read_bytes()), without_place(original))
        self.assertEqual(Path(str(self.path) + ".damaged").read_bytes(), damaged)

    def test_newer_and_damaged(self):
        self.call("save", 1)
        original = self.path.read_bytes()
        newer = original[:4] + bytes([2]) + original[5:]
        self.path.write_bytes(newer)
        ui, windows, app = self.open_window(APP)
        self.key(ui, windows[0], ord("5"))
        self.key(ui, windows[0], 27)
        self.assertEqual(app.wait(15), 1)
        self.assertEqual(self.path.read_bytes(), newer)
        self.assertFalse(Path(str(self.path) + ".damaged").exists())
        # A newer file that comes while playing seals the session, also when it goes again.
        self.path.write_bytes(original)
        ui, windows, app = self.open_window(APP)
        self.path.write_bytes(newer)
        self.key(ui, windows[0], ord("5"))
        self.path.write_bytes(original)
        self.key(ui, windows[0], ord("6"))
        self.close(ui, windows[0])
        self.assertIsNone(app.poll())
        self.key(ui, windows[0], 27)
        self.assertIsNone(app.poll())
        self.close(ui, windows[0])
        self.key(ui, windows[0], 9)
        self.key(ui, windows[0], 13)
        self.assertEqual(app.wait(15), 1)
        self.assertEqual(self.path.read_bytes(), original)
        # A damaged one is copied, and the new puzzle is saved at once.
        damaged = bytearray(original)
        damaged[100] ^= 1
        self.path.write_bytes(damaged)
        ui, windows, app = self.open_window(APP)
        copy = Path(str(self.path) + ".damaged")
        self.assertEqual(copy.read_bytes(), damaged)
        self.assertNotEqual(self.path.read_bytes()[19:23], original[19:23])
        self.close(ui, windows[0])
        self.assertEqual(app.wait(15), 0)

    def test_close_without_saving(self):
        self.call("save", 1)
        original = self.path.read_bytes()
        ui, windows, app = self.open_window(APP)
        self.path.chmod(0o444)
        self.addCleanup(lambda: self.path.exists() and self.path.chmod(0o666))
        self.key(ui, windows[0], ord("5"))
        for _ in range(2):  # Enter is Cancel
            self.close(ui, windows[0])
            self.assertIsNone(app.poll())
            self.key(ui, windows[0], 13)
            self.assertIsNone(app.poll())
        self.close(ui, windows[0])
        self.key(ui, windows[0], 9)
        self.path.chmod(0o666)  # there is room again, but the person says no
        self.key(ui, windows[0], 13)
        self.assertEqual(app.wait(15), 1)
        self.assertEqual(self.path.read_bytes(), original)
        # Each device answers in the real window. Whoever cancels goes on, and the last one ends the program.
        for last in range(4):  # mouse, touch, pen and keyboard
            with self.subTest(last=last):
                ui, windows, app = self.open_window(APP.with_name("live-window.exe"))
                self.path.chmod(0o444)
                ui.SendMessageTimeoutW(
                    windows[0], 0x100, ord("0") + 14, 0, 2, 15000, None
                )
                self.assertEqual(
                    self.line(app), b"running\n"
                )  # with a note that is not saved
                for turn in range(4 + last + 1):
                    self.close(ui, windows[0])
                    self.assertIsNone(app.poll())
                    end = turn == 4 + last
                    if end:
                        self.path.chmod(
                            0o666
                        )  # there is room again, and that changes nothing
                    ui.SendMessageTimeoutW(
                        windows[0], 0x100, ord("G") + end, 0, 2, 15000, None
                    )
                    self.assertEqual(self.line(app), b"answered\n")
                self.assertEqual(app.wait(15), 1)
                self.assertEqual(self.path.read_bytes(), original)
        # A save that works again closes without a question.
        ui, windows, app = self.open_window(APP)
        self.path.chmod(0o444)
        self.key(ui, windows[0], ord("5"))
        self.close(ui, windows[0])
        self.path.chmod(0o666)
        self.close(ui, windows[0])
        self.assertEqual(app.wait(15), 0)
        self.assertEqual(self.call("open")[0][8], 1)

    def test_place(self):
        from ctypes import wintypes as w

        ui = ctypes.WinDLL("user32", use_last_error=True)
        ui.SetThreadDpiAwarenessContext.restype = w.HANDLE
        old = ui.SetThreadDpiAwarenessContext(w.HANDLE(-4))
        self.assertTrue(old)
        self.addCleanup(ui.SetThreadDpiAwarenessContext, w.HANDLE(old))

        class Info(ctypes.Structure):
            _fields_ = [
                ("size", w.DWORD),
                ("whole", w.RECT),
                ("work", w.RECT),
                ("flags", w.DWORD),
            ]

        works = []

        @ctypes.WINFUNCTYPE(w.BOOL, w.HANDLE, w.HDC, ctypes.POINTER(w.RECT), w.LPARAM)
        def monitor(handle, dc, rect, unused):
            info = Info(ctypes.sizeof(Info))
            if ui.GetMonitorInfoW(w.HANDLE(handle), ctypes.byref(info)):
                r = info.work
                works.append((r.left, r.top, r.right, r.bottom))
            return True

        self.assertTrue(ui.EnumDisplayMonitors(None, None, monitor, 0))

        def box(hwnd):
            rect = w.RECT()
            self.assertTrue(ui.GetWindowRect(w.HWND(hwnd), ctypes.byref(rect)))
            return rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top

        def again(ending="close"):
            nonlocal windows, app
            if ending == "kill":
                self.key(ui, windows[0], ord("5"))
                self.stop(app)
            else:
                self.close(ui, windows[0])
                self.assertEqual(app.wait(15), 0)
            _, windows, app = self.open_window(APP)
            time.sleep(0.3)

        def inside(hwnd):
            x, y, wide, high = box(hwnd)
            return any(
                a <= x and b <= y and x + wide <= c and y + high <= d
                for a, b, c, d in works
            )

        self.call("save", 1)
        _, windows, app = self.open_window(APP)
        for left, top, right, bottom in works:
            self.assertTrue(
                ui.SetWindowPos(
                    w.HWND(windows[0]), None, left + 31, top + 17, 0, 0, 0x15
                )
            )
            own = box(windows[0])
            for ending in ("close", "kill"):
                again(ending)
                self.assertEqual(box(windows[0]), own)
            # Sized by hand, one pixel can go to the rounding once and none after it.
            self.assertTrue(
                ui.SetWindowPos(
                    w.HWND(windows[0]), None, 0, 0, own[2] + 43, own[3] - 29, 0x16
                )
            )
            by_hand = box(windows[0])
            again()
            first = box(windows[0])
            self.assertEqual(first[:2], by_hand[:2])
            for a, b in zip(first[2:], by_hand[2:], strict=True):
                self.assertLessEqual(abs(a - b), 3)
            again()
            self.assertEqual(box(windows[0]), first)
            # Maximised, also when it was minimised after that, with the same place under it.
            for minimise in (False, True):
                ui.ShowWindow(w.HWND(windows[0]), 3)
                if minimise:
                    ui.ShowWindow(w.HWND(windows[0]), 6)
                again()
                self.assertTrue(ui.IsZoomed(w.HWND(windows[0])))
                ui.ShowWindow(w.HWND(windows[0]), 9)
                self.assertFalse(ui.IsZoomed(w.HWND(windows[0])))
                self.assertEqual(box(windows[0]), first)
            ui.ShowWindow(w.HWND(windows[0]), 6)
            again()
            self.assertFalse(ui.IsZoomed(w.HWND(windows[0])))
            self.assertEqual(box(windows[0]), first)
            self.assertTrue(
                ui.SetWindowPos(w.HWND(windows[0]), None, 0, 0, own[2], own[3], 0x16)
            )
        self.close(ui, windows[0])
        self.assertEqual(app.wait(15), 0)
        # A screen that is gone, a window larger than any, and numbers that mean nothing.
        saved = self.path.read_bytes()
        far = 2**31 - 1
        for x, y, wide, high in (
            (90000, 90000, 1, 1),
            (-90000, 50, 600, 800),
            (works[0][0], works[0][1], 32767, 32767),
            (far, -far - 1, 0xFFFF, 0xFFFF),
        ):
            with self.subTest(x=x, wide=wide):
                data = bytearray(saved)
                data[PLACE] = b"".join(
                    n.to_bytes(4, "little", signed=n < 0) for n in (x, y, wide, high)
                )
                self.path.write_bytes(sealed(data))
                _, windows, app = self.open_window(APP)
                time.sleep(0.3)
                ui.ShowWindow(w.HWND(windows[0]), 9)
                self.assertTrue(inside(windows[0]), box(windows[0]))
                self.close(ui, windows[0])
                self.assertEqual(app.wait(15), 0)

    def open_window(self, executable, *arguments, painted=False):
        """Start it, and give back its window: when it can take input, or already when it is painted."""
        from ctypes import wintypes as w

        startup = subprocess.STARTUPINFO()
        startup.dwFlags = subprocess.STARTF_USESHOWWINDOW
        startup.wShowWindow = 4  # SW_SHOWNOACTIVATE lets the SDK paint before close
        app = subprocess.Popen(
            [executable, *arguments],
            cwd=self.root,
            env=self.env,
            startupinfo=startup,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
        )
        self.addCleanup(self.stop, app)
        ui = ctypes.WinDLL("user32", use_last_error=True)
        ui.WaitForInputIdle.argtypes = [w.HANDLE, w.DWORD]
        ui.GetWindowThreadProcessId.argtypes = [w.HWND, ctypes.POINTER(w.DWORD)]
        ui.IsWindowVisible.argtypes = [w.HWND]
        ui.IsWindow.argtypes = [w.HWND]
        ui.SendMessageTimeoutW.argtypes = [
            w.HWND,
            w.UINT,
            w.WPARAM,
            w.LPARAM,
            w.UINT,
            w.UINT,
            ctypes.c_void_p,
        ]
        if not painted:
            # Usually at once. On GitHub, from about the tenth program of a test on, Windows never says that it waits
            # for input, though it does and uses no processor. So the window is asked too, below.
            ui.WaitForInputIdle(int(app._handle), 5000)
        windows = []

        @ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
        def collect(hwnd, unused):
            pid = w.DWORD()
            ui.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
            if pid.value == app.pid and ui.IsWindowVisible(hwnd):
                name = ctypes.create_unicode_buffer(64)
                ui.GetClassNameW(w.HWND(hwnd), name, 64)
                if name.value == "ImpossibleSDK.Window":  # Windows can add its own
                    windows.append(hwnd)
            return True

        end = time.monotonic() + 15
        # Windows also says no to a desktop that has no window yet.
        while not ui.EnumWindows(collect, 0) or not windows:
            self.assertTrue(time.monotonic() < end)
            time.sleep(0.002)
        self.assertEqual(len(windows), 1)
        if not painted:
            self.assertTrue(ui.SendMessageTimeoutW(windows[0], 0, 0, 0, 2, 15000, None))
        if painted:  # the frame that waits is drawn when this comes back; the moving bar asks for the next at once
            self.assertTrue(ui.UpdateWindow(w.HWND(windows[0])))
        return ui, windows, app

    def test_screen_reader(self):
        """The released program is played by UI Automation alone, as Narrator does it, and keeps what was done."""
        self.call("save", 1)
        _, windows, app = self.open_window(APP)
        do = self.reader(windows[0])

        def step(*steps):
            for one in steps:
                self.assertEqual(do(one), "done", one)

        def heard(*expected):
            """What was told since the last time. Focus and speech come on two ways, so their order is not told."""
            self.assertEqual(
                sorted(filter(None, do("heard").split("|"))), sorted(expected)
            )

        def value(name, expected, at=1):
            found = do("get " + name).split("|")
            self.assertEqual(found[at] if at < len(found) else found, expected, name)

        def empty():
            """The first square without a number, by its row and column."""
            for column in range(1, 10):
                name = do(f"get Row 1, column {column}*").split("|")[0]
                if name.endswith(", empty"):
                    return name.removesuffix(", empty")
            self.fail("row 1 is full")

        # A step at a time, as a person does it: Windows tells nothing of an entry that has gone again.
        step("expand Difficulty")
        # First, on some computers, where the focus was when the client came, and that it went to the button. Then it
        # goes to the entry once, and that is where it stays.
        moved = do("heard").split("|")
        self.assertEqual(
            (moved.count("focus Easy"), moved[-1]), (1, "focus Easy"), moved
        )
        step("focus Medium")
        heard("focus Medium")
        step("invoke Medium")
        self.assertIn("say New puzzle, Medium.", do("heard").split("|"))
        value("Difficulty", "Medium")
        square = empty()
        step(f"select {square}*", f"set 4|{square}*")
        self.assertTrue(do("heard").split("|")[-1].startswith("say 4"))
        value(square + "*", "4")
        step("invoke Undo")
        heard("focus Undo", f"focus {square}, empty")  # the square says it itself
        value(square + "*", "")
        step("invoke Pause (P)")
        self.assertRegex(
            do("heard"),
            r"focus Resume\|say Your puzzle is hidden\. Time stopped at 00:\d\d\.$",
        )
        self.assertEqual(do(f"set 4|{square}, *"), "none")
        step("invoke Resume")
        self.assertIn("say The puzzle goes on.", do("heard"))
        # The puzzle of a day that is not today's month.
        step("expand Difficulty", "expand Puzzle of the day", "invoke Previous month")
        month = do("heard").split("|")[-1]
        self.assertRegex(month, r"^focus \w+day \d+ \w+ \d{4}$")
        step("invoke " + month.removeprefix("focus "))
        heard("focus Cancel", "say " + REPLACES)
        step("invoke Start")
        told, end = "", time.monotonic() + 60  # that puzzle may still have to be made
        while "New puzzle" not in told and time.monotonic() < end:
            told += "|" + do("heard")
        self.assertTrue(told.endswith("say New puzzle, Puzzle of the day."), told)
        value("Difficulty", "Puzzle of the day")
        # A setting, and statistics that are kept and then not.
        step("expand More", "invoke Settings")
        value("Show the timer", "1", 3)
        step("toggle Show the timer", "invoke Close")
        step("expand More", "invoke Statistics", "invoke Reset…")
        do("heard")
        step("invoke Cancel")
        heard("focus Close", "say Statistics")
        step("invoke Reset…", "invoke Reset")
        heard(
            "focus Cancel",
            "focus Close",
            "focus Reset",
            "focus Reset…",
            "say " + RESET,
            "say Statistics",
        )
        step("close Statistics")
        # Starting again, first not and then so.
        square = empty()
        step(
            f"set 7|{square}*",
            "expand More",
            "invoke Start this puzzle again",
            "invoke Cancel",
        )
        value(square + "*", "7")
        step("expand More", "invoke Start this puzzle again", "invoke Start")
        value(square + "*", "")
        step(f"set 5|{square}*")
        value(square + "*", "5")
        step("close Sudoku")
        self.assertEqual(app.wait(timeout=15), 0)

        _, windows, app = self.open_window(APP)
        do = self.reader(windows[0])
        value("Difficulty", "Puzzle of the day")
        value(square + "*", "5")
        step("expand More", "invoke Settings")
        value("Show the timer", "0", 3)
        step("close Settings", "close Sudoku")
        self.assertEqual(app.wait(timeout=15), 0)

    def steps(self, do):
        """What a client does in one line: steps that have to work, and what an element says of itself."""

        def step(*steps):
            for one in steps:
                self.assertEqual(do(one), "done", one)

        def value(name, expected, at=1):
            found = do("get " + name).split("|")
            self.assertEqual(found[at] if at < len(found) else found, expected, name)

        def told(words):
            """Wait with a bound for the expected announcement to arrive."""
            want = "say " + words
            end = time.monotonic() + 5.0
            last = ""
            while True:
                heard = [item for item in do("heard").split("|") if item]
                if heard:
                    last = heard[-1]
                    if last == want:
                        return
                if time.monotonic() >= end:
                    self.assertEqual(last, want)

        return step, value, told

    def test_client_every_command(self):
        """Each command of the released program and each refusal, by its pattern, and what of it is kept."""
        self.call("save", 1)
        _, windows, app = self.open_window(APP)
        do = self.reader(windows[0])
        step, value, told = self.steps(do)
        names = [
            do(f"get Row {r}, column {c}*").split("|")[0]
            for r in range(1, 10)
            for c in range(1, 10)
        ]
        free = [n.removesuffix(", empty") for n in names if n.endswith(", empty")]
        clue = next(n for n in names if n.endswith(", fixed"))
        one, two = free[:2]

        def refused(*steps):
            before = [do(f"get {n}*") for n in (one, two)] + [do("get Undo")]
            for what in steps:
                self.assertRegex(do(what), "^failed ", what)
            self.assertEqual(
                [do(f"get {n}*") for n in (one, two)] + [do("get Undo")], before
            )

        self.assertEqual(do("help Undo"), "There is nothing to undo.")
        refused("invoke Undo", "invoke Redo", f"set 0|{one}*", f"set x|{one}*")
        refused(f"set 12|{one}*", f"set 5|{clue}", "set 5|Difficulty", "focus Undo")
        step(f"select {one}*", "invoke 5, *")
        value(one + "*", "5")
        step("invoke Undo")
        value(one + "*", "")
        step("invoke Redo")
        value(one + "*", "5")
        step("invoke Erase")
        value(one + "*", "")
        self.assertEqual(do("help Erase"), "This square is empty.")
        do("heard")
        step("toggle Notes")
        value("Notes", "1", 3)
        step("invoke 4, *")
        told(one + ", notes 4.")
        value(one + "*", one + ", notes 4", 0)
        step("toggle Notes", "invoke Erase")
        value("Notes", "0", 3)
        do("heard")
        step("toggle 6, *")
        value("6, *", "1", 3)
        do("heard")
        step(f"invoke {two}*")
        value(two + "*", "6")
        step("toggle 6, *", "invoke Erase", "invoke Check")
        value("6, *", "0", 3)
        told("Everything is right so far.")
        step("expand More", "invoke Colour this square")
        value(two + "*", two + ", empty, orange", 0)
        step("expand More", "invoke Fill in all notes")
        self.assertIn(", notes ", do(f"get {one}*"))
        step("expand More", "keep How to play", "invoke How to play")
        for how in ("get", "invoke"):
            self.assertRegex(do("kept " + how), "^failed ")
        self.assertEqual(do("get Undo"), "none")  # the page is behind the dialog
        self.assertIn("Fill every row", do("get Fill every row*"))
        step("close How to play", "expand More", "collapse More")
        value("More", "0", 4)
        step("expand Difficulty", "expand Puzzle of the day")
        self.assertEqual(do("help Next month"), "Later puzzles are not made yet.")
        self.assertRegex(do("invoke Next month"), "^failed ")
        step("collapse Difficulty")
        # A puzzle of one's own: without a number, with one, with a clash, and given up again.
        step("expand Difficulty", "invoke Enter your own…")
        told(REPLACES)
        step("invoke Start")
        told("Type the numbers of your puzzle, then choose Start.")
        step("set 5|Row 1, column 1*", "invoke Start")
        self.assertIn("more than one solution", do("heard"))
        step("set 5|Row 1, column 2*")
        value("Row 1, column 2*", "5")
        self.assertRegex(do("invoke Undo"), "^failed ")  # an entry has no steps
        step("invoke Cancel")
        # Every switch and each theme.
        switches = [
            "Mark clashes",
            "Check as I go",
            "Highlight the same digit",
            "Highlight row, column and box",
            "Count digits left",
            "Show the timer",
        ]
        self.assertIn(", notes ", do(f"get {one}*"))
        step("expand More", "invoke Settings")
        kept = {}
        for name in switches:
            was = do("get " + name).split("|")[3]
            step("toggle " + name)
            kept[name] = "0" if was == "1" else "1"
            value(name, kept[name], 3)
        for theme in ("Dark", "Use system setting", "Light"):
            step("expand App theme", "invoke " + theme)
            value("App theme", theme)
        step("close Settings", "close Sudoku")
        self.assertEqual(app.wait(timeout=15), 0)
        _, windows, app = self.open_window(APP)
        do = self.reader(windows[0])
        step, value, told = self.steps(do)
        self.assertIn(", notes ", do(f"get {one}*"))
        step("expand More", "invoke Settings")
        value("App theme", "Light")
        for name, on in kept.items():
            value(name, on, 3)
        step("close Settings", "expand Difficulty", "invoke Enter your own…")
        told(REPLACES)
        step("invoke Cancel", "expand Difficulty", "invoke Enter your own…")
        step("invoke Start")
        puzzle = "53..7....6..195....98....6.8...6...34..8.3..17...2...6.6....28....419..5....8..79"
        for i, digit in enumerate(puzzle):
            if digit != ".":
                step(f"set {digit}|Row {i // 9 + 1}, column {i % 9 + 1}*")
        step("invoke Start")
        value("Row 1, column 1*", "Row 1, column 1, 5, fixed", 0)
        value("Row 1, column 3*", "Row 1, column 3, empty", 0)
        step("close Sudoku")
        self.assertEqual(app.wait(timeout=15), 0)

    def client_saves_nothing(self, program, trouble, original, square):
        """What a client is told while saves fail, what it can do then, and that the file is as it was."""
        _, windows, app = self.open_window(program)
        do = self.reader(windows[0])
        step, value, told = self.steps(do)
        # Asking for each name takes half a minute, and the puzzle is the same.
        square = square or next(
            n
            for n in (
                do(f"get Row {r}, column {c}*").split("|")[0]
                for r in range(1, 10)
                for c in range(1, 10)
            )
            if n.endswith(", empty")
        ).removesuffix(", empty")
        step(f"set 5|{square}*")
        before = self.path.read_bytes()
        self.assertNotEqual(before, original)

        again = "This could not be saved. Try again."
        for opened, answer in (
            (("invoke Start this puzzle again",), "Start"),
            (("invoke Statistics", "invoke Reset…"), "Reset"),
        ):
            with trouble(windows[0], app):
                step("expand More", *opened)
                do("heard")
                step("invoke " + answer)
                told(again)
                self.assertNotEqual(do("get " + again), "none")
                self.assertNotEqual(do("get Cancel"), "none")
                self.assertEqual(do("focused " + answer), "yes")
                step("invoke " + answer)  # and once more: it is said each time
                told(again)
                self.assertEqual(do("focused " + answer), "yes")
            self.assertEqual(self.path.read_bytes(), before)
            step("invoke Cancel")
            if answer == "Reset":
                step("close Statistics")
            value(square + "*", "5")
        # A setting and an entry wait for the file. Closing asks, and what is given up is not in the file.
        with trouble(windows[0], app):
            step("expand More", "invoke Settings", "toggle Show the timer")
            shown = do("get Show the timer").split("|")[3]
            step("close Settings", f"set 6|{square}*", "close Sudoku")
            self.assertNotEqual(do("get Close without saving?"), "none")
            step("invoke Cancel")
            value(square + "*", "6")
            self.assertIsNone(app.poll())
            step("close Sudoku", "invoke Close")
            self.assertEqual(app.wait(timeout=15), 1)  # not all of it is kept
        self.assertEqual(self.path.read_bytes(), before)
        # Opened again: the 5 that was kept is there, and nothing of what was given up.
        _, windows, app = self.open_window(APP)
        do = self.reader(windows[0])
        step, value, _ = self.steps(do)
        value(square + "*", "5")
        step("expand More", "invoke Settings")
        self.assertNotEqual(do("get Show the timer").split("|")[3], shown)
        step("close Settings", "close Sudoku")
        self.assertEqual(app.wait(timeout=15), 0)
        self.path.write_bytes(original)
        return square, shown

    @contextlib.contextmanager
    def small_disk(self):
        """The program's folder on a disk of 32 MB of its own. Only an administrator can make one."""

        def diskpart(*lines):
            script = whole / "diskpart.txt"
            script.write_text("\n".join(lines) + "\n", "ascii")
            done = subprocess.run(
                ["diskpart.exe", "/s", str(script)],
                check=False,
                capture_output=True,
                timeout=120,
            )
            self.assertEqual(done.returncode, 0, done.stdout.decode(errors="replace"))

        whole, path, env = self.root, self.path, self.env
        used = ctypes.WinDLL("kernel32").GetLogicalDrives()
        letter = next(c for c in "SUVWXY" if not used >> ord(c) - ord("A") & 1)
        image = whole / "small.vhd"
        chosen = f'select vdisk file="{image}"'
        diskpart(f'create vdisk file="{image}" maximum=32')
        try:
            diskpart(
                chosen,
                "attach vdisk",
                "create partition primary",
                "format fs=ntfs quick",
                f"assign letter={letter}",
            )
            self.root = Path(letter + ":\\")
            self.path = self.root / path.relative_to(whole)
            self.env = dict(env, LOCALAPPDATA=str(self.root))
            self.path.parent.mkdir()
            yield
        finally:
            self.root, self.path, self.env = whole, path, env
            diskpart(chosen, "detach vdisk")

    def test_client_when_saving_fails(self):
        """A held file, a refused write and a full disk: it is said, the question stays, and nothing is lost."""
        import _winapi

        self.call("play")
        original = self.path.read_bytes()

        @contextlib.contextmanager
        def held(hwnd, app):
            handle = _winapi.CreateFile(str(self.path), 0x80000000, 0, 0, 3, 0, 0)
            try:
                yield
            finally:
                _winapi.CloseHandle(handle)

        @contextlib.contextmanager
        def refused(hwnd, app):
            """Nobody may make a file in the folder or write one that is there: Windows says "access denied"."""
            folder, everyone = self.path.parent, "*S-1-1-0"

            def rights(*words):
                subprocess.run(
                    ["icacls.exe", *words], check=True, capture_output=True, timeout=30
                )

            rights(str(folder), "/deny", everyone + ":(OI)(CI)(WD,AD)")
            try:
                with self.assertRaises(PermissionError):
                    (folder / "probe").write_bytes(b"")
                yield
            finally:
                rights(str(folder), "/remove:d", everyone)

        @contextlib.contextmanager
        def full(hwnd, app):
            """The same window, linked with the SDK's storage that can be full: it writes a part and stops."""

            def turn(said):
                self.key(ctypes.WinDLL("user32"), hwnd, ord("D"))
                self.assertEqual(self.line(app), said)

            turn(b"full\n")
            try:
                yield
            finally:
                if app.poll() is None:
                    turn(b"free\n")

        @contextlib.contextmanager
        def filled(hwnd, app):
            """Windows itself has no room left on the disk for as much as the program has to write."""
            filler, probe = self.root / "filler", self.root / "probe"
            with filler.open("wb", buffering=0) as f:
                for size in (1 << 20, 1 << 12):
                    with contextlib.suppress(OSError):
                        while f.write(bytes(size)) == size:
                            pass
            with self.assertRaises(OSError) as error:
                probe.write_bytes(bytes(len(original)))
            self.assertEqual(error.exception.errno, errno.ENOSPC)
            probe.unlink()
            try:
                yield
            finally:
                filler.unlink()

        square = None
        for program, trouble in (
            (APP, held),
            (APP, refused),
            (EXE.with_name("close-fixture.exe"), full),
        ):
            with self.subTest(trouble.__name__):
                square, shown = self.client_saves_nothing(
                    program, trouble, original, square
                )
        if HOSTED:  # this account is an administrator there
            with self.subTest("filled"), self.small_disk():
                self.path.write_bytes(original)
                self.client_saves_nothing(APP, filled, original, square)
        self.assertEqual(self.path.read_bytes(), original)
        # Done again with nothing in the way, and the program ended from outside right after it.
        _, windows, app = self.open_window(APP)
        do = self.reader(windows[0])
        step, value, _ = self.steps(do)
        step(
            f"set 5|{square}*",
            "expand More",
            "invoke Settings",
            "toggle Show the timer",
        )
        value("Show the timer", shown, 3)
        step("close Settings", f"set 7|{square}*")
        self.stop(app)
        _, windows, app = self.open_window(APP)
        do = self.reader(windows[0])
        step, value, _ = self.steps(do)
        value(square + "*", "7")
        step("expand More", "invoke Start this puzzle again", "invoke Start")
        value(square + "*", "")
        self.stop(app)
        _, windows, app = self.open_window(APP)
        do = self.reader(windows[0])
        step, value, _ = self.steps(do)
        value(square + "*", "")
        step("expand More", "invoke Settings")
        value("Show the timer", shown, 3)

    def test_client_large_text(self):
        """With text of twice the size, on each kind of monitor, the last of everything can be found and used."""
        self.call("save", 1)
        live = APP.with_name("live-window.exe")
        ui, windows, app = self.open_window(live, "text", "200")
        do = self.reader(windows[0])
        step, value, _ = self.steps(do)
        ui.SetWindowPos.argtypes = (
            [ctypes.c_void_p] * 2 + [ctypes.c_int] * 4 + [ctypes.c_uint]
        )
        ui.GetDpiForWindow.argtypes = [ctypes.c_void_p]
        ui.SetThreadDpiAwarenessContext.argtypes = [ctypes.c_void_p]
        ui.SetThreadDpiAwarenessContext.restype = ctypes.c_void_p
        self.assertTrue(ui.SetThreadDpiAwarenessContext(-4))  # each monitor as it is
        for dpi, (x, y) in sorted(self.monitors().items()):
            # On top, for what lies over it would be found instead.
            self.assertTrue(ui.SetWindowPos(windows[0], -1, x + 10, y + 10, 0, 0, 0x11))
            self.assertEqual(ui.GetDpiForWindow(windows[0]), dpi)
            with self.subTest(dpi=dpi):
                corner = do("get Row 9, column 9*").split("|")[0]
                self.assertEqual(do("where " + corner), "seen|" + corner)
                step("expand More")
                self.assertEqual(do("where Settings"), "seen|Settings")
                step("invoke Settings")
                last = "Show the timer"
                self.assertTrue(do("where " + last).startswith("out of sight|"))
                self.assertRegex(do("focus " + last), "^failed ")
                step("scroll " + last)
                self.assertEqual(do("where " + last), "seen|" + last)
                was = do("get " + last).split("|")[3]
                step("focus " + last, "toggle " + last)
                value(last, "0" if was == "1" else "1", 3)
                step("scroll App theme")
                self.assertEqual(do("where App theme"), "seen|App theme")
                self.assertTrue(do("where " + last).startswith("out of sight|"))
                step("close Settings", "expand More", "invoke How to play")
                line = "Every puzzle has exactly one*"
                name = do("get " + line).split("|")[0]
                self.assertTrue(do("where " + line).startswith("out of sight|"))
                step("scroll " + line)
                self.assertEqual(do("where " + line), "seen|" + name)
                step("close How to play")
        step("close Sudoku")
        self.assertEqual(app.wait(timeout=15), 0)

    def monitors(self):
        """A corner of one monitor for each scale that this desktop has."""
        from ctypes import wintypes as w

        ui, shcore = ctypes.WinDLL("user32"), ctypes.WinDLL("shcore")
        found = {}

        @ctypes.WINFUNCTYPE(w.BOOL, w.HANDLE, w.HDC, ctypes.POINTER(w.RECT), w.LPARAM)
        def monitor(handle, dc, rect, unused):
            x, y = w.UINT(), w.UINT()
            shcore.GetDpiForMonitor(
                w.HANDLE(handle), 0, ctypes.byref(x), ctypes.byref(y)
            )
            found.setdefault(x.value, (rect.contents.left, rect.contents.top))
            return True

        self.assertTrue(ui.EnumDisplayMonitors(None, None, monitor, 0))
        return found

    def test_client_at_the_wrong_moment(self):
        """An element that has gone is refused, and a client that never stops reading holds nothing up."""
        self.call("save", 1)
        _, windows, app = self.open_window(APP)
        do = self.reader(windows[0])
        self.assertEqual(do("grid Sudoku grid"), "81 of 9 by 9")

        def gone(name, *leave):
            self.assertEqual(do("keep " + name), "done")
            for one in leave:
                self.assertEqual(do(one), "done", one)
            for how in ("get", "invoke", "select"):
                self.assertRegex(do("kept " + how), "^failed ", (name, how))

        self.assertEqual(do("expand Difficulty"), "done")
        gone("Hard", "collapse Difficulty")
        gone("Row 1, column 2*", "invoke Pause (P)")
        self.assertEqual(do("invoke Resume"), "done")
        gone("Row 1, column 2*", "expand Difficulty", "invoke Medium")
        gone("Undo" if "none" not in do("get Undo") else "Hint", "close Sudoku")
        self.assertEqual(app.wait(timeout=15), 0)

        for n in range(20):
            _, windows, app = self.open_window(APP)
            readers = [self.client(windows[0], "read") for _ in range(2)]
            for p in readers:
                self.assertEqual(self.line(p), b"ready\r\n")
            time.sleep(n * 0.02)
            self.key(ctypes.WinDLL("user32"), windows[0], ord("P"))
            self.close(ctypes.WinDLL("user32"), windows[0])
            self.assertEqual(app.wait(timeout=15), 0, n)
            for p in readers:
                self.assertEqual(p.wait(timeout=15), 0, n)
            if n == 19:
                self.assertGreater(int(self.line(readers[0])), 0)

    def client(self, hwnd, *how):
        """Another process that knows the window only through UI Automation."""
        p = subprocess.Popen(
            [EXE.with_name("uia-client.exe"), str(hwnd), *how],
            cwd=self.root,
            env=self.env,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
        )
        self.addCleanup(self.stop, p)
        return p

    def reader(self, hwnd):
        """A client that takes a step at a time. Each call is one and its answer."""
        p = self.client(hwnd)

        def answer():
            return self.line(p).decode("utf-8").rstrip("\r\n")

        def do(step):
            p.stdin.write(step.encode("utf-8") + b"\n")
            p.stdin.flush()
            return answer()

        self.assertEqual(answer(), "ready")
        return do

    def test_client_hears_this_program_alone(self):
        """Windows tells a client of the focus in every program, and in windows of its own that it puts over one."""
        self.call("save", 1)
        clients = []
        for name in ("one", "other"):
            folder = self.root / name
            folder.mkdir()
            self.env = dict(self.env, LOCALAPPDATA=str(folder))
            _, windows, _ = self.open_window(APP)
            clients.append(self.reader(windows[0]))
        one, other = clients
        for do in clients:
            do("heard")
        self.assertEqual(other("expand Difficulty"), "done")
        self.assertEqual(other("heard").split("|")[-1], "focus Easy")
        self.assertEqual(one("heard"), "")

    def test_live_paints(self):
        from ctypes import wintypes as w

        ui = ctypes.WinDLL("user32", use_last_error=True)
        ui.CreateWindowExW.argtypes = [ctypes.wintypes.DWORD, ctypes.wintypes.LPCWSTR, ctypes.wintypes.LPCWSTR]
        ui.CreateWindowExW.argtypes += [ctypes.wintypes.DWORD] + [ctypes.c_int] * 4
        ui.CreateWindowExW.argtypes += [ctypes.wintypes.HWND] + [ctypes.c_void_p] * 3
        ui.CreateWindowExW.restype = ctypes.wintypes.HWND
        ui.UpdateWindow.argtypes = ui.DestroyWindow.argtypes = [ctypes.wintypes.HWND]
        ui.SetThreadDpiAwarenessContext.restype = w.HANDLE
        old = ui.SetThreadDpiAwarenessContext(w.HANDLE(-4))
        self.assertTrue(old)
        self.addCleanup(ui.SetThreadDpiAwarenessContext, w.HANDLE(old))
        monitors = {}
        shcore = ctypes.WinDLL("shcore")

        @ctypes.WINFUNCTYPE(w.BOOL, w.HANDLE, w.HDC, ctypes.POINTER(w.RECT), w.LPARAM)
        def monitor(handle, dc, rect, unused):
            x, y = w.UINT(), w.UINT()
            if shcore.GetDpiForMonitor(
                w.HANDLE(handle), 0, ctypes.byref(x), ctypes.byref(y)
            ):
                return False
            monitors.setdefault(x.value, (rect.contents.left, rect.contents.top))
            return True

        self.assertTrue(ui.EnumDisplayMonitors(None, None, monitor, 0))
        self.assertTrue(monitors)
        # Use a repeatable puzzle with room for two placements of the same digit.
        self.assertEqual(self.call("save", 1)[-1][0], WRITTEN)
        ui, windows, app = self.open_window(APP.with_name("live-window.exe"))
        # Its times are the program's own, so nothing of ordinary priority may take the processor from it.
        kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        self.assertTrue(kernel.SetPriorityClass(w.HANDLE(int(app._handle)), 0x80))
        hwnd = w.HWND(windows[0])

        def paint(step, limit=15):
            # Without the flag that gives up on a hung window: Windows takes one for hung whose last step
            # went on for five seconds, for a moment after that step has said its line.
            self.assertTrue(
                ui.SendMessageTimeoutW(
                    hwnd, 0x100, ord("0") + step, 0, 0, limit * 1000, None
                )
            )
            return self.line(app, limit)

        def arm(require_paint=False):
            key = ord("0") + (27 if require_paint else 26)
            self.assertTrue(
                ui.SendMessageTimeoutW(hwnd, 0x100, key, 0, 0, 15000, None)
            )

        baseline = {}
        verified = set()
        for dpi, (x, y) in sorted(monitors.items()):
            arm(require_paint=(ui.GetDpiForWindow(hwnd) != dpi))
            self.assertTrue(ui.SetWindowPos(hwnd, None, x + 10, y + 10, 0, 0, 0x15))
            self.assertEqual(ui.GetDpiForWindow(hwnd), dpi)
            self.assertTrue(ui.UpdateWindow(hwnd))
            self.assertEqual(paint(25), b"parts ok\n")
            samples = []
            for step in range(6):
                number, scale, left, right = map(int, paint(step).split())
                self.assertEqual((number, scale), (step, dpi))
                samples.append((left, right))
            dark, light, contrast, inactive, opaque, fallback = samples
            self.assertNotEqual(dark, light)
            self.assertEqual(contrast[0], contrast[1])
            self.assertEqual(inactive[0], inactive[1])
            self.assertNotEqual(dark[0], dark[1])
            self.assertEqual(dark[0] >> 24, 204)
            self.assertEqual(opaque[0] >> 24, 255)
            self.assertEqual(fallback, opaque)
            for theme in ("dark", "light"):
                dest = self.root / f"{dpi}-{theme}"
                child = subprocess.Popen(
                    [
                        APP.with_name("Sudoku-capture.exe"),
                        "--design-state",
                        "playing",
                        "--theme",
                        theme,
                        "--out",
                        dest,
                        "--monitor",
                        f"{x + 10},{y + 10}",
                    ],
                    cwd=self.root,
                    env=self.env,
                    stdin=subprocess.PIPE,
                    stdout=subprocess.PIPE,
                )
                self.addCleanup(self.stop, child)
                self.assertEqual(child.wait(20), 0)
                self.assertEqual(child.stdout.read().strip(), str(dpi).encode())
                pair = (
                    (dest / f"playing-{theme}.png").read_bytes(),
                    (dest / "layout.json").read_bytes(),
                )
                for expected, actual in zip(
                    baseline.setdefault(theme, pair), pair, strict=True
                ):
                    self.assertTrue(expected == actual, f"{theme} differs at {dpi} DPI")
            self.assertEqual(paint(7), b"grid recovered and repainted\n")
            # On this screen, then once it was minimised, and once another window had covered it.
            self.assertTrue(ui.UpdateWindow(hwnd))
            self.assertEqual(paint(25), b"parts ok\n")
            ui.ShowWindow(hwnd, 6)
            self.assertTrue(ui.IsIconic(hwnd))
            arm()
            ui.ShowWindow(hwnd, 9)
            self.assertTrue(ui.UpdateWindow(hwnd))
            self.assertEqual(paint(25), b"parts ok\n")
            over = ctypes.wintypes.RECT()
            self.assertTrue(ui.GetWindowRect(hwnd, ctypes.byref(over)))
            cover = ui.CreateWindowExW(
                *(8, "STATIC", None, 0x90000000, over.left + 40, over.top + 60),
                *(200, 300, None, None, None, None),
            )
            self.assertTrue(cover)
            self.assertTrue(ui.UpdateWindow(cover))
            arm()
            self.assertTrue(ui.DestroyWindow(cover))
            self.assertTrue(ui.UpdateWindow(hwnd))
            self.assertEqual(paint(25), b"parts ok\n")
            verified.add(dpi)
            print(
                f"live window {dpi} DPI, six paints, capture process reported {dpi} DPI for both matching themes",
                file=sys.stderr,
            )
        # GitHub's Windows has one screen, at 100 percent, so its run proves nothing about another scale and
        # says so. Everywhere else both have to be there.
        if HOSTED and 144 not in verified:
            print("no screen at 144 DPI: only a run on a PC proves it", file=sys.stderr)
        scales = {96} if HOSTED else {96, 144}
        self.assertFalse(scales - verified, f"needs a screen at each of {scales} DPI")
        self.assertEqual(paint(8), b"idle hold ok\n")
        self.assertEqual(paint(9), b"daily credit ok\n")
        # Some two hundred moves, each written through to the disk.
        self.assertEqual(paint(10, 60), b"solved in every way\n")
        # At 100 percent the page and its message have room on the screen.
        x, y = monitors[96]
        self.assertTrue(ui.SetWindowPos(hwnd, None, x + 10, y + 10, 0, 0, 0x15))
        for _ in ("mouse", "touch", "pen", "keyboard", "everything else"):
            self.assertEqual(paint(11, 60), b"messages ok\n")
        for _ in range(4):  # mouse, touch, pen and keyboard
            self.assertEqual(paint(21, 240), b"menus ok\n")
            self.assertEqual(paint(20, 240), b"controls ok\n")
        # Away for longer than the clock may go on, by Windows' own minimising. It does not resume by itself.
        self.assertEqual(paint(14), b"running\n")
        ui.ShowWindow(hwnd, 6)
        self.assertTrue(ui.IsIconic(hwnd))
        time.sleep(1)
        ui.ShowWindow(hwnd, 9)
        self.assertEqual(paint(14), b"paused\n")

        def size():
            rect = w.RECT()
            self.assertTrue(ui.GetClientRect(hwnd, ctypes.byref(rect)))
            return rect.right, rect.bottom

        def outer():
            rect = w.RECT()
            self.assertTrue(ui.GetWindowRect(hwnd, ctypes.byref(rect)))
            return rect.right - rect.left, rect.bottom - rect.top

        def screens():
            found = []

            @ctypes.WINFUNCTYPE(
                w.BOOL, w.HANDLE, w.HDC, ctypes.POINTER(w.RECT), w.LPARAM
            )
            def screen(handle, dc, rect, unused):
                info = (w.DWORD * 10)(40)  # the size, the screen, its work area, flags
                self.assertTrue(ui.GetMonitorInfoW(w.HANDLE(handle), info))
                found.append(tuple(ctypes.c_int(n).value for n in info[5:9]))
                return True

            self.assertTrue(ui.EnumDisplayMonitors(None, None, screen, 0))
            return found

        def message(before, during):
            self.assertEqual(size(), before)
            self.assertEqual(paint(12), b"shown\n")
            self.assertEqual(size(), during)
            self.assertEqual(paint(12), b"closed\n")
            self.assertEqual(size(), before)

        message((450, 656), (450, 752))
        self.assertEqual(paint(13), b"room ok\n")
        # A window sized by hand keeps its size, and one brought back follows its messages again.
        width, height = outer()
        there = w.RECT()
        self.assertTrue(ui.GetWindowRect(hwnd, ctypes.byref(there)))
        at = there.left, there.top
        for wide, high in ((50, 0), (0, 44)):
            self.assertTrue(
                ui.SetWindowPos(hwnd, None, 0, 0, width + wide, height + high, 0x16)
            )
            message((450 + wide, 656 + high), (450 + wide, 656 + high))
        self.assertTrue(ui.SetWindowPos(hwnd, None, 0, 0, width, height, 0x16))
        message((450, 656), (450, 752))
        # Sized by hand while a message shows, and brought back after it went: the next message is followed again.
        self.assertEqual(paint(12), b"shown\n")
        self.assertTrue(
            ui.SetWindowPos(hwnd, None, 0, 0, width + 50, height + 20, 0x16)
        )
        self.assertEqual(paint(12), b"closed\n")
        self.assertEqual(size(), (500, 676))
        self.assertTrue(ui.SetWindowPos(hwnd, None, 0, 0, width, height, 0x16))
        message((450, 656), (450, 752))
        # Beside another program it has half of the screen, on each screen and at its scale.
        for work in screens():
            half = work[0], work[1], (work[2] - work[0]) // 2, work[3] - work[1]
            # A screen of another scale has its say in the size first.
            for _ in range(2):
                self.assertTrue(ui.SetWindowPos(hwnd, None, *half, 0x14))
            message(size(), size())
            self.assertEqual(outer(), half[2:])
        for _ in range(2):
            self.assertTrue(ui.SetWindowPos(hwnd, None, *at, width, height, 0x14))
        message((450, 656), (450, 752))
        # A message that found no room, or the window of another scale, is followed where there is room for it.
        if 144 in monitors:
            there = monitors[144]
            self.assertTrue(
                ui.SetWindowPos(hwnd, None, there[0] + 10, there[1] + 10, 0, 0, 0x15)
            )
            self.assertEqual(paint(12), b"shown\n")
            self.assertIn(size(), ((675, 984), (675, 1128)))
            self.assertTrue(ui.SetWindowPos(hwnd, None, *at, 0, 0, 0x15))
            self.assertEqual(size(), (450, 752))
            self.assertEqual(paint(12), b"closed\n")
            self.assertEqual(size(), (450, 656))
        ui.ShowWindow(hwnd, 3)
        self.assertTrue(ui.IsZoomed(hwnd))
        message(size(), size())
        self.assertTrue(ui.IsZoomed(hwnd))
        ui.ShowWindow(hwnd, 9)
        message((450, 656), (450, 752))
        # Every size: all is reached at 320 x 480, and what was played stands.
        margin = width - 450, height - 656

        def make(wide, high):
            self.assertTrue(
                ui.SetWindowPos(
                    hwnd, None, 0, 0, wide + margin[0], high + margin[1], 0x16
                )
            )

        make(100, 100)
        self.assertEqual(size(), (320, 320))
        make(320, 480)
        self.assertEqual(size(), (320, 480))
        # Every control by a finger alone and by the keyboard alone, up to a solved puzzle and a new one.
        self.assertEqual(paint(17, 90), b"sizes ok\n")
        make(320, 500)
        self.assertEqual(paint(17), b"sizes ok\n")
        ui.ShowWindow(hwnd, 3)
        self.assertEqual(paint(17), b"sizes ok\n")
        ui.ShowWindow(hwnd, 9)
        self.assertEqual(size(), (320, 500))
        make(450, 656)
        self.assertEqual(paint(17), b"sizes ok\n")
        self.assertEqual(paint(17), b"sizes ok\n")
        # Sized by Windows between two sizes, as by a person who drags the edge. A step is over when its frame is
        # drawn and given to Windows. Only 1920 x 1080 is judged. The screen of GitHub is smaller: the steps are
        # taken there as well, and the test says that this size was not measured. Any other computer has to have it.
        ui.SetWindowPos(hwnd, None, x, y, 0, 0, 0x15)
        large = min(1920, ui.GetSystemMetrics(78)), min(1080, ui.GetSystemMetrics(79))
        self.assertEqual(paint(17), b"counting\n")
        took, times = [], 21
        for i in range(2 * times):
            wide, high = (large[0] - 40, large[1] - 40) if i % 2 else large
            start = time.perf_counter()
            make(wide, high)
            self.assertTrue(ui.UpdateWindow(hwnd))
            if not i % 2:
                took.append(1000 * (time.perf_counter() - start))
                self.assertEqual(size(), large)
        self.assertEqual(paint(17), b"drawn %d %d %d\n" % (*large, times))
        median = statistics.median(took)
        print(
            f"a step to {large[0]} x {large[1]} takes {median:.1f} ms", file=sys.stderr
        )
        if large == (1920, 1080):
            self.assertLessEqual(median, 50)
        else:
            github = os.environ.get("GITHUB_ACTIONS") == "true"
            self.assertTrue(github, "no screen for 1920 x 1080")
            print("a step to 1920 x 1080 is not measured here", file=sys.stderr)
        # A change of Windows in the middle of something, at 320 x 480, where the page scrolls.
        make(320, 480)
        far = monitors.get(144)  # GitHub has one screen
        for moment in (
            "a held pen",
            "a finger that scrolls",
            "a page that runs on",
            "a menu",
            "the calendar",
            "a dialog",
            "a making",
            "half an own puzzle",
        ):
            if not far:
                break
            with self.subTest(moment=moment):
                self.assertEqual(paint(18), b"change ok\n", "text, contrast or motion")
                self.assertTrue(
                    ui.SetWindowPos(hwnd, None, far[0] + 10, far[1] + 10, 0, 0, 0x15)
                )
                self.assertEqual(ui.GetDpiForWindow(hwnd), 144)
                self.assertEqual(paint(18), b"change ok\n", "scale")
                self.assertTrue(ui.SetWindowPos(hwnd, None, x + 10, y + 10, 0, 0, 0x15))
                self.assertEqual(size(), (320, 480))
                self.assertEqual(paint(18), b"change ok\n")
                make(450, 656)
                self.assertEqual(paint(18), b"change ok\n", "room")
                make(320, 480)
        # Every state of the design, by input alone, has what the design has.
        make(450, 656)

        months = "Jan|Feb|Mar|Apr|May|Jun|Jul|Aug|Sep|Oct|Nov|Dec"

        def shown(names):
            """Without the days, numbers and sentences that belong to a puzzle or to the day of the test."""
            kept = (
                re.sub(rf"\d+( ({months}))?", "#", name)
                for name in names
                if not name.startswith("Row ")
            )
            return {name for name in kept if name and "." not in name} - {
                "Sudoku",
                "Sudoku grid",
                "win",
                "veil",
            }

        design = json.loads((ROOT / "design/layout.json").read_text(encoding="utf-8"))
        for state in (
            "playing",
            "all-notes",
            "hint",
            "clash",
            "solved",
            "paused",
            "own-puzzle",
            "colours-and-lock",
            "new-puzzle",
            "difficulty-menu",
            "more-menu",
            "statistics",
            "how-to-play",
            "settings",
        ):
            with self.subTest(state=state):
                names = paint(19).decode().rstrip("\n").split("\t")
                self.assertEqual(
                    shown(names), shown(item["name"] for item in design[state]["items"])
                )
        # Nothing was shown in all this that mouse, touch, pen and keyboard have not each used.
        self.assertEqual(paint(19).decode().rstrip("\n").split("\t"), [""])
        self.assertEqual(paint(6), b"draw failed\n")
        self.assertEqual(app.wait(15), 1)

    def test_close_while_making(self):
        self.call("play")
        original = self.path.read_bytes()
        ui, windows, app = self.open_window(APP.with_name("live-window.exe"))
        self.assertTrue(
            ui.SendMessageTimeoutW(windows[0], 0x100, ord("0") + 15, 0, 2, 15000, None)
        )
        self.assertEqual(self.line(app), b"making\n")
        start = time.monotonic()
        ui.SendMessageTimeoutW(windows[0], 0x10, 0, 0, 2, 15000, None)
        self.assertEqual(app.wait(15), 0)
        self.assertLess(time.monotonic() - start, 2)
        self.assertEqual(self.call("open")[0][:9], [RESTORED, 0, 1, 0, 0, 0, 1, 1, 1])
        self.assertEqual(len(self.path.read_bytes()), len(original))

    def test_close_unsaved_while_making(self):
        """A move that is not on the disk yet is never lost to a making: the window stays until it is."""
        import _winapi

        self.call("play")
        original = self.path.read_bytes()
        ui, windows, app = self.open_window(APP.with_name("live-window.exe"))

        def send(message, key=0):
            self.assertTrue(
                ui.SendMessageTimeoutW(windows[0], message, key, 0, 2, 15000, None)
            )

        # Open for reading and shared with nobody.
        handle = _winapi.CreateFile(str(self.path), 0x80000000, 0, 0, 3, 0, 0)
        try:
            send(0x100, 0x2E)  # the entry goes
            send(0x100, ord("0") + 15)
            self.assertEqual(self.line(app), b"making\n")
            send(0x10)
            self.assertIsNone(app.poll())
            self.assertTrue(ui.IsWindowVisible(windows[0]))
        finally:
            _winapi.CloseHandle(handle)
        self.assertEqual(self.path.read_bytes(), original)
        start = time.monotonic()
        send(0x10)
        self.assertEqual(app.wait(15), 0)
        self.assertLess(time.monotonic() - start, 2)
        self.assertEqual(self.call("open")[0][8], 2)  # the entry and what took it away

    def test_making_ends_untouched(self):
        """Little motion, no clock and nobody at the window: the puzzle comes, and a failure is told."""
        self.call("play")
        ui, windows, app = self.open_window(APP.with_name("live-window.exe"))
        for told in (b"not made\n", b"arrived\n"):
            self.assertTrue(
                ui.SendMessageTimeoutW(
                    windows[0], 0x100, ord("0") + 22, 0, 2, 15000, None
                )
            )
            self.assertEqual(self.line(app), b"making\n")
            got = self.line(app)
            self.assertEqual(got, told)

    def test_end_while_typing(self):
        self.call("play")
        original = self.path.read_bytes()
        for close in (True, False):
            ui, windows, app = self.open_window(APP.with_name("live-window.exe"))
            self.assertTrue(
                ui.SendMessageTimeoutW(
                    windows[0], 0x100, ord("0") + 16, 0, 2, 15000, None
                )
            )
            self.assertEqual(self.line(app), b"typing\n")
            if close:
                ui.SendMessageTimeoutW(windows[0], 0x10, 0, 0, 2, 15000, None)
                self.assertEqual(app.wait(15), 0)
            else:
                self.stop(app)
            self.assertEqual(
                without_place(self.path.read_bytes()), without_place(original)
            )

    def test_title_bar(self):
        """The title bar is ours, and Windows still answers for everything it owns there."""
        from ctypes import wintypes as w

        class Thread(ctypes.Structure):
            _fields_ = [
                ("size", w.DWORD),
                ("flags", w.DWORD),
                ("windows", w.HWND * 6),
                ("caret", w.RECT),
            ]

        self.call("save", 1)
        ui, windows, app = self.open_window(APP)
        ui.SetThreadDpiAwarenessContext.restype = w.HANDLE
        old = ui.SetThreadDpiAwarenessContext(w.HANDLE(-4))
        self.assertTrue(old)
        self.addCleanup(ui.SetThreadDpiAwarenessContext, w.HANDLE(old))
        hwnd = w.HWND(windows[0])
        ui.FindWindowExW.restype = w.HWND
        ui.FindWindowExW.argtypes = [w.HWND, w.HWND, w.LPCWSTR, w.LPCWSTR]
        ui.PostMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]
        icon, title, client, buttons = 3, 2, 1, [8, 9, 20]

        def send(message, key, point=0):
            answer = ctypes.c_size_t()
            self.assertTrue(
                ui.SendMessageTimeoutW(
                    hwnd, message, key, point, 2, 15000, ctypes.byref(answer)
                )
            )
            return answer.value

        def bounds():
            rect = w.RECT()
            self.assertTrue(ui.GetWindowRect(hwnd, ctypes.byref(rect)))
            return rect.left, rect.top, rect.right, rect.bottom

        def at(x, y):
            """A place in the window's own units as the screen point of a mouse message."""
            scale = ui.GetDpiForWindow(hwnd) / 96
            p = w.POINT(int(x * scale), int(y * scale))
            self.assertTrue(ui.ClientToScreen(hwnd, ctypes.byref(p)))
            return (p.y & 0xFFFF) << 16 | (p.x & 0xFFFF)

        def check():
            for x, y, expected in (
                (24, 16, icon),
                (17, 23, icon),
                (14, 16, title),
                (40, 16, title),
                (60, 16, title),
                (300, 16, title),
                (60, 30, title),
                (60, 33, client),
                (60, 52, client),
                (420, 52, client),
                (100, 100, client),
            ):
                self.assertEqual(send(0x84, 0, at(x, y)), expected, (x, y))
            found = [send(0x84, 0, at(x, 16)) for x in range(312, 449, 2)]
            seen = [h for i, h in enumerate(found) if not i or h != found[i - 1]]
            self.assertEqual([h for h in seen if h != title], buttons)

        def client_size():
            rect = w.RECT()
            self.assertTrue(ui.GetClientRect(hwnd, ctypes.byref(rect)))
            dpi = ui.GetDpiForWindow(hwnd)
            return round(rect.right * 96 / dpi), round(rect.bottom * 96 / dpi)

        def menu(shown, mode):
            """Wait until the menu window is shown or gone, and the thread is in menu mode or not."""
            info = Thread(ctypes.sizeof(Thread))
            thread = ui.GetWindowThreadProcessId(hwnd, None)
            end = time.monotonic() + 10
            while time.monotonic() < end:
                self.assertTrue(ui.GetGUIThreadInfo(thread, ctypes.byref(info)))
                # Another program can have a menu open on this desktop too.
                popup = ui.FindWindowExW(None, None, "#32768", None)
                while popup and ui.GetWindowThreadProcessId(popup, None) != thread:
                    popup = ui.FindWindowExW(None, popup, "#32768", None)
                now = bool(popup and ui.IsWindowVisible(popup)), bool(info.flags & 0x4)
                if now == (shown, mode):
                    return
                time.sleep(0.02)
            self.fail(f"menu shown and in menu mode: {now}, not {(shown, mode)}")

        monitors = {}
        shcore = ctypes.WinDLL("shcore")

        @ctypes.WINFUNCTYPE(w.BOOL, w.HANDLE, w.HDC, ctypes.POINTER(w.RECT), w.LPARAM)
        def monitor(handle, dc, rect, unused):
            x, y = w.UINT(), w.UINT()
            shcore.GetDpiForMonitor(
                w.HANDLE(handle), 0, ctypes.byref(x), ctypes.byref(y)
            )
            monitors.setdefault(x.value, (rect.contents.left, rect.contents.top))
            return True

        self.assertTrue(ui.EnumDisplayMonitors(None, None, monitor, 0))
        self.assertEqual(client_size(), (450, 656))
        for dpi, (x, y) in sorted(monitors.items()):
            self.assertTrue(ui.SetWindowPos(hwnd, None, x + 10, y + 10, 0, 0, 0x15))
            self.assertEqual(ui.GetDpiForWindow(hwnd), dpi)
            self.assertEqual(client_size(), (450, 656), dpi)
            check()
            place = bounds()
            for zoomed in (True, False):
                send(0xA3, title, at(200, 16))  # double click
                self.assertEqual(bool(ui.IsZoomed(hwnd)), zoomed)
                self.assertEqual(send(0x84, 0, at(60, 20)), title)
            self.assertEqual(bounds(), place)
            check()
            # Right click on the title, a click on the icon and Alt+Space open the one menu of Windows.
            for message, key, point in (
                (0xA5, title, at(200, 16)),
                (0xA1, icon, at(24, 16)),
                (0x106, 0x20, 1 << 29),  # the character of Alt+Space
            ):
                if message == 0xA1:  # the icon opens it on release, as Windows does
                    send(message, key, point)
                    menu(False, False)
                    message = 0xA2
                self.assertTrue(ui.PostMessageW(hwnd, message, key, point))
                menu(True, True)
                # Windows' own keyboard route: Escape closes the menu, a second leaves menu mode.
                for mode in (True, False):
                    self.assertTrue(ui.PostMessageW(hwnd, 0x100, 0x1B, 0))
                    menu(False, mode)
                self.assertEqual(bounds(), place)
        send(0xA3, icon, at(24, 16))  # a double click on the icon closes
        self.assertEqual(app.wait(timeout=15), 0)

    def start_refused(self, argument):
        """The program with a fault of Windows from its first moment."""
        self.call("save")
        original = self.path.read_bytes()
        startup = subprocess.STARTUPINFO()
        startup.dwFlags = subprocess.STARTF_USESHOWWINDOW
        startup.wShowWindow = 4  # SW_SHOWNOACTIVATE
        app = subprocess.Popen(
            [EXE.with_name("close-fixture.exe"), argument],
            cwd=self.root,
            env=self.env,
            startupinfo=startup,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
        )
        self.addCleanup(self.stop, app)
        return app, original

    def test_refused_title_bar(self):
        """Without its title bar or its size the program ends at once, says so and leaves the save as it was."""
        for argument in ("refuse", "unsized"):
            app, original = self.start_refused(argument)
            self.assertEqual(app.wait(timeout=15), 1, argument)
            self.assertEqual(self.path.read_bytes(), original)
            self.assertEqual(self.call("open")[0][0], RESTORED)

    def test_small_screen(self):
        """A screen without room for the whole design still gets the program."""
        app, _ = self.start_refused("small")
        with self.assertRaises(subprocess.TimeoutExpired):
            app.wait(timeout=3)

    def test_lost_window(self):
        """Windows stops showing the window while another program holds the save: the move is kept."""
        import _winapi

        self.call("save")
        original = self.path.read_bytes()
        ui, windows, app = self.open_window(EXE.with_name("close-fixture.exe"))

        def key(code):
            ui.SendMessageTimeoutW(windows[0], 0x100, ord(code), 0, 2, 15000, None)

        key("1")
        self.assertEqual(self.line(app), b"armed\n")
        self.assertEqual(self.path.read_bytes(), original)
        # Open for reading and shared with nobody.
        handle = _winapi.CreateFile(str(self.path), 0x80000000, 0, 0, 3, 0, 0)
        try:
            key("P")
            self.assertEqual(self.line(app), b"gone\n")
            with self.assertRaises(subprocess.TimeoutExpired):
                app.wait(timeout=2)
        finally:
            _winapi.CloseHandle(handle)
        self.assertEqual(app.wait(timeout=15), 1)
        self.assertEqual(self.call("open")[0][8], 1)

    def test_pending_close(self):
        self.call("save")
        original = self.path.read_bytes()
        for last in ("close", "alt", "display", "icon"):
            self.check_pending_close(last, original)
            self.path.write_bytes(original)

    def check_pending_close(self, last, original):
        ui, windows, app = self.open_window(EXE.with_name("close-fixture.exe"))

        def send(message, key=0, flags=0):
            self.assertTrue(
                ui.SendMessageTimeoutW(windows[0], message, key, flags, 2, 15000, None)
            )

        def close(route):
            if route == "alt":
                send(0x104, 0x73, 1 << 29)
            else:
                send(0x10)

        if last == "close":  # whoever is at the computer can hold a key meanwhile
            self.hold_control(ui, windows[0])
        for fault in "159":
            send(0x100, ord(fault))
            self.assertEqual(self.line(app), b"armed\n")
            if last in ("display", "icon"):
                send(0x100, ord("F" if last == "display" else "I"))
                self.assertEqual(self.line(app), b"pending\n")
            else:
                close(last)
            self.assertIsNone(app.poll())
            self.assertTrue(ui.IsWindowVisible(windows[0]))
            self.assertEqual(self.path.read_bytes(), original)
        close(last)
        self.assertEqual(self.line(app), b"restored\n")
        self.assertEqual(app.wait(timeout=15), int(last in ("display", "icon")))
        self.assertEqual(self.call("open")[0][8], 1)

    def hold_control(self, ui, hwnd):
        """The window's thread sees Ctrl held, as when somebody presses it on the real keyboard."""
        own = ctypes.WinDLL("kernel32").GetCurrentThreadId()
        its = ui.GetWindowThreadProcessId(hwnd, None)
        self.assertTrue(ui.AttachThreadInput(own, its, True))
        keys = (ctypes.c_ubyte * 256)()
        keys[0x11] = keys[0xA2] = 0x80
        self.assertTrue(ui.SetKeyboardState(keys))

    def check_icon(self, ui, hwnd):
        from ctypes import wintypes as w

        class IconInfo(ctypes.Structure):
            _fields_ = [
                ("icon", w.BOOL),
                ("x", w.DWORD),
                ("y", w.DWORD),
                ("mask", w.HBITMAP),
                ("colour", w.HBITMAP),
            ]

        gdi = ctypes.WinDLL("gdi32")
        ui.GetIconInfo.argtypes = [w.HICON, ctypes.POINTER(IconInfo)]
        gdi.GetBitmapBits.argtypes = [w.HBITMAP, w.LONG, ctypes.c_void_p]
        gdi.DeleteObject.argtypes = [w.HANDLE]
        for kind in (0, 1):
            icon = ctypes.c_size_t()
            self.assertTrue(
                ui.SendMessageTimeoutW(hwnd, 0x7F, kind, 0, 2, 5000, ctypes.byref(icon))
            )
            self.assertTrue(icon.value, "WM_GETICON returned no Sudoku icon")
            info = IconInfo()
            self.assertTrue(ui.GetIconInfo(icon.value, ctypes.byref(info)))
            try:
                self.assertTrue(info.icon)
                pixels = ctypes.create_string_buffer(64 * 64 * 4)
                self.assertEqual(
                    gdi.GetBitmapBits(info.colour, len(pixels), pixels), len(pixels)
                )
                # Straight BGRA pixels of the approved identity/icon-64.png.
                self.assertEqual(
                    hashlib.sha256(pixels.raw).hexdigest(),
                    "c41f4f825d23ecdc1560e930b46f88b8a98097acb0c0ae29939c7a678b85fffa",
                )
            finally:
                gdi.DeleteObject(info.mask)
                gdi.DeleteObject(info.colour)

    def test_window_close_retry(self):
        import winreg
        from ctypes import wintypes as w

        # Override the system default without changing the operator's settings.
        key = r"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize"
        try:
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, key) as settings:
                dark = bool(winreg.QueryValueEx(settings, "AppsUseLightTheme")[0])
        except FileNotFoundError:
            dark = True
        self.call("theme", 2 if dark else 1)
        pending = self.path.read_bytes()
        ui, windows, app = self.open_window(APP)
        self.check_icon(ui, windows[0])
        ui.IsZoomed.argtypes = [w.HWND]
        ui.IsIconic.argtypes = [w.HWND]
        # Exercise the actual window manager transitions without injecting input.
        for command, zoom, minimized in (
            (0xF030, True, False),
            (0xF120, False, False),
            (0xF020, False, True),
            (0xF120, False, False),
        ):
            self.assertTrue(
                ui.SendMessageTimeoutW(windows[0], 0x112, command, 0, 2, 15000, None)
            )
            self.assertEqual(bool(ui.IsZoomed(windows[0])), zoom)
            self.assertEqual(bool(ui.IsIconic(windows[0])), minimized)
        self.check_icon(ui, windows[0])
        if sys.getwindowsversion().build >= 22000:

            class Contrast(ctypes.Structure):
                _fields_ = [("size", w.UINT), ("flags", w.DWORD), ("scheme", w.LPWSTR)]

            contrast = Contrast(ctypes.sizeof(Contrast))
            self.assertTrue(
                ui.SystemParametersInfoW(0x42, contrast.size, ctypes.byref(contrast), 0)
            )
            frame = w.BOOL()
            get_frame = ctypes.WinDLL("dwmapi").DwmGetWindowAttribute
            get_frame.argtypes = [w.HWND, w.DWORD, ctypes.c_void_p, w.DWORD]
            # DWMWA_USE_IMMERSIVE_DARK_MODE is cleared in high contrast.
            self.assertEqual(
                get_frame(windows[0], 20, ctypes.byref(frame), ctypes.sizeof(frame)), 0
            )
            self.assertEqual(bool(frame.value), dark and not (contrast.flags & 1))

        def close():
            self.assertTrue(
                ui.SendMessageTimeoutW(windows[0], 0x0010, 0, 0, 2, 15000, None)
            )

        self.call("save", 3)
        other = self.path.read_bytes()
        self.assertNotEqual(pending, other)
        self.path.chmod(0o444)
        try:
            close()
            self.assertTrue(ui.IsWindowVisible(windows[0]))
            self.assertIsNone(app.poll())
            self.assertEqual(self.path.read_bytes(), other)
        finally:
            self.path.chmod(0o666)
        # Send WM_SYSKEYDOWN with the Alt context bit and VK_F4.
        self.assertTrue(
            ui.SendMessageTimeoutW(windows[0], 0x104, 0x73, 1 << 29, 2, 15000, None)
        )
        self.assertEqual(app.wait(timeout=15), 0)
        self.assertEqual(without_place(self.path.read_bytes()), without_place(pending))

    def test_overlapping_writers(self):
        self.call("save")
        expected = []
        for seed in [2, 3]:
            self.call("save", seed)
            expected.append(self.path.read_bytes())
        writers = [self.start("wait", n) for n in (2, 3)]
        for p in writers:
            self.assertEqual(self.read(p)[0], RESTORED)
        for p in writers:
            p.stdin.close()
        reader = self.call("snapshot")[0]
        self.assertEqual(reader[0], RESTORED)
        self.assertIn((self.root / "snapshot").read_bytes(), expected)
        for p in writers:
            self.assertEqual(self.finish(p)[0][0], WRITTEN)
        self.assertIn(self.path.read_bytes(), expected)


if __name__ == "__main__":
    result = unittest.main(verbosity=2, exit=False).result
    if not result.wasSuccessful() or result.skipped:
        sys.exit(1)
    # tests/test_store_file.py holds how many must run.
    print(f"Passed {result.testsRun} Windows storage tests")
