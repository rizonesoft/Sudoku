"""Capture Sudoku from WSL and check the selected states against the approved design.

Use --program to override IMPOSSIBLE_BUILD/Sudoku-capture.exe, build/linux/Sudoku-capture.exe or PATH.
Each invocation writes <state>-<theme>.png and layout.json keyed by the canonical
state slug, with a single string for each ink and fill. See design/SPEC.md.
"""

import argparse
import json
import os
import shutil
import signal
import stat
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.windows_test import capture_root, run_windows

sys.path.insert(0, str(ROOT / "design"))
sys.path.insert(0, str(ROOT / ".conclave"))
import check_design as design
from local_settings import load_local_settings


def windows(path):
    return subprocess.check_output(
        ["wslpath", "-w", str(path.resolve())], text=True, timeout=5
    ).strip()


def group_running(group):
    # A grandchild can still be exiting after wait() reaps the renderer.
    # Zombies have released their files and can only be reaped by their parent.
    for entry in Path("/proc").iterdir():
        if not entry.name.isdecimal():
            continue
        try:
            if os.getpgid(int(entry.name)) != group:
                continue
            fields = (entry / "stat").read_bytes().rsplit(b") ", 1)[1].split()
            if int(fields[2]) == group and fields[0] != b"Z":
                return True
        except (ProcessLookupError, FileNotFoundError):
            continue
    return False


def run(command, timeout):
    if Path(command[0]).suffix.lower() == ".exe":
        code = run_windows(command, timeout=timeout).returncode
        if code:
            raise ValueError(f"{command[0]} exited with {code}")
        return
    with subprocess.Popen(
        command, start_new_session=True, stdin=subprocess.DEVNULL
    ) as process:
        try:
            code = process.wait(timeout)
        finally:
            try:
                os.killpg(process.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            else:
                process.wait(timeout=5)
                deadline = time.monotonic() + 5
                while group_running(process.pid):
                    if time.monotonic() >= deadline:
                        raise OSError("capture process group did not exit")
                    time.sleep(0.01)
        if code:
            raise ValueError(f"{command[0]} exited with {code}")


def launch(app, state, theme, folder, timeout=30, size=None):
    if app.suffix.lower() == ".exe":
        shell = (
            shutil.which("powershell.exe")
            or subprocess.check_output(
                [
                    "wslpath",
                    "-u",
                    r"C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe",
                ],
                text=True,
                timeout=5,
            ).strip()
        )
        run(
            [
                shell,
                "-NoLogo",
                "-NonInteractive",
                "-NoProfile",
                "-File",
                windows(Path(__file__).with_name("capture.ps1")),
                windows(app),
                state,
                theme,
                windows(folder),
                str(timeout * 1000),
                *([size] if size else []),
            ],
            timeout + 10,
        )
    else:
        run(
            [app, "--design-state", state, "--theme", theme, "--out", folder]
            + (["--size", size] if size else []),
            timeout,
        )


def ordinary(path):
    info = path.lstat()
    if not stat.S_ISREG(info.st_mode) or info.st_nlink != 1:
        raise ValueError(f"expected private regular file {path}")
    return path


def capture(app, state, theme, size, out, other=False):
    key = f"{state}-{theme}"
    if app.suffix.lower() == ".exe":
        with tempfile.TemporaryDirectory(dir=capture_root()) as tmp:
            return collect(app, state, theme, size, out, Path(tmp) / key, other)
    return collect(app, state, theme, size, out, out / key, other)


def collect(app, state, theme, size, out, folder, other=False):
    key = f"{state}-{theme}"
    if other:  # not the page's own
        launch(app, state, theme, folder, size="x".join(map(str, size)))
    else:
        launch(app, state, theme, folder)
    if folder.is_symlink():
        raise ValueError("capture directory replaced")
    path = ordinary(folder / f"{key}.png")
    with Image.open(path, formats=["PNG"]) as image:
        image.verify()
    with path.open("rb") as stream:
        stream.seek(-12, 2)
        if stream.read() != b"\0\0\0\0IEND\xaeB`\x82":
            raise ValueError("incomplete PNG")
    with Image.open(path) as image:
        image.load()
    shutil.copyfile(path, out / path.name)
    record = json.loads(ordinary(folder / "layout.json").read_text(encoding="utf-8"))
    if list(record) != [state] or record[state]["size"] != size:
        raise ValueError("wrong layout state or size")
    return record[state]


def merge(dark, light):
    for a, b in zip(dark["items"], light["items"], strict=True):
        for field in ("ink", "fill"):
            pair = [a.pop(field), b.pop(field)]
            if not all(isinstance(value, str) for value in pair):
                raise ValueError(f"expected scalar {field}")
            a[field] = b[field] = pair
        if a != b or not design.has_box(a):
            raise ValueError(
                f"theme layouts disagree or invalid box at {a.get('name')}"
            )
    return dark


def differences(out, scratch):
    for path in out.glob("*.png"):
        with Image.open(design.FRAMES / path.name) as ref, Image.open(path) as got:
            size = tuple(map(max, ref.size, got.size))

            def padded(image, size=size):
                canvas = Image.new("RGB", size)
                canvas.paste(image.convert("RGB"))
                return canvas

            diff = ImageChops.difference(padded(ref), padded(got))
            if diff.getbbox() or ref.size != got.size:
                with tempfile.NamedTemporaryFile(
                    prefix=path.stem + "-", suffix=".png", dir=scratch, delete=False
                ) as f:
                    try:
                        diff.save(f, format="PNG")
                        f.flush()
                    except OSError:
                        Path(f.name).unlink(missing_ok=True)
                        raise
                print("Difference:", f.name)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("states", nargs="*")
    parser.add_argument("--program", type=Path)
    parser.add_argument("--below-title", action="store_true")
    parser.add_argument("--within")
    parser.add_argument("--width", type=int, choices=design.WIDTHS)
    args = parser.parse_args()
    try:
        want = json.loads(design.LAYOUT.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        selected = ", ".join(map(design.slug, args.states)) or "all states"
        print(f"{selected} (dark/light): {design.LAYOUT}: {error}", file=sys.stderr)
        return 1
    states = list(dict.fromkeys(map(design.slug, args.states))) or list(
        design.GROWING if args.width else want
    )
    for state in states:
        if state not in want:
            parser.error(f"unknown state {state!r}")
    app = (
        args.program
        or Path(os.getenv("IMPOSSIBLE_BUILD", ROOT / "build/linux"))
        / "Sudoku-capture.exe"
    )
    if not args.program and not app.exists() and "IMPOSSIBLE_BUILD" not in os.environ:
        app = Path(shutil.which("Sudoku-capture.exe") or app)
    key = states[0] + "-dark"
    try:
        settings, _ = load_local_settings(ROOT)
        scratch = settings.get("paths", {}).get("scratch") or None
        with tempfile.TemporaryDirectory(dir=scratch) as tmp:
            out = Path(tmp)
            layouts = {}
            for state in states:
                themes = []
                for theme in design.THEMES:
                    key = f"{state}-{theme}"
                    size = want[state]["size"]
                    other = {}
                    if args.width:
                        size = list(design.window(args.width, state))
                        other = {"other": True}
                    themes.append(
                        capture(app.resolve(), state, theme, size, out, **other)
                    )
                key = f"{state}-dark/light"
                layouts[state] = merge(*themes)
            key = ", ".join(states) + " (dark/light)"
            (out / "layout.json").write_text(json.dumps(layouts), encoding="utf-8")
            command = [
                sys.executable,
                design.__file__,
                "--candidate",
                out,
                "--states",
                *states,
            ]
            if args.width:
                command.extend(["--width", str(args.width)])
            if args.below_title:
                command.append("--below-title")
            if args.within is not None:
                if not args.within:
                    raise ValueError("empty element name")
                command.extend(["--within", args.within])
            if subprocess.run(command, check=False).returncode:
                print(f"{key}: comparison failed", file=sys.stderr)
                if not args.width:  # its frames are not kept
                    differences(out, scratch)
                return 1
    except (
        OSError,
        ValueError,
        TypeError,
        KeyError,
        AttributeError,
        SyntaxError,
        subprocess.SubprocessError,
    ) as error:
        print(f"{key}: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
