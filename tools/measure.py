#!/usr/bin/env python3
"""Measure how fast the released Sudoku.exe opens, what it takes and that it rests.

    python3 tools/measure.py [--program build/linux/Sudoku.exe] [--starts 20] [--json FILE]

--program also takes the archive of a release, and --json writes the numbers for tools/package.py --record.

Twenty starts, half of them with a kept puzzle whose whole history is full, on the SDK's private desktop: from the call that
makes the process until its window is painted and answers. Ten seconds later its memory, and then ten seconds of rest.

Exit code: 0 when each is within its limit, 1 when one is not, and 2 when it could not be measured.
"""

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

STARTS = 20
START_MS = 300
PAGE_MS = 2000
MEMORY = 40 * 1000 * 1000
REST_SECONDS = 10
QUIET_WITHIN = 60  # seconds, or it never rests


def one_start(program, client, home, kept):
    """The milliseconds until the window answers after its first frame, and until the puzzle stands there."""
    import drive

    if kept:
        folder = Path(home) / "Sudoku"
        folder.mkdir(parents=True)
        shutil.copyfile(kept, folder / "puzzle.sdk")
    app = drive.Sudoku(program, None, home, quick=True)
    try:
        shown = app.first_frame()
        app.listen(client)
        app.wait(
            lambda: "Notes" in app.names() and app.names()["Notes"],
            "no puzzle came",
            60,
        )
        ready = (time.perf_counter() - app.started) * 1000
        return app, shown, ready
    except BaseException:
        app.stop()
        raise


def full_history(program, client, home):
    """The kept puzzle that takes longest to read: a thousand steps, each of which can be taken back."""
    import drive

    home.mkdir()
    app = drive.Sudoku(program, client, home)
    try:
        app.wait(lambda: "Undo" in app.names(), "no puzzle came", 60)
        app.key("C", 1000)
        app.close()
    finally:
        app.stop()
    size = app.kept.stat().st_size
    if size < 100_000:
        raise drive.Failed(
            f"a thousand steps are kept in {size} bytes, so they are not all there"
        )
    return app.kept


def rest(app):
    """What it uses in ten seconds once it has stopped working: its stock of puzzles is made first."""
    end = time.monotonic() + QUIET_WITHIN
    before = app.processor()
    while time.monotonic() < end:
        time.sleep(3)
        now = app.processor()
        if now == before:
            break
        before = now
    looks = []
    while (
        len(looks) < 3 and 0 not in looks
    ):  # one tick of the clock is charged to whoever runs at that moment
        before = app.processor()
        time.sleep(REST_SECONDS)
        looks.append(app.processor() - before)
    return min(looks)


def inside(options):
    import drive

    drive.own_pixels()
    mine = drive.persons_file()
    found = {"starts": [], "pages": [], "machine": drive.machine()}
    with tempfile.TemporaryDirectory(
        prefix="sudoku-measure-", ignore_cleanup_errors=True
    ) as folder:
        # From a disk of Windows, as a person has it, and not over the bridge to WSL.
        program = Path(folder) / options.program.name
        client = Path(folder) / "uia-client.exe"
        shutil.copyfile(options.program, program)
        shutil.copyfile(options.client, client)
        kept = full_history(program, client, Path(folder) / "played")
        for i in range(options.starts):
            home = Path(folder) / str(i)
            home.mkdir()
            app, shown, ready = one_start(
                program, client, home, kept if i % 2 else None
            )
            found["starts"].append(round(shown, 1))
            found["pages"].append(round(ready, 1))
            if i < options.starts - 2:
                app.close()
                continue
            try:  # the last two, one new and one kept: what they take, and that they rest
                time.sleep(REST_SECONDS)
                look = app.counts()
                look["processor seconds at rest"] = rest(app)
                found["kept" if i % 2 else "new"] = look
                app.close()
            finally:
                app.stop()
    if drive.persons_file() != mine:
        raise drive.Failed("the kept puzzle of whoever runs this has changed")
    print("FOUND " + json.dumps(found), flush=True)
    return 0


def judge(found):
    """What is over its limit, in words."""
    wrong = []
    slow = sorted(found["starts"])[-2]
    if slow > START_MS:
        wrong.append(f"the window took {slow:.0f} ms, and {START_MS} are allowed")
    slow = sorted(found["pages"])[-2]
    if slow > PAGE_MS:
        wrong.append(f"the puzzle took {slow:.0f} ms, and {PAGE_MS} are allowed")
    for which in ("new", "kept"):
        for name in ("private bytes", "private working set"):
            if found[which][name] > MEMORY:
                wrong.append(
                    f"{which}: {name} are {found[which][name] / 1e6:.1f} MB, and 40 are allowed"
                )
        if found[which]["processor seconds at rest"] > 0:
            wrong.append(f"{which}: it used the processor while nothing happened")
    return wrong


def rows(found):
    """What the record of a release says of these numbers."""
    starts, pages = sorted(found["starts"]), sorted(found["pages"])
    said = [
        ["Start to the first picture, slowest but one", f"{starts[-2]:.0f} ms"],
        ["Start to the puzzle, slowest but one", f"{pages[-2]:.0f} ms"],
    ]
    for which, words in (("new", "a new puzzle"), ("kept", "a full history")):
        for name in ("private bytes", "private working set"):
            size = found[which][name] / 1e6
            said.append([f"{name.capitalize()}, {words}", f"{size:.1f} MB"])
        rest = found[which]["processor seconds at rest"] * 1000
        said.append([f"Processor in ten seconds of rest, {words}", f"{rest:.0f} ms"])
    return said


def main():
    build = Path(
        os.environ.get(
            "IMPOSSIBLE_BUILD",
            ROOT / "build" / ("windows" if os.name == "nt" else "linux"),
        )
    )
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--program", type=Path, default=build / "Sudoku.exe")
    parser.add_argument("--json", type=Path)
    parser.add_argument("--starts", type=int, default=STARTS)
    parser.add_argument(
        "--planted", action="store_true", help="it is no released program"
    )
    parser.add_argument("--inside", action="store_true", help=argparse.SUPPRESS)
    parser.add_argument("--client", help=argparse.SUPPRESS)
    options = parser.parse_args()
    if options.starts < 4 or options.starts % 2:
        parser.error("--starts: an even number of at least 4")
    if options.inside:
        return inside(options)
    sys.path.insert(0, str(ROOT))
    from tools.windows_test import (
        build_client,
        native,
        released,
        run_windows,
        windows_python,
    )

    archive = options.program.suffix == ".zip"
    if not options.planted and not archive and (wrong := released(options.program)):
        print(f"not measured: {wrong}", file=sys.stderr)
        return 2

    with tempfile.TemporaryDirectory() as folder:
        if archive:
            from tools.package import taken_out

            options.program = taken_out(options.program, Path(folder))
        digest = hashlib.sha256(options.program.read_bytes()).hexdigest()
        client = build_client(Path(folder))
        command = [
            windows_python(),
            "-B",
            native(Path(__file__)),
            "--inside",
            "--program",
            native(options.program),
        ]
        command += ["--client", native(client), "--starts", str(options.starts)]
        try:
            done = run_windows(command, capture_output=True, text=True, timeout=600)
        except subprocess.TimeoutExpired:
            print("not measured: no end within ten minutes", file=sys.stderr)
            return 2
    lines = [line[6:] for line in done.stdout.splitlines() if line.startswith("FOUND ")]
    if done.returncode or not lines:
        said = done.stderr.strip()[-1500:] or f"exit {done.returncode}"
        print(f"not measured: {said}", file=sys.stderr)
        return 2
    try:
        found = json.loads(lines[-1])
    except ValueError:
        print("not measured: its answer stops half way", file=sys.stderr)
        return 2
    print(json.dumps(found, indent=2))
    wrong = judge(found)
    if options.json:
        said = {"tool": "measure", "program": digest, "wrong": wrong}
        said |= {"machine": found["machine"], "rows": rows(found)}
        options.json.write_text(json.dumps(said, indent=1) + "\n", encoding="utf-8")
    print("\n".join(wrong) or "within every limit")
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
