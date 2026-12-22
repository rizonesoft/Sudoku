#!/usr/bin/env python3
"""Keep the README, the guides and the GitHub page true.

    python3 tools/readme.py             write the table of features from the roadmap
    python3 tools/readme.py --check     exit 1 when that table is old
    python3 tools/readme.py --live      look at the published pages and open every link they have
    python3 tools/readme.py --github    set description and topics of the GitHub page and read them back

--live exits 1 for a fault and 3 when something could not be reached, which proves nothing either way.
"""

import argparse
import io
import json
import re
import subprocess
import sys
import urllib.error
import urllib.request
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import unquote, urldefrag, urljoin, urlsplit
from xml.etree import ElementTree

ROOT = Path(__file__).resolve().parents[1]
README = ROOT / "README.md"
PAGES = (
    "README.md",
    *(f"docs/{n}.md" for n in ("playing", "files", "accessibility", "building")),
)
PUBLISHED = "https://github.com/rizonesoft/Sudoku/blob/main/"
UNKNOWN = 3

# What a player gets, and the sections that deliver it. The first is the one that puts it into the window.
FEATURES = (
    ("Play with mouse, touch, pen or keyboard", (15, 13, 14)),
    ("Notes, three colours, a digit that stays locked, undo and redo", (15, 6, 14)),
    ("Hints in three steps that say why", (16, 7)),
    ("Check for wrong digits, and clashes underlined as you go", (16, 13)),
    ("Fill in all notes, and start the puzzle again", (17,)),
    ("The puzzle, its steps and its time are kept when you close the window", (8,)),
    ("New puzzles at five levels, and a puzzle of the day", (18, 3, 4)),
    ("A puzzle of your own, from a newspaper", (19, 5)),
    ("Statistics, and help in the window", (20, 8)),
    ("Settings", (21,)),
    ("Screen readers", (23,)),
    ("Small windows, contrast themes and larger text", (24, 25)),
    ("A release to download", (26,)),
)
ABOUT = {
    "description": "Sudoku with a generator, a solver and hints that explain themselves, "
    "for Windows and Impossible OS.",
    "homepage": "",  # until the site answers, see section 31
    "topics": ["c23", "game", "impossible-os", "puzzle", "sudoku", "sudoku-generator"]
    + ["sudoku-solver", "win32", "windows"],
}


def verified(root=ROOT):
    """The sections that the roadmap calls done."""
    text = (root / "todo/01-sudoku/TODO-01-sudoku.md").read_text(encoding="utf-8")
    return {
        int(n)
        for n in re.findall(r"^\| \d+ \| §(\d+) \|.*\| \[x\] \|$", text, re.MULTILINE)
    }


def table(done):
    rows = ["| What | State |", "| ---- | ----- |"]
    for what, sections in FEATURES:
        state = "Works" if done.issuperset(sections) else "Not yet"
        source = ", ".join(f"§{n}" for n in sorted(sections))
        rows.append(f"| {what} | {state} <!-- D01 T01 {source} --> |")
    return "\n".join(rows)


def written(text, done):
    """The README with the table for these sections."""
    start, end = "<!-- features -->\n", "<!-- /features -->"
    head, rest = text.split(start)
    return head + start + "\n" + table(done) + "\n\n" + end + rest.split(end)[1]


def fetch(url):
    """Status, type and body, with a status of None for a server that cannot be reached."""
    request = urllib.request.Request(
        url, headers={"User-Agent": "Mozilla/5.0 (link check)"}
    )
    try:
        with urllib.request.urlopen(request, timeout=30) as answer:
            return answer.status, answer.headers.get_content_type(), answer.read()
    except urllib.error.HTTPError as error:
        with error:
            return error.code, "", b""
    except OSError:
        return None, "", b""


def is_picture(kind, body):
    """Whether the bytes are a whole picture, whatever the server calls them."""
    if kind == "image/svg+xml":
        try:
            return ElementTree.fromstring(body).tag.endswith("}svg")
        except ElementTree.ParseError:
            return False
    from PIL import Image

    try:
        with Image.open(io.BytesIO(body)) as image:
            image.load()
    except (OSError, SyntaxError, ValueError):
        return False
    return kind.startswith("image/")


class Places(HTMLParser):
    """The parts of a page that a browser goes to: any id, and the name of an old anchor."""

    def __init__(self):
        super().__init__()
        self.names, self.inert, self.data = set(), 0, False

    @classmethod
    def of(cls, text):
        page = cls()
        page.feed(text)
        page.close()
        return page.names

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        self.inert += tag == "template"
        self.data = tag == "script" and attrs.get("type") == "application/json"
        if not self.inert:
            self.names |= {attrs.get("id"), attrs.get("name") if tag == "a" else None}
            self.names -= {None, ""}

    def handle_endtag(self, tag):
        self.inert -= tag == "template" and self.inert > 0
        self.data = False

    def handle_data(self, data):
        """GitHub sends the text of a file as HTML within JSON, which its script puts on the page."""
        if not self.data:
            return
        try:
            left = [json.loads(data)]
        except ValueError:
            return
        while left:
            value = left.pop()
            if isinstance(value, (dict, list)):
                left += value.values() if isinstance(value, dict) else value
            elif isinstance(value, str) and "<" in value:
                self.names |= Places.of(value)


def look_at_link(url, picture, get=fetch):
    """(fault, unknown) for one address."""
    page, part = urldefrag(url)
    status, kind, body = get(page)
    if status is None or status == 429 or status >= 500:
        return "", f"cannot verify {url}: {status or 'no answer'}"
    if status >= 400:
        return f"{url} answers {status}", ""
    if picture and not is_picture(kind, body):
        return f"{url} is no picture", ""
    if part:
        names = Places.of(body.decode("utf-8", "replace"))
        if urlsplit(page).hostname == "github.com":  # whose script goes to these too
            names |= {n.removeprefix("user-content-") for n in names}
        if unquote(part) not in names | {"top"}:
            return f"{url} has no part of that name", ""
    return "", ""


LOOK = """article => {
    const faults = [], room = article.clientWidth + 1;
    if (document.documentElement.scrollWidth > innerWidth + 1) faults.push('the page is wider than the window');
    for (const e of article.querySelectorAll('h1,h2,h3,p,li,pre,table,img'))
        if (e.offsetWidth > room) faults.push(e.tagName + ' is wider than the page');
    for (const i of article.querySelectorAll('img')) {
        if (!i.naturalWidth) faults.push('a picture did not load: ' + i.src);
        if (!i.alt.trim()) faults.push('a picture has no words: ' + i.src);
    }
    let last = 0;
    for (const h of article.querySelectorAll('h1,h2,h3,h4')) {
        const level = +h.tagName[1];
        if (level > last + 1) faults.push('a heading skips a step: ' + h.textContent);
        last = level;
    }
    const get = (list, name) => [...article.querySelectorAll(list)].map(e => e[name]).filter(u => u.startsWith('http'));
    return {faults, links: get('a[href]', 'href'), pictures: get('img', 'src')};
}"""


def look_at_pages(urls, article="article.markdown-body"):
    """Faults, what could not be seen, links and pictures of pages in both themes, narrow and wide."""
    from playwright.sync_api import Error, sync_playwright

    faults, unknown, links, pictures = [], [], set(), set()
    with sync_playwright() as play:
        browser = play.chromium.launch()
        for url in urls:
            for scheme in ("light", "dark"):
                for width in (320, 1280):
                    page = browser.new_page(
                        color_scheme=scheme, viewport={"width": width, "height": 900}
                    )
                    where = f"{url} ({scheme}, {width})"
                    try:
                        answer = page.goto(url, timeout=60000)
                        if answer.status >= 500 or answer.status == 429:
                            unknown.append(f"cannot verify {where}: {answer.status}")
                            continue
                        if answer.status >= 400:
                            faults.append(f"{where}: answers {answer.status}")
                            continue
                        body = page.locator(article).first
                        body.wait_for(timeout=30000)
                        page.mouse.wheel(
                            0, 20000
                        )  # pictures below the window load when they are near
                        page.wait_for_load_state("networkidle", timeout=30000)
                        seen = body.evaluate(LOOK)
                    except Error as error:
                        unknown.append(
                            f"cannot verify {where}: {str(error).splitlines()[0]}"
                        )
                        continue
                    finally:
                        page.close()
                    faults += [f"{where}: {fault}" for fault in seen["faults"]]
                    links |= set(seen["links"])
                    pictures |= set(seen["pictures"])
        browser.close()
    return faults, unknown, links, pictures


def live():
    faults, unknown, links, pictures = look_at_pages(
        [urljoin(PUBLISHED, p) for p in PAGES]
    )
    for url in sorted(links | pictures):
        fault, unsure = look_at_link(url, url in pictures)
        faults += [fault] if fault else []
        unknown += [unsure] if unsure else []
    print(
        "\n".join(faults + unknown)
        or f"{len(PAGES)} pages and {len(links | pictures)} links"
    )
    return 1 if faults else UNKNOWN if unknown else 0


def gh(*arguments):
    return subprocess.run(
        ["gh", *arguments],
        check=False,
        cwd=ROOT,
        capture_output=True,
        text=True,
        timeout=60,
    )


def github(run=gh):
    """Set the page and read it back. What GitHub refuses or keeps otherwise is told by name."""
    set_to = ["--description", ABOUT["description"], "--homepage", ABOUT["homepage"]]
    for topic in ABOUT["topics"]:
        set_to += ["--add-topic", topic]
    wrong = []
    edit = run("repo", "edit", *set_to)
    if edit.returncode:
        wrong.append(f"GitHub refused the change: {edit.stderr.strip()}")
    read = run("repo", "view", "--json", "description,homepageUrl,repositoryTopics")
    if read.returncode:
        print(
            "\n".join([*wrong, f"cannot verify the GitHub page: {read.stderr.strip()}"])
        )
        return 1 if wrong else UNKNOWN
    page = json.loads(read.stdout)
    found = {
        "description": page["description"],
        "homepage": page["homepageUrl"] or "",
        "topics": sorted(t["name"] for t in page["repositoryTopics"] or []),
    }
    wrong += [f"{k} is {found[k]!r}" for k in ABOUT if found[k] != ABOUT[k]]
    print(
        "\n".join(wrong)
        or "the GitHub page has description and topics, and no address yet"
    )
    return 1 if wrong else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    group = parser.add_mutually_exclusive_group()
    for name in ("check", "live", "github"):
        group.add_argument(f"--{name}", action="store_true")
    options = parser.parse_args()
    if options.live:
        return live()
    if options.github:
        return github()
    text = README.read_text(encoding="utf-8")
    want = written(text, verified())
    if options.check:
        print("the table is current" if text == want else "run python3 tools/readme.py")
        return int(text != want)
    if text != want:
        part = README.with_suffix(".part")
        part.write_text(want, encoding="utf-8")
        part.replace(README)
    return 0


if __name__ == "__main__":
    sys.exit(main())
