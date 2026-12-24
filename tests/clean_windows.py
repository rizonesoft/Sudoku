#!/usr/bin/env python3
"""Install Sudoku on a clean Windows, play, start it again and remove it, and see what stays.

    python3 tests/clean_windows.py [build/release] [--json FILE]

It uses the test machine of Impossible SDK, which is put back to a fresh Windows 11 before each run and has no network,
no developer tools and an ordinary desktop. That machine gets the archive, the digest of the archive and
tests/clean_windows.ps1, which uses only what Windows brings. The digest is the one of docs/releases/<version>.md. An
archive that has no record yet needs --unrecorded.

Exit code: 0 when nothing is wrong, 1 when something is, and 2 when the machine is in use.
"""

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools import package
from tools.windows_test import capture_root, native

NOT_NOW = (4, 75)  # another run holds the machine, or there is no memory for it
SCRIPT = ROOT / "tests/clean_windows.ps1"


def settings(sdk):
    """Which machine the SDK's checkout on this computer uses."""
    file = sdk / ".conclave/local.toml"
    found = tomllib.loads(file.read_text(encoding="utf-8")) if file.exists() else {}
    if not {"name", "path"} <= set(found.get("winvm", {})):
        raise SystemExit(f"error: {file} names no test machine ([winvm])")
    return found["winvm"]


def expected(archive, digest, unrecorded):
    """The digest that the machine is told: that of the record, which came another way than the archive."""
    version = archive.name.split("-")[1]
    page = package.page(version)
    if unrecorded:
        return digest
    if not page.exists():
        raise SystemExit(
            f"error: {page} is not there: write it first, or say --unrecorded"
        )
    return package.recorded(page.read_text(encoding="utf-8"))["Archive"]


def run(archive, digest):
    """Run the script in the machine: its exit code and what it left."""
    sdk = Path(os.environ.get("IMPOSSIBLE_SDK_REPO", ROOT.parent / "SDK"))
    machine = settings(sdk)
    with tempfile.TemporaryDirectory(dir=capture_root(), prefix="sudoku-clean-") as tmp:
        job, out = Path(tmp) / "in", Path(tmp) / "out"
        job.mkdir()
        shutil.copyfile(archive, job / archive.name)
        shutil.copyfile(SCRIPT, job / SCRIPT.name)
        (job / "digest.txt").write_text(digest + "\n", encoding="ascii")
        turn = "bosun run --ns Bosun.VM --slots 1 --min-avail-mb 5120 --max-wait 600 --"
        command = [
            *(turn.split() if shutil.which("bosun") else ()),
            *("powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File"),
            native(sdk / "tools/winvm/vm.ps1"),
            *("-Run", "-Name", machine["name"], "-VmPath", machine["path"]),
            *("-In", native(job), "-Out", native(Path(tmp)) + "\\out", "-Command"),
            (
                "powershell.exe -NoProfile -ExecutionPolicy Bypass"
                f" -File C:\\job\\in\\{SCRIPT.name} -Archive {archive.name}"
            ),
            *("-HardSec", "270"),
        ]
        if others := machine.get("avoid"):
            command += ["-Avoid", ",".join(others)]
        code = subprocess.run(command, check=False, timeout=1200).returncode
        for said in sorted(out.glob("std*.txt")):
            print(said.read_text(encoding="utf-8", errors="replace").strip())
        found = out / "found.json"
        return code, json.loads(
            found.read_text(encoding="utf-8")
        ) if found.exists() else None


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("folder", type=Path, nargs="?", default=ROOT / "build/release")
    parser.add_argument(
        "--json", type=Path, help="write the numbers for tools/package.py --record"
    )
    parser.add_argument(
        "--unrecorded", action="store_true", help="it has no record yet"
    )
    options = parser.parse_args()
    archive, digest, files = package.pair(options.folder)
    code, found = run(archive, expected(archive, digest, options.unrecorded))
    if code in NOT_NOW:
        print("not now: the machine is in use", file=sys.stderr)
        return 2
    if not found:
        print(f"error: the machine ended with {code} and said nothing", file=sys.stderr)
        return 1
    if options.json:
        program = hashlib.sha256(files["Sudoku.exe"]).hexdigest()
        said = {"tool": "clean_windows", "program": program, **found}
        options.json.write_text(json.dumps(said, indent=1) + "\n", encoding="utf-8")
    return 1 if found["wrong"] or code else 0


if __name__ == "__main__":
    sys.exit(main())
