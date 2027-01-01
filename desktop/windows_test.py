"""Run against isolated profiles. Optional argument is a local video of at least 30 seconds."""
import copy
import ctypes
import os
import pathlib
import subprocess
import sys
import time
from contextlib import contextmanager

import issues_test as t
from issues_test import App, CTRL, TAB, u, until

exe = str(pathlib.Path(__file__).with_name('GL-browser.exe'))


def child(pid, exclude=0):
    h = 0
    while h := u.FindWindowExW(0, h, 'GLBrowser', None):
        found = ctypes.c_ulong()
        u.GetWindowThreadProcessId(h, ctypes.byref(found))
        if h != exclude and found.value == pid and u.IsWindowVisible(h):
            return h


def windows_of(pid):
    out, h = [], 0
    while h := u.FindWindowExW(0, h, 'GLBrowser', None):
        found = ctypes.c_ulong()
        u.GetWindowThreadProcessId(h, ctypes.byref(found))
        if found.value == pid and u.IsWindowVisible(h):
            out.append(h)
    return out


@contextmanager
def another(a):
    b = copy.copy(a)
    b.hwnd = 0
    p = subprocess.Popen([exe], env=dict(os.environ, GL_LANG='en', GL_HOME=a.home.name))
    try:
        b.hwnd = until(lambda: child(p.pid) or child(a.process.pid, a.hwnd))
        assert b.hwnd, p.poll()
        yield b
    finally:
        if b.hwnd:
            u.PostMessageW(b.hwnd, 16, 0, 0)
            assert until(lambda: not u.IsWindow(b.hwnd))
        try:
            assert p.wait(6) == 0
        except subprocess.TimeoutExpired:
            p.kill()
            raise


def visible(a):
    h = 0
    while h := u.FindWindowExW(a.hwnd, h, 'Static', None):
        if u.IsWindowVisible(h):
            return True
    return False


def check():
    with App(exe, tabs=('one', 'two')) as a:
        with another(a) as b:
            assert visible(a) and not visible(b)
            # Switching windows hands the live tab over on its own, both ways.
            b.foreground()
            assert until(lambda: visible(b) and not visible(a) and b.title().startswith('one')), b.title()
            a.foreground()
            assert until(lambda: visible(a) and not visible(b) and a.title().startswith('one')), a.title()
            # B switches to tab 'two' -> each window keeps its own tab.
            b.foreground()
            assert until(lambda: visible(b) and not visible(a) and b.title().startswith('one')), b.title()
            b.key(TAB, CTRL)
            assert until(lambda: visible(b) and b.title().startswith('two')), b.title()
            a.foreground()
            assert until(lambda: visible(a) and a.title().startswith('one') and visible(b)), (a.title(), b.title())
            # Ctrl+Tab in B claims 'one' from A; focusing A brings it back again.
            b.key(TAB, CTRL)
            assert until(lambda: visible(b) and not visible(a) and b.title().startswith('one')), b.title()
            a.foreground()
            assert until(lambda: visible(a) and not visible(b) and a.title().startswith('one')), a.title()
            b.foreground()
            assert until(lambda: visible(b) and not visible(a) and b.title().startswith('one')), b.title()
            # Favorite 'one' in B, then close it in A: both see the shared change.
            b.key(ord('D'), CTRL)
            a.key(ord('W'), CTRL)
            assert until(lambda: a.title().startswith('two') and visible(a) and not visible(b)), a.title()
            # Ctrl+H still sleeps an owned tab and wakes it again.
            a.key(ord('H'), CTRL)
            assert until(lambda: not visible(a))
            a.key(ord('H'), CTRL)
            assert until(lambda: visible(a) and a.title().startswith('two'))
        state = a.session()
        assert len(state['spaces'][0]['tabs']) == 1
        assert state['favorites'][-1]['url'] == t.BASE + 'one'
        print('ok  independent windows, automatic handoff, exclusive ownership, shared close and favorite', flush=True)


def persistence():
    import json
    def toggle(app, label):
        U, _, items = t.automation(app.hwnd)
        e = next(e for e in items if e.CurrentName == label)
        pattern = e.GetCurrentPattern(U.UIA_TogglePatternId).QueryInterface(U.IUIAutomationTogglePattern)
        pattern.Toggle()
        time.sleep(.25)

    with App(exe, tabs=('one', 'two')) as a:
        a.click(151, 68)
        a.key(188, CTRL, wait=.6)
        toggle(a, 'Subpixel text on web pages')
        u.PostMessageW(a.hwnd, 16, 0, 0)
        assert a.process.wait(6) == 0
        with another(a) as b:
            assert until(lambda: b.title().startswith('Settings')), b.title()
            state = b.session()
            assert state['settings']['subpixel_text']
            assert len(state['spaces'][0]['tabs']) == 3
            assert state['favorites'][-1]['url'] == t.BASE + 'one'
            toggle(b, 'Restore tabs on startup')
        for path in (a.path, a.path.with_suffix('.json.bak')):
            saved = json.loads(path.read_text('utf-8'))
            assert saved['settings']['subpixel_text'] and not saved['settings']['restore_tabs']
            assert not saved['spaces'][0]['tabs'] and saved['favorites'] == state['favorites']
        with another(a) as b:
            assert until(lambda: b.title() == 'GL-browser')
            assert not visible(b)
        print('ok  settings open across restart, opt out and preserve favorites', flush=True)


def default_folder():
    with App(exe, tabs=('one',)) as a:
        a.foreground()
        a.size(800, 600)

        def right_click(y):
            u.PostMessageW(a.hwnd, 0x205, 0, a._mouse(47, y))
            time.sleep(.4)

        right_click(318)
        a.click(110, 329, wait=1)  # Pin tab
        assert a.session()['spaces'][0]['tabs'][0]['pinned']
        right_click(237)
        a.click(110, 293, wait=1)  # Delete Folder
        saved = a.session()['spaces'][0]
        assert saved['ungroup_pinned'] and saved['tabs'][0]['pinned']
        assert len(saved['tabs']) == 1 and not saved['folded']
        print('ok  ungrouped default folder and retained pinned tab', flush=True)


def video(path):
    data = pathlib.Path(path).read_bytes()
    def page(self):
        if self.path == '/clip':
            start = int((self.headers.get('Range') or 'bytes=0-')[6:].split('-')[0])
            self.send_response(206)
            self.send_header('Content-type', 'video/webm')
            self.send_header('Content-Length', str(len(data)-start))
            self.send_header('Accept-Ranges', 'bytes')
            self.send_header('Content-Range', f'bytes {start}-{len(data)-1}/{len(data)}')
            self.end_headers()
            self.wfile.write(data[start:])
            return
        body = b"""<title>video</title><video src=/clip></video><script>
        const v=document.querySelector('video');
        const token=Math.random().toString(36).slice(2);
        v.onloadedmetadata=()=>{
          if(!localStorage.played){localStorage.played=1; v.currentTime=20; document.onkeydown=()=>{v.volume=.35;v.play()}}
          setInterval(()=>document.title='video '+(v.paused?'paused':'playing')+' '+Math.round(v.currentTime)+' '+token+' '+v.volume,250)
        }</script>"""
        self.send_response(200)
        self.send_header('Content-type', 'text/html')
        self.end_headers()
        self.wfile.write(body)
    t.Pages.do_GET = page
    def playing(a):
        name = a.title().split()
        return name[:2] == ['video', 'playing'] and int(name[2]) >= 20
    with App(exe, tabs=('video',)) as a:
        assert until(lambda: a.title().startswith('video paused 20')), a.title()
        a.key(32)  # user starts playback in the original window
        assert until(lambda: playing(a)), a.title()
        token = a.title().split()[3:5]
        assert len(token) == 2 and token[1] == '0.35'
        start = int(a.title().split()[2])
        with another(a) as b:
            # Opening a window while the video plays hands the live view over without a click.
            assert until(lambda: visible(b) and not visible(a) and playing(b)), b.title()
            time.sleep(1)
            assert playing(b), b.title()
            assert b.title().split()[3:5] == token, b.title()
            a.foreground()
            assert until(lambda: visible(a) and not visible(b) and playing(a))
            time.sleep(.6)
            assert a.title().split()[3:5] == token, a.title()
            assert int(a.title().split()[2]) > start
        # The second window must be able to outlive the one that created the page.
        existing = set()
        h = 0
        while h := u.FindWindowExW(0, h, 'GLBrowser', None):
            existing.add(h)
        a.key(ord('N'), CTRL)
        other = copy.copy(a)
        other.hwnd = until(lambda: next((h for h in windows_of(a.process.pid) if h not in existing), 0))
        assert other.hwnd
        try:
            assert until(lambda: visible(other) and not visible(a) and playing(other)), other.title()
            u.PostMessageW(a.hwnd, 16, 0, 0)
            assert until(lambda: not u.IsWindow(a.hwnd))
            t0 = int(other.title().split()[2])
            assert until(lambda: playing(other) and int(other.title().split()[2]) > t0)
            assert other.title().split()[3:5] == token, other.title()
            print('ok  live document, volume, return and source close', flush=True)
        finally:
            u.PostMessageW(other.hwnd, 16, 0, 0)


if __name__ == '__main__':
    check()
    persistence()
    default_folder()
    if len(sys.argv) > 1:
        video(sys.argv[1])
