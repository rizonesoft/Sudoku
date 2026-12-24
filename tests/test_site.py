"""The README, the pictures, the website and the GitHub page say what Sudoku is now, and what does not is named.

The kit of Impossible SDK makes and checks them.
"""

import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.windows_test import launcher

BUILD = Path(os.environ.get("IMPOSSIBLE_BUILD", ROOT / "build/linux"))
KIT = str(Path(launcher()["__file__"]).parent)
sys.path.insert(0, KIT)
try:
    import program_pages
finally:
    sys.path.remove(KIT)
ADDRESS = "https://sudoku.impossibleos.co/"
SOURCE = "https://github.com/rizonesoft/Sudoku"


def git(*words):
    done = subprocess.run(
        ["git", *words],
        check=False,
        cwd=ROOT,
        capture_output=True,
        text=True,
        timeout=60,
    )
    return done.stdout.strip() if done.returncode == 0 else None


def published():
    """Whether these files are the main branch on GitHub: only of that can the website be held against them."""
    if not shutil.which("git") or git("status", "--porcelain") != "":
        return False
    main = git("ls-remote", program_pages.facts(ROOT)["repository"], "refs/heads/main")
    return bool(main) and main.split()[0] == git("rev-parse", "HEAD")


class Site(unittest.TestCase):
    def copy(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        root = Path(folder.name) / "Sudoku"
        for name in (".github", "docs", "identity", "todo", "design", "tests", "tools"):
            shutil.copytree(
                ROOT / name, root / name, ignore=shutil.ignore_patterns("__pycache__")
            )
        for path in ROOT.iterdir():
            if path.is_file():
                shutil.copy(path, root)
        return root

    def answers(self, root, **other):
        """GitHub and the live website as they are when all is well, but for what other gives."""
        fact = program_pages.facts(root)
        files = program_pages.site(root)
        about = {
            "description": fact["line"],
            "homepage": ADDRESS,
            "topics": fact["topics"],
        }

        def get(url, token=None):
            if "/releases/tags/" in url:
                return other.get("release", 404), b""
            if "api.github.com" in url:
                return 200, json.dumps({**about, **other.get("about", {})}).encode()
            if not url.startswith(ADDRESS):  # what the pages lead to elsewhere
                return other.get("elsewhere", {}).get(url, 200), b""
            name = url.removeprefix(ADDRESS).split("?")[0]
            if name.startswith("nothing-is-here"):
                status, name = 404, "404.html"
            else:
                status = 200
                name += "index.html" if not name or name.endswith("/") else ""
            body = other.get("files", {}).get(name, files[name])
            return status, body if isinstance(body, bytes) else body.encode()

        return get

    def found(self, root, pictures=False, **other):
        old, unknown = program_pages.check(
            root,
            built=BUILD,
            pictures=pictures,
            online=True,
            get=self.answers(ROOT, **other),
        )
        self.assertEqual(unknown, [])
        return "\n".join(old)

    def test_now(self):
        self.assertEqual(self.found(ROOT, pictures=True), "")

    def test_live(self):
        """What GitHub and the address give at this moment. A place that does not answer is no pass."""
        if not published():
            self.skipTest(
                "the website is of the main branch on GitHub, and this is not it"
            )
        old, unknown = program_pages.check(
            ROOT, built=BUILD, pictures=False, online=True
        )
        self.assertEqual((old, unknown), ([], []))

    def test_drift_is_named(self):
        def change(name, old, new):
            def do(root):
                path = root / name
                text = path.read_text(encoding="utf-8")
                self.assertIn(old, text)
                path.write_text(text.replace(old, new, 1), encoding="utf-8")

            return do

        for do, says in (
            (
                change("README.md", "no release yet.**", "released.**"),
                r"^README\.md: the part status is old",
            ),
            (
                change("app.json", "for Windows and", "for Linux and"),
                r"^README\.md: the part head is old",
            ),
            (
                change("README.md", "(docs/guide/playing.md)", "(docs/gone.md)"),
                r"^README\.md: leads nowhere: docs/gone\.md$",
            ),
            (
                change(
                    "docs/guide/playing.md", "\nChoose a", "\n[A](gone.md) Choose a"
                ),
                r"^docs/guide/playing\.md: leads nowhere: gone\.md$",
            ),
        ):
            with self.subTest(says):
                root = self.copy()
                do(root)
                self.assertRegex(self.found(root), re.compile(says, re.MULTILINE))

    def test_an_old_picture_is_named(self):
        root = self.copy()
        shots = root / "docs/screenshots"
        shutil.copy(shots / "hint-dark.png", shots / "playing-dark.png")
        self.assertRegex(
            self.found(root, pictures=True), r"docs/screenshots: playing is old"
        )

    def test_what_stands_elsewhere_is_named(self):
        for other, says in (
            ({"about": {"description": "A game"}}, "the description of rizonesoft/"),
            ({"about": {"homepage": ""}}, "the homepage of rizonesoft/Sudoku"),
            ({"about": {"topics": ["game"]}}, "the topics of rizonesoft/Sudoku"),
            ({"release": 200}, "has the release v"),
            ({"elsewhere": {SOURCE: 404}}, f"links to {SOURCE}, which is not there"),
            ({"files": {"index.html": b"old"}}, f"{ADDRESS}index.html: is not what"),
            ({"files": {"404.html": b"old"}}, f"{ADDRESS}404.html: is not what"),
        ):
            with self.subTest(says):
                self.assertIn(says, self.found(ROOT, **other))


if __name__ == "__main__":
    unittest.main()
