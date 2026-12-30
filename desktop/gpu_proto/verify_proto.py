"""Verify Direct2D+DComp prototype alpha glass + child HWND z-order + benchmark live Lumen.exe WM_PAINT."""
import ctypes as c
from ctypes import wintypes as w
import math
import os
import subprocess
import sys
import tempfile
import threading
import time
import tkinter as tk
from pathlib import Path

from PIL import ImageGrab

DESKTOP = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(DESKTOP))
from smoke import Fixture, ThreadingHTTPServer, exe as lumen_exe, u  # noqa: E402

PROTO_EXE = str(Path(__file__).resolve().parent / "d2d_bench.exe")
OUT_DIR = Path(__file__).resolve().parent / "captures"
OUT_DIR.mkdir(exist_ok=True)


def set_dpi():
    u.SetThreadDpiAwarenessContext(c.c_void_p(-4))


def proc_mem_mib(pid):
    class PMC(c.Structure):
        _fields_ = [
            ("cb", w.DWORD),
            ("PageFaultCount", w.DWORD),
            ("PeakWorkingSetSize", c.c_size_t),
            ("WorkingSetSize", c.c_size_t),
            ("QuotaPeakPagedPoolUsage", c.c_size_t),
            ("QuotaPagedPoolUsage", c.c_size_t),
            ("QuotaPeakNonPagedPoolUsage", c.c_size_t),
            ("QuotaNonPagedPoolUsage", c.c_size_t),
            ("PagefileUsage", c.c_size_t),
            ("PeakPagefileUsage", c.c_size_t),
            ("PrivateUsage", c.c_size_t),
        ]
    k = c.windll.kernel32
    ps = c.windll.psapi
    h = k.OpenProcess(0x0400 | 0x0010, False, pid)
    if not h:
        return (0.0, 0.0)
    try:
        pmc = PMC()
        pmc.cb = c.sizeof(pmc)
        if ps.GetProcessMemoryInfo(h, c.byref(pmc), pmc.cb):
            return (pmc.PrivateUsage / (1024 * 1024), pmc.WorkingSetSize / (1024 * 1024))
        return (0.0, 0.0)
    finally:
        k.CloseHandle(h)


def settle(bg, seconds):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        bg.update()
        time.sleep(0.015)


def capture_hwnd(bg, hwnd, name, color):
    bg.configure(bg=color)
    settle(bg, 0.7)
    u.SetForegroundWindow(hwnd)
    settle(bg, 0.2)
    bounds = w.RECT()
    u.GetWindowRect(hwnd, c.byref(bounds))
    frame = ImageGrab.grab((bounds.left, bounds.top, bounds.right, bounds.bottom))
    frame.save(OUT_DIR / f"{name}.png")
    return frame


def verify_d2d_glass():
    print("=== D2D1 + DComp Alpha Glass & Z-Order Visual Check ===")
    bg = tk.Tk()
    bg.overrideredirect(True)
    bg.geometry(f"{u.GetSystemMetrics(0)}x{u.GetSystemMetrics(1)}+0+0")
    bg.configure(bg="#b35b32")
    bg.update()

    try:
        # 1. Empty card + Command Bar modal (verify sidebar, card, AND modal tint!)
        proc = subprocess.Popen([PROTO_EXE, "--hold-ms", "6000"])
        settle(bg, 0.9)
        hwnd = u.FindWindowW("LumenGpuProto", None)
        assert hwnd, "LumenGpuProto window not found"
        warm = capture_hwnd(bg, hwnd, "d2d-warm", "#b35b32")
        cool = capture_hwnd(bg, hwnd, "d2d-cool", "#226baa")
        proc.wait(10)

        col = round(60 * 1.25)
        y = int(warm.height * 0.76)
        edge = (col, y)
        center = (int(warm.width * 0.9), y)
        cx = warm.width // 2
        m_input = (cx, int(warm.height * 0.32))
        m_body = (cx, int(warm.height * 0.66))

        sa, sb = warm.getpixel(edge), cool.getpixel(edge)
        wc, cc = warm.getpixel(center), cool.getpixel(center)
        wi, ci = warm.getpixel(m_input), cool.getpixel(m_input)
        wb, cb = warm.getpixel(m_body), cool.getpixel(m_body)
        print(f"  Sidebar:   warm={sa} cool={sb}  dR={sa[0]-sb[0]} dB={sb[2]-sa[2]}")
        print(f"  Card:      warm={wc} cool={cc}  dR={wc[0]-cc[0]} dB={cc[2]-wc[2]}")
        print(f"  CmdInput:  warm={wi} cool={ci}  dR={wi[0]-ci[0]} dB={ci[2]-wi[2]}")
        print(f"  CmdBody:   warm={wb} cool={cb}  dR={wb[0]-cb[0]} dB={cb[2]-wb[2]}")

        assert sa[0] - sb[0] > 15 and sb[2] - sa[2] > 15, "sidebar glass FAILED"
        assert wc[0] - cc[0] > 5 and cc[2] - wc[2] > 5, "card glass FAILED"
        assert wi[0] - ci[0] > 2 and ci[2] - wi[2] > 2, "cmdbar input glass FAILED"
        assert wb[0] - cb[0] > 2 and cb[2] - wb[2] > 2, "cmdbar body glass FAILED"
        print("  -> Glass alpha checks: PASS")

        # 2. Child STATIC HWND z-order check (--child --no-modal) simulating WebView2 panel!
        proc2 = subprocess.Popen([PROTO_EXE, "--child", "--no-modal", "--hold-ms", "6000"])
        settle(bg, 0.9)
        hwnd2 = u.FindWindowW("LumenGpuProto", None)
        assert hwnd2, "LumenGpuProto child window not found"
        warm2 = capture_hwnd(bg, hwnd2, "d2d-child-warm", "#b35b32")
        cool2 = capture_hwnd(bg, hwnd2, "d2d-child-cool", "#226baa")
        proc2.wait(10)

        sa2, sb2 = warm2.getpixel(edge), cool2.getpixel(edge)
        cp1, cp2 = warm2.getpixel(center), cool2.getpixel(center)
        print(f"  With child panel -> Sidebar: warm={sa2} cool={sb2}  dR={sa2[0]-sb2[0]} dB={sb2[2]-sa2[2]}")
        print(f"  With child panel -> Panel:   warm={cp1} cool={cp2}  (expected (60,119,127))")
        assert sa2[0] - sb2[0] > 15 and sb2[2] - sa2[2] > 15, "sidebar glass w/ child FAILED"
        assert cp1 == (60, 119, 127) and cp2 == (60, 119, 127), f"child panel z-order FAILED: {cp1} vs {cp2}"
        print("  -> Child HWND topmost=FALSE z-order check: PASS")
    finally:
        bg.destroy()


def bench_live_lumen_paint():
    print("\n=== Live Lumen.exe (GDI+) WM_PAINT & RAM Benchmark ===")
    assert not u.FindWindowW("LumenBrowser", None), "Close existing LumenBrowser first"
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as home, \
            ThreadingHTTPServer(("127.0.0.1", 0), Fixture) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        proc = subprocess.Popen([lumen_exe], env=dict(os.environ, LUMEN_HOME=home))
        time.sleep(1.5)
        hwnd = u.FindWindowW("LumenBrowser", None)
        try:
            assert hwnd, "LumenBrowser window not found"
            priv0, ws0 = proc_mem_mib(proc.pid)
            rect = w.RECT()
            u.GetClientRect(hwnd, c.byref(rect))
            dpi = u.GetDpiForWindow(hwnd) / 96.0
            print(f"  Window client: {rect.right}x{rect.bottom} @ {dpi:.2f}x DPI")
            print(f"  RAM (blank, before repaints): priv={priv0:.2f} MiB  ws={ws0:.2f} MiB")

            # Warmup 5 full repaints, then time 30 synchronous WM_PAINTs (RDW_INVALIDATE | RDW_UPDATENOW).
            RDW_INVALIDATE = 0x0001
            RDW_UPDATENOW = 0x0100
            for _ in range(5):
                u.RedrawWindow(hwnd, None, None, RDW_INVALIDATE | RDW_UPDATENOW)
            times = []
            for _ in range(30):
                t0 = time.perf_counter()
                u.RedrawWindow(hwnd, None, None, RDW_INVALIDATE | RDW_UPDATENOW)
                times.append((time.perf_counter() - t0) * 1000.0)
            times.sort()
            avg = sum(times) / len(times)
            p50 = times[len(times) // 2]
            p95 = times[min(len(times) - 1, math.ceil(len(times) * 0.95) - 1)]
            priv1, ws1 = proc_mem_mib(proc.pid)
            print(f"  30 full WM_PAINT (blank + Command Bar): avg={avg:.3f} ms  p50={p50:.3f} ms  p95={p95:.3f} ms  min={times[0]:.3f}  max={times[-1]:.3f}")
            print(f"  RAM (after repaints): priv={priv1:.2f} MiB  ws={ws1:.2f} MiB")

            # Also check with 1 sidebar-only repaint (when WebView2 covers card).
            editor = u.FindWindowExW(hwnd, None, "Edit", None)
            u.SendMessageW(editor, 12, 0, f"http://127.0.0.1:{server.server_port}/second")
            u.PostMessageW(editor, 256, 13, 0)
            time.sleep(1.5)
            priv2, ws2 = proc_mem_mib(proc.pid)
            s_rect = w.RECT(0, 0, round(240 * dpi), rect.bottom)
            stimes = []
            for _ in range(30):
                t0 = time.perf_counter()
                u.RedrawWindow(hwnd, c.byref(s_rect), None, RDW_INVALIDATE | RDW_UPDATENOW)
                stimes.append((time.perf_counter() - t0) * 1000.0)
            stimes.sort()
            savg = sum(stimes) / len(stimes)
            sp95 = stimes[min(len(stimes) - 1, math.ceil(len(stimes) * 0.95) - 1)]
            print(f"  30 sidebar-only WM_PAINT (with web tab): avg={savg:.3f} ms  p95={sp95:.3f} ms  min={stimes[0]:.3f}  max={stimes[-1]:.3f}")
            print(f"  Host RAM (with 1 web tab): priv={priv2:.2f} MiB  ws={ws2:.2f} MiB")
        finally:
            if hwnd:
                u.PostMessageW(hwnd, 16, 0, 0)
            server.shutdown()
            proc.wait(6)


if __name__ == "__main__":
    set_dpi()
    verify_d2d_glass()
    bench_live_lumen_paint()
