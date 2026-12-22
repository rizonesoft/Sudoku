"""Hold the README and the guides against the program, the roadmap and each other. Nothing here needs a network."""

import hashlib
import itertools
import json
import os
import re
import sys
import tempfile
import threading
import unittest
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
from types import SimpleNamespace

from PIL import Image, PngImagePlugin

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools import pictures, readme
from tools.windows_test import run_windows

BUILD = Path(os.environ.get("IMPOSSIBLE_BUILD", ROOT / "build/linux"))
# Which sections deliver what a guide says under a heading. A new heading needs its line here.
CLAIMS = {
    "How do you enter a digit?": {14, 15},
    "What are the tools for?": {6, 14, 16},
    "How does a hint work?": {7, 16},
    "What does Check tell you?": {13, 16},
    "What is in the two menus?": {17},
    "Which keys are there?": {15, 16, 17},
    "What do mouse, touch and pen do?": {15, 17},
    "Where is my puzzle?": {8},
    "What is `puzzle.sdk.damaged`?": {8},
    "Why does Sudoku not open?": {8},
    "How do I remove Sudoku?": {8},
    "Keyboard": {15},
    "Signs beside colours": {13},
    "Light and dark": {11},
    "Larger words in menus and questions": {17},
}
# Words that promise what a section brings, wherever they stand, with the sections that they can be about
# and a sentence that says no more than one of them. Each section that a person meets has to be here.
PROMISES = {
    r"\b[Hh]ints?\b": ({16}, "Ask for a hint."),
    r"\bCheck\b": ({16}, "Check finds what is wrong."),
    r"\b[Mm]enus?\b|\bcalendar\b": ({17}, "Fill in all notes is in a menu."),
    r"\b[Ll]ock(ed|s)?\b": ({15}, "A digit can be locked."),
    r"\bnew puzzles?\b": ({8, 18}, "Start a new puzzle when you like."),
    r"\blevels?\b|\bpuzzle of the day\b": ({17, 18}, "Play the puzzle of the day at any level."),
    r"\bnewspaper|\bown puzzles?\b|\bpuzzles? of (your|one's) own\b|\b(enter|type|paste)\b[^.]* puzzle":
        ({19}, "You can enter a puzzle from a newspaper."),
    r"\b[Ss]tatistics\b|\bbest times?\b": ({8, 20}, "Statistics count your games."),
    r"\bhelp in the window\b|\bHow to play\b": ({20}, "How to play opens in the window."),
    r"\b[Ss]ettings?\b": ({8, 21}, "Settings can hide the timer."),
    r"\bsize and place\b|\bplace and size\b|\bcannot be (saved|read)\b": ({22}, "The window keeps its place and size."),
    r"\b[Ss]creen readers?\b|\bNarrator\b": ({23}, "Narrator reads each square."),
    r"\b([Ss]mall|[Ll]arge|[Nn]arrow|[Ww]ide)(er|est)? windows?\b|\bpage scrolls\b|\b[Rr]esize":
        ({24}, "The page scrolls in a small window."),
    r"\bcontrast\b|\b[Ll]arger (text|words)\b": ({17, 25}, "It follows a contrast theme."),
    r"\b[Dd]ownload(s|ed)?\b|\breleases?\b": ({26}, "Take a download of it."),
}  # fmt: skip
# A sentence that says that something is missing promises nothing.
MISSING = r"\b([Nn]ot|[Nn]othing|[Nn]o)\b.*\byet\b|\bcomes? next\b"
# Headings that are no claim of their own; what stands under them is still held to what is verified.
PLAIN = {
    "",  # above the first heading
    "What works?",
    "What does not work yet?",
    "What works today?",
    "How do you play?",
    "Where is my puzzle kept?",
    "Can everyone use it?",
    "How do you build it?",
    "License",
}
OPEN = {23: "Screen readers", 24: "Small windows", 25: "Contrast themes"}
KEYS = {
    "Backspace": 8, "Tab": 9, "Enter": 13, "Alt": 18, "Escape": 27, "Space": 32, "Page Up": 33,
    "Page Down": 34, "End": 35, "Home": 36, "Left": 37, "Up": 38, "Right": 39, "Down": 40,
    "Delete": 46, "Num 0": 96,
}  # fmt: skip
# Sections that a person meets only through another one, or that every part of the page has.
ENGINE = {3, 4, 5, 6, 7, 13, 14}
MODS = {"Shift": "16", "Ctrl": "17", "Alt": "18"}
# What the program reports, in the words of the guide, by table.
WORDS = {
    "page": {
        "left": "One square to the left", "right": "One square to the right", "up": "One square up",
        "down": "One square down", "erase": "Erases", "notes": "Turns notes on or off",
        "hint": "Asks for a hint", "colour": "Colours the square", "pause": "Pauses",
        "undo": "Takes a step back", "redo": "Does it again", "next control": "To the next button",
        "control before": "To the button before", "alt": "To the two menus",
        **{f"enter {n}": "Enters the digit" for n in range(1, 10)},
        **{f"lock {n}": "Locks the digit" for n in range(1, 10)},
    },
    "button": {"press": "Presses the button"},
    "held": {"let go": "Lets the button go, and nothing happens"},
    "locked": {"unlock": "Unlocks it"},
    "paused": {"resume": "Goes on", "only control": "To Resume", "alt": "To the two menus"},
    "alt": {"other menu": "To the other menu", "levels": "Opens the menu", "leave": "Back to the puzzle"},
    "menu": {
        "next": "To the next entry", "before": "To the entry before", "first": "To the first entry",
        "last": "To the last entry", "pick": "Chooses the entry", "other menu": "Opens the other menu",
        "close": "Closes the menu",
    },
    "more menu": {
        "next": "To the next entry", "before": "To the entry before", "first": "To the first entry",
        "last": "To the last entry", "start": "Chooses the entry", "other menu": "Opens the other menu",
        "close": "Closes the menu",
    },
    "calendar": {
        "day before": "The day before", "next day": "The next day", "week before": "The week before",
        "next week": "The next week", "month before": "The month before",
        "next month": "The next month", "monday": "Monday of that week",
        "sunday": "Sunday of that week", "pick day": "Chooses the day", "back": "Back to the menu",
    },
    "question": {
        "other button": "To the other button",
        "press": "Presses the button, which is Cancel at first", "cancel": "Cancels",
        "words up": "Scrolls up, where the words need more room", "words down": "Scrolls down",
        "start of words": "To the start of the words", "end of words": "To the end of the words",
    },
}  # fmt: skip
GESTURES = {
    "square": ("A square", "Chooses it", "choose"),
    "square locked": ("A square while a digit is locked", "Places that digit", "place"),
    "digit": ("A digit", "Enters it", "enter 3"),
    "digit twice": ("A digit twice", "Locks it", "lock 3"),
    "digit held": ("A digit held for half a second", "Locks it", "lock 3"),
    "digit away": (
        "A digit pressed and left before letting go",
        "Does nothing",
        "nothing",
    ),
    "entry": ("An entry of a menu", "Chooses it", "pick"),
    "date": ("The date of the puzzle of the day", "Opens the calendar", "calendar"),
    "beside menu": ("Beside a menu", "Closes it", "close"),
    "day in calendar": ("A day in the calendar", "Chooses it", "pick day"),
    "entry in more": ("An entry of a menu", "Chooses it", "colour"),
    "beside more": ("Beside a menu", "Closes it", "close"),
    "start in question": ("A button of a question", "Presses it", "start"),
    "cancel in question": ("A button of a question", "Presses it", "cancel"),
    "beside question": ("Beside a question", "Does nothing", "nothing"),
}
# What only one device does, told in the sentences under the table.
ALONE = {
    "wheel in calendar": ("mouse", "month before", "turns the months of the calendar"),
    "wheel in question": ("mouse", "words down", "scrolls the words of a question"),
    "drag in question": ("touch", "words down", "A finger can drag those words"),
}


def guide(name):
    return (ROOT / name).read_text(encoding="utf-8")


def rows(text):
    """The rows of the first table in a text."""
    found = re.search(r"(?:^\|.*\|\n)+", text, re.MULTILINE).group().splitlines()[2:]
    return [[cell.strip() for cell in row.strip("|").split("|")] for row in found]


def codes(name):
    """The keys of one cell, such as "Ctrl+Y" or "1 to 9", as the program names them."""
    if " to " in name:
        first, last = name.split(" to ")
        return [
            c
            for n in range(int(first[-1]), int(last[-1]) + 1)
            for c in codes(first[:-1] + str(n))
        ]
    *mods, key = name.split("+")
    before = "".join(MODS[m] + " " for m in mods)
    if key.isdigit():  # the row above the letters, and the keypad
        return [f"{before}{48 + int(key)}"] + (
            [f"{before}{96 + int(key)}"] if key != "0" else []
        )
    return [f"{before}{KEYS[key] if key in KEYS else ord(key)}"]


def told(text):
    """{place: {key: words}} of the guide's tables."""
    tables = {}
    for part in text.split("<!-- keys: ")[1:]:
        place, rest = part.split(" -->", 1)
        tables[place] = {
            code: words
            for names, words in rows(rest.split("\n#")[0])
            for name in names.split(", ")
            for code in codes(name)
        }
    return tables


def done(listing):
    """({place: {key: effect}}, {gesture: {device: effect}}) of the program."""
    keys, gestures = {}, {}
    for line in listing.splitlines():
        place, key, effect = line.split("\t")
        device, _, what = key.partition(" ")
        if device in ("mouse", "touch", "pen"):
            gestures.setdefault(what, {})[device] = effect
        else:
            keys.setdefault(place, {})[key] = effect
    return keys, gestures


def key_faults(text, listing):
    """Each key that the guide leaves out, invents or tells wrongly."""
    real, _ = done(listing)
    tables, faults = told(text), []
    if "menu" in tables:  # one table for both
        tables["more menu"] = tables["menu"]
    if set(tables) != set(WORDS) or set(real) != set(WORDS):
        return ["the guide and the program have other places"]
    for place, table in tables.items():
        effects = dict(real[place])
        for key, effect in real[place].items():
            same = {
                real[place].get(key.replace("16 ", ""))
            }  # Shift makes no difference
            if place in ("menu", "more menu", "calendar", "question"):  # nor Ctrl
                same.add(real[place].get(key.split()[-1]))
            if place in ("button", "held", "locked", "alt") and effect == real[
                "page"
            ].get(key):
                del effects[key]  # as on the page
            elif " " in key and key not in table and effect in same:
                del effects[key]
        if place == "locked":  # the sentence under the table
            for key in ("16 51", "16 99"):
                if (
                    effects.pop(key, None) != "unlock"
                    or "Shift with the same digit unlocks it too." not in text
                ):
                    faults.append("locked: Shift with the same digit")
        if place == "question":  # they press Cancel, as Escape does
            effects = {
                k: "press" if k in ("13", "32") and e == "cancel" else e
                for k, e in effects.items()
            }
        want = {
            key: WORDS[place].get(effect, effect) for key, effect in effects.items()
        }
        faults += [f"{place}: {k} is not told" for k in want.keys() - table.keys()]
        faults += [f"{place}: {k} does nothing" for k in table.keys() - want.keys()]
        faults += [
            f"{place}: {k} is {want[k]!r}"
            for k in want.keys() & table.keys()
            if want[k] != table[k]
        ]
    return faults


def gesture_faults(text, listing):
    _, real = done(listing)
    table = dict(rows(text.split("<!-- gestures -->")[1]))
    faults = []
    for name, (device, effect, words) in ALONE.items():
        does = {d: e for d, e in real.pop(name, {}).items() if e != "nothing"}
        if does != {device: effect} or words not in text:
            faults.append(name)
    if set(real) != set(GESTURES) or set(table) != {
        where for where, _, _ in GESTURES.values()
    }:
        faults.append("the guide and the program have other gestures")
    for name, (where, words, effect) in GESTURES.items():
        if set(real.get(name, {}).values()) != {effect} or len(real.get(name, {})) != 3:
            faults.append(f"{name} does something else")
        if table.get(where) != words:
            faults.append(f"{where} is told wrongly")
    return faults


def promises(text):
    """What a text promises, each as the sections that can bring it."""
    # A link has the name of another page.
    text = re.sub(r"\[[^\]]*\]\([^)]*\)|<[^>]*>|^#+ .*$", "", text, flags=re.MULTILINE)
    said = [s for s in re.split(r"(?<=[.?!:])\s|\n", text) if not re.search(MISSING, s)]
    return [
        (words, sections)
        for words, (sections, _) in PROMISES.items()
        if any(re.search(words, s) for s in said)
    ]


def claim_faults(text, verified):
    """Parts of a guide without a section, with a wrong one or with an open one, and what they promise beyond it."""
    faults = []
    # The tables of keys belong to the heading above them, and that of the README is written from the roadmap.
    text = re.sub(r"^### .*\n(?=<!-- keys: )", "", text, flags=re.MULTILINE)
    text = re.sub(r"<!-- features -->.*<!-- /features -->", "", text, flags=re.DOTALL)
    parts = ["", *re.split(r"^#{2,3} (.*)\n", text, flags=re.MULTILINE)]
    for heading, body in zip(parts[::2], parts[1::2], strict=True):
        named = re.match(r"<!-- D01 T01 (§\d+(?:, §\d+)*) -->\n", body)
        sections = {int(n) for n in re.findall(r"\d+", named[1])} if named else set()
        if heading in CLAIMS:
            if sections != CLAIMS[heading]:
                faults.append(f"{heading} names other sections")
            elif not sections <= verified:
                faults.append(f"{heading} is not verified")
            elif any(not s & sections for _, s in promises(body)):
                faults.append(f"{heading} promises more than its sections")
        elif named:
            faults.append(f"{heading} is not in the list of claims")
        elif heading not in PLAIN:
            faults.append(f"{heading} names no section")
        elif heading != "What does not work yet?":
            faults += [
                f"{heading} promises {words}"
                for words, s in promises(body)
                if not s & verified
            ]
    return faults


def slug(heading):
    return re.sub(r"[^\w\- ]", "", heading.lower()).replace(" ", "-")


def link_faults(root, name):
    """Files and headings that are not there, and pictures without words."""
    text = (root / name).read_text(encoding="utf-8")
    text = re.sub(r"```.*?```", "", text, flags=re.DOTALL)
    faults, here = [], (root / name).parent
    links = re.findall(r"!?\[[^\]]*\]\(([^)\s]+)\)", text)
    links += re.findall(r'(?:src|srcset|href)="([^"]+)"', text)
    for link in links:
        if link.startswith("https://"):
            continue
        path, _, part = link.partition("#")
        target = here / path if path else root / name
        if not target.exists():
            faults.append(f"{name}: {link} is not there")
        elif part:
            headings = re.findall(
                r"^#+ (.*)$", target.read_text(encoding="utf-8"), re.MULTILINE
            )
            if part not in map(slug, headings):
                faults.append(f"{name}: {link} has no such heading")
    alts = re.findall(r"!\[([^\]]*)\]", text)
    for tag in re.findall(r"<img [^>]*>", text):
        alts += re.findall(r'alt="([^"]*)"', tag) or [""]
    if any(not alt.strip() for alt in alts):
        faults.append(f"{name}: a picture without words")
    levels = [len(h) for h in re.findall(r"^(#+) ", text, re.MULTILINE)]
    if (
        levels[:1] != [1]
        or levels.count(1) != 1
        or any(b > a + 1 for a, b in itertools.pairwise(levels))
    ):
        faults.append(f"{name}: headings out of order")
    return faults


class Readme(unittest.TestCase):
    def test_table(self):
        text, verified = guide("README.md"), readme.verified()
        self.assertEqual(
            text, readme.written(text, verified), "run python3 tools/readme.py"
        )
        self.assertNotEqual(text, readme.written(text, verified - {15}))
        # The window's section decides, whatever the engine can do already.
        for what, sections in readme.FEATURES:
            for n in sections:
                self.assertIn(f"| {what} | Not yet", readme.table(set(sections) - {n}))

    def test_claims(self):
        verified = readme.verified()
        for page in ("README.md", *readme.PAGES[1:4]):
            self.assertEqual(claim_faults(guide(page), verified), [], page)
        text = guide("docs/playing.md")
        for wrong in (
            text.replace("§16", "§15", 1),
            text.replace("<!-- D01 T01 §6, §14, §16 -->\n", ""),
            text.replace(
                "tools for?\n<!-- D01 T01 §6, §14, §16", "tools for?\n<!-- D01 T01 §14"
            ),
            text.replace(
                "## How does a hint work?",
                "Fill in all notes is in a menu.\n\n## How does a hint work?",
            ),
            text + "\n## Can I print it?\n\nYes.\n",
            text + "\n## Can I print it?\n<!-- D01 T01 §1 -->\n\nYes.\n",
        ):
            self.assertEqual(len(claim_faults(wrong, verified)), 1)
        # The tools, the hint, Check and the keys.
        self.assertEqual(len(claim_faults(text, verified - {16})), 4)

    def test_promises(self):
        """What no verified section brings can be promised nowhere, whatever the heading over it."""
        met = set().union(*(sections for _, sections in readme.FEATURES)) - ENGINE
        self.assertEqual(met - set().union(*(s for s, _ in PROMISES.values())), set())
        verified = readme.verified()
        for page in ("README.md", *readme.PAGES[1:4]):
            text = guide(page)
            for sections, sentence in PROMISES.values():
                self.assertTrue(promises(sentence), sentence)
                heads = list(
                    re.finditer(r"^#{1,3} .*\n(<!-- D01.*\n)?", text, re.MULTILINE)
                )
                for head in heads:
                    under = {int(n) for n in re.findall(r"§(\d+)", head[1] or "")}
                    if sections & (under or verified) or "not work yet" in head[0]:
                        continue
                    at = head.end()
                    if text[at:].startswith(("<!-- keys", "<!-- gestures")):
                        at = text.index("\n", at) + 1
                    wrong = f"{text[:at]}\n{sentence}\n{text[at:]}"
                    with self.subTest(page=page, under=head[0], sentence=sentence):
                        self.assertTrue(claim_faults(wrong, verified))
                    missing = (
                        f"{text[:at]}\n{sentence[:-1]} does not work yet.\n{text[at:]}"
                    )
                    self.assertEqual(claim_faults(missing, verified), [])

    def test_open_sections(self):
        listed = dict(
            rows(guide("docs/accessibility.md").split("## What does not work yet?")[1])
        )
        found = {int(section[1:]): what for what, section in listed.items()}
        self.assertEqual(set(found), set(OPEN) - readme.verified())
        for n, what in found.items():
            self.assertTrue(what.startswith(OPEN[n]))

    def test_keys(self):
        listing = run_windows(
            [BUILD / "window-tests.exe", "--keys"],
            check=True,
            capture_output=True,
            text=True,
            timeout=300,
        ).stdout
        text = guide("docs/playing.md")
        self.assertEqual(key_faults(text, listing), [])
        self.assertEqual(gesture_faults(text, listing), [])
        for old, new in (
            ("| H | Asks for a hint |\n", ""),
            ("| H |", "| H, J |"),
            ("| Left | One square to the left |", "| Left | One square to the right |"),
            ("| Page Up | The month before |\n", ""),
            ("| Escape, Alt | Closes the menu |", "| Escape | Closes the menu |"),
            ("Shift with the same digit unlocks it too.", ""),
        ):
            self.assertIn(old, text)
            self.assertTrue(key_faults(text.replace(old, new), listing), old)
        self.assertTrue(key_faults(text, listing + "page\t74\thint\n"))
        for old, new in (
            ("question\t13\tcancel", "question\t13\tstart"),  # Enter begins on Cancel
            ("question\t32\tcancel", "question\t32\tstart"),
            ("more menu\t40\tnext", "more menu\t40\tlast"),
        ):
            self.assertIn(old, listing)
            self.assertTrue(key_faults(text, listing.replace(old, new)), new)
        for old, new in (
            ("beside question\tnothing", "beside question\tcancel"),
            ("mouse start in question\tstart", "mouse start in question\tnothing"),
            ("pen entry in more\tcolour", "pen entry in more\tnothing"),
            ("pen drag in question\tnothing", "pen drag in question\twords down"),
        ):
            self.assertIn(old, listing)
            self.assertTrue(gesture_faults(text, listing.replace(old, new)), new)
        self.assertTrue(
            gesture_faults(text.replace("| A digit twice | Locks it |\n", ""), listing)
        )
        self.assertTrue(
            gesture_faults(
                text,
                listing.replace(
                    "touch digit held\tlock 3", "touch digit held\tnothing"
                ),
            )
        )
        # The window itself takes Alt+F4, before the page sees it.
        self.assertIn("Alt+F4 closes Sudoku", text)
        self.assertRegex(guide("src/main.c"), r"IM_MOD_ALT\) && e->key == 0x73")

    def test_files(self):
        source, text = guide("src/store_file.c"), guide("docs/files.md")
        folder = re.search(r'im_app_data_dir\("(\w+)"', source)[1]
        name = re.search(r'im_add\(&path, "\\\\(.*?)"\)', source)[1]
        aside = re.search(r'im_add\(&backup, "(.*?)"\)', source)[1]
        self.assertIn(f"%LOCALAPPDATA%\\{folder}\\{name}`", text)
        self.assertIn(f"Delete `%LOCALAPPDATA%\\{folder}`", text)
        self.assertIn(f"`{name}{aside}.1`", text)
        # Only what is Sudoku's own goes, whatever lies beside it.
        steps = text.split("## How do I remove Sudoku?")[1]
        self.assertEqual(
            re.findall(r"^\d\. Delete (.*?)\.(?: |$)", steps, re.MULTILINE),
            ["`Sudoku.exe`", f"`%LOCALAPPDATA%\\{folder}`"],
        )
        self.assertLess(steps.index("Close Sudoku"), steps.index("Delete"))
        program = (BUILD / "Sudoku.exe").read_bytes().lower()
        for library in (b"ws2_32", b"winhttp", b"wininet", b"urlmon", b"dnsapi"):
            self.assertNotIn(library, program)

    def test_links(self):
        for page in readme.PAGES:
            self.assertEqual(link_faults(ROOT, page), [])
        with tempfile.TemporaryDirectory() as folder:
            page = Path(folder) / "a.md"
            for text, count in (
                ("# A\n\n## B?\n\n[b](#b) ![words](a.md)\n", 0),
                ("# A\n\n[b](b.md)\n", 1),
                ("# A\n\n[b](a.md#c)\n", 1),
                ("# A\n\n![](a.md)\n", 1),
                ('# A\n\n<img src="a.md">\n', 1),
                ("# A\n\n### B\n", 1),
            ):
                page.write_text(text)
                self.assertEqual(len(link_faults(Path(folder), "a.md")), count, text)

    def test_no_dash_or_typed_number(self):
        for page in readme.PAGES:
            text = guide(page)
            self.assertNotRegex(text, "[\u2013\u2014]", page)
            self.assertNotRegex(text, r"\b[0-9a-f]{40}\b|\b\d+\.\d+\.\d+\b", page)


SHOWS = {
    "README.md": {"playing", "hint"},
    "docs/playing.md": {"playing", "hint", "colours-and-lock"},
}


def theme_faults(text, scenes):
    """The scenes that a page does not show in both themes."""
    found = set()
    for block in re.findall(r"<picture>(.*?)</picture>", text, re.DOTALL):
        files = dict(re.findall(r"scheme: (\w+)\)\" srcset=\"\S*/([\w-]+)\.png", block))
        last = re.search(r'<img [^>]*src="\S*/([\w-]+)-light\.png"', block)
        if last and files == {t: f"{last[1]}-{t}" for t in pictures.THEMES}:
            found.add(last[1])
    return sorted(scenes - found)


class Pictures(unittest.TestCase):
    def test_shown(self):
        shown = {
            m
            for page in readme.PAGES
            for m in re.findall(r"pictures/([\w-]+\.png)", guide(page))
        }
        made = {f"{s}-{t}.png" for s in pictures.SCENES for t in pictures.THEMES}
        self.assertEqual({p.name for p in pictures.PICTURES.iterdir()}, made)
        self.assertEqual(shown, made)
        for page, scenes in SHOWS.items():
            self.assertEqual(theme_faults(guide(page), scenes), [], page)
        text = guide("README.md")
        dark = '  <source media="(prefers-color-scheme: dark)" srcset="docs/pictures/hint-dark.png">\n'
        self.assertIn(dark, text)
        self.assertEqual(
            theme_faults(text.replace(dark, ""), SHOWS["README.md"]), ["hint"]
        )
        without = re.sub(r"<picture>.*?</picture>", "", text, flags=re.DOTALL)
        self.assertEqual(theme_faults(without, SHOWS["README.md"]), ["hint", "playing"])
        self.assertEqual(theme_faults(text, {"banner"}), [])
        self.assertEqual(
            theme_faults(text.replace("banner-dark", "banner-light"), {"banner"}),
            ["banner"],
        )
        sums = re.findall(
            r"^\| `([\w-]+\.png)` \| `(\w{64})` \|$",
            guide("identity/README.md"),
            re.MULTILINE,
        )
        self.assertEqual(
            {name for name, _ in sums},
            {"banner-light.png", "banner-dark.png", "social-preview.png"},
        )
        for name, wanted in sums:
            data = (ROOT / "identity" / name).read_bytes()
            self.assertEqual(hashlib.sha256(data).hexdigest(), wanted, name)
        # The words for the hint are those that the picture shows.
        layout = json.loads(guide("design/layout.json"))["hint"]
        reason = next(i["name"] for i in layout["items"] if "rules out" in i["name"])
        self.assertIn(reason, text)
        self.assertLessEqual(set(pictures.SCENES.values()), readme.verified())
        self.assertNotIn("design/frames", "".join(map(guide, readme.PAGES)))

    @unittest.skipUnless(sys.platform == "linux", "the pictures are made in WSL")
    def test_making(self):
        """What is there stays whole until the next set is, and then it is replaced at once."""

        def drawing(colour, fault=None):
            def draw(folder, scenes):
                for i, scene in enumerate(scenes):
                    if fault and i:
                        raise fault
                    Image.new("RGB", (2, 2), colour).save(folder / f"{scene}.png")
                return {f"{scene}.png" for scene in scenes}

            return draw

        with tempfile.TemporaryDirectory() as folder:
            kept = Path(folder) / "docs/pictures"

            def colours():
                self.assertEqual([p.name for p in kept.parent.iterdir()], ["pictures"])
                return {p.name: Image.open(p).getpixel((0, 0)) for p in kept.iterdir()}

            red, blue = (255, 0, 0), (0, 0, 255)
            pictures.make(kept, ["a", "b"], drawing(red))
            whole = {"a.png": red, "b.png": red}
            self.assertEqual(colours(), whole)
            for fault in (
                ValueError("incomplete PNG"),
                OSError(28, "No space left on device"),
                KeyboardInterrupt(),
            ):
                with self.assertRaises(type(fault)):
                    pictures.make(kept, ["a", "b"], drawing(blue, fault))
                self.assertEqual(colours(), whole)
            left = kept.parent / ".pictures-ended"  # by a run that was killed
            left.mkdir()
            (left / "a.png").write_bytes(b"half")
            os.utime(left, (0, 0))
            other = kept.parent / ".pictures-another"  # of a run that is at work now
            other.mkdir()
            pictures.make(kept, ["a", "c"], drawing(blue))
            other.rmdir()
            self.assertEqual(colours(), {"a.png": blue, "c.png": blue})

    def test_comparing(self):
        with tempfile.TemporaryDirectory() as folder:
            a, b = Path(folder) / "a", Path(folder) / "b"
            a.mkdir()
            b.mkdir()
            image = Image.new("RGB", (4, 4))
            image.save(a / "x.png")
            image.save(b / "x.png")
            self.assertEqual(pictures.compare(a, b, {"x.png"}), [])
            person = PngImagePlugin.PngInfo()
            person.add_text("Author", "someone")
            image.save(a / "x.png", pnginfo=person)
            self.assertEqual(
                pictures.compare(a, b, {"x.png"}), ["x.png holds more than its picture"]
            )
            image.putpixel((3, 3), (0, 0, 1))
            image.save(a / "x.png")
            self.assertEqual(
                pictures.compare(a, b, {"x.png"}),
                ["x.png is not what the program shows"],
            )
            image.save(a / "y.png")
            self.assertEqual(len(pictures.compare(a, b, {"x.png", "z.png"})), 3)


PAGE = """<!doctype html><meta name="viewport" content="width=device-width">
<article class="markdown-body"><h1 data-id="other">A</h1><h2 id="user-content-part">B</h2>
<p><img src="/good.png" alt="words" width="20"> <a href="/">x</a></p>%s</article><a name="old"></a><input name="field">
<template><p id="shape"></p></template><!-- <p id="note"></p> -->"""
SHOWN = {
    "/": "",
    "/broken": '<img src="/none.png" alt="words">',
    "/silent": '<img src="/good.png" alt="">',
    "/wide": '<div style="width:900px"><p>wide</p></div>',
    "/skips": "<h4>C</h4>",
}


class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        body, kind, status = b"", "text/html", 200
        if self.path in SHOWN:
            body = (PAGE % SHOWN[self.path]).encode()
        elif self.path == "/good.png":
            body, kind = (ROOT / "identity/icon-64.png").read_bytes(), "image/png"
        elif self.path == "/half.png":
            body = (ROOT / "identity/icon-64.png").read_bytes()[:300]
            kind = "image/png"
        elif self.path in ("/good.svg", "/half.svg"):
            body = b'<svg xmlns="http://www.w3.org/2000/svg"><g/></svg>'
            body, kind = body[: 45 if "half" in self.path else None], "image/svg+xml"
        else:
            status = 503 if self.path == "/busy" else 404
        self.send_response(status)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *_):
        pass


class Live(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.server = HTTPServer(("127.0.0.1", 0), Site)
        threading.Thread(target=cls.server.serve_forever, daemon=True).start()
        cls.at = f"http://127.0.0.1:{cls.server.server_port}"

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()
        cls.server.server_close()

    def test_links(self):
        for path, picture, fault, unknown in (
            ("/", False, "", ""),
            ("/#part", False, "has no part", ""),  # only GitHub leaves that word out
            ("/good.png", True, "", ""),
            ("/none", False, "answers 404", ""),
            ("/", True, "is no picture", ""),
            ("/half.png", True, "is no picture", ""),
            ("/good.svg", True, "", ""),
            ("/half.svg", True, "is no picture", ""),
            ("/#other", False, "has no part", ""),
            ("/#old", False, "", ""),
            ("/#top", False, "", ""),
            ("/#field", False, "has no part", ""),  # the name of a form's field
            (
                "/#shape",
                False,
                "has no part",
                "",
            ),  # what a template holds is not on the page
            ("/#note", False, "has no part", ""),
            ("/#user-content-part", False, "", ""),
            ("/busy", False, "", "cannot verify"),
        ):
            got = readme.look_at_link(self.at + path, picture)
            for text, want in zip(got, (fault, unknown), strict=True):
                self.assertTrue(want in text if want else not text, (path, got))
        page = '<script type="application/json">{"a": ["<h2 id=\\"user-content-b\\">B</h2>"]}</script>'
        for url, text, fault in (
            ("https://github.com/a#b", page, ""),
            ("https://github.com/a#c", page, "has no part"),
            ("https://example.org/a#b", page, "has no part"),
            ("https://example.org/#search", '<input name="search">', "has no part"),
        ):
            got = readme.look_at_link(
                url, False, lambda _, t=text: (200, "text/html", t.encode())
            )
            self.assertTrue(fault in got[0] if fault else not got[0], (url, got))
        got = readme.look_at_link("http://127.0.0.1:1/", False)
        self.assertEqual((got[0], got[1][:13]), ("", "cannot verify"))

    def test_pages(self):
        try:
            import playwright  # noqa: F401
        except ImportError:
            self.skipTest("needs Playwright")
        good = readme.look_at_pages([self.at + "/"])
        self.assertEqual(good, ([], [], {self.at + "/"}, {self.at + "/good.png"}))
        for path, words in (
            ("/broken", "did not load"),
            ("/silent", "has no words"),
            ("/wide", "wider"),
            ("/skips", "skips a step"),
            ("/none", "answers 404"),
        ):
            faults, unknown, _, _ = readme.look_at_pages([self.at + path])
            self.assertTrue(faults and all(words in f for f in faults), (path, faults))
            self.assertEqual(unknown, [])
        faults, unknown, _, _ = readme.look_at_pages([self.at + "/busy"])
        self.assertEqual((faults, len(unknown)), ([], 4))

    def test_github(self):
        about = readme.ABOUT
        page = {"description": about["description"], "homepageUrl": ""}
        page["repositoryTopics"] = [{"name": t} for t in about["topics"]]
        for change, refused, code in (
            ({}, 0, 0),
            ({}, 1, 1),
            ({"description": "x"}, 0, 1),
            ({"repositoryTopics": None}, 0, 1),
        ):

            def run(_, verb, *arguments, change=change, refused=refused):
                if verb == "edit":
                    return SimpleNamespace(returncode=refused, stdout="", stderr="no")
                return SimpleNamespace(
                    returncode=0, stdout=json.dumps(page | change), stderr=""
                )

            self.assertEqual(readme.github(run), code, (change, refused))
        self.assertEqual(
            readme.github(
                lambda _, verb, *a: SimpleNamespace(
                    returncode=verb == "view", stdout="", stderr="no"
                )
            ),
            readme.UNKNOWN,
        )


if __name__ == "__main__":
    unittest.main()
