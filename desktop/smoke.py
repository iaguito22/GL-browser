"""Windows-only desktop integration test. Isolates cookies, files and the HTTP fixture."""
import ctypes as c
import json
import os
import pathlib
import subprocess
import tempfile
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import psutil

u = c.windll.user32
root = pathlib.Path(__file__).resolve().parent
exe = root / "GL-browser.exe"
output = pathlib.Path(os.environ.get("GL_QA_DIR", root / "qa"))
output.mkdir(parents=True, exist_ok=True)
u.SetThreadDpiAwarenessContext(c.c_void_p(-1))


observed = threading.Event()


class Fixture(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        if self.path == "/observed/875":
            observed.set()
            self.send_response(204)
            self.end_headers()
            return
        if self.path not in ("/first", "/second", "/third"):
            self.send_error(404)
            return
        name = self.path[1:]
        body = f"""<!doctype html><meta charset=utf-8><title>{name}</title>
        <style>body{{height:5000px;background:linear-gradient(#317b7b,#91539b);color:white}}</style>
        <h1>{name}</h1><a href="/third">third</a>
        <script>
        if (document.title==="first" && !sessionStorage.loaded) {{
            sessionStorage.loaded="yes"
            if(!localStorage.once){{scrollTo(0,875);localStorage.once="1"}}
        }}
        addEventListener("scroll",()=>{{
            document.title="{name} "+Math.round(scrollY)
            fetch("/observed/"+Math.round(scrollY))
        }});
        </script>""".encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def wait(test, seconds=8):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        if test():
            return
        time.sleep(.025)
    raise AssertionError(f"timeout: {test}, title={title()!r}")


def title():
    buf = c.create_unicode_buffer(512)
    u.GetWindowTextW(hwnd, buf, 512)
    return buf.value


def child(name):
    return u.FindWindowExW(hwnd, None, name, None)


def visible(name):
    h = None  # tabs that are asleep keep a hidden pane of their own
    while h := u.FindWindowExW(hwnd, h, name, None):
        if u.IsWindowVisible(h):
            return True
    return False


def click(x, y, msg=513):
    u.PostMessageW(hwnd, msg, 1, x + (y << 16))
    time.sleep(.16)


def keyboard(key):
    # Refuse to send a key to another app.
    if u.GetForegroundWindow() != hwnd:  # Windows only yields the keyboard after an ALT press
        u.keybd_event(18, 0, 0, 0); u.SetForegroundWindow(hwnd); u.keybd_event(18, 0, 2, 0); time.sleep(.3)
    assert u.GetForegroundWindow() == hwnd
    events = [(17, 0), (key, 0), (key, 2), (17, 2)]
    for vk, up in events:
        u.keybd_event(vk, 0, up, 0)
    time.sleep(.22)


def enter(value):
    wait(lambda: visible("Edit"))
    u.SendMessageW(child("Edit"), 12, 0, value)
    u.PostMessageW(child("Edit"), 256, 13, 0)
    wait(lambda: not visible("Edit"))


def sample(label):
    parent = psutil.Process(proc.pid)
    children = parent.children(recursive=True)
    mem = parent.memory_info()
    values = [round(x/1048576, 2) for x in (mem.private, mem.rss,
              sum(p.memory_info().private for p in children if p.is_running()))]
    print(label, "host private, host WS, children private MiB", values, "processes", len(children), flush=True)


def session():
    return json.loads((home / "session.json").read_text(encoding="utf-8"))


def snapshot(name):
    if os.getenv("GL_SCREENSHOTS"):
        from PIL import ImageGrab
        ImageGrab.grab(window=hwnd).save(output / name)


def start():
    global hwnd, proc
    now = time.perf_counter()
    proc = subprocess.Popen([exe], env=dict(os.environ, GL_SKIP_SETUP="1", GL_HOME=str(home)))
    hwnd = 0

    def locate():
        global hwnd
        h = u.FindWindowW("GLBrowser", None)
        pid = c.c_ulong()
        u.GetWindowThreadProcessId(h, c.byref(pid))
        if pid.value == proc.pid and u.IsWindowVisible(h):
            hwnd = h
            return True

    wait(locate)
    u.SendMessageW(hwnd, 0, 0, 0)
    print("window ready ms", round((time.perf_counter()-now)*1000, 1), flush=True)
    time.sleep(.35)


def close():
    if hwnd and proc.poll() is None:
        u.PostMessageW(hwnd, 16, 0, 0)
    assert proc.wait(5) == 0


if __name__ == "__main__":
    assert not u.FindWindowW("GLBrowser", None), "Close other GL-browser windows before UI tests"
    with ThreadingHTTPServer(("127.0.0.1", 0), Fixture) as server, tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as temp:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        base = f"http://127.0.0.1:{server.server_port}"
        home = pathlib.Path(temp)
        start()
        try:
            sample("blank")
            snapshot("startup.png")
            enter(base + "/first")
            wait(lambda: title().startswith("first 875"))
            time.sleep(.8)
            sample("1 tab")
            keyboard(84)
            time.sleep(.3)
            snapshot("command.png")
            enter(base + "/second")
            wait(lambda: title().startswith("second"))
            time.sleep(.9)
            sample("2 tabs")
            print(session()["spaces"][0], flush=True)
            assert session()["spaces"][0]["tabs"][0]["scroll"] == 875
            observed.clear()
            keyboard(9)
            wait(lambda: title().startswith("first 875") and visible("Static"))
            time.sleep(.6)
            assert not observed.is_set(), "the tab just left was loaded again"
            keyboard(72)
            wait(lambda: not visible("Static"))
            wait(lambda: not psutil.Process(proc.pid).children(recursive=True))
            sample("asleep")
            close()
            assert session()["sleeping"]
            start()
            assert not visible("Static")
            assert not psutil.Process(proc.pid).children(recursive=True)
            observed.clear()
            # Click the wake button in the centre of the page, independent of DPI and favourites.
            pane = u.FindWindowExW(hwnd, 0, "Static", None)
            rect = (c.c_long * 4)()
            assert pane and u.GetWindowRect(pane, rect)
            u.MapWindowPoints(0, hwnd, rect, 2)
            click((rect[0] + rect[2]) // 2, (rect[1] + rect[3]) // 2)
            assert observed.wait(5), "wake did not scroll the page"
            wait(lambda: visible("Static") and title().startswith("first 875"))
            keyboard(83)
            time.sleep(.85)
            assert not session()["sidebar"]
            keyboard(83)
            keyboard(50)
            wait(lambda: not visible("Static"))
            keyboard(49)
            wait(lambda: visible("Static"))
            time.sleep(.35)
            keyboard(76)
            enter(base + "/third")
            wait(lambda: title().startswith("third"))
            time.sleep(.6)  # the title arrives before the history does
            click(140, 26)
            wait(lambda: title().startswith("first"))
            click(172, 26)
            wait(lambda: title().startswith("third"))
            keyboard(87)
            wait(lambda: title().startswith("second"))
            # First regular row follows the favourites, pinned group, divider and New tab.
            wait(lambda: len(session()["spaces"][0]["tabs"]) == 1)
            click(60, 448, 0x205)
            time.sleep(.25)
            click(110, 470)
            wait(lambda: session()["spaces"][0]["tabs"][0]["pinned"])
            close()
            start()
            wait(lambda: visible("Static") and title().startswith("second"))
            assert len(session()["spaces"][0]["tabs"]) == 1
            if os.getenv("GL_LONG_TEST"):
                u.ShowWindow(hwnd, 6)
                wait(lambda: not psutil.Process(proc.pid).children(recursive=True), 21)
                u.ShowWindow(hwnd, 9)
                wait(lambda: visible("Static"))
            close()
            state = session()
            items = state["spaces"][0]["tabs"]
            for i in range(99):
                state["serial"] += 1
                items.append(dict(id=state["serial"], page=dict(url=base + "/first#"+str(i),
                      title=f"Tab {i}"), scroll=i, pinned=False))
            state["spaces"][0]["selected"] = 99
            (home/"session.json").write_text(json.dumps(state), encoding="utf-8")
            start()
            wait(lambda: visible("Static") and title().startswith("first"))
            time.sleep(1.2)
            sample("100 tabs")
            assert len(session()["spaces"][0]["tabs"]) == 100
            assert len([p for p in psutil.Process(proc.pid).children(recursive=True)
                        if "--type=renderer" in p.cmdline()]) == 1
            keyboard(9)
            wait(lambda: title().startswith("second"))
            print("PASS")
        finally:
            close()
            server.shutdown()
