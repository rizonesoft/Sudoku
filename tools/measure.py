#!/usr/bin/env python3
"""Measure how fast the released Sudoku.exe opens, what it takes and that it rests.

    python3 tools/measure.py [--program build/linux/Sudoku.exe] [--starts 20] [--json FILE]

Twenty starts, half of them with a kept puzzle whose whole history is full, on the SDK's private desktop: from the call that
makes the process until its window is painted and answers. Ten seconds later its memory, and then ten seconds of rest.

Exit code: 0 when each is within its limit, 1 when one is not, and 2 when it could not be measured.
"""

import argparse
import ctypes
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

STARTS = 20
START_MS = 300
PAGE_MS = 2000
MEMORY = 40 * 1000 * 1000
REST_SECONDS = 10
QUIET_WITHIN = 60  # seconds, or it never rests


def _total_memory_gb():
    class MemoryStatusEx(ctypes.Structure):
        _fields_ = [
            ("dwLength", ctypes.c_uint32),
            ("dwMemoryLoad", ctypes.c_uint32),
            ("ullTotalPhys", ctypes.c_uint64),
            ("ullAvailPhys", ctypes.c_uint64),
            ("ullTotalPageFile", ctypes.c_uint64),
            ("ullAvailPageFile", ctypes.c_uint64),
            ("ullTotalVirtual", ctypes.c_uint64),
            ("ullAvailVirtual", ctypes.c_uint64),
            ("ullAvailExtendedVirtual", ctypes.c_uint64),
        ]

    status = MemoryStatusEx()
    status.dwLength = ctypes.sizeof(status)
    if ctypes.WinDLL("kernel32").GlobalMemoryStatusEx(ctypes.byref(status)):
        return round(status.ullTotalPhys / (1024**3), 1)
    return None


def machine():
    """What the numbers were measured on, without the name of the machine or of a person."""
    import winreg

    def value(key, name):
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, key) as opened:
            return winreg.QueryValueEx(opened, name)[0]

    windows = r"SOFTWARE\Microsoft\Windows NT\CurrentVersion"
    processor = value(
        r"HARDWARE\DESCRIPTION\System\CentralProcessor\0", "ProcessorNameString"
    )
    info = {
        "processor": processor.strip(),
        "windows": f"Windows 11, build {value(windows, 'CurrentBuild')}.{value(windows, 'UBR')}",
    }
    if (mem := _total_memory_gb()) is not None:
        info["memory_gb"] = mem
    return info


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
            lambda: app.names().get("Notes", False),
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


def scheduler_waits(samples=3):
    """Measure how long a 1 ms sleep overshoots while threads wait for the processor."""
    waits = []
    for _ in range(samples):
        start = time.perf_counter()
        time.sleep(0.001)
        waits.append((time.perf_counter() - start) * 1000 - 1)
    return waits


def check_busy(found, waits, too_busy):
    """Raise NotMeasured via too_busy when a timing failure happens on a contended machine."""
    if any(line.startswith(("the window took", "the puzzle took")) for line in judge(found)):
        too_busy(waits)


def inside(options):
    sys.path.insert(0, str(Path(options.sdk) / "tools"))
    import private_desktop
    import program_limits

    private_desktop.require_private_job()
    import drive
    drive.own_pixels()
    mine = drive.persons_file()
    found, waits = {"starts": [], "pages": [], **machine()}, []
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
            waits += scheduler_waits()
            app, shown, ready = one_start(
                program, client, home, kept if i % 2 else None
            )
            found["starts"].append(shown)
            found["pages"].append(ready)
            if i < options.starts - 2:
                app.close()
                continue
            try:  # the last two, one new and one kept: memory at 100% and 300%, and that they rest
                app.client_pixels(450, 656)
                time.sleep(REST_SECONDS)
                counts_100 = app.counts()
                app.client_pixels(1350, 1968)
                time.sleep(1)
                counts_300 = app.counts()
                idle = rest(app)
                found["kept" if i % 2 else "new"] = {
                    "100%": counts_100,
                    "300%": counts_300,
                    "processor seconds at rest": idle,
                }
                app.close()
            finally:
                app.stop()
    if drive.persons_file() != mine:
        raise drive.Failed("the kept puzzle of whoever runs this has changed")
    try:
        check_busy(found, waits, program_limits.too_busy)
    except program_limits.NotMeasured as why:
        print(f"not measured: {why}", file=sys.stderr)
        return 2
    print("FOUND " + json.dumps(found), flush=True)
    return 0


def judge(found):
    """What is over its limit, in words."""
    wrong = []
    slow = sorted(found["starts"])[-2]
    if slow >= START_MS:
        wrong.append(f"the window took {slow:.1f} ms, and under {START_MS} are allowed")
    slow = sorted(found["pages"])[-2]
    if slow >= PAGE_MS:
        wrong.append(f"the puzzle took {slow:.1f} ms, and under {PAGE_MS} are allowed")
    for which in ("new", "kept"):
        for scale in ("100%", "300%"):
            for name in ("private bytes", "private working set"):
                value = found[which][scale][name]
                if value >= MEMORY:
                    wrong.append(
                        f"{which} ({scale}): {name} are {value / 1e6:.1f} MB, and under 40 are allowed"
                    )
        if found[which]["processor seconds at rest"] > 0:
            wrong.append(f"{which}: it used the processor while nothing happened")
    return wrong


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
    parser.add_argument(
        "--archive",
        action="store_true",
        help="measure an executable extracted from a release archive",
    )
    parser.add_argument("--commit", help="source commit SHA to record")
    parser.add_argument("--inside", action="store_true", help=argparse.SUPPRESS)
    parser.add_argument("--client", help=argparse.SUPPRESS)
    parser.add_argument("--sdk", help=argparse.SUPPRESS)
    options = parser.parse_args()
    if options.starts < 4 or options.starts % 2:
        parser.error("--starts: an even number of at least 4")
    if options.inside:
        return inside(options)
    sys.path.insert(0, str(ROOT))
    from tools.windows_test import (
        build_client,
        launcher,
        native,
        released,
        run_windows,
        windows_python,
    )

    if not options.planted and not options.archive and (wrong := released(options.program)):
        print(f"not measured: {wrong}", file=sys.stderr)
        return 2
    if options.archive and not options.program.is_file():
        print(f"not measured: {options.program} is not there", file=sys.stderr)
        return 2
    program_sha256 = (
        hashlib.sha256(options.program.read_bytes()).hexdigest()
        if options.program.is_file()
        else None
    )

    sdk = Path(launcher()["__file__"]).parents[1]
    with tempfile.TemporaryDirectory() as folder:
        client = build_client(Path(folder))
        command = [
            windows_python(),
            "-B",
            native(Path(__file__)),
            "--inside",
            "--program",
            native(options.program),
        ]
        command += [
            "--client",
            native(client),
            "--sdk",
            native(sdk),
            "--starts",
            str(options.starts),
        ]
        try:
            done = run_windows(
                command,
                capture_output=True,
                text=True,
                timeout=600,
                normal_priority=True,
            )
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
    commit = options.commit
    if not commit:
        git = subprocess.run(
            ["git", "rev-parse", "HEAD"],
            cwd=ROOT,
            capture_output=True,
            text=True,
            check=False,
        )
        commit = git.stdout.strip() if git.returncode == 0 else None
    found["program_sha256"] = program_sha256
    found["commit"] = commit
    found["command"] = " ".join(sys.argv)
    found["measured_at"] = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    wrong = judge(found)
    if options.json and not wrong:
        options.json.write_text(json.dumps(found, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(found, indent=2))
    print("\n".join(wrong) or "within every limit")
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
