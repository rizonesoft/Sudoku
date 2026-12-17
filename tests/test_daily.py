"""The independent calendar is Python's proleptic Gregorian date."""

import ctypes as c
import sys
import tempfile
import unittest
from datetime import date, timedelta
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tests"))
from test_game import PLACE, Game
from test_make import Puzzle, check_board

from tools.make_hard import library


class Date(c.Structure):
    _fields_ = [(k, c.c_int) for k in ("year", "month", "day")]


class Daily(c.Structure):
    _fields_ = [("selected", Date), ("opened", Date), ("puzzle", Puzzle)]


class Streak(c.Structure):
    _fields_ = [("last", c.c_uint32), ("count", c.c_uint32)]


@unittest.skipUnless(sys.platform.startswith("linux"), "host C compiler")
class Calendar(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        folder = tempfile.TemporaryDirectory()
        cls.addClassCleanup(folder.cleanup)
        cls.lib = library(
            folder.name,
            "calendar",
            "engine/daily.c",
            "engine/own.c",
            "engine/hint.c",
            "engine/store.c",
            "engine/engine.c",
            "tests/engine_tests.c",
            "engine/game.c",
            "engine/make.c",
            "engine/techniques.c",
            "engine/solve.c",
            "tests/plain.c",
            "tests/compare.c",
        )

    def test_native_vectors(self):
        self.assertEqual(self.lib.im_main(), 0)

    def test_decade(self):
        seen = set()
        start = date(2024, 1, 1)
        for n in range((date(2034, 1, 1) - start).days):
            day = start + timedelta(days=n)
            now = Date(day.year, day.month, day.day)
            daily = Daily()
            self.assertEqual(self.lib.daily_make(now, now, 512, c.byref(daily)), 0, day)
            p = daily.puzzle
            level = (0, 1, 1, 2, 3, 4, 2)[day.weekday()]
            self.assertEqual((p.seed, p.level), (day.toordinal(), level), day)
            grid = bytes(p.grid)
            self.assertNotIn(grid, seen)
            seen.add(grid)
            check_board(self, grid, level)
        self.assertEqual(len(seen), 3653)

    def test_calendar(self):
        for d in (
            date.min,
            date.max,
            date(1900, 3, 1),
            date(2000, 2, 29),
            date(2100, 3, 1),
        ):
            self.assertEqual(
                self.lib.ordinal(Date(d.year, d.month, d.day)), d.toordinal()
            )
        daily = Daily()
        today = Date(2024, 3, 1)
        self.assertEqual(self.lib.daily_make(today, today, 512, c.byref(daily)), 0)
        saved = bytes(daily)
        for bad in (
            Date(1900, 2, 29),
            Date(2100, 2, 29),
            Date(0, 1, 1),
            Date(10000, 1, 1),
            Date(1, 0, 1),
            Date(1, 13, 1),
            Date(1, 1, 0),
            Date(1, 4, 31),
        ):
            self.assertEqual(self.lib.ordinal(bad), 0)
            self.assertEqual(self.lib.daily_make(bad, today, 512, c.byref(daily)), 1)
            self.assertEqual(self.lib.daily_make(today, bad, 512, c.byref(daily)), 1)
            self.assertEqual(bytes(daily), saved)
        self.assertEqual(
            self.lib.daily_make(Date(2024, 3, 2), today, 512, c.byref(daily)), 1
        )
        self.assertEqual(bytes(daily), saved)
        self.assertEqual(
            self.lib.daily_make(Date(2024, 2, 29), today, 0, c.byref(daily)), 2
        )
        self.assertEqual(bytes(daily), saved)
        self.assertEqual(
            self.lib.daily_make(Date(2024, 2, 29), today, 512, c.byref(daily)), 0
        )
        self.assertEqual(daily.puzzle.seed, 738945)

    def test_streak(self):
        s = Streak()
        g = Game()
        d = Daily()

        def credit(now):
            return self.lib.daily_finish(c.byref(d), c.byref(g), now, c.byref(s))

        def solve(day, opened):
            self.assertEqual(self.lib.daily_make(day, opened, 512, c.byref(d)), 0)
            self.assertEqual(self.lib.game_init(c.byref(g), d.puzzle.grid), 2)
            self.assertEqual(credit(day), 0)
            for i, v in enumerate(g.clues):
                if not v:
                    g.board.selected = i
                    self.lib.game_edit(c.byref(g), PLACE, g.answer[i], i)
            self.assertTrue(g.board.solved)

        for day, count in [
            (date(2024, 2, 28), 1),
            (date(2024, 2, 29), 2),
            (date(2024, 3, 1), 3),
            (date(2024, 3, 4), 1),
        ]:
            now = Date(day.year, day.month, day.day)
            solve(now, now)
            if count == 1:
                self.assertEqual(self.lib.daily_count(s, now), 0)
            self.assertEqual(credit(now), 1)
            self.assertEqual((s.last, s.count), (day.toordinal(), count))
            s = Streak.from_buffer_copy(s)
            d = Daily.from_buffer_copy(d)
            g = Game.from_buffer_copy(g)
            self.assertEqual(credit(now), 0)
            self.assertEqual(self.lib.daily_count(s, now), count)
        old = bytes(s)
        fifth, sixth = Date(2024, 3, 5), Date(2024, 3, 6)
        solve(fifth, sixth)
        self.assertEqual(credit(sixth), 0)
        self.assertEqual(credit(fifth), 0)
        solve(fifth, fifth)
        self.assertEqual(credit(sixth), 0)
        self.assertEqual(credit(Date(2024, 3, 3)), 0)
        self.assertEqual(self.lib.daily_count(s, fifth), 1)
        self.assertEqual(self.lib.daily_count(s, sixth), 0)
        for field in ("seed", "level"):
            original = getattr(d.puzzle, field)
            setattr(d.puzzle, field, original + 1)
            self.assertEqual(credit(fifth), -1)
            setattr(d.puzzle, field, original)
        for grid in (g.clues, d.puzzle.grid):
            grid[0] ^= 1
            self.assertEqual(credit(fifth), -1)
            grid[0] ^= 1
        g.board.grid[0] = 0
        self.assertEqual(credit(fifth), -1)
        self.assertEqual(bytes(s), old)
        solve(Date(2024, 3, 2), Date(2024, 3, 2))
        self.assertEqual(credit(Date(2024, 3, 2)), 0)
        self.assertEqual(bytes(s), old)
        s = Streak(1, 2)
        self.assertEqual(credit(fifth), -1)
