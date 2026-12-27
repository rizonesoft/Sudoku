#!/usr/bin/env python3
"""Keep the README, the guides and the GitHub page true.

    python3 tools/readme.py             write the table of features from the roadmap
    python3 tools/readme.py --check     exit 1 when that table is old
    python3 tools/readme.py --live      look at the pages of the last commit on GitHub and open every link they have
    python3 tools/readme.py --github    set description and topics of the GitHub page and read them back

--live exits 1 for a fault and 3 when something could not be reached, which proves nothing either way.
"""

import argparse
import http.client
import io
import itertools
import json
import re
import subprocess
import sys
import threading
import time
import urllib.error
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from urllib.parse import urldefrag
from xml.etree import ElementTree

ROOT = Path(__file__).resolve().parents[1]
README = ROOT / "README.md"
PAGES = (
    "README.md",
    *(f"docs/guide/{n}.md" for n in ("playing", "files", "accessibility", "building")),
)
PAGE = json.loads((ROOT / "app.json").read_text(encoding="utf-8"))["page"]
HERE, SITE = PAGE["repository"], PAGE["address"]
OWN = "/".join(HERE.split("/")[-2:])  # and no other, whatever copy of it this runs in
UNKNOWN = 3
WORKERS = 2  # each may have a browser, and other projects work on this PC too
# What each picture shows, for a reader who does not see it: every page that has the picture says this of it.
WORDS = {
    **{shot["name"]: shot["alt"] for shot in PAGE["screenshots"]},
    "banner": f"Sudoku: {PAGE['line']}",
}
# The section whose work each picture shows.
SCENES = {"playing": 15, "colours-and-lock": 15, "hint": 16}
THEMES = ("light", "dark")
# What stands at each place outside: its whole title and no pattern of it, so that an error page, a sign-in page or another
# place is seen, whatever part of the title it keeps. When an owner words a title anew, the check names the new one.
PLACES = {
    f"{HERE}/actions/workflows/build.yml": "Build · GitHub",
    "https://github.com/rizonesoft/ImpossibleSDK": "GitHub - rizonesoft/ImpossibleSDK: The small C kit "
    "for Windows programs that Impossible OS will run too: one list of functions, Windows 11 controls in portable C "
    "· GitHub",
    "https://github.com/rizonesoft/impossible-os": "GitHub - rizonesoft/impossible-os: A 64-bit operating system "
    "built from scratch for modern x86-64 hardware: UEFI boot, a compositing desktop, and a native Win32 API. "
    "· GitHub",
    "https://impossibleos.co/": "Impossible OS: A Modern Operating System with Native Win32 & Linux Compatibility",
    "https://sdk.impossibleos.co/": "Impossible SDK: A small C kit for Windows programs that Impossible OS will run too.",
    "https://brand.impossibleos.co/": "Impossible Brand: the art of Impossible OS",
    "https://icons.impossibleos.co/": "Impossible Icons: colour icons drawn for every size",
    "https://cursors.impossibleos.co/": "Impossible Cursors: pointers for Windows, Mac and Linux to try live",
    "https://wallpapers.impossibleos.co/": "Impossible Wallpapers: desktop backgrounds in pairs, for day and night",
    "https://sounds.impossibleos.co/": "Impossible Sounds: the system sounds of Impossible OS",
    "https://fonts.impossibleos.co/": "Impossible OS fonts",
    SITE: "Sudoku for Windows",
    "https://iodine.impossibleos.co/": "Impossible Iodine: the symbols of Impossible OS",
    "https://github.com/rizonesoft/ImpossibleSDK/blob/main/abi/tiers.json": "ImpossibleSDK/abi/tiers.json at main "
    "· rizonesoft/ImpossibleSDK · GitHub",
}
# All that each badge may say, by its words on the page. The first tells how the last run went.
BADGES = {
    "Build": tuple(f"Build - {s}" for s in ("passing", "failing", "no status")),
    "License: GPL-3.0-only": ("license: GPL-3.0-only",),
    "Windows x64": ("Windows: x64",),
    "For Impossible OS": ("for: Impossible OS",),
}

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
    ("A release to download", (26, 27)),
)
ABOUT = {
    "description": PAGE["line"],
    "homepage": SITE,
    "topics": sorted(PAGE["topics"]),
}


def verified(root=ROOT):
    """The sections that the roadmap calls done."""
    text = (root / "todo/01-sudoku/TODO-01-sudoku.md").read_text(encoding="utf-8")
    return {
        int(n)
        for n in re.findall(r"^\| \d+ \| §(\d+) \|.*\| \[x\] \|$", text, re.MULTILINE)
    }


def built(root=ROOT):
    """Those and the section that is in review: all its steps are ticked, and its stamp is still to come.
    The program and its guide change together, and the guide says so; the README waits for the stamp."""
    text = (root / "todo/01-sudoku/TODO-01-sudoku.md").read_text(encoding="utf-8")
    parts = re.split(r"^## (\d+)\. .*\n", text, flags=re.MULTILINE)[1:]
    found = set()
    for number, body in zip(parts[::2], parts[1::2], strict=True):
        steps = re.findall(r"^- \[(.)\] (?!Commit:)", body, re.MULTILINE)
        if steps and set(steps) == {"x"}:
            found.add(int(number))
    return found | verified(root)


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


def in_review(text, done, ready, names):
    """A guide with a line that says which of its sections still wait for their reviews, or without one."""
    text = re.sub(
        r"<!-- review -->\n.*?<!-- /review -->\n\n", "", text, flags=re.DOTALL
    )
    told = {
        int(n)
        for part in re.findall(r"^<!-- D01 T01 (.*?) -->$", text, re.MULTILINE)
        for n in re.findall(r"\d+", part)
    }
    if not (waiting := sorted(told & (ready - done))):
        return text
    line = f"In review: {'; '.join(names[n] for n in waiting)}. The program on `main` does it, and its last checks still run."
    title, rest = text.split("\n\n", 1)
    return f"{title}\n\n<!-- review -->\n{line}\n<!-- /review -->\n\n{rest}"


def titles(root=ROOT):
    text = (root / "todo/01-sudoku/TODO-01-sudoku.md").read_text(encoding="utf-8")
    return {
        int(n): name for n, name in re.findall(r"^## (\d+)\. (.*)$", text, re.MULTILINE)
    }


def pages_now(root=ROOT):
    """Each page as the roadmap has it now."""
    done, ready, names = verified(root), built(root), titles(root)
    now = {name: (root / name).read_text(encoding="utf-8") for name in PAGES}
    return {
        name: written(text, done)
        if name == "README.md"
        else in_review(text, done, ready, names)
        for name, text in now.items()
    }


def fetch(url, limit=20_000_000, patience=60):
    """Status, type, body and the address it came from. Without a whole answer in time the status is None and the type says why."""
    request = urllib.request.Request(
        url, headers={"User-Agent": "Mozilla/5.0 (link check)"}
    )
    got = [None, f"no answer in {patience} s", b"", url]

    def ask():
        try:
            with urllib.request.urlopen(request, timeout=min(30, patience)) as answer:
                kind, body = answer.headers.get_content_type(), answer.read(limit + 1)
                if len(body) > limit:
                    got[:3] = None, f"more than {limit} bytes", b""
                elif answer.length:  # it said how much would come
                    got[:3] = None, f"{answer.length} bytes missing", b""
                else:
                    got[:] = answer.status, kind, body, answer.url
        except urllib.error.HTTPError as error:
            with error:
                got[:3] = error.code, "", b""
        except (OSError, http.client.HTTPException, ValueError):
            got[:3] = None, "no answer", b""

    asking = threading.Thread(target=ask, daemon=True)  # a slow one ends with this run
    asking.start()
    asking.join(patience)
    return tuple(got)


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


ERROR = re.compile(r"\b(not found|error|unavailable|40\d|50\d)\b", re.IGNORECASE)


def title_in(browser, body, patience=30000):
    """The title of a page as a browser shows it: nobody else knows what it makes of the text. Nothing else is fetched."""
    page = browser.new_page()
    try:
        whole = {"content_type": "text/html; charset=utf-8", "body": body}
        page.route("**/*", lambda route: route.abort())
        page.route("http://page.invalid/", lambda route: route.fulfill(**whole))
        page.goto("http://page.invalid/", timeout=patience)
        # A page that is busy for ever has no title that anybody sees.
        title = page.wait_for_function(
            "() => ({said: document.title})", timeout=patience
        )
        return title.json_value()["said"]
    finally:
        page.close()


def title_of(body):
    from playwright.sync_api import sync_playwright

    with sync_playwright() as play:
        browser = play.chromium.launch()
        try:
            return title_in(browser, body)
        finally:
            browser.close()


def badge_says(body):
    """The title of the drawing itself, and the words that it shows, where it has any as text."""
    svg = "{http://www.w3.org/2000/svg}"
    try:
        root = ElementTree.fromstring(body)
    except ElementTree.ParseError:
        return "", set()
    shows = {" ".join("".join(e.itertext()).split()) for e in root.iter(f"{svg}text")}
    return (root.findtext(f"{svg}title") or "").strip(), shows - {""}


def meant(url):
    """The title of a page of this project: its file and its commit."""
    file = re.fullmatch(re.escape(HERE) + r"/blob/([0-9a-f]{40})/([\w./-]+)", url)
    return file and f"Sudoku/{file[2]} at {file[1]} · rizonesoft/Sudoku · GitHub"


def look_at_link(url, get=fetch, places=PLACES, read=title_of):
    """(fault, unknown) for one address, which has to be the place that is meant and lead nowhere else."""
    url = urldefrag(url)[0]
    want = places.get(url) or meant(url)
    if not want:
        return f"nobody has said what {url} is", ""
    status, kind, body, at = get(url)
    if status is None or status == 429 or status >= 500:
        return "", f"cannot verify {url}: {status or kind}"
    if status >= 400:
        return f"{url} answers {status}", ""
    if at != url:
        return f"{url} leads to {at}", ""
    if kind != "text/html":
        return f"{url} is {kind!r}", ""
    from playwright.sync_api import Error

    try:
        title = read(body)
    except Error as error:  # a browser that does not start or a page that never ends: not looked at, so not known
        return "", f"cannot verify {url}: {str(error).splitlines()[0]}"
    if title != want or ERROR.search(title):
        return f"{url} is {title!r}", ""
    return "", ""


def look_at_picture(shown, commit, get=fetch, held=None):
    """(fault, unknown) for a picture as the browser took it, in the theme in which it took it."""
    url, words, scheme = shown["src"], shown["alt"], shown["scheme"]
    status, kind, body, _ = get(url)
    if status is None or status == 429 or status >= 500:
        return "", f"cannot verify {url}: {status or kind}"
    if status >= 400:
        return f"{url} answers {status}", ""
    if not is_picture(kind, body):
        return f"{url} is no picture", ""
    if words in BADGES:
        said, shows = badge_says(body)
        wrong = said not in BADGES[words] or not shows <= set(re.split(": | - ", said))
        return f"the badge {words!r} says {said!r} {sorted(shows)}" if wrong else "", ""
    name = re.search(
        r"/((?:docs/screenshots|identity)/([\w-]+)-(light|dark)\.png)", url
    )
    if not name or name[3] != scheme:
        return f"{url} is shown in the {scheme} theme", ""
    if WORDS.get(name[2]) != words:
        return f"{url} has the words {words!r}", ""
    if body != (held or file_at)(commit, name[1]):
        return f"{url} is not the picture of {commit[:7]}", ""
    return "", ""


def file_at(commit, name):
    return subprocess.run(
        ["git", "show", f"{commit}:{name}"], check=True, cwd=ROOT, capture_output=True
    ).stdout


# Whether the browser went to the part that the address names. GitHub gives its parts a first word of their own and
# goes there by a script, so that part has to stand in the window, which is too low to show it by chance.
PART = """github => {
    const name = decodeURIComponent(location.hash.slice(1));
    if (name.toLowerCase() === 'top') return true;
    const target = document.querySelector(':target');
    if (target) return target.getClientRects().length > 0;
    const own = location.hostname === github && document.getElementById('user-content-' + name);
    if (!own || !own.getClientRects().length || !scrollY) return false;
    const {top, bottom} = own.getBoundingClientRect();
    return bottom > 0 && top < innerHeight;
}"""


class Unseen(Exception):
    """A page that has no end, or is larger than any that is meant."""


class Watched:
    """A page in the browser, with a limit for all that it loads and for its whole time."""

    def __init__(self, browser, limit=100_000_000, patience=90, **view):
        self.page = browser.new_page(**view)
        self.limit, self.patience, self.size = limit, patience, 0
        self.end, self.request = time.monotonic() + patience, None
        network = self.page.context.new_cdp_session(self.page)
        network.on("Network.dataReceived", self.count)
        network.send("Network.enable")

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.page.close()

    def count(self, event):
        self.size += event["dataLength"]

    def left(self):
        """What is left of its time, in ms, while it has not used up its limits."""
        left = self.end - time.monotonic()
        if self.request and self.request.failure:
            raise Unseen(f"not a whole answer: {self.request.failure}")
        if self.size > self.limit:
            raise Unseen(f"more than {self.limit} bytes")
        if left <= 0:
            raise Unseen(f"no end after {self.patience} s")
        return left * 1000

    def wait(self, what, *words, patience=None, **more):
        """Wait in short steps, since the limits are looked at between them."""
        from playwright.sync_api import TimeoutError

        end = time.monotonic() + patience if patience else self.end
        while True:
            left = min(self.left(), 250)
            try:
                done = what(*words, timeout=left, **more)
                self.left()
                return done
            except TimeoutError:
                if patience and time.monotonic() > end:
                    raise

    def go(self, url):
        answer = self.page.goto(url, wait_until="commit", timeout=self.left())
        self.request = answer.request
        if answer.status < 400:
            self.wait(self.page.wait_for_load_state, "load")
        return answer.status

    def title(self):
        # Asked for in a way that ends, where a script of the page never lets go.
        said = self.wait(self.page.wait_for_function, "() => ({said: document.title})")
        return said.json_value()["said"]


def look_at_parts(urls, github="github.com", reach=45, **limits):
    """Faults and what could not be seen, for the addresses that name a part of a page."""
    from playwright.sync_api import Error, TimeoutError, sync_playwright

    faults, unknown = [], []
    with sync_playwright() as play:
        browser = play.chromium.launch()
        for url in urls:
            view = {"viewport": {"width": 1280, "height": 300}}
            try:
                with Watched(browser, **limits, **view) as seen:
                    status = seen.go(url)
                    if status >= 400:
                        unknown.append(f"cannot verify {url}: {status}")
                        continue
                    try:  # a page's own script may take its time on a busy PC
                        seen.wait(
                            seen.page.wait_for_function,
                            PART,
                            arg=github,
                            patience=reach,
                        )
                    except TimeoutError:
                        faults.append(f"{url} has no part of that name")
            except (Error, Unseen) as error:
                unknown.append(f"cannot verify {url}: {str(error).splitlines()[0]}")
        browser.close()
    return faults, unknown


LOOK = """article => {
    const faults = [], room = article.clientWidth + 1;
    if (document.documentElement.scrollWidth > innerWidth + 1) faults.push('the page is wider than the window');
    for (const e of article.querySelectorAll('h1,h2,h3,p,li,pre,table,img'))
        if (e.offsetWidth > room) faults.push(e.tagName + ' is wider than the page');
    for (const i of article.querySelectorAll('img')) {
        if (!i.naturalWidth) faults.push('a picture did not load: ' + i.src);
        if (!i.alt.trim()) faults.push('a picture has no words: ' + i.src);
    }
    let last = 1;  // the banner is the title of the README
    for (const h of article.querySelectorAll('h1,h2,h3,h4')) {
        const level = +h.tagName[1];
        if (level > last + 1) faults.push('a heading skips a step: ' + h.textContent);
        last = level;
    }
    // GitHub gives each heading a link to itself, of the class "anchor", which nobody here wrote.
    return {faults, links: [...article.querySelectorAll('a[href]:not(.anchor)')].map(e => e.href).filter(u => u.startsWith('http')),
        pictures: [...article.querySelectorAll('img')].map(e => ({src: e.currentSrc, alt: e.alt}))};
}"""


# Each picture has loaded or failed. One below the window may not load before it is near, so the next is brought there.
ARRIVED = """article => [...article.querySelectorAll('img')].every(i => {
    if (!i.complete) i.scrollIntoView();
    return i.complete;
})"""
WIDTHS = (320, 1280)


def look_at_pages(urls, article="article.markdown-body", title=meant, **limits):
    """Faults, what could not be seen, links, pictures, and (page, theme, width) of what was seen."""
    from playwright.sync_api import Error, sync_playwright

    faults, unknown, links, pictures, seen = [], [], set(), [], set()
    with sync_playwright() as play:
        browser = play.chromium.launch()
        for url, scheme, width in itertools.product(urls, ("light", "dark"), WIDTHS):
            where = f"{url} ({scheme}, {width})"
            view = {"color_scheme": scheme, "viewport": {"width": width, "height": 900}}
            try:
                with Watched(browser, **limits, **view) as looked:
                    page = looked.page
                    status = looked.go(url)
                    if status >= 500 or status == 429:
                        unknown.append(f"cannot verify {where}: {status}")
                        continue
                    if status >= 400:
                        faults.append(f"{where}: answers {status}")
                        continue
                    if page.url != url:
                        faults.append(f"{where} leads to {page.url}")
                        continue
                    if (said := looked.title()) != title(url):
                        faults.append(f"{where} is {said!r}")
                        continue
                    body = page.locator(article).first
                    looked.wait(body.wait_for)
                    body = looked.wait(body.element_handle)
                    looked.wait(page.wait_for_function, ARRIVED, arg=body)
                    # This has a limit too, where a script of the page never lets go.
                    page_has = looked.wait(page.wait_for_function, LOOK, arg=body)
                    page_has = page_has.json_value()
            except (Error, Unseen) as error:
                unknown.append(f"cannot verify {where}: {str(error).splitlines()[0]}")
                continue
            seen.add((url, scheme, width))
            faults += [f"{where}: {fault}" for fault in page_has["faults"]]
            links |= set(page_has["links"])
            for picture in page_has["pictures"]:
                picture |= {"scheme": scheme, "page": url, "width": width}
                if picture not in pictures:
                    pictures.append(picture)
        browser.close()
    return faults, unknown, links, pictures, seen


def missing_scenes(url, text, pictures, seen):
    """The pictures in the text of a page that its reader does not get, by theme and width."""
    scenes = set(re.findall(r'<img [^>]*src="\S*/([\w-]+)-light\.png"', text))
    got = {
        (
            p["page"],
            p["scheme"],
            p["width"],
            re.sub(r"^.*/|-(light|dark)\.png.*$", "", p["src"]),
        )
        for p in pictures
    }
    return [
        f"{url} does not show {scene} in the {scheme} theme at {width}"
        for scene, scheme, width in itertools.product(
            sorted(scenes), ("light", "dark"), WIDTHS
        )
        if (url, scheme, width) in seen and (url, scheme, width, scene) not in got
    ]


def live(commit=None):
    """Each page at this very commit: a push in between changes nothing, and one that is not there answers 404."""
    commit = commit or gitted("rev-parse", "HEAD")
    pages = {f"{HERE}/blob/{commit}/{p}": p for p in PAGES}
    faults, unknown, links, pictures, seen = [], [], set(), [], set()
    with ThreadPoolExecutor(WORKERS) as pool:
        for got in pool.map(look_at_pages, [[url] for url in pages]):
            faults, unknown = faults + got[0], unknown + got[1]
            links, pictures, seen = links | got[2], pictures + got[3], seen | got[4]
    for url, page in pages.items():
        faults += missing_scenes(
            url, file_at(commit, page).decode("utf-8"), pictures, seen
        )
    # Each address once, however many parts or pages name it.
    with ThreadPoolExecutor(WORKERS) as pool:
        views = {(p["src"], p["alt"], p["scheme"]): p for p in pictures}.values()
        looked = [
            *pool.map(look_at_link, sorted({urldefrag(url)[0] for url in links})),
            *pool.map(lambda shown: look_at_picture(shown, commit), views),
        ]
    faults += [fault for fault, _ in looked if fault]
    unknown += [unsure for _, unsure in looked if unsure]
    parts = sorted(u for u in links if urldefrag(u)[1])
    shares = [parts[n::WORKERS] for n in range(WORKERS)]
    with ThreadPoolExecutor(WORKERS) as pool:
        for missing, unsure in pool.map(look_at_parts, shares):
            faults, unknown = faults + missing, unknown + unsure
    print(
        "\n".join(faults + unknown)
        or f"{len(PAGES)} pages, {len(links)} links and {len(pictures)} views of pictures at {commit[:7]}"
    )
    return 1 if faults else UNKNOWN if unknown else 0


def gitted(*arguments):
    answer = subprocess.run(
        ["git", *arguments], check=True, cwd=ROOT, capture_output=True, text=True
    )
    return answer.stdout.strip()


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
    """Set the page and read it back. What GitHub refuses or keeps otherwise is told by name.

    What stands there is read first, so a topic too many goes. An address that this project has not set is
    left alone and told. After a change without an answer the page is read again, for it may have been made."""

    def ask(*words):
        try:
            return run(*words)
        except (OSError, subprocess.TimeoutExpired) as error:
            return subprocess.CompletedProcess(words, 1, "", f"no answer: {error}")

    def read():
        answer = ask(
            "repo", "view", OWN, "--json", "description,homepageUrl,repositoryTopics"
        )
        if answer.returncode:
            return None, f"cannot verify the GitHub page: {answer.stderr.strip()}"
        page = json.loads(answer.stdout)
        topics = sorted(t["name"] for t in page["repositoryTopics"] or [])
        return {
            "description": page["description"],
            "homepage": page["homepageUrl"] or "",
            "topics": topics,
        }, None

    def wrong(found):
        return [k for k in ABOUT if found[k] != ABOUT[k]]

    found, unsure = read()
    if unsure:
        print(unsure)
        return UNKNOWN
    faults = []
    if change := [k for k in wrong(found) if ABOUT[k]]:
        words = [part for k in change if k != "topics" for part in (f"--{k}", ABOUT[k])]
        for topic in sorted(set(ABOUT["topics"]) - set(found["topics"])):
            words += ["--add-topic", topic]
        for topic in sorted(set(found["topics"]) - set(ABOUT["topics"])):
            words += ["--remove-topic", topic]
        edit = ask("repo", "edit", OWN, *words)
        if edit.returncode:
            faults.append(f"GitHub refused the change: {edit.stderr.strip()}")
        found, unsure = read()
        if unsure:
            print("\n".join([*faults, unsure]))
            return 1 if faults else UNKNOWN
    faults += [f"{k} is {found[k]!r}" for k in wrong(found)]
    print(
        "\n".join(faults)
        or "the GitHub page has description and topics, and "
        + (
            f"the address {found['homepage']}"
            if found["homepage"]
            else "no address yet"
        )
    )
    return 1 if faults else 0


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
    old = [
        name
        for name, text in pages_now().items()
        if text != (ROOT / name).read_text(encoding="utf-8")
    ]
    if options.check:
        print(
            f"run python3 tools/readme.py for {', '.join(old)}"
            if old
            else "the pages are current"
        )
        return int(bool(old))
    for name, text in pages_now().items():
        if name in old:
            part = (ROOT / name).with_suffix(".part")
            part.write_text(text, encoding="utf-8")
            part.replace(ROOT / name)
    return 0


if __name__ == "__main__":
    sys.exit(main())
