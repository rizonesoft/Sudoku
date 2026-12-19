"""The engine's own tests run as a Windows console program."""

import os
import platform
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.windows_test import run_windows

BUILD = Path(os.environ["IMPOSSIBLE_BUILD"])


@unittest.skipUnless(
    os.name == "nt" or "microsoft" in platform.release().lower(),
    "needs Windows, directly or through WSL",
)
class Engine(unittest.TestCase):
    def test_engine(self):
        result = run_windows(
            [str(BUILD / "engine-tests.exe")], capture_output=True, timeout=120
        )
        self.assertEqual(result.returncode, 0, result.stdout.decode("utf-8", "replace"))


if __name__ == "__main__":
    unittest.main()
