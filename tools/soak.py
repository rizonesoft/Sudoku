#!/usr/bin/env python3
"""Use the released Sudoku.exe for a long time and see that it stays as it was.

    python3 tools/soak.py [--minutes 20] [--seed N] [--program build/linux/Sudoku.exe] [--json FILE]
                                           the archive of a release is a program too
    python3 tools/soak.py --control        three minutes each with the program and with three that have a fault

Two programs run beside each other with puzzles of their own. One is never closed and is measured each minute in the same
state. The other is closed and started again every two minutes, and has to find its puzzle. Each operation is seen to have
happened, or the run fails with its name. No window comes to the screen, and nobody's own puzzle is touched.

Exit code: 0 when it stayed as it was, 1 when it did not, and 2 when the computer was too busy to tell.
"""

import argparse
import hashlib
import json
import os
import random
import re
import shutil
import statistics
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

LEVELS = ("Easy", "Medium", "Hard", "Expert", "Master")
GROWTH = {
    "private bytes": 0.02,
    "kernel handles": 0.02,
    "GDI objects": 0.02,
    "USER objects": 0.02,
}
AT_LEAST = 2  # a few handles come and go with Windows' own parts
SLOWER = 0.10
LATE_MS = 50  # the 95th percentile of the repaints of one look
BUSY_MS = 10  # so long a ready thread waits on a computer that cannot time a program
FRAMES, SAVES = 1000, 100  # fewer would prove nothing of what each of them may lose
LEAST_EACH = 10
SQUARE = re.compile(r"Row (\d), column (\d), (.*)")
OWN = (
    "53..7....6..195....98....6.8...6...34..8.3..17...2...6.6....28....419..5....8..79"
)


class Player:
    """The operations, each with what shows that it happened."""

    def __init__(self, app, chance):
        self.app, self.chance, self.done = app, chance, {}
        self.saves, self.kept = 0, None
        self.last = []  # the latest operations, for whoever reads a failure

    def failed(self, what):
        from drive import Failed

        page = [name for name in self.app.names() if not SQUARE.fullmatch(name)]
        raise Failed(
            f"{what}, after {', '.join(self.last)}. The page has: {', '.join(page)}"
        )

    def until(self, what, otherwise, limit=60.0):
        """Wait for what the program does by itself, such as making a puzzle."""
        end = time.monotonic() + limit
        while not (got := what()):
            if time.monotonic() > end:
                self.failed(otherwise)
            time.sleep(0.03)
        return got

    def squares(self):
        found = {}
        for name in self.app.names():
            if at := SQUARE.fullmatch(name):
                found[int(at[1]), int(at[2])] = at[3]
        return found

    def whole(self):
        """Each square with what it holds, and how many are left, once all are there."""
        squares = self.squares()
        left = [n for n in self.app.names() if n.endswith(" to go")]
        return (squares, left) if len(squares) == 81 and left else None

    def square(self, at):
        got = self.app.ask(f"get Row {at[0]}, column {at[1]}*").split("|")
        return got[0].partition(f"column {at[1]}, ")[2], got[-1] == "1"

    def free(self):
        """An empty square, after a new puzzle when there is none left."""
        empty = [at for at, holds in self.squares().items() if holds == "empty"]
        if not empty:
            self.level()
            return self.free()
        return self.chance.choice(empty)

    def choose(self, at):
        self.app.click(f"Row {at[0]}, column {at[1]}*")
        self.until(
            lambda: self.square(at)[1], f"square {at} was not chosen by the mouse"
        )

    def ready(self):
        """Whatever a new puzzle asks first is answered with yes, and then the page is there."""

        def there():
            names = self.app.names()
            if names.get("Start"):
                self.app.do("invoke Start")
                return False
            return (
                names.get("Notes")
                and names.get("Check")
                and "Making a puzzle" not in names
            )

        self.until(there, "no puzzle came")

    # Each of these is one operation.
    def by_mouse(self):
        self.choose(self.free())

    def by_arrows(self):
        self.choose((5, 5))
        self.app.key(self.chance.choice(["left", "right", "up", "down"]))
        self.until(
            lambda: not self.square((5, 5))[1], "an arrow did not move the choice"
        )

    def digit(self, by_mouse=False):
        at, digit = self.free(), str(self.chance.randint(1, 9))
        self.notes(False)
        self.choose(at)
        if by_mouse:
            keys = [
                n
                for n, can in self.app.names().items()
                if can and re.fullmatch(r"\d, \d left", n)
            ]
            digit = self.chance.choice(keys)[0]
            self.app.click(digit + ", *")
        else:
            self.app.key(digit)
        self.until(
            lambda: self.square(at)[0].startswith(digit),
            f"{digit} was not entered at {at}",
        )
        return at

    def digit_by_mouse(self):
        self.digit(True)

    def notes(self, on):
        if (self.app.ask("get Notes").split("|")[3] == "1") != on:
            self.app.key("N")
            self.until(
                lambda: (self.app.ask("get Notes").split("|")[3] == "1") == on,
                "N did not turn the notes",
            )

    def note(self):
        at = self.free()
        self.notes(True)
        self.choose(at)
        self.app.key("7")
        self.until(lambda: self.square(at)[0].startswith("note"), "no note was written")
        self.notes(False)

    def erase(self):
        at = self.digit()
        self.app.click("Erase") if self.chance.random() < 0.5 else self.app.key(
            "delete"
        )
        self.until(lambda: self.square(at)[0] == "empty", "the digit was not erased")

    def undo(self):
        at = self.digit()
        self.app.do("invoke Undo")
        self.until(lambda: self.square(at)[0] == "empty", "Undo changed nothing")
        self.app.do("invoke Redo")
        self.until(lambda: self.square(at)[0] != "empty", "Redo changed nothing")

    def colour(self):
        at = self.free()
        self.choose(at)
        self.app.key("C")
        self.until(lambda: self.square(at)[0] != "empty", "C gave no colour")

    def lock(self):
        at = self.free()
        self.notes(False)
        keys = [
            n
            for n, can in self.app.names().items()
            if can and re.fullmatch(r"\d, \d left", n)
        ]
        digit = self.chance.choice(keys)[0]
        self.app.click(digit + ", *", twice=True)
        self.until(
            lambda: f"Tap squares to place {digit}" in self.app.names(),
            f"a double click on {digit} did not keep it chosen",
        )
        self.app.click(f"Row {at[0]}, column {at[1]}*")
        self.until(
            lambda: self.square(at)[0].startswith(digit),
            "the digit that stays chosen was not entered",
        )
        self.app.key("escape")

    def check(self):
        self.app.click("Check")
        self.until(lambda: "Close" in self.app.names(), "Check said nothing")
        self.app.do("invoke Close")

    def hint(self):
        self.app.key("H")
        self.until(lambda: "Close" in self.app.names(), "there was no hint")
        for names in (("Why?",), ("Show digit",), ("Place it", "Remove notes")):
            there = [n for n in names if self.app.names().get(n)]
            if not there and "Undo" in self.app.names():
                break  # it says that something is wrong first, and has no more to say
            self.app.do("invoke " + there[0])
        if "Close" in self.app.names():
            self.app.do("invoke Close")

    def level(self, name=None):
        name = name or self.chance.choice(LEVELS)
        self.app.do("expand Difficulty")
        self.app.do("invoke " + name)
        self.ready()
        self.until(
            lambda: self.app.ask("get Difficulty").split("|")[1] == name,
            f"{name} was not started",
            120,
        )

    def new(self):
        before = self.squares()
        self.app.click("New puzzle")
        self.ready()
        self.until(lambda: self.squares() != before, "New puzzle brought the same", 120)

    def day(self):
        self.app.do("expand Difficulty")
        self.app.do("expand Puzzle of the day")
        self.until(
            lambda: "Previous month" in self.app.names(), "the calendar did not open"
        )
        self.app.do("invoke Previous month")
        days = [
            n
            for n, can in self.app.names().items()
            if can and re.fullmatch(r"\w+day \d+ \w+ \d{4}", n)
        ]
        self.app.do("invoke " + self.chance.choice(days))
        self.ready()
        day = "Puzzle of the day"
        self.until(
            lambda: self.app.ask("get Difficulty").split("|")[1] == day,
            "the day was not started",
            120,
        )

    def own(self):
        self.app.do("expand Difficulty")
        self.app.do("invoke Enter your own…")

        def there():
            names = self.app.names()
            if "0 numbers" not in names and names.get(
                "Start"
            ):  # the puzzle that is played is asked about first
                self.app.do("invoke Start")
            return "0 numbers" in names

        self.until(there, "one's own puzzle could not be entered")
        for row in range(9):
            for column in range(9):
                if OWN[row * 9 + column] != ".":
                    self.app.do(
                        f"set {OWN[row * 9 + column]}|Row {row + 1}, column {column + 1}*"
                    )
        self.until(
            lambda: "30 numbers" in self.app.names(), "the numbers were not taken"
        )
        self.ready()
        self.until(
            lambda: self.square((1, 1))[0].startswith("5, fixed"),
            "one's own puzzle was not started",
        )

    def pause(self):
        self.app.key("P")
        self.until(lambda: self.app.names().get("Resume"), "P did not pause")
        self.app.do("invoke Resume")
        self.until(lambda: "Resume" not in self.app.names(), "the puzzle did not go on")

    def fill(self):
        at = self.free()
        self.app.do("expand More")
        self.app.do("invoke Fill in all notes")
        self.until(
            lambda: self.square(at)[0].startswith("note"),
            "the notes were not filled in",
        )

    def again(self):
        at = self.digit()
        self.app.do("expand More")
        self.app.do("invoke Start this puzzle again")
        self.ready()
        self.until(
            lambda: self.square(at)[0] == "empty", "the puzzle was not started again"
        )

    def dialog(self, entry):
        self.app.do("expand More")
        self.app.do("invoke " + entry)
        self.until(
            lambda: self.app.ask("get Close").startswith("Close"),
            f"{entry} did not open",
        )
        self.app.key("escape")
        self.until(lambda: self.app.names().get("More"), f"{entry} did not close")

    def statistics(self):
        self.dialog("Statistics")

    def help(self):
        self.dialog("How to play")

    def setting(self):
        name = self.chance.choice(
            [
                "Mark clashes",
                "Check as I go",
                "Highlight the same digit",
                "Count digits left",
            ]
        )
        self.app.do("expand More")
        self.app.do("invoke Settings")

        def state():
            return self.app.ask("get " + name).split("|")[3]

        before = state()
        for _ in range(
            2
        ):  # there and back, so that the other operations find what they know
            was = state()
            self.app.do("scroll " + name)
            self.app.do("toggle " + name)
            self.until(lambda was=was: state() != was, f"{name} did not change")
        if state() != before:
            self.failed(f"{name} is not as it was")
        self.app.do("close Settings")

    def resize(self):
        wide, high = self.chance.randint(320, 1000), self.chance.randint(320, 760)
        self.app.size(wide, high)
        self.until(
            lambda: (
                abs(self.app.page()[0] - wide) < 2
                and abs(self.app.page()[1] - high) < 2
            ),
            f"the page is not {wide} x {high}",
        )
        self.normal()

    def normal(self):
        self.app.size(450, 656)
        self.until(
            lambda: self.app.page() == (450, 656),
            "the page did not get its own size again",
        )

    def scroll(self):
        self.app.size(450, 340)
        first = self.app.ask("box Row 1, column 1*")
        self.app.wheel(-2)
        self.until(
            lambda: self.app.ask("box Row 1, column 1*") != first,
            "the wheel moved nothing",
        )
        self.normal()

    def minimise(self):
        from drive import user

        self.app.send(0x112, 0xF020)
        self.until(lambda: user.IsIconic(self.app.window), "it was not minimised")
        self.app.send(0x112, 0xF120)
        self.until(lambda: not user.IsIconic(self.app.window), "it did not come back")
        if self.app.names().get("Resume"):  # a puzzle that is under way waits
            self.app.do("invoke Resume")
        self.ready()

    def maximise(self):
        from drive import user

        self.app.send(0x112, 0xF030)
        self.until(lambda: user.IsZoomed(self.app.window), "it was not maximised")
        self.app.send(0x112, 0xF120)
        self.until(lambda: not user.IsZoomed(self.app.window), "it did not come back")

    OPERATIONS = (
        *(
            "by_mouse",
            "by_arrows",
            "digit",
            "digit_by_mouse",
            "note",
            "erase",
            "undo",
            "colour",
            "lock",
            "check",
        ),
        *(
            "hint",
            "level",
            "new",
            "day",
            "own",
            "pause",
            "fill",
            "again",
            "statistics",
            "help",
            "setting",
            "resize",
        ),
        *("scroll", "minimise", "maximise"),
    )

    def play(self, name):
        from drive import Failed

        self.last = [*self.last[-7:], name]
        try:
            getattr(self, name)()
        except Failed as error:
            raise Failed(f"{name}: {error}") from None
        self.done[name] = self.done.get(name, 0) + 1
        kept = (
            self.app.kept.stat().st_mtime_ns
        )  # the file is another one with each save
        self.saves += kept != self.kept
        self.kept = kept

    def rest(self):
        """The one state in which it is measured, seen to be there."""
        self.normal()
        self.level("Easy")
        names = self.app.names()
        if self.app.page() != (450, 656) or "Close" in names or not names.get("Hint"):
            self.failed("it did not come to rest")


def waits():
    """The milliseconds that this thread waits for the processor once it could go on."""
    begun = time.perf_counter()
    time.sleep(0.001)
    return (time.perf_counter() - begun) * 1000 - 1


def repaints(app):
    """The seconds of 200 repaints, of up to three rounds the one with the fewest late ones."""
    from drive import NotMeasured
    from latency import best, percentile

    late = []

    def one():
        times = []
        for _ in range(200):
            times.append(app.repaint() * 1000)
            late.append(waits())
        return times

    times = best(one, LATE_MS)
    if percentile(times) > LATE_MS and statistics.median(late) > BUSY_MS:
        raise NotMeasured(
            f"a thread that is ready waits {statistics.median(late):.0f} ms for the processor"
        )
    return sorted(times), len(late)


def measure(app):
    """What it takes now, and how many frames were painted to see it."""
    from latency import percentile

    looks = []
    for _ in range(5):
        looks.append(app.counts())
        time.sleep(0.05)
    found = {k: statistics.median(look[k] for look in looks) for k in looks[0]}
    paints, frames = repaints(app)
    found["frame time"] = statistics.mean(paints[:20])
    found["late frames"] = percentile(paints)
    return found, frames


def grown(first, last):
    """What is more than it may be, with both values."""
    wrong = []
    for name, part in GROWTH.items():
        if last[name] > first[name] + max(first[name] * part, AT_LEAST):
            wrong.append(f"{name} grew from {first[name]:.0f} to {last[name]:.0f}")
    if last["frame time"] > first["frame time"] * (1 + SLOWER):
        wrong.append(
            f"frame time grew from {first['frame time']:.1f} to {last['frame time']:.1f} ms"
        )
    return wrong


def too_late(looks):
    """The look with the latest frames, when one of twenty in it is over the limit."""
    worst = max(look["late frames"] for look in looks)
    if worst <= LATE_MS:
        return []
    return [
        f"frame time: one frame of twenty takes {worst:.0f} ms or longer, and {LATE_MS} are allowed"
    ]


def steady(program, client, home, seed, seconds):
    """The run that is never closed: play, come to rest, measure, and compare the end with a quarter of the way."""
    import drive

    app = drive.Sudoku(program, client, home)
    looks, frames = [], 0
    try:
        player = Player(app, random.Random(seed))
        for name in Player.OPERATIONS:
            player.play(name)
        begun = time.monotonic()
        between = min(60.0, seconds / 8)
        while time.monotonic() - begun < seconds:
            end = time.monotonic() + between
            while time.monotonic() < end:
                least = min(player.done.values())
                late = [n for n, times in player.done.items() if times == least]
                player.play(
                    player.chance.choice(
                        late if player.chance.random() < 0.3 else Player.OPERATIONS
                    )
                )
            player.rest()
            look, painted = measure(app)
            looks.append((time.monotonic() - begun, look))
            frames += painted
        first = next(look for at, look in looks if at >= seconds / 4)
        wrong = grown(first, looks[-1][1]) + too_late([look for _, look in looks])
        few = {
            n: t for n, t in player.done.items() if t < LEAST_EACH and seconds >= 600
        }
        if few:
            wrong.append(f"seen too seldom: {few}")
        if frames < FRAMES or player.saves < SAVES:
            wrong.append(f"too little: {frames} frames and {player.saves} saves")
        app.close()
        return {
            "wrong": wrong,
            "first": first,
            "last": looks[-1][1],
            "frames": frames,
            "saves": player.saves,
            "looks": [
                [round(at)] + [round(n, 4) for n in look.values()] for at, look in looks
            ],
            "done": player.done,
            "machine": drive.machine(),
        }
    finally:
        app.stop()


def returning(program, client, home, seed, seconds, between=120.0):
    """The run that is closed and started again, and finds the square that was changed last."""
    import drive

    starts, begun, last = 0, time.monotonic(), None
    while time.monotonic() - begun < seconds:
        app = drive.Sudoku(program, client, home)
        try:
            player = Player(app, random.Random(seed + starts))
            stands = player.until(player.whole, "no puzzle stands on the page")
            if last and stands != last:
                raise drive.Failed("the puzzle that it had is not the one that it kept")
            end = time.monotonic() + min(between, seconds / 4)
            while time.monotonic() < end:
                player.play(player.chance.choice(Player.OPERATIONS))
            player.digit()
            last = player.whole()
            starts += 1
            app.close()
        finally:
            app.stop()
    return {
        "wrong": [] if starts > 1 else ["it was started only once"],
        "starts": starts,
    }


def inside(options):
    """What runs under Windows on the private desktop. One line of JSON tells the end."""
    import drive

    drive.own_pixels()
    drive.exact_clock()
    mine = drive.persons_file()
    what = {"steady": steady, "returning": returning}[options.run]
    with tempfile.TemporaryDirectory(
        prefix="sudoku-soak-", ignore_cleanup_errors=True
    ) as folder:
        print(json.dumps({"seed": options.seed, "folder": folder}), flush=True)
        try:
            seconds = options.minutes * 60
            found = what(options.program, options.client, folder, options.seed, seconds)
        except drive.NotMeasured as why:
            found = {"wrong": [], "not measured": str(why)}
        except Exception as error:  # noqa: BLE001 - every end is told
            found = {"wrong": [f"{type(error).__name__}: {error}"]}
    if drive.persons_file() != mine:
        found["wrong"].append("the kept puzzle of whoever runs this has changed")
    print(json.dumps(found), flush=True)
    return 1 if found["wrong"] else 0


def start(program, client, minutes, seed, run="steady"):
    """Do one run on a desktop of its own, where no other window takes the focus, and give back what it found."""
    from windows_test import native, run_windows, windows_python

    command = [
        windows_python(),
        "-B",
        native(Path(__file__)),
        "--inside",
        "--program",
        native(program),
    ]
    command += [
        "--client",
        native(client),
        "--minutes",
        str(minutes),
        "--seed",
        str(seed),
        "--run",
        run,
    ]
    done = run_windows(
        command,
        capture_output=True,
        text=True,
        timeout=int(minutes * 60) + 600,
    )
    lines = [line for line in done.stdout.splitlines() if line.startswith("{")]
    if len(lines) < 2:
        raise SystemExit(
            f"error: the run ended early: {done.stdout[-500:]} {done.stderr[-1500:]}"
        )
    return json.loads(lines[-1])


def rows(found, minutes, seed):
    """What the record of a release says of a run."""
    steady, first, last = (
        found["steady"],
        found["steady"]["first"],
        found["steady"]["last"],
    )

    def said(name, value):
        if "bytes" in name:
            return f"{value / 1e6:.2f} MB"
        return f"{value:.1f} ms" if "frame" in name else f"{value:.0f}"

    names = [n for n in first if n != "private working set"]
    return [
        ["Time", f"{minutes:g} minutes twice, side by side, with seed {seed}"],
        [
            "Done",
            f"{sum(steady['done'].values())} operations of {len(steady['done'])} kinds",
        ],
        ["Seen", f"{steady['frames']} frames and {steady['saves']} saves"],
        *(
            [
                n[0].upper() + n[1:],
                f"{said(n, first[n])}, at the end {said(n, last[n])}",
            ]
            for n in names
        ),
        [
            "Closed and started again",
            f"{found['returning']['starts']} times, each with its puzzle",
        ],
    ]


CONTROLS = (
    ("Sudoku", None),
    ("planted-memory", "private bytes"),
    ("planted-handle", "kernel handles"),
    ("planted-seldom", "frame time"),
)


def verdict(expected, wrong):
    """The program itself has no fault, and a planted one is told by its name and nothing beside it."""
    if expected is None:
        return not wrong
    return len(wrong) == 1 and wrong[0].startswith(expected)


def control(build, folder, client, seed):
    """One after the other: beside each other they would take each other's time."""
    code = 0
    for name, expected in CONTROLS:
        program = build / "Sudoku.exe"
        if expected:  # the name of the file says which fault it has
            program = shutil.copyfile(build / "planted.exe", folder / f"{name}.exe")
        found = start(program, client, 3, seed)
        if why := found.get("not measured"):
            print(f"not measured: {name}: {why}", flush=True)
            code = code or 2
            continue
        right = verdict(expected, found["wrong"])
        said = "; ".join(found["wrong"]) or "nothing grew"
        print(f"{'ok ' if right else 'BAD'} {name}: {said}", flush=True)
        code = code if right else 1
    return code


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    build = Path(
        os.environ.get(
            "IMPOSSIBLE_BUILD",
            ROOT / "build" / ("windows" if os.name == "nt" else "linux"),
        )
    )
    parser.add_argument("--minutes", type=float, default=20)
    parser.add_argument("--seed", type=int, default=None)
    parser.add_argument("--program", type=Path, default=build / "Sudoku.exe")
    parser.add_argument(
        "--json", type=Path, help="write the numbers for tools/package.py --record"
    )
    parser.add_argument("--control", action="store_true")
    parser.add_argument("--inside", action="store_true", help=argparse.SUPPRESS)
    parser.add_argument(
        "--run", choices=("steady", "returning"), help=argparse.SUPPRESS
    )
    parser.add_argument("--client", help=argparse.SUPPRESS)
    options = parser.parse_args()
    options.seed = random.randrange(1 << 30) if options.seed is None else options.seed
    if options.inside:
        return inside(options)
    sys.path.insert(0, str(ROOT))
    from tools.windows_test import build_client

    with tempfile.TemporaryDirectory() as folder:
        client = build_client(Path(folder))
        if options.control:
            return control(build, Path(folder), client, options.seed)
        print(f"seed {options.seed}, {options.minutes:g} minutes", flush=True)
        if options.program.suffix == ".zip":
            from tools.package import taken_out

            options.program = taken_out(options.program, Path(folder))
        program = hashlib.sha256(options.program.read_bytes()).hexdigest()
        with ThreadPoolExecutor() as both:
            runs = {
                run: both.submit(
                    start, options.program, client, options.minutes, options.seed, run
                )
                for run in ("steady", "returning")
            }
            found = {run: one.result() for run, one in runs.items()}
    print(json.dumps(found, indent=2))
    wrong = [fault for one in found.values() for fault in one["wrong"]]
    if wrong:
        return 1
    if why := next(
        (one["not measured"] for one in found.values() if "not measured" in one), None
    ):
        print(f"not measured: {why}", file=sys.stderr)
        return 2
    if options.json:
        said = {
            "tool": "soak",
            "program": program,
            "wrong": wrong,
            "machine": found["steady"]["machine"],
        }
        said["rows"] = rows(found, options.minutes, options.seed)
        options.json.write_text(json.dumps(said, indent=1) + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
