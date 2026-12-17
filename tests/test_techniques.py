"""Independent premise checks for Sudoku deductions."""

import ctypes as c
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.make_hard import library, puzzles

ALL = 1022
UNITS = (
    [[9 * r + j for j in range(9)] for r in range(9)]
    + [[9 * j + r for j in range(9)] for r in range(9)]
    + [
        [27 * (r // 3) + 3 * (r % 3) + 9 * (j // 3) + j % 3 for j in range(9)]
        for r in range(9)
    ]
)
PEERS = [
    set().union(*(set(unit) for unit in UNITS if i in unit)) - {i} for i in range(81)
]


class Logic(c.Structure):
    _fields_ = [("grid", c.c_uint8 * 81), ("mask", c.c_uint16 * 81)]


class Step(c.Structure):
    _fields_ = [
        ("kind", c.c_uint8),
        ("target", c.c_uint8),
        ("unit", c.c_uint8),
        ("length", c.c_uint8),
        ("cells", c.c_uint8 * 81),
        ("digits", c.c_uint16),
        ("action", c.c_uint16),
        ("side", c.c_uint8 * 81),
    ]


@unittest.skipUnless(sys.platform.startswith("linux"), "host C compiler")
class Techniques(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.lib = library(
            tmp.name,
            "steps",
            "tests/plain.c",
            "tests/compare.c",
            "engine/techniques.c",
            "engine/solve.c",
        )

    def initial(self, grid=bytes(81)):
        state = Logic()
        self.assertEqual(self.lib.logic_init(c.byref(state), grid), 0)
        return state

    def test_missing_unit_digit(self):
        for unit in (0, 9, 18):
            state = self.initial()
            for i in UNITS[unit]:
                state.mask[i] &= ~2
            self.assertEqual(
                self.lib.logic_next(c.byref(state), c.byref(Step()), 8192), -1
            )

    def test_status(self):
        state = self.initial()
        step = Step()
        self.assertEqual(self.lib.logic_next(c.byref(state), c.byref(step), 100), 2)
        state.mask[0] = 0
        self.assertEqual(self.lib.logic_next(c.byref(state), c.byref(step), 100), -1)
        state.mask[0] = 2048
        self.assertEqual(self.lib.logic_next(c.byref(state), c.byref(step), 100), -2)
        for first, expected in [(bytes([10]), -2), (bytes([1, 1]), -1)]:
            self.assertEqual(
                self.lib.logic_init(c.byref(state), first + bytes(81 - len(first))),
                expected,
            )

    def proof(self, s, p):
        k, t, u, d = p.kind, p.target, p.unit, p.digits
        w = p.cells[: p.length]
        self.assertEqual(len(w), len(set(w)))
        self.assertTrue(all(i < 81 and not s.grid[i] and s.mask[i] for i in w))
        self.assertLess(u, 27)
        if k >= 10:
            self.assertEqual(u, 0)
        self.assertFalse(d & ~ALL)
        m = s.mask
        self.assertTrue(m[t] and d and p.action)
        self.assertFalse(p.action & ~m[t])
        bits = [1 << i for i in range(1, 10) if (1 << i) & d]
        if k < 6:
            n = k // 2 + 1
            self.assertEqual(len(w), n)
            self.assertEqual(len(bits), n)
            self.assertTrue(set(w + [t]) <= set(UNITS[u]))
            if k % 2:
                self.assertEqual({i for i in UNITS[u] if m[i] & d}, set(w))
                self.assertIn(t, w)
                expected = m[t] & ~d
            else:
                self.assertEqual(
                    set(bits),
                    {1 << j for i in w for j in range(1, 10) if m[i] & (1 << j)},
                )
                if n > 1:
                    self.assertNotIn(t, w)
                expected = m[t] & d
            if n == 1:
                self.assertEqual(t, w[0])
                expected = d
        elif k < 8:
            self.assertEqual(len(bits), 1)
            self.assertEqual(u >= 18, k == 6)
            self.assertEqual(set(w), {i for i in UNITS[u] if m[i] & d})
            self.assertNotIn(t, UNITS[u])
            self.assertTrue(
                any(
                    set(w + [t]) <= set(unit)
                    for unit in (UNITS[:18] if k == 6 else UNITS[18:])
                )
            )
            expected = d
        elif k < 10:
            self.assertEqual(len(bits), 1)
            line = (lambda i: i // 9) if u < 9 else (lambda i: i % 9)
            cross = (lambda i: i % 9) if u < 9 else (lambda i: i // 9)
            rows = set(map(line, w))
            self.assertEqual(u, min(rows) + (0 if u < 9 else 9))
            self.assertTrue(all(sum(line(i) == r for i in w) >= 2 for r in rows))
            cols = set(map(cross, w))
            self.assertEqual(len(rows), k - 6)
            self.assertEqual(len(cols), k - 6)
            self.assertEqual(
                set(w), {i for i in range(81) if line(i) in rows and m[i] & d}
            )
            self.assertNotIn(line(t), rows)
            self.assertIn(cross(t), cols)
            expected = d
        elif k < 12:
            a, b, h = w
            self.assertEqual(len(bits), 3)
            self.assertEqual(m[a] | m[b] | m[h], d)
            self.assertEqual([m[i].bit_count() for i in w], [k - 8, 2, 2])
            self.assertTrue({b, h} <= PEERS[a] & PEERS[t])
            expected = m[b] & m[h]
            self.assertEqual(expected.bit_count(), 1)
            self.assertEqual(bool(expected & m[a]), k == 11)
            if k == 11:
                self.assertIn(t, PEERS[a])
        elif k == 12:
            self.assertEqual(len(bits), 1)
            links = [{i for i in unit if m[i] & d} for unit in UNITS]
            colours = {w[0]: 0}
            for i in w[1:]:
                parents = {colours[j] for j in colours if {i, j} in links}
                self.assertEqual(len(parents), 1)
                colours[i] = 1 - parents.pop()
            self.assertEqual(p.side[: p.length], [colours[i] + 1 for i in w])
            same = any(i in PEERS[t] and colours[i] == colours.get(t) for i in w)
            both = {colours[i] for i in w if i in PEERS[t]} == {0, 1}
            self.assertTrue(same or both)
            expected = d
        else:
            self.assertEqual(k, 13)
            self.assertTrue(3 <= len(w) <= 13)
            self.assertTrue({w[0], w[-1]} <= PEERS[t])
            self.assertNotIn(t, w)
            self.assertEqual(len(bits), 1)
            last = d
            for j, i in enumerate(w):
                if j:
                    self.assertIn(i, PEERS[w[j - 1]])
                self.assertEqual(m[i].bit_count(), 2)
                self.assertTrue(m[i] & last)
                last = m[i] ^ last
            expected = last
            self.assertEqual(expected, d)
        self.assertEqual(p.action, expected)

    def fixture(self, kind):
        s = self.initial()
        m = s.mask

        def confine(unit, keep, bits):
            for i in UNITS[unit]:
                if i not in keep:
                    m[i] &= ~bits

        if kind <= 5:
            n = kind // 2 + 1
            digits = (2 << n) - 2
            if kind % 2:
                confine(0, range(n), digits)
            else:
                for i in range(n):
                    m[i] = digits
        elif kind in (6, 7, 12):
            confine(18 if kind == 6 else 0, [0, 1], 2)
        elif kind in (8, 9):
            for row in (0, 3, 6)[: kind - 6]:
                confine(row, [9 * row + 3 * i for i in range(kind - 6)], 2)
        elif kind == 11:
            m[0], m[1], m[27] = 14, 10, 12
        else:
            m[0], m[3], m[27] = 6, 10, 12
        return s

    def test_bad_proofs(self):
        s = self.initial(bytes([3]) + bytes(80))
        s.mask[1] = 6
        p = Step(kind=2, target=2, length=2, digits=6, action=6)
        p.cells[1] = 1
        with self.assertRaises(AssertionError):
            self.proof(s, p)
        s = self.fixture(8)
        self.assertEqual(self.lib.logic_find(c.byref(s), 8, c.byref(p), 8192), 3)
        p.unit = 8
        with self.assertRaises(AssertionError):
            self.proof(s, p)

    def test_ties(self):
        for k, expected in [(0, (1, [1])), (2, (2, [0, 1])), (8, (9, [0, 3, 27, 30]))]:
            s = self.fixture(k)
            if k == 0:
                s.mask[0], s.mask[1], s.mask[7] = ALL, 4, 8
            p = Step()
            self.assertEqual(self.lib.logic_find(c.byref(s), k, c.byref(p), 8192), 3)
            self.assertEqual((p.target, p.cells[: p.length]), expected)

    def test_each_rule(self):
        for k in range(14):
            for transposed in [False, True]:
                with self.subTest(rule=k, transpose=transposed):
                    s = self.fixture(k)
                    if transposed:
                        s.mask[:] = [s.mask[i % 9 * 9 + i // 9] for i in range(81)]
                    p = Step()
                    self.assertEqual(
                        self.lib.logic_find(c.byref(s), k, c.byref(p), 8192), 3
                    )
                    self.proof(s, p)
                    before = bytes(s)
                    bad = Step.from_buffer_copy(p)
                    bad.cells[0] = 80
                    self.assertEqual(
                        self.lib.logic_apply(c.byref(s), c.byref(bad), 8192), -2
                    )
                    self.assertEqual(before, bytes(s))
                    # Break one premise, leaving all other restrictions intact.
                    if k in (6, 7, 12):
                        i = 9 if k == 6 else 3
                        s.mask[i % 9 * 9 + i // 9 if transposed else i] = ALL
                    elif k in (1, 3, 5, 8, 9):
                        for i in range(81):
                            if s.mask[i] != ALL:
                                s.mask[i] = ALL
                                break
                    else:
                        s.mask[0] = ALL
                    self.assertEqual(
                        self.lib.logic_find(c.byref(s), k, c.byref(p), 8192), 2
                    )

    def test_chain_bound(self):
        for length in [13, 14]:
            s = self.initial()
            path = [0, 1, 28, 29, 56, 57, 12, 13, 40, 42, 24, 25, 70, 71][:length]
            bits = [2] + [1 << (2 + i % 8) for i in range(length - 1)] + [2]
            for i, a in enumerate(path):
                for j in range(i + 2, length):
                    if bits[i] == bits[j + 1] and bits[i] != 2:
                        for t in PEERS[a] & PEERS[path[j]]:
                            s.mask[t] &= ~bits[i]
            for i, a in enumerate(path):
                s.mask[a] = bits[i] | bits[i + 1]
            p = Step()
            self.assertEqual(self.lib.logic_find(c.byref(s), 13, c.byref(p), 0), 4)
            self.assertEqual(self.lib.logic_find(c.byref(s), 13, c.byref(p), 1), 4)
            result = self.lib.logic_find(c.byref(s), 13, c.byref(p), 8192)
            if length == 13:
                self.assertEqual(result, 3)
                self.assertEqual(p.length, 13)
                self.proof(s, p)
            else:
                self.assertEqual(result, 2)

    def test_colour_wrap(self):
        s = self.fixture(12)
        for i in UNITS[10][2:]:
            s.mask[i] &= ~2
        p = Step()
        self.assertEqual(self.lib.logic_find(c.byref(s), 12, c.byref(p), 8192), 3)
        self.assertIn(p.target, (0, 10))
        self.proof(s, p)
        s.mask[19] |= 2
        self.assertEqual(self.lib.logic_find(c.byref(s), 12, c.byref(p), 8192), 3)
        self.assertNotIn(p.target, p.cells[: p.length])

    def test_corpus(self):
        seen = set()
        kinds = set()
        multi = False
        for grid, answer in puzzles(self.lib.plain, 5000):
            s = self.initial(grid)
            # A clue subset proved unique by plain search stays unique when
            # filled only with digits from its independently known answer.
            prior = 0
            for _ in range(730):
                p = Step()
                result = self.lib.logic_next(c.byref(s), c.byref(p), 8192)
                self.assertIn(result, (1, 2, 3, 4))
                if result == 1:
                    self.assertEqual(bytes(s.grid), answer)
                    break
                first = None
                for k in range(14):
                    q = Step()
                    status = self.lib.logic_find(c.byref(s), k, c.byref(q), 8192)
                    if status == 4:
                        self.assertEqual(k, 13)
                        continue
                    if status == 2:
                        continue
                    self.assertEqual(status, 3)
                    kinds.add(k)
                    if first is None:
                        first = q
                    self.proof(s, q)
                    correct = 1 << answer[q.target]
                    if k < 2:
                        self.assertEqual(q.action, correct)
                    else:
                        self.assertFalse(q.action & correct)
                if first is None:
                    self.assertIn(result, (2, 4))
                    break
                self.assertEqual(result, 3)
                self.assertEqual(bytes(p), bytes(first))
                self.assertEqual(p.kind, first.kind)
                self.assertEqual(self.lib.compare(bytes(s.grid), answer), 0)
                seen.add(bytes(s.grid))
                before = list(s.mask)
                if p.kind < 2:
                    multi |= prior >= 2
                    prior = 0
                    before[p.target] = 0
                    for t in PEERS[p.target]:
                        before[t] &= ~p.action
                else:
                    prior += 1
                    before[p.target] &= ~p.action
                self.assertIn(
                    self.lib.logic_apply(c.byref(s), c.byref(p), 8192), (0, 1)
                )
                self.assertEqual(list(s.mask), before)
                if len(seen) == 100000:
                    self.assertEqual(kinds, set(range(14)))
                    self.assertTrue(multi)
                    return
        self.fail(f"only {len(seen)} distinct grids")
