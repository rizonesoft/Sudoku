import copy
import importlib.util
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
CAPTURE = (
    Path(os.getenv("IMPOSSIBLE_BUILD", ROOT / "build/linux")) / "Sudoku-capture.exe"
)


@unittest.skipUnless(
    sys.platform == "linux"
    and importlib.util.find_spec("playwright")
    and os.path.exists("/proc/sys/fs/binfmt_misc/WSLInterop"),
    "needs WSL, which starts the program, and the browser that draws the design",
)
class Questions(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        from tools import check_questions

        cls.tool = check_questions
        cls.want = check_questions.approved()
        with tempfile.TemporaryDirectory() as out:
            cls.got = check_questions.drawn(CAPTURE.resolve(), cls.want[1], Path(out))

    def faults(self, want):
        return list(self.tool.compare(*want, *self.got))

    def test_the_program_draws_what_the_design_draws(self):
        self.assertEqual(self.faults(self.want), [])

    def test_another_word_a_colour_and_a_button_are_noticed(self):
        states = self.tool.STATES
        for name, old, new in (
            ("Opening", "puzzle…", "puzzle."),
            ("Opening", "33.33%", "50%"),
            ("Newer file", "kept as it is", "left as it is"),
            ("Unreadable file", "null,1", "null,0"),
            ("Close without saving", "['Close'],['Cancel']", "['Cancel'],['Close']"),
        ):
            with self.subTest(question=name, instead=new):
                self.assertIn(old, states[name])
                other = {name: states[name].replace(old, new)}
                self.assertTrue(self.faults(self.tool.approved(other)))

    def test_a_dialog_in_another_place_is_noticed(self):
        """A dialog that is right in itself and stands one pixel away, in the frame, in the layout and in both."""
        import numpy as np

        frames, layouts = self.got
        moved = {key: np.roll(frame, 1, axis=0) for key, frame in frames.items()}
        lower = copy.deepcopy(layouts)
        for layout in lower.values():
            names = [item["name"] for item in layout["items"]]
            for item in layout["items"][names.index("dlg") :]:
                item["box"][1] += 1
        every = set(layouts)
        for what, got in (
            ("frame", (moved, layouts)),
            ("layout", (frames, lower)),
            ("both", (moved, lower)),
        ):
            with self.subTest(moved=what):
                faults = list(self.tool.compare(*self.want, *got))
                self.assertEqual(
                    {state for state in every for f in faults if f.startswith(state)},
                    every,
                )

    def test_a_page_that_ends_otherwise_is_refused(self):
        with tempfile.TemporaryDirectory() as folder:
            page = Path(folder) / "sudoku.html"
            page.write_text("<html>", encoding="utf-8")
            with patch.object(self.tool.design, "PAGE", page):
                self.assertRaises(ValueError, self.tool.approved)


if __name__ == "__main__":
    unittest.main()
