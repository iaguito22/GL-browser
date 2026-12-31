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


def child(pid):
    h = 0
    while h := u.FindWindowExW(0, h, 'GLBrowser', None):
        found = ctypes.c_ulong()
        u.GetWindowThreadProcessId(h, ctypes.byref(found))
        if found.value == pid and u.IsWindowVisible(h):
            return h


@contextmanager
def another(a):
    b = copy.copy(a)
    p = subprocess.Popen([exe], env=dict(os.environ, GL_LANG='en', GL_HOME=a.home.name))
    try:
        b.hwnd = until(lambda: child(p.pid))
        assert b.hwnd, p.poll()
        yield b
    finally:
        if b.hwnd:
            u.PostMessageW(b.hwnd, 16, 0, 0)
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
            b.key(TAB, CTRL)
            assert until(lambda: visible(a) and visible(b) and b.title().startswith('two'))
            b.key(TAB, CTRL)
            assert until(lambda: visible(b) and not visible(a) and b.title().startswith('one'))
            a.key(TAB, CTRL)
            assert until(lambda: visible(a) and a.title().startswith('two') and visible(b))
            b.key(ord('D'), CTRL)
            a.key(ord('W'), CTRL)
            assert until(lambda: a.title().startswith('one') and not visible(a))
            a.key(ord('H'), CTRL)
            assert until(lambda: visible(a) and not visible(b))
        state = a.session()
        assert len(state['spaces'][0]['tabs']) == 1
        assert state['favorites'][-1]['url'] == t.BASE + 'one'
        print('ok  independent windows, exclusive ownership, shared close and favorite', flush=True)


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
        v.onloadedmetadata=()=>{
          if(!localStorage.played){localStorage.played=1; v.currentTime=20; document.onkeydown=()=>v.play()}
          setInterval(()=>document.title='video '+(v.paused?'paused':'playing')+' '+Math.round(v.currentTime),250)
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
        with another(a) as b:
            b.key(ord('H'), CTRL)
            assert until(lambda: visible(b) and not visible(a) and playing(b)), b.title()
            time.sleep(1)
            assert playing(b), b.title()
            print('ok  video continued in second window at', b.title(), flush=True)


if __name__ == '__main__':
    check()
    persistence()
    if len(sys.argv) > 1:
        video(sys.argv[1])
