"""Verify every disclosure and the resulting state against a separate logic trace."""

import ctypes as c
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tests"))
import test_techniques as techniques
from test_game import (
    ANSWER,
    CELLS,
    COLOUR,
    ERASE,
    FILL,
    GRID,
    PLACE,
    REDO,
    UNDO,
    Board,
    Game,
)
from test_techniques import PEERS, UNITS, Logic, Step

from tools.make_hard import library

(
    INVALID,
    WHERE,
    WHY,
    PUT,
    REMOVE,
    APPLIED,
    WRONG,
    PAUSED,
    SOLVED,
    CONTRADICTION,
    STALLED,
    LIMIT,
    STALE,
) = range(13)


class Hint(c.Structure):
    _fields_ = [
        ("stage", c.c_int),
        ("target", c.c_int),
        ("text", c.c_char * 2048),
        ("source", Board),
        ("clues", CELLS),
        ("budget", c.c_uint32),
    ]


def square(i):
    return f"row {i // 9 + 1}, column {i % 9 + 1}"


def digits(mask):
    return ", ".join(str(i) for i in range(1, 10) if mask & (1 << i))


def reason(s, p):
    k = p.kind
    d = digits(p.digits)
    action = digits(p.action)
    unit = f"{('row', 'column', 'box')[p.unit // 9]} {p.unit % 9 + 1}"
    if k == 0:
        seen = {s.grid[j] for j in PEERS[p.target]} - {0}
        intro = (
            "Its row, column and box already hold"
            if len(seen) == 8
            else "Earlier deductions and its peers rule out"
        )
        return f"{intro} {digits(1022 ^ p.action)}. Only {action} is left."
    if k == 1:
        return f"In {unit} every other empty square rules out {action}."
    w = p.cells[: p.length]

    def names(cells):
        return ", ".join(f"r{i // 9 + 1}c{i % 9 + 1}" for i in cells)

    cells = names(w)
    if k in (2, 4):
        return f"In {unit}, {cells} must use {d}. No other square in this group can use them."
    if k in (3, 5):
        return f"In {unit}, {d} can only go in {cells}. No other digits fit there."
    if k in (6, 7):
        location = "on the same line" if k == 6 else "in their box"
        return f"In {unit}, {d} can only go in {cells}. That rules it out elsewhere {location}."
    if k in (8, 9):
        count = ("two", "three")[k - 8]
        base, cross = ("rows", "columns") if p.unit < 9 else ("columns", "rows")
        return f"For {d}, the only places in these {count} {base} are {cells}. They use all those {cross}, excluding the target."
    if k == 10:
        return f"Consider {cells}. Each choice in the first square forces {action} into one of the other two. The target sees both of them."
    if k == 11:
        return f"Consider {cells}. Each choice in the first square forces {action} into one of the three. The target sees all three."
    if k == 12:
        sides = dict(zip(w, p.side))
        a, b = (names(i for i in w if sides[i] == side) for side in (1, 2))
        intro = f"For {d}, each linked pair needs one true square. Side A has {a}. Side B has {b}."
        if p.target in sides:
            side = "AB"[sides[p.target] - 1]
            return f"{intro} Two squares on side {side} clash, so that side is false."
        return f"{intro} The target sees both sides, so either choice rules it out."
    return f"Follow the two choices in each square along {cells}. If the first end lacks {d}, the other end must take it. The target sees both ends."


def follow(test, grid, mode):
    lib = test.lib
    lib.hint_button.restype = c.c_char_p
    game = Game()
    g = c.byref(game)
    h = Hint()
    hp = c.byref(h)
    test.assertEqual(lib.game_init(g, grid), 2)
    if mode == 1:
        lib.game_edit(g, FILL, 0, 0)
    if mode == 2:
        for i, v in enumerate(grid):
            if not v:
                game.board.notes[i] = 0x2AA
    test.assertFalse(game.hint_used)
    s = Logic()
    step = Step()
    test.assertEqual(lib.logic_init(c.byref(s), grid), 0)
    for n in range(729):
        test.assertEqual(lib.logic_next(c.byref(s), c.byref(step), 8192), 3)
        techniques.Techniques.proof(test, s, step)
        i = step.target
        expected = square(i)
        board = game.board
        before = bytes(board)
        test.assertEqual(lib.hint_start(g, hp, 8192), WHERE)
        test.assertEqual(
            (h.target, h.text, lib.hint_button(h.stage)),
            (i, f"Look at {expected}.".encode(), b"Why?"),
        )
        test.assertEqual(lib.hint_next(g, hp), WHY)
        test.assertEqual(lib.hint_button(h.stage), b"Show digit")
        test.assertEqual(h.text, reason(s, step).encode())
        placement = step.kind < 2
        test.assertEqual(lib.hint_next(g, hp), PUT if placement else REMOVE)
        d = digits(step.action)
        final = (
            f"{expected.capitalize()} takes {d}."
            if placement
            else f"Remove {d} from {expected}."
        )
        test.assertEqual(h.text, final.encode())
        test.assertEqual(
            lib.hint_button(h.stage), b"Place it" if placement else b"Remove notes"
        )
        test.assertEqual(before, bytes(board))
        notes = list(board.notes)
        excluded = list(board.excluded)
        if placement:
            notes[i] = 0
            for j in PEERS[i]:
                notes[j] &= ~step.action
        else:
            notes[i] &= ~step.action
            excluded[i] |= step.action
        rc = lib.logic_apply(c.byref(s), c.byref(step), 8192)
        test.assertIn(rc, (0, 1))
        test.assertEqual(lib.hint_apply(g, hp, n), APPLIED)
        test.assertEqual(bytes(board.grid), bytes(s.grid))
        test.assertEqual(list(board.notes), notes)
        test.assertEqual(list(board.excluded), excluded)
        if rc == 1:
            test.assertTrue(board.solved)
            test.assertEqual(bytes(board.grid), bytes(game.answer))
            return
    test.fail("No solution within the candidate bound")


@unittest.skipUnless(sys.platform.startswith("linux"), "host C compiler")
class Hints(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        folder = tempfile.TemporaryDirectory()
        cls.addClassCleanup(folder.cleanup)
        cls.lib = library(
            folder.name,
            "hints",
            "engine/game.c",
            "engine/solve.c",
            "engine/techniques.c",
            "engine/hint.c",
            "engine/make.c",
        )
        cls.lib.hint_button.restype = c.c_char_p

    def setUp(self):
        self.game = Game()
        self.g = c.byref(self.game)
        self.h = Hint()
        self.hp = c.byref(self.h)
        self.init(GRID)

    def init(self, grid):
        self.assertEqual(self.lib.game_init(self.g, grid), 2)

    def edit(self, action, digit=0):
        return self.lib.game_edit(self.g, action, digit, 1)

    def ask(self, budget=8192):
        return self.lib.hint_start(self.g, self.hp, budget)

    def advance(self):
        self.assertEqual(self.ask(), WHERE)
        self.assertEqual(self.lib.hint_next(self.g, self.hp), WHY)
        return self.lib.hint_next(self.g, self.hp)

    def apply(self):
        return self.lib.hint_apply(self.g, self.hp, 3)

    def refusal(self, status, budget=8192):
        old = bytes(self.game)
        self.assertEqual(self.ask(budget), status)
        self.assertEqual(bytes(self.game), old)
        self.assertFalse(self.lib.hint_button(self.h.stage))
        self.assertEqual(status, self.h.stage)

    def test_feedback(self):
        for flag in (0, 1):
            self.init(GRID)
            self.game.auto = flag
            self.game.board.selected = 1
            self.edit(PLACE, 2)
            self.assertFalse(self.lib.game_clash(self.g, 1))
            self.refusal(WRONG)
            self.assertEqual(
                self.h.text, b"One number is wrong. The first is at row 1, column 2."
            )
            self.game.board.selected = 2
            self.edit(PLACE, 5)
            self.refusal(WRONG)
            self.assertEqual(
                self.h.text, b"2 numbers are wrong. The first is at row 1, column 2."
            )
            self.assertFalse(self.game.hint_used)
            self.edit(UNDO)
            self.edit(UNDO)
            self.assertEqual(self.ask(), WHERE)
            self.init(ANSWER[:-1] + bytes(1))
            self.game.board.selected = 80
            self.edit(PLACE, 1)
            self.refusal(WRONG)
            self.assertEqual(self.h.target, 80)
            self.edit(PLACE, 3)
            self.refusal(SOLVED)

    def test_stale(self):
        self.init(ANSWER[:-1] + bytes(1))
        self.assertEqual(self.advance(), PUT)
        self.game.board.selected = 14
        self.assertEqual(self.apply(), APPLIED)
        self.assertEqual(bytes(self.game.board.grid), ANSWER)
        self.edit(UNDO)
        self.assertEqual(self.game.board.selected, 14)
        self.assertTrue(self.game.hint_used)
        self.assertEqual(self.advance(), PUT)
        self.edit(COLOUR)
        self.assertEqual(self.apply(), STALE)
        self.assertFalse(self.game.board.solved)
        self.assertEqual(self.advance(), PUT)
        self.edit(UNDO)
        self.assertEqual(self.apply(), STALE)
        self.assertEqual(self.advance(), PUT)
        self.edit(REDO)
        self.assertEqual(self.apply(), STALE)
        self.assertEqual(self.advance(), PUT)
        self.init(GRID)
        self.assertEqual(self.apply(), STALE)
        self.assertFalse(self.game.hint_used)
        self.assertEqual(self.ask(), WHERE)
        self.game.board.selected = 1
        self.edit(PLACE, 2)
        self.assertEqual(self.lib.hint_next(self.g, self.hp), WRONG)
        self.assertFalse(self.lib.hint_button(self.h.stage))
        self.edit(UNDO)
        self.assertEqual(self.ask(), WHERE)
        self.lib.game_pause(self.g, 1, 5)
        self.assertEqual(self.apply(), PAUSED)

    def test_bad_answer(self):
        self.init(ANSWER[:-1] + bytes(1))
        self.game.answer[80] = 1
        self.refusal(INVALID)

    def test_branching_colour(self):
        fixtures = techniques.Techniques()
        fixtures.lib = self.lib
        s = fixtures.fixture(12)
        for i in UNITS[9][2:]:
            s.mask[i] &= ~2
        p = Step()
        self.assertEqual(self.lib.logic_find(c.byref(s), 12, c.byref(p), 8192), 3)
        t = c.create_string_buffer(2048)
        self.assertTrue(self.lib.hint_reason(c.byref(s), c.byref(p), t))
        self.assertIn(b"Side A has r1c1. Side B has r1c2, r2c1.", t.value)
        self.assertIn(b"Two squares on side B clash", t.value)

    def test_refusals(self):
        self.game.paused = 1
        self.refusal(PAUSED)
        self.game.paused = 0
        self.game.board.selected = 90
        self.refusal(INVALID)
        self.game.board.selected = 0
        self.refusal(INVALID, 8193)
        self.game.board.grid[0] = 0
        self.refusal(CONTRADICTION)
        self.init(
            bytes(
                map(
                    int,
                    "100007090030020008009600500005300900010080002600004000300000010040000007007000300",
                )
            )
        )
        for _ in range(81):
            if self.ask() == STALLED:
                break
            self.advance()
            self.assertEqual(self.apply(), APPLIED)
        self.refusal(STALLED)
        self.refusal(LIMIT, 0)

    def test_elimination(self):
        from test_make import Puzzle, Work

        p = Puzzle()
        self.assertEqual(
            self.lib.make(2, 4, Work(512, 100000, 8192, 729), c.byref(p)), 0
        )
        for mode in range(3):
            self.init(p.grid)
            if mode == 1:
                self.edit(FILL)
            if mode == 2:
                for i, v in enumerate(p.grid):
                    if not v:
                        self.game.board.notes[i] = 0x2AA
            self.assertFalse(self.game.hint_used)
            consecutive = False
            last = None
            for _ in range(729):
                action = self.advance()
                self.assertIn(action, (PUT, REMOVE))
                t = self.h.target
                self.game.board.selected = (t + 1) % 81
                before = bytes(self.game.board)
                self.assertEqual(self.apply(), APPLIED)
                after = bytes(self.game.board)
                if action == REMOVE:
                    self.assertNotEqual(before, after)
                    self.assertTrue(self.game.board.excluded[t])
                    self.edit(UNDO)
                    self.assertEqual(bytes(self.game.board), before)
                    self.edit(REDO)
                    self.assertEqual(bytes(self.game.board), after)
                    if last != REMOVE:
                        j = next(
                            i
                            for i in range(81)
                            if not self.game.board.grid[i] and i != t
                        )
                        self.game.board.selected = j
                        saved = bytes(self.game.board.excluded)
                        self.edit(PLACE, self.game.answer[j] % 9 + 1)
                        self.refusal(WRONG)
                        self.edit(ERASE)
                        self.assertEqual(bytes(self.game.board.excluded), saved)
                    consecutive |= last == REMOVE
                last = action
                if self.game.board.solved:
                    break
            self.assertTrue(consecutive)
            self.assertTrue(self.game.board.solved)

    def test_reasons(self):
        fixtures = techniques.Techniques()
        fixtures.lib = self.lib
        for k in range(15):
            rule = min(k, 13) if k != 14 else 12
            s = fixtures.fixture(rule)
            if k == 14:
                for i in UNITS[10][2:]:
                    s.mask[i] &= ~2
            p = Step()
            self.assertEqual(self.lib.logic_find(c.byref(s), rule, c.byref(p), 8192), 3)
            fixtures.proof(s, p)
            text = c.create_string_buffer(2048)
            self.assertEqual(self.lib.hint_reason(c.byref(s), c.byref(p), text), 1)
            self.assertEqual(text.value, reason(s, p).encode())
            p.action ^= 4
            self.assertFalse(self.lib.hint_reason(c.byref(s), c.byref(p), text))
            self.assertFalse(text.value)

    def test_disclosure(self):
        self.init(ANSWER[:-1] + bytes(1))
        self.assertEqual(self.ask(), WHERE)
        self.assertEqual(self.h.text, b"Look at row 9, column 9.")
        restored = Game()
        self.assertEqual(
            self.lib.game_resume(
                c.byref(restored), bytes(self.game.clues), self.game.hint_used
            ),
            2,
        )
        self.assertFalse(restored.used)
        restored.board.selected = 80
        self.lib.game_edit(c.byref(restored), PLACE, 3, 1)
        self.assertTrue(restored.board.solved)
        self.assertTrue(restored.hint_used)
        self.assertEqual(self.lib.hint_next(self.g, self.hp), WHY)
        self.assertEqual(
            self.h.text,
            b"Its row, column and box already hold 1, 2, 4, 5, 6, 7, 8, 9. Only 3 is left.",
        )
        self.assertEqual(self.apply(), STALE)
        self.assertFalse(self.game.board.solved)
