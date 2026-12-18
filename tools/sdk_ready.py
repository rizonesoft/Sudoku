#!/usr/bin/env python3
"""Whether Impossible SDK has what a Need of the plan waits for: exit 0 when it has.

    python3 tools/sdk_ready.py caption    the probe of that Need in todo/plan.json
    python3 tools/sdk_ready.py --pinned caption    whether the SDK this program is built with has it

tools/sdk_needs.json lists what is needed. It is looked for in one commit, the SDK's main on GitHub, never in its
working files, where a run may be in the middle of something, or with --pinned in the commit of sdk.json. Main is fetched when the last look is ten minutes old.
For a pin predating its documentation stamp, the stamped section on main must name that exact implementation in its receipt. Without a network the last one fetched is used. What is missing is printed.
"""
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SDK = Path(os.environ.get("IMPOSSIBLE_SDK_REPO", ROOT.parent / "SDK"))


MARK = ROOT / "build/sdk-fetched"


def git(*arguments, seconds=3):
    clean = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}
    try:
        done = subprocess.run(["git", "-C", str(SDK), *arguments], check=False, capture_output=True, text=True, encoding="utf-8",
                              timeout=seconds, stdin=subprocess.DEVNULL, env={**clean, "GIT_TERMINAL_PROMPT": "0"})
    except (OSError, subprocess.TimeoutExpired):
        return None
    return done.stdout if done.returncode == 0 else None


def newest():
    """A reader of files in the commit that is the SDK's main now. The probe has ten seconds in all."""
    stale = not MARK.is_file() or time.time() - MARK.stat().st_mtime > 600
    if stale and git("fetch", "--porcelain", "origin", "main", seconds=5) is not None:
        MARK.parent.mkdir(exist_ok=True)
        MARK.touch()
    return at((git("rev-parse", "origin/main") or "").strip())


def at(commit):
    return lambda path: (git("show", f"{commit}:{path}") if commit else None) or ""


def missing(need, read):
    """The sections of the SDK's plan that `need` waits for and that are not stamped."""
    plan = read("todo/implementation-plan.md")
    if not plan:
        return [f"no Impossible SDK to ask in {SDK}"]
    held = [section for section in need["sections"] if not re.search(rf"^\| \[x\] +\| {section} +\|", plan, re.MULTILINE)]
    for path, symbols in need.get("symbols", {}).items():
        header = read(path) or ""
        held.extend(f"{path} {symbol}" for symbol in symbols if not re.search(rf"\b{re.escape(symbol)}\b", header))
    return held


def pinned_missing(need, pin):
    held = missing(need, at(pin))
    if not held or not re.fullmatch(r"[0-9a-f]{40}", pin):
        return held
    latest = newest()
    unstamped = missing(need, latest)
    for section in held.copy():
        match = re.fullmatch(r"D([0-9]+) T([0-9]+) §([0-9]+)", section)
        if not match or section in unstamped or any(item not in need["sections"] for item in unstamped):
            continue
        domain, todo, number = match.groups()
        try:
            receipt = json.loads(latest(f"docs/reviews/d{domain}-t{todo}-s{number}.json") or "")
        except ValueError:
            continue
        if isinstance(receipt, dict) and receipt.get("ref") == section and receipt.get("implementation_sha") == pin:
            held.remove(section)
    return held


def main(arguments):
    needs = json.loads((ROOT / "tools/sdk_needs.json").read_text(encoding="utf-8"))
    pinned = arguments[:1] == ["--pinned"]
    arguments = arguments[pinned:]
    if len(arguments) != 1 or arguments[0] not in needs:
        raise SystemExit(f"usage: sdk_ready.py [--pinned] {'|'.join(needs)}")
    need = needs[arguments[0]]
    if pinned:
        lacks = pinned_missing(need, json.loads((ROOT / "sdk.json").read_text(encoding="utf-8"))["commit"])
    else:
        lacks = missing(need, newest())
    print("\n".join(f"missing: {what}" for what in lacks) or "ready")
    return bool(lacks)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
