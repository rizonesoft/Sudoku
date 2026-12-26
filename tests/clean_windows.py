#!/usr/bin/env python3
"""Run clean_windows.ps1 inside the clean ui-test-win11 Hyper-V VM.

    python3 tests/clean_windows.py [--archive PATH] [--sha256 PATH] [--json FILE] [--wait]

Passes only three files into the VM: the archive, its expected SHA-256 digest file,
and tests/clean_windows.ps1. Never takes a VM held by another run.
"""

import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SDK_REPO = ROOT.parent / "SDK"
VM_SCRIPT = SDK_REPO / "tools/winvm/vm.ps1"
NOT_NOW = 75
RETRY_SECONDS = 60


def read_winvm_settings(root=ROOT):
    for cfg in (root / ".conclave/local.toml", SDK_REPO / ".conclave/local.toml"):
        if cfg.is_file():
            data = tomllib.loads(cfg.read_text(encoding="utf-8"))
            if "winvm" in data:
                return data["winvm"]
    return {}


def win_path(path):
    if os.name == "nt":
        return str(path)
    return subprocess.check_output(["wslpath", "-w", str(path)], text=True, timeout=30).strip()


def powershell_exe():
    if os.name == "nt":
        return "powershell.exe"
    if found := shutil.which("powershell.exe"):
        return found
    candidate = Path("/mnt/c/Windows/System32/WindowsPowerShell/v1.0/powershell.exe")
    if candidate.is_file():
        return str(candidate)
    where = shutil.which("where.exe") or "/mnt/c/Windows/System32/where.exe"
    win_ps = subprocess.check_output([where, "powershell.exe"], text=True).splitlines()[0]
    return subprocess.check_output(["wslpath", "-u", win_ps], text=True).strip()


def win_temp():
    if os.name == "nt":
        return Path(tempfile.gettempdir())
    text = subprocess.check_output(
        [powershell_exe(), "-NoProfile", "-Command", "[IO.Path]::GetTempPath()"],
        stdin=subprocess.DEVNULL,
        text=True,
        timeout=60,
    ).strip()
    return Path(
        subprocess.check_output(["wslpath", "-u", text], text=True, timeout=30).strip()
    )


def default_archive_and_sha(root=ROOT):
    app = json.loads((root / "app.json").read_text(encoding="utf-8"))
    version = app["version"]
    release = root / "build/release"
    archive = release / f"Sudoku-{version}-windows-x64.zip"
    sha = release / f"Sudoku-{version}-windows-x64.zip.sha256"
    return archive, sha


def run_once(archive, sha256_file, settings):
    if not settings.get("name") or not settings.get("path"):
        print("not now: no [winvm] settings found in .conclave/local.toml", file=sys.stderr)
        return NOT_NOW, None
    if not archive.is_file() or not sha256_file.is_file():
        print(f"error: missing archive or sha256 file ({archive}, {sha256_file})", file=sys.stderr)
        return 1, None
    if not VM_SCRIPT.is_file():
        print(f"error: missing {VM_SCRIPT}", file=sys.stderr)
        return 1, None

    work = win_temp() / f"sudoku-clean-{os.getpid()}-{int(time.time())}"
    in_dir = work / "in"
    out_dir = work / "out"
    in_dir.mkdir(parents=True, exist_ok=True)
    try:
        shutil.copyfile(archive, in_dir / archive.name)
        shutil.copyfile(sha256_file, in_dir / sha256_file.name)
        shutil.copyfile(ROOT / "tests/clean_windows.ps1", in_dir / "clean_windows.ps1")

        ps_cmd = [
            powershell_exe(),
            "-NoProfile",
            "-ExecutionPolicy",
            "Bypass",
            "-File",
            win_path(VM_SCRIPT),
            "-Run",
            "-Name",
            settings["name"],
            "-VmPath",
            settings["path"],
            "-In",
            win_path(in_dir),
            "-Out",
            win_path(out_dir),
            "-Command",
            r"powershell.exe -NoProfile -ExecutionPolicy Bypass -File C:\job\in\clean_windows.ps1",
            "-HardSec",
            "270",
        ]
        if settings.get("avoid"):
            ps_cmd += ["-Avoid", ",".join(settings["avoid"])]
        if shutil.which("bosun"):
            cmd = [
                "bosun",
                "run",
                "--ns",
                "Bosun.VM",
                "--slots",
                "1",
                "--min-avail-mb",
                "5120",
                "--max-wait",
                "10",
                "--or-skip",
                "--",
                *ps_cmd,
            ]
        else:
            cmd = ps_cmd

        done = subprocess.run(cmd, stdin=subprocess.DEVNULL, check=False, timeout=360)
        res_file = out_dir / "result.json"
        meta = json.loads(res_file.read_text(encoding="utf-8")) if res_file.is_file() else {}
        if done.returncode in (NOT_NOW, 4) or meta.get("outcome") == "not-now":
            print(f"not now: {meta.get('reason', 'VM is busy or unavailable')}", file=sys.stderr)
            return NOT_NOW, None
        clean_file = out_dir / "clean-result.json"
        if done.returncode != 0 or meta.get("exit") != 0 or not clean_file.is_file():
            if clean_file.is_file():
                partial = json.loads(clean_file.read_text(encoding="utf-8-sig"))
                if partial.get("unexpected"):
                    print(
                        "unexpected changes:\n"
                        + "\n".join(f"  {item}" for item in partial["unexpected"]),
                        file=sys.stderr,
                    )
            stdout_log = out_dir / "stdout.txt"
            if stdout_log.is_file():
                print(stdout_log.read_text(encoding="utf-8", errors="replace")[-3000:], file=sys.stderr)
            return 1, None
        return 0, json.loads(clean_file.read_text(encoding="utf-8-sig"))
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main(argv=None):
    default_zip, default_sha = default_archive_and_sha()
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--archive", type=Path, default=default_zip)
    parser.add_argument("--sha256", type=Path, default=default_sha)
    parser.add_argument("--json", type=Path)
    parser.add_argument("--wait", action="store_true")
    args = parser.parse_args(argv)
    settings = read_winvm_settings()
    while True:
        code, result = run_once(args.archive, args.sha256, settings)
        if code != NOT_NOW or not args.wait:
            break
        time.sleep(RETRY_SECONDS)
    if code != 0 or result is None:
        return code or 1
    if args.json:
        args.json.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(result, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
