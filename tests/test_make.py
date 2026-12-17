"""Check emitted boards without relying on the generator's grade or solver."""

import ctypes as c
import sys
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.make_hard import library

sys.path.insert(0, str(ROOT / "tests"))
from test_techniques import Logic, Step


class Work(c.Structure):
    _fields_ = [(k, c.c_uint32) for k in ("attempts", "nodes", "chains", "steps")]


class Puzzle(c.Structure):
    _fields_ = [("seed", c.c_uint32), ("level", c.c_int), ("grid", c.c_uint8 * 81)]


class Stock(c.Structure):
    _fields_ = [
        ("slots", Puzzle * 2 * 5),
        ("next", c.c_uint32),
        ("count", c.c_uint8 * 5),
    ]


tiers = [0, 0, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4]


def check_board(self, g, level):
    s, step = Logic(), Step()
    self.assertEqual(self.lib.compare_count(g, 1), 0)
    self.assertEqual(self.lib.logic_init(c.byref(s), g), 0)
    peak = -1
    for _ in range(729):
        self.assertEqual(self.lib.logic_next(c.byref(s), c.byref(step), 8192), 3)
        peak = max(peak, tiers[step.kind])
        rc = self.lib.logic_apply(c.byref(s), c.byref(step), 8192)
        if rc == 1:
            break
        self.assertEqual(rc, 0)
    self.assertEqual(rc, 1)
    self.assertEqual(peak, level)
    self.assertEqual(self.lib.compare(g, bytes(s.grid)), 0)


@unittest.skipUnless(sys.platform.startswith("linux"), "host C compiler")
class Generator(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        folder = tempfile.TemporaryDirectory()
        cls.addClassCleanup(folder.cleanup)
        cls.lib = library(
            folder.name,
            "boards",
            "engine/make.c",
            "engine/game.c",
            "engine/hint.c",
            "engine/techniques.c",
            "engine/solve.c",
            "tests/plain.c",
            "tests/compare.c",
        )

    def test_generation(self):
        seen = set()
        centres = set()
        self.assertEqual([self.lib.tier(i) for i in range(14)], tiers)
        for level in range(5):
            elapsed = []
            for seed in range(6000 if level == 0 else 1000):
                p = Puzzle()
                start = time.perf_counter()
                result = self.lib.make(
                    seed, level, Work(512, 100000, 8192, 729), c.byref(p)
                )
                if seed < 100:
                    elapsed.append(time.perf_counter() - start)
                self.assertEqual((result, p.seed, p.level), (0, seed, level))
                g = bytes(p.grid)
                self.assertNotIn(g, seen)
                seen.add(g)
                mask = list(map(bool, g))
                centres.add(mask[40])
                self.assertEqual(mask, mask[::-1])
                check_board(self, g, level)
                if seed < 1000:
                    from test_hint import follow

                    follow(self, g, seed % 3)
            self.assertLessEqual(sorted(elapsed)[98], 3)
            print(f"Level {level} cold p99 {sorted(elapsed)[98]:.3f}s", flush=True)
        self.assertEqual(len(seen), 10000)
        self.assertEqual(centres, {False, True})

    def test_stock(self):
        s = Stock()
        p = Puzzle()
        self.lib.stock_init(c.byref(s), -1)
        for level in range(5):
            for _ in range(2):
                self.assertEqual(self.lib.stock_idle(c.byref(s), level), 0)
        for level in range(5):
            for i in range(2):
                start = time.perf_counter()
                result = self.lib.stock_take(c.byref(s), level, c.byref(p))
                self.assertLess(time.perf_counter() - start, 0.05)
                self.assertEqual(
                    (result, p.level, p.seed), (0, level, (2 * level + i - 1) % 2**32)
                )
            self.assertEqual(self.lib.stock_take(c.byref(s), level, c.byref(p)), 5)
            self.assertEqual(self.lib.stock_idle(c.byref(s), level), 0)
            original = bytes(s.slots[level][0])
            next_seed = s.next
            s.next -= 1
            self.assertEqual(self.lib.stock_idle(c.byref(s), level), 6)
            self.assertEqual(s.count[level], 1)
            self.assertEqual(s.next, next_seed)
            self.assertEqual(bytes(s.slots[level][0]), original)
            self.assertEqual(self.lib.stock_idle(c.byref(s), level), 0)
            self.assertEqual(self.lib.stock_take(c.byref(s), level, c.byref(p)), 0)
            self.assertEqual(bytes(p), original)
            self.assertEqual(self.lib.stock_take(c.byref(s), level, c.byref(p)), 0)
            self.assertEqual((p.seed, p.level), (next_seed, level))
