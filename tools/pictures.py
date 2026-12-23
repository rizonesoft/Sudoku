#!/usr/bin/env python3
"""Make the pictures of the README and the guides with the program itself, or see that they are still true.

    python3 tools/pictures.py            write docs/pictures/
    python3 tools/pictures.py --check    exit 1 when one is not what the program shows now

Run it in WSL. The program is Sudoku-capture.exe in build/linux or IMPOSSIBLE_BUILD. It has the window of
Sudoku.exe and shows a named state that tests/capture.c holds, and nothing of the PC it runs on.
"""

import argparse
import contextlib
import ctypes
import json
import os
import shutil
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools import check_native
from tools.readme import verified

PICTURES = ROOT / "docs/pictures"
# Each scene and the section whose work it shows.
SCENES = {"playing": 15, "colours-and-lock": 15, "hint": 16}
THEMES = ("light", "dark")
WORK = ".pictures-at-work"


def chunks(path):
    """The names of the parts of a PNG."""
    data, at, found = path.read_bytes(), 8, []
    while at < len(data):
        size = int.from_bytes(data[at : at + 4], "big")
        found.append(data[at + 4 : at + 8].decode("latin-1"))
        at += size + 12
    if at != len(data) or found[-1:] != ["IEND"]:
        raise ValueError(f"{path.name} is not whole")
    return set(found)


def draw(folder, scenes):
    program = Path(os.environ.get("IMPOSSIBLE_BUILD", ROOT / "build/linux"))
    program = (program / "Sudoku-capture.exe").resolve()
    want = json.loads((ROOT / "design/layout.json").read_text(encoding="utf-8"))
    jobs = [(scene, theme) for scene in scenes for theme in THEMES]

    def one(job):
        check_native.capture(program, *job, want[job[0]]["size"], folder)

    with ThreadPoolExecutor(2) as pool:
        list(pool.map(one, jobs))
    return {f"{scene}-{theme}.png" for scene, theme in jobs}


def compare(kept, drawn, names):
    """What is wrong with the pictures in `kept`."""
    there = {p.name for p in kept.iterdir()} if kept.is_dir() else set()
    wrong = [f"{name} is missing" for name in sorted(names - there)]
    wrong += [f"{name} is not one of the pictures" for name in sorted(there - names)]
    for name in sorted(names & there):
        try:
            if chunks(kept / name) - {"IHDR", "IDAT", "IEND"}:
                wrong.append(f"{name} holds more than its picture")
        except ValueError as error:
            wrong.append(str(error))
            continue
        with Image.open(kept / name) as a, Image.open(drawn / name) as b:
            a, b = a.convert("RGBA"), b.convert("RGBA")
            if a.size != b.size or ImageChops.difference(a, b).getbbox(
                alpha_only=False
            ):
                wrong.append(f"{name} is not what the program shows")
    return wrong


def publish(made, kept):
    """Put the whole folder `made` in the place of `kept` in one step. What was there is in `made` then."""
    if not kept.exists():
        os.rename(made, kept)
        return
    exchange = 2
    libc = ctypes.CDLL(None, use_errno=True)
    if libc.renameat2(-100, os.fsencode(made), -100, os.fsencode(kept), exchange):
        code = ctypes.get_errno()
        raise OSError(code, os.strerror(code), str(kept))


def make(kept, scenes, drawing=draw):
    """Draw all pictures beside `kept`. Whatever fails before the end leaves `kept` as it was.

    A folder that cannot be removed is no failure: a later run removes it."""
    # Whatever is in this folder is of this tool, and nothing else beside the pictures is.
    work = kept.parent / WORK
    work.mkdir(parents=True, exist_ok=True)
    for old in work.iterdir():  # of a run that was ended, not one at work
        if time.time() - old.stat().st_mtime > 3600:
            shutil.rmtree(old, ignore_errors=True)
    made = Path(tempfile.mkdtemp(dir=work))
    try:
        names = drawing(made, scenes)
        if wrong := compare(made, made, names):
            raise ValueError("; ".join(wrong))
        made.chmod(0o755)
        publish(made, kept)
    finally:
        shutil.rmtree(made, ignore_errors=True)
        with contextlib.suppress(
            OSError
        ):  # another run is at work, or something is held
            work.rmdir()


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true")
    options = parser.parse_args()
    if early := [s for s, section in SCENES.items() if section not in verified()]:
        sys.exit(f"error: not verified yet: {', '.join(early)}")
    if not options.check:
        make(PICTURES, SCENES)
        print(f"{len(SCENES) * len(THEMES)} pictures")
        return 0
    with tempfile.TemporaryDirectory() as folder:
        wrong = compare(PICTURES, Path(folder), draw(Path(folder), SCENES))
    print("\n".join(wrong) or f"{len(SCENES) * len(THEMES)} pictures match the program")
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
