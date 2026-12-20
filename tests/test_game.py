"""Exercise the gameplay engine against a separate list-based model."""

import ctypes as c
import random
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.make_hard import library

PLACE, NOTE, ERASE, COLOUR, FILL, UNDO, REDO, REMOVE = range(8)
CHANGED, SAME, BAD, FIXED, OCCUPIED, WRONG, FULL, SOLVED, STOPPED = range(9)
GRID = bytes(
    map(
        int,
        "500000000000009200360408050007090000010002500040000080000000940200007005070600000",
    )
)
ANSWER = bytes(
    map(
        int,
        "591236478784159236362478159827594361613782594945361782156823947238947615479615823",
    )
)
CELLS = c.c_uint8 * 81


class Board(c.Structure):
    _fields_ = [
        ("notes", c.c_uint16 * 81),
        ("excluded", c.c_uint16 * 81),
        ("grid", CELLS),
        ("colour", CELLS),
        ("selected", c.c_uint8),
        ("solved", c.c_uint8),
    ]


class Game(c.Structure):
    _fields_ = [
        ("board", Board),
        ("history", Board * 1000),
        ("clues", CELLS),
        ("answer", CELLS),
        ("head", c.c_uint),
        ("cursor", c.c_uint),
        ("used", c.c_uint),
        ("elapsed", c.c_uint64),
        ("last", c.c_uint64),
        ("started", c.c_uint8),
        ("paused", c.c_uint8),
        ("auto", c.c_uint8),
        ("hint_used", c.c_uint8),
        ("truncated", c.c_uint8),
    ]


class Check(c.Structure):
    _fields_ = [("wrong", c.c_uint), ("first", c.c_int)]


def peers(i):
    r, k = divmod(i, 9)
    box = 27 * (r // 3) + 3 * (k // 3)
    return (
        {9 * r + j for j in range(9)}
        | {9 * j + k for j in range(9)}
        | {box + j + 9 * m for j in range(3) for m in range(3)}
    ) - {i}


PEERS = list(map(peers, range(81)))


@unittest.skipUnless(sys.platform.startswith("linux"), "host C compiler")
class Play(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        folder = tempfile.TemporaryDirectory()
        cls.addClassCleanup(folder.cleanup)
        cls.lib = library(folder.name, "play", "engine/game.c", "engine/solve.c")
        cls.lib.game_message.restype = c.c_char_p
        cls.lib.game_check.restype = Check
        cls.lib.game_tick.argtypes = [c.POINTER(Game), c.c_uint64]
        cls.lib.game_pause.argtypes = [c.POINTER(Game), c.c_int, c.c_uint64]
        cls.lib.game_edit.argtypes = [c.POINTER(Game), c.c_int, c.c_uint, c.c_uint64]

    def setUp(self):
        self.g = Game()
        self.ptr = c.byref(self.g)
        self.assertEqual(self.lib.game_init(self.ptr, GRID), 2)
        self.b = self.g.board

    def edit(self, a, d=0, t=0):
        return self.lib.game_edit(self.ptr, a, d, t)

    def test_model(self):
        rand = random.Random(603).randrange
        board = bytearray(GRID)
        marks = [0] * 81
        tint = bytearray(81)
        past, future = [], []
        for n in range(1000000):
            i = self.b.selected = rand(81)
            a = rand(8)
            d = (
                rand(1, 10)
                if a in (NOTE, PLACE)
                else 2 * rand(1, 512)
                if a == REMOVE
                else 0
            )
            prev = (board[:], marks[:], tint[:], i)
            result = CHANGED
            if a in (UNDO, REDO):
                src, dst = (past, future) if a == UNDO else (future, past)
                if src:
                    dst.append(prev)
                    board, marks, tint, i = src.pop()
                else:
                    result = SAME
            elif a == COLOUR:
                tint[i] = (tint[i] + 1) % 4
            elif a == FILL:
                marks = [
                    0
                    if board[j]
                    else sum(
                        1 << v for v in set(range(1, 10)) - {board[k] for k in PEERS[j]}
                    )
                    for j in range(81)
                ]
            elif GRID[i]:
                result = FIXED
            elif a in (NOTE, REMOVE):
                if board[i]:
                    result = OCCUPIED
                elif a == NOTE:
                    marks[i] ^= 1 << d
                else:
                    marks[i] &= ~d
            else:
                if d and d == board[i]:
                    result = SAME
                board[i] = d
                marks[i] = 0
                if d and result != SAME:
                    for k in PEERS[i]:
                        marks[k] &= ~(1 << d)
            if a not in (UNDO, REDO) and result == CHANGED:
                if prev == (board, marks, tint, i):
                    result = SAME
                else:
                    past.append(prev)
                    if len(past) > 1000:
                        past.pop(0)
                    future.clear()
            actual = self.edit(a, d, n)
            if (
                actual != result
                or bytes(self.b.grid) != board
                or list(self.b.notes) != marks
                or bytes(self.b.colour) != tint
                or self.b.selected != i
                or self.b.solved
                or self.g.cursor != len(past)
                or self.g.used != len(past) + len(future)
            ):
                self.fail((n, i, a, d, result, actual))

    def test_history(self):
        states = []
        empty = [i for i, v in enumerate(GRID) if not v]
        rng = random.Random(413)
        for n in range(1100):
            self.b.selected = i = rng.choice(empty)
            states.append(bytes(self.b))
            if n % 3 == 0:
                a, d = COLOUR, 0
            elif self.b.grid[i]:
                a, d = ERASE, 0
            else:
                a, d = (PLACE if n % 3 == 1 else NOTE), rng.randrange(1, 10)
            self.assertEqual(self.edit(a, d), CHANGED)
        states.append(bytes(self.b))
        self.assertEqual(len(set(states)), 1101)
        for state in reversed(states[100:-1]):
            self.assertEqual(self.edit(UNDO), CHANGED)
            self.assertEqual(bytes(self.b), state)
        self.assertEqual(self.edit(UNDO), SAME)
        for state in states[101:]:
            self.assertEqual(self.edit(REDO), CHANGED)
            self.assertEqual(bytes(self.b), state)
        self.assertEqual(self.edit(REDO), SAME)
        self.edit(UNDO)
        self.b.selected = 0
        for a, d in [(PLACE, 1), (ERASE, 0), (NOTE, 5), (REMOVE, 4)]:
            self.assertEqual(self.edit(a, d), FIXED)
        self.assertEqual(
            self.lib.game_message(FIXED), b"That number is part of the puzzle."
        )
        self.assertEqual(self.edit(REDO), CHANGED)
        self.assertEqual(self.edit(UNDO), CHANGED)
        self.edit(FILL)
        self.assertEqual(self.edit(REDO), SAME)
        self.edit(UNDO)
        self.edit(COLOUR)
        self.assertEqual(self.edit(REDO), SAME)

    def test_notes(self):
        self.b.selected = 1
        self.edit(NOTE, 2)
        self.edit(NOTE, 2)
        self.assertFalse(self.b.notes[1])
        self.edit(NOTE, 5)
        old = bytes(self.b)
        self.edit(FILL)
        filled = bytes(self.b)
        for i in range(81):
            allowed = set(range(1, 10)) - {GRID[j] for j in PEERS[i]}
            self.assertEqual(
                self.b.notes[i], 0 if GRID[i] else sum(1 << d for d in allowed)
            )
        self.edit(UNDO)
        self.assertEqual(bytes(self.b), old)
        self.edit(REDO)
        self.assertEqual(bytes(self.b), filled)
        self.edit(PLACE, 9)
        before = bytes(self.g)
        self.assertEqual(self.edit(NOTE, 1), OCCUPIED)
        self.assertEqual(bytes(self.g), before)
        self.assertEqual(
            self.lib.game_message(OCCUPIED), b"Erase the number before adding notes."
        )
        self.edit(UNDO)
        self.assertEqual(bytes(self.b), filled)

    def test_row_only(self):
        for i in (1, 4):
            self.b.selected = i
            self.assertEqual(self.edit(PLACE, 2), CHANGED)
        for i in (1, 4):
            self.assertEqual({j for j in PEERS[i] if self.b.grid[j] == 2}, {1, 4} - {i})
            self.assertTrue(self.lib.game_clash(self.ptr, i))
        self.edit(UNDO)
        self.assertFalse(self.lib.game_clash(self.ptr, 1))

    def test_feedback(self):
        for i in (8, 72, 10):
            self.b.selected = i
            self.assertEqual(self.edit(PLACE, 5), CHANGED)
            self.assertTrue(self.lib.game_clash(self.ptr, i))
            self.assertFalse(self.lib.game_clash(self.ptr, 0))
            self.edit(PLACE, ANSWER[i])
            self.assertFalse(self.lib.game_clash(self.ptr, i))
            self.edit(UNDO)
            self.assertTrue(self.lib.game_clash(self.ptr, i))
            self.edit(UNDO)
            self.assertFalse(self.lib.game_clash(self.ptr, i))
        self.b.selected = 1
        self.assertEqual(self.edit(PLACE, 2), CHANGED)
        self.assertFalse(self.lib.game_clash(self.ptr, 1))
        self.g.auto = 1
        self.b.selected = 2
        self.assertEqual(self.edit(PLACE, 4), WRONG)
        check = self.lib.game_check(self.ptr)
        self.assertEqual((check.wrong, check.first, self.b.selected), (2, 1, 1))
        self.edit(UNDO)
        self.edit(UNDO)
        self.assertEqual(self.edit(PLACE, ANSWER[self.b.selected]), CHANGED)
        self.assertEqual(self.lib.game_check(self.ptr).wrong, 0)

    def test_long_pause(self):
        self.edit(FILL, 0, 1)
        self.lib.game_pause(self.ptr, 1, 2**34 + 3)
        self.assertEqual(self.g.elapsed, 2**34 + 2)

    def test_credit_candidates(self):
        can_finish = self.lib.game_can_finish_edit
        self.assertEqual(self.lib.game_init(self.ptr, ANSWER[:-2] + bytes(2)), 2)
        self.assertFalse(can_finish(self.ptr, 79, PLACE))
        self.b.selected = 79
        self.assertEqual(self.edit(PLACE, 2), CHANGED)
        self.assertFalse(can_finish(self.ptr, 79, PLACE))
        self.assertFalse(can_finish(self.ptr, 80, NOTE))
        self.assertFalse(can_finish(self.ptr, 80, UNDO))
        self.assertTrue(can_finish(self.ptr, 80, PLACE))
        self.b.selected = 80
        self.assertEqual(self.edit(PLACE, 1), FULL)
        self.assertFalse(can_finish(self.ptr, 0, PLACE))
        self.assertTrue(can_finish(self.ptr, 80, PLACE))
        self.assertEqual(self.edit(PLACE, 3), SOLVED)
        self.assertEqual(self.edit(UNDO), CHANGED)
        self.assertTrue(can_finish(self.ptr, 80, REDO))
        self.assertEqual(self.edit(REDO), SOLVED)

    def test_clock(self):
        for auto in (0, 1):
            self.assertEqual(self.lib.game_init(self.ptr, ANSWER[:-2] + bytes(2)), 2)
            self.g.auto = auto
            self.b.selected = 79
            self.edit(PLACE, 2, 500)
            self.assertEqual(self.g.elapsed, 0)
            self.lib.game_pause(self.ptr, 1, 800)
            self.assertEqual(self.edit(UNDO, 0, 900), STOPPED)
            self.lib.game_pause(self.ptr, 0, 1200)
            self.b.selected = 80
            self.assertEqual(self.edit(PLACE, 1, 1300), FULL)
            self.assertEqual((self.g.elapsed, self.b.solved), (400, 0))
            self.assertEqual(self.edit(PLACE, 3, 1400), SOLVED)
            self.lib.game_tick(self.ptr, 1600)
            self.assertEqual((self.g.elapsed, self.b.solved), (500, 1))
            self.edit(UNDO, 0, 1900)
            self.lib.game_tick(self.ptr, 2000)
            self.lib.game_tick(self.ptr, 1999)
            self.assertEqual((self.g.elapsed, self.b.solved), (600, 0))
            self.assertEqual(self.edit(REDO, 0, 2100), SOLVED)
            self.lib.game_tick(self.ptr, 3000)
            self.assertEqual(self.g.elapsed, 700)

    def test_invalid(self):
        for a, d in [
            (PLACE, 10),
            (NOTE, 0),
            (COLOUR, 1),
            (REMOVE, 1),
            (REMOVE, 1024),
            (-1, 0),
            (8, 0),
        ]:
            self.assertEqual(self.edit(a, d), BAD)
        self.b.selected = 81
        self.assertEqual(self.edit(ERASE), BAD)
        before = bytes(self.g)
        self.assertNotEqual(self.lib.game_init(self.ptr, bytes(81)), 2)
        self.assertEqual(before, bytes(self.g))
