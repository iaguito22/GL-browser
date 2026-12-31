# GL-browser for Windows

`GL-browser.exe` is about 1.6 MB. The Blood core owns the session (spaces, tabs, folders, history, settings) and decides which
page is alive. A C++ host draws the interface on the GPU and hosts WebView2.

## First launch

A new profile opens the GL animation and four native setup screens. Pick the tab position, use the same color designer as in Settings, choose a search engine and deselect unwanted favorites. The first three choices apply live. Finishing or skipping saves the selection and opens the address bar. An interrupted setup reopens on the next launch. Existing profiles bypass setup. Tab and Shift+Tab move focus, Enter activates the focused control or continues, and Page Up/Down scroll a short window. The intro follows Windows animation preferences.

For a new test profile, point GL_HOME at an empty directory. Automated tests of the regular browser can set GL_SKIP_SETUP=1.

## Windows installer

Build the executable first. With WiX Toolset 3 on PATH, run `.\package-msi.ps1` (or pass `-WixBin` with the tools directory). The resulting `dist\GL-browser-Setup.msi` installs for the current user, creates a Start menu shortcut and leaves the separate GL-browser profile intact on uninstall. WebView2 Runtime must be available on the target PC.

## Reading and navigation

- Page text uses grayscale smoothing by default. To restore RGB smoothing, enable **Appearance → Subpixel text on web pages**, close every GL window and restart. Restored tabs use lossless PNG snapshots with a shared 12 MiB memory limit.
- External links open in Glance, except on Google and YouTube. Links within the same origin stay in the tab. Menus, navigation bars, home links and filters on the current page keep their normal behavior. Close the sheet with Escape or expand it into a tab. Each tab remembers its open link. The last sheet can resume in place, while older sheets reopen from their saved URLs.
- Turn off **Appearance → Open external links in Glance** for ordinary navigation. Shift + click and the link context menu still open Glance.
- Press Ctrl+N or use the Space menu to open another window. Windows in the same profile share spaces, tabs, favorites and settings. Select an occupied tab to bring it here. The other window releases the page and offers to take it back. The page reloads on transfer. GL attempts to restore the position and play state of a regular HTML video at the same address.
- **Appearance → Restore tabs on startup** and **Remember settings** are independent and enabled by default. Both preserve your favorites. Turning off restoration clears open and recently closed tabs from disk, including pinned tabs, but leaves history and website data alone.
- Use the star, Ctrl+D or the tab menu to add a favorite. With all eight tiles filled, choose which one to replace. Right-click a tab to pin it. **Clear tabs** closes ordinary tabs in the current Space and leaves pinned and favorite tabs alone.
- The copy icon next to the shield copies the full URL. Compact mode clips the page under the temporary panel so its viewport stays the same size.
- YouTube starts paused until an explicit play gesture. The system WebView2 runtime supplies encrypted media support. Check the actual key system on the target machine before assuming a service can play there.
- A favorite tile is a tab in the current Space. Its underline indicates that the tab is open. Middle-click closes it and keeps the favorite. Right-click offers removal.
- Drag a color point on the Appearance preview to move the gradient. Click it to edit the color.

## How it stays light

- Performance lets you keep up to three recent tabs ready for up to five minutes. The default is one. Older tabs reopen using an in-memory picture and saved scroll, form, video and history state when available.
- Minimizing the window starts a separate hibernation timer. The default is 15 seconds. Select Off to disable the timer. Playing audio and selected files can delay hibernation.
- The private memory estimate includes the host and accessible WebView2 processes. Release idle tabs keeps audible pages and tabs marked as busy.
- Animations are paced by the monitor and stop completely when nothing moves.
- The LAN sync server, accessibility provider and image decoder load only when used.

## Layout of the code

| File | Contents |
| --- | --- |
| `main.blood`, `actions.blood`, `session.blood`, `storage.blood` | event loop, commands, state, saving and importing |
| `navigation.blood`, `adblock.blood` | address resolution and shortcuts, blocking rules |
| `windows.cpp` | window, input, message loop, commands that need Windows |
| `live.hpp` | profile-scoped, memory-only session updates and tab ownership |
| `../shared/youtube.js` | YouTube playback policy shared with Android, embedded at build time |
| `chrome.hpp`, `settings_ui.hpp` | sidebar, top bar, command bar, popovers, Settings |
| `drawing.hpp`, `gpu_chrome.hpp` | drawing helpers, GPU device, blur and shadows |
| `webview.hpp`, `downloads.hpp` | pages, find, split view, Glance, downloads |
| `accessibility.hpp` | UI Automation tree for Settings |
| `lan_sync.hpp` | optional sync server, protected by a random token per run |

The session lives in `%LOCALAPPDATA%\GL-browser\session.json`. `session.json.bak` is the copy from the last good start and is
used if the main file is damaged. `window.dat` keeps the window's size and position. Set `GL_HOME` to use another folder.

## Build and test

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1   # compile, check, test, lint, link
python drm_test.py                                                # EME key systems on this WebView2 runtime
node media_test.js                                                # local navigation and video policy fixtures
python windows_test.py clip.webm                                  # requires comtypes, video argument optional
python keep_test.py --video clip.webm                               # sleeping and reopened tabs (clip of a minute or so, with sound)
python smoke.py                                                    # sessions, hibernation, memory
python glass_test.py                                               # transparency
python glance_test.py                                              # link overlays, drag, favorites and performance
python issues_test.py                                              # issues #1 to #10
```

The Python tests open a real window and need it in the foreground. They use a temporary profile. They need `psutil`,
`Pillow` and `comtypes`.
