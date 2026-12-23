"""Compare the linked Windows renderer with the approved page and contract."""

import importlib.util
import json
import math
import os
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.windows_test import needs_windows, run_windows

APP = (
    Path(os.environ.get("IMPOSSIBLE_BUILD", ROOT / "build/linux"))
    / "appearance-tests.exe"
)
SPEC = (ROOT / "design/SPEC.md").read_text(encoding="utf8")
LAYOUT = json.loads((ROOT / "design/layout.json").read_text(encoding="utf8"))


def capture(*args):
    return (
        run_windows([APP, *args], timeout=30, capture_output=True, check=True)
        .stdout.decode()
        .splitlines()
    )


def argb(css):
    if len(css) == 3:
        css = "".join(c * 2 for c in css)
    return int((css[6:] or "ff") + css[:6], 16)


class Appearance(unittest.TestCase):
    def test_assets(self):
        binary = (APP.parent / "Sudoku.exe").read_bytes()
        for weight in ["Light", "Regular", "Semibold", "Bold"]:
            data = (ROOT / "assets/fonts" / f"SeleniumUI-{weight}.ttf").read_bytes()
            self.assertTrue(data in binary, weight)
        self.assertTrue((ROOT / "assets/fonts/OFL.txt").is_file())

    @needs_windows
    def test_palette(self):
        for path in (ROOT / "src").rglob("*"):
            if path.suffix in (".c", ".h") and path.name != "colours.c":
                self.assertNotRegex(
                    path.read_text(encoding="utf8"),
                    r"(?i)(?:0x|#)[a-f0-9]{6,8}[ul]*\b",
                    path,
                )
        rows = re.findall(
            r"^\| `(\w+)`[^\n]*?`#(\w+)`\s*\|\s*`#(\w+)`", SPEC, re.MULTILINE
        )
        self.assertEqual(len(rows), 37)
        for i, line in enumerate(capture("--palette")):
            values = [int(v, 16) for v in line.split()]
            expected = [argb(row[i + 1]) for row in rows]
            selected = expected.pop()
            expected += [
                argb(v) for v in ("ffb267", "ff9a3d", "231504", "ffffff40", "0000002e")
            ]
            grid = [
                argb(v)
                for v in ("ffb4b0", "621110", "ffa95c66", "7cdfac5c", "c1abff66")
            ]
            self.assertEqual(
                values,
                [
                    *expected,
                    selected,
                    argb(("0b2733", "ffffff")[i]),
                    *grid,
                    argb(("2d3948", "cfdce8")[i]),
                    argb(("ffffff17", "0b25400d")[i]),
                    argb(("00000022", "0b25401f")[i]),
                ],
            )
        self.assertEqual(i, 1)

    @needs_windows
    def test_embedded_type(self):

        for theme in ("--dark", "--light", "--dark-mica", "--light-mica"):
            base = bytes.fromhex("".join(capture(theme)))
            sample = bytes.fromhex("".join(capture(theme, "--type")))
            self.assertGreaterEqual(min(sample[::4]), min(base[::4]))
            self.assertEqual(max(sample[::4]), 250 if theme == "--light-mica" else 255)
            self.assertTrue(
                all(
                    max(sample[i + 1 : i + 4]) <= sample[i]
                    for i in range(0, len(sample), 4)
                )
            )
            masks = set()
            for top in range(0, 120, 30):
                start = top * 90 * 4
                mask = bytes(
                    sample[i : i + 3] != base[i : i + 3]
                    for i in range(start + 1, start + 30 * 90 * 4, 4)
                )
                self.assertGreater(sum(mask), 100)
                masks.add(mask)
            self.assertEqual(len(masks), 4)

    @needs_windows
    def test_surface(self):
        for mode in [
            "dark",
            "light",
            "dark-mica",
            "light-mica",
            "inactive",
            "refused",
            "contrast",
        ]:
            data = bytes.fromhex("".join(capture("--" + mode)))
            self.assertEqual(len(data), 90 * 132 * 4)
            stops = (
                [(31, 41, 54), (27, 35, 47), (26, 36, 52)]
                if not mode.startswith("light")
                else [(238, 244, 250), (234, 240, 247), (230, 238, 248)]
            )
            dx, dy = math.sin(math.radians(160)), -math.cos(math.radians(160))
            alpha = 204 if mode.endswith("mica") else 255
            for y in range(132):
                for x in range(90):
                    t = ((x + 0.5) * dx + (y + 0.5) * dy) / (90 * dx + 132 * dy)
                    a, b, f = (
                        (0, 1, t / 0.55) if t < 0.55 else (1, 2, (t - 0.55) / 0.45)
                    )
                    rgb = [
                        round((lo + (hi - lo) * f) * alpha / 255)
                        for lo, hi in zip(stops[a], stops[b])
                    ]
                    if mode == "inactive":
                        rgb = [32] * 3
                    if mode == "contrast":
                        rgb = [12, 34, 56]
                    offset = (y * 90 + x) * 4
                    pixel = data[offset : offset + 4]
                    self.assertEqual(pixel[0], alpha)
                    if alpha != 255:
                        backdrop = (45, 135, 220)
                        for channel, behind in enumerate(backdrop):
                            actual = (
                                pixel[channel + 1] + behind * (255 - pixel[0]) / 255
                            )
                            target = (
                                0.8
                                * (stops[a][channel] * (1 - f) + stops[b][channel] * f)
                                + 0.2 * behind
                            )
                            self.assertAlmostEqual(actual, target, delta=1)
                    self.assertTrue(
                        all(
                            abs(actual - target) <= 1
                            for actual, target in zip(pixel[1:], rgb)
                        ),
                        (mode, x, y, pixel, rgb),
                    )

    @needs_windows
    def test_advances(self):
        items = [i for state in LAYOUT.values() for i in state["items"]]
        chars = sorted(set("".join(i.get("text", "") for i in items)))
        sizes = sorted({i["type"][0] for i in items if "type" in i})
        reference = json.loads(
            (ROOT / "tests/advances.json").read_text(encoding="utf8")
        )
        if sys.platform.startswith("linux"):
            self.assertEqual(reference, browser_widths(chars, sizes))
        rows = iter(capture("--advances"))
        for weight in [300, 400, 600, 700]:
            for size in sizes:
                data = [int(n, 16) / 65536 for n in next(rows).split()]
                self.assertAlmostEqual(data[0], size, delta=0.00002)
                widths = dict(zip([*range(32, 127), 183, 8230], data[1:], strict=True))
                for c, w in zip(chars, reference[f"{weight}/{size}"], strict=True):
                    self.assertAlmostEqual(
                        widths[ord(c)], w, delta=0.25, msg=(weight, size, c)
                    )
        self.assertIsNone(next(rows, None))

    @unittest.skipUnless(
        sys.platform == "linux" and importlib.util.find_spec("playwright"),
        "needs a browser",
    )
    def test_the_prototype_marks_notes_with_same_digits_only(self):
        """Notes of the chosen digit are strong while Highlight same digits is on, as in the program."""
        from playwright.sync_api import sync_playwright

        with sync_playwright() as play:
            browser = play.chromium.launch()
            page = browser.new_page()
            page.goto((ROOT / "design/sudoku.html").as_uri())
            page.evaluate("setState('All notes')")
            page.evaluate("sel = ids.find(i => val[i]); paint()")
            strong = "document.querySelectorAll('.notes .m').length"
            self.assertGreater(page.evaluate(strong), 0)
            page.evaluate("Q.show.same = false; paint()")
            self.assertEqual(page.evaluate(strong), 0)
            page.evaluate("lock = val[sel]; paint()")  # the lock is another matter
            self.assertGreater(page.evaluate(strong), 0)
            browser.close()


def browser_widths(chars, sizes):
    from playwright.sync_api import sync_playwright

    with sync_playwright() as play:
        browser = play.chromium.launch(args=["--font-render-hinting=none"])
        page = browser.new_page()
        page.goto((ROOT / "design/sudoku.html").as_uri())
        result = {}
        for weight in (300, 400, 600, 700):
            for size in sizes:
                result[f"{weight}/{size}"] = page.evaluate(
                    """async ([weight,size,chars])=>{
                    const ctx=document.createElement("canvas").getContext("2d");
                    ctx.font=weight+" "+size+"px Selenium";
                    if(!(await document.fonts.load(ctx.font)).length)throw Error(ctx.font);
                    return chars.map(c=>Number(ctx.measureText(c).width.toFixed(4)))
                }""",
                    [weight, size, chars],
                )
        browser.close()
        return result
