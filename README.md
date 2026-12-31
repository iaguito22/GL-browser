# GL-browser

Ultra-lightweight browser built with **Blood 0.0.26**.

- **[desktop/](desktop/)**: Windows x64 (`GL-browser.exe`). Blood core, a Direct2D / DirectComposition / DirectWrite interface and WebView2.
- **[mobile/](mobile/)**: Android (`GL-browser.apk`). Blood core and the system WebView.

Prebuilt binaries are on the [Releases](https://github.com/iaguito22/GL-browser/releases) page. On Windows, `GL-browser-Setup.msi` installs for the current user and `GL-browser.exe` runs without installing.

## Build

```powershell
# Desktop
powershell -NoProfile -ExecutionPolicy Bypass -File .\desktop\build.ps1

# Windows installer (WiX Toolset 3)
powershell -NoProfile -ExecutionPolicy Bypass -File .\desktop\package-msi.ps1 -WixBin path\to\wix

# Mobile
powershell -NoProfile -ExecutionPolicy Bypass -File .\mobile\build-apk.ps1 -KeystorePath path\to\debug.keystore
```
