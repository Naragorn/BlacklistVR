"""Windows calls for the harness's Windows runner (tools/blvr-run-win.py).

What Linux gets from gamescope's headless backend, Windows gets from a desktop
of its own: a process started on a desktop that is not the one the player
looks at shows nothing there, takes neither keyboard nor mouse, and cannot put
itself in front. Input injected the system-wide way (keybd_event, SendInput)
does not reach such a desktop, so keys are posted to the game's window as
messages, from a thread that has joined the desktop.

The mirror of the game folder is made of junctions (folders) and hard links
(large files): neither needs a privilege. remove_tree never follows one - the
player's 20 GB lie behind them.

Nothing here decides anything; tools/blvr_harness.py does.
"""

from __future__ import annotations

import ctypes
import os
import shutil
import threading
import time
from ctypes import wintypes
from typing import Callable, Dict, List, Optional, Sequence, Tuple

if os.name == "nt":
    import _winapi

    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    user32 = ctypes.WinDLL("user32", use_last_error=True)
    psapi = ctypes.WinDLL("psapi", use_last_error=True)

GENERIC_ALL = 0x10000000
CREATE_UNICODE_ENVIRONMENT = 0x00000400
PROCESS_TERMINATE = 0x0001
PROCESS_QUERY_LIMITED_INFORMATION = 0x1000
WM_KEYDOWN, WM_KEYUP, WM_CLOSE = 0x0100, 0x0101, 0x0010
WM_MOUSEMOVE, WM_LBUTTONDOWN, WM_LBUTTONUP = 0x0200, 0x0201, 0x0202
MAPVK_VK_TO_VSC = 0
GWL_STYLE = -16


class STARTUPINFOW(ctypes.Structure):
    _fields_ = [("cb", wintypes.DWORD), ("lpReserved", wintypes.LPWSTR), ("lpDesktop", wintypes.LPWSTR),
                ("lpTitle", wintypes.LPWSTR), ("dwX", wintypes.DWORD), ("dwY", wintypes.DWORD),
                ("dwXSize", wintypes.DWORD), ("dwYSize", wintypes.DWORD), ("dwXCountChars", wintypes.DWORD),
                ("dwYCountChars", wintypes.DWORD), ("dwFillAttribute", wintypes.DWORD), ("dwFlags", wintypes.DWORD),
                ("wShowWindow", wintypes.WORD), ("cbReserved2", wintypes.WORD), ("lpReserved2", ctypes.c_void_p),
                ("hStdInput", wintypes.HANDLE), ("hStdOutput", wintypes.HANDLE), ("hStdError", wintypes.HANDLE)]


class PROCESS_INFORMATION(ctypes.Structure):
    _fields_ = [("hProcess", wintypes.HANDLE), ("hThread", wintypes.HANDLE), ("dwProcessId", wintypes.DWORD),
                ("dwThreadId", wintypes.DWORD)]


def _declare() -> None:
    user32.CreateDesktopW.restype = wintypes.HANDLE
    user32.CreateDesktopW.argtypes = [wintypes.LPCWSTR, wintypes.LPCWSTR, ctypes.c_void_p, wintypes.DWORD,
                                      wintypes.DWORD, ctypes.c_void_p]
    user32.CloseDesktop.argtypes = [wintypes.HANDLE]
    user32.SetThreadDesktop.argtypes = [wintypes.HANDLE]
    user32.EnumDesktopWindows.argtypes = [wintypes.HANDLE, ctypes.c_void_p, wintypes.LPARAM]
    user32.EnumWindows.argtypes = [ctypes.c_void_p, wintypes.LPARAM]
    user32.ShowWindow.argtypes = [wintypes.HWND, ctypes.c_int]
    user32.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
    user32.GetWindowThreadProcessId.restype = wintypes.DWORD
    user32.GetClassNameW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
    user32.GetWindowTextW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
    user32.GetWindowRect.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.RECT)]
    user32.GetWindowLongW.argtypes = [wintypes.HWND, ctypes.c_int]
    user32.GetWindowLongW.restype = wintypes.LONG
    user32.IsWindowVisible.argtypes = [wintypes.HWND]
    user32.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
    user32.MapVirtualKeyW.argtypes = [wintypes.UINT, wintypes.UINT]
    user32.MapVirtualKeyW.restype = wintypes.UINT
    kernel32.CreateProcessW.argtypes = [wintypes.LPCWSTR, wintypes.LPWSTR, ctypes.c_void_p, ctypes.c_void_p,
                                        wintypes.BOOL, wintypes.DWORD, ctypes.c_void_p, wintypes.LPCWSTR,
                                        ctypes.POINTER(STARTUPINFOW), ctypes.POINTER(PROCESS_INFORMATION)]
    kernel32.OpenProcess.restype = wintypes.HANDLE
    kernel32.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    kernel32.TerminateProcess.argtypes = [wintypes.HANDLE, wintypes.UINT]
    kernel32.CloseHandle.argtypes = [wintypes.HANDLE]
    kernel32.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
    kernel32.GetExitCodeProcess.argtypes = [wintypes.HANDLE, ctypes.POINTER(wintypes.DWORD)]
    kernel32.QueryFullProcessImageNameW.argtypes = [wintypes.HANDLE, wintypes.DWORD, wintypes.LPWSTR,
                                                    ctypes.POINTER(wintypes.DWORD)]
    psapi.EnumProcesses.argtypes = [ctypes.POINTER(wintypes.DWORD), wintypes.DWORD, ctypes.POINTER(wintypes.DWORD)]


if os.name == "nt":
    _declare()


def _fail(what: str) -> OSError:
    return ctypes.WinError(ctypes.get_last_error(), what)


# --- the mirror ---------------------------------------------------------------

def is_link(path: str) -> bool:
    """A junction or a symbolic link: something that must never be walked into."""
    return os.path.isjunction(path) or os.path.islink(path)


def remove_tree(path: str) -> None:
    """Removes a mirror: its own files and folders, and the links themselves -
    never what a link points to. A hard link's removal leaves the player's file
    (it has another name)."""
    if not os.path.lexists(path):
        return
    if is_link(path):
        raise OSError(f"{path} is a link - not removed")
    for entry in os.scandir(path):
        if entry.is_junction() or (entry.is_symlink() and entry.is_dir()):
            os.rmdir(entry.path)
        elif entry.is_symlink() or not entry.is_dir(follow_symlinks=False):
            os.unlink(entry.path)
        else:
            remove_tree(entry.path)
    os.rmdir(path)


def build_mirror(steps: Sequence[Tuple[str, str]], source: str, target: str) -> None:
    """Carries out blvr_harness.windows_mirror_steps from `source` into the new
    folder `target`."""
    os.makedirs(target)
    for step, relative in steps:
        here, there = os.path.join(source, relative), os.path.join(target, relative)
        if step == "mkdir":
            os.makedirs(there, exist_ok=True)
        elif step == "junction":
            _winapi.CreateJunction(here, there)
        elif step == "hardlink":
            os.link(here, there)
        elif step == "copy":
            shutil.copy2(here, there)
        else:
            raise ValueError(f"not a mirror step: {step!r}")


# --- processes ----------------------------------------------------------------

def processes(include_exited: bool = False) -> List[Tuple[int, str]]:
    """(pid, the image's full path) of every process that can be asked. A
    process that has exited can stay listed while one of its threads has not
    ended (seen 2026-11-27: the game after its loader called exit from another
    thread during a resolution change; while it stayed, every new start of the
    game ended at once with exit code 1). It runs no more and is left out,
    unless asked for - to end what is left of it."""
    size = 4096
    while True:
        ids = (wintypes.DWORD * size)()
        used = wintypes.DWORD()
        if not psapi.EnumProcesses(ids, ctypes.sizeof(ids), ctypes.byref(used)):
            raise _fail("EnumProcesses")
        count = used.value // ctypes.sizeof(wintypes.DWORD)
        if count < size:
            break
        size *= 2
    found = []
    for pid in ids[:count]:
        handle = kernel32.OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, False, pid)
        if not handle:
            continue
        buffer = ctypes.create_unicode_buffer(1024)
        length = wintypes.DWORD(len(buffer))
        if ((include_exited or exit_code(handle) is None) and
                kernel32.QueryFullProcessImageNameW(handle, 0, buffer, ctypes.byref(length))):
            found.append((int(pid), buffer.value))
        kernel32.CloseHandle(handle)
    return found


def processes_under(folder: str, include_exited: bool = False) -> List[Tuple[int, str]]:
    """The processes whose image lies in a folder."""
    prefix = os.path.normcase(os.path.abspath(folder)) + os.sep
    return [(pid, path) for pid, path in processes(include_exited) if os.path.normcase(path).startswith(prefix)]


def processes_named(names: Sequence[str]) -> List[Tuple[int, str]]:
    wanted = {name.lower() for name in names}
    return [(pid, path) for pid, path in processes() if os.path.basename(path).lower() in wanted]


def terminate(pid: int) -> bool:
    handle = kernel32.OpenProcess(PROCESS_TERMINATE, False, pid)
    if not handle:
        return False
    done = bool(kernel32.TerminateProcess(handle, 1))
    kernel32.CloseHandle(handle)
    return done


# --- a desktop of the run's own -----------------------------------------------

class Desktop:
    """A desktop beside the player's (WinSta0\\<name>). It lasts as long as this
    handle or a process on it. Without a name: the desktop the caller is on -
    the player's - with the same calls."""

    def __init__(self, name: Optional[str]):
        self.name = name
        self.handle = None
        if name is not None:
            self.handle = user32.CreateDesktopW(name, None, None, 0, GENERIC_ALL, None)
            if not self.handle:
                raise _fail(f"CreateDesktop {name}")

    def close(self) -> None:
        if self.handle:
            user32.CloseDesktop(self.handle)
            self.handle = None

    def call(self, function: Callable[[], object]) -> object:
        """Runs a function on a thread that has joined the desktop: windows of a
        desktop take messages only from threads of the same one."""
        if self.handle is None:
            return function()
        result: Dict[str, object] = {}

        def body() -> None:
            try:
                if not user32.SetThreadDesktop(self.handle):
                    raise _fail("SetThreadDesktop")
                result["value"] = function()
            except Exception as error:  # carried over to the caller's thread
                result["error"] = error

        thread = threading.Thread(target=body)
        thread.start()
        thread.join()
        if "error" in result:
            raise result["error"]  # type: ignore[misc]
        return result.get("value")

    def windows(self) -> List[Dict[str, object]]:
        """The desktop's top-level windows: handle, pid, class, title, rectangle,
        style, visible."""
        found: List[Dict[str, object]] = []
        callback_type = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)

        def each(window, _unused):
            pid = wintypes.DWORD()
            user32.GetWindowThreadProcessId(window, ctypes.byref(pid))
            name = ctypes.create_unicode_buffer(256)
            title = ctypes.create_unicode_buffer(256)
            user32.GetClassNameW(window, name, len(name))
            user32.GetWindowTextW(window, title, len(title))
            rect = wintypes.RECT()
            user32.GetWindowRect(window, ctypes.byref(rect))
            found.append({"window": window, "pid": int(pid.value), "class": name.value, "title": title.value,
                          "rect": (rect.left, rect.top, rect.right, rect.bottom),
                          "style": user32.GetWindowLongW(window, GWL_STYLE) & 0xFFFFFFFF,
                          "visible": bool(user32.IsWindowVisible(window))})
            return True

        callback = callback_type(each)
        if self.handle is None:
            user32.EnumWindows(callback, 0)
        else:
            self.call(lambda: user32.EnumDesktopWindows(self.handle, callback, 0))
        return found

    def hide(self, window: int) -> None:
        """Takes a window off the desktop without answering it: a message box
        hidden this way is never clicked."""
        self.call(lambda: user32.ShowWindow(window, 0))

    def press(self, window: int, key: int, parameter: Callable[[int, bool], int], what: str = "tap") -> None:
        """A key posted to a window as the keyboard's messages: "tap" is down and
        up at once, "down" and "up" are the two halves of a held key."""
        scan = user32.MapVirtualKeyW(key, MAPVK_VK_TO_VSC)

        def post() -> None:
            if what in ("tap", "down"):
                user32.PostMessageW(window, WM_KEYDOWN, key, parameter(scan, False))
            if what in ("tap", "up"):
                user32.PostMessageW(window, WM_KEYUP, key, parameter(scan, True))

        self.call(post)


    def click(self, window: int, x: int, y: int) -> None:
        """One left click at a point of a window (its own coordinates), posted
        as the mouse's messages."""
        position = ((y & 0xFFFF) << 16) | (x & 0xFFFF)

        def post() -> None:
            user32.PostMessageW(window, WM_MOUSEMOVE, 0, position)
            time.sleep(0.1)
            user32.PostMessageW(window, WM_LBUTTONDOWN, 1, position)
            time.sleep(0.05)
            user32.PostMessageW(window, WM_LBUTTONUP, 0, position)

        self.call(post)

    def capture(self, window: int, path: str) -> bool:
        """A window's picture as a bitmap file, asked of the window itself
        (PrintWindow): the desktop is not on a screen, so there is no screen to
        copy from. A window drawn by Direct3D may come out black."""
        return bool(self.call(lambda: _print_window(window, path)))


class BITMAPINFOHEADER(ctypes.Structure):
    _fields_ = [("biSize", wintypes.DWORD), ("biWidth", wintypes.LONG), ("biHeight", wintypes.LONG),
                ("biPlanes", wintypes.WORD), ("biBitCount", wintypes.WORD), ("biCompression", wintypes.DWORD),
                ("biSizeImage", wintypes.DWORD), ("biXPelsPerMeter", wintypes.LONG), ("biYPelsPerMeter", wintypes.LONG),
                ("biClrUsed", wintypes.DWORD), ("biClrImportant", wintypes.DWORD)]


def _print_window(window: int, path: str) -> bool:
    gdi32 = ctypes.WinDLL("gdi32", use_last_error=True)
    for function, result, arguments in (
            (user32.GetDC, wintypes.HANDLE, [wintypes.HWND]),
            (user32.ReleaseDC, ctypes.c_int, [wintypes.HWND, wintypes.HANDLE]),
            (user32.PrintWindow, wintypes.BOOL, [wintypes.HWND, wintypes.HANDLE, wintypes.UINT]),
            (gdi32.CreateCompatibleDC, wintypes.HANDLE, [wintypes.HANDLE]),
            (gdi32.CreateCompatibleBitmap, wintypes.HANDLE, [wintypes.HANDLE, ctypes.c_int, ctypes.c_int]),
            (gdi32.SelectObject, wintypes.HANDLE, [wintypes.HANDLE, wintypes.HANDLE]),
            (gdi32.DeleteObject, wintypes.BOOL, [wintypes.HANDLE]),
            (gdi32.DeleteDC, wintypes.BOOL, [wintypes.HANDLE]),
            (gdi32.GetDIBits, ctypes.c_int, [wintypes.HANDLE, wintypes.HANDLE, wintypes.UINT, wintypes.UINT,
                                             ctypes.c_void_p, ctypes.c_void_p, wintypes.UINT])):
        function.restype, function.argtypes = result, arguments
    rect = wintypes.RECT()
    user32.GetWindowRect(window, ctypes.byref(rect))
    width, height = rect.right - rect.left, rect.bottom - rect.top
    if width <= 0 or height <= 0:
        return False
    screen = user32.GetDC(window)
    memory = gdi32.CreateCompatibleDC(screen)
    bitmap = gdi32.CreateCompatibleBitmap(screen, width, height)
    previous = gdi32.SelectObject(memory, bitmap)
    printed = bool(user32.PrintWindow(window, memory, 2))  # PW_RENDERFULLCONTENT
    gdi32.SelectObject(memory, previous)
    header = BITMAPINFOHEADER(ctypes.sizeof(BITMAPINFOHEADER), width, height, 1, 24, 0, 0, 0, 0, 0, 0)
    stride = (width * 3 + 3) & ~3
    pixels = ctypes.create_string_buffer(stride * height)
    copied = gdi32.GetDIBits(memory, bitmap, 0, height, pixels, ctypes.byref(header), 0)
    gdi32.DeleteObject(bitmap)
    gdi32.DeleteDC(memory)
    user32.ReleaseDC(window, screen)
    if not printed or copied != height:
        return False
    with open(path, "wb") as handle:
        size = 54 + len(pixels.raw)
        handle.write(b"BM" + size.to_bytes(4, "little") + bytes(4) + (54).to_bytes(4, "little"))
        handle.write(bytes(header))
        handle.write(pixels.raw)
    return True


def launch(executable: str, arguments: Sequence[str], working: str, environment: Dict[str, str],
           desktop: Optional[str]) -> Tuple[int, int]:
    """Starts a program, on a named desktop when one is given. Returns the
    process id and a handle to the process (close_handle when done)."""
    startup = STARTUPINFOW()
    startup.cb = ctypes.sizeof(startup)
    if desktop:
        startup.lpDesktop = f"WinSta0\\{desktop}"
    info = PROCESS_INFORMATION()
    line = ctypes.create_unicode_buffer(" ".join([f'"{executable}"'] + list(arguments)))
    block = ctypes.create_unicode_buffer("".join(f"{key}={value}\0" for key, value in sorted(environment.items())) + "\0")
    if not kernel32.CreateProcessW(executable, line, None, None, False, CREATE_UNICODE_ENVIRONMENT, block, working,
                                   ctypes.byref(startup), ctypes.byref(info)):
        raise _fail(f"CreateProcess {executable}")
    kernel32.CloseHandle(info.hThread)
    return int(info.dwProcessId), int(info.hProcess)


def foreground_window() -> int:
    """The window that gets the keyboard on the player's desktop, 0 for none."""
    user32.GetForegroundWindow.restype = wintypes.HWND
    return int(user32.GetForegroundWindow() or 0)


def exit_code(process: int) -> Optional[int]:
    """A process's exit code, or None while it runs."""
    code = wintypes.DWORD()
    if not kernel32.GetExitCodeProcess(process, ctypes.byref(code)):
        return None
    return None if code.value == 259 else int(code.value)


def close_handle(handle: int) -> None:
    kernel32.CloseHandle(handle)
