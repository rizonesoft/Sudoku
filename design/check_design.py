#!/usr/bin/env python3
"""The approved design as fixed frames and a list of every element, and the comparison a native window has to pass.

    python3 design/check_design.py                     replay every state and compare it with design/frames and layout.json
    python3 design/check_design.py --write             write both again after an approved design change
    python3 design/check_design.py --candidate DIR     compare DIR/<state>-<theme>.png and DIR/layout.json of the program
    python3 design/check_design.py --symbols           compare the page's symbols with Impossible SDK at the commit it names
    python3 design/check_design.py --symbols --pinned  the same with the commit the program is built with, in sdk.json

Add --states "standard" "history pane" for some states alone. While a program is being built, --below-title leaves out the
title bar and --within "<element>" compares the inside of one element alone; a finished program passes without them. Needs Python Playwright with Chromium, Pillow and NumPy.
design/SPEC.md, "Acceptance", says what is compared and where LIMITS come from.
"""

import argparse
import io
import json
import re
import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
PAGE = HERE / "sudoku.html"
FRAMES, LAYOUT = HERE / "frames", HERE / "layout.json"
THEMES = ("dark", "light")
SDK_COMMIT = "6353fbcaefd05578a3c0b2689229749e0d6fd68b"
SYSTEM = (138, 32)  # the system buttons, drawn by Windows: width from the right edge, height
# Measured between two correct renderers: Chromium on Linux and Edge on Windows with Windows' own text.
# Fill: percent of pixels away from text, symbols and edges that differ by more than 2 of 255.
# Whole: percent of all pixels that differ by more than 16, 48 and 96, and the mean.
# Drawn: the part of the ink of one text or symbol that is not there. Correct renderers measured at most 0.43, an erased
# one at least 0.73.
LIMITS = {"fill": 0.05, "whole": (6.5, 3.5, 1, 3.5), "drawn": 0.6}
TITLE = 32
# The page at other widths than its own: the height of the window, and where the comparison begins. At 756 the foot is
# at the end of a window that keeps room for a message. At 320 the row with the level is under the rule for narrow
# windows in SPEC.md, and the page lets it run over.
WIDTHS = {320: (510, 72), 756: (1116, 0)}
# A wider page than its own has less edge in its area, and the limits of the whole are that much lower.
OWN = 450
GROWING = ("playing", "all-notes", "colours-and-lock", "clash")
MESSAGE = 116  # what two lines of a message add to the window at 320


def window(width, state):
    """The size of the window that shows a state of GROWING at another width."""
    return width, WIDTHS[width][0] + MESSAGE * (width == 320 and state == "clash")


def slug(state):
    return re.sub(r"[^a-z0-9]+", "-", state.lower())


def replay(only=(), width=None, style=""):
    """({state-theme: RGB array}, {state: layout}) of the approved page, in a window of another width if one is given."""
    from playwright.sync_api import sync_playwright

    frames, layouts = {}, {}
    with sync_playwright() as play:
        browser = play.chromium.launch(
            args=["--disable-lcd-text", "--font-render-hinting=none"]
        )
        page = browser.new_page(
            viewport={"width": 1000, "height": 1200 if width else 1000},
            device_scale_factor=1,
            reduced_motion="reduce",
        )
        faults = []
        page.on("pageerror", lambda error: faults.append(str(error)))
        page.goto(PAGE.as_uri())
        if width:
            page.add_style_tag(
                content=f"{style}.win{{width:{width}px!important;height:var(--high)!important}}"
                ".body{flex:1}.foot{margin-top:auto}"
            )
        for state in page.evaluate("Object.keys(states)"):
            if only and slug(state) not in only:
                continue
            seen = []
            if width:
                page.evaluate(
                    "h => win.style.setProperty('--high', h + 'px')",
                    window(width, slug(state))[1],
                )
            for theme in THEMES:
                wide, high = page.evaluate(
                    "([s, t]) => capture(s, t)", [state, theme.title()]
                )
                size = round(wide), round(high)
                shot = page.screenshot(
                    clip={"x": 0, "y": 0, "width": size[0], "height": size[1]}
                )
                frames[f"{slug(state)}-{theme}"] = np.asarray(
                    Image.open(io.BytesIO(shot)).convert("RGB")
                )
                seen.append(page.evaluate("layout()"))
            dark, light = seen
            if [i["box"] for i in dark] != [i["box"] for i in light]:
                raise SystemExit(
                    f"check_design: {state}: the two themes have different layouts"
                )
            items = [
                {**d, "ink": [d["ink"], l["ink"]], "fill": [d["fill"], l["fill"]]}
                for d, l in zip(dark, light)
            ]
            layouts[slug(state)] = {"size": list(size), "items": items}
            if faults:
                raise SystemExit(f"check_design: {state}: {faults[0]}")
        browser.close()
    return frames, layouts


def away_from_ink(layout, shape, system=SYSTEM):
    """True where nothing but a fill is drawn: no text, symbol, edge or system button within two pixels."""
    free = np.ones(shape[:2], bool)
    for item in layout["items"]:
        x, y, w, h = item["box"]
        left, top, right, bottom = (
            int(x) - 2,
            int(y) - 2,
            int(x + w) + 3,
            int(y + h) + 3,
        )
        if item.get("text") or item["name"] == "symbol":
            free[max(0, top) : bottom, max(0, left) : right] = False
        else:
            for rows, cols in (
                (slice(max(0, top), top + 6), slice(max(0, left), right)),
                (slice(max(0, bottom - 6), bottom), slice(max(0, left), right)),
                (slice(max(0, top), bottom), slice(max(0, left), left + 6)),
                (slice(max(0, top), bottom), slice(max(0, right - 6), right)),
            ):
                free[rows, cols] = False
            if item["name"].startswith("Row ") and "gradient" in str(item.get("fill")):
                # the mark of 6 with which the program tells the colours apart by shape
                free[max(0, top) : max(0, top + 12), max(0, right - 12) : right] = False
            if (w, h, item.get("radius")) == (
                40,
                20,
                10,
            ):  # a switch: the layout has no element for its round knob
                rows, cols = np.ogrid[: shape[0], : shape[1]]
                for middle in (x + 10, x + 30):
                    away = np.hypot(cols + 0.5 - middle, rows + 0.5 - (y + h / 2))
                    free[(away > 3.5) & (away < 8.5)] = False
    free[: system[1], shape[1] - system[0] :] = False
    return free


def soften(frame):
    """Each pixel the mean of its 3 x 3, so that a letter placed a part of a pixel away still counts as there."""
    padded = np.pad(frame.astype(float), ((1, 1), (1, 1), (0, 0)), "edge")
    return (
        sum(
            padded[y : y + frame.shape[0], x : x + frame.shape[1]]
            for y in range(3)
            for x in range(3)
        )
        / 9
    )


def inks(frame, layout):
    """Of each text and symbol that nothing covers: its name, its place, the colour behind it and how far each pixel is from it."""
    for item in layout["items"]:
        if item.get("covered") or not (item.get("text") or item["name"] == "symbol"):
            continue
        x, y, w, h = item["box"]
        left, top, right, bottom = (
            max(0, int(x)),
            max(0, int(y)),
            int(x + w + 0.99),
            int(y + h + 0.99),
        )
        if (
            any(item.get("fill") or ()) and min(w, h) >= 24
        ):  # on its own fill: the middle, without its edges
            inset = max(4, int(item.get("radius", 0) * 0.3) + 1)
            left, top, right, bottom = (
                left + inset,
                top + inset,
                right - inset,
                bottom - inset,
            )
            around = frame[top:bottom, left:right].reshape(-1, 3)
        else:
            rows, cols = (
                slice(max(0, top - 2), bottom + 2),
                slice(max(0, left - 2), right + 2),
            )
            edge = np.ones(frame[rows, cols].shape[:2], bool)
            edge[2:-2, 2:-2] = False
            around = frame[rows, cols][edge]
            if len(item.get("text", "")) == 1 and w >= item["type"][0]:
                around = frame[top:bottom, left:right].reshape(-1, 3)
        if (
            len(item.get("text", "")) == 1
        ):  # one sign in the middle of its box: lines may run along the edge
            wide, high = item["type"][0] * 0.65, item["type"][0] * 0.8
            left, right = (
                max(left, int(x + (w - wide) / 2)),
                min(right, int(x + (w + wide) / 2 + 0.99)),
            )
            top, bottom = (
                max(top, int(y + (h - high) / 2)),
                min(bottom, int(y + (h + high) / 2 + 0.99)),
            )
        place = slice(top, bottom), slice(left, right)
        if not frame[place].size or not around.size:
            continue
        ground = np.median(around, axis=0)
        yield item["name"], place, ground, np.abs(frame[place] - ground).max(axis=2)


def differs(one, other, layout):
    """[name, share of the ink of `one` that `other` does not have] for each text and symbol that can be seen."""
    for name, place, _, ink in inks(one, layout):
        strong = np.sort(ink, axis=None)[-max(1, ink.size // 100) :].mean()
        if strong >= 12:
            at = ink > strong / 2
            yield (
                name,
                float(
                    np.abs(one[place] - other[place]).max(axis=2)[at].mean()
                    / ink[at].mean()
                ),
            )


def undrawn(want, got, layout):
    """(name, share) of the text or symbol whose ink differs most between the frames."""
    want, got = soften(want), soften(got)
    return max(
        [*differs(want, got, layout), *differs(got, want, layout)],
        key=lambda one: one[1],
        default=("", 0.0),
    )


def has_box(item):
    box = item.get("box")
    return (
        isinstance(box, list)
        and len(box) == 4
        and all(isinstance(v, (int, float)) and np.isfinite(v) for v in box)
    )


def part(frame, layout, title, within, reference=None):
    """The frame and layout from `title` on, or of the inside of one element alone."""
    items = layout["items"]
    left, top, right, bottom = 0, title, layout["size"][0], layout["size"][1]
    if within:
        found = [
            item for item in (reference or layout)["items"] if item["name"] == within
        ]
        if len(found) != 1:
            raise SystemExit(
                f"check_design: {len(found)} elements are named {within!r}"
            )
        x, y, w, h = found[0]["box"]
        left, top, right, bottom = round(x), round(y), round(x + w), round(y + h)
    inside = [
        {**item, "box": [item["box"][0] - left, item["box"][1] - top, *item["box"][2:]]}
        if has_box(item)
        else item
        for item in items
        if not has_box(item)
        or item["box"][0] >= left - 0.5
        and item["box"][1] >= top - 0.5
        and item["box"][0] + item["box"][2] <= right + 0.5
        and item["box"][1] + item["box"][3] <= bottom + 0.5
    ]
    return frame[top:bottom, left:right], {
        "size": [right - left, bottom - top],
        "items": inside,
    }


def compare_frame(want, got, layout, system=SYSTEM):
    if want.shape != got.shape:
        return f"is {got.shape[1]}x{got.shape[0]}, not {want.shape[1]}x{want.shape[0]}"
    off = np.abs(want.astype(int) - got.astype(int)).max(axis=2)
    off[: system[1], off.shape[1] - system[0] :] = 0
    free = away_from_ink(layout, want.shape, system)
    seen = [
        (
            "% of fill",
            float((off[free] > 2).mean() * 100) if free.any() else 0.0,
            LIMITS["fill"],
        )
    ]
    seen += zip(
        ("% over 16", "% over 48", "% over 96", "mean"),
        (
            *(float((off > level).mean() * 100) for level in (16, 48, 96)),
            float(off.mean()),
        ),
        [limit * min(1, OWN / want.shape[1]) for limit in LIMITS["whole"]],
    )
    name, share = undrawn(want, got, layout)
    seen.append((f"missing or other ink in {name!r}:", share, LIMITS["drawn"]))
    return (
        ", ".join(
            f"{what} {value:.3f} over {limit}"
            for what, value, limit in seen
            if value > limit
        )
        or None
    )


def compare_layout(want, got):
    """The first element that is missing, extra, moved by over half a pixel, or set in another type, radius or colour."""
    if got is None:
        return "has no layout"
    if want["size"] != got["size"]:
        return f"window is {got['size']}, not {want['size']}"
    for item in got["items"]:
        if not has_box(item):
            return f"{item.get('name')!r} has no box of four numbers"
    left = list(got["items"])
    for item in want["items"]:
        same = [
            other
            for other in left
            if other["name"] == item["name"] and other.get("text") == item.get("text")
        ]
        if not same:
            return f"{item['name']!r} is missing"
        near = min(
            same,
            key=lambda other: max(
                abs(a - b) for a, b in zip(item["box"], other["box"])
            ),
        )
        if max(abs(a - b) for a, b in zip(item["box"], near["box"])) > 0.5:
            return f"{item['name']!r} is at {near['box']}, not {item['box']}"
        for what in ("type", "radius", "ink", "fill"):
            if near.get(what) != item.get(what):
                return f"{item['name']!r} has {what} {near.get(what)}, not {item.get(what)}"
        left.remove(near)
    return (
        f"{left[0]['name']!r} {left[0].get('text') or ''} is not in the design"
        if left
        else None
    )


def controls(frames, layouts):
    """A comparison that accepts these proves nothing."""
    for key, frame in frames.items():
        layout = layouts[key.rsplit("-", 1)[0]]
        for what, changed in (
            ("moved by a pixel", np.roll(frame, 1, axis=1)),
            ("three steps lighter", np.minimum(frame, 252) + 3),
        ):
            if not compare_frame(frame, changed.astype(np.uint8), layout):
                yield f"{key}: the comparison accepts it {what}"
        erased = frame.copy()
        for _, place, ground, _ in inks(frame, layout):
            erased[place] = ground
        for name, share in differs(soften(frame), soften(erased), layout):
            if share <= LIMITS["drawn"]:
                yield f"{key}: the comparison accepts it with {name!r} erased ({share:.2f})"
    for state, layout in layouts.items():
        moved = json.loads(json.dumps(layout))
        moved["items"][-1]["box"][0] += 1
        if (
            not compare_layout(layout, moved)
            or not compare_layout(layout, {**layout, "items": layout["items"][1:]})
            or not compare_layout(
                layout,
                {
                    **layout,
                    "items": layout["items"]
                    + [{"name": "planted", "box": [0, 0, 1, 1]}],
                },
            )
        ):
            yield f"{state}: the comparison accepts a moved, missing or extra element"


def symbols(sdk, commit=""):
    """What the page draws otherwise than Impossible SDK at a commit, or in the folder `sdk` as it is."""
    text = PAGE.read_text(encoding="utf-8")
    page = json.loads(re.search(r"SYMBOLS=(\{.*?\})\n", text)[1])
    for name, drawn in page.items():
        style, stem = (
            ("filled", "Flag.20")
            if name == "FlagFilled"
            else ("regular", name if name.startswith("Chrome") else name + ".20")
        )
        path = f"icons/{style}/{stem}.svg"
        if commit:
            shown = subprocess.run(
                ["git", "-C", str(sdk), "show", f"{commit}:{path}"],
                capture_output=True,
                check=False,
                text=True,
                timeout=20,
            ).stdout
        else:
            shown = (
                (sdk / path).read_text(encoding="utf-8")
                if (sdk / path).is_file()
                else ""
            )
        if shown.strip() != drawn:
            yield f"{name}: differs from Impossible SDK at {commit[:7] or sdk}"


def main():
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    parser.add_argument("--write", action="store_true")
    parser.add_argument("--candidate", type=Path)
    parser.add_argument("--states", nargs="+", default=[])
    parser.add_argument("--symbols", action="store_true")
    parser.add_argument("--pinned", action="store_true")
    parser.add_argument("--below-title", action="store_true")
    parser.add_argument(
        "--width", type=int, choices=WIDTHS, help="with --candidate: this width"
    )
    parser.add_argument("--within", default="")
    parser.add_argument("--sdk", type=Path, default=HERE.parents[1] / "SDK")
    args = parser.parse_args()
    if args.symbols:
        pin = json.loads((HERE.parent / "sdk.json").read_text(encoding="utf-8"))[
            "commit"
        ]
        faults = list(symbols(args.sdk, pin if args.pinned else SDK_COMMIT))
        print("\n".join(faults) or "every symbol is the SDK's")
        return bool(faults)
    only = {slug(state) for state in args.states}
    if args.write:
        frames, layouts = replay()
        FRAMES.mkdir(exist_ok=True)
        for old in FRAMES.glob("*.png"):
            old.unlink()
        for key, frame in frames.items():
            Image.fromarray(frame).save(FRAMES / f"{key}.png", optimize=True)
        LAYOUT.write_text(
            "{\n"
            + ",\n".join(
                f'{json.dumps(state)}: {{"size": {json.dumps(one["size"])}, "items": [\n'
                + ",\n".join(
                    "  " + json.dumps(item, ensure_ascii=False) for item in one["items"]
                )
                + "\n]}"
                for state, one in layouts.items()
            )
            + "\n}\n",
            encoding="utf-8",
        )
    if args.width:
        if not args.candidate:
            parser.error("--width compares a --candidate")
        references, want = replay(only or GROWING, args.width)
    else:
        references, want = None, json.loads(LAYOUT.read_text(encoding="utf-8"))
    unknown = only - set(want)
    if unknown:
        raise SystemExit(
            f"check_design: no state {', '.join(sorted(unknown))}; there are {', '.join(want)}"
        )
    keys = [
        f"{state}-{theme}"
        for state in want
        if not only or state in only
        for theme in THEMES
    ]
    references = references or {
        key: np.asarray(Image.open(FRAMES / f"{key}.png").convert("RGB"))
        for key in keys
    }
    faults = list(controls(references, want))
    if args.candidate:
        got = {
            key: np.asarray(Image.open(file).convert("RGB"))
            for key in keys
            if (file := args.candidate / f"{key}.png").is_file()
        }
        native = args.candidate / "layout.json"
        layouts = (
            json.loads(native.read_text(encoding="utf-8")) if native.is_file() else {}
        )
    else:
        got, layouts = replay(only)
    top = WIDTHS[args.width][1] if args.width else 0
    top = max(top, TITLE if args.below_title else 0)
    some = top or args.within
    system = (0, 0) if some else SYSTEM
    for key in keys:
        state = key.rsplit("-", 1)[0]
        if key not in got:
            faults.append(f"{key}: was not drawn")
            continue
        frame, drawn, layout = references[key], got[key], want[state]
        if drawn.shape != frame.shape:
            faults.append(f"{key}: frame is {drawn.shape}, expected {frame.shape}")
            continue
        if some:
            drawn, _ = part(drawn, layout, top, args.within)
            frame, layout = part(frame, layout, top, args.within)
        fault = compare_frame(frame, drawn, layout, system)
        if fault:
            faults.append(f"{key}: {fault}")
    for state in want:
        if not only or state in only:
            first, second = want[state], layouts.get(state)
            if some and second:
                if first["size"] != second["size"]:
                    faults.append(f"{state}: wrong window size {second['size']}")
                    continue
                if args.within:

                    def anchor(one):
                        return {
                            "size": one["size"],
                            "items": [
                                i for i in one["items"] if i["name"] == args.within
                            ],
                        }

                    fault = compare_layout(anchor(first), anchor(second))
                    if fault:
                        faults.append(f"{state}: {fault}")
                        continue
                blank = references[f"{state}-{THEMES[0]}"]
                first, second = (
                    part(blank, one, top, args.within, first)[1]
                    for one in (first, second)
                )
            fault = compare_layout(first, second)
            if fault:
                faults.append(f"{state}: {fault}")
    print(
        "\n".join(faults)
        or f"{len(keys)} frames and {len(keys) // 2} layouts match, and every planted difference is caught"
    )
    return bool(faults)


if __name__ == "__main__":
    sys.exit(main())
