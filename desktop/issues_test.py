"""End-to-end checks for issues #1-#10. Drives GL-browser.exe with real keys, so keep hands off while it runs.

usage: python issues_test.py [GL-browser.exe] [--shots DIR] [--only 5,9]
"""
import argparse, ctypes as c, json, os, pathlib, subprocess, tempfile, threading, time
from ctypes import wintypes as w
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from PIL import ImageGrab

u = c.windll.user32
u.SetThreadDpiAwarenessContext(c.c_void_p(-4))
CTRL, SHIFT, ALT, ESC, TAB, RET, END, F5 = 17, 16, 18, 27, 9, 13, 35, 116
LEFT, UP, RIGHT, DOWN = 37, 38, 39, 40
WHITE, DARK = '#ffffff', '#15151a'


class Pages(BaseHTTPRequestHandler):
    def log_message(self, *_): pass

    def do_GET(self):
        name = self.path.strip('/') or 'page'
        bg, fg = (DARK, '#dddddd') if 'dark' in name else (WHITE, '#222222')
        body = (f'<!doctype html><meta charset=utf-8><title>{name}</title><style>body{{margin:0;padding:24px;'
                f'font:18px Segoe UI;background:{bg};color:{fg}}}</style><h1>{name}</h1>'
                + '<p>needle alpha beta needle gamma</p>' * 30).encode()
        self.send_response(200)
        self.send_header('Content-Type', 'text/html')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)


server = ThreadingHTTPServer(('127.0.0.1', 0), Pages)
threading.Thread(target=server.serve_forever, daemon=True).start()
BASE = f'http://127.0.0.1:{server.server_port}/'


def until(check, seconds=5):
    end = time.time() + seconds
    while time.time() < end:
        value = check()
        if value: return value
        time.sleep(.02)
    return check()


class App:
    def __init__(self, exe, tabs=('dark1', 'light2'), split=False, recent=(), **settings):
        assert not u.FindWindowW('GLBrowser', None), 'close GL-browser first'
        self.home = tempfile.TemporaryDirectory(prefix='gl-issues-', ignore_cleanup_errors=True)
        page = lambda name: dict(url=BASE + name, title=name)
        self.path = pathlib.Path(self.home.name, 'session.json')
        self.path.write_text(json.dumps(dict(
            spaces=[dict(name='Personal', tabs=[dict(id=i + 1, page=page(t)) for i, t in enumerate(tabs)]),
                    dict(name='Work', accent=1, icon=1)],
            serial=max(1, len(tabs)), split_tab=2 if split else 0, settings=settings, recent=[page(r) for r in recent],
            favorites=[dict(url='https://github.com/', title='GitHub'),
                       dict(url='https://www.youtube.com/', title='YouTube')])), 'utf-8')
        self.process = subprocess.Popen([exe], env=dict(os.environ, GL_LANG='en', GL_SKIP_SETUP="1", GL_HOME=self.home.name))
        self.hwnd = until(lambda: u.FindWindowW('GLBrowser', None))
        until(lambda: u.IsWindowVisible(self.hwnd))
        self.dpi = u.GetDpiForWindow(self.hwnd) / 96
        if tabs: until(lambda: self.focus().startswith('Chrome'), 8)
        time.sleep(.5)

    def __enter__(self): return self

    def __exit__(self, *_):
        u.PostMessageW(self.hwnd, 0x10, 0, 0)
        try: self.process.wait(6)
        except subprocess.TimeoutExpired: self.process.kill(); raise AssertionError('GL-browser did not close')
        self.home.cleanup()

    def foreground(self):
        if u.GetForegroundWindow() != self.hwnd:
            u.keybd_event(ALT, 0, 0, 0); u.SetForegroundWindow(self.hwnd); u.keybd_event(ALT, 0, 2, 0)
            assert until(lambda: u.GetForegroundWindow() == self.hwnd, 2), 'another window has the keyboard'

    def key(self, vk, *mods, wait=.3):
        self.foreground()
        extended = 1 if 33 <= vk <= 46 else 0
        for m in mods: u.keybd_event(m, 0, 0, 0)
        u.keybd_event(vk, 0, extended, 0); u.keybd_event(vk, 0, extended | 2, 0)
        for m in reversed(mods): u.keybd_event(m, 0, 2, 0)
        time.sleep(wait)

    def type(self, text, wait=.3):
        for ch in text:
            vk = u.VkKeyScanW(ord(ch))
            self.key(vk & 255, *([SHIFT] if vk & 256 else []), wait=.012)
        time.sleep(wait)

    def _mouse(self, x, y): return int(x * self.dpi) + (int(y * self.dpi) << 16)

    def click(self, x, y, wait=.4):
        at = self._mouse(x, y)
        for m, b in ((512, 0), (513, 1), (514, 0)): u.PostMessageW(self.hwnd, m, b, at)
        time.sleep(wait)

    def hover(self, x, y, wait=.35):
        u.PostMessageW(self.hwnd, 512, 0, self._mouse(x, y)); time.sleep(wait)

    def size(self, width, height, wait=.45):
        u.SetWindowPos(self.hwnd, 0, 60, 40, int(width * self.dpi), int(height * self.dpi), 4); time.sleep(wait)

    def shot(self, name=None):
        r = w.RECT(); u.GetWindowRect(self.hwnd, c.byref(r))
        im = ImageGrab.grab((r.left, r.top, r.right, r.bottom)).convert('RGB')
        if name and SHOTS: im.save(SHOTS / f'{name}.png')
        return im

    def pixel(self, x, y, im=None): return (im or self.shot()).getpixel((int(x * self.dpi), int(y * self.dpi)))

    def fields(self):
        out, h = [], None
        while h := u.FindWindowExW(self.hwnd, h, 'Edit', None):
            b = c.create_unicode_buffer(1024); u.SendMessageW(h, 13, 1024, b)
            if u.IsWindowVisible(h): out.append(b.value)
        return out

    def text(self): return (self.fields() or [None])[0]

    def focus(self):
        class Info(c.Structure):
            _fields_ = [('size', w.DWORD), ('flags', w.DWORD), ('active', w.HWND), ('focus', w.HWND),
                        ('rest', w.HWND * 4), ('caret', w.RECT)]
        g = Info(size=c.sizeof(Info)); u.GetGUIThreadInfo(u.GetWindowThreadProcessId(self.hwnd, None), c.byref(g))
        b = c.create_unicode_buffer(64)
        if g.focus: u.GetClassNameW(g.focus, b, 64)
        return b.value

    def title(self):
        b = c.create_unicode_buffer(512); u.GetWindowTextW(self.hwnd, b, 512); return b.value

    def session(self): time.sleep(.9); return json.loads(self.path.read_text('utf-8'))


def near(a, b, tolerance=12): return all(abs(x - y) <= tolerance for x, y in zip(a, b))
def rgb(h): return tuple(int(h[i:i + 2], 16) for i in (1, 3, 5))


def luminance(p):
    f = lambda v: v / 12.92 if v <= .03928 else ((v + .055) / 1.055) ** 2.4
    return sum(k * f(v / 255) for k, v in zip((.2126, .7152, .0722), p))


def contrast(im, box, dpi):
    """Contrast between the brightest and the typical pixel of an area given in DIPs."""
    px = sorted(im.crop([int(v * dpi) for v in box]).get_flattened_data(), key=luminance)
    return (luminance(px[-1]) + .05) / (luminance(px[len(px) // 2]) + .05)


def automation(hwnd):
    import comtypes.client
    comtypes.client.GetModule('UIAutomationCore.dll')
    from comtypes.gen import UIAutomationClient as U
    root = comtypes.client.CreateObject(U.CUIAutomation, interface=U.IUIAutomation)
    dialog = root.ElementFromHandle(hwnd).FindFirst(U.TreeScope_Children, root.CreatePropertyCondition(U.UIA_NamePropertyId, 'Settings'))
    found = dialog.FindAll(U.TreeScope_Children, root.CreateTrueCondition())
    return U, dialog, [found.GetElement(i) for i in range(found.Length)]


def issue1():
    """Settings: keyboard with visible focus, and names, roles and states for assistive tools."""
    with App(EXE) as a:
        a.size(1100, 760)
        a.key(188, CTRL, wait=.6)
        U, dialog, items = automation(a.hwnd)
        names = [e.CurrentName for e in items]
        for want in ('Appearance', 'Privacy', 'Shortcuts', 'Close settings', 'Window transparency', 'Glass density', 'Reset appearance'):
            assert want in names, (want, names)
        assert all(names) and 'Control' not in names, names
        roles = {e.CurrentName: e.CurrentControlType for e in items}
        assert roles['Glass density'] == U.UIA_SliderControlTypeId and roles['Window transparency'] == U.UIA_CheckBoxControlTypeId
        toggle = next(e for e in items if e.CurrentName == 'Window transparency')
        pattern = toggle.GetCurrentPattern(U.UIA_TogglePatternId).QueryInterface(U.IUIAutomationTogglePattern)
        assert pattern.CurrentToggleState == 1
        focused = lambda: [e.CurrentName for e in items if e.CurrentHasKeyboardFocus]
        a.key(TAB); assert focused() == ['Appearance'], focused()
        a.key(TAB); assert focused() == ['Close settings'], focused()
        for _ in range(10):
            if focused() == ['Window transparency']: break
            a.key(TAB, wait=.12)
        assert focused() == ['Window transparency'], focused()
        a.shot('1-settings-focus')
        a.key(32); assert pattern.CurrentToggleState == 0, 'Space did not toggle'
        a.key(32); assert pattern.CurrentToggleState == 1
        while focused() != ['Glass density']: a.key(TAB, wait=.12)
        before = a.session()['settings']['glass_opacity']
        a.key(RIGHT); a.key(RIGHT)
        assert a.session()['settings']['glass_opacity'] == before + 2
        a.key(TAB, SHIFT); assert focused() != ['Glass density']
        for _ in range(40):
            if focused() == ['Appearance']: break
            a.key(TAB, SHIFT, wait=.08)
        a.key(DOWN); a.key(DOWN); a.shot('1-settings-performance')
        assert 'Hibernate after minimizing' in [e.CurrentName for e in automation(a.hwnd)[2]], 'arrows did not change category'
        light = next(e for e in automation(a.hwnd)[2] if e.CurrentName == 'YouTube light mode')
        mode = light.GetCurrentPattern(U.UIA_TogglePatternId).QueryInterface(U.IUIAutomationTogglePattern)
        assert mode.CurrentToggleState == 0
        mode.Toggle()
        assert a.session()['settings']['youtube_light'] and mode.CurrentToggleState == 1
        mode.Toggle()
        assert not a.session()['settings']['youtube_light']
        a.key(ESC, wait=1); assert a.focus().startswith('Chrome'), a.focus()


def issue2():
    """Clear preset: every label stays readable over a white and a black desktop."""
    import tkinter as tk
    for color in ('white', 'black'):
        back = tk.Tk(); back.overrideredirect(True); back.configure(bg=color)
        back.geometry(f'{u.GetSystemMetrics(0)}x{u.GetSystemMetrics(1)}+0+0'); back.update()
        try:
            for layout in (0, 2):
                with App(EXE, bg_mode=0, transparency=True, glass_opacity=40, tab_layout=layout) as a:
                    a.size(1100, 700)
                    u.SetWindowPos(int(back.frame(), 16), a.hwnd, 0, 0, 0, 0, 0x13)  # right behind GL-browser
                    back.update(); time.sleep(.4); back.update(); im = a.shot(f'2-clear-{color}-{layout}')
                    if layout == 0:
                        for e, y in (('inactive tab', 322), ('new tab', 368)):
                            ratio = contrast(im, (54, y - 10, 130, y + 10), a.dpi)
                            print(f'   {color} {e}: {ratio:.1f}:1')
                            assert ratio >= 4.5, (color, e, ratio)
        finally: back.destroy()


def issue3():
    """Shortcuts fit at the minimum window size (one column, checked visually too)."""
    with App(EXE, tabs=()) as a:
        a.key(ESC); a.size(680, 460)
        a.key(188, CTRL, wait=.5); a.click(100, 235 + 13); a.shot('3-shortcuts-680'); a.key(ESC, wait=.5)
        # Windows must be able to snap GL-browser to a quarter of a 1080p screen and offer its layouts on the maximise button.
        a.size(500, 380); a.shot('3-smallest')
        r = w.RECT(); u.GetWindowRect(a.hwnd, c.byref(r)); d = u.GetDpiForWindow(a.hwnd) / 96
        assert abs(r.right - r.left - 500 * d) < 3 and abs(r.bottom - r.top - 380 * d) < 3
        at = (r.top + int(26 * d)) << 16 | (r.left + int(43 * d))
        assert u.SendMessageW(a.hwnd, 0x84, 0, at) == 9, 'no Snap Layouts on the maximise button'


def issue4():
    """Actions: the matching command wins over a web search."""
    with App(EXE) as a:
        a.key(ord('P'), CTRL, SHIFT); a.type('hibernate'); a.shot('4-actions-hibernate')
        a.key(RET, wait=.6)
        s = a.session(); assert s['sleeping'] and len(s['spaces'][0]['tabs']) == 2, s
        a.key(ord('P'), CTRL, SHIFT); a.type('settings'); a.key(RET, wait=.5)
        assert automation(a.hwnd)[1].CurrentName == 'Settings'
        a.key(ESC, wait=.5)
        a.key(ord('T'), CTRL); a.type(BASE + 'opened'); a.key(RET, wait=1)
        assert len(a.session()['spaces'][0]['tabs']) == 3


def issue5():
    """History keeps the keyboard when opened right after closing the command bar."""
    with App(EXE, recent=('example-one', 'other')) as a:
        a.key(ord('T'), CTRL); a.key(ESC, wait=0); a.key(ord('Y'), CTRL, wait=0)
        a.type('exa', wait=.7); a.type('mple')
        assert a.text() == 'example' and a.focus() == 'Edit', (a.text(), a.focus())
        a.shot('5-history')
        a.key(RET, wait=.8); assert 'example-one' in [t['page']['title'] for t in a.session()['spaces'][0]['tabs']]


def issue6():
    """The downloads popover floats over the live page in the top bar layout."""
    for split in (False, True):
        with App(EXE, tabs=('light1', 'light2'), split=split, tab_layout=2) as a:
            a.size(1100, 700); time.sleep(.6)
            before = [a.pixel(x, 600) for x in (60, 1000)]
            a.click(1100 - 178 + 46, 20)
            im = a.shot(f'6-downloads-split{int(split)}')
            assert [a.pixel(x, 600, im) for x in (60, 1000)] == before == [rgb(WHITE)] * 2, 'page hidden'
            assert max(a.pixel(1000, 100, im)) < 90, 'popover not on top'
            a.key(ESC); assert near(a.pixel(1000, 140), rgb(WHITE)), 'popover did not close'


def issue7():
    """Growing a transparent window leaves nothing of the old size behind."""
    with App(EXE, tabs=('dark1',), bg_mode=0, transparency=True, tab_layout=2) as a:
        a.size(680, 460)
        for width, height in ((900, 520), (1100, 640), (1300, 770)): a.size(width, height, .15)
        a.key(ord('2'), CTRL, wait=.9); im = a.shot('7-grown-empty')
        inside, outside = a.pixel(300, 300, im), a.pixel(1100, 700, im)
        assert near(inside, outside, 24), (inside, outside)


def issue8():
    """Find highlights stay readable on light and dark pages."""
    with App(EXE) as a:
        for page in ('dark1', 'light2'):
            a.key(ord('F'), CTRL); a.type('needle', wait=.7); im = a.shot(f'8-find-{page}')
            colors = im.crop([int(v * a.dpi) for v in (260, 60, 560, 420)]).getcolors(1 << 24)
            marks = [p for n, p in colors if n > 200 and max(p) - min(p) > 90]
            assert marks and max(map(luminance, marks)) > .3, (page, marks)
            a.key(RET); a.key(RET, SHIFT); a.key(ESC); assert a.focus().startswith('Chrome')
            a.key(TAB, CTRL, wait=1)


def issue9():
    """The command bar keeps text and caret across minimise/restore and app switches."""
    with App(EXE) as a:
        a.key(ord('T'), CTRL); a.type('Prueba Snap 1234')
        u.ShowWindow(a.hwnd, 6); time.sleep(.5); u.ShowWindow(a.hwnd, 9); time.sleep(.6)
        a.key(END); a.type('56'); assert a.text() == 'Prueba Snap 123456', a.text()
        u.SetForegroundWindow(u.FindWindowW('Shell_TrayWnd', None)); time.sleep(.4)
        a.foreground(); time.sleep(.3)
        a.key(END); a.type('78'); assert a.text() == 'Prueba Snap 12345678', a.text()
        r = w.RECT(); u.GetWindowRect(a.hwnd, c.byref(r)); width, height = (r.right - r.left) / a.dpi, (r.bottom - r.top) / a.dpi
        a.click(width / 2 - 200, height / 2 - (72 + 58) / 2 + 31)
        a.type('9'); assert '9' in a.text(), a.text()


def issue10():
    """Rename space only shows up when it matches."""
    with App(EXE) as a:
        a.key(ord('P'), CTRL, SHIFT); a.type('zzzzqa'); im = a.shot('10-no-match'); a.key(ESC, wait=.5)
        a.key(ord('P'), CTRL, SHIFT); a.type('rename'); a.shot('10-rename'); a.key(RET, wait=.4)
        assert a.text() == 'Personal', a.text()
        a.type('Casa'); a.key(RET); assert a.session()['spaces'][0]['name'] == 'Casa'


if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('exe', nargs='?', default=str(pathlib.Path(__file__).with_name('GL-browser.exe')))
    p.add_argument('--shots', type=pathlib.Path)
    p.add_argument('--only', default='')
    args = p.parse_args()
    EXE, SHOTS = str(pathlib.Path(args.exe).resolve()), args.shots
    if SHOTS: SHOTS.mkdir(parents=True, exist_ok=True)
    failed = 0
    for n in [int(x) for x in args.only.split(',') if x] or range(1, 11):
        start = time.time()
        try: globals()[f'issue{n}'](); state = 'ok  '
        except Exception as e: failed += 1; state = 'FAIL'; print(f'   {type(e).__name__}: {e}')
        print(f'{state} #{n} {globals()[f"issue{n}"].__doc__.splitlines()[0]} ({time.time() - start:.1f}s)', flush=True)
    raise SystemExit(failed)
