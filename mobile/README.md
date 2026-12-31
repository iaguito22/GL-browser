# GL-browser Mobile v0.1.0

Minimal-RAM native Android browser powered by a **Blood 0.0.26** core (`libgl_core.so`).

The first regular launch draws the GL mark over the loading start page. Returning profiles, external links and devices with animations disabled skip it.

## Architecture

- **`core/`** — Blood 0.0.26 package `gl_mobile` (`gl_*` C ABI via `core/gl_mobile.h`):
  - `adblock.blood` — 453-domain reverse-suffix FNV-1a table + 20 aggressive path tokens + 422 B cosmetic CSS (zero heap alloc on hot checks)
  - `navigation.blood`, `session.blood`, `omnibox.blood`, `pool.blood`, `motion.blood`
  - `ffi.blood` — `@export("gl_*")` shared-box handle lifecycle (`std.hot.try_box_new_shared`)
  - `tests.blood` — unit, property, FFI round-trip, sync v1/v2, and zero-alloc budget tests
- **`jni/`** — `gl_jni.c` JNI bridge (`dev.gl.browser.GLCore`) + `gl_core_x86_shim.c` (x86_64 emulator ABI shim) + `adblock_tables.h`
- **`android/`** — pure Java + Android SDK `WebView` (`dev.gl.browser`, label `GL-browser`, APK `dist/GL-browser.apk`):
  - One `WebView` on screen; the last tab stays asleep up to 5 minutes, older ones reopen as they were left
  - True seamless status bar RGB continuity (`<meta name="theme-color">` → `elementFromPoint` top-edge walk → `body` → `documentElement`) with perceptual luminance icon switching (`0.2126R + 0.7152G + 0.0722B > 140`)
  - Space vector icons (9 Desktop-aligned icons: home, briefcase, code, music, star, heart, globe, book, gamepad)
  - Borderless grouped dark Menu Sheet with `onInterceptTouchEvent` + `VelocityTracker` drag-to-dismiss
  - Minimal History-only New Tab page customizable in Site Settings (`Show History on New Tab` / `Show Favorites on New Tab`)

Pulling down on a page animates the reload control until loading finishes. The app requires a user gesture for media and loads the shared YouTube policy on YouTube pages. A secure foreground page can request a protected media identifier through Android WebView. GL asks before granting that resource to the current origin.

## Build

```powershell
.\build-apk.ps1 -KeystorePath path\to\debug.keystore
```

Output: `dist/GL-browser.apk`
