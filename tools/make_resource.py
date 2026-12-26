#!/usr/bin/env python3
"""Generate the Windows resource script (version info and icon) for Sudoku.exe.

    python3 tools/make_resource.py --app app.json --icon identity/icon.ico --out build/generated/Sudoku.rc

Copies icon.ico beside the generated .rc so the resource script references only
the bare filename and no host absolute path ever enters the compiled binary.
"""

import argparse
import json
import os
import re
import struct
import sys
import tempfile
from pathlib import Path

SEMVER_RE = re.compile(r"^(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)$")
COMPANY = "Rizonesoft"
COPYRIGHT = "Copyright (C) Rizonesoft"
LICENSE = "GPL-3.0-only"


def parse_app(app_path):
    """Read and validate name and X.Y.Z version from app.json."""
    try:
        data = json.loads(Path(app_path).read_text(encoding="utf-8"))
    except (OSError, ValueError) as err:
        raise ValueError(f"could not read {app_path}: {err}") from err
    if not isinstance(data, dict):
        raise ValueError(f"{app_path}: root must be a JSON object")
    name = data.get("name")
    version = data.get("version")
    if not isinstance(name, str) or not name.strip() or not name.isascii():
        raise ValueError(f"{app_path}: invalid name {name!r}")
    if any(ch in name for ch in ('"', "\\", "\r", "\n")):
        raise ValueError(f"{app_path}: name contains forbidden character: {name!r}")
    if not isinstance(version, str):
        raise ValueError(f"{app_path}: version must be a string, got {version!r}")
    match = SEMVER_RE.match(version)
    if not match:
        raise ValueError(f"{app_path}: version {version!r} is not X.Y.Z")
    nums = tuple(int(match.group(i)) for i in (1, 2, 3))
    if any(n > 65535 for n in nums):
        raise ValueError(f"{app_path}: version component exceeds 65535: {version!r}")
    return name, version, nums


def validate_ico(icon_path):
    """Ensure the icon file is a valid non-empty Windows ICO."""
    data = Path(icon_path).read_bytes()
    if len(data) < 6:
        raise ValueError(f"{icon_path}: too short to be an ICO file")
    reserved, typ, count = struct.unpack_from("<HHH", data, 0)
    if reserved != 0 or typ != 1 or count < 1:
        raise ValueError(f"{icon_path}: invalid ICO header")
    if len(data) < 6 + count * 16:
        raise ValueError(f"{icon_path}: truncated ICO directory")
    for idx in range(count):
        _, _, _, _, _, _, size, offset = struct.unpack_from("<BBBBHHII", data, 6 + idx * 16)
        if size == 0 or offset + size > len(data):
            raise ValueError(f"{icon_path}: invalid ICO entry {idx}")
    return data


def rc_text(name, version, nums, icon_name):
    """Build deterministic Windows .rc text with no host-specific paths."""
    major, minor, patch = nums
    exe_name = f"{name}.exe"
    return "\n".join(
        [
            f'1 ICON "{icon_name}"',
            "",
            "1 VERSIONINFO",
            f"FILEVERSION {major},{minor},{patch},0",
            f"PRODUCTVERSION {major},{minor},{patch},0",
            "FILEFLAGSMASK 0x3fL",
            "FILEFLAGS 0x0L",
            "FILEOS 0x40004L",
            "FILETYPE 0x1L",
            "FILESUBTYPE 0x0L",
            "BEGIN",
            '    BLOCK "StringFileInfo"',
            "    BEGIN",
            '        BLOCK "040904B0"',
            "        BEGIN",
            f'            VALUE "CompanyName", "{COMPANY}\\0"',
            f'            VALUE "FileDescription", "{name}\\0"',
            f'            VALUE "FileVersion", "{version}\\0"',
            f'            VALUE "InternalName", "{name}\\0"',
            f'            VALUE "LegalCopyright", "{COPYRIGHT}\\0"',
            f'            VALUE "License", "{LICENSE}\\0"',
            f'            VALUE "OriginalFilename", "{exe_name}\\0"',
            f'            VALUE "ProductName", "{name}\\0"',
            f'            VALUE "ProductVersion", "{version}\\0"',
            "        END",
            "    END",
            '    BLOCK "VarFileInfo"',
            "    BEGIN",
            '        VALUE "Translation", 0x0409, 1200',
            "    END",
            "END",
            "",
        ]
    )


def _atomic_write_bytes(target, content):
    target = Path(target)
    target.parent.mkdir(parents=True, exist_ok=True)
    fd, tmp_name = tempfile.mkstemp(prefix=f".{target.name}.", dir=target.parent)
    try:
        with os.fdopen(fd, "wb") as handle:
            handle.write(content)
        os.chmod(tmp_name, 0o644)
        os.replace(tmp_name, target)
    except BaseException:
        if os.path.exists(tmp_name):
            os.unlink(tmp_name)
        raise


def generate(app_path, icon_path, out_path):
    """Write Sudoku.rc and copy icon.ico beside it atomically."""
    name, version, nums = parse_app(app_path)
    icon_bytes = validate_ico(icon_path)
    out = Path(out_path)
    out.parent.mkdir(parents=True, exist_ok=True)
    icon_dest = out.parent / "icon.ico"
    _atomic_write_bytes(icon_dest, icon_bytes)
    text = rc_text(name, version, nums, icon_dest.name)
    _atomic_write_bytes(out, text.encode("utf-8"))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--app", type=Path, required=True, help="path to app.json")
    parser.add_argument("--icon", type=Path, required=True, help="path to icon.ico")
    parser.add_argument("--out", type=Path, required=True, help="output .rc path")
    args = parser.parse_args(argv)
    try:
        generate(args.app, args.icon, args.out)
    except (OSError, ValueError) as err:
        print(f"error: {err}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
