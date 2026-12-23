"""Exercise the capture boundary with one independently emitted theme per process."""

import importlib.util
import json
import os
import subprocess
import sys
import tempfile
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DESIGN = ROOT / "design"
SCRIPT = ROOT / "tools/check_native.py"
FIXTURE = """#!/usr/bin/env python3
import argparse, json, os, shutil, sys, time, subprocess
from pathlib import Path
parser = argparse.ArgumentParser()
parser.add_argument('--design-state', required=True)
parser.add_argument('--theme', choices=['dark','light'], required=True)
parser.add_argument('--out', type=Path, required=True)
a = parser.parse_args()
s, t, out = a.design_state, a.theme, a.out
out.mkdir()
base = Path(__file__).parent
key = s+'-'+t
with (base/'calls').open('a') as f:
    print(key, out, file=f)
mode = os.environ['FAULT']
if mode == 'hang':
    child = subprocess.Popen([sys.executable,'-c','import time; time.sleep(40)'])
    (base/'pids').write_text(f'{os.getpid()} {child.pid}')
    time.sleep(40)
d = Path(DESIGN)
png = out/(key+'.png')
layout = out/'layout.json'
one = json.loads((d/'layout.json').read_text())[s]
items = one['items']
for item in items:
    for field in ('ink','fill'):
        item[field] = item[field][int(t=='light')]
if mode == t: items[3]['box'][0] += 1
if mode in ('ink','fill') and t=='light': items[0][mode]='bad'
if mode == 'fraction': items[3]['box'][2]=35.4
if mode == 'layoutsize': one['size'][1]+=1
if mode == 'title': items[1]['box'][0]+=1
if mode == 'move': items[3]['box'][0]+=1
if mode == 'shift':
    x,y,w,h = items[12]['box']
    for item in items:
        a,b,c,e=item['box']
        if x<=a and y<=b and a+c<=x+w+.5 and b+e<=y+h+.5: item['box'][0]+=1
layout.write_text(json.dumps({s:one}))
if mode == 'missing': sys.exit()
source=d/'frames'/png.name
shutil.copy(source,png)
if mode in ('link','fifo','linkjson','fifojson'):
    p=layout if mode.endswith('json') else png
    p.unlink()
    if mode.startswith('link'): p.symlink_to(source.resolve())
    else: os.mkfifo(p)
if mode=='exit': sys.exit(7)
if mode=='short': png.write_bytes(png.read_bytes()[:-12])
if mode=='bad': layout.write_text('{')
if mode in ('erase','colour','size','bar','inside'):
    from PIL import Image
    im=Image.open(source).convert('RGB')
    if mode=='erase': im.paste(im.getpixel((16,40)),(16,40,52,64))
    if mode=='bar': im.paste('red',(0,0,100,30))
    if mode=='inside': im.paste('red',(80,180,120,220))
    if mode=='colour': im=im.point(lambda n:min(255,n+3))
    if mode=='size': im=im.crop((0,0,451,657))
    im.save(png)
"""


@unittest.skipUnless(
    os.name == "posix"
    and importlib.util.find_spec("PIL")
    and importlib.util.find_spec("numpy"),
    "WSL capture tests",
)
class Capture(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.base = Path(tmp.name)
        self.app = self.base / "stand in"
        self.app.write_text(FIXTURE.replace("DESIGN", repr(str(DESIGN))))
        self.app.chmod(0o700)

    def check(self, mode="", args=("Playing",), ok=False):
        import signal

        with subprocess.Popen(
            [sys.executable, SCRIPT, "--program", self.app, *args],
            start_new_session=True,
            cwd=ROOT,
            env=dict(os.environ, FAULT=mode, TMPDIR=str(self.base)),
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        ) as run:
            try:
                output, _ = run.communicate(timeout=60)
            except BaseException:
                os.killpg(run.pid, signal.SIGKILL)
                raise
        self.assertEqual(run.returncode == 0, ok, output)
        if not ok:
            self.assertIn("playing", output)
        return output

    def test_windows_capture_never_launches_directly(self):
        from unittest.mock import patch

        from tools import check_native as native

        with (
            patch.object(
                native.subprocess, "Popen", side_effect=AssertionError("visible launch")
            ),
            patch.object(native, "run_windows", create=True) as launcher,
        ):
            launcher.return_value.returncode = 0
            native.run(["powershell.exe", "-NoProfile"], 20)
            launcher.assert_called_once_with(
                ["powershell.exe", "-NoProfile"], timeout=20
            )

    def test_default_capture(self):
        from unittest.mock import patch

        from tools import check_native

        with (
            patch.dict(os.environ, IMPOSSIBLE_BUILD=str(self.base)),
            patch.object(
                check_native, "capture", side_effect=ValueError("stop")
            ) as capture,
            patch.object(sys, "argv", ["check_native", "playing"]),
            patch("sys.stderr"),
        ):
            self.assertEqual(check_native.main(), 1)
            self.assertEqual(
                capture.call_args.args[0], self.base / "Sudoku-capture.exe"
            )

    def test_calls(self):
        calls = self.base / "calls"
        for states in (["Playing", "All notes"], []):
            self.check(args=states, ok=True)
            names = (
                ["playing", "all-notes"]
                if states
                else json.loads((DESIGN / "layout.json").read_text())
            )
            self.assertCountEqual(
                [r.split()[0] for r in calls.read_text().splitlines()],
                [s + "-" + t for s in names for t in ("dark", "light")],
            )
            calls.unlink()
        self.check(args=["playing-unknown"])
        self.assertFalse(calls.exists())

    def test_refusals(self):
        self.check(ok=True)
        for mode in [
            "exit",
            "missing",
            "short",
            "bad",
            "size",
            "dark",
            "light",
            "move",
            "erase",
            "colour",
            "ink",
            "fill",
            "link",
            "fifo",
            "linkjson",
            "fifojson",
        ]:
            with self.subTest(mode=mode):
                output = self.check(mode)
                if mode == "colour":
                    from PIL import Image

                    path = Path(
                        next(
                            r
                            for r in output.splitlines()
                            if r.startswith("Difference: ")
                        )[12:]
                    )
                    self.assertEqual(path.parent, self.base)
                    with Image.open(path) as image:
                        self.assertEqual(image.getpixel((80, 180)), (3, 3, 3))
        self.check(ok=True)

    def test_fraction(self):
        self.check("fraction", ["Playing", "--within", "Easy"], True)

    def test_regions(self):
        for flags in (["--below-title"], ["--within", "Sudoku grid"]):
            args = ["Playing", *flags]
            self.check("title", args, True)
            self.check("bar", args, True)
            for mode in ("size", "inside", "shift", "layoutsize"):
                self.check(mode, args)
        for name in ("unknown", "symbol"):
            self.check(args=["Playing", "--within", name])

    def test_parallel(self):
        with ThreadPoolExecutor(2) as pool:
            list(pool.map(lambda _: self.check(ok=True), range(2)))
        paths = [
            line.split(" ", 1)[1]
            for line in (self.base / "calls").read_text().splitlines()
        ]
        self.assertEqual(len(set(paths)), 4)
        self.assertFalse(any(Path(p).exists() for p in paths))

    def test_errors(self):
        import contextlib
        import io
        from unittest.mock import patch

        from tools import check_native as native

        for target, error in [
            ("tempfile.TemporaryDirectory", OSError("scratch full")),
            ("launch", OSError("launch failed")),
            ("ordinary", PermissionError("locked output")),
            ("Path.write_text", OSError("disk full")),
            ("Path.read_text", OSError("reference locked")),
            ("Image.Image.save", OSError("difference write failed")),
        ]:
            stream = io.StringIO()
            with (
                self.subTest(target=target),
                patch("tools.check_native." + target, side_effect=error),
                patch.object(
                    sys, "argv", ["checker", "--program", str(self.app), "Playing"]
                ),
                patch.dict(os.environ, FAULT="colour"),
                contextlib.redirect_stderr(stream),
            ):
                self.assertEqual(native.main(), 1)
                self.assertIn("playing", stream.getvalue())
                self.assertIn(str(error), stream.getvalue())

    def test_scratch(self):
        from unittest.mock import patch

        from tools import check_native as native

        with (
            patch.object(
                native,
                "load_local_settings",
                return_value=({"paths": {"scratch": ""}}, ()),
            ),
            patch.object(sys, "argv", ["checker", "Playing"]),
            patch.object(
                native.tempfile, "TemporaryDirectory", side_effect=OSError("allocation")
            ) as make,
        ):
            self.assertEqual(native.main(), 1)
            make.assert_called_once_with(dir=None)

    def test_hang(self):
        from unittest.mock import patch

        from tools import check_native as native

        with (
            patch.dict(os.environ, FAULT="hang"),
            self.assertRaises(subprocess.TimeoutExpired),
        ):
            native.launch(self.app, "playing", "dark", self.base / "output", 1)
        for pid in (self.base / "pids").read_text().split():
            status = Path("/proc") / pid / "stat"
            try:
                state = status.read_bytes().rsplit(b") ", 1)[1].split()[0]
            except (FileNotFoundError, ProcessLookupError):
                continue
            self.assertEqual(state, b"Z")

    @unittest.skipUnless(
        "microsoft" in os.uname().release.lower() if hasattr(os, "uname") else False,
        "requires WSL",
    )
    def test_windows_job(self):
        import time

        from tools import check_native as native

        compiler = Path(
            subprocess.check_output(
                [
                    "wslpath",
                    "-u",
                    r"C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe",
                ],
                text=True,
            ).strip()
        )
        source = self.base / "fixture.cs"
        program = self.base / "fixture.exe"
        source.write_text("""
using System;
using System.IO;
using System.Diagnostics;
using System.Threading;
class Fixture {
    static int Main(string[] args) {
        if (args.Length == 0) { Thread.Sleep(40000); return 0; }
        var self = Process.GetCurrentProcess();
        if (args[1]=="paused" && args.Length==7) {
            Directory.CreateDirectory(args[5]);
            using (File.Create(Path.Combine(args[5],"held"))) Thread.Sleep(40000);
            return 0;
        }
        var child = Process.Start(new ProcessStartInfo(self.MainModule.FileName) {
            UseShellExecute=false, CreateNoWindow=true,
            Arguments=args[1]=="paused" ? Environment.CommandLine.Substring(Environment.CommandLine.IndexOf("--design-state"))+" child" : ""
        });
        File.WriteAllText(self.MainModule.FileName+".ids", self.Id+" "+child.Id);
        if (args[1]=="paused") {
            for(int n=0;n<200 && !File.Exists(Path.Combine(args[5],"held"));n++) Thread.Sleep(10);
            if (!File.Exists(Path.Combine(args[5],"held"))) return 8;
            File.WriteAllText(self.MainModule.FileName+".crash",args[5]);
            self.Kill();
        }
        if (args[1]=="playing") Thread.Sleep(40000);
        return 256;
    }
}
""")
        native.run(
            [
                compiler,
                "/nologo",
                "/out:" + native.windows(program),
                native.windows(source),
            ],
            20,
        )
        for state, code in [("playing", 124), ("hint", 1), ("paused", 1)]:
            start = time.monotonic()
            if state == "paused":
                from unittest.mock import patch

                with patch.object(
                    sys, "argv", ["checker", "--program", str(program), state]
                ):
                    self.assertEqual(native.main(), 1)
                output = (self.base / "fixture.exe.crash").read_text()
                path = Path(
                    subprocess.check_output(
                        ["wslpath", "-u", output], text=True
                    ).strip()
                )
                self.assertFalse(path.parent.exists())
            else:
                with self.assertRaisesRegex(ValueError, "exited with " + str(code)):
                    native.launch(program, state, "dark", self.base, 2)
            ids = (self.base / "fixture.exe.ids").read_text()
            self.assertRegex(ids, r"^\d+ \d+$")
            shell = Path(
                subprocess.check_output(
                    [
                        "wslpath",
                        "-u",
                        r"C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe",
                    ],
                    text=True,
                ).strip()
            )
            native.run(
                [
                    shell,
                    "-NoProfile",
                    "-Command",
                    # Job teardown can still be completing when the host exits.
                    # Wait for these exact processes under the shared deadline.
                    (
                        f"$ids = {ids.replace(' ', ',')}; "
                        "foreach ($id in $ids) { "
                        "$p = Get-Process -Id $id -ErrorAction SilentlyContinue; "
                        "if ($p) { $p.WaitForExit() } }; exit 0"
                    ),
                ],
                max(0, start + 12 - time.monotonic()),
            )
            self.assertLess(time.monotonic() - start, 12)
