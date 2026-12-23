"""The archive: the same bytes each time, with the notice of everything in the program, and nothing that lay about.

A small repository stands for Sudoku and one for the SDK, and a stand-in for the compiler makes the program of their
sources, so that each fault can be planted. The real build is what `tools/package.py --check` makes."""

import base64
import contextlib
import errno
import hashlib
import io
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import zipfile
import zlib
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tests import clean_windows
from tools import make_resource, package
from tools.windows_test import native, needs_windows, windows_python

BUILD = Path(
    os.environ.get(
        "IMPOSSIBLE_BUILD",
        ROOT / "build" / ("windows" if os.name == "nt" else "linux"),
    )
)
SCREEN = re.compile(r"[ \t]+")
TAKEN = {  # what the compiler reads for each object of the small program
    "main.c.obj": [
        "app/src/main.c",
        "app/src/window.h",
        "app/assets/fonts/SeleniumUI-Regular.ttf",
    ],
    "engine.c.obj": ["app/engine/engine.c"],
    "text.c.obj": ["sdk/src/text.c", "sdk/parts/unicode/breaks.h"],
    "toggle.c.obj": ["sdk/ui/controls/toggle.c", "sdk/ui/icon_data.c"],
}
SDK_FILES = ("LICENSE", "licenses/WinUI.txt", "licenses/UNICODE-LICENSE-V3.txt")


def git(folder, *arguments):
    who = ("-c", "user.name=t", "-c", "user.email=t@example.invalid")
    done = subprocess.run(
        ["git", *who, *arguments],
        cwd=folder,
        check=True,
        capture_output=True,
        text=True,
    )
    return done.stdout.strip()


def commit(folder):
    if not (folder / ".git").exists():
        git(folder, "init", "-q")
    git(folder, "add", "-A")
    git(folder, "commit", "-qm", "all")
    return git(folder, "rev-parse", "HEAD")


def put(folder, name, text):
    file = folder / name
    file.parent.mkdir(parents=True, exist_ok=True)
    file.write_text(text, encoding="utf-8")


@unittest.skipUnless(sys.platform == "linux", "it packs in WSL and Linux only")
class Package(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name).resolve()
        self.app, self.sdk, self.out = (
            self.folder / n for n in ("Sudoku", "SDK", "release")
        )
        for name in SDK_FILES:
            put(
                self.sdk, name, f"{name}\n" + "All that its maker wrote about it. " * 20
            )
        for name in (
            "LICENSE",
            "README.md",
            "CHANGELOG.md",
            "app.json",
            "docs/guide/files.md",
            "assets/fonts/OFL.txt",
        ):
            put(self.app, name, (ROOT / name).read_text(encoding="utf-8"))
        (self.app / "identity").mkdir()
        shutil.copyfile(ROOT / "identity/icon.ico", self.app / "identity/icon.ico")
        for name in {f for files in TAKEN.values() for f in files}:
            place, _, rest = name.partition("/")
            put({"app": self.app, "sdk": self.sdk}[place], rest, f"/* {name} */\n")
        put(self.app, ".gitignore", "build/\n")
        self.sdk_commit = commit(self.sdk)
        put(
            self.app,
            "sdk.json",
            json.dumps({"sdk": "ImpossibleSDK", "commit": self.sdk_commit}),
        )
        self.commit = commit(self.app)
        self.taken, self.map_too, self.resource = dict(TAKEN), "", ["Sudoku.ico"]
        self.built = 0
        for name, value in (
            ("ROOT", self.app),
            ("run_build", self.compile),
            ("read_files", self.deps),
        ):
            patch = mock.patch.object(package, name, value)
            patch.start()
            self.addCleanup(patch.stop)
        patch = mock.patch.dict(os.environ, {"IMPOSSIBLE_SDK_REPO": str(self.sdk)})
        patch.start()
        self.addCleanup(patch.stop)

    # The stand-in for the compiler.
    def compile(self, app):
        self.built += 1
        build = app / "build/linux"
        (build / "about").mkdir(parents=True)
        source = b"".join(
            (app / n).read_bytes()
            for n in ("src/main.c", "engine/engine.c", "app.json")
        )
        program = (
            b"MZ"
            + hashlib.sha256(
                source + (app.parent / "SDK/src/text.c").read_bytes()
            ).digest()
        )
        (build / "Sudoku.exe").write_bytes(program)
        put(
            build,
            "Sudoku.sha256",
            f"{hashlib.sha256(program).hexdigest()} *Sudoku.exe\n",
        )
        lines = [
            f"00001000 00000010    16         {'CMakeFiles/Sudoku.dir/' if 'app/' in files[0] else ''}{name}:(.text$x)"
            for name, files in self.taken.items()
        ]
        put(build, "Sudoku.map", "\n".join(lines) + "\n" + self.map_too)
        put(
            build,
            "about/Sudoku.rc",
            "".join(f'1 ICON "{name}"\n' for name in self.resource),
        )
        shutil.copyfile(app / "identity/icon.ico", build / "about/Sudoku.ico")
        return subprocess.CompletedProcess([], 0, "")

    def deps(self, build):
        places = {"app": build.parents[1], "sdk": build.parents[2] / "SDK"}
        text = []
        for name, files in self.taken.items():
            kind = "Sudoku" if files[0].startswith("app/") else "ImpossibleUI"
            text.append(
                f"CMakeFiles/{kind}.dir/x/{name}: #deps {len(files)}, deps mtime 1 (VALID)"
            )
            for file in files:
                place, _, rest = file.partition("/")
                text.append(f"    {places[place] / rest if place in places else file}")
            text.append("")
        return "\n".join(text)

    def make(self, out=None):
        with contextlib.redirect_stdout(io.StringIO()):
            package.make(out or self.out)
        return package.pair(out or self.out)

    def refused(self, words, act=None):
        with self.assertRaisesRegex(SystemExit, words):
            (act or self.make)()

    def numbers(self, **more):
        program = hashlib.sha256(package.pair(self.out)[2]["Sudoku.exe"]).hexdigest()
        files = []
        for tool in package.TOOLS:
            one = {
                "tool": tool,
                "program": program,
                "wrong": [],
                "rows": [[f"{tool} says", "1"]],
                "machine": "PC",
            }
            files.append(self.folder / f"{tool}.json")
            files[-1].write_text(json.dumps(one | more), encoding="utf-8")
        return files

    def record(self, numbers=None):
        with contextlib.redirect_stdout(io.StringIO()):
            package.record(self.out, numbers or self.numbers(), self.app)

    def check(self, sources=package.from_history):
        with contextlib.redirect_stdout(io.StringIO()) as said:
            package.check(self.out, self.app, sources)
        return said.getvalue()

    # What is in it.
    def test_two_clones_give_the_same_bytes(self):
        first, digest, files = self.make()
        self.assertEqual(
            first.name,
            f"Sudoku-{json.loads((ROOT / 'app.json').read_text())['version']}-windows-x64.zip",
        )
        with zipfile.ZipFile(first) as archive:
            names = archive.namelist()
            self.assertEqual(names, sorted(names))
            self.assertEqual({n.split("/")[0] for n in names}, {"Sudoku"})
            self.assertEqual(len({e.date_time for e in archive.infolist()}), 1)
        self.assertEqual(
            sorted(files),
            ["CHANGELOG.txt", "LICENSE.txt", "README.txt", "SOURCE.txt", "Sudoku.exe"]
            + [
                f"licenses/{n}.txt"
                for n in (
                    "Impossible-SDK",
                    "Impossible-Symbols",
                    "Selenium-UI",
                    "Unicode",
                    "WinUI",
                )
            ],
        )
        for name, original in (
            ("Impossible-SDK", self.sdk / "LICENSE"),
            ("Impossible-Symbols", self.sdk / "LICENSE"),
            ("Selenium-UI", self.app / "assets/fonts/OFL.txt"),
            ("Unicode", self.sdk / SDK_FILES[2]),
            ("WinUI", self.sdk / SDK_FILES[1]),
        ):
            self.assertEqual(files[f"licenses/{name}.txt"], original.read_bytes(), name)
        other = self.folder / "elsewhere/another Sudoku"
        git(self.folder, "clone", "-q", str(self.app), str(other))
        with mock.patch.object(package, "ROOT", other):
            again = self.make(self.folder / "again")
        self.assertEqual((again[1], self.built), (digest, 2))

    def test_what_lies_about_does_not_get_in(self):
        """An older program in build/, valid in itself, and a test program of the right name."""
        fresh = self.make()[2]["Sudoku.exe"]
        for host in ("linux", "windows"):
            put(self.app, f"build/{host}/Sudoku.exe", "MZ an older one")
            put(
                self.app,
                f"build/{host}/Sudoku.sha256",
                hashlib.sha256(b"MZ an older one").hexdigest(),
            )
        self.assertEqual(self.make()[2]["Sudoku.exe"], fresh)
        real = self.compile

        def swapped(app):
            done = real(app)
            put(app, "build/linux/Sudoku.exe", "MZ planted-memory")
            return done

        with mock.patch.object(package, "run_build", swapped):
            self.refused("not what the build linked")

    def test_only_a_commit_is_packed(self):
        put(self.app, "src/main.c", "/* changed */\n")
        self.refused("changes without a commit")
        self.assertFalse(self.out.exists())

    def test_a_build_that_fails(self):
        broken = subprocess.CompletedProcess([], 1, "main.c:1: error: no")
        with mock.patch.object(package, "run_build", lambda app: broken):
            self.refused("main.c:1: error: no")

    def test_faults_of_the_contents(self):
        changes = (self.app / "CHANGELOG.md").read_text(encoding="utf-8")
        files = (self.app / "docs/guide/files.md").read_text(encoding="utf-8")
        for name, text, words in (
            ("assets/fonts/OFL.txt", "see the web\n", "Selenium-UI.txt is not whole"),
            ("CHANGELOG.md", "# Changes\n", "does not tell of"),
            (
                "docs/guide/files.md",
                files.replace("## How do I remove", "## Remove"),
                "no page has the part",
            ),
        ):
            with self.subTest(name):
                was = (self.app / name).read_text(encoding="utf-8")
                put(self.app, name, text)
                commit(self.app)
                self.refused(words)
                put(self.app, name, was)
                commit(self.app)
        self.assertIn("## 0.9.0 (", changes)
        (self.app / "assets/fonts/OFL.txt").unlink()
        commit(self.app)
        self.refused("Selenium-UI.txt is not there")
        self.assertFalse(self.out.exists())

    def test_nobody_knows_whose(self):
        line = "00001000 00000010    16         {}:(.text$x)\n"
        for too, taken, resource, words in (
            (line.format("stranger.c.obj"), {}, [], "whose stranger.c.obj is"),
            (
                line.format("CMakeFiles/Sudoku.dir/borrowed.c.obj"),
                {},
                [],
                "whose borrowed.c.obj is",
            ),
            (
                "",
                {"engine.c.obj": ["app/engine/engine.c", "app/assets/tune.wav"]},
                [],
                "tune.wav .* no notice",
            ),
            (
                "",
                {"engine.c.obj": ["app/engine/engine.c", "/home/me/found.c"]},
                [],
                "whose /home/me/found.c is",
            ),
            (
                "",
                {"text.c.obj": ["sdk/third_party/new.c"]},
                [],
                "third_party/new.c .* no notice",
            ),
            ("", {}, ["photo.png"], "photo.png is in the resource"),
        ):
            with self.subTest(words):
                self.map_too, self.taken = too, {**TAKEN, **taken}
                self.resource = ["Sudoku.ico", *resource]
                self.refused(words)
        self.map_too, self.taken, self.resource = (
            "",
            {"main.c.obj": TAKEN["main.c.obj"]},
            ["Sudoku.ico"],
        )
        self.refused("map does not show")
        self.assertFalse(self.out.exists())

    def test_a_compilers_header_needs_no_notice(self):
        header = "/home/me/.cache/llvm-mingw-1/lib/clang/23/include/stdint.h"
        self.taken = {**TAKEN, "engine.c.obj": ["app/engine/engine.c", header]}
        self.make()

    # What a person reads.
    def test_readme_says_what_a_person_needs(self):
        version = json.loads((ROOT / "app.json").read_text(encoding="utf-8"))["version"]
        said = SCREEN.sub(" ", package.pages_of(ROOT, version))
        for words in (
            "Unpack the whole archive",
            "Windows 11 on x64",
            f"certutil -hashfile Sudoku-{version}-windows-x64.zip SHA256",
            f"docs/releases/{version}.md",
            "does not know the publisher",
            "one that nobody can write to",
            r"%LOCALAPPDATA%\Sudoku\puzzle.sdk",
            "How do I remove Sudoku?",
            "sends nothing",
            "GNU General Public License",
            "SOURCE.txt",
        ):
            self.assertIn(words, said)
        self.assertNotRegex(said, r"\]\(|<!--|\*\*|`|In review")

    def test_source_builds_as_it_says(self):
        _, _, files = self.make()
        said = files["SOURCE.txt"].decode()
        self.assertEqual(package.told(files), [self.commit, self.sdk_commit])
        self.assertIn("python " + " ".join(package.BUILD_COMMAND), said)
        self.assertIn(hashlib.sha256(files["Sudoku.exe"]).hexdigest(), said)

    # Archive and checksum take their place together.
    def test_a_fault_leaves_a_whole_pair(self):
        old = self.make()[1]
        put(self.app, "src/main.c", "/* newer */\n")
        commit(self.app)
        new = self.make(self.folder / "reference")[1]
        self.assertNotEqual(old, new)
        write, publish = package.write, package.publish

        def full(file, data):
            raise OSError(errno.ENOSPC, "No space left on device")

        def short(file, data):
            write(file, data[: len(data) // 2])

        def ended_at(number):
            seen = []

            def one(file, data):
                write(file, data)
                seen.append(file)
                if len(seen) == number:
                    raise KeyboardInterrupt

            return one

        def held(made, kept):
            raise OSError(errno.EBUSY, "held by another program", str(kept))

        def ended_after(made, kept):
            publish(made, kept)
            raise KeyboardInterrupt

        for name, fault, error, stays in (
            ("write", full, OSError, old),
            ("write", short, SystemExit, old),
            ("write", ended_at(1), KeyboardInterrupt, old),
            ("write", ended_at(2), KeyboardInterrupt, old),
            ("publish", held, OSError, old),
            ("publish", ended_after, KeyboardInterrupt, new),
        ):
            with self.subTest(fault.__name__), mock.patch.object(package, name, fault):
                with self.assertRaises(error):
                    self.make()
                self.assertEqual(package.pair(self.out)[1], stays)
                self.assertEqual(len(list(self.out.iterdir())), 2)
        (self.folder / "release.new").mkdir()  # of a run that the power ended
        put(self.folder, "release.new/half.zip", "PK")
        self.assertEqual(self.make()[1], new)

    def test_a_pair_that_is_not_one(self):
        archive = self.make()[0]
        whole = archive.read_bytes()
        archive.write_bytes(whole[:-1] + b"x")
        self.refused("checksum beside", lambda: package.pair(self.out))
        archive.write_bytes(whole)
        put(self.out, "Sudoku-0.1.0-windows-x64.zip", "PK")
        self.refused("has 2 archives", lambda: package.pair(self.out))

    # The record.
    def test_record_and_check(self):
        self.make()
        self.record()
        page = package.page("0.9.0", self.app).read_text(encoding="utf-8")
        for tool in package.TOOLS:
            self.assertIn(f"| {tool} says | 1 |", page)
        self.assertIn(self.commit, page)
        commit(self.app)  # the page alone is the second commit
        self.assertIn("is what its record says", self.check())

    def test_record_refuses(self):
        self.make()
        self.refused(
            "numbers of another program",
            lambda: self.record(self.numbers(program="0" * 64)),
        )
        self.refused(
            "tells of a fault: private bytes grew",
            lambda: self.record(self.numbers(wrong=["private bytes grew"])),
        )
        self.refused(
            "no numbers of measure",
            lambda: self.record([f for f in self.numbers() if f.stem != "measure"]),
        )
        self.assertFalse(package.page("0.9.0", self.app).exists())
        self.record()
        whole = package.page("0.9.0", self.app).read_bytes()
        full = mock.patch.object(
            package.os, "replace", side_effect=OSError(errno.ENOSPC, "full")
        )
        with full, self.assertRaises(OSError):
            self.record()
        self.assertEqual(package.page("0.9.0", self.app).read_bytes(), whole)
        self.assertEqual(len(list(package.page("0.9.0", self.app).parent.iterdir())), 1)

    def test_check_refuses(self):
        self.make()
        self.refused("no record of", self.check)
        self.record()
        commit(self.app)
        # Another archive and its checksum, both replaced.
        archive, _, files = package.pair(self.out)
        whole = {f.name: f.read_bytes() for f in self.out.iterdir()}
        data = package.zipped(
            (2026, 1, 1, 0, 0, 0), files | {"Sudoku.exe": b"MZ another"}
        )
        archive.write_bytes(data)
        put(
            self.out,
            archive.name + ".sha256",
            f"{hashlib.sha256(data).hexdigest()}  {archive.name}\n",
        )
        self.refused("of another archive", self.check)
        for name, was in whole.items():
            (self.out / name).write_bytes(was)
        self.check()
        # What goes into it has changed since.
        for name, words in (
            ("src/main.c", "stale: src/main.c"),
            ("docs/guide/files.md", "pages that README.txt"),
        ):
            was = (self.app / name).read_text(encoding="utf-8")
            put(self.app, name, was + "\nOne more thing.\n")
            self.refused(words, self.check)
            put(self.app, name, was)
        put(
            self.app,
            "README.md",
            (self.app / "README.md").read_text(encoding="utf-8") + "\nA later stamp.\n",
        )
        self.check()  # which README.txt does not hold

    def test_the_clean_windows_is_told_the_digest_of_the_record(self):
        archive, digest, _ = self.make()
        with mock.patch.object(
            package, "page", lambda version: self.folder / "page.md"
        ):
            self.refused(
                "write it first",
                lambda: clean_windows.expected(archive, digest, False),
            )
            self.assertEqual(clean_windows.expected(archive, digest, True), digest)
            rows = ("Archive", "Sudoku.exe", "Sudoku", "Impossible SDK")
            page = "".join(f"| {row} | `{n}a` |\n" for n, row in enumerate(rows))
            put(self.folder, "page.md", page)
            # Both files beside each other were replaced, and the record was not.
            self.assertEqual(clean_windows.expected(archive, digest, False), "0a")

    def test_the_published_source_is_what_counts(self):
        self.make()
        self.record()
        commit(self.app)
        put(self.app, "src/main.c", "/* another */\n")
        wrong = commit(self.app)
        git(self.app, "checkout", "-q", "HEAD~1")
        put(self.sdk, "src/text.c", "/* another */\n")
        wrong_sdk = commit(self.sdk)

        def changed(commit, sdk_commit):
            """The right commit in name, with one changed byte."""
            for data in package.from_history(commit, sdk_commit):
                copy = io.BytesIO()
                with (
                    zipfile.ZipFile(io.BytesIO(data)) as old,
                    zipfile.ZipFile(copy, "w") as new,
                ):
                    new.comment = old.comment
                    for name in old.namelist():
                        new.writestr(
                            name,
                            old.read(name)
                            + (b"/**/" if name.endswith("src/main.c") else b""),
                        )
                yield copy.getvalue()

        for sources, words in (
            (
                lambda one, sdk: package.from_history(wrong, sdk),
                f"is of commit {wrong}, not",
            ),
            (
                lambda one, sdk: package.from_history(one, wrong_sdk),
                f"is of commit {wrong_sdk}, not",
            ),
            (changed, "the published source gives another program"),
        ):
            with self.subTest(words):
                self.refused(words, lambda sources=sources: self.check(sources))

        def gone(url, timeout):
            raise OSError("HTTP Error 404: Not Found")

        with mock.patch.object(package.urllib.request, "urlopen", gone):
            self.refused(
                f"{self.commit}.zip does not give the source",
                lambda: self.check(package.from_github),
            )


ABOUT = r"""
import base64, ctypes, json, sys
from ctypes import wintypes as w
exe = sys.argv[1]
version = ctypes.WinDLL("version")
size = version.GetFileVersionInfoSizeW(exe, None)
data = ctypes.create_string_buffer(size)
assert version.GetFileVersionInfoW(exe, 0, size, data)
def value(name):
    at, length = ctypes.c_void_p(), w.UINT()
    ok = version.VerQueryValueW(data, "\\StringFileInfo\\040904b0\\" + name, ctypes.byref(at), ctypes.byref(length))
    return ctypes.wstring_at(at, length.value - 1) if ok else None
said = {name: value(name) for name in sys.argv[2].split(",")}
user, gdi = ctypes.WinDLL("user32"), ctypes.WinDLL("gdi32")
class Info(ctypes.Structure):
    _fields_ = [("icon", w.BOOL), ("x", w.DWORD), ("y", w.DWORD), ("mask", w.HBITMAP), ("colour", w.HBITMAP)]
class Head(ctypes.Structure):
    _fields_ = [("size", w.DWORD), ("wide", w.LONG), ("high", w.LONG), ("planes", w.WORD), ("bits", w.WORD),
                ("rest", w.DWORD * 6)]
user.PrivateExtractIconsW.argtypes = [w.LPCWSTR] + [ctypes.c_int] * 3 + [ctypes.POINTER(w.HICON), ctypes.POINTER(w.UINT), w.UINT, w.UINT]
user.GetIconInfo.argtypes = [w.HICON, ctypes.POINTER(Info)]
user.GetDC.restype = w.HDC
user.GetDC.argtypes = [w.HWND]
gdi.GetDIBits.argtypes = [w.HDC, w.HBITMAP, w.UINT, w.UINT, ctypes.c_void_p, ctypes.c_void_p, w.UINT]
for wide in map(int, sys.argv[3].split(",")):
    icon, number, info = w.HICON(), w.UINT(), Info()
    assert user.PrivateExtractIconsW(exe, 0, wide, wide, ctypes.byref(icon), ctypes.byref(number), 1, 0) == 1
    assert user.GetIconInfo(icon, ctypes.byref(info))
    head = Head(ctypes.sizeof(Head), wide, -wide, 1, 32)
    pixels = ctypes.create_string_buffer(wide * wide * 4)
    assert gdi.GetDIBits(user.GetDC(None), info.colour, 0, wide, pixels, ctypes.byref(head), 0) == wide
    said[str(wide)] = base64.b64encode(pixels.raw).decode()
print(json.dumps(said))
"""


def png(file):
    """The width and the red, green, blue and alpha of each pixel of a PNG as Impossible Brand writes them."""
    data, at, packed = file.read_bytes(), 8, b""
    while at < len(data):
        length, kind = struct.unpack(">I4s", data[at : at + 8])
        body = data[at + 8 : at + 8 + length]
        if kind == b"IHDR":
            wide, high, *form = struct.unpack(">IIBBBBB", body)
            assert form == [8, 6, 0, 0, 0], form
        packed += body if kind == b"IDAT" else b""
        at += length + 12
    raw, line, above, pixels = zlib.decompress(packed), wide * 4, bytes(wide * 4), []
    for y in range(high):
        way, row = raw[y * (line + 1)], bytearray(raw[y * (line + 1) + 1 :][:line])
        for i in range(line):
            a, b = row[i - 4] if i > 3 else 0, above[i]
            c = above[i - 4] if i > 3 else 0
            near = min((a, b, c), key=lambda v: abs(a + b - c - v))
            row[i] = (row[i] + (0, a, b, (a + b) // 2, near)[way]) & 255
        above = bytes(row)
        pixels += [tuple(row[i : i + 4]) for i in range(0, line, 4)]
    return wide, pixels


class About(unittest.TestCase):
    """What Windows shows of the program."""

    @needs_windows
    def test_version_and_icon(self):
        app = json.loads((ROOT / "app.json").read_text(encoding="utf-8"))
        changes = (ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
        wanted = make_resource.fields(app, changes)
        icon = (ROOT / "identity/icon.ico").read_bytes()
        sizes = [icon[6 + 16 * i] or 256 for i in range(icon[4])]
        self.assertLessEqual({16, 20, 24, 32, 40, 48, 64, 256}, set(sizes))
        done = subprocess.run(
            [
                *(windows_python(), "-I", "-c", ABOUT),
                *(native(BUILD / "Sudoku.exe"), ",".join(wanted)),
                ",".join(map(str, sizes)),
            ],
            check=False,
            capture_output=True,
            text=True,
            timeout=60,
        )
        self.assertEqual(done.returncode, 0, done.stderr)
        said = json.loads(done.stdout)
        self.assertEqual({name: said[name] for name in wanted}, wanted)
        self.assertEqual(said["FileVersion"], app["version"])
        self.assertEqual(
            re.search(r"^## (\S+) \(", changes, re.MULTILINE)[1], app["version"]
        )
        self.assertIn("GPL-3.0-only", said["LegalCopyright"])
        for size in sizes:
            shown = base64.b64decode(said[str(size)])
            shown = [
                (shown[i + 2], shown[i + 1], shown[i], shown[i + 3])
                for i in range(0, len(shown), 4)
            ]
            self.assertGreater(sum(p[3] > 0 for p in shown), size * size / 4, size)
            if size in (64, 256):
                wide, brand = png(ROOT / f"identity/icon-{size}.png")
                self.assertEqual(wide, size)
                other = [
                    (a, b)
                    for a, b in zip(shown, brand, strict=True)
                    if a != b and (a[3] or b[3])
                ]
                self.assertEqual(other, [], f"{len(other)} pixels at {size}")

    def test_another_app_json_is_another_resource(self):
        app = json.loads((ROOT / "app.json").read_text(encoding="utf-8"))
        changes = (ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
        said = make_resource.resource(app, changes)
        for name in ("version", "publisher", "label", "name"):
            changed = {**app, name: "9.8.7" if name == "version" else "Another"}
            self.assertNotEqual(make_resource.resource(changed, changes), said, name)
        with self.assertRaisesRegex(SystemExit, "cannot stand"):
            make_resource.resource({**app, "label": "Sud\\oku"}, changes)


if __name__ == "__main__":
    unittest.main()
