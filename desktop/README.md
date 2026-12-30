# GL-browser for Windows

`GL-browser.exe` is about 1.3 MB. The Blood core owns the session (spaces, tabs, folders, history, settings) and decides which
page is alive. A C++ host draws the interface on the GPU and hosts WebView2.

## How it stays light

- One live page at a time, two in split view. The tab just left sleeps for up to 5 minutes and wakes untouched; older ones close and reopen as they were (picture, scroll, text, video position, history).
- A page left in the background is closed after 15 seconds (configurable), which ends all WebView2 processes.
- Animations are paced by the monitor and stop completely when nothing moves.
- The LAN sync server, accessibility provider and image decoder load only when used.

## Layout of the code

| File | Contents |
| --- | --- |
| `main.blood`, `actions.blood`, `session.blood`, `storage.blood` | event loop, commands, state, saving and importing |
| `navigation.blood`, `adblock.blood` | address resolution and shortcuts, blocking rules |
| `windows.cpp` | window, input, message loop, commands that need Windows |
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
python keep_test.py --video clip.webm                               # sleeping and reopened tabs (clip of a minute or so, with sound)
python smoke.py                                                    # sessions, hibernation, memory
python glass_test.py                                               # transparency
python issues_test.py                                              # issues #1 to #10
```

The Python tests open a real window and need it in the foreground. They use a temporary profile. They need `psutil`,
`Pillow` and `comtypes`.
