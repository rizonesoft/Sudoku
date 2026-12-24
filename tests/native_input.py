"""Operate Sudoku's title bar with real mouse, touch, pen and keyboard input. Hosted GitHub Windows runners only.

A private desktop receives no real input, and injected input on a person's own desktop could land in their work. So this
runs where nobody works, and refuses everywhere else before it opens a window.
"""

import ctypes as ct
import os
import subprocess
import sys
import tempfile
import time
import traceback
import zlib
from ctypes import wintypes as w
from pathlib import Path

REFUSED = 77
HOSTED = {"CI": "true", "GITHUB_ACTIONS": "true", "RUNNER_ENVIRONMENT": "github-hosted"}
TOUCH, PEN = 2, 3
DOWN, MOVE, UP, CANCEL = (
    0x10006,
    0x20006,
    0x40000,
    0x48000,
)  # Contact flags of POINTER_INFO.


def hosted(env, name):
    return name == "nt" and all(env.get(key) == value for key, value in HOSTED.items())


class Mouse(ct.Structure):
    _fields_ = [
        ("dx", w.LONG),
        ("dy", w.LONG),
        ("data", w.DWORD),
        ("flags", w.DWORD),
        ("time", w.DWORD),
        ("extra", ct.c_size_t),
    ]


class Key(ct.Structure):
    _fields_ = [
        ("key", w.WORD),
        ("scan", w.WORD),
        ("flags", w.DWORD),
        ("time", w.DWORD),
        ("extra", ct.c_size_t),
    ]


class Either(ct.Union):
    _fields_ = [("mouse", Mouse), ("key", Key)]


class Input(ct.Structure):
    _fields_ = [("type", w.DWORD), ("u", Either)]


class PointerInfo(ct.Structure):
    _fields_ = [
        ("type", w.DWORD),
        ("id", w.UINT),
        ("frame", w.UINT),
        ("flags", w.DWORD),
        ("device", w.HANDLE),
        ("window", w.HWND),
        ("pixel", w.POINT),
        ("himetric", w.POINT),
        ("raw_pixel", w.POINT),
        ("raw_himetric", w.POINT),
        ("time", w.DWORD),
        ("history", w.UINT),
        ("data", w.INT),
        ("keys", w.DWORD),
        ("counter", ct.c_uint64),
        ("change", w.INT),
    ]


class TouchInfo(ct.Structure):
    _fields_ = [
        ("pointer", PointerInfo),
        ("flags", w.DWORD),
        ("mask", w.DWORD),
        ("contact", w.RECT),
        ("raw_contact", w.RECT),
        ("orientation", w.UINT),
        ("pressure", w.UINT),
    ]


class PenInfo(ct.Structure):
    _fields_ = [
        ("pointer", PointerInfo),
        ("flags", w.DWORD),
        ("mask", w.DWORD),
        ("pressure", w.UINT),
        ("rotation", w.UINT),
        ("tilt_x", w.INT),
        ("tilt_y", w.INT),
    ]


class Contact(ct.Union):
    _fields_ = [("touch", TouchInfo), ("pen", PenInfo)]


class TypeInfo(ct.Structure):
    _fields_ = [("type", w.DWORD), ("u", Contact)]


class GuiThreadInfo(ct.Structure):
    _fields_ = [
        ("cbSize", w.DWORD),
        ("flags", w.DWORD),
        ("active", w.HWND),
        ("focus", w.HWND),
        ("capture", w.HWND),
        ("menu", w.HWND),
        ("move", w.HWND),
        ("caret", w.HWND),
        ("rect", w.RECT),
    ]


LEVELS = 5


PLACE = slice(45, 61)  # x, y, width and height of the window


def sealed(data):
    """The same bytes with the length and the checksum they need."""
    data = bytearray(data)
    data[8:12] = len(data).to_bytes(4, "little")
    data[12:16] = zlib.crc32(data[:12] + data[16:]).to_bytes(4, "little")
    return bytes(data)


def without_place(data):
    data = bytearray(data)
    data[PLACE] = bytes(16)
    return sealed(data)


def reading(save, seconds=5):
    """The bytes of the kept puzzle. Windows refuses the file for the moment in which a save puts a new one in its place."""
    end = time.monotonic() + seconds
    while True:
        try:
            return save.read_bytes()
        except PermissionError:
            if time.monotonic() > end:
                raise
        time.sleep(0.02)


def position(save):
    """The number of steps and the 81 digits of a kept puzzle, as `payload` in engine/store.c writes them."""
    data = reading(save)
    at = (
        16 + 45 + LEVELS * 32 + 10 + 81
    )  # header, puzzle and settings, statistics, time, clues
    board = at + 4 + 2
    return int.from_bytes(data[at : at + 2], "little"), [
        data[board + 6 * i] for i in range(81)
    ]


def wait_for(condition, label, seconds=5):
    end = time.monotonic() + seconds
    while not condition():
        if time.monotonic() > end:
            raise AssertionError(label)
        time.sleep(0.02)


class Desk:
    """The real input of this desktop and the one window that receives it."""

    def __init__(self, program, data):
        self.user = user = ct.WinDLL("user32", use_last_error=True)
        for name in (
            "FindWindowW",
            "WindowFromPoint",
            "GetAncestor",
            "GetForegroundWindow",
            "CreateSyntheticPointerDevice",
            "SendMessageW",
        ):
            getattr(user, name).restype = w.HANDLE
        user.WindowFromPoint.argtypes = [w.POINT]
        user.InjectSyntheticPointerInput.argtypes = [
            w.HANDLE,
            ct.POINTER(TypeInfo),
            w.UINT,
        ]
        user.SetProcessDpiAwarenessContext(ct.c_void_p(-4))
        # Windows gives the front on when the Sudoku before this one ends, and can do that late. When it came after
        # this one was up, another window lay over it and got the drag.
        self.front(lambda _: True, "the front went from window to window")
        self.app = subprocess.Popen(
            [program], env=dict(os.environ, LOCALAPPDATA=str(data))
        )
        self.pens = {}
        self.window = None

        def opened():
            window = user.FindWindowW(None, "Sudoku")
            pid = w.DWORD()
            self.thread = user.GetWindowThreadProcessId(w.HWND(window), ct.byref(pid))
            self.window = w.HWND(window)
            return pid.value == self.app.pid and user.IsWindowVisible(self.window)

        wait_for(opened, "Sudoku did not open", 20)

        def sized():
            # The client has the design's size with the title bar of Windows above it, then takes that
            # over and is given its size again.
            dpi, client = user.GetDpiForWindow(self.window), w.RECT()
            self.sure(user.GetClientRect(self.window, ct.byref(client)))
            origin = w.POINT()
            self.sure(user.ClientToScreen(self.window, ct.byref(origin)))
            size = (450 * dpi // 96, 656 * dpi // 96)
            return origin.y == self.place()[1] and (client.right, client.bottom) == size

        wait_for(sized, "Sudoku did not take the design's size")
        self.front(
            lambda window: window == self.window.value,
            "Sudoku did not come to the front",
        )

    def sure(self, result):
        if not result:
            raise ct.WinError(ct.get_last_error())
        return result

    def place(self):
        rect = w.RECT()
        self.sure(self.user.GetWindowRect(self.window, ct.byref(rect)))
        return rect.left, rect.top, rect.right, rect.bottom

    def screen(self, x, y):
        """A client point in design pixels as a screen point, which must belong to Sudoku."""
        dpi = self.user.GetDpiForWindow(self.window)
        point = w.POINT((x * dpi + 48) // 96, (y * dpi + 48) // 96)
        self.sure(self.user.ClientToScreen(self.window, ct.byref(point)))
        assert (
            self.user.GetAncestor(w.HWND(self.user.WindowFromPoint(point)), 2)
            == self.window.value
        ), (x, y)
        return point.x, point.y

    def state(self, bit):
        info = GuiThreadInfo(cbSize=ct.sizeof(GuiThreadInfo))
        self.sure(self.user.GetGUIThreadInfo(self.thread, ct.byref(info)))
        return bool(info.flags & bit)

    def moving(self):
        return self.state(2)

    def mouse(self, x, y, flags=0):
        left, top, width, height = (
            self.user.GetSystemMetrics(n) for n in (76, 77, 78, 79)
        )
        scaled = [
            ((v - low) * 65535 + (size - 1) // 2) // (size - 1)
            for v, low, size in ((x, left, width), (y, top, height))
        ]
        event = Input(
            0, Either(mouse=Mouse(*scaled, 0, 0xC001 | flags, 0, 0))
        )  # Move, absolute, whole desktop.
        assert self.user.SendInput(1, ct.byref(event), ct.sizeof(event)) == 1
        time.sleep(0.03)

    def click(self, x, y):
        self.mouse(x, y)
        self.mouse(x, y, 2)
        self.mouse(x, y, 4)

    def key(self, *keys):
        for up, order in ((0, keys), (2, keys[::-1])):
            for key in order:
                event = Input(1, Either(key=Key(key, 0, up, 0, 0)))
                assert self.user.SendInput(1, ct.byref(event), ct.sizeof(event)) == 1
                time.sleep(0.02)

    def contact(self, kind, x, y, flags):
        if kind not in self.pens:
            self.pens[kind] = w.HANDLE(
                self.sure(self.user.CreateSyntheticPointerDevice(kind, 1, 1))
            )
        info = TypeInfo(type=kind)
        pointer = info.u.touch.pointer if kind == TOUCH else info.u.pen.pointer
        pointer.type, pointer.id, pointer.flags = kind, 1, flags
        pointer.pixel = w.POINT(x, y)
        if kind == TOUCH:
            info.u.touch.mask, info.u.touch.pressure = (
                5,
                512,
            )  # Contact area and pressure.
            info.u.touch.contact = w.RECT(x - 2, y - 2, x + 2, y + 2)
        else:
            info.u.pen.mask, info.u.pen.pressure = 1, 512
        self.sure(
            self.user.InjectSyntheticPointerInput(self.pens[kind], ct.byref(info), 1)
        )
        time.sleep(0.03)

    def front(self, wanted, label):
        """Wait until one window that is wanted has been in front for half a second."""
        since, last = time.monotonic(), None

        def settled():
            nonlocal since, last
            now, window = time.monotonic(), self.user.GetForegroundWindow()
            if window != last or not wanted(window):
                since, last = now, window
            return now - since > 0.5

        wait_for(settled, label)

    def back(self, place):
        """Return from the taskbar, as a person does there once Windows has given the front to another.

        Windows can do that late. When it came after the return, it ended the press or the menu that was tested.
        """
        self.front(
            lambda window: window and window != self.window.value,
            "it kept the front while minimised",
        )
        self.user.ShowWindow(self.window, 9)  # SW_RESTORE
        wait_for(
            lambda: not self.user.IsIconic(self.window) and self.place() == place,
            "it did not come back in place",
        )
        self.front(
            lambda window: window == self.window.value,
            "it did not come back to the front",
        )


def drag(desk, kind):
    """Drag the title bar by the same distance with the mouse, a finger or a pen, then drag and cancel."""
    size = lambda box: (box[2] - box[0], box[3] - box[1])
    act = {
        None: lambda x, y, phase: desk.mouse(x, y, {DOWN: 2, UP: 4}.get(phase, 0)),
    }.get(kind, lambda x, y, phase: desk.contact(kind, x, y, phase))
    before = desk.place()
    x, y = desk.screen(200, 16)
    if kind is None:
        desk.mouse(x, y)
    act(x, y, DOWN)
    for step in range(1, 13):
        act(x + 5 * step, y + 4 * step, MOVE)
    act(x + 60, y + 48, UP)
    wait_for(lambda: not desk.moving(), "the drag did not end")
    wait_for(lambda: desk.place() != before, "the title bar did not drag")
    after = desk.place()
    # Windows starts a drag after a few pixels, for a finger and a pen after a few more.
    assert (
        size(after) == size(before)
        and 20 <= after[0] - before[0] <= 64
        and 16 <= after[1] - before[1] <= 52
    ), (before, after)

    x, y = desk.screen(200, 16)
    act(x, y, DOWN)
    for step in range(1, 9):
        act(x - 5 * step, y - 4 * step, MOVE)
    wait_for(desk.moving, "the second drag did not start")
    desk.key(27)
    wait_for(lambda: not desk.moving(), "Escape did not cancel the drag")
    act(x - 40, y - 32, UP if kind is None else CANCEL)
    assert desk.place() == after, (after, desk.place())


def buttons(desk, press):
    """Minimise, maximise and restore with the native buttons. The rectangle comes back exactly."""
    user, window = desk.user, desk.window
    before = desk.place()
    press(*desk.screen(381, 16))
    wait_for(lambda: user.IsZoomed(window), "the button did not maximise")
    dpi = user.GetDpiForWindow(window)
    client = w.RECT()
    desk.sure(user.GetClientRect(window, ct.byref(client)))
    press(*desk.screen(client.right * 96 // dpi - 69, 12))
    wait_for(lambda: not user.IsZoomed(window), "the button did not restore")
    wait_for(lambda: desk.place() == before, f"restored elsewhere: {before}")
    press(*desk.screen(335, 16))
    wait_for(lambda: user.IsIconic(window), "the button did not minimise")
    desk.back(before)


def system_menu(desk, press):
    """The icon opens the system menu, and its entries maximise and restore, all with one device."""
    user, window = desk.user, desk.window
    before = desk.place()

    def choose(command):
        press(*desk.screen(18, 16))
        wait_for(lambda: desk.state(4), "the icon opened no menu")
        popup = w.HWND(user.FindWindowW("#32768", None))
        menu = w.HMENU(user.SendMessageW(popup, 0x1E1, 0, 0))  # MN_GETHMENU
        entry = next(
            i
            for i in range(user.GetMenuItemCount(menu))
            if user.GetMenuItemID(menu, i) == command
        )
        rect = w.RECT()
        desk.sure(user.GetMenuItemRect(None, menu, entry, ct.byref(rect)))
        press((rect.left + rect.right) // 2, (rect.top + rect.bottom) // 2)
        wait_for(lambda: not desk.state(4), "the menu stayed open")

    choose(0xF030)
    wait_for(lambda: user.IsZoomed(window), "the menu entry did not maximise")
    choose(0xF120)
    wait_for(
        lambda: not user.IsZoomed(window) and desk.place() == before,
        "the menu entry did not restore",
    )


def close(desk, press):
    press(*desk.screen(427, 16))
    assert desk.app.wait(10) == 0


def look(name):
    """A picture of the screen for the run's artifact."""
    if folder := os.environ.get("NATIVE_INPUT_PICTURES"):
        from PIL import ImageGrab

        Path(folder).mkdir(parents=True, exist_ok=True)
        ImageGrab.grab(all_screens=True).save(Path(folder, name + ".png"))


def snap(desk):
    """Windows offers its snap choices, and each device takes the left half from them.

    The mouse rests on the maximise button and the keyboard has Windows and Z. A finger drags the title bar to
    the top edge: holding the button offers nothing by touch, in a plain window either.
    """
    user, window = desk.user, desk.window
    before = desk.place()

    def mouse():
        x, y = desk.screen(381, 16)
        desk.mouse(x, y)
        time.sleep(0.2)
        desk.mouse(x + 1, y)
        time.sleep(1.5)
        look("snap-mouse")
        for step in range(
            1, 9
        ):  # The first half of the first choice, under the button.
            desk.mouse(x - 10 * step, y + 8 * step)
        desk.click(x - 80, y + 64)

    def touch():
        def move(start, end, steps=20):
            for k in range(1, steps + 1):
                x, y = (a + (b - a) * k // steps for a, b in zip(start, end))
                desk.contact(TOUCH, x, y, MOVE)

        start, middle = desk.screen(200, 16), user.GetSystemMetrics(0) // 2
        desk.contact(TOUCH, *start, DOWN)
        move(start, (middle, 4))
        move((middle, 4), (middle, 4), 40)
        look("snap-touch")
        first = (middle - 331, 104)  # The first half in the bar that came down.
        move((middle, 4), (middle, 60))
        move((middle, 60), first)
        move(first, first, 10)
        desk.contact(TOUCH, *first, UP)

    def keyboard():
        desk.key(0x5B, ord("Z"))
        time.sleep(1.5)
        look("snap-keyboard")
        desk.key(ord("1"))  # The first choice, and then its first half.
        time.sleep(1)
        desk.key(ord("1"))

    width = user.GetSystemMetrics(0)
    for name, choose in (("mouse", mouse), ("touch", touch), ("keyboard", keyboard)):
        choose()
        wait_for(lambda: user.IsWindowArranged(window), f"{name} took no snap choice")
        place = desk.place()
        assert place[0] <= 0 and place[1] <= 0 and place[2] < width * 0.6, (name, place)
        desk.key(27)  # The offer to fill the other half.
        user.ShowWindow(window, 9)
        wait_for(
            lambda: not user.IsWindowArranged(window) and desk.place() == before,
            f"the snap by {name} did not end in place",
        )
        user.SetForegroundWindow(window)
        wait_for(
            lambda: user.GetForegroundWindow() == window.value,
            "it did not come back to the front",
        )
        time.sleep(0.5)
        print(name, "snap ok", flush=True)


def menu(desk):
    """The whole system menu by keyboard: move, maximise, restore and minimise."""
    user, window = desk.user, desk.window

    def choose(letter):
        desk.key(0x12, 0x20)  # Alt and Space
        wait_for(lambda: desk.state(4), "Alt and Space opened no menu")
        desk.key(ord(letter))
        wait_for(lambda: not desk.state(4), "the menu stayed open")

    start = desk.place()
    choose("M")
    wait_for(desk.moving, "Move did not start")
    for _ in range(4):
        desk.key(0x27)
    desk.key(13)
    wait_for(lambda: not desk.moving(), "Move did not end")
    before = desk.place()
    assert before[0] > start[0] and before[1] == start[1], (start, before)
    choose("X")
    wait_for(lambda: user.IsZoomed(window), "the menu did not maximise")
    choose("R")
    wait_for(
        lambda: not user.IsZoomed(window) and desk.place() == before,
        "the menu did not restore",
    )
    choose("N")
    wait_for(lambda: user.IsIconic(window), "the menu did not minimise")
    desk.back(before)


def put(user, format, data):
    """Give the clipboard `data` in one format, or nothing at all."""
    memory = ct.WinDLL("kernel32", use_last_error=True)
    memory.GlobalAlloc.restype = memory.GlobalLock.restype = ct.c_void_p
    memory.GlobalLock.argtypes = memory.GlobalUnlock.argtypes = [ct.c_void_p]
    memory.GlobalAlloc.argtypes = [w.UINT, ct.c_size_t]
    user.SetClipboardData.argtypes = [w.UINT, ct.c_void_p]
    user.SetClipboardData.restype = ct.c_void_p
    wait_for(
        lambda: user.OpenClipboard(None), "the clipboard stayed with another program"
    )
    try:
        assert user.EmptyClipboard()
        if data is not None:
            block = memory.GlobalAlloc(2, len(data))
            ct.memmove(memory.GlobalLock(block), data, len(data))
            memory.GlobalUnlock(block)
            assert user.SetClipboardData(format, block)
    finally:
        user.CloseClipboard()


OWN = (
    "000000010400000000020000000000050407008000300001090000300400200050100000000806000"
)


def clipboard(program):
    """The program's own reading, with what a clipboard can hold."""
    user = ct.WinDLL("user32", use_last_error=True)
    text = lambda s: (s + "\0").encode("utf-16-le", "surrogatepass")

    def read():
        return (
            subprocess.run(
                [program], capture_output=True, text=True, timeout=30, check=True
            )
            .stdout.strip()
            .split()
        )

    seen = {}
    for name, format, data in (
        ("a grid", 13, text(OWN)),
        ("empty text", 13, text("")),
        ("nothing", 13, None),
        (
            "a picture",
            8,
            bytes([40, *[0] * 3, 1, *[0] * 3, 1, *[0] * 3, 1, 0, 32]) + bytes(29),
        ),
        ("broken Unicode", 13, text("12\ud800" + OWN)),
        ("ten million letters", 13, text("1" * 10_000_000)),
    ):
        put(user, format, data)
        seen[name] = read()
    put(user, 13, text(OWN))
    wait_for(
        lambda: user.OpenClipboard(None), "the clipboard stayed with another program"
    )
    try:
        seen["held"] = read()
    finally:
        user.CloseClipboard()
    print("clipboard", seen, flush=True)
    # The SDK's own word for each, and what the program's reading of a text says: OWN_PARSED, OWN_SHORT, OWN_OVERSIZE.
    assert seen == {
        "a grid": ["ok", "81", "9"],
        "empty text": ["ok", "0", "10"],
        "nothing": ["no_data", "0", "0"],
        "a picture": ["no_data", "0", "0"],
        "broken Unicode": ["malformed", "0", "0"],
        "ten million letters": ["ok", "10000000", "13"],
        "held": ["busy", "0", "0"],
    }, seen


def check(program, data):
    save = data / "Sudoku" / "puzzle.sdk"
    failures = []

    def puzzle():
        """What is kept but for the place of the window, which the title bar is there to change."""
        return without_place(reading(save))

    def session(walk):
        if save.exists():  # each begins where Windows puts a window, and not where the last one left it
            save.write_bytes(puzzle())
        desk = Desk(program, data)
        try:
            wait_for(save.exists, "the first puzzle was not kept")
            # Its own start: the digits that choose a snap layout play once Windows has closed the choice.
            walk(desk, puzzle())
        except (AssertionError, OSError, StopIteration, subprocess.TimeoutExpired):
            look(f"failure-{len(failures)}")
            failures.append(traceback.format_exc())
        finally:
            if desk.app.poll() is None:
                desk.app.kill()
                desk.app.wait(10)

    def device(name, kind):
        def walk(desk, kept):
            def press(x, y):
                if kind is None:
                    desk.click(x, y)
                else:
                    desk.contact(kind, x, y, DOWN)
                    desk.contact(kind, x, y, UP)

            for part, act in (
                ("drag and cancel", lambda: drag(desk, kind)),
                ("buttons", lambda: buttons(desk, press)),
                ("system menu", lambda: system_menu(desk, press)),
                ("close", lambda: close(desk, press)),
            ):
                act()
                print(name, part, "ok", flush=True)
            assert puzzle() == kept, "the title bar changed the game"

        session(walk)

    def keyboard(desk, kept):
        menu(desk)
        print("keyboard menu ok", flush=True)
        assert puzzle() == kept, "the title bar changed the game"
        desk.key(0x10, ord("1"))  # Shift locks the digit, and a click then places it.
        for column in range(9):  # A row always has an empty square.
            desk.click(*desk.screen(16 + 418 * (2 * column + 1) // 18, 76 + 23))
        wait_for(lambda: puzzle() != kept, "playing did not go on")
        # The lock ends, and one step puts a typed digit into the square that is chosen.
        desk.key(27)
        steps, digits = position(save)
        square = 9 + digits[9:18].index(0)
        desk.click(*desk.screen(16 + 418 * (2 * (square - 9) + 1) // 18, 76 + 46 + 23))
        desk.key(ord("2"))
        typed = digits[:square] + [2] + digits[square + 1 :]
        wait_for(
            lambda: position(save) == (steps + 1, typed), "a typed digit was not kept"
        )
        print("keyboard digit ok", flush=True)
        desk.key(0x12, 0x20)
        wait_for(lambda: desk.state(4), "Alt and Space opened no menu")
        desk.key(0x26)  # Up goes round to the last entry, Close.
        desk.key(13)
        assert desk.app.wait(10) == 0
        print("keyboard close ok", flush=True)

    def own(desk, kept):
        put(desk.user, 13, (OWN + "\0").encode("utf-16-le"))
        # To the top of the screen: that of the runner is so low that the task bar would lie over Start.
        desk.sure(
            desk.user.SetWindowPos(desk.window, None, desk.place()[0], 0, 0, 0, 5)
        )
        desk.click(*desk.screen(30, 52))  # The level menu, whose last entry it is.
        desk.key(0x26)
        desk.key(13)
        time.sleep(0.5)
        # The puzzle that was played before asks first: Start is the button that Tab comes to.
        look("own-puzzle-asks")
        assert puzzle() == kept, "the old puzzle went before the answer"
        desk.key(9)
        desk.key(13)
        time.sleep(0.5)
        desk.key(0x11, ord("V"))
        time.sleep(0.5)
        look("own-puzzle")
        desk.click(*desk.screen(393, 682))
        clues = bytes(map(int, OWN))
        wait_for(lambda: clues in reading(save), "the pasted puzzle did not start")
        look("own-puzzle-started")
        close(desk, desk.click)
        print("a puzzle of one's own ok", flush=True)

    try:
        clipboard(Path(program).with_name("clipboard-read.exe"))
    except (AssertionError, OSError, subprocess.SubprocessError):
        failures.append(traceback.format_exc())
    device("mouse", None)
    device("touch", TOUCH)
    device("pen", PEN)
    session(lambda desk, kept: snap(desk))
    session(keyboard)
    session(own)
    if failures:
        raise SystemExit("\n".join(failures))
    print("NATIVE INPUT OK", flush=True)


if __name__ == "__main__":
    if not hosted(os.environ, os.name):
        print("REFUSED: this needs a hosted GitHub Windows runner")
        raise SystemExit(REFUSED)
    with tempfile.TemporaryDirectory() as folder:
        check(sys.argv[1], Path(folder))
