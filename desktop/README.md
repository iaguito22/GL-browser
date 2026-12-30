# GL Browser (`v0.0.5`)

Ultra-lightweight **Windows x64** (`GL.exe`) and **Android** (`GL.apk`) browser built with **Blood 0.0.26**, **Direct2D 1.1 + DirectComposition + DirectWrite** (**0 GDI+**), and **WebView2** / **Android WebView**.

## Release `v0.0.5`

- **`GL.exe`** (`1,158,144` B / `1.10 MiB`, Windows x64) — [Download](https://github.com/iago22/GL/releases/download/v0.0.5/GL.exe)
- **`GL.apk`** (`668,518` B / `652.8 KiB`, Android `dev.gl.browser`, real Blood `arm64-v8a` core) — [Download](https://github.com/iago22/GL/releases/download/v0.0.5/GL.apk)

## What's New in `v0.0.5`

### Desktop (`GL.exe`)
- **Full `GL` rebrand:** `GLBrowser` window class, `GL` titles, `gl_*` C ABI (`glhost.lib`), `GL_HOME` / `GL_PROFILE`, `%LOCALAPPDATA%\GL`, and `gl-sync.json`.
- **Ultra-clean borderless UI:** naked tinted Space icon, borderless ghost `↺ N` reopen button, crisp line-art globe fallback, whisper-soft active tab pill (`0x1effffff`, zero border), flat `+ New Tab` row, and symmetric footer (**Gear · Space dots · Downloads**) with right-click **Space Context Menu** (`New`, `Rename`, `Customize`, `Delete Space` via `action 50`).
- **3 Tab Layouts + Live Preview (`tab_layout`):**
  - `0` **Left Sidebar** (classic vertical).
  - `1` **Right Sidebar** (mirrored, right-edge auto-reveal).
  - `2` **Single-Row Horizontal** (`40px` bar where the expanded active tab doubles as the inline address bar).
- **Full Compact Mode:** `compact_float_url = false` default — pure edge-to-edge webpage when collapsed; edge hover peeks chrome back.
- **Razor-sleek Split View:** `6px` gap with `1px` center hairline that blooms on hover + floating `×` close pill (never clips behind WebView2).
- **Inertial scrolling & overlay scrollbars:** spring-smoothed wheel scrolling with `2.5px → 5px` pill scrollbars that fade out after ~800ms idle.
- **GPU frosted glass:** `ID2D1GaussianBlur` behind Command Bar, Settings, Shields, Downloads, and History (`Ctrl+Y`).

### Mobile (`GL.apk`)
- **100% `GL` rebrand:** `dev.gl.browser`, `GLApp`, `GLCore`, `libgl_core.so` (16 KB aligned, 12 `gl_*` exports), `gl-sync.json`.
- **Seamless status bar RGB continuity:** samples top-edge webpage RGB and crossfades `statusBarColor` + icons by luminance.
- **Space vector icons:** 9 Desktop-aligned vector icons replace colored dots in the Tab Switcher.
- **Smooth drag-to-dismiss Menu Sheet:** `onInterceptTouchEvent` + `VelocityTracker` 1:1 drag from header or top of scroll.
- **Minimal History-only New Tab:** zero recommendations or slop, customizable in Site Settings (`Show History` / `Show Favorites`).

## Verification

- **Desktop Blood core:** `blood check` ok, `blood test --release` **`23/23`**, `6/6 × 128` seeded properties, `0` lint/dead.
- **Desktop host:** `0` warnings (`-Wall -Wextra -Werror`), **`0` GDI+**.
- **Desktop QA:** `smoke.py` and `glass_test.py` **PASS**.
- **Mobile Blood core:** `blood check` ok, `blood test --release` **`9/9`**, `0` lint/dead.
- **Adblock parity:** 381 domains (`199` Standard + `182` Aggressive), 19 path tokens, 347 B cosmetic CSS.

## Build

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
```
