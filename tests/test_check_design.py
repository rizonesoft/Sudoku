"""The comparison itself, without a browser: tests/ has to run where Playwright is not installed."""

import copy
import importlib.util
import json
import os
import unittest
from pathlib import Path

try:
    import numpy as np
except ImportError:
    np = None

ROOT = Path(__file__).resolve().parents[1]


def module():
    spec = importlib.util.spec_from_file_location(
        "check_design", ROOT / "design/check_design.py"
    )
    made = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(made)
    return made


@unittest.skipUnless(
    np is not None and importlib.util.find_spec("PIL"), "needs NumPy and Pillow"
)
class Compare(unittest.TestCase):
    def setUp(self):
        self.check = module()
        self.layouts = json.loads(self.check.LAYOUT.read_text(encoding="utf-8"))

    def test_every_state_has_both_frames(self):
        self.assertEqual(
            {p.stem for p in self.check.FRAMES.glob("*.png")},
            {f"{s}-{t}" for s in self.layouts for t in ("dark", "light")},
        )

    @unittest.skipUnless("IMPOSSIBLE_SDK_DIR" in os.environ, "app_build.py names the pinned SDK")
    def test_the_page_has_the_symbols_the_program_is_built_with(self):
        """A new pin that draws a symbol anew fails here, before a state fails against an old frame."""
        self.assertEqual(list(self.check.symbols(Path(os.environ["IMPOSSIBLE_SDK_DIR"]))), [])

    def test_planted_faults_are_refused(self):
        state = next(iter(self.layouts))
        frames = {
            f"{state}-{t}": np.asarray(
                self.check.Image.open(self.check.FRAMES / f"{state}-{t}.png").convert(
                    "RGB"
                )
            )
            for t in ("dark", "light")
        }
        self.assertEqual(
            list(self.check.controls(frames, {state: self.layouts[state]})), []
        )
        for frame in frames.values():
            self.assertIsNone(
                self.check.compare_frame(frame, frame, self.layouts[state])
            )
            self.assertIn(
                "is ",
                self.check.compare_frame(frame, frame[:, :-1], self.layouts[state]),
            )

    def test_the_knob_of_a_switch_counts_but_not_its_edge(self):
        """The knob is no element of the layout, and two renderers draw its round edge differently."""
        layout = self.layouts["settings"]
        x, y, _, _ = next(
            item["box"]
            for item in layout["items"]
            if item["name"] == "Count digits left" and item.get("radius") == 10
        )
        for theme in ("dark", "light"):
            want = np.asarray(
                self.check.Image.open(
                    self.check.FRAMES / f"settings-{theme}.png"
                ).convert("RGB")
            )
            rows, cols = np.ogrid[: want.shape[0], : want.shape[1]]
            away = np.hypot(cols + 0.5 - (x + 30), rows + 0.5 - (y + 10))
            softer, gone = want.copy(), want.copy()
            softer[(away > 5) & (away < 7)] = want[y + 2, x + 12]
            gone[away < 7] = want[y + 2, x + 12]
            self.assertIsNone(self.check.compare_frame(want, softer, layout))
            self.assertIn("fill", self.check.compare_frame(want, gone, layout))

    def test_every_property_of_an_element_counts(self):
        want = next(iter(self.layouts.values()))
        self.assertIsNone(self.check.compare_layout(want, copy.deepcopy(want)))
        at = next(i for i, item in enumerate(want["items"]) if item.get("text"))
        for what, value in (
            ("box", [0, 0, 1, 1]),
            ("type", [99, 400]),
            ("radius", 99),
            ("ink", ["red", "red"]),
            ("fill", ["red", "red"]),
            ("text", "planted"),
        ):
            with self.subTest(what):
                got = copy.deepcopy(want)
                got["items"][at][what] = value
                self.assertIsNotNone(self.check.compare_layout(want, got))
        extra = copy.deepcopy(want)
        extra["items"].append({"name": "planted", "box": [0, 0, 1, 1]})
        self.assertIn("not in the design", self.check.compare_layout(want, extra))

    @unittest.skipUnless(importlib.util.find_spec("playwright"), "needs Playwright")
    def test_the_page_is_replayed_state_after_state(self):
        frames, layouts = self.check.replay(["playing", "clash"])
        self.assertEqual(list(layouts), ["playing", "clash"])
        for state in layouts:
            self.assertEqual(layouts[state]["size"], self.layouts[state]["size"])
            self.assertEqual(
                list(frames[f"{state}-dark"].shape[1::-1]), layouts[state]["size"]
            )

    @unittest.skipUnless(importlib.util.find_spec("playwright"), "needs Playwright")
    def test_a_pixel_shows_at_every_width(self):
        for width in self.check.WIDTHS:
            with self.subTest(width):
                frames, layouts = self.check.replay(["playing", "all-notes"], width)
                self.assertEqual(list(self.check.controls(frames, layouts)), [])
                for key, frame in frames.items():
                    self.assertIsNotNone(
                        self.check.compare_frame(
                            frame,
                            np.roll(frame, 1, axis=1),
                            layouts[key.rsplit("-", 1)[0]],
                        ),
                        key,
                    )

    @unittest.skipUnless(importlib.util.find_spec("playwright"), "needs Playwright")
    def test_a_wrong_proportion_at_another_width(self):
        # A slight one shows in the places and types, a large one in the picture too.
        for width, slight, large in (
            (
                320,
                "#board button{font-size:6.6cqw!important}",
                "#board button{font-size:9cqw!important}",
            ),
            (
                756,
                "#pad button{height:12cqw!important}",
                "#pad button{height:9cqw!important}",
            ),
        ):
            with self.subTest(width):
                key = "playing-dark"
                frames, layouts = self.check.replay(["playing"], width)
                want = layouts["playing"]
                self.assertEqual(
                    want["size"], list(self.check.window(width, "playing"))
                )
                self.assertIsNone(
                    self.check.compare_frame(frames[key], frames[key], want)
                )
                self.assertIsNone(self.check.compare_layout(want, want))
                _, moved = self.check.replay(["playing"], width, slight)
                self.assertIsNotNone(self.check.compare_layout(want, moved["playing"]))
                others, _ = self.check.replay(["playing"], width, large)
                self.assertIsNotNone(
                    self.check.compare_frame(frames[key], others[key], want)
                )


if __name__ == "__main__":
    unittest.main()
