#!/usr/bin/env python3
"""End-to-end Android emulator QA runner for Lumen Mobile.

Features:
- Checks adb devices; starts AVD `oto10wh` if not running and waits for boot completion
- Starts qa/test_server.py on 127.0.0.1:18080 if not already listening
- Sets up `adb reverse tcp:18080 tcp:18080`
- Installs lumen-mobile/dist/lumen-mobile.apk
- Measures cold start (`am start -W`) and RAM (`dumpsys meminfo` + WebView processes)
- Drives real UI interactions via uiautomator dump + adb input
- Captures milestone PNG screenshots directly into the verifier artifact directory
- Checks logcat for AndroidRuntime/libc crashes
- Writes qa/last_report.json and prints formatted `Screenshot:` milestone lines
"""

from __future__ import annotations

import argparse
import json
import os
import re
import socket
import subprocess
import sys
import time
import xml.etree.ElementTree as ET
from pathlib import Path
from typing import Any

WORKSPACE_ROOT = Path(r"C:\Users\iago\.t3\scratch\2026-12-30-goal-swarm-ves-el-hilo-4c334c2b")
PROJECT_DIR = WORKSPACE_ROOT / "lumen-mobile"
QA_DIR = PROJECT_DIR / "qa"
DEFAULT_APK = PROJECT_DIR / "dist" / "lumen-mobile.apk"
DEFAULT_SDK = Path(r"C:\Users\iago\Documents\Codex\2026-11-02\files-pasted-by-the-user-encargo\work\tools\android-sdk")
DEFAULT_OUT_DIR = Path(
    r"C:\Users\iago\.t3\userdata\providers\antigravity"
    r"\ac0a3dfd6dddb20962cecff6ee5fe65e19d3923be20e52c5ab52ff877f7e4c32"
    r"\antigravity-acp\brain\2e0bb000-933f-44e0-80ad-44f9597f8333"
)
PACKAGE = "dev.lumen.mobile"
MAIN_ACTIVITY = "dev.lumen.mobile/.MainActivity"
TEST_PORT = 18080
BASE_URL = f"http://127.0.0.1:{TEST_PORT}"


def find_sdk_tool(rel_path: str) -> str:
    sdk_root = Path(os.environ.get("ANDROID_HOME") or DEFAULT_SDK)
    candidate = sdk_root / rel_path
    if candidate.exists():
        return str(candidate)
    raise FileNotFoundError(f"Android SDK tool not found: {candidate}")


def run(cmd: list[str], check: bool = True, timeout: int = 120) -> subprocess.CompletedProcess[str]:
    return subprocess.run(cmd, capture_output=True, text=True, check=check, timeout=timeout, encoding="utf-8", errors="replace")


def run_bytes(cmd: list[str], check: bool = True, timeout: int = 60) -> bytes:
    proc = subprocess.run(cmd, capture_output=True, check=check, timeout=timeout)
    return proc.stdout


def port_open(host: str, port: int) -> bool:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.settimeout(0.5)
        try:
            s.connect((host, port))
            return True
        except OSError:
            return False


class Device:
    def __init__(self, adb: str, serial: str | None = None) -> None:
        self.adb = adb
        self.serial = serial
        self.width = 1080
        self.height = 2400

    def cmd(self, *args: str) -> list[str]:
        base = [self.adb]
        if self.serial:
            base += ["-s", self.serial]
        return base + list(args)

    def shell(self, *args: str, check: bool = True, timeout: int = 60) -> str:
        proc = run(self.cmd("shell", *args), check=check, timeout=timeout)
        return proc.stdout.strip()

    def refresh_size(self) -> None:
        out = self.shell("wm", "size", check=False)
        m = re.search(r"(\d+)x(\d+)", out)
        if m:
            self.width, self.height = int(m.group(1)), int(m.group(2))

    def screencap(self, path: Path) -> Path:
        path.parent.mkdir(parents=True, exist_ok=True)
        data = run_bytes(self.cmd("exec-out", "screencap", "-p"), timeout=30)
        if not data.startswith(b"\x89PNG"):
            raise RuntimeError(f"screencap did not return PNG bytes ({len(data)} bytes)")
        path.write_bytes(data)
        return path

    def dump_ui(self) -> list[dict[str, Any]]:
        self.shell("uiautomator", "dump", "/sdcard/lumen_ui.xml", check=False, timeout=30)
        xml_text = self.shell("cat", "/sdcard/lumen_ui.xml", check=False, timeout=20)
        nodes: list[dict[str, Any]] = []
        if "<hierarchy" not in xml_text:
            return nodes
        try:
            root = ET.fromstring(xml_text[xml_text.index("<hierarchy"):])
        except Exception:
            return nodes
        for elem in root.iter("node"):
            bounds_str = elem.attrib.get("bounds", "")
            m = re.match(r"\[(\d+),(\d+)\]\[(\d+),(\d+)\]", bounds_str)
            if not m:
                continue
            x1, y1, x2, y2 = map(int, m.groups())
            nodes.append({
                "text": elem.attrib.get("text", ""),
                "desc": elem.attrib.get("content-desc", ""),
                "id": elem.attrib.get("resource-id", ""),
                "class": elem.attrib.get("class", ""),
                "clickable": elem.attrib.get("clickable") == "true",
                "checked": elem.attrib.get("checked") == "true",
                "bounds": (x1, y1, x2, y2),
                "cx": (x1 + x2) // 2,
                "cy": (y1 + y2) // 2,
            })
        return nodes

    def find_node(
        self,
        nodes: list[dict[str, Any]],
        *,
        text_contains: str | None = None,
        text_exact: str | None = None,
        desc_contains: str | None = None,
        id_contains: str | None = None,
        class_contains: str | None = None,
    ) -> dict[str, Any] | None:
        for n in nodes:
            if text_exact is not None and n["text"].strip().lower() != text_exact.lower():
                continue
            if text_contains is not None and text_contains.lower() not in n["text"].lower():
                continue
            if desc_contains is not None and desc_contains.lower() not in n["desc"].lower():
                continue
            if id_contains is not None and id_contains.lower() not in n["id"].lower():
                continue
            if class_contains is not None and class_contains.lower() not in n["class"].lower():
                continue
            return n
        return None

    def tap(self, x: int, y: int) -> None:
        self.shell("input", "tap", str(x), str(y))

    def swipe(self, x1: int, y1: int, x2: int, y2: int, duration_ms: int = 350) -> None:
        self.shell("input", "swipe", str(x1), str(y1), str(x2), str(y2), str(duration_ms))

    def key(self, keycode: str | int) -> None:
        self.shell("input", "keyevent", str(keycode))

    def input_text(self, text: str) -> None:
        # Android input text requires spaces encoded as %s
        safe = text.replace(" ", "%s")
        self.shell("input", "text", safe)

    def clear_and_type(self, text: str) -> None:
        # Move to end, select all if supported, delete
        self.shell("input", "keyevent", "123")  # KEYCODE_MOVE_END
        self.shell("input", "keycombination", "113", "29", check=False)  # Ctrl+A
        self.shell("input", "keyevent", "67")   # DEL
        self.input_text(text)

    def tap_node_or_fallback(
        self,
        nodes: list[dict[str, Any]],
        *,
        text_contains: str | None = None,
        desc_contains: str | None = None,
        id_contains: str | None = None,
        fallback: tuple[int, int] | None = None,
    ) -> tuple[bool, tuple[int, int] | None]:
        node = self.find_node(nodes, text_contains=text_contains, desc_contains=desc_contains, id_contains=id_contains)
        if node:
            self.tap(node["cx"], node["cy"])
            return True, (node["cx"], node["cy"])
        if fallback:
            self.tap(fallback[0], fallback[1])
            return False, fallback
        return False, None


def ensure_emulator(adb: str, emulator: str, avd: str, gpu: str) -> tuple[Device, subprocess.Popen[bytes] | None]:
    def list_online() -> list[str]:
        out = run([adb, "devices"], check=False).stdout
        serials = []
        for line in out.splitlines()[1:]:
            parts = line.split()
            if len(parts) >= 2 and parts[1] == "device":
                serials.append(parts[0])
        return serials

    online = list_online()
    proc: subprocess.Popen[bytes] | None = None
    if not online:
        print(f"[qa] No online adb device; starting AVD '{avd}' (gpu={gpu})...", flush=True)
        proc = subprocess.Popen(
            [emulator, "-avd", avd, "-no-audio", "-no-boot-anim", "-gpu", gpu],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        deadline = time.time() + 180
        while time.time() < deadline:
            online = list_online()
            if online:
                break
            time.sleep(2)
        if not online:
            raise RuntimeError(f"AVD '{avd}' did not appear online within 180s")

    dev = Device(adb, online[0])
    print(f"[qa] Using device {dev.serial}; waiting for boot_completed...", flush=True)
    deadline = time.time() + 180
    while time.time() < deadline:
        booted = dev.shell("getprop", "sys.boot_completed", check=False)
        if booted == "1":
            pm_ok = dev.shell("pm", "path", "android", check=False)
            if "package:" in pm_ok:
                break
        time.sleep(2)
    else:
        raise RuntimeError("Emulator failed to finish booting within 180s")

    dev.shell("input", "keyevent", "82", check=False)  # unlock keyguard
    dev.shell("wm", "dismiss-keyguard", check=False)
    dev.refresh_size()
    print(f"[qa] Device ready ({dev.width}x{dev.height})", flush=True)
    return dev, proc


def start_test_server_if_needed() -> subprocess.Popen[str] | None:
    if port_open("127.0.0.1", TEST_PORT):
        print(f"[qa] Test server already listening on 127.0.0.1:{TEST_PORT}", flush=True)
        return None
    server_script = QA_DIR / "test_server.py"
    print(f"[qa] Starting {server_script} on port {TEST_PORT}...", flush=True)
    proc = subprocess.Popen(
        [sys.executable, str(server_script), "--port", str(TEST_PORT)],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
    )
    deadline = time.time() + 10
    while time.time() < deadline:
        if port_open("127.0.0.1", TEST_PORT):
            return proc
        time.sleep(0.2)
    raise RuntimeError("qa/test_server.py failed to start on port 18080")


def parse_meminfo(dev: Device) -> dict[str, Any]:
    app_mem = dev.shell("dumpsys", "meminfo", PACKAGE, check=False, timeout=30)
    total_pss_kb = None
    m = re.search(r"TOTAL PSS:\s+(\d+)", app_mem)
    if not m:
        m = re.search(r"TOTAL\s+(\d+)", app_mem)
    if m:
        total_pss_kb = int(m.group(1))

    # Count sandboxed WebView renderer processes
    ps_out = dev.shell("ps", "-A", check=False)
    webview_procs = []
    for line in ps_out.splitlines():
        if "sandboxed_process" in line or "webview" in line.lower():
            if PACKAGE in line or "webview" in line.lower():
                parts = line.split()
                if len(parts) >= 9:
                    webview_procs.append({"pid": parts[1], "name": parts[-1]})

    all_mem = dev.shell("dumpsys", "meminfo", check=False, timeout=30)
    # Parse only the "Total PSS by process:" section to avoid double-counting duplicate sections.
    in_by_process = False
    seen_pids: set[str] = set()
    webview_pss_kb = 0
    renderer_pss_kb = 0
    per_proc_pss: dict[str, int] = {}
    for line in all_mem.splitlines():
        if line.startswith("Total PSS by process:"):
            in_by_process = True
            continue
        if in_by_process:
            if not line.strip():
                continue
            if not line.startswith(" "):
                break
            m = re.match(r"^\s*([\d,]+)K:\s+(\S+)\s+\(pid\s+(\d+)", line)
            if not m:
                continue
            pss_kb = int(m.group(1).replace(",", ""))
            pname = m.group(2)
            pid = m.group(3)
            if pid in seen_pids:
                continue
            seen_pids.add(pid)
            if "sandboxed_process" in pname:
                per_proc_pss[f"{pname} ({pid})"] = pss_kb
                renderer_pss_kb += pss_kb
                webview_pss_kb += pss_kb
            elif "webview" in pname.lower():
                per_proc_pss[f"{pname} ({pid})"] = pss_kb
                webview_pss_kb += pss_kb

    return {
        "app_total_pss_kb": total_pss_kb,
        "app_total_pss_mb": round(total_pss_kb / 1024, 1) if total_pss_kb else None,
        "renderer_pss_kb": renderer_pss_kb,
        "renderer_pss_mb": round(renderer_pss_kb / 1024, 1) if renderer_pss_kb else 0.0,
        "webview_process_count": len(webview_procs),
        "webview_processes": webview_procs,
        "webview_pss_kb": webview_pss_kb,
        "webview_pss_mb": round(webview_pss_kb / 1024, 1) if webview_pss_kb else 0.0,
        "per_proc_pss_kb": per_proc_pss,
    }


def parse_am_start_ms(output: str) -> dict[str, int | None]:
    res: dict[str, int | None] = {"total_time_ms": None, "wait_time_ms": None}
    m1 = re.search(r"TotalTime:\s*(\d+)", output)
    m2 = re.search(r"WaitTime:\s*(\d+)", output)
    if m1:
        res["total_time_ms"] = int(m1.group(1))
    if m2:
        res["wait_time_ms"] = int(m2.group(1))
    return res


def navigate_via_omnibox(dev: Device, url: str) -> None:
    """Open omnibox by tapping the center pill (or active URL field) and load url."""
    nodes = dev.dump_ui()
    # If an EditText is already focused/visible (omnibox or start screen), use it directly.
    edit = dev.find_node(nodes, class_contains="EditText")
    if not edit:
        # Tap bottom center pill (x=50%, y=height-110px at 420dpi ~2290/2400)
        pill_y = dev.height - int(dev.height * 0.048)
        dev.tap_node_or_fallback(
            nodes,
            desc_contains="Address",
            id_contains="address",
            fallback=(dev.width // 2, pill_y),
        )
        time.sleep(0.6)
        nodes = dev.dump_ui()
        edit = dev.find_node(nodes, class_contains="EditText")

    if edit:
        dev.tap(edit["cx"], edit["cy"])
        time.sleep(0.25)
    dev.clear_and_type(url)
    time.sleep(0.2)
    dev.key("KEYCODE_ENTER")
    time.sleep(2.4)


def open_menu_sheet(dev: Device) -> list[dict[str, Any]]:
    nodes = dev.dump_ui()
    pill_y = dev.height - int(dev.height * 0.048)
    # '...' sits on the right side of the center pill (~76% x)
    dev.tap_node_or_fallback(
        nodes,
        desc_contains="Menu",
        id_contains="menu",
        fallback=(int(dev.width * 0.76), pill_y),
    )
    time.sleep(0.8)
    return dev.dump_ui()


def open_tab_switcher(dev: Device) -> list[dict[str, Any]]:
    nodes = dev.dump_ui()
    pill_y = dev.height - int(dev.height * 0.048)
    # Stacked tabs circle sits at left (~11% x)
    dev.tap_node_or_fallback(
        nodes,
        desc_contains="Tabs",
        id_contains="tabs",
        fallback=(int(dev.width * 0.11), pill_y),
    )
    time.sleep(0.9)
    return dev.dump_ui()


def check_crashes(dev: Device) -> list[str]:
    log = dev.shell("logcat", "-d", "-s", "AndroidRuntime:E", "libc:F", "DEBUG:F", check=False, timeout=30)
    hits = []
    for line in log.splitlines():
        if any(tok in line for tok in ("FATAL EXCEPTION", "SIGSEGV", "SIGABRT", "UnsatisfiedLinkError", PACKAGE)):
            hits.append(line)
    return hits


def run_qa(args: argparse.Namespace) -> int:
    adb = find_sdk_tool(r"platform-tools\adb.exe")
    emulator = find_sdk_tool(r"emulator\emulator.exe")
    apk = Path(args.apk)
    out_dir = Path(args.out_dir)

    if args.dry_run:
        print(f"[qa] dry-run OK: adb={adb}, emulator={emulator}, apk={apk} (exists={apk.exists()}), out_dir={out_dir}")
        return 0

    if not apk.exists():
        print(f"[qa] ERROR: APK not found at {apk}", file=sys.stderr)
        return 2

    server_proc = None
    emulator_proc = None
    screenshots: list[tuple[Path, str]] = []
    report: dict[str, Any] = {
        "apk_path": str(apk),
        "apk_bytes": apk.stat().st_size,
        "apk_mb": round(apk.stat().st_size / (1024 * 1024), 2),
        "checks": {},
        "screenshots": [],
    }

    try:
        server_proc = start_test_server_if_needed()
        dev, emulator_proc = ensure_emulator(adb, emulator, args.avd, args.gpu)

        run(dev.cmd("reverse", f"tcp:{TEST_PORT}", f"tcp:{TEST_PORT}"), check=True)
        print(f"[qa] Installing {apk} ({report['apk_mb']} MB)...", flush=True)
        install_res = run(dev.cmd("install", "-r", "-t", str(apk)), check=False, timeout=120)
        if install_res.returncode != 0:
            raise RuntimeError(f"APK install failed: {install_res.stdout}\n{install_res.stderr}")

        dev.shell("logcat", "-c", check=False)
        dev.shell("am", "force-stop", PACKAGE, check=False)
        time.sleep(0.5)

        start_out = dev.shell("am", "start", "-W", "-n", MAIN_ACTIVITY, check=True)
        cold_start = parse_am_start_ms(start_out)
        report["cold_start"] = cold_start
        print(f"[qa] Cold start: {cold_start}", flush=True)
        time.sleep(2.0)

        # 1. Start / Initial Home screen
        p1 = dev.screencap(out_dir / "01_lumen_home.png")
        screenshots.append((p1, "Initial launch Start Page with Favorites grid"))

        # 2. Dark page (Blood-themed fixture + 27 tracker requests)
        navigate_via_omnibox(dev, f"{BASE_URL}/dark")
        time.sleep(1.5)
        p2 = dev.screencap(out_dir / "02_lumen_dark_page.png")
        screenshots.append((p2, "Dark page with dark floating bottom pill"))

        # 3. Grouped Dark Menu Sheet + live ad-block counter
        menu_nodes = open_menu_sheet(dev)
        p3 = dev.screencap(out_dir / "03_lumen_dark_menu.png")
        screenshots.append((p3, "Dark grouped menu sheet with ad-block count"))

        menu_texts = [n["text"] for n in menu_nodes if n["text"]]
        report["checks"]["menu_items_seen"] = menu_texts[-25:]
        blocked_found = None
        for idx, n in enumerate(menu_nodes):
            if "block ads" in n["text"].lower():
                # Check nearby subsequent nodes (the counter sits right next to the label in the row)
                for cand in menu_nodes[idx + 1 : idx + 6]:
                    if cand["text"].isdigit():
                        blocked_found = int(cand["text"])
                        break
                if blocked_found is not None:
                    break
        report["checks"]["adblock_counter_in_menu"] = blocked_found
        print(f"[qa] Ad-block counter detected in menu: {blocked_found}", flush=True)

        # Test Page Zoom '+' if visible
        plus_node = dev.find_node(menu_nodes, text_exact="+") or dev.find_node(menu_nodes, desc_contains="zoom in")
        if plus_node:
            dev.tap(plus_node["cx"], plus_node["cy"])
            time.sleep(0.35)
            zoom_nodes = dev.dump_ui()
            zoom_text = next((n["text"] for n in zoom_nodes if "%" in n["text"]), None)
            report["checks"]["page_zoom_after_plus"] = zoom_text
            # Reset zoom back
            minus_node = dev.find_node(zoom_nodes, text_exact="-") or dev.find_node(zoom_nodes, text_exact="−")
            if minus_node:
                dev.tap(minus_node["cx"], minus_node["cy"])
                time.sleep(0.25)

        # Close menu sheet with Back key
        dev.key("KEYCODE_BACK")
        time.sleep(0.6)

        # 4. Light page (Wikipedia fixture -> adaptive frosted light bottom bar)
        navigate_via_omnibox(dev, f"{BASE_URL}/light")
        time.sleep(1.5)
        p4 = dev.screencap(out_dir / "04_lumen_light_page.png")
        screenshots.append((p4, "Light Wikipedia page with adaptive frosted bar"))

        # 5. Scroll page (floating bar hide/show check)
        navigate_via_omnibox(dev, f"{BASE_URL}/scroll")
        time.sleep(1.0)
        dev.swipe(dev.width // 2, int(dev.height * 0.72), dev.width // 2, int(dev.height * 0.20), 400)
        time.sleep(0.8)
        p5 = dev.screencap(out_dir / "05_lumen_scroll_hidden.png")
        screenshots.append((p5, "Scrolled page verifying floating bar auto-hide"))
        # Scroll up slightly to bring floating bar back
        dev.swipe(dev.width // 2, int(dev.height * 0.30), dev.width // 2, int(dev.height * 0.70), 350)
        time.sleep(0.8)

        # 6. Tab Switcher Deck + Spaces + Hibernation badge
        deck_nodes = open_tab_switcher(dev)
        p6 = dev.screencap(out_dir / "06_lumen_tab_switcher.png")
        screenshots.append((p6, "Tab Switcher Deck with Spaces and hibernation"))
        deck_texts = [n["text"] for n in deck_nodes if n["text"]]
        report["checks"]["tab_switcher_texts"] = deck_texts[:30]

        # Tap Done or Back to exit deck
        dev.tap_node_or_fallback(deck_nodes, text_contains="Done", fallback=None)
        time.sleep(0.5)
        if dev.find_node(dev.dump_ui(), text_contains="Hibernate"):
            dev.key("KEYCODE_BACK")
            time.sleep(0.5)

        # 7. Omnibox / Command Sheet
        pill_y = dev.height - int(dev.height * 0.048)
        dev.tap(dev.width // 2, pill_y)
        time.sleep(0.7)
        p7 = dev.screencap(out_dir / "07_lumen_omnibox.png")
        screenshots.append((p7, "Omnibox command sheet with live suggestions"))
        dev.key("KEYCODE_BACK")
        time.sleep(0.4)

        # Optional background hibernation test (16s > 15s pool expiry)
        if not args.skip_hibernate:
            print("[qa] Testing 16s background hibernation...", flush=True)
            dev.key("KEYCODE_HOME")
            time.sleep(16.5)
            dev.shell("am", "start", "-n", MAIN_ACTIVITY, check=False)
            time.sleep(2.0)
            report["checks"]["hibernation_cycle_completed"] = True

        # RAM measurement
        mem = parse_meminfo(dev)
        report["memory"] = mem
        print(f"[qa] Memory: {mem}", flush=True)

        # Crash check
        crashes = check_crashes(dev)
        report["crashes"] = crashes
        print(f"[qa] Crash hits: {len(crashes)}", flush=True)

        report["screenshots"] = [{"path": str(p), "note": note} for p, note in screenshots]
        report_path = QA_DIR / "last_report.json"
        report_path.write_text(json.dumps(report, indent=2), encoding="utf-8")

        print("\n=== MILESTONE SCREENSHOTS ===")
        for p, note in screenshots:
            print(f"Screenshot: {p} | {note}")
        print(f"\n[qa] Report saved to {report_path}")

        return 1 if crashes else 0
    finally:
        if server_proc:
            server_proc.terminate()
            try:
                server_proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                server_proc.kill()
        if emulator_proc and args.stop_emulator:
            emulator_proc.terminate()


def main() -> None:
    parser = argparse.ArgumentParser(description="Verify Lumen Mobile APK on Android emulator")
    parser.add_argument("--apk", default=str(DEFAULT_APK))
    parser.add_argument("--avd", default="oto10wh")
    parser.add_argument("--gpu", default="swiftshader_indirect")
    parser.add_argument("--out-dir", default=str(DEFAULT_OUT_DIR))
    parser.add_argument("--skip-hibernate", action="store_true")
    parser.add_argument("--stop-emulator", action="store_true")
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args()
    sys.exit(run_qa(args))


if __name__ == "__main__":
    main()
