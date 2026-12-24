#!/usr/bin/env python3
"""Write the resource of Sudoku.exe, its icon and what Windows shows as its version, from app.json.

    python3 tools/make_resource.py <folder>

CMakeLists.txt runs this. The folder gets Sudoku.rc and a copy of the icon beside it.
"""

import argparse
import datetime
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FIRST_YEAR = 2026


def text(value):
    """A string of a resource: quotes are doubled, and a backslash or a line break would mean something."""
    if not re.fullmatch(r"[ -\[\]-~]+", value):
        raise SystemExit(f"error: {value!r} cannot stand in the resource")
    return '"' + value.replace('"', '""') + '"'


def last_year(changes):
    """The year of the newest version, so that the same source gives the same program in any year."""
    dated = re.search(r"^## \S+ \((\d{4}-\d\d-\d\d)\)$", changes, re.MULTILINE)
    if not dated:
        raise SystemExit("error: CHANGELOG.md has no version with a date")
    return datetime.date.fromisoformat(dated[1]).year


def fields(app, changes):
    """The strings that Windows shows under Details."""
    year = last_year(changes)
    years = str(year) if year == FIRST_YEAR else f"{FIRST_YEAR}-{year}"
    return {
        "CompanyName": app["publisher"],
        "FileDescription": app["label"],
        "FileVersion": app["version"],
        "InternalName": app["name"],
        "LegalCopyright": f"Copyright {years} {app['publisher']}. Licence: GPL-3.0-only.",
        "OriginalFilename": app["name"] + ".exe",
        "ProductName": app["label"],
        "ProductVersion": app["version"],
    }


def resource(app, changes):
    number = ",".join(app["version"].split(".")) + ",0"
    values = "\n".join(
        f'            VALUE "{k}", {text(v)}' for k, v in fields(app, changes).items()
    )
    return f"""1 ICON "Sudoku.ico"
1 VERSIONINFO
FILEVERSION {number}
PRODUCTVERSION {number}
FILEFLAGSMASK 0x3f
FILEFLAGS 0
FILEOS 0x40004
FILETYPE 1
FILESUBTYPE 0
BEGIN
    BLOCK "StringFileInfo"
    BEGIN
        BLOCK "040904b0"
        BEGIN
{values}
        END
    END
    BLOCK "VarFileInfo"
    BEGIN
        VALUE "Translation", 0x409, 1200
    END
END
"""


def write(path, data):
    """Only when it is another one, so that nothing is built again for nothing."""
    if not path.is_file() or path.read_bytes() != data:
        path.write_bytes(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("folder", type=Path)
    folder = parser.parse_args().folder
    app = json.loads((ROOT / "app.json").read_text(encoding="utf-8"))
    changes = (ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
    folder.mkdir(parents=True, exist_ok=True)
    write(folder / "Sudoku.ico", (ROOT / app["icon"]).read_bytes())
    write(folder / "Sudoku.rc", resource(app, changes).encode("ascii"))


if __name__ == "__main__":
    main()
