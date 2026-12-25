"""What tools/latency.py makes of the times that it is given: slow, missing or within the limit."""

import unittest
from types import SimpleNamespace

from tools import latency


def found(**other):
    times = {kind: [10.0] * count for kind, (_, count) in latency.KINDS.items()}
    return {"window": list(latency.EXPECTED_WINDOW), **times, **other}


class Latency(unittest.TestCase):
    def test_within(self):
        self.assertEqual(latency.judge(found()), [])
        # Two of forty may be slow: that is what the 95th percentile leaves.
        self.assertEqual(latency.judge(found(hover=[10.0] * 38 + [900.0] * 2)), [])

    def test_too_slow(self):
        for kind, (name, count) in latency.KINDS.items():
            slow = [10.0] * (count - 3) + [51.0] * 3
            faults = latency.judge(found(**{kind: slow}))
            self.assertEqual(faults, [f"{name}: 51.0 ms, the limit is 50"])

    def test_missing(self):
        self.assertEqual(
            latency.judge(found(click=[10.0] * 39)),
            ["a click to its picture: 39 times of 40"],
        )
        self.assertEqual(len(latency.judge({})), len(latency.KINDS) + 1)
        self.assertEqual(
            latency.judge({"no picture": "a hover to its picture"}),
            ["a hover to its picture: no picture came"],
        )

    def test_wrong_window(self):
        self.assertEqual(
            latency.judge(found(window=[450, 656])),
            ["window size [450, 656] is not [675, 984]"],
        )
        self.assertEqual(
            latency.judge(found(window=None)),
            ["window size None is not [675, 984]"],
        )

    def test_burst_post_failure(self):
        class StubUser:
            def __init__(self):
                self.calls = 0

            def PostMessageW(self, *_args):
                self.calls += 1
                return 0 if self.calls == 5 else 1

        class StubWindow:
            window = 1
            user = StubUser()

        with self.assertRaises(latency.MeasurementError):
            latency.rounds(StubWindow(), "burst", 1, 0)

    def test_rounds(self):
        """One quiet round is enough, and three slow ones are a fault."""
        rounds = [[60.0] * 20, [20.0] * 20, [90.0] * 20]
        self.assertEqual(latency.best(lambda: rounds.pop(0)), [20.0] * 20)
        self.assertEqual(rounds, [[90.0] * 20])
        rounds = [[80.0] * 20, [60.0] * 20, [90.0] * 20]
        self.assertEqual(latency.best(lambda: rounds.pop(0)), [60.0] * 20)
        self.assertEqual(rounds, [])

    def test_squares(self):
        """Every input goes to another square, inside the puzzle of the measured window."""
        spots = [latency.square(i) for i in range(81)]
        self.assertEqual(len(set(spots)), 81)
        for spot in spots:
            self.assertTrue(20 < spot & 0xFFFF < 656 and 80 < spot >> 16 < 716)

    def test_move_uses_non_locking_button(self):
        """Move latency presses the header Difficulty button (no hold-lock timer) and moves off it."""
        sent = []

        class StubWindow:
            window = 1
            user = SimpleNamespace(GetDpiForWindow=lambda _hwnd: 144)

            def send(self, msg, wparam, lparam):
                sent.append(("send", msg, wparam, lparam))

            def settle(self):
                pass

            def answer(self, msg, wparam, lparam):
                sent.append(("answer", msg, wparam, lparam))
                return (5.0, 0.5)

        button = latency.difficulty(StubWindow())
        self.assertEqual(latency.rounds(StubWindow(), "move", 1, 2), [5.0])
        self.assertEqual(sent[0], ("send", latency.DOWN, 1, button))
        self.assertEqual(sent[1], ("answer", latency.MOVE, 1, latency.square(2)))
        self.assertEqual(sent[2], ("send", latency.UP, 0, latency.OUTSIDE))
        self.assertLess(button >> 16, 120)
        self.assertNotEqual(sent[0][3], sent[1][3])


if __name__ == "__main__":
    unittest.main()
