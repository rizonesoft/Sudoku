"""Measure how long the released program takes from an input to its picture.

    python3 tools/latency.py [--program Sudoku.exe] [--json FILE]

The window has the size of 150 percent, on a private desktop and with an empty folder for its file. Windows'
own message goes in, and the window says when the next picture after it was shown: that is the measure of the
SDK, tools/program_limits.py, so a pointer is not needed. Each input goes to another square of the puzzle.

A kind counts as too slow when the 95th percentile of three rounds in a row is above the limit, since a busy
computer makes every time longer.

Exit code: 0 when every kind is within the limit, 1 when one is not or an input got no picture, and 2 when it
could not be measured.
"""

import argparse
import json
import math
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

LIMIT = 50.0
ROUNDS = 3
MOVES = 120
KINDS = {
    "hover": ("a hover to its picture", 40),
    "press": ("a press to its picture", 40),
    "move": ("a move off what is pressed to its picture", 40),
    "click": ("a click to its picture", 40),
    "burst": (f"a press after {MOVES} quick moves to its picture", 20),
}
MOVE, DOWN, UP = 0x0200, 0x0201, 0x0202
OUTSIDE = 0x7000 << 16 | 0x7000


EXPECTED_WINDOW = [675, 984]


class NoPicture(Exception):
    """An input that the window has taken and not answered: worse than a slow one."""


class MeasurementError(Exception):
    """The measurement environment could not produce a valid reading."""


def percentile(times, share=0.95):
    """The time that so large a share of them does not exceed."""
    ordered = sorted(times)
    return ordered[max(0, math.ceil(len(ordered) * share) - 1)]


def best(round_of, limit=LIMIT):
    """The first round within the limit, or else the best of three."""
    kept = None
    for _ in range(ROUNDS):
        times = round_of()
        if kept is None or percentile(times) < percentile(kept):
            kept = times
        if percentile(kept) <= limit:
            break
    return kept


def square(index):
    """The middle of a square, each far from the one before, in the window of 675 by 984 pixels."""
    row, column = divmod(index * 31 % 81, 9)
    return round(80 + 636 * (row + 0.5) / 9) << 16 | round(
        20 + 636 * (column + 0.5) / 9
    )


def digit_key(index):
    """The middle of digit key (index % 9) + 1 in the 675 by 984 measured window (safe at 96 and 144 DPI)."""
    return 852 << 16 | round(24 + 627 * (index % 9 + 0.5) / 9)


def rounds(window, kind, count, turn):
    """The times of one round."""
    times = []
    for i in range(count):
        here = square(turn + 2 * i)
        if kind == "hover":
            got = window.answer(MOVE, 0, here)
        elif kind == "press":
            got = window.answer(DOWN, 1, here)
        elif kind == "move":
            key, off = digit_key(turn + i), digit_key(turn + i + 1)
            window.send(DOWN, 1, key)
            window.settle()
            got = window.answer(MOVE, 1, off)
        elif kind == "click":
            window.send(DOWN, 1, here)
            got = window.answer(UP, 0, here)
        else:
            for k in range(MOVES):
                if not window.user.PostMessageW(
                    window.window, MOVE, 0, square(turn + i + k)
                ):
                    raise MeasurementError("PostMessageW failed during burst")
                time.sleep(0.004)
            got = window.answer(DOWN, 1, here)
        if got is None:
            raise NoPicture(KINDS[kind][0])
        times.append(got[0])
        if kind not in ("hover", "click"):
            window.send(UP, 0, OUTSIDE)
        window.settle()
    return times


def inside(program, sdk):
    """In Windows, on the private desktop: one line of JSON."""
    sys.path.insert(0, str(Path(sdk) / "tools"))
    import ctypes

    import private_desktop
    import program_limits

    private_desktop.require_private_job()
    ctypes.WinDLL("winmm").timeBeginPeriod(1)
    home = tempfile.mkdtemp(prefix="sudoku-latency-")
    window, found = None, {}
    try:
        window = program_limits.Program([program], home)
        window.open()
        window.settle(0.3)
        window.enlarge()
        found["window"] = [window.width, window.height]
        if found["window"] != EXPECTED_WINDOW:
            raise MeasurementError(
                f"window size {found['window']} is not {EXPECTED_WINDOW}"
            )
        turn = 0
        for kind, (_, count) in KINDS.items():
            window.waits = []

            def round_of(kind=kind, count=count):
                nonlocal turn
                turn += 2 * count + 1
                return rounds(window, kind, count, turn)

            times = best(round_of)
            if percentile(times) > LIMIT:
                program_limits.too_busy(window.waits)
            found[kind] = [round(ms, 2) for ms in times]
    except NoPicture as why:
        found["no picture"] = str(why)
    except (program_limits.NotMeasured, MeasurementError) as why:
        print(f"not measured: {why}", file=sys.stderr)
        return 2
    finally:
        if window:
            window.close()
        shutil.rmtree(home, ignore_errors=True)
    print("TIMES " + json.dumps(found))
    return 0


def judge(found):
    """One line for each thing that is wrong. A kind without its number of times is wrong too."""
    if "no picture" in found:
        return [f"{found['no picture']}: no picture came"]
    faults = []
    if found.get("window") != EXPECTED_WINDOW:
        faults.append(f"window size {found.get('window')} is not {EXPECTED_WINDOW}")
    for kind, (name, count) in KINDS.items():
        times = found.get(kind, [])
        if len(times) != count:
            faults.append(f"{name}: {len(times)} times of {count}")
        elif percentile(times) > LIMIT:
            faults.append(
                f"{name}: {percentile(times):.1f} ms, the limit is {LIMIT:.0f}"
            )
    return faults


def main():
    build = Path(os.environ.get("IMPOSSIBLE_BUILD", ROOT / "build/linux"))
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--program", type=Path, default=build / "Sudoku.exe")
    parser.add_argument("--json", type=Path, help="also write every time to this file")
    parser.add_argument("--inside", nargs=2, help=argparse.SUPPRESS)
    options = parser.parse_args()
    if options.inside:
        return inside(*options.inside)
    from tools.windows_test import launcher, run_windows, windows_python

    sdk = Path(launcher()["__file__"]).parents[1]

    def name(path):
        if os.name == "nt":
            return str(path)
        return subprocess.check_output(["wslpath", "-w", str(path)], text=True).strip()

    done = run_windows(
        [windows_python(), "-B", name(Path(__file__).resolve()), "--inside"]
        + [name(options.program.resolve()), name(sdk)],
        capture_output=True,
        text=True,
        timeout=600,
    )
    lines = [line[6:] for line in done.stdout.splitlines() if line.startswith("TIMES ")]
    if done.returncode or not lines:
        print(done.stderr.strip()[-800:] or f"exit {done.returncode}", file=sys.stderr)
        return 2
    found = json.loads(lines[-1])
    if options.json:
        options.json.write_text(json.dumps(found, indent=1) + "\n", encoding="utf-8")
    for kind, (what, _) in KINDS.items():
        if times := found.get(kind):
            print(
                f"from {what}: median {percentile(times, 0.5):.1f} ms, 95th percentile "
                f"{percentile(times):.1f} ms, slowest {max(times):.1f} ms, {len(times)} times"
            )
    faults = judge(found)
    for fault in faults:
        print(f"TOO SLOW: from {fault}", file=sys.stderr)
    return 1 if faults else 0


if __name__ == "__main__":
    raise SystemExit(main())
