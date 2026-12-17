"""Draft classification and the paste table shared with the window tests."""

import ctypes as c
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tests"))
from test_game import ANSWER, CELLS, GRID
from test_make import Puzzle, Work

from tools.make_hard import library

(
    READY,
    NONE,
    MANY,
    INVALID,
    SEARCH,
    COMPLETE,
    STALLED,
    LIMIT,
    GRADE_INVALID,
    PARSED,
    SHORT,
    EXTRA,
    CHARACTER,
    OVERSIZE,
) = range(14)
DEFAULT = Work(512, 100000, 8192, 729)


class Result(c.Structure):
    _fields_ = [("level", c.c_int), ("solution", CELLS), ("clash", CELLS)]


def valid_forms():
    digits = bytes(n + 48 for n in GRID)
    for text in (digits, digits.replace(b"0", b".")):
        rows = [text[i : i + 9] for i in range(0, 81, 9)]
        for separator in (b"", b" ", b"  ", b"\n", b"\r", b"\r\n", b"\t"):
            yield separator.join(rows), GRID
        yield b" ".join(text[i : i + 1] for i in range(81)), GRID
        yield b"\t " + text + b"\n", GRID
        yield text + b" " * (4096 - 81), GRID
    yield b".0" * 40 + b".", bytes(81)
    yield bytes(n + 48 for n in ANSWER), ANSWER


@unittest.skipUnless(sys.platform.startswith("linux"), "host C compiler")
class Draft(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        folder = tempfile.TemporaryDirectory()
        cls.addClassCleanup(folder.cleanup)
        cls.lib = library(
            folder.name,
            "own",
            "engine/own.c",
            "engine/make.c",
            "engine/solve.c",
            "engine/techniques.c",
        )
        cls.lib.own_message.restype = c.c_char_p
        cls.lib.own_parse.argtypes = [c.c_char_p, c.c_size_t, c.POINTER(c.c_uint8)]

    def test_paste(self):
        draft = CELLS()
        self.assertEqual(len(dict(valid_forms())), 22)
        for text, expected in valid_forms():
            self.assertEqual(self.lib.own_parse(text, len(text), draft), PARSED)
            self.assertEqual(bytes(draft), expected)
        draft = CELLS(*ANSWER)
        messages = {
            SHORT: b"The grid has fewer than 81 squares.",
            EXTRA: b"The grid has more than 81 squares.",
            CHARACTER: b"Use digits, dots, spaces, tabs or line breaks only.",
            OVERSIZE: b"The pasted text is too long. Paste only the grid.",
        }
        for text, reason in [
            (b"", SHORT),
            (b"." * 80, SHORT),
            (b"." * 82, EXTRA),
            (b" " * 4097, OVERSIZE),
            (b"." * 81 + b"x", CHARACTER),
            (b"." * 81 + b"\0", CHARACTER),
            (b"0" * 40 + b"\0" + b"." * 41, CHARACTER),
            (b"." * 80 + b"-", CHARACTER),
            (b"." * 80 + b"\xff", CHARACTER),
            ("１".encode() + b"0" * 80, CHARACTER),
            (b"." * 40 + b"\v" + b"." * 41, CHARACTER),
        ]:
            self.assertEqual(self.lib.own_parse(text, len(text), draft), reason)
            self.assertEqual(self.lib.own_message(reason), messages[reason])
            self.assertEqual(bytes(draft), ANSWER)
        self.assertEqual(self.lib.own_parse(b"x", 2**32 + 81, draft), OVERSIZE)
        self.assertEqual(bytes(draft), ANSWER)
        self.assertEqual(self.lib.own_parse(b"." * 81, 81, draft), PARSED)
        self.assertEqual(bytes(draft), bytes(81))

    def check(self, grid, status, work=DEFAULT, clash=()):
        original = bytes(grid)
        data = CELLS(*original)
        r = Result(3, CELLS(*ANSWER), CELLS(*ANSWER))
        self.assertEqual(self.lib.own_check(data, work, c.byref(r)), status)
        self.assertEqual(bytes(data), original)
        self.assertEqual(bytes(r.clash), bytes(i in clash for i in range(81)))
        if status != READY:
            self.assertEqual((r.level, bytes(r.solution)), (-1, bytes(81)))
        return r

    def test_classification(self):
        empty = bytes(81)
        self.check(empty, MANY)
        self.check(bytes(0 if n < 3 else n for n in ANSWER), MANY)
        self.check(ANSWER, COMPLETE)
        self.assertEqual(bytes(self.check(GRID, READY).solution), ANSWER)
        self.check(
            bytes([1, 2, 3, 4, 5, 6, 7, 8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9]) + bytes(63),
            NONE,
        )
        self.check(
            bytes(
                map(
                    int,
                    "100007090030020008009600500005300900010080002600004000300000010040000007007000300",
                )
            ),
            STALLED,
        )
        for nodes in (0, 81, 82):
            self.check(empty, SEARCH, Work(512, nodes, 8192, 729))
        self.check(GRID, LIMIT, Work(512, 100000, 8192, 1))
        self.check(GRID, GRADE_INVALID, Work(512, 100000, 8192, 730))
        for i in range(81):
            self.check(GRID[:i] + bytes([10 + i]) + GRID[i + 1 :], INVALID)
        self.assertEqual(
            self.lib.own_message(NONE),
            b"These numbers cannot be completed. Look for two alike in a row, column or box.",
        )
        self.assertEqual(
            self.lib.own_message(MANY),
            b"This puzzle has more than one solution. Add a number that is missing.",
        )
        self.assertEqual(
            self.lib.own_message(READY), b"It has exactly one solution. Good luck."
        )
        self.assertEqual(len({self.lib.own_message(i) for i in range(14)}), 14)

    def test_live_clashes(self):
        for cells in [(0, 8), (0, 72), (0, 20), (0, 8, 72, 20), (0, 8, 64, 73)]:
            grid = bytearray(81)
            for i in cells:
                grid[i] = 5
            self.check(grid, NONE, Work(512, 1, 8192, 729), cells)
            for i in cells[1:]:
                grid[i] = 0
            self.check(grid, SEARCH, Work(512, 1, 8192, 729))

    def test_grades(self):
        seen = set()
        for level in range(5):
            for seed in range(200):
                p = Puzzle()
                self.assertEqual(self.lib.make(seed, level, DEFAULT, c.byref(p)), 0)
                seen.add(bytes(p.grid))
                result = self.check(p.grid, READY)
                self.assertEqual(result.level, level)
        self.assertEqual(len(seen), 1000)
