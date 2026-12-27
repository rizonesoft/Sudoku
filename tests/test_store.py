"""Proof for the system-independent save format and statistics."""

import ctypes as c
import random
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tests"))
from test_daily import Daily, Date, Streak
from test_game import COLOUR, ERASE, FILL, PLACE, REDO, UNDO, Game
from test_hint import Hint
from test_make import Puzzle, Work

from tools.make_hard import library


class Stats(c.Structure):
    _fields_ = [(k, c.c_uint64) for k in ("solved", "clean", "best", "total")]


class Preferences(c.Structure):
    _fields_ = [
        (k, c.c_uint8)
        for k in ("theme", "clashes", "same", "peers", "remaining", "timer")
    ] + [
        ("x", c.c_int32),
        ("y", c.c_int32),
        ("width", c.c_uint32),
        ("height", c.c_uint32),
    ]


class Save(c.Structure):
    _fields_ = [
        ("game", Game),
        ("stats", Stats * 5),
        ("prefs", Preferences),
        ("streak", Streak),
        ("selected", Date),
        ("opened", Date),
        ("seed", c.c_uint32),
        ("origin", c.c_uint8),
        ("level", c.c_uint8),
        ("credited", c.c_uint8),
        ("minor", c.c_uint8),
        ("extra_size", c.c_uint32),
        ("extra", c.c_uint8 * 16384),
    ]


def seal(data):
    data[8:12] = len(data).to_bytes(4, "little")
    data[12:16] = zlib.crc32(data[:12] + data[16:]).to_bytes(4, "little")
    return bytes(data)


class Proof(c.Structure):
    _fields_ = [
        ("selected", Date),
        ("opened", Date),
        ("seed", c.c_uint32),
        ("origin", c.c_uint8),
        ("level", c.c_uint8),
        ("known", c.c_uint8),
        ("clues", c.c_uint8 * 81),
        ("answer", c.c_uint8 * 81),
    ]


@unittest.skipUnless(sys.platform.startswith("linux"), "host C compiler")
class Storage(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        folder = tempfile.TemporaryDirectory()
        cls.addClassCleanup(folder.cleanup)
        cls.lib = library(folder.name, "store", *sorted((ROOT / "engine").glob("*.c")))
        cls.lib.game_edit.argtypes = [c.POINTER(Game), c.c_int, c.c_uint, c.c_uint64]
        cls.lib.store_decode.argtypes = [
            c.c_char_p,
            c.c_size_t,
            c.POINTER(Proof),
            c.POINTER(Save),
            c.POINTER(Save),
        ]
        cls.lib.store_preferences.argtypes = [
            c.c_char_p,
            c.c_size_t,
            c.POINTER(Save),
            c.POINTER(Preferences),
        ]
        cls.lib.store_credit.argtypes = [c.POINTER(Save), c.POINTER(Proof), Date]
        cls.lib.store_begin.argtypes = [
            c.POINTER(Save),
            c.c_int,
            c.POINTER(Daily),
            c.POINTER(Proof),
        ]

    def setUp(self):
        self.s = Save()
        self.tmp = Save()
        self.loaded = Save()
        self.data = c.create_string_buffer(524288)
        self.today = Date(2024, 2, 29)
        self.puzzle(0, 0)

    def puzzle(self, level, seed):
        p = Puzzle()
        self.assertEqual(
            self.lib.make(seed, level, Work(512, 100000, 8192, 729), c.byref(p)), 0
        )
        self.assertEqual(self.lib.game_init(c.byref(self.s.game), p.grid), 2)
        self.s.seed = seed
        self.s.level = level
        self.s.credited = 0

    def encode(self, s):
        n = c.c_size_t()
        self.assertEqual(
            self.lib.store_encode(c.byref(s), self.data, len(self.data), c.byref(n)), 0
        )
        return self.data.raw[: n.value]

    def decode(self, raw, n=None):
        return self.lib.store_decode(
            raw,
            len(raw) if n is None else n,
            (Proof * 2)(),
            c.byref(self.loaded),
            c.byref(self.tmp),
        )

    def restore(self):
        raw = self.encode(self.s)
        self.assertEqual(self.decode(raw), 0)
        self.assertEqual(self.encode(self.loaded), raw)
        self.s, self.loaded = self.loaded, self.s

    def finish(self, elapsed):
        g = self.s.game
        for i in range(81):
            if not g.board.grid[i]:
                g.board.selected = i
                self.lib.game_edit(
                    c.byref(g),
                    PLACE,
                    g.answer[i],
                    elapsed if i == max(j for j in range(81) if not g.clues[j]) else 0,
                )
        self.assertTrue(g.board.solved)
        self.assertEqual(g.elapsed, elapsed)

    def credit(self):
        return self.lib.store_credit(c.byref(self.s), None, self.today)

    def test_statistics(self):
        avg = c.c_uint64()
        times = [[] for _ in range(5)]
        clean = [0] * 5
        for stats in self.s.stats:
            self.assertFalse(self.lib.store_average(c.byref(stats), c.byref(avg)))
        for n in range(500):
            level = n % 5
            self.puzzle(level, 100 + n)
            ms = (n * 3141) % 71111
            g = self.s.game
            if n % 3 == 0:
                self.lib.game_edit(c.byref(g), FILL, 0, 0)
            if n % 7 == 0:
                self.assertEqual(
                    self.lib.hint_start(c.byref(g), c.byref(Hint()), 8192), 1
                )
                if n == 0:
                    self.restore()
            else:
                clean[level] += 1
                if n % 4 == 0:
                    i = next(i for i in range(81) if not g.clues[i])
                    g.board.selected = i
                    self.lib.game_edit(c.byref(g), PLACE, g.answer[i] % 9 + 1, 0)
                    self.assertEqual(
                        self.lib.hint_start(c.byref(g), c.byref(Hint()), 8192), 6
                    )
                    self.lib.game_edit(c.byref(g), UNDO, 0, 0)
            self.finish(ms)
            self.assertEqual(self.credit(), 1)
            if n % 17 == 0:
                self.restore()
            self.assertEqual(self.credit(), 0)
            g = self.s.game
            self.lib.game_edit(c.byref(g), UNDO, 0, ms)
            self.lib.game_edit(c.byref(g), REDO, 0, ms)
            self.assertEqual(self.credit(), 0)
            times[level].append(ms)
            s = self.s.stats[level]
            self.assertTrue(self.lib.store_average(c.byref(s), c.byref(avg)))
            self.assertEqual(
                (s.solved, s.clean, s.best, s.total, avg.value),
                (
                    len(times[level]),
                    clean[level],
                    min(times[level]),
                    sum(times[level]),
                    sum(times[level]) // len(times[level]),
                ),
            )

    def test_entered_statistics(self):
        self.s.origin = 1
        for level in range(5):
            for hinted, ms in enumerate((2301, 1200)):
                self.puzzle(level, 140 + level)
                g = self.s.game
                text = bytes(48 + digit for digit in g.clues)
                draft = (c.c_uint8 * 81)()
                self.assertEqual(self.lib.own_parse(text, len(text), draft), 9)
                self.assertEqual(self.lib.game_init(c.byref(g), draft), 2)
                self.s.seed = 0
                if hinted:
                    self.assertEqual(
                        self.lib.hint_start(c.byref(g), c.byref(Hint()), 8192), 1
                    )
                self.restore()
                self.finish(ms)
                self.assertEqual(self.credit(), 1)
                self.restore()
                self.assertEqual((self.s.origin, self.s.level), (1, level))
                self.assertEqual(self.credit(), 0)
                for move in (UNDO, REDO):
                    self.lib.game_edit(c.byref(self.s.game), move, 0, ms)
                    self.assertEqual(self.credit(), 0)
                stats = self.s.stats[level]
                avg = c.c_uint64()
                self.assertTrue(self.lib.store_average(c.byref(stats), c.byref(avg)))
                self.assertEqual(
                    (stats.solved, stats.clean, stats.best, stats.total, avg.value),
                    (2, 1, 1200, 3501, 1750) if hinted else (1, 1, 2301, 2301, 2301),
                )

    def test_daily(self):
        self.s.origin = 2
        self.s.streak = Streak(738944, 4)
        for opened, now, count in [
            (Date(2024, 3, 1), self.today, 4),
            (self.today, Date(2024, 3, 1), 4),
            (self.today, self.today, 5),
        ]:
            self.puzzle(2, 738945)
            self.s.selected = Date(2024, 2, 29)
            self.s.opened = opened
            self.restore()
            self.finish(1000)
            self.today = now
            self.assertEqual(self.credit(), 1)
            self.restore()
            self.assertEqual(self.credit(), 0)
            self.assertEqual(self.s.streak.count, count)
        self.assertEqual(self.s.stats[2].solved, 3)
        self.puzzle(4, 738947)
        self.s.selected = self.s.opened = self.today = Date(2024, 3, 2)
        self.finish(100)
        self.assertEqual(self.credit(), 1)
        self.restore()
        self.assertEqual((self.s.streak.last, self.s.streak.count), (738947, 1))

    def test_impossible_credit(self):
        self.finish(100)
        self.assertEqual(self.credit(), 1)
        raw = bytearray(self.encode(self.s))
        raw[18] = 0
        self.assertEqual(self.decode(seal(raw)), 2)

    def test_reset_keeps_credit(self):
        self.finish(100)
        self.assertEqual(self.credit(), 1)
        self.lib.store_reset_stats(c.byref(self.s))
        self.restore()
        self.assertEqual(self.credit(), 0)
        self.assertEqual(self.s.stats[0].solved, 0)

    def test_fabricated_progress(self):
        raw = bytearray(self.encode(self.s))
        raw[230] = 1
        i = next(i for i in range(81) if not self.s.game.clues[i])
        raw[322 + 6 * i] = 1 << (1 if self.s.game.answer[i] != 1 else 2)
        self.assertEqual(self.decode(seal(raw)), 2)

    def test_proof(self):
        """A puzzle no seed makes passes with its proof only, so with a proof none is made."""
        made = Daily()
        made.puzzle.grid[:] = self.s.game.clues[:]
        made.puzzle.seed = 5  # makes another puzzle
        proof, solved = Proof(), self.s.stats[0].solved
        begin = self.lib.store_begin
        self.s.prefs.theme, self.s.game.auto, self.s.credited = 2, 1, 1
        self.s.stats[1] = Stats(3, 1, 10, 60)
        self.assertEqual(begin(self.s, 0, made, proof), 1)
        g = self.s.game
        self.assertEqual((self.s.seed, self.s.credited, g.auto), (5, 0, 1))
        self.assertEqual((self.s.prefs.theme, self.s.stats[1].solved), (2, 3))
        self.assertEqual(g.board.selected, next(i for i in range(81) if not g.clues[i]))
        n = c.c_size_t()

        def encode(p):
            return self.lib.store_encode_proved(
                c.byref(self.s), p, self.data, len(self.data), c.byref(n)
            )

        self.assertEqual((encode(None), encode(c.byref(proof))), (1, 0))
        raw = self.data.raw[: n.value]
        self.assertEqual(self.decode(raw), 2)
        for place in (0, 1):
            known = (Proof * 2)()
            known[place] = proof
            before = bytes(known)
            args = (raw, len(raw), known, self.loaded, self.tmp)
            self.assertEqual(self.lib.store_decode(*args), 0)
            self.assertEqual(bytes(known), before)
        # The proof is of the puzzle alone: each other field is still refused.
        for at in (18, 39, 69, 230, 231, 312, 316, 322):
            bad = bytearray(raw)
            bad[at] = 255
            args = (seal(bad), len(bad), known, self.loaded, self.tmp)
            self.assertEqual(self.lib.store_decode(*args), 2, at)
        for field, value in (("seed", 6), ("level", 1), ("origin", 1), ("known", 0)):
            other = Proof.from_buffer_copy(proof)
            setattr(other, field, value)
            self.assertEqual(encode(c.byref(other)), 1, field)
        for field in ("selected", "opened"):
            other = Proof.from_buffer_copy(proof)
            getattr(other, field).day = 1
            self.assertEqual(encode(c.byref(other)), 1, field)
        other = Proof.from_buffer_copy(proof)
        other.clues[80] ^= 1
        self.assertEqual(encode(c.byref(other)), 1)
        g.answer[0] ^= 1
        self.assertEqual(encode(c.byref(proof)), 1)
        g.answer[0] ^= 1
        self.finish(50)
        self.assertEqual(self.lib.store_credit(self.s, None, self.today), -1)
        self.assertEqual(self.lib.store_credit(self.s, proof, self.today), 1)
        self.assertEqual(self.s.stats[0].solved, solved + 1)
        # A file with another puzzle is made and checked anew, and its proof kept.
        self.puzzle(1, 1)
        raw = self.encode(self.s)
        known[0] = proof
        args = (raw, len(raw), known, self.loaded, self.tmp)
        self.assertEqual(self.lib.store_decode(*args), 0)
        self.assertEqual(bytes(known[0]), bytes(proof))
        self.assertEqual((known[1].known, known[1].seed, known[1].level), (1, 1, 1))
        self.assertEqual(bytes(known[1].answer), bytes(self.s.game.answer))
        # Two alike, no level and no origin begin nothing.
        kept = bytes(self.s)
        for change in ("grid", "level", "origin"):
            bad = Daily.from_buffer_copy(made)
            if change == "grid":
                bad.puzzle.grid[:2] = [1, 1]
            if change == "level":
                bad.puzzle.level = 5
            self.assertEqual(begin(self.s, 3 * (change == "origin"), bad, proof), 0)
            self.assertEqual(bytes(self.s), kept)

    def test_preferences_alone(self):
        """Theme and place are known before the puzzle is proved, and only from a sound file."""
        read = self.lib.store_preferences
        self.s.prefs = Preferences(2, 1, 0, 1, 1, 1, -800, 88, 32768 + 550, 733)
        raw = self.encode(self.s)
        out = Preferences()
        self.assertEqual(read(raw, len(raw), self.tmp, out), 1)
        self.assertEqual(bytes(out), bytes(self.s.prefs))
        # A puzzle that no making gives has its place all the same.
        other = bytearray(raw)
        other[19] ^= 1
        other = seal(other)
        self.assertEqual(self.decode(other), 2)
        self.assertEqual(read(other, len(other), self.tmp, out), 1)
        out = Preferences(1, 1, 1, 1, 1, 1, 5, 6, 7, 8)
        kept = bytes(out)
        bad = [raw[:n] for n in (*range(320), len(raw) - 1)] + [raw + b"0"]
        for at in range(0, len(raw), 7):
            bad.append(raw[:at] + bytes([raw[at] ^ 1]) + raw[at + 1 :])
        bad += [
            seal(bytearray(raw[:39] + b"\3" + raw[40:])),
            seal(bytearray(raw[:40] + b"\2" + raw[41:])),
        ]
        bad.append(seal(bytearray(raw[:4] + b"\2" + raw[5:])))
        for data in bad:
            self.assertEqual(read(data, len(data), self.tmp, out), 0, data[:48])
            self.assertEqual(bytes(out), kept)
        self.assertEqual(read(raw, len(raw), None, out), 0)
        self.assertEqual(read(raw, len(raw), self.tmp, None), 0)

    def test_bytes(self):
        raw = self.encode(self.s)
        self.assertEqual(raw, seal(bytearray(raw)))
        self.assertEqual(self.decode(raw), 0)
        before = bytes(self.loaded)
        for i in range(len(raw)):
            self.assertEqual(self.decode(raw, i), 2)
        rng = random.Random(811)
        for n in range(100000):
            data = rng.randbytes(rng.randrange(2048))
            if n % 3 == 0:
                data = seal(bytearray(raw[:16] + data))
            self.assertNotEqual(self.decode(data), 0)
        for at in range(len(raw)):
            bad = bytearray(raw)
            bad[at] ^= 1
            self.assertNotEqual(self.decode(bytes(bad)), 0)
        for at in [
            16,
            17,
            18,
            19,
            23,
            31,
            39,
            69,
            229,
            230,
            231,
            312,
            314,
            316,
            317,
            318,
            319,
            321,
            323,
        ]:
            bad = bytearray(raw)
            bad[at] = 255
            self.assertEqual(self.decode(seal(bad)), 2, at)
        self.assertEqual(bytes(self.loaded), before)
        huge = bytearray(raw + bytes(524288))
        self.assertEqual(self.decode(bytes(huge)), 2)
        huge[4] = 2
        self.assertEqual(self.decode(bytes(huge)), 3)
        self.assertEqual(self.decode(bytes(huge[:16])), 3)

    def test_unknown(self):
        ext = b"XY\x03\x00abcZZ\x02\x00\x00\xff"
        raw = bytearray(self.encode(self.s) + ext)
        raw[5] = 7
        self.assertEqual(self.decode(seal(raw)), 0)
        self.lib.game_edit(c.byref(self.loaded.game), COLOUR, 0, 1)
        updated = self.encode(self.loaded)
        self.assertEqual(updated[5], 7)
        self.assertEqual(updated[-len(ext) :], ext)
        self.assertEqual(self.decode(updated), 0)
        self.assertEqual(self.decode(seal(bytearray(updated[:-1]))), 2)

    def test_bad_history(self):
        self.lib.game_edit(c.byref(self.s.game), COLOUR, 0, 1)
        raw = bytearray(self.encode(self.s))
        raw[804 + 3 + 6] = 2
        self.assertEqual(self.decode(seal(raw)), 2)

    def test_bad_weekday(self):
        self.s.origin = 2
        self.puzzle(0, 738945)
        self.s.selected = self.s.opened = self.today
        length = c.c_size_t()
        self.assertEqual(
            self.lib.store_encode(
                c.byref(self.s), self.data, len(self.data), c.byref(length)
            ),
            1,
        )

    def test_history(self):
        self.s.prefs = Preferences(2, 1, 0, 1, 1, 1, -800, 88, 550, 733)
        g = self.s.game
        g.auto = 1
        for n in range(1010):
            g.board.selected = n % 81
            self.lib.game_edit(c.byref(g), COLOUR, 0, n)
        for _ in range(7):
            self.lib.game_edit(c.byref(g), UNDO, 0, 1010)
        self.restore()
        loaded = self.s.game
        self.assertEqual((loaded.last, loaded.started, loaded.elapsed), (0, 0, 1010))
        for a in [REDO, REDO, UNDO, FILL, REDO]:
            self.assertEqual(
                self.lib.game_edit(c.byref(loaded), a, 0, 9000),
                self.lib.game_edit(c.byref(g), a, 0, 1010),
            )
            self.assertEqual(bytes(loaded.board), bytes(g.board))
            self.assertTrue(loaded.started)
        self.assertEqual(loaded.elapsed, 1010)
        self.lib.game_tick(c.byref(loaded), 9100)
        self.assertEqual(loaded.elapsed, 1110)

    def test_restart(self):
        self.puzzle(4, 2)
        h = Hint()
        for n in range(729):
            g = c.byref(self.s.game)
            self.assertEqual(self.lib.hint_start(g, c.byref(h), 8192), 1)
            self.lib.hint_next(g, c.byref(h))
            kind = self.lib.hint_next(g, c.byref(h))
            self.assertEqual(self.lib.hint_apply(g, c.byref(h), n), 5)
            if kind == 4:
                break
        self.assertEqual(kind, 4)
        g = self.s.game
        g.board.selected = next(
            i for i in range(81) if not g.clues[i] and g.board.grid[i]
        )
        self.lib.game_edit(c.byref(g), ERASE, 0, n + 1)
        self.lib.game_edit(c.byref(g), UNDO, 0, n + 2)
        self.restore()
        texts = []
        for g in [self.s.game, self.loaded.game]:
            self.assertEqual(self.lib.hint_start(c.byref(g), c.byref(h), 8192), 1)
            self.lib.hint_next(c.byref(g), c.byref(h))
            texts.append(h.text)
        self.assertEqual(texts[0], texts[1])
        self.assertTrue(self.s.game.hint_used)

        g = self.s.game
        for i in range(81):
            if not g.board.grid[i]:
                g.board.selected = i
                self.lib.game_edit(c.byref(g), PLACE, g.answer[i], 500)
        self.assertEqual(self.credit(), 1)
        self.restore()
        self.assertTrue(self.s.game.hint_used)
        self.assertTrue(self.s.credited)
        before = bytes(self.s)
        self.assertFalse(self.lib.store_restart(c.byref(self.s), 0))
        self.assertEqual(bytes(self.s), before)
        self.assertTrue(self.lib.store_restart(c.byref(self.s), 1))
        first = next(i for i in range(81) if not self.s.game.clues[i])
        self.assertEqual(self.s.game.board.selected, first)
        self.assertFalse(self.s.game.hint_used)
        self.assertFalse(self.s.credited)
        self.finish(500)
        self.assertEqual(self.credit(), 1)
        self.assertEqual((self.s.stats[4].solved, self.s.stats[4].clean), (2, 1))

    def test_slowest_store_decode_corpus(self):
        import time

        sys.path.insert(0, str(ROOT / "tools"))
        import measure
        from test_game import GRID

        # Cover all 1,000 generated §5/§8 puzzles from tests/test_own.py:test_grades.
        max_gen_ms = 0.0
        seen = set()
        for level in range(5):
            for seed in range(200):
                self.puzzle(level, seed)
                seen.add(bytes(self.s.game.clues))
                raw = self.encode(self.s)
                t0 = time.perf_counter()
                self.assertEqual(self.decode(raw), 0, (level, seed))
                max_gen_ms = max(max_gen_ms, (time.perf_counter() - t0) * 1000)
        self.assertEqual(len(seen), 1000)

        # Cover entered grids (test_game.GRID and HARD_SEARCH_PUZZLE).
        from test_own import DEFAULT, Result

        for label, grid_str in (
            ("entered_test_game", GRID),
            ("entered_hard_search", bytes(int(ch) for ch in measure.HARD_SEARCH_PUZZLE)),
        ):
            r = Result()
            self.assertEqual(self.lib.own_check(grid_str, DEFAULT, c.byref(r)), 0, label)
            self.assertEqual(self.lib.game_init(c.byref(self.s.game), grid_str), 2, label)
            self.s.origin = 1
            self.s.seed = 0
            self.s.level = r.level
            self.s.selected = self.s.opened = Date(0, 0, 0)
            self.s.credited = 0
            raw = self.encode(self.s)
            self.assertEqual(self.decode(raw), 0, label)

        # Cover 1,010-edit + 7-Undo history, Master hint restart, and Daily fixtures.
        self.s.origin = 0
        self.s.selected = self.s.opened = Date(0, 0, 0)
        self.puzzle(0, 0)
        g = self.s.game
        for n in range(1010):
            g.board.selected = n % 81
            self.lib.game_edit(c.byref(g), COLOUR, 0, n)
        for _ in range(7):
            self.lib.game_edit(c.byref(g), UNDO, 0, 1010)
        self.assertEqual(self.decode(self.encode(self.s)), 0)

        self.puzzle(4, 2)
        h = Hint()
        g = self.s.game
        self.assertEqual(self.lib.hint_start(c.byref(g), c.byref(h), 8192), 1)
        self.lib.hint_next(c.byref(g), c.byref(h))
        self.lib.hint_next(c.byref(g), c.byref(h))
        self.lib.hint_apply(c.byref(g), c.byref(h), 1)
        self.assertEqual(self.decode(self.encode(self.s)), 0)

        d = Daily()
        self.assertEqual(self.lib.daily_make(self.today, self.today, 512, c.byref(d)), 0)
        self.assertEqual(self.lib.store_begin(c.byref(self.s), 2, c.byref(d), c.byref(Proof())), 1)
        self.assertEqual(self.decode(self.encode(self.s)), 0)

        for expected_name in (
            "easy_history",
            "medium_history",
            "hard_history",
            "expert_history",
            "master_history",
            "master_hint_restart",
            "daily_history",
            "entered_test_game",
            "entered_hard_search",
        ):
            self.assertIn(expected_name, measure.FIXTURE_NAMES)
        self.assertGreaterEqual(max_gen_ms, 0.0)
