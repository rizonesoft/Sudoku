"""The README, screenshots, website, GitHub metadata, and repair workflows stay true to Sudoku.

Uses the pinned Impossible SDK kit referenced by sdk.json.
"""

import errno
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools import readme
from tools.windows_test import launcher

BUILD = Path(os.environ.get("IMPOSSIBLE_BUILD", ROOT / "build/linux"))
KIT = Path(launcher()["__file__"]).parent
for _path in (str(KIT), str(KIT / "site")):
    if _path not in sys.path:
        sys.path.insert(0, _path)
import private_desktop
import program_pages
import program_repair
import program_site

ADDRESS = "https://sudoku.impossibleos.co/"
SOURCE = "https://github.com/rizonesoft/Sudoku"
SDK_COMMIT = json.loads((ROOT / "sdk.json").read_text(encoding="utf-8"))["commit"]
REPAIR_WORKFLOW = f"rizonesoft/ImpossibleSDK/.github/workflows/program-repair.yml@{SDK_COMMIT}"
SITE_WORKFLOW = f"rizonesoft/ImpossibleSDK/.github/workflows/program-site.yml@{SDK_COMMIT}"
CAN_CAPTURE = os.name == "nt" or private_desktop._is_wsl()


def git(cwd, *words, check=False):
    done = subprocess.run(
        ["git", *words],
        check=check,
        cwd=cwd,
        capture_output=True,
        text=True,
        timeout=60,
    )
    return done.stdout.strip() if done.returncode == 0 else None


def published():
    """Whether HEAD matches origin/main with a clean working tree outside CI Build."""
    if os.environ.get("GITHUB_ACTIONS"):
        return False
    if not shutil.which("git") or git(ROOT, "status", "--porcelain") != "":
        return False
    main = git(ROOT, "ls-remote", program_pages.facts(ROOT)["repository"], "refs/heads/main")
    return bool(main) and main.split()[0] == git(ROOT, "rev-parse", "HEAD")


def _unquote(value):
    value = value.strip()
    if len(value) >= 2 and value[0] == value[-1] and value[0] in ("'", '"'):
        return value[1:-1]
    return value


def _parse_workflow_subset(text):
    """Minimal strict parser for GitHub workflow YAML used by .github/workflows/site.yml."""
    root = {}
    stack = [(-1, root)]
    for raw in text.splitlines():
        stripped = raw.split("#", 1)[0].rstrip() if not raw.lstrip().startswith('"') else raw.rstrip()
        if not stripped.strip():
            continue
        indent = len(stripped) - len(stripped.lstrip(" "))
        line = stripped.strip()
        while len(stack) > 1 and indent <= stack[-1][0]:
            stack.pop()
        parent = stack[-1][1]
        if line.startswith("- "):
            item = line[2:].strip()
            if not isinstance(parent, list):
                raise ValueError(f"unexpected list item: {line}")
            if ":" in item:
                k, _, v = item.partition(":")
                entry = {k.strip(): _unquote(v)}
                parent.append(entry)
                stack.append((indent, entry))
            else:
                parent.append(_unquote(item))
            continue
        key, sep, val = line.partition(":")
        if not sep:
            raise ValueError(f"invalid line: {line}")
        key = key.strip()
        val = val.strip()
        if val == "":
            # Peek whether next non-empty line is a list item under this key.
            next_is_list = False
            idx = text.splitlines().index(raw) + 1
            lines = text.splitlines()
            while idx < len(lines):
                nxt = lines[idx].strip()
                if not nxt or nxt.startswith("#"):
                    idx += 1
                    continue
                next_is_list = nxt.startswith("- ")
                break
            child = [] if next_is_list else {}
            parent[key] = child
            stack.append((indent, child))
        elif val.startswith("[") and val.endswith("]"):
            parent[key] = [_unquote(p) for p in val[1:-1].split(",") if p.strip()]
        else:
            parent[key] = _unquote(val)
    return root


def validate_site_workflow(text):
    """Return a list of authority-boundary violations for .github/workflows/site.yml."""
    faults = []
    if re.search(r"^\s*(steps|run)\s*:", text, re.MULTILINE):
        faults.append("workflow must not contain inline steps or run commands")
    try:
        data = _parse_workflow_subset(text)
    except ValueError as error:
        return [f"workflow parse error: {error}"]
    if data.get("permissions") != {"contents": "read"}:
        faults.append(f"top-level permissions must be contents: read, got {data.get('permissions')!r}")
    events = data.get("on")
    if not isinstance(events, dict) or set(events) != {"schedule", "push", "workflow_dispatch"}:
        faults.append(f"allowed events are schedule, push, workflow_dispatch; got {events!r}")
    elif events.get("push") != {"branches": ["main"]}:
        faults.append(f"push trigger must target branches: [main], got {events.get('push')!r}")
    jobs = data.get("jobs")
    if not isinstance(jobs, dict) or set(jobs) != {"repair", "site"}:
        faults.append(f"jobs must be exactly repair and site, got {sorted(jobs) if isinstance(jobs, dict) else jobs!r}")
        return faults
    repair = jobs["repair"]
    if repair.get("uses") != REPAIR_WORKFLOW:
        faults.append(f"repair must use {REPAIR_WORKFLOW}, got {repair.get('uses')!r}")
    if repair.get("permissions") != {"contents": "write", "issues": "write"}:
        faults.append(f"repair permissions must be contents: write, issues: write; got {repair.get('permissions')!r}")
    if repair.get("if") != "github.event_name != 'push'":
        faults.append(f"repair must guard non-push events, got {repair.get('if')!r}")
    if "steps" in repair:
        faults.append("repair must not define steps")
    site = jobs["site"]
    if site.get("uses") != SITE_WORKFLOW:
        faults.append(f"site must use {SITE_WORKFLOW}, got {site.get('uses')!r}")
    if site.get("permissions") != {"contents": "read", "pages": "write", "id-token": "write"}:
        faults.append(f"site permissions must be contents: read, pages: write, id-token: write; got {site.get('permissions')!r}")
    if site.get("needs") != "repair":
        faults.append(f"site must wait for repair, got {site.get('needs')!r}")
    if site.get("if") != "${{ !cancelled() }}":
        faults.append(f"site must run even when repair fails (if: ${{{{ !cancelled() }}}}), got {site.get('if')!r}")
    if "steps" in site:
        faults.append("site must not define steps")
    return faults


def _serve_directory(folder):
    """Serve a static site folder on localhost for Playwright checks."""
    types = {
        ".html": "text/html; charset=utf-8",
        ".css": "text/css; charset=utf-8",
        ".js": "text/javascript; charset=utf-8",
        ".json": "application/json; charset=utf-8",
        ".png": "image/png",
        ".ico": "image/x-icon",
        ".xml": "application/xml",
        ".txt": "text/plain; charset=utf-8",
    }
    root = Path(folder).resolve()

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            path = self.path.split("?", 1)[0]
            if path.endswith("/"):
                path += "index.html"
            target = (root / path.lstrip("/")).resolve()
            if not target.is_relative_to(root) or not target.is_file():
                self.send_response(404)
                body = (root / "404.html").read_bytes() if (root / "404.html").is_file() else b"not found"
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
                return
            body = target.read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", types.get(target.suffix, "application/octet-stream"))
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *_):
            pass

    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    return server, f"http://127.0.0.1:{server.server_port}"


class Site(unittest.TestCase):
    def copy(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        root = Path(folder.name) / "Sudoku"
        for name in (".github", "docs", "identity", "todo", "design", "tests", "tools"):
            shutil.copytree(ROOT / name, root / name, ignore=shutil.ignore_patterns("__pycache__"))
        for path in ROOT.iterdir():
            if path.is_file():
                shutil.copy(path, root)
        return root

    def answers(self, root, **other):
        """GitHub API and live site answers when all is well, except overrides in other."""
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
            if not url.startswith(ADDRESS):
                return other.get("elsewhere", {}).get(url, 200), b""
            if "live_status" in other:
                return other["live_status"], b""
            name = url.removeprefix(ADDRESS).split("?")[0]
            if name.startswith("nothing-is-here"):
                status, name = 404, "404.html"
            else:
                status = 200
                name += "index.html" if not name or name.endswith("/") else ""
            if name not in files:
                return 404, b""
            body = other.get("files", {}).get(name, files[name])
            return status, body if isinstance(body, bytes) else body.encode("utf-8")

        return get

    def found(self, root, pictures=False, online=True, **other):
        old, unknown = program_pages.check(
            root,
            built=BUILD,
            pictures=pictures,
            online=online,
            get=self.answers(ROOT, **other),
        )
        self.assertEqual(unknown, [])
        return "\n".join(old)

    def test_now(self):
        self.assertEqual(self.found(ROOT, pictures=CAN_CAPTURE), "")

    def test_live(self):
        """What GitHub and https://sudoku.impossibleos.co/ answer right now."""
        if not published():
            self.skipTest("the website is of the main branch on GitHub, and this is not it")
        old, unknown = program_pages.check(ROOT, built=BUILD, pictures=False, online=True)
        self.assertEqual((old, unknown), ([], []))

    def test_source_vs_live_separation(self):
        """Offline checks pass before first publish and during legitimate pending updates."""
        with mock.patch.dict(os.environ, {"GITHUB_ACTIONS": "true"}):
            self.assertFalse(published())
        self.assertEqual(self.found(ROOT, pictures=False, online=False, live_status=404), "")
        self.assertIn("404", self.found(ROOT, pictures=False, online=True, live_status=404))
        old_index = self.found(
            ROOT, pictures=False, online=False, files={"index.html": "<html>stale</html>"}
        )
        self.assertEqual(old_index, "")
        self.assertRegex(
            self.found(ROOT, pictures=False, online=True, files={"index.html": "<html>stale</html>"}),
            r"https://sudoku\.impossibleos\.co/index\.html: is not what the program says",
        )

    def test_drift_is_named(self):
        def change(name, old, new):
            def do(root):
                path = root / name
                text = path.read_text(encoding="utf-8")
                self.assertIn(old, text)
                path.write_text(text.replace(old, new, 1), encoding="utf-8")

            return do

        for do, says in (
            (change("README.md", "no release yet.**", "released.**"), r"^README\.md: the part status is old"),
            (change("app.json", "for Windows and", "for Linux and"), r"^README\.md: the part head is old"),
            (change("README.md", "(docs/guide/playing.md)", "(docs/gone.md)"), r"^README\.md: leads nowhere: docs/gone\.md$"),
            (change("docs/guide/playing.md", "# How to play", "# How to play 0.9.0"), r"0\.9\.0"),
            (change("README.md", "How do you play?", "How do you play 0.9.0?"), r"0\.9\.0"),
        ):
            root = self.copy()
            do(root)
            self.assertRegex(self.found(root, online=False), says)

        # Missing required page fields in app.json must fail by name.
        for field in ("line", "topics", "address", "repository", "highlights", "screenshots"):
            root = self.copy()
            app = json.loads((root / "app.json").read_text(encoding="utf-8"))
            del app["page"][field]
            (root / "app.json").write_text(json.dumps(app), encoding="utf-8")
            with self.assertRaises(program_pages.PageError) as ctx:
                program_pages.facts(root)
            self.assertIn(field, "\n".join(ctx.exception.faults))

        # Drifted GitHub About fields are each named individually.
        self.assertRegex(self.found(ROOT, about={"description": "Wrong"}), r"the description of rizonesoft/Sudoku on GitHub")
        self.assertRegex(self.found(ROOT, about={"homepage": "https://other.example/"}), r"the homepage of rizonesoft/Sudoku on GitHub")
        self.assertRegex(self.found(ROOT, about={"topics": ["sudoku"]}), r"the topics of rizonesoft/Sudoku on GitHub")

        # Drifted tools/readme.py --github detects all three fields too.
        for field, value in (("description", "Wrong"), ("homepage", "https://other.example/"), ("topics", ["sudoku"])):
            good = {
                "description": readme.ABOUT["description"],
                "homepageUrl": readme.ABOUT["homepage"],
                "repositoryTopics": [{"name": t} for t in sorted(readme.ABOUT["topics"])],
            }
            if field == "description":
                good["description"] = value
            elif field == "homepage":
                good["homepageUrl"] = value
            else:
                good["repositoryTopics"] = [{"name": t} for t in value]
            calls = []

            def fake_gh(*args, payload=good):
                calls.append(args[0:2])
                if args[1] == "view":
                    return subprocess.CompletedProcess(args, 0, json.dumps(payload), "")
                return subprocess.CompletedProcess(args, 1, "", "refused")

            with mock.patch("builtins.print") as printed:
                code = readme.github(fake_gh)
            self.assertEqual(code, 1)
            self.assertIn(field, "\n".join(c.args[0] for c in printed.call_args_list))

        # Live file drift and dead outward link.
        self.assertRegex(
            self.found(ROOT, files={"docs/playing.html": "<html>changed</html>"}),
            r"docs/playing\.html: is not what the program says",
        )
        self.assertRegex(
            self.found(ROOT, files={"404.html": "<html>changed</html>"}),
            r"404\.html: is not what the program says",
        )
        self.assertRegex(
            self.found(ROOT, elsewhere={"https://impossibleos.co/": 404}),
            r"https://impossibleos\.co/.*is not there any more",
        )
        self.assertRegex(self.found(ROOT, release=200), r"unreleased")

    @unittest.skipUnless(CAN_CAPTURE, "screenshots are checked against the Windows capture program")
    def test_an_old_picture_is_named(self):
        root = self.copy()
        path = root / "docs/screenshots/hint-dark.png"
        path.write_bytes(path.read_bytes()[:-1] + bytes([path.read_bytes()[-1] ^ 1]))
        self.assertRegex(self.found(root, pictures=True), r"hint.*is old|hint.*damaged|not whole|CRC")

    def test_family_list_validation_and_site_swap(self):
        with tempfile.TemporaryDirectory() as folder:
            tmp = Path(folder)
            # Missing / unreadable family list raises NotLooked.
            with self.assertRaises(program_pages.NotLooked):
                program_pages.family(tmp / "missing.json")
            # Truncated JSON raises PageError.
            bad = tmp / "family.json"
            bad.write_text('{"members": [{"name": "Sudoku"', encoding="utf-8")
            with self.assertRaises(program_pages.PageError):
                program_pages.family(bad)
            # Unsafe URLs (http://, javascript:) raise PageError.
            for unsafe in ("http://sudoku.impossibleos.co/", "javascript:alert(1)"):
                bad.write_text(
                    json.dumps(
                        {
                            "members": [
                                {
                                    "name": "Sudoku",
                                    "short": "Sudoku",
                                    "header": False,
                                    "kind": "program",
                                    "line": "A sudoku game",
                                    "site": unsafe,
                                    "repository": SOURCE,
                                }
                            ]
                        }
                    ),
                    encoding="utf-8",
                )
                with self.assertRaises(program_pages.PageError):
                    program_pages.family(bad)
            # Family list without Sudoku is named by program_pages.check.
            other_members = [m for m in program_pages.family() if m["repository"] != SOURCE]
            old, unknown = program_pages.check(ROOT, pictures=False, online=False, members=other_members)
            self.assertEqual(unknown, [])
            self.assertIn(SOURCE, "\n".join(old))

            # program_site.write refuses non-site directory and preserves old site on swap error.
            alien = tmp / "alien"
            alien.mkdir()
            (alien / "keep.txt").write_text("do not delete", encoding="utf-8")
            files = program_pages.site(ROOT)
            with self.assertRaises(program_site.SiteError):
                program_site.write(files, alien)
            self.assertEqual((alien / "keep.txt").read_text(encoding="utf-8"), "do not delete")

            site_dir = tmp / "site"
            program_site.write(files, site_dir)
            orig_index = (site_dir / "index.html").read_bytes()
            real_rename = Path.rename
            failed_once = []

            def fail_second_rename(self, target):
                if target == site_dir and not failed_once:
                    failed_once.append(True)
                    raise OSError(errno.EIO, "simulated swap failure")
                return real_rename(self, target)

            modified = {**files, "index.html": "<html>new</html>"}
            with mock.patch.object(Path, "rename", fail_second_rename):
                with self.assertRaises(OSError):
                    program_site.write(modified, site_dir)
            self.assertEqual((site_dir / "index.html").read_bytes(), orig_index)

    def test_repair_atomicity_and_recovery(self):
        # Atomic README write failures leave the original file untouched with no leftover temp files.
        for exc in (
            OSError(errno.ENOSPC, "No space left on device"),
            PermissionError(errno.EACCES, "File is locked"),
            KeyboardInterrupt(),
        ):
            root = self.copy()
            readme_path = root / "README.md"
            original = readme_path.read_bytes()
            readme_path.write_bytes(original.replace(b"no release yet.**", b"released.**", 1))
            broken = readme_path.read_bytes()
            with mock.patch.object(os, "replace", side_effect=exc):
                with self.assertRaises(type(exc)):
                    program_pages.readme(root, write=True)
            self.assertEqual(readme_path.read_bytes(), broken)
            self.assertEqual(list(root.glob("README.md.*")), [])

        # Real bare git remote: competing push triggers retry, preserves prose, commits only README.md.
        with tempfile.TemporaryDirectory() as folder:
            base = Path(folder)
            bare = base / "remote.git"
            subprocess.run(["git", "init", "--bare", "-b", "main", str(bare)], check=True, capture_output=True)
            seed = base / "seed"
            shutil.copytree(ROOT, seed, ignore=shutil.ignore_patterns(".git", "build", "__pycache__"))
            prose_line = "\nCustom prose line that repair must preserve byte-for-byte.\n"
            readme_seed = seed / "README.md"
            text = readme_seed.read_text(encoding="utf-8")
            text = text.replace("no release yet.**", "released.**", 1) + prose_line
            readme_seed.write_text(text, encoding="utf-8")
            for cmd in (
                ["git", "init", "-b", "main"],
                ["git", "config", "user.name", "Tester"],
                ["git", "config", "user.email", "tester@example.invalid"],
                ["git", "add", "."],
                ["git", "commit", "-qm", "seed"],
                ["git", "remote", "add", "origin", str(bare)],
                ["git", "push", "-q", "origin", "main"],
            ):
                subprocess.run(cmd, cwd=seed, check=True, capture_output=True)

            worker = base / "worker"
            subprocess.run(["git", "clone", "-q", str(bare), str(worker)], check=True, capture_output=True)
            other = base / "other"
            subprocess.run(["git", "clone", "-q", str(bare), str(other)], check=True, capture_output=True)
            pushed_once = []

            def prove_with_race(cmd, cwd, note):
                if not pushed_once:
                    pushed_once.append(True)
                    (other / "SIDE.txt").write_text("competing commit\n", encoding="utf-8")
                    other_readme = other / "README.md"
                    other_readme.write_text(
                        other_readme.read_text(encoding="utf-8") + "\nCompeting contributor prose must survive.\n",
                        encoding="utf-8",
                    )
                    for cmd_o in (
                        ["git", "config", "user.name", "Other"],
                        ["git", "config", "user.email", "other@example.invalid"],
                        ["git", "add", "SIDE.txt", "README.md"],
                        ["git", "commit", "-qm", "competing"],
                        ["git", "push", "-q", "origin", "main"],
                    ):
                        subprocess.run(cmd_o, cwd=other, check=True, capture_output=True)

            with mock.patch.object(program_repair.family_sync, "prove", side_effect=prove_with_race):
                changed = program_repair.repair(worker, proof=[sys.executable, "-c", "pass"])
            self.assertEqual(changed, ["status"])
            self.assertTrue(pushed_once)
            subprocess.run(["git", "fetch", "-q", "origin", "main"], cwd=worker, check=True)
            self.assertEqual(
                git(worker, "show", "--name-only", "--pretty=", "origin/main"),
                "README.md",
            )
            repaired_readme = git(worker, "show", "origin/main:README.md")
            self.assertIn("no release yet.**", repaired_readme)
            self.assertIn(prose_line.strip(), repaired_readme)
            self.assertIn("Competing contributor prose must survive.", repaired_readme)
            self.assertEqual(git(worker, "show", "origin/main:SIDE.txt"), "competing commit")
            # Second run changes nothing.
            self.assertEqual(program_repair.repair(worker, proof=[sys.executable, "-c", "pass"]), [])

        # Single-issue lifecycle in program_repair.tell().
        issues = []
        actions = []

        def fake_gh(args, check, capture_output, text, encoding, input, timeout):
            verb = args[2]
            actions.append(verb)
            if verb == "list":
                return subprocess.CompletedProcess(args, 0, json.dumps(issues), "")
            if verb == "create":
                issues.append(
                    {
                        "number": 1,
                        "title": args[args.index("--title") + 1],
                        "body": input,
                        "author": {"login": "github-actions[bot]"},
                    }
                )
                return subprocess.CompletedProcess(args, 0, "", "")
            if verb == "edit":
                issues[0]["body"] = input
                return subprocess.CompletedProcess(args, 0, "", "")
            if verb == "close":
                issues.clear()
                return subprocess.CompletedProcess(args, 0, "", "")
            raise AssertionError(f"unexpected gh call: {args}")

        program_repair.tell("rizonesoft/Sudoku", ["README.md: leads nowhere: docs/gone.md"], run=fake_gh)
        self.assertEqual(len(issues), 1)
        program_repair.tell("rizonesoft/Sudoku", ["README.md: leads nowhere: docs/gone.md"], run=fake_gh)
        self.assertEqual(actions, ["list", "create", "list"])
        program_repair.tell("rizonesoft/Sudoku", ["README.md: leads nowhere: docs/other.md"], run=fake_gh)
        self.assertIn("docs/other.md", issues[0]["body"])
        program_repair.tell("rizonesoft/Sudoku", [], run=fake_gh, sure=False)
        self.assertEqual(len(issues), 1)
        program_repair.tell("rizonesoft/Sudoku", [], run=fake_gh, sure=True)
        self.assertEqual(issues, [])

    def test_workflow_authority_boundary(self):
        text = (ROOT / ".github/workflows/site.yml").read_text(encoding="utf-8")
        self.assertEqual(validate_site_workflow(text), [])
        # Negative tests: every privilege escalation or inline step must fail.
        for bad in (
            text.replace("workflow_dispatch:", "workflow_dispatch:\n  pull_request:"),
            text.replace("permissions:\n  contents: read", "permissions:\n  contents: write", 1),
            text.replace("issues: write", "issues: write\n      pages: write"),
            text.replace("id-token: write", "id-token: write\n      issues: write"),
            text.replace("if: github.event_name != 'push'\n", ""),
            text.replace(REPAIR_WORKFLOW, "other/repo/.github/workflows/evil.yml@main"),
            text.replace(SITE_WORKFLOW, "other/repo/.github/workflows/evil.yml@main"),
            text.replace(REPAIR_WORKFLOW, REPAIR_WORKFLOW.replace(f"@{SDK_COMMIT}", "@main")),
            text.replace(SITE_WORKFLOW, SITE_WORKFLOW.replace(f"@{SDK_COMMIT}", "@main")),
            text.replace("if: ${{ !cancelled() }}", "if: ${{ !failure() && !cancelled() }}"),
            text.replace("    if: ${{ !cancelled() }}\n", ""),
            text + "\n  extra:\n    runs-on: ubuntu-latest\n    steps:\n      - run: echo hi\n",
        ):
            self.assertTrue(validate_site_workflow(bad), bad)
        # Unavailable live site (HTTP 503) marks repair unknown (exit 1), while site.yml still republishes.
        _, unknown = program_pages.check(
            ROOT,
            built=BUILD,
            pictures=False,
            online=True,
            get=self.answers(ROOT, live_status=503),
        )
        self.assertTrue(unknown)
        # Verify the pinned SDK reusable workflows retain ordering, tip check, and live compare.
        sdk_site = (KIT.parent / ".github/workflows/program-site.yml").read_text(encoding="utf-8")
        self.assertTrue("queue: max" in sdk_site or "cancel-in-progress: false" in sdk_site)
        self.assertIn("git ls-remote --exit-code", sdk_site)
        self.assertIn("live.py same _site --base", sdk_site)
        sdk_repair = (KIT.parent / ".github/workflows/program-repair.yml").read_text(encoding="utf-8")
        self.assertIn("github.ref == 'refs/heads/main' && github.event_name != 'pull_request'", sdk_repair)

    def test_hostile_inputs_refused_or_escaped(self):
        payloads = (
            ("script", "<script>alert(1)</script>"),
            ("iframe", '<iframe src="https://evil.example/"></iframe>'),
            ("image", '<img src="https://evil.example/x.png" alt="x">'),
            ("javascript", "[evil](javascript:alert(1))"),
            ("traversal", "[escape](../../etc/passwd)"),
        )
        forbidden_html = (
            "<script>alert(1)</script>",
            '<iframe src="https://evil.example/">',
            'src="https://evil.example/x.png"',
            'href="javascript:alert(1)"',
            'href="../../etc/passwd"',
        )

        def assert_html_inert(page, label):
            for bad in forbidden_html:
                self.assertNotIn(bad, page, f"{label} rendered active payload {bad!r}")

        # All 5 hostile payloads in docs/guide/playing.md are refused or escaped as inert text.
        for kind, payload in payloads:
            with self.subTest(source="guide", payload=kind):
                root = self.copy()
                guide = root / "docs/guide/playing.md"
                guide.write_text(guide.read_text(encoding="utf-8") + f"\n\n{payload}\n", encoding="utf-8")
                try:
                    files = program_pages.site(root)
                except program_pages.PageError:
                    continue
                assert_html_inert(files["docs/playing.html"], f"guide/{kind}")

        # All 5 hostile payloads in app.json page.highlights[0] are refused or escaped as inert text.
        for kind, payload in payloads:
            with self.subTest(source="app.json", payload=kind):
                root = self.copy()
                app = json.loads((root / "app.json").read_text(encoding="utf-8"))
                app["page"]["highlights"][0] = payload
                (root / "app.json").write_text(json.dumps(app), encoding="utf-8")
                try:
                    files = program_pages.site(root)
                except program_pages.PageError as ctx:
                    self.assertTrue(ctx.faults)
                    continue
                assert_html_inert(files["index.html"], f"app.json/{kind}")

        # All 5 hostile payloads in README.md prose are flagged by check or escaped as inert text.
        for kind, payload in payloads:
            with self.subTest(source="README.md", payload=kind):
                root = self.copy()
                readme_path = root / "README.md"
                readme_path.write_text(readme_path.read_text(encoding="utf-8") + f"\n{payload}\n", encoding="utf-8")
                if kind == "traversal":
                    self.assertRegex(self.found(root, online=False), r"leads nowhere: \.\./\.\./etc/passwd")
                else:
                    try:
                        found = self.found(root, online=False)
                        files = program_pages.site(root)
                    except program_pages.PageError:
                        continue
                    if not found:
                        assert_html_inert(files["index.html"], f"README.md/{kind}")
                    self.assertTrue(
                        found or all(bad not in files["index.html"] for bad in forbidden_html),
                        f"README.md/{kind} neither flagged nor inert",
                    )

        # Built Sudoku site loads zero resources from any foreign host.
        files = program_pages.site(ROOT)
        for name, data in files.items():
            if isinstance(data, bytes) or not name.endswith((".html", ".css", ".js")):
                continue
            body = re.sub(r"(<(?!style\b|script\b)[^>]*>)[^<]+", r"\1", data) if name.endswith(".html") else data
            loads = re.findall(
                r"""(?:<(?:script|img|iframe|video|source)\b[^>]*\bsrc="|<link\b[^>]*rel="(?:stylesheet|preconnect|icon)"[^>]*href="|url\(["']?|@import\s+["']?)((?:https?:)?//[^"')\s]+)""",
                body,
            )
            self.assertEqual(loads, [], f"{name} loads foreign host: {loads}")

    @unittest.skipUnless(sys.platform == "linux", "WSL has Playwright and Chromium")
    def test_reader_journey_and_a11y(self):
        from playwright.sync_api import sync_playwright

        with tempfile.TemporaryDirectory() as folder:
            out = Path(folder) / "site"
            program_site.write(program_pages.site(ROOT), out)
            audit_dir = KIT / "site/a11y"
            node_modules = ROOT.parent / "SDK/tools/site/a11y/node_modules"
            if shutil.which("node") and (audit_dir / "audit.mjs").is_file() and (
                (audit_dir / "node_modules").is_dir() or node_modules.is_dir()
            ):
                if (audit_dir / "node_modules").is_dir():
                    audit_script = audit_dir / "audit.mjs"
                else:
                    audit_work = Path(folder) / "a11y"
                    audit_work.mkdir()
                    shutil.copy2(audit_dir / "audit.mjs", audit_work / "audit.mjs")
                    if (audit_dir / "listen.mjs").is_file():
                        shutil.copy2(audit_dir / "listen.mjs", audit_work / "listen.mjs")
                    os.symlink(node_modules, audit_work / "node_modules")
                    audit_script = audit_work / "audit.mjs"
                proc = subprocess.Popen(
                    ["node", str(audit_script), str(out), "program"],
                    stdout=subprocess.PIPE,
                    stderr=subprocess.PIPE,
                    text=True,
                    start_new_session=True,
                )
                try:
                    stdout, stderr = proc.communicate(timeout=600)
                except subprocess.TimeoutExpired:
                    import signal

                    os.killpg(proc.pid, signal.SIGKILL)
                    proc.communicate()
                    raise
                self.assertEqual(proc.returncode, 0, stdout + stderr)

            server, base = _serve_directory(out)
            try:
                with sync_playwright() as play:
                    browser = play.chromium.launch()
                    # Full walk with JS enabled: home -> docs -> all 4 guides -> theme persistence -> 320px reflow.
                    context = browser.new_context(viewport={"width": 1280, "height": 900}, color_scheme="light")
                    page = context.new_page()
                    page.goto(f"{base}/", wait_until="load")
                    self.assertIn("Sudoku", page.inner_text("h1"))
                    self.assertIn("No release yet.", page.inner_text("body"))
                    self.assertTrue(page.locator('a[href="docs/building.html"]').count() >= 1)
                    self.assertTrue(page.locator(f'a[href="{SOURCE}"]').count() >= 1)
                    self.assertTrue(page.locator('a[href="https://impossibleos.co/"]').count() >= 1)

                    page.click('a[href="docs/"]')
                    page.wait_for_url("**/docs/")
                    for guide_name, expected in (
                        ("playing", "Fill the grid so that each row"),
                        ("files", "Sudoku keeps one file on your PC"),
                        ("accessibility", "Screen readers such as Narrator"),
                        ("building", "One command builds Sudoku"),
                    ):
                        page.click(f'nav.side a[href="{guide_name}.html"]')
                        page.wait_for_url(f"**/docs/{guide_name}.html")
                        self.assertIn(expected, page.inner_text("main"))

                    # Theme toggle must exist and cycle system -> opposite -> system across navigation.
                    toggle = page.locator("#theme")
                    self.assertEqual(toggle.count(), 1)
                    read_theme = "() => [document.documentElement.dataset.theme || '', localStorage.getItem('im-theme')]"
                    self.assertEqual(page.evaluate(read_theme), ["", None])
                    toggle.click()
                    self.assertEqual(page.evaluate(read_theme), ["dark", "dark"])
                    page.goto(f"{base}/", wait_until="load")
                    self.assertEqual(page.evaluate(read_theme), ["dark", "dark"])
                    page.locator("#theme").click()
                    self.assertEqual(page.evaluate(read_theme), ["", None])
                    page.goto(f"{base}/docs/playing.html", wait_until="load")
                    self.assertEqual(page.evaluate(read_theme), ["", None])
                    context.close()

                    dark_ctx = browser.new_context(viewport={"width": 1280, "height": 900}, color_scheme="dark")
                    dpage = dark_ctx.new_page()
                    dpage.goto(f"{base}/", wait_until="load")
                    dtoggle = dpage.locator("#theme")
                    self.assertEqual(dtoggle.count(), 1)
                    self.assertEqual(dpage.evaluate(read_theme), ["", None])
                    dtoggle.click()
                    self.assertEqual(dpage.evaluate(read_theme), ["light", "light"])
                    dpage.goto(f"{base}/docs/playing.html", wait_until="load")
                    self.assertEqual(dpage.evaluate(read_theme), ["light", "light"])
                    dpage.locator("#theme").click()
                    self.assertEqual(dpage.evaluate(read_theme), ["", None])
                    dpage.goto(f"{base}/", wait_until="load")
                    self.assertEqual(dpage.evaluate(read_theme), ["", None])
                    dark_ctx.close()

                    # 320px viewport reflow check across all pages.
                    narrow = browser.new_context(viewport={"width": 320, "height": 640})
                    npage = narrow.new_page()
                    for path in ("/", "/docs/", "/docs/playing.html", "/docs/files.html", "/docs/accessibility.html", "/docs/building.html", "/404.html"):
                        npage.goto(f"{base}{path}", wait_until="load")
                        overflow = npage.evaluate("() => document.documentElement.scrollWidth - document.documentElement.clientWidth")
                        self.assertLessEqual(overflow, 0, f"{path} overflows by {overflow}px at 320px")
                    narrow.close()

                    # Script-free navigation walk.
                    noscript = browser.new_context(viewport={"width": 1280, "height": 900}, java_script_enabled=False)
                    spage = noscript.new_page()
                    spage.goto(f"{base}/", wait_until="load")
                    spage.click('a[href="docs/"]')
                    spage.wait_for_url("**/docs/")
                    for guide_name in ("playing", "files", "accessibility", "building"):
                        spage.click(f'nav.side a[href="{guide_name}.html"]')
                        spage.wait_for_url(f"**/docs/{guide_name}.html")
                        self.assertTrue(spage.inner_text("h1").strip())
                    spage.click('a[href="../index.html"]')
                    spage.wait_for_url(f"{base}/index.html")
                    noscript.close()
                    browser.close()
            finally:
                server.shutdown()
                server.server_close()


if __name__ == "__main__":
    unittest.main()
