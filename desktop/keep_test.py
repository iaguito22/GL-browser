"""Tabs that feel as if they never closed: sleeping, waking and reopening. Uses real keys, so keep hands off.

usage: python keep_test.py [GL-browser.exe] [--video FILE.webm] [--shots DIR] [--only music,history]
"""
import argparse, json, os, pathlib, sys, threading, time
from urllib.parse import unquote

os.environ['WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS'] = '--autoplay-policy=no-user-gesture-required'
import psutil
import issues_test as t
from issues_test import App, CTRL, SHIFT, ALT, TAB, LEFT, RIGHT, u, until

args = argparse.ArgumentParser(description=__doc__)
args.add_argument('exe', nargs='?', default='GL-browser.exe')
args.add_argument('--video', type=pathlib.Path)
args.add_argument('--shots', type=pathlib.Path)
args.add_argument('--only', default='')
args = args.parse_args()
t.EXE, t.SHOTS = str(pathlib.Path(args.exe).resolve()), args.shots
if args.shots: args.shots.mkdir(parents=True, exist_ok=True)
VIDEO = args.video.read_bytes() if args.video else b''
last = {}  # what each page last said about itself
PAGE = """<!doctype html><meta charset=utf-8><title>NAME</title><style>body{margin:0;height:4000px;
background:linear-gradient(#246,#a53 50%,#284);color:#fff;font:20px Segoe UI}#in{height:200px;overflow:auto;width:80%;
margin:auto;position:fixed;top:calc(50% - 100px);left:10%;background:#0008}#in p{height:900px}</style>
<h1>NAME</h1><input id=text name=text><input type=password id=pass><input type=checkbox id=tick><a id=go href="/other">go</a>
INNER<script>
const id=Math.random(),name='NAME',$=i=>document.getElementById(i),v=document.querySelector('video');let n=0;
if(!localStorage['seen'+name]){localStorage['seen'+name]=1;setTimeout(()=>{if(name=='form'){scrollTo(0,900);text.value='hola ñ "q"';
pass.value='secret';tick.checked=true;$('in').scrollTop=333;v.currentTime=30}},300)}
if(name=='music'){v.volume=.02;v.loop=true;v.play()}
setInterval(()=>fetch('/say/'+name+'?'+encodeURIComponent(JSON.stringify({id,n:++n,y:scrollY,text:text.value,pass:pass.value,
tick:tick.checked,inner:$('in')?.scrollTop,video:v?.currentTime,paused:v?.paused}))),150)</script>"""


# Stop the second response while the saved pixels are visible.
reloading, release = threading.Event(), threading.Event()
PIXELS = b"""<!doctype html><title>pixels</title>
<body style="margin:0;background:white"><canvas width="600" height="100"></canvas>
<script>
const v=document.querySelector('canvas'), ctx=v.getContext('2d');
v.style.width=600/devicePixelRatio+'px';v.style.height=100/devicePixelRatio+'px';
for(let x=0;x<600;x++){ctx.fillStyle=x%2?'#e71c1c':'#1671fd';ctx.fillRect(x,0,1,100)}
fetch('/say/pixels?'+encodeURIComponent(JSON.stringify({id:Math.random()})))
</script>"""


def do_GET(self):
    path, _, query = self.path.partition('?')
    name = path.strip('/')
    if name.startswith('say/'):
        last[name[4:]] = dict(json.loads(unquote(query)), at=time.time())
        self.send_response(204); self.end_headers(); return
    if name == 'pixels':
        if 'pixels' in last:
            reloading.set()
            release.wait(3)
        self.send_response(200)
        self.send_header('Cache-Control', 'no-store')
        self.send_header('Content-type', 'text/html')
        self.end_headers()
        self.wfile.write(PIXELS)
        return
    if name == 'v.webm':
        start = int((self.headers.get('Range') or 'bytes=0-')[6:].split('-')[0])
        self.send_response(206)
        for k, v in (('Content-Type', 'video/webm'), ('Accept-Ranges', 'bytes'), ('Content-Length', len(VIDEO) - start),
                     ('Content-Range', f'bytes {start}-{len(VIDEO) - 1}/{len(VIDEO)}')): self.send_header(k, str(v))
        self.end_headers()
        try: self.wfile.write(VIDEO[start:])
        except OSError: pass
        return
    inner = '<div id=in><p>a<p>b</div><video src=/v.webm width=320></video>' if name in ('form', 'music') else ''
    body = PAGE.replace('NAME', name).replace('INNER', inner).encode()
    self.send_response(200)
    self.send_header('Content-Type', 'text/html'); self.send_header('Content-Length', str(len(body)))
    self.end_headers(); self.wfile.write(body)


t.Pages.do_GET = do_GET


def alive(name): return time.time() - last.get(name, {}).get('at', 0) < .6
def forward(a): a.key(TAB, CTRL, wait=1.3)
def back(a, wait=1.3): a.key(TAB, CTRL, SHIFT, wait=wait)


def ram(a, label):
    kids = psutil.Process(a.process.pid).children(recursive=True)
    if os.getenv('RAM'): print([(k.cmdline()[1][:26] if len(k.cmdline()) > 1 else '', k.memory_info().private >> 20, k.memory_info().rss >> 20) for k in kids])
    print(f'  {label}: pages {sum(k.memory_info().private for k in kids) >> 20} MiB private, '
          f'{sum(k.memory_info().rss for k in kids) >> 20} resident, {len(kids)} processes; '
          f'window {psutil.Process(a.process.pid).memory_info().private >> 20} MiB', flush=True)


def check_form(p, reopened):
    want = dict(y=900, text='hola ñ "q"', tick=True, inner=333, paused=True)
    if not reopened: want['pass'] = 'secret'
    got = {k: p.get(k) for k in want} | dict(inner=round(p['inner']))
    assert got == want, got
    assert not reopened or p['pass'] == '', 'a password was kept'
    assert not VIDEO or abs(p['video'] - 30) < .6, p['video']


def sleep_and_reopen():
    with App(t.EXE, tabs=('form', 'b', 'c')) as a:
        until(lambda: last.get('form', {}).get('inner') == 333)
        first = last['form']['id']; ram(a, 'one tab')
        forward(a); ram(a, 'just left')
        until(lambda: not alive('form'), 9)
        assert not alive('form'), 'the page left never slept'
        time.sleep(float(os.getenv('REST', 0))); ram(a, 'one more asleep')
        at = time.time(); back(a, .0)
        until(lambda: alive('form')); print(f'  awake after {(time.time() - at) * 1000:.0f} ms')
        time.sleep(.4); assert last['form']['id'] == first, 'it was loaded again'
        check_form(last['form'], False)
        forward(a); time.sleep(.5); forward(a); time.sleep(2.5); ram(a, 'third tab')
        a.key(TAB, CTRL, wait=.12); a.shot('cover')
        until(lambda: last['form']['id'] != first and last['form'].get('inner') == 333)
        assert last['form']['id'] != first, 'it should have been closed'
        time.sleep(1.2); a.shot('reopened'); check_form(last['form'], True)


def snapshot_quality():
    reloading.clear()
    release.clear()
    with App(t.EXE, tabs=('pixels', 'b'), keep_tabs=0, tab_layout=0, sidebar_auto_reveal=False) as a:
        a.size(1120, 700)
        first = until(lambda: last.get('pixels', {}).get('id'))
        im = a.shot()
        # Find a native 1 px test pattern without assuming a sidebar width or screen scale.
        stripe = bytes((22, 113, 253, 231, 28, 28)) * 240
        start = im.tobytes().find(stripe)
        assert start >= 0, 'live page lost the 1 px stripes'
        y, x = divmod(start // 3, im.width)
        region = (x, y + 20, x + 480, y + 60)
        expected = im.crop(region).tobytes()
        a.key(TAB, CTRL, wait=2.2)  # let TIMER_KEEP evict the first tab
        try:
            a.key(TAB, CTRL, wait=.1)
            assert reloading.wait(2), 'tab was not reopened'
            time.sleep(.15)
            assert a.shot('stripes-cover').crop(region).tobytes() == expected, 'snapshot lost pixel detail'
        finally:
            release.set()
        until(lambda: last['pixels']['id'] != first)
        time.sleep(.9)
        assert a.shot('stripes-live').crop(region).tobytes() == expected, 'restored page lost pixel detail'


def history():
    with App(t.EXE, tabs=('form', 'b', 'c')) as a:
        a.key(76, CTRL); a.type(t.BASE + 'two'); a.key(13, wait=1)
        until(lambda: alive('two')); forward(a); forward(a); time.sleep(2.5); forward(a)
        until(lambda: alive('two'))
        a.key(LEFT, ALT, wait=1); until(lambda: alive('form')); assert alive('form'), 'back is lost'
        a.key(RIGHT, ALT, wait=1); until(lambda: alive('two')); assert alive('two') and not alive('form'), 'forward is lost'


def music():
    with App(t.EXE, tabs=('music', 'b', 'c', 'd'), hibernate_secs=2) as a:
        until(lambda: alive('music') and last['music']['video'] > .5); first = last['music']['id']
        for _ in range(3): forward(a)
        time.sleep(4); a.shot('music')
        assert alive('music') and last['music']['id'] == first and not last['music']['paused'], 'the music stopped'
        ram(a, 'music behind')
        u.ShowWindow(a.hwnd, 6); time.sleep(5); assert alive('music'), 'minimising stopped the music'
        u.ShowWindow(a.hwnd, 9); time.sleep(1); a.foreground()
        forward(a); assert last['music']['id'] == first
        a.key(87, CTRL, wait=1.5); assert not alive('music'), 'closing the tab left it playing'


def hibernate():
    with App(t.EXE, tabs=('form', 'b'), hibernate_secs=2) as a:
        until(lambda: last.get('form', {}).get('inner') == 333); time.sleep(.5); first = last['form']['id']
        u.ShowWindow(a.hwnd, 6)
        assert until(lambda: not psutil.Process(a.process.pid).children(), 9), 'it did not close the pages'
        ram(a, 'asleep')
        u.ShowWindow(a.hwnd, 9); time.sleep(.35); a.shot('wake')
        until(lambda: last['form']['id'] != first and last['form'].get('inner') == 333); time.sleep(1.2)
        check_form(last['form'], True)


failed = 0
for test in (sleep_and_reopen, snapshot_quality, history, music, hibernate):
    if args.only and test.__name__ not in args.only: continue
    last.clear()
    try: test(); print('ok ', test.__name__, flush=True)
    except AssertionError as e: failed += 1; print('FAIL', test.__name__, e, flush=True)
sys.exit(failed)
