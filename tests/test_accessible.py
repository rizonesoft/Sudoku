"""What a screen reader is given: the 14 states of the design, the tree and its changes, and the released program."""

import json
import os
import subprocess
import sys
import tempfile
import unittest
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.windows_test import capture_root, needs_windows, run_windows

BUILD = Path(os.environ.get("IMPOSSIBLE_BUILD", ROOT / "build/linux"))
LAYOUT = json.loads((ROOT / "design/layout.json").read_text(encoding="utf-8"))

MENU, TEXT, WINDOW = 10, 21, 33  # IM_ROLE_MENU, IM_ROLE_TEXT and IM_ROLE_WINDOW
# Parts that the drawing names in its own words: those that are an element by another name, those that hold others,
# and those that say nothing by themselves.
FRAME = {"win": "Sudoku", "btn": "App theme"}
HOLDERS = {"win", "dlg", "fly", "Sudoku grid"}
SILENT = {"symbol", "card", "smoke", "bar", "i", "msg", "top", "veil"}
# What an element says for a drawn mark, a place or a pair of numbers without words of their own.
SPOKEN = {
    "colours-and-lock": {"orange", "green", "violet"},
    "clash": {"clashes"},
    "statistics": {"best", "average", "and"},
}
MENUS = {"difficulty-menu": "Difficulty", "more-menu": "More"}


def near(a, b):
    return all(abs(x - y) <= 1 for x, y in zip(a, b, strict=True))


def within(inner, outer):
    return (
        inner[0] >= outer[0] - 1
        and inner[1] >= outer[1] - 1
        and inner[0] + inner[2] <= outer[0] + outer[2] + 1
        and inner[1] + inner[3] <= outer[1] + outer[3] + 1
    )


def words(text):
    return [w.strip(".,·") for w in text.split() if w.strip(".,·")]


def spoken(element):
    return " ".join(element[k] for k in ("name", "value", "help", "shortcut"))


def compare(state, elements):
    """Everything in which the elements of a state are not those of its drawing."""
    items = LAYOUT[state]["items"]
    names = [i["name"] for i in items]
    # A menu or a dialog lies over the page, and its parts are compared with its own drawing.
    over = next(
        (n for n, name in enumerate(names) if name in ("smoke", "fly")), len(items)
    )
    first = next(
        (n for n, e in enumerate(elements) if n and e["role"] in (WINDOW, MENU)),
        len(elements),
    )
    page, covered = items[:over], []
    if "veil" in names:  # What a pause covers must not be told.
        veil = names.index("veil")
        covered = [
            i for i in page[:veil] if i["name"].startswith("Row ") and i["box"][1] < 494
        ]
        inside = [
            i for i in page[:veil] if any(within(i["box"], c["box"]) for c in covered)
        ]
        page = [i for i in page if i not in inside]
    wrong = [
        f"{c['name']} is told during a pause"
        for c in covered
        if any(near(e["box"], c["box"]) for e in elements)
    ]
    wrong += layer(state, page, elements[:first])
    return wrong + layer(state, items[over:], elements[first:])


def layer(state, items, elements):
    wrong = []
    texts = [i for i in items if i.get("text")]
    cards = [i["box"] for i in items if i["name"] == "card"]
    buttons = [
        i["box"]
        for i in items
        if not i.get("text") and i["name"] not in SILENT | HOLDERS
    ]

    def place(element):
        """Where an element's words are drawn: a card of Settings is its switch or its button."""
        return next((c for c in cards if within(element["box"], c)), element["box"])

    def named(item):
        """The name of the element that this drawn part is, None if it is only a part of one."""
        name = item["name"]
        if name in SILENT or (
            item.get("text") and any(within(item["box"], b) for b in buttons)
        ):
            return None
        if name == "dlg":
            return texts[0]["text"]
        if name in ("button", "lock"):
            inside = [t["text"] for t in texts if within(t["box"], item["box"])]
            return (
                inside[0]
                if state in MENUS and item["box"][3] == 32
                else ", ".join(inside)
            )
        if state == "own-puzzle" and name.startswith("Row "):
            return name.removesuffix(
                ", fixed"
            )  # The player's own numbers can still be changed.
        return MENUS[state] if name == "fly" else FRAME.get(name, name)

    used = set()
    for item in items:
        if not (name := named(item)):
            continue
        found = [
            k
            for k, e in enumerate(elements)
            if near(e["box"], item["box"])
            and (
                e["name"] == name
                or (
                    name.startswith("Row ")
                    and e["name"] in [f"{name}, {w}" for w in SPOKEN.get(state, ())]
                )
            )
        ]
        if len(found) == 1:
            used.add(found[0])
        elif found or not item.get("text"):  # A text can also be a part of a line.
            wrong.append(f"{len(found)} elements for {name} at {item['box']}")
    # Each word that is drawn is said by an element there, and an element says no other word.
    for text in texts:
        if text["name"] == "Sudoku" and text["box"][1] < 32:
            continue  # The window's own name.
        x, y, wide, high = text["box"]
        middle = [x + wide / 2, y + high / 2, 0, 0]
        hosts = [
            e
            for e in elements
            if e["role"] not in (WINDOW, MENU) and within(middle, place(e))
        ]
        hosts.sort(key=lambda e: place(e)[2] * place(e)[3])
        lines = [
            e
            for e in elements
            if e["role"] == TEXT and within(e["box"][:2] + [0, 0], [x, y, wide, high])
        ]
        said = [w for e in hosts[:1] + lines for w in words(spoken(e))]
        wrong += [
            f"nothing says {w} of {text['text']}"
            for w in words(text["text"])
            if w not in said
        ]
    for k, e in enumerate(elements):
        if e in elements[:k]:
            wrong.append(f"{e['name']} is there twice")
        if k in used:
            continue
        there = [
            t for t in texts if within(t["box"], e["box"]) or within(e["box"], t["box"])
        ]
        if not there or e["role"] != TEXT:
            wrong.append(f"nothing is drawn for {e['name']} at {e['box']}")
            continue
        allowed = {w for t in there for w in words(t["text"])} | SPOKEN.get(
            state, set()
        )
        wrong += [
            f"{w} of {e['name']} is not drawn"
            for w in words(e["name"])
            if w not in allowed
        ]
    return wrong


@needs_windows
class Accessible(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        run = subprocess.run(
            [BUILD / "Sudoku-capture.exe", "--accessible"],
            capture_output=True,
            timeout=60,
            check=True,
        )
        cls.states = defaultdict(list)
        for line in run.stdout.decode("utf-8").splitlines():
            row = json.loads(line)
            cls.states[row["state"]].append(row)

    def test_every_state(self):
        self.assertEqual(set(self.states), set(LAYOUT))
        self.assertEqual(len(LAYOUT), 14)
        for state, elements in self.states.items():
            with self.subTest(state=state):
                self.assertEqual(compare(state, elements), [])

    def test_a_wrong_list_is_found(self):
        """The comparison fails for one thing left out, added, renamed or moved, in each state."""
        for state, elements in self.states.items():
            for k, e in enumerate(elements):
                if e["name"].startswith("Row ") and k % 10:
                    continue  # some of the 81 squares are enough
                for wrong in (
                    elements[:k] + elements[k + 1 :],
                    [*elements[: k + 1], e, *elements[k + 1 :]],
                    [
                        *elements[:k],
                        {**e, "name": e["name"] + " more"},
                        *elements[k + 1 :],
                    ],
                    [
                        *elements[:k],
                        {**e, "box": [e["box"][0] + 3, *e["box"][1:]]},
                        *elements[k + 1 :],
                    ],
                ):
                    self.assertTrue(
                        compare(state, wrong),
                        (state, e["name"], len(wrong) - len(elements)),
                    )

    def test_the_tree(self):
        """Its changes, its actions and what is said, in a folder of its own on a Windows drive."""
        with tempfile.TemporaryDirectory(dir=capture_root()) as folder:
            where = folder
            if os.name != "nt":
                where = subprocess.check_output(
                    ["wslpath", "-w", folder], text=True
                ).strip()
            run = run_windows(
                [BUILD / "accessible-tests.exe", where],
                capture_output=True,
                text=True,
                timeout=300,
            )
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)


if __name__ == "__main__":
    unittest.main()
