"""Drive the released Sudoku.exe as a person does, with messages of mouse and keyboard, and read what came of it.

This runs under Windows' own Python on the SDK's private desktop: tools/soak.py and tools/measure.py start it there. Each
program has a folder of its own for the kept puzzle, and nothing is sent to it before its file is there.
"""

import ctypes
import os
import re
import subprocess
import time
from ctypes import wintypes as w
from pathlib import Path

user = ctypes.WinDLL("user32", use_last_error=True)
kernel = ctypes.WinDLL("kernel32", use_last_error=True)
ntdll = ctypes.WinDLL("ntdll", use_last_error=True)
kernel.CreateFileW.argtypes = [
    w.LPCWSTR,
    w.DWORD,
    w.DWORD,
    ctypes.c_void_p,
    w.DWORD,
    w.DWORD,
    w.HANDLE,
]
kernel.CreateFileW.restype = w.HANDLE
kernel.CloseHandle.argtypes = [w.HANDLE]
kernel.ReadProcessMemory.argtypes = [
    w.HANDLE,
    ctypes.c_void_p,
    ctypes.c_void_p,
    ctypes.c_size_t,
    ctypes.POINTER(ctypes.c_size_t),
]
kernel.ReadProcessMemory.restype = w.BOOL
ntdll.NtQueryInformationProcess.argtypes = [
    w.HANDLE,
    w.DWORD,
    ctypes.c_void_p,
    w.DWORD,
    ctypes.POINTER(w.DWORD),
]
ntdll.NtQueryInformationProcess.restype = w.LONG
kernel.GetProcessHandleCount.argtypes = [w.HANDLE, ctypes.POINTER(w.DWORD)]
kernel.GetProcessTimes.argtypes = [w.HANDLE] + [ctypes.POINTER(w.FILETIME)] * 4
kernel.QueryPerformanceFrequency.argtypes = [ctypes.POINTER(ctypes.c_int64)]
kernel.QueryPerformanceCounter.argtypes = [ctypes.POINTER(ctypes.c_int64)]
user.GetGuiResources.argtypes = [w.HANDLE, w.DWORD]
user.IsWindowVisible.argtypes = user.IsWindow.argtypes = [w.HWND]
user.GetWindowThreadProcessId.argtypes = [w.HWND, ctypes.POINTER(w.DWORD)]
user.GetClassNameW.argtypes = [w.HWND, w.LPWSTR, ctypes.c_int]
user.ScreenToClient.argtypes = [w.HWND, ctypes.POINTER(w.POINT)]
user.GetClientRect.argtypes = user.GetWindowRect.argtypes = [
    w.HWND,
    ctypes.POINTER(w.RECT),
]
user.PostMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]
user.RedrawWindow.argtypes = [w.HWND, ctypes.c_void_p, w.HRGN, w.UINT]
user.SetWindowPos.argtypes = [w.HWND, w.HWND] + [ctypes.c_int] * 4 + [w.UINT]
user.SendMessageTimeoutW.argtypes = [
    w.HWND,
    w.UINT,
    w.WPARAM,
    w.LPARAM,
    w.UINT,
    w.UINT,
    ctypes.c_void_p,
]
user.GetDpiForWindow.argtypes = user.UpdateWindow.argtypes = [w.HWND]

ANSWER_MS = 5000
ASK_FRAMES = 0x494D4601
ASK_FIRST_FRAME = 0x494D4603
KEYS = {
    "escape": 0x1B,
    "left": 0x25,
    "up": 0x26,
    "right": 0x27,
    "down": 0x28,
    "delete": 0x2E,
    "enter": 0x0D,
}


class Failed(Exception):
    """What a run found wrong, in words for the person who reads it."""


class Memory(ctypes.Structure):
    _fields_ = [("size", w.DWORD), ("faults", w.DWORD)] + [
        (name, ctypes.c_size_t)
        for name in (
            "peak",
            "working",
            "a",
            "b",
            "c",
            "d",
            "pagefile",
            "peak_pagefile",
            "private",
            "own_working",
        )
    ]
    _fields_.append(("shared", ctypes.c_uint64))


kernel.K32GetProcessMemoryInfo.argtypes = [w.HANDLE, ctypes.POINTER(Memory), w.DWORD]


def own_pixels():
    """Places and sizes are in the pixels of the screen, whatever its scale is."""
    if not user.SetProcessDpiAwarenessContext(w.HANDLE(-4)):
        raise Failed("this Python cannot see the pixels of the screen")


def persons_file():
    """The kept puzzle of the person who runs this, by content and time, which must be the same after it."""
    kept = Path(os.environ["LOCALAPPDATA"]) / "Sudoku" / "puzzle.sdk"
    return (kept.read_bytes(), kept.stat().st_mtime_ns) if kept.exists() else None


def lock_state(path):
    """Return 'missing', 'free', or 'held' by attempting an exclusive open of the lock file."""
    path = Path(path)
    handle = kernel.CreateFileW(
        str(path), 0xC0000000, 0, None, 3, 0x80, None
    )
    invalid = ctypes.c_void_p(-1).value
    if handle is not None and handle != invalid:
        kernel.CloseHandle(handle)
        return "free"
    err = ctypes.get_last_error()
    if err in (2, 3):
        return "missing"
    if err == 32:
        return "held"
    raise Failed(f"cannot inspect lock file {path}: Windows error {err}")


def read_process_env(handle):
    """Read environment variables from a live 64-bit Windows child process via its PEB."""
    import struct

    def read_bytes(addr, size):
        buf = ctypes.create_string_buffer(size)
        got = ctypes.c_size_t()
        if not kernel.ReadProcessMemory(
            handle, ctypes.c_void_p(addr), buf, size, ctypes.byref(got)
        ):
            raise Failed(f"ReadProcessMemory failed at {addr:#x} (error {ctypes.get_last_error()})")
        return buf.raw[: got.value]

    pbi = ctypes.create_string_buffer(48)
    ret_len = w.DWORD()
    status = ntdll.NtQueryInformationProcess(handle, 0, pbi, 48, ctypes.byref(ret_len))
    if status != 0:
        raise Failed(f"NtQueryInformationProcess failed (status {status:#x})")
    peb_addr = struct.unpack_from("<Q", pbi.raw, 8)[0]
    if not peb_addr:
        raise Failed("child process PEB address is null")
    params_ptr = struct.unpack_from("<Q", read_bytes(peb_addr + 0x20, 8), 0)[0]
    if not params_ptr:
        raise Failed("child process parameters pointer is null")
    env_ptr = struct.unpack_from("<Q", read_bytes(params_ptr + 0x80, 8), 0)[0]
    if not env_ptr:
        raise Failed("child process environment pointer is null")
    raw = bytearray()
    max_bytes = 256 * 1024
    for offset in range(0, max_bytes, 4096):
        chunk = read_bytes(env_ptr + offset, 4096)
        raw.extend(chunk)
        idx = raw.find(b"\x00\x00\x00\x00")
        if idx != -1:
            # Align terminator to an even UTF-16LE code unit boundary.
            if idx % 2:
                idx = raw.find(b"\x00\x00\x00\x00", idx + 1)
            if idx != -1:
                raw = raw[: idx + 2]
                break
    text = raw.decode("utf-16-le", errors="replace")
    found = {}
    for entry in text.split("\x00"):
        if not entry or "=" not in entry:
            continue
        k, v = entry.split("=", 1)
        if k:
            found[k.upper()] = v
    return found


def _norm_win_path(value):
    return os.path.normcase(os.path.normpath(str(value)))


class Sudoku:
    """One running program with a folder of its own."""

    def __init__(self, program, client, home, quick=False):
        self.home = Path(home)
        self.kept = self.home / "Sudoku" / "puzzle.sdk"
        self.lock = self.home / "Sudoku" / "puzzle.sdk.lock"
        if lock_state(self.lock) == "held":
            raise Failed(f"another program already holds {self.lock}")
        # Remove any leftover free lock file so subsequent creation is attributable to THIS launch.
        if self.lock.exists():
            self.lock.unlink()
        if self.lock.exists():
            raise Failed(f"could not clear old lock file {self.lock}")
        had_kept = self.kept.exists()
        self._had_kept = had_kept
        self._isolation_checked = False
        env = dict(os.environ, LOCALAPPDATA=str(home), USERPROFILE=str(home))
        if Path(env["LOCALAPPDATA"]) != self.home or Path(env["USERPROFILE"]) != self.home:
            raise Failed("environment roots do not match the isolated folder")
        shown = subprocess.STARTUPINFO()
        shown.dwFlags, shown.wShowWindow = (
            subprocess.STARTF_USESHOWWINDOW,
            1,
        )  # in front, on a desktop that nobody sees
        self.reader = None
        freq, started = ctypes.c_int64(), ctypes.c_int64()
        kernel.QueryPerformanceFrequency(ctypes.byref(freq))
        kernel.QueryPerformanceCounter(ctypes.byref(started))
        self.freq = freq.value
        self.started_qpc = started.value
        self.started = time.perf_counter()
        self.process = subprocess.Popen(
            [str(program)], env=env, cwd=home, startupinfo=shown
        )
        try:
            self.window = self.wait(self.find, "no window came")
            if quick:  # caller verifies isolation immediately after first_frame() before input
                return
            self.verify_isolation()
            if client:
                self.listen(client)
        except BaseException:
            self.stop()
            raise

    def verify_isolation(self):
        """Prove this launched process points at self.home and created self.lock itself."""
        try:
            live_env = read_process_env(int(self.process._handle))
            want = _norm_win_path(self.home)
            for key in ("LOCALAPPDATA", "USERPROFILE"):
                got = live_env.get(key)
                if not got or _norm_win_path(got) != want:
                    raise Failed(
                        f"child process {key}={got!r} does not match isolated folder {str(self.home)!r}"
                    )
            self.wait(
                self.lock.exists,
                "this launch did not create its lock file in the isolated folder",
                15,
            )
            if not self._had_kept:
                self.wait(
                    self.kept.exists,
                    "its files are not in the folder that it was given",
                    15,
                )
            self._isolation_checked = True
        except BaseException:
            self.stop()
            raise

    def listen(self, client):
        """Start the client that sees the window through UI Automation."""
        self.reader = subprocess.Popen(
            [str(client), str(self.window), "behind"],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            encoding="utf-8",
        )
        if self.reader.stdout.readline().strip() != "ready":
            raise Failed("UI Automation does not see the window")

    def first_frame(self):
        """The milliseconds from the start until the first presented frame answers."""
        end = time.monotonic() + 30
        while time.monotonic() < end:
            if self.process.poll() is not None:
                raise Failed(
                    f"it ended early with {self.process.returncode} before its first picture"
                )
            if self.send(0x003D, 0, ASK_FRAMES) >> 40:
                first = self.send(0x003D, 0, ASK_FIRST_FRAME)
                if first < self.started_qpc:
                    raise Failed("its first picture time precedes launch")
                self.send(0)
                now = ctypes.c_int64()
                kernel.QueryPerformanceCounter(ctypes.byref(now))
                return (now.value - self.started_qpc) * 1000 / self.freq
            time.sleep(0.005)
        raise Failed("no window of the SDK showed a picture within 30 s")

    def client_pixels(self, width, height):
        """Resize the client area to exact device pixels, repaint, and verify."""
        inner, outer = w.RECT(), w.RECT()
        user.GetClientRect(self.window, ctypes.byref(inner))
        user.GetWindowRect(self.window, ctypes.byref(outer))
        fw = (outer.right - outer.left) - inner.right
        fh = (outer.bottom - outer.top) - inner.bottom
        user.SetWindowPos(self.window, None, 0, 0, width + fw, height + fh, 0x0416)
        self.repaint()
        user.GetClientRect(self.window, ctypes.byref(inner))
        if (inner.right, inner.bottom) != (width, height):
            raise Failed(
                f"window client area {inner.right}x{inner.bottom} is not {width}x{height}"
            )

    def find(self):
        found = []

        @ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
        def each(window, _):
            pid, name = w.DWORD(), ctypes.create_unicode_buffer(64)
            user.GetWindowThreadProcessId(window, ctypes.byref(pid))
            user.GetClassNameW(window, name, 64)
            if (
                pid.value == self.process.pid
                and name.value == "ImpossibleSDK.Window"
                and user.IsWindowVisible(window)
            ):
                found.append(window)
            return True

        user.EnumWindows(each, 0)
        return found[0] if found else None

    def wait(self, what, otherwise, limit=15.0):
        end = time.monotonic() + limit
        while not (got := what()):
            if self.process.poll() is not None:
                raise Failed(f"it ended early with {self.process.returncode}")
            if time.monotonic() > end:
                raise Failed(otherwise)
            time.sleep(0.01)
        return got

    def stop(self):
        """Whatever still runs, with its children."""
        for one in (self.reader, self.process):
            if one and one.poll() is None:
                subprocess.run(
                    ["taskkill.exe", "/F", "/T", "/PID", str(one.pid)],
                    check=False,
                    capture_output=True,
                )
                one.wait(10)
        if self.reader:
            self.reader.stdin.close()
            self.reader.stdout.close()

    def send(self, message, key=0, at=0):
        result = ctypes.c_ssize_t()
        answered = user.SendMessageTimeoutW(
            self.window, message, key, at, 2, ANSWER_MS, ctypes.byref(result)
        )
        there = self.process.poll() is None and user.IsWindow(self.window)
        if not answered and there:
            raise Failed(
                f"the window did not answer within {ANSWER_MS // 1000} seconds"
            )
        return result.value

    def ask(self, step):
        self.reader.stdin.write(step + "\n")
        self.reader.stdin.flush()
        line = self.reader.stdout.readline()
        if not line:
            raise Failed(f"nothing answered {step!r}")
        return line.rstrip("\r\n")

    def names(self):
        """Every element by name, with whether it can be used now."""
        found = (one.rpartition("~") for one in self.ask("names").split("|") if one)
        return {name: enabled == "1" for name, _, enabled in found}

    def key(self, key, times=1):
        code = KEYS.get(key) or ord(key)
        for _ in range(times):
            self.send(0x100, code)
            self.send(0x101, code)

    def click(self, name, twice=False):
        box = self.ask("box " + name)
        if not re.fullmatch(r"-?\d+( -?\d+){3}", box):
            raise Failed(f"there is no {name!r} to click")
        left, top, right, bottom = map(int, box.split())
        at = w.POINT((left + right) // 2, (top + bottom) // 2)
        user.ScreenToClient(self.window, ctypes.byref(at))
        self.press(at.x, at.y, twice)

    def press(self, x, y, twice=False):
        """The real pointer is elsewhere, so Windows says after the move that the pointer has left. That has to
        come before the press: between a press and its release it takes the press away, as it should."""
        at = (y & 0xFFFF) << 16 | (x & 0xFFFF)
        self.send(0x200, 0, at)
        for message, key in ((0x201, 1), (0x202, 0)) + (
            ((0x203, 1), (0x202, 0)) if twice else ()
        ):
            if not user.PostMessageW(self.window, message, key, at):
                raise Failed("the window took no press")

    def wheel(self, notches):
        box = w.RECT()
        user.GetWindowRect(self.window, ctypes.byref(box))
        x, y = (box.left + box.right) // 2, (box.top + box.bottom) // 2
        self.send(
            0x20A, (notches * 120 & 0xFFFF) << 16, (y & 0xFFFF) << 16 | (x & 0xFFFF)
        )

    def do(self, step):
        """A step of UI Automation that has to succeed."""
        if (got := self.ask(step)) != "done":
            raise Failed(f"{step!r} gave {got!r}")

    def close(self):
        """Close it as its cross does. The kept puzzle is written, and it ends with 0."""
        self.send(0x10)
        try:
            code = self.process.wait(15)
        except subprocess.TimeoutExpired:
            raise Failed("it did not close within 15 seconds") from None
        self.stop()
        if code:
            raise Failed(f"it ended with {code}")
        if lock_state(self.lock) == "held":
            raise Failed(f"{self.lock} is still held after close")

    def size(self, width, height):
        """Make the page as large as asked for, in the measure of 100 percent."""
        inner, outer = w.RECT(), w.RECT()
        user.GetClientRect(self.window, ctypes.byref(inner))
        user.GetWindowRect(self.window, ctypes.byref(outer))
        dpi = user.GetDpiForWindow(self.window)
        wide = outer.right - outer.left - inner.right + round(width * dpi / 96)
        high = outer.bottom - outer.top - inner.bottom + round(height * dpi / 96)
        user.SetWindowPos(
            self.window, None, 0, 0, wide, high, 0x16
        )  # only the size, and the front stays

    def page(self):
        """The size of the page in the measure of 100 percent."""
        inner, dpi = w.RECT(), user.GetDpiForWindow(self.window)
        user.GetClientRect(self.window, ctypes.byref(inner))
        return round(inner.right * 96 / dpi), round(inner.bottom * 96 / dpi)

    def repaint(self):
        """The seconds of one whole repaint, asked for and waited for."""
        before = time.perf_counter()
        if not user.RedrawWindow(
            self.window, None, None, 0x105
        ):  # all of it, with its frame, now
            raise Failed("the window cannot be painted")
        self.send(0)
        return time.perf_counter() - before

    def counts(self):
        """Private bytes, private working set, kernel handles, GDI and USER objects."""
        handle = int(self.process._handle)
        memory, handles = Memory(), w.DWORD()
        memory.size = ctypes.sizeof(memory)
        if not kernel.K32GetProcessMemoryInfo(
            handle, ctypes.byref(memory), memory.size
        ):
            raise Failed("Windows does not tell its memory")
        kernel.GetProcessHandleCount(handle, ctypes.byref(handles))
        return {
            "private bytes": memory.private,
            "private working set": memory.own_working,
            "kernel handles": handles.value,
            "GDI objects": user.GetGuiResources(handle, 0),
            "USER objects": user.GetGuiResources(handle, 1),
        }

    def processor(self):
        """The seconds of processor time it has used."""
        times = [w.FILETIME() for _ in range(4)]
        kernel.GetProcessTimes(int(self.process._handle), *map(ctypes.byref, times))
        return sum((t.dwHighDateTime << 32 | t.dwLowDateTime) / 1e7 for t in times[2:])
