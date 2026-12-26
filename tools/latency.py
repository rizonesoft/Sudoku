"""Measure how long the released program takes from an input to its picture.

    python3 tools/latency.py [--program Sudoku.exe] [--kind KIND] [--json FILE]

The window has the size of 150 percent, on a private desktop and with an empty folder for its file. Windows'
own message goes in, and the window says when the next picture after it was shown: that is the measure of the
SDK, tools/program_limits.py, so a pointer is not needed. Each input goes to another square of the puzzle.

A kind counts as too slow when the 95th percentile of three rounds in a row is above the limit, since a busy
computer makes every time longer.

Exit code: 0 when every kind is within the limit, 1 when one is above it, and 2 when an input got no picture or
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
    "key": ("a digit typed into a square to its picture", 40),
    "menu": ("a click on the difficulty to its menu", 40),
    "burst": (f"a press after {MOVES} quick moves to its picture", 20),
}
MOVE, DOWN, UP, KEY_DOWN, KEY_UP = 0x0200, 0x0201, 0x0202, 0x0100, 0x0101
KEY_WENT_UP = 0xC0000001 - (1 << 32)
ESCAPE = 0x1B
DIFFICULTY = 40, 52  # at 96 DPI, in the row under the title bar, which has the same place in every window
# The share of the window that a picture has to draw: a digit more than the clock, a menu with its shadow all.
SHOWS = {"key": 0.01, "menu": 0.95}
OUTSIDE = 0x7000 << 16 | 0x7000
LATE = 5  # seconds in which a menu has to come
OPENING = 60  # seconds in which its first puzzle is made and kept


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


def digit_key(window, index):
    """The middle of digit key (index % 9) + 1 in the measured window, at any desktop DPI."""
    dpi = window.user.GetDpiForWindow(window.window)
    scale = dpi / 96
    cw, ch = round(window.width / scale), round(window.height / scale)
    w = (
        418
        if (cw, ch) == (450, 656)
        else min(cw - 32, max(418, (ch - 302) * 1000 // 1124))
    )
    left = (cw - w) // 2
    top = 76 + w + 8 + 52 + 8
    h = w * 31 // 250
    gap = w / 100
    x = left + (w + gap) * (index % 9 + 0.5) / 9 - gap / 2
    y = top + h / 2
    return round(y * scale) << 16 | round(x * scale)


def difficulty(window):
    """Its button in pixels: the size of the window says nothing about the scale of its screen."""
    dpi = window.user.GetDpiForWindow(window.window)
    x, y = (round(at * dpi / 96) for at in DIFFICULTY)
    return y << 16 | x


def type_digit(window, digit):
    got = window.answer(KEY_DOWN, ord("1") + digit % 9, 1)
    window.send(KEY_UP, ord("1") + digit % 9, KEY_WENT_UP)
    return got


def open_square(window):
    """Goes to a square that takes digits, which a given one does not: two of them draw it anew."""
    for i in range(81):
        window.send(DOWN, 1, square(i))
        window.send(UP, 0, square(i))
        window.settle()
        drawn = []
        for digit in (0, 1):
            got = type_digit(window, digit)
            window.settle()
            drawn.append(got and got[1] > SHOWS["key"])
        if all(drawn):
            return
    raise NoPicture(KINDS["key"][0])


def size_window(window):
    """Give the window the exact client pixels of 150 percent regardless of desktop DPI or frame width."""
    inner, outer = window.w.RECT(), window.w.RECT()
    if not window.user.GetClientRect(
        window.window, window.c.byref(inner)
    ) or not window.user.GetWindowRect(window.window, window.c.byref(outer)):
        raise MeasurementError("Windows gave no size of the window")
    fw = (outer.right - outer.left) - inner.right
    fh = (outer.bottom - outer.top) - inner.bottom
    if not window.user.SetWindowPos(
        window.window,
        None,
        0,
        0,
        EXPECTED_WINDOW[0] + fw,
        EXPECTED_WINDOW[1] + fh,
        0x0416,
    ):
        raise MeasurementError("Windows did not give the window its size at 150 percent")
    window.settle(0.3)
    if not window.user.GetClientRect(window.window, window.c.byref(inner)):
        raise MeasurementError("Windows gave no size of the window")
    window.width, window.height = inner.right, inner.bottom


def on_screen(window):
    """The share of the window that is on the screen: the rest of it is never drawn."""
    rect = window.w.RECT()
    window.user.GetWindowRect(window.window, window.c.byref(rect))
    wide, high = (window.user.GetSystemMetrics(i) for i in (0, 1))
    seen = max(0, min(rect.right, wide) - max(rect.left, 0)) * max(
        0, min(rect.bottom, high) - max(rect.top, 0)
    )
    return seen / ((rect.right - rect.left) * (rect.bottom - rect.top))


def whole_menu(window, got):
    """The menu's own picture: that of the button let go can come before it on a slow computer."""
    needed, end = SHOWS["menu"] * on_screen(window), time.monotonic() + LATE
    while got and got[1] < needed and time.monotonic() < end:
        time.sleep(0.001)
        got = window.picture()
    if got and got[1] < needed:
        raise NoPicture(
            f"{KINDS['menu'][0]} (drew {got[1]:.0%} of the window, and {needed:.0%} are wanted)"
        )
    return got


def rounds(window, kind, count, turn):
    """The times of one round."""
    times = []
    if kind == "key":
        open_square(window)
    for i in range(count):
        here = square(turn + 2 * i)
        if kind == "hover":
            got = window.answer(MOVE, 0, digit_key(window, turn + i))
        elif kind == "press":
            got = window.answer(DOWN, 1, digit_key(window, turn + i))
        elif kind == "move":
            window.send(DOWN, 1, difficulty(window))
            window.settle()
            got = window.answer(MOVE, 1, here)
        elif kind == "click":
            window.send(DOWN, 1, here)
            got = window.answer(UP, 0, here)
        elif kind == "key":  # each takes the place of the one before
            got = type_digit(window, i + 2)
        elif kind == "menu":
            window.send(DOWN, 1, difficulty(window))
            window.settle()
            got = whole_menu(window, window.answer(UP, 0, difficulty(window)))
        else:
            for k in range(MOVES):
                if not window.user.PostMessageW(
                    window.window, MOVE, 0, square(turn + i + k)
                ):
                    raise MeasurementError("PostMessageW failed during burst")
                time.sleep(0.004)
            got = window.answer(DOWN, 1, here)
        if got is None or (kind != "menu" and kind in SHOWS and got[1] < SHOWS[kind]):
            raise NoPicture(KINDS[kind][0])
        times.append(got[0])
        if kind == "menu":
            window.settle()
            window.send(KEY_DOWN, ESCAPE, 1)
            window.send(KEY_UP, ESCAPE, KEY_WENT_UP)
        elif kind not in ("hover", "click", "key"):
            window.send(UP, 0, OUTSIDE)
        window.settle()
    return times


def inside(program, sdk, kinds=None):
    """In Windows, on the private desktop: one line of JSON."""
    sys.path.insert(0, str(Path(sdk) / "tools"))
    import ctypes

    import drive
    import private_desktop
    import program_limits

    kinds = kinds or list(KINDS)
    private_desktop.require_private_job()
    mine = drive.persons_file()
    ctypes.WinDLL("winmm").timeBeginPeriod(1)
    home = tempfile.mkdtemp(prefix="sudoku-latency-")
    window, found = None, {}
    try:
        window = program_limits.Program([program], home)
        window.open()
        # It keeps its puzzle in the folder that it was given, and gets no input before that is seen.
        end = time.monotonic() + OPENING
        while not (Path(home) / "Sudoku/puzzle.sdk").exists():
            if time.monotonic() > end or window.child.poll() is not None:
                raise program_limits.NotMeasured("it keeps no puzzle where it was told")
            time.sleep(0.05)
        window.settle(0.3)
        size_window(window)
        found["window"] = [window.width, window.height]
        if found["window"] != EXPECTED_WINDOW:
            raise MeasurementError(
                f"window size {found['window']} is not {EXPECTED_WINDOW}"
            )
        turn = 0
        for kind in kinds:
            count, window.waits = KINDS[kind][1], []

            def round_of(kind=kind, count=count):
                nonlocal turn
                turn += 2 * count + 1
                return rounds(window, kind, count, turn)

            times = best(round_of)
            if percentile(times) > LIMIT:
                program_limits.too_busy(window.waits)
            found[kind] = [round(ms, 2) for ms in times]
    except (NoPicture, program_limits.NotMeasured, MeasurementError) as why:
        print(f"not measured: {why}", file=sys.stderr)
        return 2
    finally:
        if window:
            window.close()
        shutil.rmtree(home, ignore_errors=True)
    if drive.persons_file() != mine:
        print("the kept puzzle of whoever runs this has changed", file=sys.stderr)
        return 2
    print("TIMES " + json.dumps(found))
    return 0


def unmeasured(found, kinds=tuple(KINDS)):
    """Reasons the output cannot be judged as a timing measurement."""
    if "no picture" in found:
        return [f"{found['no picture']}: no picture came"]
    problems = []
    if found.get("window") != EXPECTED_WINDOW:
        problems.append(f"window size {found.get('window')} is not {EXPECTED_WINDOW}")
    for kind in kinds:
        (name, count), times = KINDS[kind], found.get(kind, [])
        if len(times) != count:
            problems.append(f"{name}: {len(times)} times of {count}")
    return problems


def judge(found, kinds=tuple(KINDS)):
    """One line for each kind that is above the limit."""
    faults = []
    for kind in kinds:
        (name, count), times = KINDS[kind], found.get(kind, [])
        if len(times) == count and percentile(times) > LIMIT:
            faults.append(
                f"{name}: {percentile(times):.1f} ms, the limit is {LIMIT:.0f}"
            )
    return faults


def main():
    build = Path(
        os.environ.get(
            "IMPOSSIBLE_BUILD",
            ROOT / "build" / ("windows" if os.name == "nt" else "linux"),
        )
    )
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--program", type=Path, default=build / "Sudoku.exe")
    parser.add_argument("--json", type=Path, help="also write every time to this file")
    parser.add_argument(
        "--kind", choices=KINDS, action="append", help="only this one, or these"
    )
    parser.add_argument(
        "--planted", action="store_true", help="it is no released program"
    )
    parser.add_argument("--inside", nargs=2, help=argparse.SUPPRESS)
    options = parser.parse_args()
    if options.inside:
        return inside(*options.inside, options.kind)
    from tools.windows_test import (
        launcher,
        native,
        released,
        run_windows,
        windows_python,
    )

    kinds = options.kind or list(KINDS)
    if not options.planted and (wrong := released(options.program)):
        print(f"not measured: {wrong}", file=sys.stderr)
        return 2

    sdk = Path(launcher()["__file__"]).parents[1]

    command = [windows_python(), "-B", native(Path(__file__).resolve()), "--inside"]
    command += [native(options.program.resolve()), native(sdk)]
    try:
        done = run_windows(
            command + [word for kind in kinds for word in ("--kind", kind)],
            capture_output=True,
            text=True,
            timeout=600,
            normal_priority=True,
        )
    except subprocess.TimeoutExpired:
        print("not measured: no end within ten minutes", file=sys.stderr)
        return 2
    lines = [line[6:] for line in done.stdout.splitlines() if line.startswith("TIMES ")]
    if done.returncode or not lines:
        print(done.stderr.strip()[-800:] or f"exit {done.returncode}", file=sys.stderr)
        return 2
    try:
        found = json.loads(lines[-1])
    except ValueError:
        print("not measured: its answer stops half way", file=sys.stderr)
        return 2
    if options.json:
        options.json.write_text(json.dumps(found, indent=1) + "\n", encoding="utf-8")
    for kind, (what, _) in KINDS.items():
        if times := found.get(kind):
            print(
                f"from {what}: median {percentile(times, 0.5):.1f} ms, 95th percentile "
                f"{percentile(times):.1f} ms, slowest {max(times):.1f} ms, {len(times)} times"
            )
    if problems := unmeasured(found, kinds):
        for problem in problems:
            print(f"not measured: {problem}", file=sys.stderr)
        return 2
    faults = judge(found, kinds)
    for fault in faults:
        print(f"TOO SLOW: from {fault}", file=sys.stderr)
    return 1 if faults else 0


if __name__ == "__main__":
    raise SystemExit(main())
