#!/usr/bin/env python3
"""Run clean_windows.ps1 inside the clean ui-test-win11 Hyper-V VM.

    python3 tests/clean_windows.py [--archive PATH] [--sha256 PATH] [--json FILE] [--wait]

Passes only three files into the VM: the archive, its expected SHA-256 digest file,
and tests/clean_windows.ps1. Never takes a VM held by another run.
"""

import argparse
import json
import os
import re
import shutil
import signal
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


def resolve_expected_digest(
    archive, sha256_file=None, record_path=None, allow_unrecorded=False, root=ROOT
):
    """Resolve the trusted archive SHA-256 from docs/releases/<version>.md by default."""
    archive = Path(archive)
    sidecar = Path(sha256_file) if sha256_file else None
    sidecar_digest = None
    if sidecar is not None and sidecar.is_file():
        parts = sidecar.read_text(encoding="utf-8").strip().split()
        if parts and re.fullmatch(r"[0-9a-fA-F]{64}", parts[0]):
            sidecar_digest = parts[0].lower()

    if allow_unrecorded:
        if not sidecar_digest:
            raise ValueError(f"missing or invalid sha256 file: {sidecar}")
        return sidecar_digest

    app = json.loads((Path(root) / "app.json").read_text(encoding="utf-8"))
    rec = Path(record_path) if record_path else Path(root) / f"docs/releases/{app['version']}.md"
    if not rec.is_file():
        raise ValueError(f"release record is missing: {rec} (pass --allow-unrecorded before recording)")
    text = rec.read_text(encoding="utf-8")
    match = re.search(r"^- Archive SHA-256: `([0-9a-f]{64})`$", text, re.M)
    if not match:
        raise ValueError(f"release record {rec} is missing Archive SHA-256")
    trusted = match.group(1).lower()
    if sidecar_digest and sidecar_digest != trusted:
        raise ValueError(
            f"sidecar sha256 {sidecar_digest} does not match release record {trusted}"
        )
    return trusted


def _is_forbidden_control_entry(entry):
    low = entry.lower()
    return any(
        token in low
        for token in (
            "sudoku",
            "rizonesoft",
            "impossible",
            "\\currentversion\\run\\",
            "\\start menu\\programs\\startup\\",
        )
    )


_ONEDRIVE_LOG_RE = re.compile(
    r"^((?:new|changed|removed):[a-z]:\\users\\[^\\]+\\appdata\\local\\microsoft\\onedrive\\logs\\.+?-)\d{4}-\d{2}-\d{2}\.\d{4}\.\d+\.\d+(\.a?odl)$"
)


def _normalize_control_entry(entry):
    low = entry.lower()
    return _ONEDRIVE_LOG_RE.sub(r"\1<date>.<hhmm>.<pid>.<seq>\2", low)


def _run_vm(in_dir, out_dir, ps_args, settings, hard_sec=270):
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
        "powershell.exe -NoProfile -ExecutionPolicy Bypass -File C:\\job\\in\\clean_windows.ps1"
        + (f" {ps_args}" if ps_args else ""),
        "-HardSec",
        str(hard_sec),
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
    popen_kwargs = {
        "stdin": subprocess.DEVNULL,
        "start_new_session": os.name != "nt",
    }
    if os.name == "nt":
        popen_kwargs["creationflags"] = subprocess.CREATE_NEW_PROCESS_GROUP
    proc = subprocess.Popen(cmd, **popen_kwargs)
    try:
        returncode = proc.wait(timeout=hard_sec + 120)
    except subprocess.TimeoutExpired:
        if os.name == "nt":
            subprocess.run(
                ["taskkill", "/F", "/T", "/PID", str(proc.pid)],
                check=False,
                capture_output=True,
                creationflags=subprocess.CREATE_NO_WINDOW,
            )
        else:
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
        try:
            proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            proc.kill()
        raise
    done = subprocess.CompletedProcess(cmd, returncode)
    res_file = out_dir / "result.json"
    meta = json.loads(res_file.read_text(encoding="utf-8")) if res_file.is_file() else {}
    return done, meta


def _print_stdout_tail(out_dir):
    stdout_log = out_dir / "stdout.txt"
    if stdout_log.is_file():
        text = stdout_log.read_text(encoding="utf-8", errors="replace")
        clean_lines = [ln for ln in text.splitlines() if ln.startswith("clean:")]
        if clean_lines:
            print("\n".join(clean_lines), file=sys.stderr)
        print(text[-3000:], file=sys.stderr)


def run_control(settings, wait_sec=120):
    work = win_temp() / f"sudoku-clean-ctrl-{os.getpid()}-{int(time.time())}"
    in_dir = work / "in"
    out_dir = work / "out"
    in_dir.mkdir(parents=True, exist_ok=True)
    try:
        shutil.copyfile(ROOT / "tests/clean_windows.ps1", in_dir / "clean_windows.ps1")
        done, meta = _run_vm(
            in_dir,
            out_dir,
            f"-Control -ControlWaitSec {wait_sec}",
            settings,
            hard_sec=max(270, wait_sec + 180),
        )
        if done.returncode in (NOT_NOW, 4) or meta.get("outcome") == "not-now":
            print(f"not now: {meta.get('reason', 'VM is busy or unavailable')}", file=sys.stderr)
            return NOT_NOW, None
        ctrl_file = out_dir / "control-result.json"
        if done.returncode != 0 or meta.get("exit") != 0 or not ctrl_file.is_file():
            _print_stdout_tail(out_dir)
            return 1, None
        data = json.loads(ctrl_file.read_text(encoding="utf-8-sig"))
        return 0, [e for e in data.get("control_changes", []) if not _is_forbidden_control_entry(e)]
    finally:
        shutil.rmtree(work, ignore_errors=True)


def run_once(archive, sha256_file, settings, record_path=None, allow_unrecorded=False):
    if not settings.get("name") or not settings.get("path"):
        print("not now: no [winvm] settings found in .conclave/local.toml", file=sys.stderr)
        return NOT_NOW, None
    if not archive.is_file():
        print(f"error: missing archive file ({archive})", file=sys.stderr)
        return 1, None
    if not VM_SCRIPT.is_file():
        print(f"error: missing {VM_SCRIPT}", file=sys.stderr)
        return 1, None
    try:
        expected_digest = resolve_expected_digest(
            archive,
            sha256_file=sha256_file,
            record_path=record_path,
            allow_unrecorded=allow_unrecorded,
        )
    except ValueError as err:
        print(f"error: {err}", file=sys.stderr)
        return 1, None

    work = win_temp() / f"sudoku-clean-{os.getpid()}-{int(time.time())}"
    in_dir = work / "in"
    out_dir = work / "out"
    in_dir.mkdir(parents=True, exist_ok=True)
    try:
        shutil.copyfile(archive, in_dir / archive.name)
        (in_dir / "expected.sha256").write_text(
            f"{expected_digest}  {archive.name}\n", encoding="utf-8"
        )
        shutil.copyfile(ROOT / "tests/clean_windows.ps1", in_dir / "clean_windows.ps1")

        done, meta = _run_vm(
            in_dir,
            out_dir,
            f"-Archive C:\\job\\in\\{archive.name} -Sha256File C:\\job\\in\\expected.sha256",
            settings,
            hard_sec=360,
        )
        if done.returncode in (NOT_NOW, 4) or meta.get("outcome") == "not-now":
            print(f"not now: {meta.get('reason', 'VM is busy or unavailable')}", file=sys.stderr)
            return NOT_NOW, None
        clean_file = out_dir / "clean-result.json"
        if not clean_file.is_file():
            _print_stdout_tail(out_dir)
            return 1, None
        result = json.loads(clean_file.read_text(encoding="utf-8-sig"))
        if done.returncode == 0 and meta.get("exit") == 0 and not result.get("unexpected"):
            return 0, result
        unexpected = result.get("unexpected") or []
        if not unexpected or not result.get("readonly_ok") or not result.get("persistence_ok"):
            if unexpected:
                print(
                    "unexpected changes:\n" + "\n".join(f"  {item}" for item in unexpected),
                    file=sys.stderr,
                )
            _print_stdout_tail(out_dir)
            return 1, None
        print(
            f"clean_windows: {len(unexpected)} unexpected entries; running clean-VM Notepad control",
            file=sys.stderr,
        )
        ctrl_code, ctrl_entries = run_control(settings)
        if ctrl_code != 0 or ctrl_entries is None:
            return ctrl_code or 1, None
        ctrl_set = {_normalize_control_entry(e) for e in ctrl_entries}
        matched = [
            e
            for e in unexpected
            if not _is_forbidden_control_entry(e) and _normalize_control_entry(e) in ctrl_set
        ]
        remaining = [
            e
            for e in unexpected
            if _is_forbidden_control_entry(e) or _normalize_control_entry(e) not in ctrl_set
        ]
        result["os_noise_observed"] = list(result.get("os_noise_observed") or []) + matched
        result["control_noise_count"] = len(matched)
        result["unexpected"] = remaining
        if remaining:
            print(
                "unexpected changes after clean-VM control:\n"
                + "\n".join(f"  {item}" for item in remaining),
                file=sys.stderr,
            )
            _print_stdout_tail(out_dir)
            return 1, None
        return 0, result
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main(argv=None):
    default_zip, default_sha = default_archive_and_sha()
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--archive", type=Path, default=default_zip)
    parser.add_argument("--sha256", type=Path, default=default_sha)
    parser.add_argument("--record", type=Path)
    parser.add_argument("--allow-unrecorded", action="store_true")
    parser.add_argument("--json", type=Path)
    parser.add_argument("--wait", action="store_true")
    args = parser.parse_args(argv)
    settings = read_winvm_settings()
    while True:
        code, result = run_once(
            args.archive,
            args.sha256,
            settings,
            record_path=args.record,
            allow_unrecorded=args.allow_unrecorded,
        )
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
