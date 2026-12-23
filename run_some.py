import os, subprocess, sys
from pathlib import Path
sys.path[:0] = [".", "tests"]
F = Path(os.environ["LOCALAPPDATA"]) / "ImpossibleSDK"
os.environ["IMPOSSIBLE_SDK_DIR"] = str(next(F.glob("sdk-*")))
from test_store_file import HERE, build
from tools.windows_test import launcher, run_windows
here = Path(os.environ["TEMP"]) / "fx"
here.mkdir()
exe = build(here)
bad = 0
for i in range(3):
    r = run_windows([sys.executable, "-B", str(HERE / "transactions.py"), str(exe), str(Path("build/windows/Sudoku.exe").resolve()), launcher()["__file__"], *sys.argv[1:]], capture_output=True, text=True, timeout=600)
    print(r.stdout[-6000:], r.stderr[-6000:], "exit", r.returncode, flush=True)
    bad |= r.returncode
sys.exit(bad)
