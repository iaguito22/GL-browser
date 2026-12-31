"""Opt-in DWM check. Run on an unlocked Windows 11 desktop with transparency enabled."""
import ctypes as c
from ctypes import wintypes as w
import os
import subprocess
import tempfile
import threading
import time
import tkinter as tk

from PIL import ImageGrab
from smoke import Fixture, ThreadingHTTPServer, exe, output, u


def settle(seconds):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        background.update()
        time.sleep(.015)


def capture(name, color):
    if u.GetForegroundWindow() != hwnd:  # Windows only yields the keyboard after an ALT press
        u.keybd_event(18, 0, 0, 0); u.SetForegroundWindow(hwnd); u.keybd_event(18, 0, 2, 0); time.sleep(.3)
    background.configure(bg=color)
    u.SetWindowPos(int(background.frame(), 16), hwnd, 0, 0, 0, 0, 0x13)  # right behind the browser
    settle(.9)
    bounds = w.RECT()
    u.GetWindowRect(hwnd, c.byref(bounds))
    assert u.GetForegroundWindow() == hwnd
    frame = ImageGrab.grab((bounds.left, bounds.top, bounds.right, bounds.bottom))
    frame.save(output / (name + ".png"))
    return frame


def compare(prefix):
    warm = capture(prefix + "warm", "#b35b32")
    cool = capture(prefix + "cool", "#226baa")
    col = round(60 * u.GetDpiForWindow(hwnd) / 96)
    y = int(warm.height * .76)
    edge = (col, y)
    center = (int(warm.width * .9), y)
    a, b = warm.getpixel(edge), cool.getpixel(edge)
    print(prefix, "sidebar", a, b, "content", warm.getpixel(center), cool.getpixel(center))
    if prefix == "":
        cx = warm.width // 2
        m_input = (cx, int(warm.height * .32))
        m_body = (cx, int(warm.height * .66))
        wi, ci = warm.getpixel(m_input), cool.getpixel(m_input)
        wb, cb = warm.getpixel(m_body), cool.getpixel(m_body)
        print("command bar input", wi, ci, "body", wb, cb)
        assert a[0] - b[0] > 15 and b[2] - a[2] > 15, "expected the backdrop to tint the sidebar"
        wc, cc = warm.getpixel(center), cool.getpixel(center)
        assert wc[0] - cc[0] > 5 and cc[2] - wc[2] > 5, "expected the backdrop to tint the empty card"
        assert wi[0] - ci[0] > 2 and ci[2] - wi[2] > 2, "expected the backdrop to tint the command bar input"
        assert wb[0] - cb[0] > 2 and cb[2] - wb[2] > 2, "expected the backdrop to tint the command bar body"
    else:
        assert a[0] - b[0] > 15 and b[2] - a[2] > 15, "expected the backdrop to tint the sidebar"
        assert warm.getpixel(center) == cool.getpixel(center), "backdrop changed the content"


if __name__ == "__main__":
    assert not u.FindWindowW("GLBrowser", None)
    u.SetThreadDpiAwarenessContext(c.c_void_p(-4))
    background = tk.Tk()
    background.overrideredirect(True)
    background.geometry(f"{u.GetSystemMetrics(0)}x{u.GetSystemMetrics(1)}+0+0")
    background.configure(bg="#b35b32")
    background.update()
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as home, \
            ThreadingHTTPServer(("127.0.0.1", 0), Fixture) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        proc = subprocess.Popen([exe], env=dict(os.environ, GL_SKIP_SETUP="1", GL_HOME=home))
        settle(1.6)
        hwnd = u.FindWindowW("GLBrowser", None)
        try:
            pid = c.c_ulong()
            u.GetWindowThreadProcessId(hwnd, c.byref(pid))
            assert pid.value == proc.pid
            compare("")
            editor = u.FindWindowExW(hwnd, None, "Edit", None)
            u.SendMessageW(editor, 12, 0, f"http://127.0.0.1:{server.server_port}/second")
            u.PostMessageW(editor, 256, 13, 0)
            heading = c.create_unicode_buffer(256)
            deadline = time.monotonic() + 8.0
            while time.monotonic() < deadline:
                settle(.25)
                u.GetWindowTextW(hwnd, heading, 256)
                if heading.value.startswith("second"):
                    break
            assert heading.value.startswith("second"), f"unexpected title: {heading.value!r}"
            settle(.8)
            compare("web-")
            print("PASS")
        finally:
            if hwnd and pid.value == proc.pid:
                u.PostMessageW(hwnd, 16, 0, 0)
            background.destroy()
            server.shutdown()
            proc.wait(6)
