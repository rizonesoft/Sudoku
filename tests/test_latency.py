"""What tools/latency.py makes of the times that it is given: slow, missing or within the limit."""

import unittest
from types import SimpleNamespace

from unittest import mock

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
            latency.unmeasured(found(click=[10.0] * 39)),
            ["a click to its picture: 39 times of 40"],
        )
        self.assertEqual(len(latency.unmeasured({})), len(latency.KINDS) + 1)
        self.assertEqual(
            latency.unmeasured({"no picture": "a hover to its picture"}),
            ["a hover to its picture: no picture came"],
        )
        self.assertEqual(latency.judge(found(click=[10.0] * 39)), [])

    def test_wrong_window(self):
        self.assertEqual(
            latency.unmeasured(found(window=[450, 656])),
            ["window size [450, 656] is not [675, 984]"],
        )
        self.assertEqual(
            latency.unmeasured(found(window=None)),
            ["window size None is not [675, 984]"],
        )
        self.assertEqual(latency.judge(found(window=[450, 656])), [])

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

    def test_size_window(self):
        """Client sizing uses the reported outer frame so 96 DPI and 144 DPI both hit [675, 984]."""

        class Rect:
            def __init__(self, left=0, top=0, right=0, bottom=0):
                self.left, self.top, self.right, self.bottom = left, top, right, bottom

        calls = []

        class StubUser:
            def __init__(self):
                self.client = (450, 656)

            def GetClientRect(self, _hwnd, ref):
                ref.right, ref.bottom = self.client
                return 1

            def GetWindowRect(self, _hwnd, ref):
                ref.left, ref.top = 0, 0
                ref.right, ref.bottom = self.client[0] + 16, self.client[1] + 8
                return 1

            def SetWindowPos(self, _hwnd, _after, x, y, w, h, flags):
                calls.append((x, y, w, h, flags))
                self.client = (w - 16, h - 8)
                return 1

        stub = SimpleNamespace(
            window=1,
            width=0,
            height=0,
            user=StubUser(),
            w=SimpleNamespace(RECT=Rect),
            c=SimpleNamespace(byref=lambda obj: obj),
            settle=lambda _delay=0: None,
        )
        latency.size_window(stub)
        self.assertEqual(calls, [(0, 0, 691, 992, 0x0416)])
        self.assertEqual((stub.width, stub.height), (675, 984))

    def test_partially_visible_menu(self):
        """A menu drawing all of the visible window passes even when less than 95% fits on screen."""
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
                return (10.0, 0.75)

        with mock.patch.object(latency, "on_screen", return_value=0.75):
            self.assertEqual(latency.rounds(StubWindow(), "menu", 1, 0), [10.0])

    def test_digit_key_hover_and_press(self):
        """Hover and press latency target digit keys at both 96 and 144 DPI."""
        for dpi, size in ((96, (450, 656)), (144, (675, 984))):
            stub = SimpleNamespace(
                window=1,
                width=size[0],
                height=size[1],
                user=SimpleNamespace(GetDpiForWindow=lambda _hwnd, d=dpi: d),
            )
            keys = [latency.digit_key(stub, i) for i in range(9)]
            self.assertEqual(len(set(keys)), 9)
            for spot in keys:
                x, y = spot & 0xFFFF, spot >> 16
                self.assertTrue(0 < x < size[0] and size[1] * 0.75 < y < size[1] * 0.95)
        sent = []

        class StubWindow:
            window = 1
            width, height = 675, 984
            user = SimpleNamespace(GetDpiForWindow=lambda _hwnd: 144)

            def send(self, msg, wparam, lparam):
                sent.append(("send", msg, wparam, lparam))

            def settle(self):
                pass

            def answer(self, msg, wparam, lparam):
                sent.append(("answer", msg, wparam, lparam))
                return (5.0, 0.5)

        stub = StubWindow()
        self.assertEqual(latency.rounds(stub, "hover", 1, 2), [5.0])
        self.assertEqual(sent[0], ("answer", latency.MOVE, 0, latency.digit_key(stub, 2)))
        sent.clear()
        self.assertEqual(latency.rounds(stub, "press", 1, 3), [5.0])
        self.assertEqual(sent[0], ("answer", latency.DOWN, 1, latency.digit_key(stub, 3)))
        self.assertEqual(sent[1], ("send", latency.UP, 0, latency.OUTSIDE))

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
