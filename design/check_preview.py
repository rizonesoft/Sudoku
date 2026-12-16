"""Verify the approved browser fixtures without writing or accepting new baselines."""

import json
import subprocess
import sys
from io import BytesIO
from pathlib import Path

from PIL import Image
from playwright.sync_api import sync_playwright

HERE = Path(__file__).resolve().parent
STATES = {
    "ready": "load(0)",
    "playing": """
        for (let i of [0,13,41]) {select(i);enter(answer[i])}
        toggle()
        for (let i of [22,53,60]) {
            select(i)
            digits.filter(n=>!peers[i].some(j=>values[j]===n)).slice(0,3).forEach(enter)
        }
        toggle();select(41);elapsed=158000;clock()
    """,
    "notes": "select(53);toggle()",
    "paused": "$('#pause').click()",
    "replace": "$('#yes').click();$('#new').click()",
    "conflict": "$('#cancel').click();load(0);select(0);enter(9);inspect()",
    "where": "load(8);explain()",
    "why": "$('#next').click()",
    "digit": "$('#next').click()",
    "solved": "load(0);elapsed=476000;for(let i of ids)if(!puzzle[i]){select(i);enter(answer[i])}",
}


def verify_symbols(page, sdk):
    pin = json.loads((HERE.parent / "sdk.json").read_text())["commit"]
    icons = page.evaluate("ico")
    for name in (
        "Undo",
        "Redo",
        "Delete",
        "Edit",
        "CheckMark",
        "Lightbulb",
        "Add",
        "Pause",
        "ChevronDownSmall",
        "QuietHours",
        "Brightness",
    ):
        path = f"icons/regular/{name}.20.svg"
        svg = subprocess.check_output(
            ["git", "-C", sdk, "show", f"{pin}:{path}"], text=True
        )
        if icons.get(name) != svg.strip():
            raise SystemExit(f"Symbol mismatch at {pin} for {name}")


def verify_frames(page):
    page.add_init_script("performance.now=()=>0")
    page.goto((HERE / "sudoku.html").as_uri())
    page.evaluate(
        "async()=>{await Promise.all(Array.from(document.fonts,f=>f.load()));await document.fonts.ready}"
    )
    verify_symbols(
        page, Path(sys.argv[1]) if len(sys.argv) > 1 else HERE.parents[1] / "SDK"
    )
    for theme in ("dark", "light"):
        page.evaluate(
            "light=>{app.classList.toggle('light',light);theme()}", theme == "light"
        )
        for state, action in STATES.items():
            page.evaluate("()=>{" + action + "}")
            page.evaluate("()=>{clock();return document.fonts.ready}")
            target = page if state in ("paused", "replace") else page.locator("article")
            actual = Image.open(BytesIO(target.screenshot())).convert("RGBA")
            path = HERE / "frames" / f"{state}-{theme}.png"
            expected = Image.open(path).convert("RGBA")
            if actual.size != expected.size or actual.tobytes() != expected.tobytes():
                raise SystemExit(f"Preview differs from {path.name}")


if __name__ == "__main__":
    with sync_playwright() as playwright:
        browser = playwright.chromium.launch(
            args=["--disable-partial-raster", "--disable-partial-swap"]
        )
        try:
            verify_frames(
                browser.new_page(
                    viewport={"width": 550, "height": 960}, device_scale_factor=1
                )
            )
            print(
                f"Chromium {browser.version}, 11 SDK symbols and 20 preview frames verified"
            )
        finally:
            browser.close()
