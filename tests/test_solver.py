"""Compare the engine with a second implementation on the build host."""

import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.make_hard import library, puzzles


@unittest.skipUnless(sys.platform.startswith("linux"), "host C compiler in WSL")
class Solver(unittest.TestCase):
    def test_corpus(self):
        with tempfile.TemporaryDirectory() as folder:
            lib = library(
                folder, "oracle", "tests/plain.c", "tests/compare.c", "engine/solve.c"
            )
            for index, (grid, answer) in enumerate(puzzles(lib.plain), 1):
                self.assertEqual(lib.compare(grid, answer), 0, grid.hex())
            self.assertEqual(index, 10000)
            ambiguous = bytes(0 if d in (1, 2) else d for d in answer)
            for board, expected in [
                (answer, 1),
                (ambiguous, 2),
                (bytes([1, 1]) + bytes(79), 0),
                (
                    bytes([1, 2, 3, 4, 5, 6, 7, 8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9])
                    + bytes(63),
                    0,
                ),
            ]:
                self.assertEqual(lib.compare_count(board, expected), 0)
