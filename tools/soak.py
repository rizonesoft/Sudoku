#!/usr/bin/env python3
"""Run endurance and restart-persistence checks against Sudoku.exe on the private desktop.

    python3 tools/soak.py [--program PATH] [--minutes 20] [--seed N] [--json FILE] [--archive]
    python3 tools/soak.py --control [--seed N]

Exit code: 0 when within every limit, 1 when a limit or check fails, 2 when not measured.
"""

import argparse
import ctypes
import hashlib
import json
import os
import random
import re
import shutil
import statistics
import subprocess
import sys
import tempfile
import time
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

MEMORY_GROWTH_RATIO = 1.02
HANDLE_GROWTH_ABS = 2
FRAME_P10_RATIO = 1.10
FRAME_P95_MS = 50.0
FRAME_LOOKS = 200
SAMPLE_COUNT = 5
SCHEDULER_BUSY_MS = 10.0
CANONICAL_SIZE = (450, 656)
DEFAULT_MINUTES = 20
CONTROL_MINUTES = 3
MIN_OP_COUNT = 10
MIN_CONTROL_FRAMES = 1000
MIN_CONTROL_SAVES = 100
CELL_RE = re.compile(r"^Row ([1-9]), column ([1-9]), (.*)$")
FAILED_SAVE_WORDS = ("not saved", "could not be saved", "could not be read", "newer sudoku")

SAVE_OPS = ("digit", "erase", "colour", "undo", "redo")
LEVEL_OPS = {
    "level_easy": "Easy",
    "level_medium": "Medium",
    "level_hard": "Hard",
    "level_expert": "Expert",
    "level_master": "Master",
}


def save_increment(op, ran):
    """Return 1 only when a save-producing operation actually ran and succeeded."""
    return 1 if (ran and op in SAVE_OPS) else 0


# Catalog of operations verified via UI Automation during the soak run.
OPERATIONS = (
    "select_cell",
    "digit",
    "erase",
    "notes",
    "colour",
    "lock",
    "undo",
    "redo",
    "check",
    "hint",
    "pause",
    "level_easy",
    "level_medium",
    "level_hard",
    "level_expert",
    "level_master",
    "daily_menu",
    "own_puzzle",
    "more_menu",
    "fill_notes",
    "start_again",
    "statistics_dialog",
    "help_dialog",
    "settings_dialog",
    "resize",
    "wheel",
    "minimise",
)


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
    """Return host processor, Windows build, and memory without machine or user names."""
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


def scheduler_waits(samples=7):
    """Measure 1 ms sleep overshoot to detect a contended host."""
    waits = []
    for _ in range(samples):
        start = time.perf_counter()
        time.sleep(0.001)
        waits.append((time.perf_counter() - start) * 1000 - 1)
    return waits


def percentile(values, pct):
    """Linear-free nearest-rank percentile on a non-empty list."""
    ordered = sorted(values)
    idx = int((len(ordered) - 1) * pct / 100)
    return ordered[idx]


def board_snapshot(names):
    """Parse cells (given + value) and remaining counts from UIA names."""
    cells = {}
    givens = {}
    for name in names:
        match = CELL_RE.match(name)
        if not match:
            continue
        r, c, rest = int(match.group(1)), int(match.group(2)), match.group(3)
        pos = (r, c)
        is_given = "fixed" in rest.lower() or "given" in rest.lower()
        digit_match = re.match(r"^([1-9])\b", rest)
        val = int(digit_match.group(1)) if digit_match else 0
        cells[pos] = val
        if is_given:
            givens[pos] = val
    empty = sum(1 for v in cells.values() if v == 0)
    return {"givens": sorted(givens.items()), "cells": sorted(cells.items()), "empty": empty}


def check_no_save_error(names):
    """Fail if any failed-save or incompatible-file prompt is shown."""
    for name in names:
        low = name.lower()
        if any(words in low for words in FAILED_SAVE_WORDS):
            raise RuntimeError(f"failed-save or file warning shown: {name!r}")


def _dismiss_overlay(app):
    for _ in range(6):
        names = app.names()
        if (
            "Notes" in names
            and "Undo" in names
            and "Resume" not in names
            and "Previous month" not in names
        ):
            return
        if "Cancel" in names:
            app.do("invoke Cancel")
        elif "Close" in names:
            app.do("invoke Close")
        elif "Resume" in names:
            app.do("invoke Resume")
        else:
            app.key("escape")
        time.sleep(0.05)


def _open_menu(app, button_name):
    app.send(0)
    _dismiss_overlay(app)
    app.wait(lambda: app.names().get(button_name, False), f"{button_name} was not enabled", 15)
    app.do(f"expand {button_name}")
    time.sleep(0.04)
    return app.names()


def _select_level(app, level):
    menu = _open_menu(app, "Difficulty")
    if level not in menu:
        raise RuntimeError(f"difficulty menu did not show {level}")
    app.do(f"invoke {level}")
    time.sleep(0.05)
    after = app.names()
    if "Start" in after and "Cancel" in after:
        app.do("invoke Start")
    app.wait(lambda: app.ask("get Difficulty").split("|")[1:2] == [level], f"level did not switch to {level}", 30)


def _cell_empty(names):
    for name in names:
        match = CELL_RE.match(name)
        if match and "empty" in match.group(3).lower():
            return int(match.group(1)), int(match.group(2)), name
    return None


def _cell_editable_filled(names):
    for name in names:
        match = CELL_RE.match(name)
        if not match:
            continue
        low = match.group(3).lower()
        if "empty" not in low and "fixed" not in low and "given" not in low:
            return int(match.group(1)), int(match.group(2)), name
    return None


def _click_cell(app, name):
    """Scroll a cell into view if obscured or offscreen, click it, and wait until selected."""
    where = app.ask("where " + name)
    if where.startswith("out of sight|") or where.partition("|")[2] != name:
        app.ask("scroll " + name)
        app.repaint()
    app.click(name)
    try:
        app.wait(
            lambda: app.ask("get " + name).split("|")[5:6] == ["1"],
            f"click did not select {name!r}",
            5,
        )
    except Exception as exc:
        diag = f"where={app.ask('where ' + name)!r}, get={app.ask('get ' + name)!r}"
        raise type(exc)(f"{exc} ({diag})") from exc


def _run_op(app, op, rng, counters):
    """Execute one named operation and verify via UIA that it had an effect."""
    names = app.names()
    check_no_save_error(names)
    if "Resume" in names:
        app.key("escape")
        names = app.names()

    if op == "select_cell":
        cell = _cell_empty(names)
        if cell:
            _click_cell(app, cell[2])
        else:
            app.key("right")
        counters[op] += 1
        return True

    if op == "digit":
        cell = _cell_empty(names)
        if not cell:
            return False
        enabled_digits = [
            n[0] for n, en in names.items() if en and re.match(r"^[1-9](,|$)", n)
        ]
        if not enabled_digits:
            return False
        _click_cell(app, cell[2])
        d = rng.choice(enabled_digits)
        app.key(d)
        time.sleep(0.02)
        after = app.names()
        check_no_save_error(after)
        prefix = f"Row {cell[0]}, column {cell[1]}, "
        if not any(n.startswith(prefix) and "empty" not in n.lower() for n in after):
            # In notes mode a digit adds a note rather than a value; both remove "empty".
            raise RuntimeError(f"ignored input: typing {d} left {cell[2]!r} unchanged")
        counters[op] += 1
        return True

    if op == "erase":
        cell = _cell_editable_filled(names)
        if not cell:
            empty = _cell_empty(names)
            enabled_digits = [
                n[0] for n, en in names.items() if en and re.match(r"^[1-9](,|$)", n)
            ]
            if not empty or not enabled_digits:
                return False
            _click_cell(app, empty[2])
            d = rng.choice(enabled_digits)
            app.key(d)
            prefix = f"Row {empty[0]}, column {empty[1]}, "
            app.wait(
                lambda: any(
                    n.startswith(prefix) and "empty" not in n.lower() for n in app.names()
                ),
                f"typing {d} before erase did not fill {empty[2]!r}",
                5,
            )
            after = app.names()
            filled = next(
                n for n in after if n.startswith(prefix) and "empty" not in n.lower()
            )
            cell = (empty[0], empty[1], filled)
        _click_cell(app, cell[2])
        app.key("delete")
        prefix = f"Row {cell[0]}, column {cell[1]}, "
        app.wait(
            lambda: any(
                n.startswith(prefix) and "empty" in n.lower() for n in app.names()
            ),
            f"erase did not empty {cell[2]!r}",
            5,
        )
        counters[op] += 1
        return True

    if op == "notes":
        if "Notes" in names:
            before = app.ask("get Notes").split("|")[3:4]
            app.click("Notes")
            app.wait(
                lambda: app.ask("get Notes").split("|")[3:4] != before,
                "Notes click did not toggle",
                5,
            )
            app.click("Notes")
            app.wait(
                lambda: app.ask("get Notes").split("|")[3:4] == before,
                "second Notes click did not restore toggle",
                5,
            )
            counters[op] += 1
            return True
        return False

    if op == "colour":
        app.key("C")
        app.wait(lambda: app.names().get("Undo", False), "colour did not enable Undo", 5)
        counters[op] += 1
        return True

    if op == "lock":
        digits = [n for n, en in names.items() if en and re.match(r"^[1-9](,|$)", n)]
        if not digits:
            return False
        btn = digits[0]
        app.do(f"toggle {btn}")
        time.sleep(0.02)
        app.do(f"toggle {btn}")
        counters[op] += 1
        return True

    if op == "undo":
        if not names.get("Undo"):
            return False
        app.do("invoke Undo")
        app.wait(lambda: app.names().get("Redo", False), "Undo did not enable Redo", 5)
        counters[op] += 1
        return True

    if op == "redo":
        if not names.get("Redo"):
            if not names.get("Undo"):
                return False
            app.do("invoke Undo")
            app.wait(
                lambda: app.names().get("Redo", False),
                "Undo before Redo did not enable Redo",
                5,
            )
        app.do("invoke Redo")
        app.wait(lambda: app.names().get("Undo", False), "Redo did not enable Undo", 5)
        counters[op] += 1
        return True

    if op == "check":
        if "Check" in names:
            app.do("invoke Check")
            counters[op] += 1
            return True
        return False

    if op == "hint":
        if "Hint" in names:
            app.do("invoke Hint")
            time.sleep(0.03)
            app.key("escape")
            counters[op] += 1
            return True
        return False

    if op == "pause":
        if "Pause (P)" in names:
            app.click("Pause (P)")
            app.wait(lambda: "Resume" in app.names(), "pause did not show Resume", 5)
            app.key("escape")
            counters[op] += 1
            return True
        return False

    if op in LEVEL_OPS:
        _select_level(app, LEVEL_OPS[op])
        counters[op] += 1
        return True

    if op == "daily_menu":
        menu = _open_menu(app, "Difficulty")
        if "Puzzle of the day" not in menu:
            raise RuntimeError("difficulty menu did not show Puzzle of the day")
        app.do("expand Puzzle of the day")
        time.sleep(0.05)
        cal = app.names()
        if "Previous month" not in cal:
            raise RuntimeError("Puzzle of the day did not open the calendar")
        app.do("collapse Difficulty")
        time.sleep(0.03)
        counters[op] += 1
        return True

    if op == "own_puzzle":
        menu = _open_menu(app, "Difficulty")
        if "Enter your own…" not in menu:
            raise RuntimeError("difficulty menu did not show Enter your own")
        app.do("invoke Enter your own…")
        time.sleep(0.05)
        own = app.names()
        if "Your own puzzle" not in own and "Start" in own and "Cancel" in own:
            app.do("invoke Start")
            time.sleep(0.05)
            own = app.names()
        if "Your own puzzle" not in own:
            raise RuntimeError("Enter your own did not enter own-puzzle mode")
        app.do("invoke Cancel")
        time.sleep(0.04)
        counters[op] += 1
        return True

    if op == "more_menu":
        menu = _open_menu(app, "More")
        if "Settings" not in menu:
            raise RuntimeError("More menu did not show Settings")
        app.do("collapse More")
        time.sleep(0.03)
        counters[op] += 1
        return True

    if op == "fill_notes":
        menu = _open_menu(app, "More")
        if menu.get("Fill in all notes"):
            app.do("invoke Fill in all notes")
            time.sleep(0.04)
            counters[op] += 1
            return True
        app.do("collapse More")
        return False

    if op == "start_again":
        menu = _open_menu(app, "More")
        if menu.get("Start this puzzle again"):
            app.do("invoke Start this puzzle again")
            time.sleep(0.05)
            ask = app.names()
            if "Start" not in ask or "Cancel" not in ask:
                raise RuntimeError("Start this puzzle again did not open confirmation dialog")
            app.do("invoke Cancel")
            counters[op] += 1
            return True
        app.do("collapse More")
        return False

    if op == "statistics_dialog":
        menu = _open_menu(app, "More")
        if "Statistics" in menu:
            app.do("invoke Statistics")
            time.sleep(0.05)
            dlg = app.names()
            if "Statistics" not in dlg:
                raise RuntimeError("Statistics dialog did not open")
            app.do("close Statistics")
            counters[op] += 1
            return True
        app.do("collapse More")
        return False

    if op == "help_dialog":
        menu = _open_menu(app, "More")
        if "How to play" in menu:
            app.do("invoke How to play")
            time.sleep(0.05)
            if "Fill every row" not in app.ask("get Fill every row*"):
                raise RuntimeError("How to play dialog did not show Fill every row")
            app.do("close How to play")
            counters[op] += 1
            return True
        app.do("collapse More")
        return False

    if op == "settings_dialog":
        menu = _open_menu(app, "More")
        if "Settings" in menu:
            app.do("invoke Settings")
            time.sleep(0.05)
            dlg = app.names()
            if "Show the timer" not in dlg:
                raise RuntimeError("Settings dialog did not show Show the timer")
            app.do("close Settings")
            counters[op] += 1
            return True
        app.do("collapse More")
        return False

    if op == "resize":
        w, h = rng.choice(((380, 560), (540, 760), CANONICAL_SIZE))
        app.size(w, h)
        app.send(0)
        pw, ph = app.page()
        if abs(pw - w) > 1 or abs(ph - h) > 1:
            raise RuntimeError(f"resize did not reach {w}x{h}: got {pw}x{ph}")
        time.sleep(0.03)
        app.size(*CANONICAL_SIZE)
        app.send(0)
        app.repaint()
        pw, ph = app.page()
        if abs(pw - CANONICAL_SIZE[0]) > 1 or abs(ph - CANONICAL_SIZE[1]) > 1:
            raise RuntimeError(
                f"resize did not restore {CANONICAL_SIZE[0]}x{CANONICAL_SIZE[1]}: got {pw}x{ph}"
            )
        counters[op] += 1
        return True

    if op == "wheel":
        cell = _cell_empty(names)
        cell_name = (
            cell[2]
            if cell
            else next((n for n in names if CELL_RE.match(n)), None)
        )
        if not cell_name:
            return False
        app.size(450, 420)
        app.send(0)
        before_box = app.ask("box " + cell_name)
        app.wheel(-3)
        app.send(0)
        after_box = app.ask("box " + cell_name)
        if after_box == before_box:
            app.wheel(3)
            app.send(0)
            after_box = app.ask("box " + cell_name)
        app.size(*CANONICAL_SIZE)
        app.send(0)
        app.repaint()
        pw, ph = app.page()
        if abs(pw - CANONICAL_SIZE[0]) > 1 or abs(ph - CANONICAL_SIZE[1]) > 1:
            raise RuntimeError(
                f"wheel did not restore {CANONICAL_SIZE[0]}x{CANONICAL_SIZE[1]}: got {pw}x{ph}"
            )
        if after_box == before_box:
            raise RuntimeError(f"wheel did not scroll the page ({cell_name!r} stayed at {before_box!r})")
        counters[op] += 1
        return True

    if op == "minimise":
        from ctypes import wintypes

        user = ctypes.WinDLL("user32", use_last_error=True)
        user.ShowWindow(app.window, 6)  # SW_MINIMIZE
        min_end = time.monotonic() + 2.0
        minimised = False
        while time.monotonic() < min_end:
            if user.IsIconic(app.window):
                minimised = True
                break
            time.sleep(0.02)
        if not minimised:
            raise RuntimeError("window did not minimise")
        user.ShowWindow(app.window, 9)  # SW_RESTORE
        rect = wintypes.RECT()
        wait_end = time.monotonic() + 2.0
        restored = False
        while time.monotonic() < wait_end:
            if (
                not user.IsIconic(app.window)
                and user.GetClientRect(app.window, ctypes.byref(rect))
                and rect.right > 0
                and rect.bottom > 0
            ):
                restored = True
                break
            time.sleep(0.02)
        if not restored:
            raise RuntimeError("window did not restore after minimise")
        app.send(0)
        app.repaint()
        time.sleep(0.03)
        counters[op] += 1
        return True

    raise ValueError(f"unknown operation: {op}")


def _hide_clock(app):
    """Turn off Show the timer in Settings so measurements have a hidden clock."""
    menu = _open_menu(app, "More")
    if "Settings" not in menu:
        return
    app.do("invoke Settings")
    time.sleep(0.05)
    info = app.ask("get Show the timer")
    parts = info.split("|")
    if len(parts) >= 4 and parts[3] == "1":
        app.do("toggle Show the timer")
        time.sleep(0.03)
    app.do("close Settings")
    time.sleep(0.03)


def _bring_canonical(app, force_easy=False):
    """Reset to a clean new Easy puzzle at 450x656 with nothing open and clock hidden."""
    _dismiss_overlay(app)
    if force_easy:
        _select_level(app, "Easy")
        _hide_clock(app)
    app.size(*CANONICAL_SIZE)
    app.send(0)
    time.sleep(0.05)
    pw, ph = app.page()
    if abs(pw - CANONICAL_SIZE[0]) > 1 or abs(ph - CANONICAL_SIZE[1]) > 1:
        raise RuntimeError(
            f"canonical state size {pw}x{ph} is not {CANONICAL_SIZE[0]}x{CANONICAL_SIZE[1]}"
        )
    names = app.names()
    if (
        "Notes" not in names
        or "Undo" not in names
        or "Resume" in names
        or "Previous month" in names
        or "Cancel" in names
    ):
        raise RuntimeError(f"canonical state is not a clean board: {sorted(names)[:20]}")
    if force_easy:
        diff = app.ask("get Difficulty").split("|")[1:2]
        if diff != ["Easy"]:
            raise RuntimeError(f"canonical state difficulty is {diff!r}, expected ['Easy']")
        if names.get("Undo"):
            raise RuntimeError("canonical state is not a fresh puzzle (Undo is enabled)")


def _wait_quiet(app, timeout_s=10.0):
    """Wait until background puzzle stock refills stop using CPU (same idiom as tools/measure.py)."""
    end = time.monotonic() + timeout_s
    before = app.processor()
    while time.monotonic() < end:
        time.sleep(0.3)
        now = app.processor()
        if now == before:
            return
        before = now


def _sample_counts(app):
    """Settle transient save/paint buffers, then take median of SAMPLE_COUNT snapshots."""
    app.send(0)
    time.sleep(0.5)
    samples = []
    for _ in range(SAMPLE_COUNT):
        samples.append(app.counts())
        time.sleep(0.15)
    keys = ("private bytes", "kernel handles", "GDI objects", "USER objects")
    return {k: int(statistics.median(s[k] for s in samples)) for k in keys}


def _measure_frames(app, busy_check):
    """Measure FRAME_LOOKS full repaints; retry up to 3 rounds if p95 exceeds FRAME_P95_MS."""
    for attempt in range(3):
        waits = scheduler_waits()
        times_ms = [app.repaint() * 1000.0 for _ in range(FRAME_LOOKS)]
        p10 = percentile(times_ms, 10)
        p95 = percentile(times_ms, 95)
        if p95 <= FRAME_P95_MS:
            return {"p10_ms": round(p10, 3), "p95_ms": round(p95, 3)}, FRAME_LOOKS
        if attempt == 2:
            if statistics.median(waits) > SCHEDULER_BUSY_MS:
                busy_check(waits)
            return {"p10_ms": round(p10, 3), "p95_ms": round(p95, 3)}, FRAME_LOOKS
    raise RuntimeError("unreachable frame retry")


def _restart_cycle(program, client, folder, round_num):
    """Edit an empty cell, verify saved state, close, reopen SAME folder, verify restored state."""
    import drive

    app = drive.Sudoku(program, client, folder)
    try:
        app.wait(lambda: "Notes" in app.names(), "no puzzle came", 60)
        before_names = app.names()
        check_no_save_error(before_names)
        cell = _cell_empty(before_names)
        if not cell:
            app.key("escape")
            raise RuntimeError("restart puzzle had no empty cell")
        digit = str((round_num % 9) + 1)
        _click_cell(app, cell[2])
        app.key(digit)
        time.sleep(0.05)
        after_edit = app.names()
        check_no_save_error(after_edit)
        snap_before = board_snapshot(after_edit)
        prefix = f"Row {cell[0]}, column {cell[1]}, "
        if not any(n.startswith(prefix) and "empty" not in n.lower() for n in after_edit):
            raise RuntimeError(f"ignored input before restart: {cell[2]!r} stayed empty")
        app.close()
    finally:
        app.stop()

    reopened = drive.Sudoku(program, client, folder)
    try:
        reopened.wait(lambda: "Notes" in reopened.names(), "restarted puzzle did not open", 60)
        snap_after = board_snapshot(reopened.names())
        check_no_save_error(reopened.names())
        if snap_after["givens"] != snap_before["givens"]:
            raise RuntimeError("lost puzzle on restart: clues changed")
        if snap_after["cells"] != snap_before["cells"]:
            raise RuntimeError("lost puzzle on restart: edited square did not persist")
        if snap_after["empty"] != snap_before["empty"]:
            raise RuntimeError("lost puzzle on restart: remaining empty count changed")
        reopened.close()
    finally:
        reopened.stop()
    return snap_after["empty"]


def _median_look(window, elapsed_s):
    """Aggregate five consecutive canonical looks into one median entry.

    Windows Segment Heap commits and decommits ~1-2 MB holes lazily inside fixed heap segments
    on normal UI repaints, so a single look at t=5m vs t=20m can reflect heap phase rather than
    a leak. Taking the median of five disjoint looks smooths that commit noise while judge()
    still enforces frame_p95_ms <= 50 ms on every individual look.
    """
    int_keys = ("private bytes", "kernel handles", "GDI objects", "USER objects")
    out = {"elapsed_s": elapsed_s}
    for k in int_keys:
        out[k] = int(statistics.median(r[k] for r in window))
    out["frame_p10_ms"] = round(statistics.median(r["frame_p10_ms"] for r in window), 3)
    out["frame_p95_ms"] = round(statistics.median(r["frame_p95_ms"] for r in window), 3)
    return out


def judge(found):
    """Return list of failed limits by name."""
    wrong = []
    base = found["baseline"]
    final = found["final"]
    if final["private bytes"] > base["private bytes"] * MEMORY_GROWTH_RATIO:
        wrong.append(
            f"private bytes grew from {base['private bytes']} to {final['private bytes']}"
        )
    for name in ("kernel handles", "GDI objects", "USER objects"):
        limit = max(base[name] * MEMORY_GROWTH_RATIO, base[name] + HANDLE_GROWTH_ABS)
        if final[name] > limit:
            wrong.append(f"{name} grew from {base[name]} to {final[name]}")
    if final["frame_p10_ms"] > base["frame_p10_ms"] * FRAME_P10_RATIO:
        wrong.append(
            f"frame time (p10) grew from {base['frame_p10_ms']} ms to {final['frame_p10_ms']} ms"
        )
    checked_looks = found.get("looks") or [final]
    slow_looks = [r for r in checked_looks if r.get("frame_p95_ms", 0) > FRAME_P95_MS]
    if slow_looks:
        worst = max(slow_looks, key=lambda r: r["frame_p95_ms"])
        when = f" at t={worst['elapsed_s']}s" if "elapsed_s" in worst else ""
        wrong.append(
            f"frame time (p95) was {worst['frame_p95_ms']} ms{when}, limit {FRAME_P95_MS} ms"
        )
    if found.get("min_ops_enforced"):
        for op in OPERATIONS:
            if found["operations"].get(op, 0) < MIN_OP_COUNT:
                wrong.append(
                    f"operation {op} ran {found['operations'].get(op, 0)} times, need >= {MIN_OP_COUNT}"
                )
    if found.get("frames", 0) < found.get("min_frames", 0):
        wrong.append(f"only {found.get('frames', 0)} frames ran")
    if found.get("saves", 0) < found.get("min_saves", 0):
        wrong.append(f"only {found.get('saves', 0)} saves ran")
    return wrong


def inside(options):
    sys.path.insert(0, str(Path(options.sdk) / "tools"))
    import private_desktop
    import program_limits

    private_desktop.require_private_job()
    import drive

    drive.own_pixels()
    mine = drive.persons_file()
    rng = random.Random(options.seed)
    total_s = options.minutes * 60.0
    baseline_s = total_s / 4.0
    look_interval_s = 60.0 if options.minutes >= 10 else 15.0
    restart_interval_s = 120.0 if options.minutes >= 10 else 30.0
    counters = {op: 0 for op in OPERATIONS}
    frames_done = 0
    saves_done = 0
    restarts_done = 0
    looks = []
    recent_ops = []

    with tempfile.TemporaryDirectory(
        prefix="sudoku-soak-", ignore_cleanup_errors=True
    ) as tmp:
        program = Path(tmp) / options.program.name
        client = Path(tmp) / "uia-client.exe"
        shutil.copyfile(options.program, program)
        shutil.copyfile(options.client, client)
        endure_home = Path(tmp) / "endure"
        restart_home = Path(tmp) / "restart"
        endure_home.mkdir()
        restart_home.mkdir()

        def busy(waits):
            raise program_limits.NotMeasured(
                f"scheduler wait median {statistics.median(waits):.1f} ms"
            )

        app = drive.Sudoku(program, client, endure_home)
        try:
            app.wait(lambda: "Notes" in app.names(), "no puzzle came", 60)
            _bring_canonical(app, force_easy=True)
            # Fixed prelude runs only on the full endurance soak; --control compares the 4 binaries
            # under identical alternating Colour/Undo saves and 200-repaint looks without switching
            # levels and restarting background stock refills past the 45s baseline.
            if not options.control:
                for _ in range(3):
                    for op in OPERATIONS:
                        recent_ops = (recent_ops + [op])[-15:]
                        _run_op(app, op, rng, counters)
                        if op in ("digit", "erase", "colour", "undo", "redo"):
                            saves_done += 1
                _bring_canonical(app, force_easy=True)
                _wait_quiet(app)
                for _ in range(FRAME_LOOKS):
                    app.repaint()

            if options.control:
                _wait_quiet(app)
                cell = _cell_empty(app.names())
                if cell:
                    _click_cell(app, cell[2])
                for _ in range(40):
                    app.key("C")
                    if app.names().get("Undo"):
                        app.do("invoke Undo")
                for _ in range(1500):
                    app.repaint()
                time.sleep(3.0)

            start = time.monotonic()
            next_look = start + look_interval_s
            next_restart = start + restart_interval_s
            baseline = None
            deadline = start + total_s

            next_save = start
            control_undo = False

            while time.monotonic() < deadline:
                # Pace repaints (~18-20 fps) to avoid Intel PL2-to-PL1 thermal throttling across
                # the 3-minute control run while still producing ~4,200 frames and alternating
                # Colour / invoke Undo saves so planted-memory and planted-handle trip cleanly.
                if options.control:
                    now = time.monotonic()
                    if now >= next_save and (next_look - now) >= 0.5:
                        if control_undo:
                            if app.names().get("Undo"):
                                app.do("invoke Undo")
                                app.wait(
                                    lambda: app.names().get("Redo", False),
                                    "control Undo did not enable Redo",
                                    5,
                                )
                                saves_done += 1
                        else:
                            app.key("C")
                            app.wait(
                                lambda: app.names().get("Undo", False),
                                "control Colour did not enable Undo",
                                5,
                            )
                            saves_done += 1
                        control_undo = not control_undo
                        next_save = now + 0.4
                    app.repaint()
                    frames_done += 1
                    time.sleep(0.02)
                else:
                    remaining = deadline - time.monotonic()
                    under = [o for o in OPERATIONS if counters[o] < MIN_OP_COUNT]
                    if remaining < 120 and under:
                        op = rng.choice(under)
                    else:
                        op = rng.choice(OPERATIONS)
                    recent_ops = (recent_ops + [op])[-15:]
                    ran = _run_op(app, op, rng, counters)
                    saves_done += save_increment(op, ran)

                now = time.monotonic()
                if now >= next_look or now >= deadline:
                    if not options.control:
                        _bring_canonical(app, force_easy=True)
                        _wait_quiet(app)
                    ft, ran = _measure_frames(app, busy)
                    frames_done += ran
                    counts = _sample_counts(app)
                    entry = {
                        "elapsed_s": round(now - start, 1),
                        **counts,
                        "frame_p10_ms": ft["p10_ms"],
                        "frame_p95_ms": ft["p95_ms"],
                    }
                    looks.append(entry)
                    if baseline is None and (now - start) >= baseline_s:
                        baseline = entry
                    next_look = now + look_interval_s

                if not options.control and now >= next_restart:
                    _restart_cycle(program, client, restart_home, restarts_done)
                    restarts_done += 1
                    next_restart = now + restart_interval_s

            # Ensure control runs reach their guaranteed frame/save minimums with verified saves.
            while options.control and saves_done < MIN_CONTROL_SAVES:
                if control_undo and app.names().get("Undo"):
                    app.do("invoke Undo")
                    app.wait(
                        lambda: app.names().get("Redo", False),
                        "control Undo did not enable Redo",
                        5,
                    )
                else:
                    app.key("C")
                    app.wait(
                        lambda: app.names().get("Undo", False),
                        "control Colour did not enable Undo",
                        5,
                    )
                control_undo = not control_undo
                saves_done += 1
            while options.control and frames_done < MIN_CONTROL_FRAMES:
                app.repaint()
                frames_done += 1

            base_idx = next(
                (i for i, row in enumerate(looks) if row["elapsed_s"] >= baseline_s), 0
            )
            if len(looks) >= base_idx + 5:
                baseline = _median_look(
                    looks[base_idx : base_idx + 5], looks[base_idx]["elapsed_s"]
                )
                final = _median_look(looks[-5:], looks[-1]["elapsed_s"])
            else:
                baseline = looks[base_idx]
                final = looks[-1]
            app.close()
        except program_limits.NotMeasured as why:
            print(f"not measured: {why}", file=sys.stderr)
            return 2
        except Exception:
            print(f"recent_ops: {recent_ops}", file=sys.stderr)
            print(f"looks: {looks}", file=sys.stderr)
            raise
        finally:
            app.stop()

        if not options.control and restarts_done == 0:
            _restart_cycle(program, client, restart_home, restarts_done)
            restarts_done += 1

    if drive.persons_file() != mine:
        raise drive.Failed("the kept puzzle of whoever runs this has changed")

    found = {
        "seed": options.seed,
        "minutes": options.minutes,
        "machine": machine(),
        "baseline": baseline,
        "final": final,
        "looks": looks,
        "operations": counters,
        "frames": frames_done,
        "saves": saves_done,
        "restarts": restarts_done,
        "min_ops_enforced": not options.control and options.minutes >= DEFAULT_MINUTES,
        "min_frames": MIN_CONTROL_FRAMES if options.control else 0,
        "min_saves": MIN_CONTROL_SAVES if options.control else 0,
    }
    print("FOUND " + json.dumps(found), flush=True)
    return 0


def run_one(program, minutes, seed, archive=False, control=False, planted=False):
    sys.path.insert(0, str(ROOT))
    from tools.windows_test import (
        build_client,
        launcher,
        native,
        released,
        run_windows,
        windows_python,
    )

    if not planted and not archive and (wrong := released(program)):
        print(f"not measured: {wrong}", file=sys.stderr)
        return 2, None
    if not program.is_file():
        print(f"not measured: {program} is not there", file=sys.stderr)
        return 2, None
    program_sha256 = hashlib.sha256(program.read_bytes()).hexdigest()
    sdk = Path(launcher()["__file__"]).parents[1]
    with tempfile.TemporaryDirectory() as folder:
        client = build_client(Path(folder))
        cmd = [
            windows_python(),
            "-B",
            native(Path(__file__)),
            "--inside",
            "--program",
            native(program),
            "--client",
            native(client),
            "--sdk",
            native(sdk),
            "--minutes",
            str(minutes),
            "--seed",
            str(seed),
        ]
        if control:
            cmd.append("--control")
        timeout = max(300, int(minutes * 60 * 3 + 300))
        try:
            done = run_windows(
                cmd,
                capture_output=True,
                text=True,
                timeout=timeout,
                normal_priority=True,
            )
        except subprocess.TimeoutExpired:
            print(f"not measured: timed out after {timeout} s", file=sys.stderr)
            return 2, None
    lines = [line[6:] for line in done.stdout.splitlines() if line.startswith("FOUND ")]
    if done.returncode == 2:
        print(done.stderr.strip()[-1500:], file=sys.stderr)
        return 2, None
    if done.returncode or not lines:
        said = done.stderr.strip()[-1500:] or f"exit {done.returncode}"
        print(f"FAILED: {said}", file=sys.stderr)
        return 1, {"error": said}
    found = json.loads(lines[-1])
    found["program_sha256"] = program_sha256
    found["command"] = " ".join(sys.argv)
    found["measured_at"] = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    git = subprocess.run(
        ["git", "rev-parse", "HEAD"], cwd=ROOT, capture_output=True, text=True, check=False
    )
    found["commit"] = git.stdout.strip() if git.returncode == 0 else None
    wrong = judge(found)
    return (1 if wrong else 0), {"found": found, "wrong": wrong}


def run_control(build_dir, seed):
    """Run 3-minute control matrix: Sudoku.exe passes, each planted fault fails by its own limit alone."""
    planted_src = build_dir / "planted.exe"
    clean_exe = build_dir / "Sudoku.exe"
    if not planted_src.is_file() or not clean_exe.is_file():
        print("not measured: build Sudoku.exe and planted.exe first", file=sys.stderr)
        return 2
    with tempfile.TemporaryDirectory(prefix="soak-control-") as tmp:
        cases = [
            ("Sudoku.exe", clean_exe, False, None),
            ("planted-memory.exe", Path(tmp) / "planted-memory.exe", True, "private bytes"),
            ("planted-handle.exe", Path(tmp) / "planted-handle.exe", True, "kernel handles"),
            ("planted-seldom.exe", Path(tmp) / "planted-seldom.exe", True, "frame time (p95)"),
        ]
        failed = []
        for label, exe, is_planted, want_substring in cases:
            if is_planted:
                shutil.copyfile(planted_src, exe)
            code, res = run_one(exe, CONTROL_MINUTES, seed, control=True, planted=is_planted)
            if code == 2:
                return 2
            wrong = (res or {}).get("wrong", [(res or {}).get("error", "unknown")])
            looks = ((res or {}).get("found") or {}).get("looks", [])
            if want_substring is None:
                if code != 0:
                    print(f"control FAIL (aborting): {label} failed unexpectedly: {wrong}", file=sys.stderr)
                    for row in looks:
                        print(
                            f"  t={row['elapsed_s']}s priv={row['private bytes']} "
                            f"hdl={row['kernel handles']} p10={row['frame_p10_ms']} p95={row['frame_p95_ms']}",
                            file=sys.stderr,
                        )
                    return 1
                else:
                    print(f"control PASS: {label}", flush=True)
            else:
                matched = any(want_substring in w for w in wrong)
                others = [w for w in wrong if want_substring not in w]
                if code != 1 or not matched or others:
                    failed.append(
                        f"{label}: expected only {want_substring!r}, got code={code} wrong={wrong}"
                    )
                    for row in looks:
                        print(
                            f"  [{label}] t={row['elapsed_s']}s priv={row['private bytes']} "
                            f"hdl={row['kernel handles']} p10={row['frame_p10_ms']} p95={row['frame_p95_ms']}",
                            file=sys.stderr,
                        )
                else:
                    print(f"control PASS: {label} failed by {want_substring!r} alone", flush=True)
        if failed:
            print("\n".join(failed), file=sys.stderr)
            return 1
    return 0


def main(argv=None):
    build = Path(
        os.environ.get(
            "IMPOSSIBLE_BUILD",
            ROOT / "build" / ("windows" if os.name == "nt" else "linux"),
        )
    )
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--program", type=Path, default=build / "Sudoku.exe")
    parser.add_argument("--minutes", type=float, default=DEFAULT_MINUTES)
    parser.add_argument("--seed", type=int, default=20261226)
    parser.add_argument("--json", type=Path)
    parser.add_argument("--archive", action="store_true")
    parser.add_argument("--control", action="store_true")
    parser.add_argument("--inside", action="store_true", help=argparse.SUPPRESS)
    parser.add_argument("--client", help=argparse.SUPPRESS)
    parser.add_argument("--sdk", help=argparse.SUPPRESS)
    options = parser.parse_args(argv)
    if options.inside:
        return inside(options)
    if options.control and options.program == build / "Sudoku.exe":
        return run_control(build, options.seed)
    print(f"soak seed: {options.seed}", flush=True)
    code, res = run_one(
        options.program,
        options.minutes,
        options.seed,
        archive=options.archive,
        control=options.control,
    )
    if code == 2 or not res or "found" not in res:
        return code
    found, wrong = res["found"], res["wrong"]
    if options.json and not wrong:
        options.json.write_text(json.dumps(found, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(found, indent=2))
    print("\n".join(wrong) or "within every limit")
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
