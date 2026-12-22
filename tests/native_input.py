"""Operate Sudoku's title bar with real mouse, touch, pen and keyboard input. Hosted GitHub Windows runners only.

A private desktop receives no real input, and injected input on a person's own desktop could land in their work. So this
runs where nobody works, and refuses everywhere else before it opens a window.
"""

import ctypes as ct
from ctypes import wintypes as w
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import traceback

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
        wait_for(
            lambda: user.GetForegroundWindow() == self.window.value,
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

    def back(self, place):
        """Return from the taskbar, as a click there does."""
        self.user.ShowWindow(self.window, 9)  # SW_RESTORE
        wait_for(
            lambda: not self.user.IsIconic(self.window) and self.place() == place,
            "it did not come back in place",
        )
        wait_for(
            lambda: self.user.GetForegroundWindow() == self.window.value,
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


def flyouts(desk):
    """The visible windows of the shell, by handle."""
    found = {}

    @ct.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
    def each(window, _):
        name, rect, cloaked = ct.create_unicode_buffer(200), w.RECT(), w.DWORD()
        desk.user.GetClassNameW(w.HWND(window), name, 200)
        desk.user.GetWindowRect(w.HWND(window), ct.byref(rect))
        ct.windll.dwmapi.DwmGetWindowAttribute(w.HWND(window), 14, ct.byref(cloaked), 4)
        if (
            desk.user.IsWindowVisible(w.HWND(window))
            and not cloaked.value
            and window != desk.window.value
        ):
            found[window] = (
                name.value,
                (rect.left, rect.top, rect.right, rect.bottom),
            )
        return True

    desk.user.EnumWindows(each, 0)
    return found


def look(name):
    """A picture of the screen for the run's artifact."""
    if folder := os.environ.get("NATIVE_INPUT_PICTURES"):
        from PIL import ImageGrab

        Path(folder).mkdir(parents=True, exist_ok=True)
        ImageGrab.grab(all_screens=True).save(Path(folder, name + ".png"))


def snap(desk):
    """Windows offers its snap choices to the mouse, a finger and the keyboard, and each takes one."""
    user, window = desk.user, desk.window
    before = desk.place()
    failures = []
    for name in ("mouse", "touch", "keyboard"):
        known = flyouts(desk)
        x, y = desk.screen(381, 16)
        if name == "mouse":
            desk.mouse(x, y)
            time.sleep(0.2)
            desk.mouse(x + 1, y)
        elif name == "touch":
            desk.contact(TOUCH, x, y, DOWN)
            for _ in range(40):
                desk.contact(TOUCH, x, y, MOVE)
        else:
            desk.key(0x5B, ord("Z"))
        time.sleep(2)
        look("snap-" + name)
        new = {k: v for k, v in flyouts(desk).items() if known.get(k) != v}
        print(name, "snap choices", list(new.values()), flush=True)
        if name == "touch":
            desk.contact(TOUCH, x, y, UP)
        if not new:
            failures.append(name)
        desk.key(27)
        desk.mouse(*desk.screen(200, 300))
        time.sleep(1)
    assert not failures, failures
    desk.key(0x5B, 0x25)  # Windows and Left
    wait_for(lambda: user.IsWindowArranged(window), "Windows and Left did not snap")
    desk.key(27)  # The offer to fill the other half.
    user.ShowWindow(window, 9)
    wait_for(
        lambda: not user.IsWindowArranged(window) and desk.place() == before,
        "the snap did not end",
    )
    user.SetForegroundWindow(window)
    wait_for(
        lambda: user.GetForegroundWindow() == window.value,
        "it did not come back to the front",
    )
    print("snap ok", flush=True)


def probe(desk):
    """What a tap on the icon and a long press on the bar open, here and in a plain window of Windows."""
    plain = subprocess.Popen(
        [
            sys.executable,
            "-c",
            "import tkinter as t; r=t.Tk(); r.title('Plain'); r.geometry('400x300+700+100'); r.mainloop()",
        ]
    )
    try:
        wait_for(lambda: desk.user.FindWindowW(None, "Plain"), "no plain window", 20)
        time.sleep(1)
        for title in ("Sudoku", "Plain"):
            window = w.HWND(desk.user.FindWindowW(None, title))
            thread = desk.user.GetWindowThreadProcessId(window, None)
            rect = w.RECT()
            desk.user.GetWindowRect(window, ct.byref(rect))
            for name, kind in (("touch", TOUCH), ("pen", PEN)):
                for way, dx, holds in (
                    ("tap on the icon", 18, 0),
                    ("slow tap on the icon", 18, 5),
                    ("long press on the icon", 18, 50),
                    ("long press on the bar", 200, 50),
                ):
                    x, y = rect.left + dx, rect.top + 16
                    desk.contact(kind, x, y, DOWN)
                    for _ in range(holds):
                        desk.contact(kind, x, y, MOVE)
                    desk.contact(kind, x, y, UP)
                    seen = []
                    for _ in range(20):
                        info = GuiThreadInfo(cbSize=ct.sizeof(GuiThreadInfo))
                        desk.user.GetGUIThreadInfo(thread, ct.byref(info))
                        seen.append(bool(info.flags & 4))
                        time.sleep(0.05)
                    print(title, name, way, "menu", any(seen), seen[-1], flush=True)
                    look(f"menu-{title}-{name}-{way.replace(' ', '-')}")
                    if seen[-1]:
                        desk.key(27)
                    time.sleep(0.7)
    finally:
        plain.kill()
        plain.wait(10)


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


def check(program, data):
    save = data / "Sudoku" / "puzzle.sdk"
    kept = None
    failures = []

    def session(walk):
        nonlocal kept
        desk = Desk(program, data)
        try:
            wait_for(save.exists, "the first puzzle was not kept")
            kept = kept or save.read_bytes()
            walk(desk)
        except (AssertionError, OSError, StopIteration, subprocess.TimeoutExpired):
            look(f"failure-{len(failures)}")
            failures.append(traceback.format_exc())
        finally:
            if desk.app.poll() is None:
                desk.app.kill()
                desk.app.wait(10)

    def device(name, kind):
        def walk(desk):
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
            assert save.read_bytes() == kept, "the title bar changed the game"

        session(walk)

    def keyboard(desk):
        menu(desk)
        print("keyboard menu ok", flush=True)
        assert save.read_bytes() == kept, "the title bar changed the game"
        desk.key(0x10, ord("1"))  # Shift locks the digit, and a click then places it.
        for column in range(9):  # A row always has an empty square.
            desk.click(*desk.screen(16 + 418 * (2 * column + 1) // 18, 76 + 23))
        wait_for(lambda: save.read_bytes() != kept, "playing did not go on")
        desk.key(0x12, 0x20)
        wait_for(lambda: desk.state(4), "Alt and Space opened no menu")
        desk.key(0x26)  # Up goes round to the last entry, Close.
        desk.key(13)
        assert desk.app.wait(10) == 0
        print("keyboard close ok", flush=True)

    device("mouse", None)
    device("touch", TOUCH)
    device("pen", PEN)
    session(probe)
    session(snap)
    session(keyboard)
    if failures:
        raise SystemExit("\n".join(failures))
    print("NATIVE INPUT OK", flush=True)


if __name__ == "__main__":
    if not hosted(os.environ, os.name):
        print("REFUSED: this needs a hosted GitHub Windows runner")
        raise SystemExit(REFUSED)
    with tempfile.TemporaryDirectory() as folder:
        check(sys.argv[1], Path(folder))
