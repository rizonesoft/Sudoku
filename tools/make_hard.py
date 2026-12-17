"""Emit 10,000 reproducible, distinct search fixtures and solutions, one pair per line."""

import ctypes
import random
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def library(folder, name, *sources):
    path = Path(folder) / (name + ".so")
    subprocess.run(
        ["cc", "-std=c11", "-O3", "-fPIC", "-shared", "-Iengine", *sources, "-o", path],
        cwd=ROOT,
        check=True,
    )
    return ctypes.CDLL(str(path))


def puzzles(plain, count=10000):
    rng = random.Random(1701)
    seen = set()
    branches = ctypes.c_uint()
    order = list(range(81))

    def axes():
        return [
            3 * b + i for b in rng.sample(range(3), 3) for i in rng.sample(range(3), 3)
        ]

    for _ in range(count * 10):
        digits = rng.sample(range(1, 10), 9)
        rows, cols = axes(), axes()
        answer = bytes(digits[(3 * r + r // 3 + c) % 9] for r in rows for c in cols)
        grid = bytearray(answer)
        view = (ctypes.c_uint8 * 81).from_buffer(grid)
        rng.shuffle(order)
        for i in order:
            grid[i] = 0
            if plain(view, ctypes.byref(branches)) != 1:
                grid[i] = answer[i]
        key = bytes(grid)
        if (
            key in seen
            or plain(view, ctypes.byref(branches)) != 1
            or branches.value < 5
        ):
            continue
        seen.add(key)
        yield key, answer
        if len(seen) == count:
            return
    raise RuntimeError("insufficient hard puzzles")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder:
        for grid, answer in puzzles(library(folder, "plain", "tests/plain.c").plain):
            print("".join(map(str, grid)), "".join(map(str, answer)))
