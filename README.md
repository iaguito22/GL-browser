# GL

Ultra-lightweight browser built with **Blood 0.0.26**.

- **[desktop/](desktop/)** — Windows x64 browser using **Blood 0.0.26 + Direct2D 1.1 / DirectComposition / DirectWrite + WebView2** (`GL.exe`, **0 GDI+**).
- **[mobile/](mobile/)** — Android browser using **Blood 0.0.26** (`arm64-v8a` `libgl_core.so`), seamless status bar RGB continuity, Space vector icons, drag-to-dismiss menu sheet, and minimal History-only New Tab (`GL.apk`).

## Release `v0.0.5`

Prebuilt binaries: [Releases (`v0.0.5`)](https://github.com/iaguito22/GL/releases/tag/v0.0.5)

- **`GL.exe`** — Windows x64 desktop browser (`1,158,144` B / `1.10 MiB`)
- **`GL.apk`** — Android APK (`668,518` B / `652.8 KiB`, `dev.gl.browser`, real Blood `arm64-v8a` core)

## Build

```powershell
# Desktop
powershell -NoProfile -ExecutionPolicy Bypass -File .\desktop\build.ps1

# Mobile
powershell -NoProfile -ExecutionPolicy Bypass -File .\mobile\build-apk.ps1 -KeystorePath path\to\debug.keystore
```
