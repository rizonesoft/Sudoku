"""Hold the README and the guides against the program, the roadmap and each other. Nothing here needs a network."""

import hashlib
import html
import itertools
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

from PIL import Image, PngImagePlugin

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools import pictures, readme
from tools.windows_test import needs_windows, run_windows

BUILD = Path(os.environ.get("IMPOSSIBLE_BUILD", ROOT / "build/linux"))
# Each line that says what Sudoku does, with the sections that deliver it. A section below zero is one that the line
# says is missing. A line that is new or has other words needs its entry here, or the test fails.
CLAIMS = ROOT / "docs/claims.json"
# Which section delivers what, by its words. A line with such a word has to name one of these sections, so an entry
# cannot tie it to another one that happens to be finished.
DELIVERS = {
    r"\b[Hh]ints?\b|\bCheck\b": {16},
    r"\b[Mm]enus?\b|\bcalendar\b": {17},
    r"(?<!\.)\b(?<!Windows is )[Ll]ock(ed|s)?\b": {15},
    r"\b[Pp]ause[sd]?\b": {16, 18},
    r"\b[Nn]ew puzzles?\b": {18},
    r"\blevels?\b|\bpuzzle of the day\b": {17, 18},
    r"\bnewspaper|\bown puzzles?\b|\bpuzzles? of (your|one's) own\b|\b(enter|type|paste)\b[^.]* puzzle": {19},
    r"\b[Ss]tatistics\b|\bbest times?\b|\b[Hh]elp in the window\b|\bHow to play\b": {20},
    r"\b[Ss]ettings?\b": {21},
    r"\bsize and place\b|\bplace and size\b": {22},
    r"\b[Ss]creen readers?\b|\bNarrator\b": {23},
    r"\b([Ss]mall|[Ll]arge|[Nn]arrow|[Ww]ide)(er|est)? windows?\b|\bpage scrolls\b": {24},
    r"\bcontrast\b|\b[Ll]arger (text|words)\b": {17, 25},
    r"\b[Dd]ownload(s|ed)?\b|\breleases?\b": {26},
}  # fmt: skip
# Three lines name a new puzzle, settings and statistics as what is in the file, which is the work of §8.
KEPT = {
    "59392583a413 If what is in the file is damaged, Sudoku tells ",
    "a982b21f4e7b The file has the puzzle with your digits, notes ",
    "cb779fcbbea7 The third step deletes your puzzle, its steps, y",
}
# Lines that say nothing of what Sudoku does; the words above bind them all the same.
ABOUT = {"## How do you build it?", "## License"}
NO_CLAIM = {
    "d4a042a08d65 [How to play](docs/playing.md) · [Impossible SDK",  # the family
    '97d977f7e4fc "Works" means that it is on `main` and its secti',
    "764fcf4d818a | Missing | Section |",
    "843b59be4fc8 These are sections of the [roadmap](../todo/impl",
}
OPEN = {23: "Screen readers", 24: "Small windows", 25: "Contrast themes"}
KEYS = {
    "Backspace": 8, "Tab": 9, "Enter": 13, "Alt": 18, "Escape": 27, "Space": 32, "Page Up": 33,
    "Page Down": 34, "End": 35, "Home": 36, "Left": 37, "Up": 38, "Right": 39, "Down": 40,
    "Delete": 46, "Num 0": 96,
}  # fmt: skip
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
    "typing": {"paste": "Pastes a whole grid"},
    "paused": {"resume": "Goes on"},
    "alt": {"other menu": "To the other menu", "levels": "Opens the menu", "leave": "Back to the puzzle"},
    "menu": {
        "next": "To the next entry", "before": "To the entry before", "first": "To the first entry",
        "last": "To the last entry", "pick": "Chooses the entry", "other menu": "Opens the other menu",
        "close": "Closes the menu",
    },
    "more menu": {
        "next": "To the next entry", "before": "To the entry before", "first": "To the first entry",
        "last": "To the last entry", "again": "Chooses the entry", "other menu": "Opens the other menu",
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
        "press": "Presses the button", "cancel": "Cancels",
        "words up": "Scrolls up, where the words need more room", "words down": "Scrolls down",
        "start of words": "To the start of the words", "end of words": "To the end of the words",
    },
}  # fmt: skip
for face in ("waiting", "failed", "restart"):  # of the same dialog
    WORDS[face] = WORDS["question"]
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
    "cancel in waiting": ("A button of a question", "Presses it", "cancel"),
    "beside waiting": ("Beside a question", "Does nothing", "nothing"),
    "again in failed": ("A button of a question", "Presses it", "start"),
    "cancel in failed": ("A button of a question", "Presses it", "cancel"),
    "beside failed": ("Beside a question", "Does nothing", "nothing"),
}
# Where the keys of the page go on working, all of them or those whose effect begins with these words.
AS_ON_THE_PAGE = {
    "button": None,
    "locked": None,
    "alt": None,
    "typing": {
        *("left", "right", "up", "down", "enter", "erase"),
        *("next", "control", "alt"),
    },
}
# The button that has the ring when a question opens.
FIRST = {
    "question": ("cancel", "The button is Cancel at first"),
    "failed": ("start", "and Try again after something failed"),
    "restart": (
        "start",
        "Where the same puzzle could not be started again, it is Start, as before.",
    ),
    "waiting": ("cancel", "While a puzzle is made, Cancel is the only one"),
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


def with_shift(key):
    return "17 16 " + key[3:] if key.startswith("17 ") else "16 " + key


def key_faults(text, listing):
    """Each key that the guide leaves out, invents or tells wrongly."""
    real, _ = done(listing)
    tables, faults = told(text), []
    if "menu" in tables:  # one table for both
        tables["more menu"] = tables["menu"]
    if (
        "question" in tables
    ):  # and one for each face of the question, with the sentences under it
        tables["failed"] = tables["restart"] = tables["question"]
        one = "Cancel is the only one, so Tab and the arrows to the side do nothing."
        tables["waiting"] = {
            key: does
            for key, does in tables["question"].items()
            if does != "To the other button" or one not in text
        }
    if set(tables) != set(WORDS) or set(real) != set(WORDS):
        return ["the guide and the program have other places"]
    for place, table in tables.items():
        effects = dict(real[place])
        for key, effect in real[place].items():
            plain = key.replace("16 ", "")  # Shift makes no difference
            same = {real[place].get(plain)} if plain != key else set()
            if place not in (
                "page",
                "button",
                "held",
                "locked",
                "paused",
                "typing",
                "alt",
            ):  # nor Ctrl
                same.add(real[place].get(key.split()[-1]))
            if place in (
                "button",
                "held",
                "locked",
                "typing",
                "alt",
            ) and effect == real["page"].get(key):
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
        if place == "typing":  # the sentences under the table
            still = {e.split()[0] for e in real[place].values()} - {"paste"}
            if (
                still != AS_ON_THE_PAGE[place]
                or "The other keys of the page do nothing here." not in text
            ):
                faults.append("typing: other keys of the page")
        # Shift changes nothing that is told, and Alt counts only by itself.
        for key in table:
            shifted = with_shift(key)
            if "16 " in key or key == "18" or shifted in table:
                continue
            if real[place].get(shifted) != real[place].get(key):
                faults.append(f"{place}: {shifted} is not as {key}")
        if place in AS_ON_THE_PAGE:  # each key by itself, whatever else does the same
            kept = AS_ON_THE_PAGE[place]
            for key, effect in real["page"].items():
                if {key, key.replace("16 ", "")} & table.keys():
                    continue  # told here, and compared below
                if place == "locked" and key in ("16 51", "16 99"):
                    continue  # the sentence above
                goes_on = not kept or effect.split()[0] in kept
                if real[place].get(key) != (effect if goes_on else None):
                    faults.append(f"{place}: {key} is not as on the page")
        if place in FIRST:  # what they press is what Escape does, or Start or Try again
            effect, words = FIRST[place]
            if words not in text or {effects.get("13"), effects.get("32")} != {effect}:
                faults.append(f"{place}: the button at first")
            effects |= {"13": "press", "32": "press"}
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


def lines_of(text):
    """What a page says, line by line, with the heading over it; what the program or the roadmap writes is left out."""
    text = re.sub(r"^```.*$", "", text, flags=re.MULTILINE)
    text = re.sub(
        r"<!-- (features|review) -->.*?<!-- /\1 -->", "", text, flags=re.DOTALL
    )
    text = re.sub(r"(<!-- (?:keys: .*|gestures) -->\n\n)(?:\|.*\n)+", r"\1", text)
    heading = ""
    for line in text.splitlines():
        line = line.strip()
        if line.startswith("#"):
            heading = line
        said = re.sub(r"<(?!img)[^>]*>", "", line)
        if re.search(r"\w", said):
            yield heading, line


def key_of(line):
    """How a line stands in docs/claims.json: any other word makes it another one."""
    return f"{hashlib.sha256(line.encode()).hexdigest()[:12]} {line[:48]}"


def without_links(line):
    """What a line says: no badge and no picture, and of a link its words, if they are not the page's own title."""

    def said(link):
        there = ROOT / "docs" / Path(link[2].split("#")[0]).name
        own = there.is_file() and guide(f"docs/{there.name}").startswith(
            f"# {link[1]}\n"
        )
        return "" if own else link[1]

    line = re.sub(r"!\[[^\]]*\]\([^)]*\)", "", line)
    return re.sub(r"\[([^\]]*)\]\(([^)]*)\)", said, line)


def claims_nothing(page, heading, line):
    """Headings, links alone, how to build it, the licence, and three lines about the page itself."""
    return (
        page == "docs/building.md"
        or line.startswith("#")
        or heading in ABOUT
        or key_of(line) in NO_CLAIM
        or not re.search(r"\w", re.sub(r"\[!NOTE\]", "", without_links(line)))
    )


def claim_faults(page, text, claims, verified):
    """Lines that nobody has tied to a section, or to a wrong or an open one, and headings that name others."""
    faults, found = [], set()
    named = {
        heading: {int(n) for n in re.findall(r"\d+", comment)}
        for heading, comment in re.findall(
            r"^(#+ .*)\n<!-- D01 T01 (§\d+(?:, §\d+)*) -->$", text, re.MULTILINE
        )
    }
    over = (
        ""  # a smaller heading without sections of its own has those of the one over it
    )
    for heading, line in lines_of(text):
        if not (heading.startswith("### ") and heading not in named):
            over = heading
        key, said = key_of(line), without_links(line)
        sections = claims.get(key, [])
        if not claims_nothing(page, heading, line):
            found.add(key)
            if not sections:
                faults.append(f"names no section in docs/claims.json: {key}")
        for n in sections:
            if (abs(n) in verified) != (n > 0):
                faults.append(f"§{abs(n)} is {'open' if n > 0 else 'done'}: {key}")
        # Two places have to agree, so that neither can name a wrong one alone. The banner stands over all headings.
        rests = {n for n in sections if n > 0}
        if rests != named.get(over, set()) and sections and over:
            faults.append(f"{over or page} names other sections: {key}")
        told = {abs(n) for n in sections} if key in found else verified
        for words, by in DELIVERS.items():
            if (
                by & told
                or (key in KEPT and by & {18, 20, 21})
                or line == "# How to play"
            ):
                continue
            if re.search(words, said):
                faults.append(f"rests on §{', §'.join(map(str, sorted(by)))}: {key}")
    faults += [f"not on the page: {line}" for line in claims if line not in found]
    for heading, sections in named.items():
        faults += [f"{heading} names §{n}, open" for n in sections - verified]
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

    def test_built(self):
        text = guide("todo/01-sudoku/TODO-01-sudoku.md")
        with tempfile.TemporaryDirectory() as folder:
            page = Path(folder) / "todo/01-sudoku/TODO-01-sudoku.md"
            page.parent.mkdir(parents=True)
            first, rest = text.split("\n## 31. ")
            page.write_text(
                first + "\n## 31. " + rest.replace("- [x]", "- [ ]"), encoding="utf-8"
            )
            self.assertNotIn(31, readme.built(Path(folder)))
            all_done = rest.replace("- [ ]", "- [x]").replace(
                "- [x] Commit", "- [ ] Commit"
            )
            page.write_text(first + "\n## 31. " + all_done, encoding="utf-8")
            self.assertIn(31, readme.built(Path(folder)))
            self.assertNotIn(31, readme.verified(Path(folder)))

    def test_in_review(self):
        """What is built and not stamped yet: the README is silent about it, and a guide says that it is in review."""
        for page, text in readme.pages_now().items():
            self.assertEqual(guide(page), text, "run python3 tools/readme.py")
        done, names = {8}, {8: "Files", 18: "New puzzle", 21: "Settings"}
        plain = "# A\n\nWords.\n\n## B\n<!-- D01 T01 §8, §18 -->\n\nMore.\n"
        waiting = readme.in_review(plain, done, {8, 18, 21}, names)
        self.assertIn("\n\n<!-- review -->\nIn review: New puzzle. ", waiting)
        self.assertEqual(readme.in_review(waiting, done, {8, 18, 21}, names), waiting)
        self.assertEqual(readme.in_review(waiting, {8, 18}, {8, 18}, names), plain)
        both = readme.in_review(plain.replace("§8", "§21"), done, {8, 18, 21}, names)
        self.assertIn("In review: New puzzle; Settings. ", both)
        # A sentence about such a section stands in the guide, and is a fault in the README and its picture's words.
        said = "You can play as many new puzzles as you like, at five levels."
        claims = {key_of(said): [18]}
        self.assertEqual(claim_faults("README.md", said, claims, {8, 18}), [])
        self.assertTrue(claim_faults("README.md", said, claims, done))
        for entry, finished in (([-18], {8, 18}), ([8], done)):
            self.assertTrue(
                claim_faults("README.md", said, {key_of(said): entry}, finished)
            )

    def test_claims(self):
        """Nothing is said without a section, with a wrong one or of one that is open."""
        finished = {page: readme.built() for page in readme.PAGES}
        finished["README.md"] = readme.verified()  # it says what a reader can count on
        every = json.loads(CLAIMS.read_text(encoding="utf-8"))
        self.assertEqual(set(every), set(readme.PAGES) - {"docs/building.md"})
        for page in readme.PAGES:
            text, claims = guide(page), every.get(page, {})
            verified = finished[page]

            def faults(text, claims=claims, verified=verified, page=page):
                return claim_faults(page, text, claims, verified)

            self.assertEqual(faults(text), [], page)
            # At every place of the page, and whatever its writer enters for it: nothing, or a finished section.
            for said, section in (
                ("Settings can hide the timer.", 21),
                ("Statistics count your games.", 20),
            ):
                lines = text.splitlines(keepends=True)
                for at in range(len(lines) + 1):
                    wrong = f"{''.join(lines[:at])}\n{said}\n{''.join(lines[at:])}"
                    # The table that the roadmap writes is held as a whole.
                    if page == "README.md" and wrong != readme.written(wrong, verified):
                        continue
                    for entry in (
                        [],
                        [8],
                        [8, 15],
                        *([[section]] if section not in verified else []),
                    ):
                        got = faults(wrong, {**claims, key_of(said): entry})
                        self.assertTrue(got, (page, at, entry))
            for heading, line in lines_of(text):
                for n in claims.get(
                    key_of(line), []
                ):  # what is no longer so is found too
                    other = verified - {n} if n > 0 else verified | {-n}
                    self.assertTrue(faults(text, verified=other), line)
            for key in claims:
                self.assertTrue(faults(text, {**claims, key: []}))
            self.assertTrue(faults(text, {**claims, "0 gone": [8]}))
            # A promise inside a link is one, and the title of another page is none.
            linked = f"[Play online with friends](playing.md)\n\n{text}"
            self.assertEqual(len(faults(linked)), int(page in every))
            self.assertEqual(faults(f"[How to play](playing.md#hints)\n\n{text}"), [])
        page = "docs/playing.md"
        text, claims, verified = guide(page), every[page], finished[page]
        # What the generator alone delivers is no dialog: a finished section that is a wrong one is seen too.
        for key, entry in claims.items():
            for wrong in ([3], entry[:-1] or [3], [*entry, 11]):
                self.assertTrue(
                    claim_faults(page, text, {**claims, key: wrong}, verified),
                    (key, wrong),
                )
        for old, new in (
            ("<!-- D01 T01 §6, §14, §16 -->\n", ""),
            ("<!-- D01 T01 §6, §14, §16 -->", "<!-- D01 T01 §6, §14 -->"),
            ("Undo brings those notes back.", "Undo brings them back."),
        ):
            self.assertIn(old, text)
            self.assertTrue(
                claim_faults(page, text.replace(old, new, 1), claims, verified)
            )

    def test_settings(self):
        source = guide("src/settings.c")
        names = re.search(r"names\[\] = \{(.*?)\};", source, re.DOTALL)[1]
        part = guide("docs/playing.md").split("## What can you set?")[1]
        self.assertEqual([r[0] for r in rows(part)], re.findall(r'"(.*?)"', names))

    def test_open_sections(self):
        listed = dict(
            rows(guide("docs/accessibility.md").split("## What does not work yet?")[1])
        )
        found = {int(section[1:]): what for what, section in listed.items()}
        self.assertEqual(set(found), set(OPEN) - readme.verified())
        for n, what in found.items():
            self.assertTrue(what.startswith(OPEN[n]))

    @needs_windows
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
            ("The button is Cancel at first", "The button is Start at first"),
            ("and Try again after something failed", "always"),
            ("it is Start, as before", "it is Try again"),
            ("so Tab and the arrows to the side do nothing.", ""),
        ):
            self.assertIn(old, text)
            self.assertTrue(key_faults(text.replace(old, new), listing), old)
        self.assertTrue(key_faults(text, listing + "page\t74\thint\n"))
        for old, new in (
            ("question\t13\tcancel", "question\t13\tstart"),  # Enter begins on Cancel
            ("question\t32\tcancel", "question\t32\tstart"),
            ("failed\t13\tstart", "failed\t13\tcancel"),
            ("restart\t13\tstart", "restart\t13\tcancel"),
            ("waiting\t13\tcancel", "waiting\t13\tnext"),
            ("waiting\t27\tcancel\n", ""),
            ("failed\t9\tother button\n", ""),
            ("more menu\t40\tnext", "more menu\t40\tlast"),
            ("typing\t8\terase\n", ""),  # one of four keys that erase
            ("typing\t16 96\terase\n", ""),
            ("typing\t101\tenter 5\n", ""),
            ("typing\t38\tup", "typing\t38\tdown"),
            ("typing\t17 86\tpaste", "typing\t17 86\tpaste\ntyping\t72\thint"),
            ("button\t46\terase\n", ""),
            ("locked\t78\tnotes\n", ""),
            ("alt\t17 90\tundo\n", ""),
        ):
            self.assertIn(old, listing)
            self.assertTrue(key_faults(text, listing.replace(old, new)), new)
        # Each key that a place has or takes over from the page, with another command and with none.
        real = done(listing)[0]
        for place in real:
            taken_over = real["page"] if place in AS_ON_THE_PAGE else ()
            for key in {*real[place], *taken_over}:
                was = f"{place}\t{key}\t{real[place].get(key)}\n"
                rest = listing.replace(was, "")
                self.assertEqual(rest != listing, key in real[place])
                for effect in ("undo", "redo"):
                    if effect != real[place].get(key):
                        wrong = f"{place}\t{key}\t{effect}\n"
                        self.assertTrue(key_faults(text, rest + wrong), wrong)
                # The guide says nothing of Ctrl in a menu or a dialog, so nobody misses it there.
                if key in real[place] and (taken_over or "17 " not in key):
                    self.assertTrue(key_faults(text, rest), f"no {was}")
        for old, new in (
            ("beside question\tnothing", "beside question\tcancel"),
            ("mouse beside waiting\tnothing", "mouse beside waiting\tcancel"),
            ("pen again in failed\tstart", "pen again in failed\tcancel"),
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
        last = (
            int(re.search(r"i < (\d+); i\+\+\) \{\n        im_text backup", source)[1])
            - 1
        )
        self.assertIn(f"%LOCALAPPDATA%\\{folder}\\{name}`", text)
        self.assertIn(f"`{name}{aside}.1`", text)
        # Every sentence in quotation marks is one that the program says.
        flow = re.sub(r'"\s*\n\s*"', "", guide("src/flow.c"))
        for words in re.findall(r'"([A-Z].*?[.?])"', text):
            self.assertIn(words, flow)
        # Only what is Sudoku's own goes, whatever lies beside it.
        steps = text.split("## How do I remove Sudoku?")[1]
        self.assertEqual(
            re.findall(r"^\d\. Delete (.*?)\.(?: |$)", steps, re.MULTILINE),
            ["`Sudoku.exe`", "that folder if it is empty now"],
        )
        self.assertIn(
            f"In `%LOCALAPPDATA%\\{folder}`, delete `{name}`, `{name}.lock`, `{name}{aside}`, and "
            f"`{name}{aside}.1` to `{name}{aside}.{last}`, where they are there.",
            steps,
        )
        self.assertIn(f"look whether `%LOCALAPPDATA%\\{folder}` is a file", text)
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

    def test_building(self):
        """The commands of the guide are there, take what it says, and leave the program where it says."""
        text = guide("docs/building.md")
        sdk = (os.environ.get("IMPOSSIBLE_SDK_DIR"), ROOT.parent / "SDK")
        sdk = next((Path(p) for p in sdk if p and Path(p).is_dir()), None)
        # Python is python in Windows and python3 in WSL, and each reader finds the command that works there.
        commands = {
            "In Windows:": "python ..\\SDK\\tools\\app_build.py .",
            "In WSL, where Python is called `python3`:": "python3 ../SDK/tools/app_build.py .",
        }
        for page in ("README.md", "docs/building.md"):
            said = re.findall(
                r"^(In .*:)\n\n```\n(.*app_build\.py.*)\n```$",
                guide(page),
                re.MULTILINE,
            )
            self.assertEqual(dict(said), commands, page)
            self.assertEqual(guide(page).count("app_build.py"), 2, page)
        self.assertRegex(text, r"\ngit clone \S+/Sudoku\ncd Sudoku\n```\n\nIn Windows:")
        self.assertTrue(sdk, "the SDK is not beside this folder")
        build = (sdk / "tools/app_build.py").read_text(encoding="utf-8")
        self.assertIn('program / "build" / bootstrap.host()', build)
        host = (sdk / "tools/bootstrap.py").read_text(encoding="utf-8")
        for name in ("linux", "windows"):
            self.assertIn(f"`build/{name}/Sudoku.exe`", text)
            self.assertIn(f'"{name}"', host)
        for tool, words in re.findall(r"`python3 ([\w/]+\.py)([^`]*)`", text):
            self.assertTrue((ROOT / tool).is_file(), tool)
            if words:
                told = subprocess.run(
                    [sys.executable, ROOT / tool, "--help"],
                    capture_output=True,
                    text=True,
                    timeout=60,
                    check=True,
                )
                for option in words.split():
                    self.assertIn(option, told.stdout, tool)
        for folder in re.findall(r"^\| `(\w+)/` \|", text, re.MULTILINE):
            self.assertTrue((ROOT / folder).is_dir(), folder)

    def test_no_dash_or_typed_number(self):
        for page in readme.PAGES:
            text = guide(page)
            self.assertNotRegex(text, "[\u2013\u2014]", page)
            self.assertNotRegex(text, r"\b[0-9a-f]{40}\b|\b\d+\.\d+\.\d+\b", page)


SHOWS = {
    "README.md": {"playing", "hint"},
    "docs/playing.md": {"playing", "hint", "colours-and-lock"},
}


def word_faults(text):
    """The pictures that do not say what they show: nothing, something of their own, or another's words."""
    found = []
    for tag in re.findall(r"<img [^>]*>|!\[[^\]]*\]\([^)]*\)", text):
        name = re.search(r"([\w-]+?)-(?:light|dark)\.png", tag)
        if name and f'alt="{readme.WORDS.get(name[1])}"' not in tag:
            found.append(name[1])
    return found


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
        # Each says what it shows, and nothing of another picture.
        self.assertEqual(set(readme.WORDS), {*pictures.SCENES, "banner"})
        self.assertEqual(len(set(readme.WORDS.values())), len(readme.WORDS))
        for page in readme.PAGES:
            text = guide(page)
            self.assertEqual(word_faults(text), [], page)
            for name, words in readme.WORDS.items():
                if words in text:
                    for other in (
                        *(w for w in readme.WORDS.values() if w != words),
                        "",
                        "A picture of Sudoku",
                    ):
                        self.assertEqual(
                            word_faults(text.replace(words, other)), [name], other
                        )
        self.assertEqual(
            word_faults("![Sudoku](docs/pictures/hint-dark.png)"), ["hint"]
        )
        text = guide("README.md")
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
            # The exchange is refused, it is ended right after it, and the old set cannot be removed.
            exchange, remove = pictures.publish, shutil.rmtree

            def held(path, ignore_errors=False):
                if not ignore_errors:
                    raise PermissionError(13, "held", str(path))

            def ended(*folders):
                exchange(*folders)
                raise KeyboardInterrupt

            with mock.patch.object(pictures.ctypes, "CDLL") as libc:
                libc.return_value.renameat2.return_value = -1
                with self.assertRaises(OSError):
                    pictures.make(kept, ["a", "b"], drawing(blue))
            self.assertEqual(colours(), whole)
            with (
                mock.patch.object(pictures, "publish", ended),
                self.assertRaises(KeyboardInterrupt),
            ):
                pictures.make(kept, ["a", "b"], drawing(blue))
            self.assertEqual(colours(), {"a.png": blue, "b.png": blue})
            with mock.patch.object(shutil, "rmtree", held):
                pictures.make(kept, ["a", "b"], drawing(red))
                (stays,) = (kept.parent / pictures.WORK).iterdir()
                os.utime(stays, (0, 0))
                pictures.make(kept, ["a", "b"], drawing(red))  # it is held still
            for old in (kept.parent / pictures.WORK).iterdir():
                self.assertEqual(len(list(old.iterdir())), 2)  # each set is whole
                if old != stays:
                    remove(old)
            pictures.make(kept, ["a", "b"], drawing(red))
            self.assertEqual(colours(), whole)
            left = kept.parent / pictures.WORK / "ended"  # by a run that was killed
            left.mkdir(parents=True)
            (left / "a.png").write_bytes(b"half")
            os.utime(left, (0, 0))
            other = left.parent / "another"  # of a run that is at work now
            other.mkdir()
            theirs = kept.parent / ".pictures-backup"  # of a person, and old
            theirs.mkdir()
            (theirs / "a.png").write_bytes(b"mine")
            os.utime(theirs, (0, 0))
            pictures.make(kept, ["a", "c"], drawing(blue))
            self.assertEqual((theirs / "a.png").read_bytes(), b"mine")
            self.assertEqual([*left.parent.iterdir()], [other])
            shutil.rmtree(theirs)
            other.rmdir()
            left.parent.rmdir()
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
            whole = (b / "x.png").read_bytes()
            for cut in (12, 20):  # without its end, and in the middle of its picture
                (a / "x.png").write_bytes(whole[:-cut])
                self.assertEqual(
                    pictures.compare(a, b, {"x.png"}), ["x.png is not whole"]
                )
            image.save(a / "x.png")
            image.save(a / "y.png")
            self.assertEqual(len(pictures.compare(a, b, {"x.png", "z.png"})), 3)


PAGE = """<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<article class="markdown-body"><h1 data-id="other">A</h1><h2 id="user-content-part">B</h2>
<title>Good place</title><p><img src="/good.png" alt="words" width="20"> <a href="/">x</a> <a class="anchor" href="#part"></a></p>%s</article><a name="old"></a><input name="field">
<template><p id="shape">x</p></template><!-- <p id="note">x</p> --><p id="hidden" style="display:none">x</p>
<script type="application/json">{"unused": "<h2 id=unused>x</h2>", "a": "<h2 id=\\"search\\">Search</h2>"}</script>
<h2 id="caf\u00e9">x</h2><p></p><script>document.querySelector('p:empty').outerHTML = '<p id="made">x</p>'</script>"""
SHOWN = {
    "/": "",
    "/broken": '<img src="/none.png" alt="words">',
    "/silent": '<img src="/good.png" alt="">',
    "/wide": '<div style="width:900px"><p>wide</p></div>',
    "/skips": "<h4>C</h4>",
    "/talks": """<script>setInterval(() => fetch('/good.png'), 100)</script><div style="height:9000px"></div>
<img src="/good.png?1" alt="far" width="20" loading="lazy"><div style="height:9000px"></div>
<img src="/good.png?2" alt="farther" width="20" loading="lazy">""",
    "/large": '<img src="/large.png" alt="words" width="20">',
    "/spins": "<script>for (;;);</script>",
    "/later": "<script>addEventListener('load', () => setTimeout(() => { for (;;); }, 0));</script>",
    "/themed": """<picture><source media="(prefers-color-scheme: dark)" srcset="/good.svg">
<img src="/good.png" alt="two" width="20"></picture>""",
    "/goes": """<div style="height:3000px"></div><h2 id="user-content-far">D</h2><script>addEventListener('load', () => {
    const to = document.getElementById('user-content-' + location.hash.slice(1));
    if (to) setTimeout(() => to.scrollIntoView(), 1500);
});</script>""",
}


class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        body, kind, status = b"", "text/html", 200
        if self.path in SHOWN:
            body = (PAGE % SHOWN[self.path]).encode()
        elif self.path == "/error":
            body = b"<title>Page not found: Good place</title>"
        elif self.path in ("/moved", "/home"):
            self.send_response(302)
            self.send_header("Location", "/error" if self.path == "/moved" else "/")
            self.end_headers()
            return
        elif self.path == "/cut":
            body = (PAGE % "").encode()
            self.send_response(200)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(body) + 5000))
            self.end_headers()
            self.wfile.write(body)
            self.close_connection = True
            return
        elif self.path == "/drips":  # for a while, and never what it promised
            self.send_response(200)
            self.send_header("Content-Length", "1000")
            self.end_headers()
            for _ in range(30):
                try:
                    self.wfile.write(b"x")
                    self.wfile.flush()
                except OSError:
                    return
                time.sleep(0.1)
            return
        elif self.path in ("/pours", "/stalls"):
            self.send_response(200)
            self.send_header("Content-Type", kind)
            self.end_headers()
            for n in range(
                300
            ):  # for longer than anybody looks, and with an end for this test
                try:
                    some = b"<p>x</p>" * 20000 if self.path == "/pours" else b"<p>"
                    self.wfile.write(some)
                    self.wfile.flush()
                except OSError:
                    return
                time.sleep(0.02 if self.path == "/pours" else 0.1)
            return
        elif self.path == "/large.png":
            body = (ROOT / "identity/icon-64.png").read_bytes() + bytes(4_000_000)
            kind = "image/png"
        elif self.path.partition("?")[0] == "/good.png":
            body, kind = (ROOT / "identity/icon-64.png").read_bytes(), "image/png"
        elif self.path == "/half.png":
            body = (ROOT / "identity/icon-64.png").read_bytes()[:300]
            kind = "image/png"
        elif self.path in ("/good.svg", "/half.svg"):
            body = b'<svg xmlns="http://www.w3.org/2000/svg" width="9" height="9"><g/></svg>'
            body, kind = body[: 70 if "half" in self.path else None], "image/svg+xml"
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
        cls.server = ThreadingHTTPServer(("127.0.0.1", 0), Site)
        threading.Thread(target=cls.server.serve_forever, daemon=True).start()
        cls.at = f"http://127.0.0.1:{cls.server.server_port}"

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()
        cls.server.server_close()

    @staticmethod
    def pages(urls, **more):
        return readme.look_at_pages(urls, title=lambda url: "Good place", **more)

    def test_links(self):
        from playwright.sync_api import Error

        places = {
            f"{self.at}/{n}": "Good place"
            for n in ("", "none", "good.png", "error", "moved", "home", "busy")
        }
        places[self.at + "/error"] = "Page not found: Good place"
        for path, fault, unknown in (
            ("/", "", ""),
            ("/none", "answers 404", ""),
            ("/good.png", "is 'image/png'", ""),
            ("/error", "is 'Page not found: Good place'", ""),
            ("/moved", "leads to", ""),
            ("/home", "leads to", ""),  # to a good place, and another one
            ("/busy", "", "cannot verify"),
        ):
            got = readme.look_at_link(self.at + path, places=places)
            for text, want in zip(got, (fault, unknown), strict=True):
                self.assertTrue(want in text if want else not text, (path, got))
        self.assertIn("nobody has said", readme.look_at_link(self.at + "/")[0])
        # A page of this project is known by its file and commit.
        url = f"{readme.HERE}/blob/{'c' * 40}/docs/files.md"
        good = f"Sudoku/docs/files.md at {'c' * 40} · rizonesoft/Sudoku · GitHub"
        for title in (
            good,
            "Page not found - rizonesoft/Sudoku",
            good.replace("c", "d"),
        ):
            got = readme.look_at_link(
                url + "#a",
                lambda url, title=title: (
                    200,
                    "text/html",
                    f"<title>{title}</title>".encode(),
                    url,
                ),
            )
            self.assertEqual(got == ("", ""), title == good, got)
        # A page whose title nobody can read is not known.
        got = readme.look_at_link(
            self.at + "/", places=places, read=mock.Mock(side_effect=Error("closed"))
        )
        self.assertEqual((got[0], got[1][:13]), ("", "cannot verify"))
        got = readme.look_at_link(
            "http://127.0.0.1:1/", places={"http://127.0.0.1:1/": "x"}
        )
        self.assertEqual((got[0], got[1][:13]), ("", "cannot verify"))

    def test_titles(self):
        """A place is known by its whole title, and the title is the one that a browser shows."""
        from playwright.sync_api import Error, sync_playwright

        signs, right = "<title>Sign in</title>", "<title>Good\n place &amp; all</title>"
        with sync_playwright() as play:
            browser = play.chromium.launch()

            def read(body):
                return readme.title_in(browser, body)

            for url, said in readme.PLACES.items():
                half, name = len(said) // 2, said.split(":")[0]
                other = [f"{said} | Sign in", f"Sign in: {said}", said[:half]]
                other += [said[half:], f"{said[:half]} | Sign in", f"{name}: Sign in"]
                for title in (said, *other):
                    page = f"<title>{html.escape(title)}</title>".encode()
                    got = readme.look_at_link(
                        url,
                        lambda url, page=page: (200, "text/html", page, url),
                        read=read,
                    )
                    self.assertEqual(got == ("", ""), title == said, (url, title))
            for page, title in (
                (f"<html><head>{right}</head><body>{signs}", "Good place & all"),
                (f"<svg>{signs}</svg>{right}", "Good place & all"),
                (f"<!-- {right} -->{signs}", "Sign in"),
                (f"<script>'{right}'</script>{signs}", "Sign in"),
                (f"<style>{right}</style>{signs}", "Sign in"),
                (f"<template>{right}</template>{signs}", "Sign in"),
                (f"<template/>{right}</template>{signs}", "Sign in"),
                (f"<noscript>{right}</noscript>{signs}", "Sign in"),
                (f"<textarea>{right}</textarea>{signs}", "Sign in"),
                (f"<svg><g>{right}</g></svg>{signs}", "Sign in"),
                (f'<meta content="{right}">{signs}', "Sign in"),
                (f"{signs}{right}", "Sign in"),
                (f"{right}<script>document.title = 'Sign in'</script>", "Sign in"),
                (f"<title></title>{right}", ""),
                ("<p>none", ""),
            ):
                self.assertEqual(read(page.encode()), title, page)
            busy = "addEventListener('load', () => setTimeout(() => { for (;;); }, 0));"
            for script in ("for (;;);", busy):
                with self.assertRaises(Error):
                    page = f"{signs}<script>{script}</script>".encode()
                    readme.title_in(browser, page, patience=2000)
            browser.close()

    def test_large_and_slow(self):
        """An answer without an end costs neither the memory nor the run."""
        self.assertEqual(readme.fetch(self.at + "/")[:2], (200, "text/html"))
        self.assertEqual(
            readme.fetch(self.at + "/", limit=100),
            (None, "more than 100 bytes", b"", self.at + "/"),
        )
        began = time.monotonic()
        self.assertEqual(
            readme.fetch(self.at + "/drips", patience=1),
            (None, "no answer in 1 s", b"", self.at + "/drips"),
        )
        self.assertLess(time.monotonic() - began, 2.5)
        # One that ends before all came that it promised, with the right title in what did come.
        self.assertEqual(readme.fetch(self.at + "/cut")[0::2], (None, b""))
        for look in (self.pages, readme.look_at_parts):
            faults, unknown, *_ = look([self.at + "/cut"])
            self.assertEqual((faults, bool(unknown)), ([], True))

    def test_workers(self):
        """Two browsers at most, since other projects have their builds and tests on the same PC."""
        lock, now, most = threading.Lock(), set(), []

        def busy(*_, **__):
            with lock:
                now.add(threading.get_ident())
                most.append(len(now))
            time.sleep(0.05)
            with lock:
                now.discard(threading.get_ident())

        links = {f"https://a/{n}#b" for n in range(9)}

        def pages(urls):
            busy()
            return [], [], links, [], set()

        with (
            mock.patch.object(readme, "look_at_pages", pages),
            mock.patch.object(readme, "file_at", lambda c, n: b""),
            mock.patch.object(readme, "look_at_link", lambda u: busy() or ("", "")),
            mock.patch.object(readme, "look_at_parts", lambda u: busy() or ([], [])),
            mock.patch("builtins.print"),
        ):
            self.assertEqual(readme.live("c" * 40), 0)
        self.assertEqual(max(most), 2)

    def test_picture_faults(self):
        """The reader gets this commit's picture of the theme, with its own words, or it is told."""
        held = {
            f"docs/pictures/{s}-{t}.png": (
                ROOT / f"docs/pictures/{s}-{t}.png"
            ).read_bytes()
            for s in pictures.SCENES
            for t in pictures.THEMES
        }
        words = readme.WORDS

        def look(name="docs/pictures/hint-dark.png", serves=None, status=200, **more):
            shown = {"src": f"https://a/{'c' * 40}/{name}", "alt": words["hint"]}
            shown |= {"scheme": "dark"} | more
            body = held.get(serves or name, b"")
            return readme.look_at_picture(
                shown,
                "c" * 40,
                lambda url: (status, "image/png", body, url),
                lambda commit, name: held[name],
            )

        self.assertEqual(look(), ("", ""))
        light = "docs/pictures/hint-light.png"
        self.assertEqual(look(light, scheme="light"), ("", ""))
        for fault, got in (
            ("in the dark theme", look(light)),
            ("has the words", look(alt=words["playing"])),
            ("is not the picture of", look(serves=light)),
            ("is not the picture of", look(serves="docs/pictures/playing-dark.png")),
            ("is no picture", look(serves="none")),
            ("answers 404", look(status=404)),
        ):
            self.assertIn(fault, got[0])
        self.assertIn("cannot verify", look(status=503)[1])

        # As the script that a person starts, which has only its own folder to import from.
        program = (
            "import sys; sys.path.insert(0, 'tools'); import readme; from pathlib import Path\n"
            "b = Path('docs/pictures/hint-dark.png').read_bytes()\n"
            "s = {'src': 'https://a/docs/pictures/hint-dark.png', 'alt': readme.WORDS['hint'], 'scheme': 'dark'}\n"
            "print(readme.look_at_picture(s, 'c', lambda u: (200, 'image/png', b, u), lambda c, n: b))"
        )
        said = subprocess.run(
            [sys.executable, "-P", "-c", program],
            check=True,
            cwd=ROOT,
            capture_output=True,
            text=True,
            timeout=60,
        )
        self.assertEqual(said.stdout.strip(), "('', '')")

        def badge(said, words="License: GPL-3.0", shows=()):
            texts = "".join(f"<text>{t}</text>" for t in shows)
            svg = f'<svg xmlns="http://www.w3.org/2000/svg"><title>{said}</title>{texts}</svg>'
            shown = {"src": "https://b/x", "alt": words, "scheme": "dark"}
            answer = (200, "image/svg+xml", svg.encode(), "")
            return readme.look_at_picture(shown, "c" * 40, lambda url: answer)

        self.assertEqual(badge("license: GPL-3.0"), ("", ""))
        self.assertIn("says '404: badge not found'", badge("404: badge not found")[0])
        # The whole of what it says and shows counts, and not how it begins.
        x64 = "Windows 11 x64", ("Windows 11", "x64")
        self.assertEqual(badge("Windows 11: x64", *x64), ("", ""))
        self.assertTrue(badge("Windows 11: x64 unavailable", *x64)[0])
        self.assertTrue(badge("license: GPL-3.0 unknown")[0])
        self.assertTrue(badge("Windows 11: x64", x64[0], ("unavailable",))[0])
        for state, good in (("passing", True), ("failing", True), ("gone", False)):
            got = badge(
                f"pre-commit commits - {state}",
                "Commit checks",
                ("pre-commit commits", state),
            )
            self.assertEqual(got == ("", ""), good, state)
        for page in readme.PAGES:
            for words in re.findall(r"\[!\[([^\]]*)\]", guide(page)):
                self.assertIn(words, readme.BADGES)

    def test_commit(self):
        """What is looked at is the commit that is meant, and not what `main` has become since."""
        commit = "c" * 40
        text = '<img alt="x" src="docs/pictures/hint-light.png">'
        asked, answers, unseen, narrow = [], ([], []), set(), []
        views = list(itertools.product(pictures.THEMES, readme.WIDTHS))

        def look(urls):
            asked.extend(urls)
            both = [
                {"src": f"/{commit}/docs/pictures/hint-{t}.png", "alt": "", "scheme": t}
                | {"page": urls[0], "width": width}
                for t, width in views
                if (t, width) not in narrow
            ]
            seen = {(url, *view) for url in urls for view in views}
            shown = both if urls[0].endswith("README.md") else []
            return [*answers[0]], [*answers[1]], set(), shown, seen - unseen

        with (
            mock.patch.object(readme, "look_at_pages", look),
            mock.patch.object(readme, "file_at", lambda c, n: text.encode()),
            mock.patch.object(readme, "look_at_picture", lambda *a: ("", "")),
            mock.patch.object(readme, "look_at_parts", lambda urls: ([], [])),
            mock.patch("builtins.print") as said,
        ):
            self.assertEqual(readme.live(commit), 1)
            told = said.call_args[0][0].splitlines()
            # A page that never came has no missing pictures: it is not known.
            answers[1].append("cannot verify")
            unseen |= {(url, *view) for url in asked for view in views}
            self.assertEqual(readme.live(commit), readme.UNKNOWN)
            # One that goes at one width alone is named with that width.
            answers[1].clear()
            unseen -= {view for view in unseen if view[0].endswith("README.md")}
            for width in readme.WIDTHS:
                narrow[:] = [("dark", width)]
                self.assertEqual(readme.live(commit), 1)
                (only,) = said.call_args[0][0].splitlines()
                self.assertIn(f"hint in the dark theme at {width}", only)
        self.assertTrue(asked and all(f"/blob/{commit}/" in url for url in asked))
        self.assertEqual(len(told), 4 * (len(readme.PAGES) - 1))
        self.assertIn("does not show hint in the dark theme at 320", told[2])

    @unittest.skipUnless(sys.platform == "linux", "WSL has the browser, and needs it")
    def test_parts(self):
        """The browser says whether a link's part is there to be seen."""

        def look(urls, **more):
            return readme.look_at_parts(urls, reach=3, **more)

        there = ("old", "user-content-part", "made", "top", "caf%C3%A9")
        gone = ("part", "other", "field", "shape", "note", "hidden", "unused", "search")
        faults, unknown = look([f"{self.at}/#{n}" for n in there + gone])
        self.assertEqual(unknown, [])
        self.assertEqual(
            faults, [f"{self.at}/#{n} has no part of that name" for n in gone]
        )
        faults, unknown = look(["http://127.0.0.1:1/#a", self.at + "/busy#a"])
        self.assertEqual((faults, len(unknown)), ([], 2))
        # GitHub's script goes to its own names without their first word. Where it does not, the part is not reached.
        for path, reached in (
            ("/#part", False),
            ("/goes#far", True),
            ("/goes#none", False),
        ):
            faults, unknown = look([self.at + path], github="127.0.0.1")
            self.assertEqual((not faults, unknown), (reached, []), path)
        faults, _ = look([f"{self.at}/goes#far"])
        self.assertEqual(len(faults), 1)  # no other host has such names

    @unittest.skipUnless(sys.platform == "linux", "WSL has the browser, and needs it")
    def test_pages(self):
        good = self.pages([self.at + "/"])
        shown = {"src": self.at + "/good.png", "alt": "words", "page": self.at + "/"}
        views = list(itertools.product(("light", "dark"), readme.WIDTHS))
        both = [shown | {"scheme": scheme, "width": width} for scheme, width in views]
        seen = {(self.at + "/", *view) for view in views}
        self.assertEqual(good, ([], [], {self.at + "/"}, both, seen))
        # The picture that the browser takes, and not the one that the page falls back to.
        themed = self.pages([self.at + "/themed"])[3]
        self.assertEqual(
            {p["scheme"]: p["src"] for p in themed if p["alt"] == "two"},
            {"light": self.at + "/good.png", "dark": self.at + "/good.svg"},
        )
        # A page that talks to its server all the time is looked at once its pictures are there, far ones too.
        faults, unknown, _, there, _ = self.pages([self.at + "/talks"], patience=20)
        self.assertEqual((faults, unknown), ([], []))
        self.assertEqual({p["alt"] for p in there}, {"words", "far", "farther"})
        for path, words in (
            ("/broken", "did not load"),
            ("/silent", "has no words"),
            ("/wide", "wider"),
            ("/skips", "skips a step"),
            ("/none", "answers 404"),
            ("/error", "is 'Page not found: Good place'"),  # answers 200
            ("/moved", "leads to"),
            ("/home", "leads to"),  # to a page that is right, and another one
        ):
            faults, unknown, *_ = self.pages([self.at + path])
            self.assertTrue(faults and all(words in f for f in faults), (path, faults))
            self.assertEqual(unknown, [])
        # A page that nobody has named is not taken for one of this project.
        faults = readme.look_at_pages([self.at + "/"])[0]
        self.assertEqual(["is 'Good place'" in f for f in faults], [True] * 4)
        faults, unknown, *_ = self.pages([self.at + "/busy"])
        self.assertEqual((faults, len(unknown)), ([], 4))

    @unittest.skipUnless(sys.platform == "linux", "WSL has the browser, and needs it")
    def test_limits(self):
        """A page that sends without an end, is too large or never lets go is not known, and is left in time."""
        far = self.at.replace("127.0.0.1", "localhost")
        SHOWN["/framed"] = f'<iframe src="{far}/pours"></iframe>'
        self.addCleanup(SHOWN.pop, "/framed")
        looks = (
            self.pages,
            lambda urls, **more: readme.look_at_parts(
                [f"{u}#part" for u in urls], **more
            ),
        )
        for look in looks:
            for path, why in (
                ("/pours", "more than 3000000 bytes"),  # the page itself
                ("/large", "more than 3000000 bytes"),  # a picture in it
                ("/framed", "more than 3000000 bytes"),  # and a frame of another host
                ("/stalls", "no end after 4 s"),
                ("/spins", "no end after 4 s"),
                ("/later", "no end after 4 s"),
            ):
                start = time.monotonic()
                faults, unknown, *_ = look(
                    [self.at + path], limit=3_000_000, patience=4
                )
                took = time.monotonic() - start
                views = 4 if look is looks[0] else 1
                self.assertEqual((faults, len(unknown)), ([], views), path)
                for said in unknown:
                    self.assertIn(why, said)
                self.assertLess(took, 12 * views, path)

    def test_github(self):
        """GitHub as it is: it holds a page, takes a change whole, in part or not at all, and is asked again."""
        about = readme.ABOUT
        good = {"description": about["description"], "homepage": ""}
        good["topics"] = set(about["topics"])

        def github(page, takes=100, refuses=False, silent=()):
            asked = []

            def run(_, verb, where, *words):
                self.assertEqual(where, "rizonesoft/Sudoku")
                asked.append(verb)
                if len(asked) in silent and verb == "view":
                    raise subprocess.TimeoutExpired("gh", 60)
                if verb == "view":
                    told = {"description": page["description"]}
                    told["homepageUrl"] = page["homepage"]
                    told["repositoryTopics"] = [
                        {"name": t} for t in sorted(page["topics"])
                    ] or None
                    return SimpleNamespace(
                        returncode=0, stdout=json.dumps(told), stderr=""
                    )
                for what, value in list(zip(words[::2], words[1::2]))[:takes]:
                    if what == "--add-topic":
                        page["topics"].add(value)
                    elif what == "--remove-topic":
                        page["topics"].discard(value)
                    else:
                        page[what[2:]] = value
                if len(asked) in silent:
                    raise subprocess.TimeoutExpired("gh", 60)
                return SimpleNamespace(returncode=refuses, stdout="", stderr="no")

            return readme.github(run), asked

        def page(**other):
            return {**good, "topics": set(good["topics"]), **other}

        def topics(*names):
            return set(names)

        self.assertEqual(github(page()), (0, ["view"]))  # nothing to change
        for start in (
            page(description="old", topics=topics()),
            page(topics=topics("sudoku", "chess")),
            page(topics=good["topics"] | {"chess"}),
        ):
            self.assertEqual(github(start), (0, ["view", "edit", "view"]))
            self.assertEqual(start, good)
        # An address that this project has not set stays, and is no success.
        site = page(description="old", homepage="https://sudoku.impossibleos.co")
        self.assertEqual(github(site)[0], 1)
        self.assertEqual(site, page(homepage="https://sudoku.impossibleos.co"))
        with mock.patch.dict(about, homepage="https://b.example"):
            self.assertEqual(github(site)[0], 0)
        self.assertEqual(site, page(homepage="https://b.example"))
        # Taken in part, with and without a word, and finished by the next run.
        for refuses in (False, True):
            half = page(description="old", topics=topics("chess"))
            self.assertEqual(github(half, takes=3, refuses=refuses)[0], 1)
            self.assertNotEqual(half, good)
            self.assertEqual(github(half)[0], 0)
            self.assertEqual(half, good)
        self.assertEqual(github(page(description="old"), takes=0, refuses=True)[0], 1)
        # Without an answer it is not known, and nothing is changed blindly.
        self.assertEqual(github(page(), silent=(1,)), (readme.UNKNOWN, ["view"]))
        self.assertEqual(
            github(page(description="old"), silent=(3,))[0], readme.UNKNOWN
        )
        # The change was made and the answer to it was lost: that is read, told and right with the next run.
        lost = page(description="old")
        self.assertEqual(github(lost, silent=(2,)), (1, ["view", "edit", "view"]))
        self.assertEqual(github(lost), (0, ["view"]))
        half = page(description="old", topics=topics())
        self.assertEqual(github(half, takes=1, silent=(2,))[0], 1)
        self.assertEqual(github(half)[0], 0)
        self.assertEqual(half, good)


if __name__ == "__main__":
    unittest.main()
