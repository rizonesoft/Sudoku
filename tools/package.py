#!/usr/bin/env python3
"""Pack the released program with its licence and the notices of everything in it.

    python3 tools/package.py                       build the newest commit, and pack it into build/release
    python3 tools/package.py --record NUMBERS...   join the numbers of the tools to docs/releases/<version>.md
    python3 tools/package.py --check               the archive, its record and the published source agree

The program is always built from a copy of the commit and of the SDK that it names, in a new folder, so nothing that lies
about can get in. The same commit gives the same bytes, wherever and whenever it is packed. The linker says which parts
are in the program and the compiler which files each has read: one that nobody has given a notice ends the run.
"""

import argparse
import contextlib
import hashlib
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.whole import publish

SOURCE = "https://github.com/rizonesoft/Sudoku"
SDK_SOURCE = "https://github.com/rizonesoft/ImpossibleSDK"
OUT = ROOT / "build/release"
BUILD_COMMAND = ("../SDK/tools/app_build.py", ".", "--any-sdk", "--no-test")
TOOLS = ("soak", "measure", "clean_windows")  # each leaves its numbers for the record
# What the archive is made of, besides the parts of the pages that readme_text() takes.
INPUTS = (
    "src",
    "engine",
    "assets",
    "identity",
    "CMakeLists.txt",
    "app.json",
    "sdk.json",
    "CHANGELOG.md",
    "LICENSE",
)
INPUTS += ("tools/make_resource.py", "tools/package.py")

# Whose work a file is: where it lies, the name of the notice in licenses/, and its text as its maker wrote it.
# A file can need two. The first group is Sudoku's own, under LICENSE.txt.
SUDOKU = ("app/src/", "app/engine/", "app/identity/", "build/about/")
NOTICES = (
    ("sdk/", "Impossible-SDK.txt", "sdk/LICENSE"),
    ("build/generated/", "Impossible-SDK.txt", "sdk/LICENSE"),
    ("sdk/ui/", "WinUI.txt", "sdk/licenses/WinUI.txt"),
    ("sdk/ui/icon", "Impossible-Symbols.txt", "sdk/LICENSE"),
    ("sdk/parts/unicode/", "Unicode.txt", "sdk/licenses/UNICODE-LICENSE-V3.txt"),
    ("app/assets/fonts/SeleniumUI-", "Selenium-UI.txt", "app/assets/fonts/OFL.txt"),
)
NOT_SUDOKUS = (
    "sdk/parts/crt/",
    "sdk/third_party/",
)  # nothing there has been given a notice yet
HEADER = re.compile(
    r"/llvm-mingw-[^/]+/.*\.(h|inc)$"
)  # what a compiler's header declares is not in the program


def sha(data):
    return hashlib.sha256(data).hexdigest()


def linked(text):
    """The names of the objects whose code or data stands in the program: its own, and those of the SDK's libraries."""
    own, sdk = set(), set()
    for size, path in re.findall(
        r"^[0-9a-f]+ ([0-9a-f]+) +\d+ +(\S.*?):\(\S*\)$", text, re.MULTILINE
    ):
        if int(size, 16) and not path.startswith("internal .obj file created from"):
            staged = "/" in path or "\\" in path  # what CMake names itself has a folder
            (own if staged else sdk).add(re.split(r"[/\\]", path)[-1])
    if "main.c.obj" not in own or not sdk:
        raise SystemExit("error: the linker's map does not show what is in the program")
    return own, sdk


def read_files(build):
    """What ninja knows of each object: the files that the compiler read for it, fonts and pictures among them."""
    ninja = re.search(
        r"^CMAKE_MAKE_PROGRAM:\w+=(.+)$",
        (build / "CMakeCache.txt").read_text(encoding="utf-8"),
        re.MULTILINE,
    )
    return subprocess.check_output(
        [ninja[1], "-C", str(build), "-t", "deps"], text=True, encoding="utf-8"
    )


def ingredients(text, own, sdk_parts, places):
    """Every file that went into the program, by the place that it lies in: app/, sdk/ or build/."""
    objects = {}
    for block in text.split("\n\n"):
        name, _, files = block.strip().partition(": #deps ")
        if files:
            objects[name.replace("\\", "/")] = [
                line.strip().replace("\\", "/") for line in files.splitlines()[1:]
            ]
    found = set()
    for name, inside in [(n, "CMakeFiles/Sudoku.dir/") for n in own] + [
        (n, "CMakeFiles/Impossible") for n in sdk_parts
    ]:
        of = [
            files
            for o, files in objects.items()
            if o.startswith(inside) and o.endswith("/" + name)
        ]
        if not any(of):
            raise SystemExit(f"error: nobody knows whose {name} is")
        found.update(file for files in of for file in files)
    named = set()
    for file in found:
        for place, folder in places.items():
            if file.startswith(folder.as_posix() + "/"):
                named.add(f"{place}/{file[len(folder.as_posix()) + 1 :]}")
                break
        else:
            if not HEADER.search(file):
                raise SystemExit(f"error: nobody knows whose {file} is")
    return named


def resource_files(build):
    """What the resource takes in: only the icon, which has to be that of identity/."""
    script = (build / "about/Sudoku.rc").read_text(encoding="utf-8")
    files = re.findall(
        r'^\s*\S+\s+(?!VALUE|BLOCK)[A-Z]+\s+"([^"]+)"\s*$', script, re.MULTILINE
    )
    return [build / "about" / file for file in files]


def notices(files, places):
    """The texts for licenses/, by name."""
    texts = {}
    for file in sorted(files):
        needs = [
            (name, text) for place, name, text in NOTICES if file.startswith(place)
        ]
        if file.startswith(NOT_SUDOKUS) or not (needs or file.startswith(SUDOKU)):
            raise SystemExit(f"error: {file} is in the program and has no notice")
        for name, text in needs:
            place, _, rest = text.partition("/")
            path = places[place] / rest
            try:
                texts[name] = path.read_bytes()
            except OSError:
                raise SystemExit(f"error: the notice {name} is not there") from None
            if len(texts[name]) < 200:
                raise SystemExit(f"error: the notice {name} is not whole")
    return texts


def date(changes, version):
    """The day of the version, which stands in the archive instead of the moment of packing."""
    found = re.search(
        rf"^## {re.escape(version)} \((\d{{4}})-(\d\d)-(\d\d)\)$", changes, re.MULTILINE
    )
    if not found:
        raise SystemExit(f"error: CHANGELOG.md does not tell of {version}")
    return tuple(int(n) for n in found.groups()) + (0, 0, 0)


def section(page, heading):
    """A part of a page as plain text, without its marks for GitHub."""
    found = re.search(
        rf"^## {re.escape(heading)}\n(.*?)(?=^## |\Z)", page, re.MULTILINE | re.DOTALL
    )
    if not found:
        raise SystemExit(
            f"error: no page has the part {heading!r}, which README.txt needs"
        )
    return f"{heading}\n{'-' * len(heading)}\n\n{plain(found[1])}"


def plain(text):
    text = re.sub(r"<!--.*?-->\n?", "", text, flags=re.DOTALL)
    text = re.sub(r"!?\[([^\]]*)\]\([^)]*\)", r"\1", text)
    return re.sub(r"\*\*|`", "", text).strip()


def readme_text(readme, files, version):
    """README.txt, from the README and the page about files. Nothing of it changes when a later section is stamped."""
    intro = re.search(r"^Sudoku for Windows with .*$", readme, re.MULTILINE)
    about = re.search(r"^Sudoku keeps one file .*$", files, re.MULTILINE)
    if not intro or not about:
        raise SystemExit("error: the pages do not begin as README.txt needs it")
    archive = f"Sudoku-{version}-windows-x64.zip"
    return "\n\n".join(
        [
            f"Sudoku {version}\n{'=' * len(f'Sudoku {version}')}",
            plain(intro[0]),
            """How do you start it?
--------------------

Unpack the whole archive into a folder of your own and open Sudoku.exe. It needs Windows 11 on x64 and nothing else. The folder may be one that nobody can write to: Sudoku writes nothing beside itself.

Windows says that it does not know the publisher, because the program is not signed. Compare the archive first, as the next part says. Then choose "More info" and "Run anyway".""",
            f"""Is this the archive that was released?
--------------------------------------

Open a terminal in the folder with the archive and type:

    certutil -hashfile {archive} SHA256

The line of 64 signs has to be the one that this page has for the archive:

    {SOURCE}/blob/main/docs/releases/{version}.md

Do not compare it with a file that lay beside the archive. Whoever replaces the one can replace the other.""",
            plain(about[0]),
            section(files, "Where is my puzzle?"),
            section(files, "How do I remove Sudoku?"),
            f"""Where is the source?
--------------------

Sudoku is free software under the GNU General Public License, version 3, which is in LICENSE.txt. SOURCE.txt says where the source of just this program is and how to build it. The folder licenses has the notices of the work of others in it.

How to play, with every key: {SOURCE}/blob/main/docs/guide/playing.md""",
        ]
    )


def source_text(version, commit, sdk_commit, program):
    return f"""Sudoku {version}: the source of just this program

Sudoku: {SOURCE}/archive/{commit}.zip
Impossible SDK: {SDK_SOURCE}/archive/{sdk_commit}.zip

Nobody needs an account for them. Unpack both beside each other, name the first folder Sudoku and the second SDK, and run
this in the folder Sudoku with Python 3.12 or later:

    python {" ".join(BUILD_COMMAND)}

It fetches the compiler itself. In WSL and Linux Python is called python3. Sudoku.exe is then in build/windows or
build/linux, and its SHA-256 is that of the program in this archive:

    {program}
"""


def contents(app, sdk, build, commit, sdk_commit):
    """The files of the archive, by name."""
    version = json.loads((app / "app.json").read_text(encoding="utf-8"))["version"]
    program = (build / "Sudoku.exe").read_bytes()
    said = (build / "Sudoku.sha256").read_text(encoding="utf-8").split()
    if sha(program) not in said:
        raise SystemExit("error: Sudoku.exe is not what the build linked")
    places = {"build": build, "app": app, "sdk": sdk}
    own, parts = linked((build / "Sudoku.map").read_text(encoding="utf-8"))
    files = ingredients(
        (build / "Sudoku.deps").read_text(encoding="utf-8"),
        own - {"Sudoku.rc.res"},
        parts,
        places,
    )
    for file in resource_files(build):
        if (
            not file.is_file()
            or file.read_bytes() != (app / "identity/icon.ico").read_bytes()
        ):
            raise SystemExit(f"error: {file.name} is in the resource and has no notice")
    found = {
        "CHANGELOG.txt": (app / "CHANGELOG.md").read_bytes(),
        "LICENSE.txt": (app / "LICENSE").read_bytes(),
        "README.txt": pages_of(app, version).encode(),
        "SOURCE.txt": source_text(version, commit, sdk_commit, sha(program)).encode(),
        "Sudoku.exe": program,
    }
    found |= {f"licenses/{name}": text for name, text in notices(files, places).items()}
    return version, date(found["CHANGELOG.txt"].decode(), version), found


def pages_of(app, version):
    pages = [
        (app / page).read_text(encoding="utf-8")
        for page in ("README.md", "docs/guide/files.md")
    ]
    return readme_text(*pages, version) + "\n"


def zipped(day, files):
    """One folder in a fixed order with one fixed time and nothing of the machine."""
    data = io.BytesIO()
    with zipfile.ZipFile(data, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for name in sorted(files):
            entry = zipfile.ZipInfo(f"Sudoku/{name}", day)
            entry.compress_type = zipfile.ZIP_DEFLATED
            entry.create_system = 0
            archive.writestr(entry, files[name], compresslevel=9)
    return data.getvalue()


def write(file, data):
    """Every byte is on the disk when this returns."""
    with open(file, "xb") as target:
        target.write(data)
        target.flush()
        os.fsync(target.fileno())


def keep(out, version, data, files):
    """Archive and checksum take the place of the old ones together. A fault at any point leaves the old pair."""
    made = out.with_name(out.name + ".new")
    shutil.rmtree(made, ignore_errors=True)  # of a run that was stopped
    made.mkdir(parents=True)
    try:
        name = f"Sudoku-{version}-windows-x64.zip"
        write(made / name, data)
        write(made / f"{name}.sha256", f"{sha(data)}  {name}\n".encode())
        _, _, back = pair(made)
        if back != files:
            raise SystemExit("error: the archive cannot be read back")
        publish(made, out)
    finally:
        shutil.rmtree(made, ignore_errors=True)
    return out / name


def pair(out):
    """The archive in a folder, its digest and its files, when the checksum beside it is right."""
    found = sorted(out.glob("Sudoku-*.zip")) if out.is_dir() else []
    if len(found) != 1:
        raise SystemExit(
            f"error: {out} has {len(found)} archives, and there has to be one"
        )
    data = found[0].read_bytes()
    beside = found[0].with_name(found[0].name + ".sha256")
    if (
        not beside.is_file()
        or beside.read_text(encoding="utf-8") != f"{sha(data)}  {found[0].name}\n"
    ):
        raise SystemExit(
            f"error: the checksum beside {found[0].name} is not that of the archive"
        )
    try:
        with zipfile.ZipFile(io.BytesIO(data)) as archive:
            files = {
                name.removeprefix("Sudoku/"): archive.read(name)
                for name in archive.namelist()
            }
    except (zipfile.BadZipFile, OSError) as error:
        raise SystemExit(f"error: {found[0].name} cannot be read: {error}") from None
    return found[0], sha(data), files


def taken_out(archive, folder):
    """The program of a release, for the tools that measure it."""
    found, _, files = pair(Path(archive).resolve().parent)
    if found.name != Path(archive).name:
        raise SystemExit(f"error: {archive} is not there")
    program = folder / "Sudoku.exe"
    program.write_bytes(files["Sudoku.exe"])
    return program


def told(files):
    """The commits of Sudoku and of the SDK that SOURCE.txt names."""
    text = files["SOURCE.txt"].decode()
    found = [
        re.search(rf"{re.escape(url)}/archive/([0-9a-f]{{40}})\.zip", text)
        for url in (SOURCE, SDK_SOURCE)
    ]
    if not all(found):
        raise SystemExit("error: SOURCE.txt does not name both commits")
    return [one[1] for one in found]


def git(*arguments, cwd=None, text=True):
    return subprocess.check_output(["git", *arguments], cwd=cwd or ROOT, text=text)


def sdk_repository():
    return Path(os.environ.get("IMPOSSIBLE_SDK_REPO", ROOT.parent / "SDK"))


def from_history(commit, sdk_commit):
    """The source of both as GitHub would give it, out of the histories on this computer."""
    for repository, one in ((ROOT, commit), (sdk_repository(), sdk_commit)):
        yield git(
            "archive",
            "--format=zip",
            "--prefix=source/",
            one,
            cwd=repository,
            text=False,
        )


def from_github(commit, sdk_commit):
    """The source of both as anybody gets it, without an account."""
    for url in (
        f"{SOURCE}/archive/{commit}.zip",
        f"{SDK_SOURCE}/archive/{sdk_commit}.zip",
    ):
        try:
            with urllib.request.urlopen(url, timeout=300) as answer:
                yield answer.read()
        except OSError as error:
            raise SystemExit(
                f"error: {url} does not give the source: {error}"
            ) from None


def unpack(data, commit, target):
    """Put the one folder of a source archive at `target`, when it is of that commit: git writes it into the archive."""
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        if archive.comment.decode() != commit:
            raise SystemExit(
                f"error: the source is of commit {archive.comment.decode() or 'unknown'}, not {commit}"
            )
        with tempfile.TemporaryDirectory(dir=target.parent) as folder:
            archive.extractall(folder)
            [only] = Path(folder).iterdir()
            only.rename(target)


@contextlib.contextmanager
def built(sources, commit, sdk_commit):
    """Build the source in a new folder with the command of SOURCE.txt. Gives the folders of program, SDK and build."""
    with tempfile.TemporaryDirectory(prefix="sudoku-package-") as folder:
        app, sdk = Path(folder).resolve() / "Sudoku", Path(folder).resolve() / "SDK"
        for data, one, target in zip(
            sources, (commit, sdk_commit), (app, sdk), strict=True
        ):
            unpack(data, one, target)
        if (
            json.loads((app / "sdk.json").read_text(encoding="utf-8"))["commit"]
            != sdk_commit
        ):
            raise SystemExit("error: the source names another commit of the SDK")
        done = run_build(app)
        if done.returncode:
            raise SystemExit(
                "error: it does not build:\n"
                + "\n".join(done.stdout.splitlines()[-30:])
            )
        build = app / "build" / ("windows" if os.name == "nt" else "linux")
        (build / "Sudoku.deps").write_text(read_files(build), encoding="utf-8")
        yield app, sdk, build


def run_build(app):
    outside = {k: v for k, v in os.environ.items() if not k.startswith("IMPOSSIBLE_")}
    command = [sys.executable, "-B", *BUILD_COMMAND]
    return subprocess.run(
        command,
        cwd=app,
        env=outside,
        check=False,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
    )


def make(out):
    if git("status", "--porcelain"):
        raise SystemExit(
            "error: there are changes without a commit, and only a commit is packed"
        )
    commit = git("rev-parse", "HEAD").strip()
    sdk_commit = json.loads(git("show", f"{commit}:sdk.json"))["commit"]
    with built(from_history(commit, sdk_commit), commit, sdk_commit) as (
        app,
        sdk,
        build,
    ):
        version, day, files = contents(app, sdk, build, commit, sdk_commit)
    data = zipped(day, files)
    target = keep(out, version, data, files)
    print(f"{target}\n{len(data)} bytes, SHA-256 {sha(data)}, commit {commit}")


def page(version, root=ROOT):
    return root / f"docs/releases/{version}.md"


def recorded(text):
    """The two commits and the two digests that a record names."""
    rows = dict(
        re.findall(
            r"^\| (Sudoku|Impossible SDK|Archive|Sudoku\.exe) \| `([0-9a-f]+)` \|$",
            text,
            re.MULTILINE,
        )
    )
    if len(rows) != 4:
        raise SystemExit("error: the record does not name two commits and two digests")
    return rows


def record(out, numbers, root=ROOT):
    """Write the page of the archive in `out`, with what the tools measured on just this program."""
    archive, digest, files = pair(out)
    version = archive.name.split("-")[1]
    program, (commit, sdk_commit) = sha(files["Sudoku.exe"]), told(files)
    found = {}
    for file in numbers:
        one = json.loads(file.read_text(encoding="utf-8"))
        if one["program"] != program:
            raise SystemExit(
                f"error: {file} has the numbers of another program, {one['program'][:12]}"
            )
        if one["wrong"]:
            raise SystemExit(
                f"error: {file} tells of a fault: {'; '.join(one['wrong'])}"
            )
        found[one["tool"]] = one
    if missing := set(TOOLS) - set(found):
        raise SystemExit(f"error: there are no numbers of {', '.join(sorted(missing))}")
    rows = "\n".join(
        f"| {what} | {value} |" for tool in TOOLS for what, value in found[tool]["rows"]
    )
    machines = sorted({found[tool]["machine"] for tool in TOOLS})
    text = f"""# Sudoku {version}

This is the record of `{archive.name}`. Compare the archive that you have with the digest here before you unpack it: `certutil -hashfile {archive.name} SHA256`.

| What | SHA-256 or commit |
| ---- | ----------------- |
| Archive | `{digest}` |
| Sudoku.exe | `{program}` |
| Sudoku | `{commit}` |
| Impossible SDK | `{sdk_commit}` |

## What was measured on this program?

`tools/soak.py`, `tools/measure.py` and `tests/clean_windows.py` took `Sudoku.exe` out of this archive. [Speed](../performance.md) says how each is measured and what its limit is.

| What | Measured |
| ---- | -------- |
{rows}

Measured on: {"; ".join(machines)}.
"""
    target = page(version, root)
    target.parent.mkdir(parents=True, exist_ok=True)
    staged = target.with_suffix(".part")
    try:
        staged.write_text(text, encoding="utf-8")
        os.replace(staged, target)
    finally:
        staged.unlink(missing_ok=True)
    print(target)


def check(out, root=ROOT, sources=from_github):
    """Fail by name when archive, record, the files as they are now and the published source do not agree."""
    archive, digest, files = pair(out)
    version = archive.name.split("-")[1]
    if not page(version, root).is_file():
        raise SystemExit(f"error: there is no record of {version}")
    named = recorded(page(version, root).read_text(encoding="utf-8"))
    commit, sdk_commit = told(files)
    if named != {
        "Archive": digest,
        "Sudoku.exe": sha(files["Sudoku.exe"]),
        "Sudoku": commit,
        "Impossible SDK": sdk_commit,
    }:
        raise SystemExit(
            f"error: the record of {version} is of another archive than {archive}"
        )
    if changed := git("diff", "--name-only", commit, "--", *INPUTS, cwd=root).split():
        raise SystemExit(
            f"error: the record is stale: {', '.join(changed)} changed after {commit[:12]}"
        )
    if pages_of(root, version).encode() != files["README.txt"]:
        raise SystemExit(
            "error: the record is stale: the pages that README.txt is made from have changed"
        )
    with built(sources(commit, sdk_commit), commit, sdk_commit) as (app, sdk, build):
        if sha((build / "Sudoku.exe").read_bytes()) != named["Sudoku.exe"]:
            raise SystemExit("error: the published source gives another program")
        _, day, again = contents(app, sdk, build, commit, sdk_commit)
    if sha(zipped(day, again)) != digest:
        raise SystemExit("error: the published source gives another archive")
    print(
        f"{archive.name} is what its record says, and what the published source of {commit[:12]} gives"
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", type=Path, default=OUT)
    what = parser.add_mutually_exclusive_group()
    what.add_argument("--record", type=Path, nargs="+", metavar="NUMBERS")
    what.add_argument("--check", action="store_true")
    options = parser.parse_args()
    if os.name == "nt":
        raise SystemExit(
            "error: run it in WSL: Windows cannot change two files in one step"
        )
    out = options.out.resolve()
    if options.record:
        record(out, options.record)
    elif options.check:
        check(out)
    else:
        make(out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
