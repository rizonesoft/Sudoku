"""Hold the questions about the kept file against the design's own dialog.

The approved page has a dialog() that draws every dialog it knows, but no state for these four. A copy of the page gets
the four states and draws them with that dialog(). The real program draws the same questions, and both go through the
checks of design/check_design.py with the same limits. The page behind the first three has no puzzle, which the design
has no state for either, so of those the dialog alone is compared. The fourth is compared as a whole window.
Use --program as with check_native.py.
"""

import argparse
import os
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools import check_native as native

design = native.design
CLOSE = "[['Close']]"
STATES = {
    "Opening": (
        "'Sudoku','<p>Opening your puzzle…</p>"
        '<p><span class=bar style="display:block"><i style="width:33.33%"></i></span></p>\','
        + CLOSE
    ),
    "Newer file": (
        "'Sudoku','<p>This puzzle was saved by a newer Sudoku. It is kept as it is. "
        "Update Sudoku to open it.</p>'," + CLOSE
    ),
    "Unreadable file": (
        "'Sudoku','<p>Your puzzle could not be read. Another program may be using it.</p>',"
        "[['Try again',null,1],['Close']]"
    ),
    "Close without saving": (
        "'Close without saving?','<p>Your last changes could not be saved.</p>',[['Close'],['Cancel']]"
    ),
}
WHOLE = design.slug("Close without saving")
END = "</script></html>"


def approved(states=STATES):
    """What the design's dialog() makes of the states: ({state-theme: frame}, {state: layout})."""
    page = design.PAGE.read_text(encoding="utf-8")
    if not page.rstrip().endswith(END):
        raise ValueError(f"{design.PAGE} does not end as expected")
    more = "".join(
        f"states[{name!r}]=()=>{{play();dialog({what})}};\n"
        for name, what in states.items()
    )
    with tempfile.TemporaryDirectory() as folder:
        copy = Path(folder) / "sudoku.html"
        copy.write_text(page.rstrip()[: -len(END)] + more + END, encoding="utf-8")
        old, design.PAGE = design.PAGE, copy
        try:
            return design.replay({design.slug(name) for name in states})
        finally:
            design.PAGE = old


def drawn(app, layouts, out):
    """The same states as the program draws them."""
    frames, found = {}, {}
    for state, want in layouts.items():
        themes = [
            native.capture(app, state, theme, want["size"], out)
            for theme in design.THEMES
        ]
        found[state] = native.merge(*themes)
        for theme in design.THEMES:
            key = f"{state}-{theme}"
            frames[key] = np.asarray(Image.open(out / f"{key}.png").convert("RGB"))
    return frames, found


def dialog(layout):
    """The layout without the page behind, whose elements come before the smoke over it."""
    names = [item["name"] for item in layout["items"]]
    return {**layout, "items": layout["items"][names.index("smoke") :]}


def compare(want, layouts, got, found):
    """Every difference between the design's questions and the program's, by its place in the window."""
    for state, layout in layouts.items():
        within, seen = ("" if state == WHOLE else "dlg"), found[state]
        if within:
            layout, seen = dialog(layout), dialog(seen)
        for theme in design.THEMES:
            key = f"{state}-{theme}"
            # Both frames are cut where the design has its dialog, so one that stands elsewhere is not in the cut.
            frame, area = design.part(want[key], layout, False, within)
            other, _ = design.part(got[key], layout, False, within)
            fault = design.compare_frame(
                frame, other, area, (0, 0) if within else design.SYSTEM
            )
            if fault:
                yield f"{key}: {fault}"
        fault = design.compare_layout(layout, seen)
        if fault:
            yield f"{state}: {fault}"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--program", type=Path)
    args = parser.parse_args()
    app = (
        args.program
        or Path(os.getenv("IMPOSSIBLE_BUILD", ROOT / "build/linux"))
        / "Sudoku-capture.exe"
    )
    want, layouts = approved()
    faults = list(design.controls(want, layouts))
    with tempfile.TemporaryDirectory() as out:
        got, found = drawn(app.resolve(), layouts, Path(out))
    faults += compare(want, layouts, got, found)
    print(
        "\n".join(faults)
        or f"{len(layouts)} questions match the design's dialog in both themes, and every planted difference is caught"
    )
    return bool(faults)


if __name__ == "__main__":
    sys.exit(main())
