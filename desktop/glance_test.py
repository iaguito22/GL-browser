"""Desktop regression checks using the isolated local pages and profiles in issues_test."""
import argparse
import pathlib
import time

import issues_test as t
from issues_test import App, CTRL, ESC, RET, SHIFT, TAB, u


DETAIL = t.BASE.replace("127.0.0.1", "localhost") + "detail"


def page(self):
    name = self.path.strip('/')
    target = "/detail" if name == "internal" else DETAIL
    link = f'<a href="{target}">Read detail</a>'
    if name == 'menu':
        link = f'<nav>{link}</nav>'
    data = (f'<!doctype html><meta charset=utf-8><title>{name}</title>'
            '<style>body{margin:60px;font:18px Segoe UI;background:#f4eee6}</style>'
            f'<h1>{name}</h1>{link}<p>local test</p>').encode()
    self.send_response(200)
    self.send_header('Content-type', 'text/html')
    self.send_header('Content-Length', str(len(data)))
    self.end_headers()
    self.wfile.write(data)


def drag(a, x, y, to_x, to_y, shot):
    a.hover(x, y)
    u.PostMessageW(a.hwnd, 513, 1, a._mouse(x, y))
    for step in range(1, 11):
        u.PostMessageW(a.hwnd, 512, 1, a._mouse(x + (to_x-x)*step/10, y + (to_y-y)*step/10))
        time.sleep(.025)
    time.sleep(.25)
    if t.SHOTS:
        a.shot(shot)
    u.PostMessageW(a.hwnd, 514, 0, a._mouse(to_x, to_y))
    time.sleep(.45)


def tabs(a):
    return a.session()['spaces'][0]['tabs']


def check(exe):
    opts = dict(tab_layout=2, tab_dock=False, bg_mode=1, bg_colors=['#134F53', '#A55237'])
    with App(exe, tabs=('origin', 'second', 'third'), **opts) as a:
        a.size(1200, 740)
        a.key(TAB)
        a.key(RET, wait=.85)
        a.shot('glance')
        assert tabs(a)[0]['glance'] == DETAIL
        assert a.title().startswith('origin')
        a.key(TAB, CTRL)
        assert a.title().startswith('second')
        a.key(TAB, CTRL, SHIFT, wait=.6)
        a.shot('glance-return')
        a.key(ESC)
        assert not tabs(a)[0]['glance']
        drag(a, 300, 20, 800, 20, 'drag')
        assert [p['id'] for p in tabs(a)] == [2, 3, 1]
        a.click(804, 20)
        assert [p['id'] for p in tabs(a)] == [2, 3]
        a.key(188, CTRL, wait=.55)
        a.shot('appearance')
        drag(a, 768, 118, 900, 260, 'color')
        pts = a.session()['settings']['bg_points']
        assert len(pts) == 4 and 250 < pts[0] < 450 and 500 < pts[1] < 700, pts
        a.click(86, 188)
        a.shot('performance')
        a.click(1160, 247)
        assert a.session()['settings']['keep_tabs'] == 3
        a.click(540, 420)
        assert a.title().startswith('Settings')
        print('ok  Glance, horizontal reorder, active close, gradient points and performance', flush=True)
    with App(exe, tabs=('home', 'other'), **opts) as a:
        a.size(1200, 740)
        a.key(ord('D'), CTRL, wait=.6)
        assert tabs(a)[0]['favorite'] == t.BASE + 'home'
        a.key(TAB, CTRL)
        a.click(220, 20)
        a.shot('favorite')
        assert len(tabs(a)) == 2 and a.title().startswith('home')
        a.key(TAB)
        a.key(RET, wait=.7)
        a.click(76, 131)
        assert len(tabs(a)) == 3 and a.title().startswith('detail')
        assert not tabs(a)[0]['glance']
        print('ok  favorite reuse and expand', flush=True)
    with App(exe, tabs=('one', 'two', 'three'), tab_layout=2, tab_dock=True) as a:
        a.size(1200, 740)
        a.key(TAB)
        a.key(121, SHIFT, wait=.5)  # keyboard context menu on an anchor
        a.shot('link-menu')
        a.key(40)
        a.key(RET, wait=.7)
        assert tabs(a)[0]['glance'] == DETAIL
        a.key(TAB, CTRL, wait=.6)
        a.key(TAB)
        a.key(RET, wait=.7)
        assert all(p['glance'] == DETAIL for p in tabs(a)[:2])
        a.key(ESC)
        a.key(TAB, CTRL, SHIFT, wait=.7)
        a.shot('restored-glance')
        assert [p['glance'] for p in tabs(a)] == [DETAIL, '', '']
        a.key(ESC)
        drag(a, 520, 20, 765, 20, 'dock-drag')
        assert [p['id'] for p in tabs(a)] == [2, 3, 1]
        a.click(738, 20)
        assert [p['id'] for p in tabs(a)] == [2, 3]
        print('ok  link menu, independent overlays and dock reorder', flush=True)
    with App(exe, tabs=('internal',)) as a:
        a.key(TAB)
        a.key(RET, wait=.85)
        assert a.title().startswith('detail') and not tabs(a)[0]['glance']
        print('ok  internal link stays in the tab', flush=True)
    with App(exe, tabs=('menu',)) as a:
        a.key(TAB)
        a.key(RET, wait=.85)
        assert a.title().startswith('detail') and not tabs(a)[0]['glance']
        print('ok  menu navigation stays in the tab', flush=True)
    with App(exe, tabs=('home',), glance_links=False) as a:
        a.key(TAB)
        a.key(RET, wait=.7)
        assert a.title().startswith('detail') and not tabs(a)[0]['glance']
        print('ok  normal navigation when Glance is disabled', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', nargs='?', default='GL-browser.exe')
    parser.add_argument('--shots', type=pathlib.Path)
    args = parser.parse_args()
    t.SHOTS = args.shots
    if t.SHOTS:
        t.SHOTS.mkdir(parents=True, exist_ok=True)
    t.Pages.do_GET = page
    check(str(pathlib.Path(args.exe).resolve()))
