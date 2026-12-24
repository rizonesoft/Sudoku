"""Real title bar input runs on hosted Windows runners (.github/workflows/native-input.yml) and is refused elsewhere."""

import os
import subprocess
import sys
import unittest
from pathlib import Path
from unittest import mock

import native_input as native

SCRIPT = Path(native.__file__).resolve()


class Clock:
    """A clock that only sleeping moves."""

    def __init__(self):
        self.now = 0.0

    def monotonic(self):
        return self.now

    def sleep(self, seconds):
        self.now += seconds


class NativeInput(unittest.TestCase):
    def test_only_a_hosted_windows_runner_counts(self):
        self.assertTrue(native.hosted(native.HOSTED, "nt"))
        self.assertFalse(native.hosted(native.HOSTED, "posix"))
        for key in native.HOSTED:
            for value in ("", "self-hosted", None):
                env = {
                    k: v
                    for k, v in {**native.HOSTED, key: value}.items()
                    if v is not None
                }
                self.assertFalse(native.hosted(env, "nt"), (key, value))

    def test_it_refuses_here(self):
        if native.hosted(os.environ, os.name):
            self.skipTest("a hosted Windows runner")
        # The program does not exist, so only the refusal can give this exit code.
        run = subprocess.run(
            [sys.executable, "-B", SCRIPT, "no-such-program.exe"],
            capture_output=True,
            check=False,
            timeout=30,
        )
        self.assertEqual(run.returncode, native.REFUSED, run.stderr)

    def test_a_save_that_is_being_replaced_is_read_again(self):
        """Windows refuses the file while a save takes its place; a file that stays refused is still an error."""

        class Save:
            def __init__(self, refusals):
                self.refusals = refusals

            def read_bytes(self):
                if self.refusals:
                    self.refusals -= 1
                    raise PermissionError(13, "Permission denied")
                return b"kept"

        with mock.patch.object(native, "time", Clock()):
            self.assertEqual(native.reading(Save(3)), b"kept")
        with mock.patch.object(native, "time", Clock()):
            self.assertRaises(PermissionError, native.reading, Save(10**6))

    def test_every_read_of_the_save_waits_for_it(self):
        self.assertEqual(SCRIPT.read_text(encoding="utf-8").count("save.read_bytes()"), 1)

    def test_the_front_has_to_stay(self):
        """A window that Windows brings to the front late begins the wait again, wanted or not."""

        class User:
            def GetForegroundWindow(self):
                return 2 if 0.3 < clock.now < 0.5 else 1

        for wanted in (lambda window: window == 1, lambda _: True):
            clock = Clock()
            desk = object.__new__(native.Desk)
            desk.user = User()
            with mock.patch.object(native, "time", clock):
                desk.front(wanted, "it did not stay")
            self.assertGreater(clock.now, 1.0)


if __name__ == "__main__":
    unittest.main()
