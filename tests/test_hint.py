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
        test.assertTrue(h.text.endswith(b"."))
        if step.kind >= 2:
            for j in step.cells[: step.length]:
                test.assertIn(f"r{j // 9 + 1}c{j % 9 + 1}".encode(), h.text)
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
            self.assertIn(
                (
                    "Earlier deductions and its peers rule out 2, 3, 4, 5, 6, 7, 8, 9. Only 1 is left.",
                    "In row 1 every other empty square rules out 1.",
                    "r1c1, r1c2 must use 1, 2.",
                    "1, 2 can only go in r1c1, r1c2.",
                    "r1c1, r1c2, r1c3 must use 1, 2, 3.",
                    "1, 2, 3 can only go in r1c1, r1c2, r1c3.",
                    "In box 1, 1 can only go in r1c1, r1c2. That rules it out elsewhere on the same line.",
                    "In row 1, 1 can only go in r1c1, r1c2. That rules it out elsewhere in their box.",
                    "For 1, the only places in these two rows",
                    "For 1, the only places in these three rows",
                    "forces 3 into one of the other two.",
                    "forces 3 into one of the three.",
                    "The target sees both sides",
                    "If the first end lacks 3, the other end must take it.",
                    "Two squares on the target's side clash",
                )[k],
                text.value.decode(),
            )
            p.action ^= 4
            self.assertFalse(self.lib.hint_reason(c.byref(s), c.byref(p), text))
            self.assertFalse(text.value)

    def test_disclosure(self):
        self.init(ANSWER[:-1] + bytes(1))
        self.assertEqual(self.ask(), WHERE)
        self.assertEqual(self.h.text, b"Look at row 9, column 9.")
        restored = Game.from_buffer_copy(self.game)
        self.assertTrue(restored.hint_used)
        self.assertEqual(self.lib.hint_next(self.g, self.hp), WHY)
        self.assertEqual(
            self.h.text,
            b"Its row, column and box already hold 1, 2, 4, 5, 6, 7, 8, 9. Only 3 is left.",
        )
        self.assertEqual(self.apply(), STALE)
        self.assertFalse(self.game.board.solved)
