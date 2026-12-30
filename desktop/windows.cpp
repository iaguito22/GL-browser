#include "webview.hpp"
#include <commctrl.h>
#include "chrome.hpp"

static HANDLE lockFile = INVALID_HANDLE_VALUE;
static void applyGlass(HWND window) {
    HIGHCONTRASTW contrast = {};
    contrast.cbSize = sizeof(contrast);
    SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0);
    const bool highContrast = (contrast.dwFlags & HCF_HIGHCONTRASTON) != 0;
    DWM_SYSTEMBACKDROP_TYPE material = highContrast ? DWMSBT_NONE : DWMSBT_TRANSIENTWINDOW;
    HRESULT hr = DwmSetWindowAttribute(window, DWMWA_SYSTEMBACKDROP_TYPE, &material, sizeof(material));
    glass = !highContrast && SUCCEEDED(hr);
    MARGINS margins = glass ? MARGINS{-1, -1, -1, -1} : MARGINS{1, 1, 1, 1};
    if (FAILED(DwmExtendFrameIntoClientArea(window, &margins)))
        glass = false;
    InvalidateRect(window, nullptr, FALSE);
}
static void layout() {
    if (!panel || !edit || IsIconic(win))
        return;
    RECT r;
    GetClientRect(win, &r);
    width = r.right / dpi;
    height = r.bottom / dpi;
    side = sidebar ? 248.f : 8.f;
    int w = r.right - px(side) - px(8), h = r.bottom - 2 * px(8);
    MoveWindow(panel, px(side), px(8), w, h, TRUE);
    SetWindowRgn(panel, CreateRoundRectRgn(0, 0, w + 1, h + 1, px(22), px(22)), TRUE);
    if (mode)
        suggestions();
    updateView();
    redraw();
}
static void fonts() {
    if (editFont)
        DeleteObject(editFont);
    editFont = CreateFontW(-px(18), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                           L"Segoe UI");
    SendMessageW(edit, WM_SETFONT, WPARAM(editFont), TRUE);
}
static void nav(int k) {
    if (!web)
        return;
    if (k == 53)
        web->GoBack();
    else if (k == 54)
        web->GoForward();
    else if (loading)
        web->Stop();
    else
        web->Reload();
}
static void accept(int i) {
    if (i < 0 || i >= int(rows.size()))
        return;
    auto row = rows[i];
    auto q = input();
    if (row.code == 19 && mode != 19) {
        palette(19);
        return;
    }
    palette(0);
    enqueue(Event(row.code, row.index, q));
}
static int atPoint(int x, int y) {
    for (int i = int(hits.size()) - 1; i >= 0; i--)
        if (hits[i].rect.Contains(x / dpi, y / dpi))
            return i;
    return -1;
}
static void click(int a, int i) {
    switch (a) {
    case 50:
        PostMessageW(win, WM_CLOSE, 0, 0);
        break;
    case 51:
        ShowWindow(win, SW_MINIMIZE);
        break;
    case 52:
        ShowWindow(win, IsZoomed(win) ? SW_RESTORE : SW_MAXIMIZE);
        break;
    case 53:
    case 54:
    case 22:
        if (a == 22 && paused)
            enqueue(Event(16));
        else
            nav(a);
        break;
    case 10:
    case 11:
    case 90:
        palette(a);
        break;
    case 80:
        accept(i);
        break;
    case 61:
        releaseView();
        env.Reset();
        targetView();
        break;
    default:
        enqueue(Event(a, i));
    }
}
static LRESULT CALLBACK editProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if ((m == WM_PAINT || m == WM_PRINTCLIENT) && !GetWindowTextLengthW(h)) {
        auto value = DefSubclassProc(h, m, w, l);
        auto dc = m == WM_PRINTCLIENT ? HDC(w) : GetDC(h);
        auto old = SelectObject(dc, editFont);
        SetTextColor(dc, RGB(163, 160, 174));
        SetBkMode(dc, TRANSPARENT);
        RECT r;
        GetClientRect(h, &r);
        r.left += px(3);
        DrawTextW(dc, mode == 90 ? L"Search actions" : L"Search with Google or enter address", -1, &r,
                  DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(dc, old);
        if (m == WM_PAINT)
            ReleaseDC(h, dc);
        return value;
    }
    if (m == WM_GETDLGCODE)
        return DLGC_WANTALLKEYS;
    if (m == WM_KEYDOWN) {
        if (w == VK_ESCAPE) {
            palette(0);
            return 0;
        }
        if (w == VK_RETURN) {
            accept(choice);
            return 0;
        }
        if (w == VK_UP || w == VK_DOWN) {
            int n = int(rows.size());
            if (n)
                selectChoice((choice + n + (w == VK_DOWN ? 1 : -1)) % n);
            return 0;
        }
        if (w == 'A' && GetKeyState(VK_CONTROL) < 0) {
            SendMessageW(h, EM_SETSEL, 0, -1);
            return 0;
        }
    }
    if (m == WM_CHAR && (w == 13 || w == 27 || w == 1))
        return 0;
    return DefSubclassProc(h, m, w, l);
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_NCCALCSIZE:
        if (w && IsZoomed(h)) {
            MONITORINFO info = {};
            info.cbSize = sizeof(info);
            GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &info);
            reinterpret_cast<NCCALCSIZE_PARAMS *>(l)->rgrc[0] = info.rcWork;
        }
        return 0;
    case WM_GETMINMAXINFO: {
        auto p = reinterpret_cast<MINMAXINFO *>(l);
        p->ptMinTrackSize = {px(680), px(460)};
        return 0;
    }
    case WM_NCHITTEST: {
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        ScreenToClient(h, &p);
        if (!IsZoomed(h)) {
            bool left = p.x < px(6), right = p.x >= px(width - 6), top = p.y < px(6),
                 bottom = p.y >= px(height - 6);
            if (top)
                return left ? HTTOPLEFT : right ? HTTOPRIGHT : HTTOP;
            if (bottom)
                return left ? HTBOTTOMLEFT : right ? HTBOTTOMRIGHT : HTBOTTOM;
            if (left || right)
                return left ? HTLEFT : HTRIGHT;
        }
        if (!mode && atPoint(p.x, p.y) < 0 && (p.x < px(side) || p.y < px(8) || p.y >= px(height - 8)))
            return HTCAPTION;
        return HTCLIENT;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_DWMCOMPOSITIONCHANGED:
    case WM_SETTINGCHANGE:
        applyGlass(h);
        break;
    case WM_PAINT:
        paint(h);
        return 0;
    case WM_CTLCOLOREDIT:
        SetTextColor(HDC(w), RGB(245, 244, 249));
        SetBkColor(HDC(w), RGB(20, 18, 21));
        return LRESULT(field);
    case WM_COMMAND:
        if (HWND(l) == edit && HIWORD(w) == EN_CHANGE && mode) {
            choice = 0;
            suggestions();
        }
        return 0;
    case WM_DPICHANGED: {
        dpi = HIWORD(w) / 96.f;
        auto r = reinterpret_cast<RECT *>(l);
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        fonts();
        layout();
        return 0;
    }
    case WM_MOVE:
        if (controller)
            controller->NotifyParentWindowPositionChanged();
        return 0;
    case WM_SIZE: {
        static bool minimized = false;
        bool next = w == SIZE_MINIMIZED;
        if (next != minimized) {
            minimized = next;
            if (next)
                SetTimer(h, 34, 15030, nullptr);
            else
                KillTimer(h, 34);
            ComPtr<ICoreWebView2_19> v19;
            if (web && SUCCEEDED(web.As(&v19)))
                v19->put_MemoryUsageTargetLevel(next ? COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_LOW
                                                     : COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_NORMAL);
            enqueue(Event(next ? 32 : 33));
        }
        layout();
        return 0;
    }
    case WM_TIMER:
        KillTimer(h, w);
        if (w == 31 || w == 34)
            enqueue(Event(w));
        if (w == 35) {
            pendingBlur = false;
            updateView();
            redraw();
        }
        if (w == 36 && mode)
            animateChoice();
        return 0;
    case WM_CLOSE:
        enqueue(Event(0));
        return 0;
    case WM_MOUSELEAVE:
        mx = my = hover = -1;
        redraw();
        return 0;
    case WM_MOUSEMOVE: {
        if (mode && mx == GET_X_LPARAM(l) && my == GET_Y_LPARAM(l))
            return 0;
        mx = GET_X_LPARAM(l);
        my = GET_Y_LPARAM(l);
        TRACKMOUSEEVENT track = {sizeof(track), TME_LEAVE, h, 0};
        TrackMouseEvent(&track);
        int i = atPoint(mx, my);
        SetCursor(LoadCursorW(nullptr, i >= 0 ? IDC_HAND : IDC_ARROW));
        if (i != hover) {
            hover = i;
            if (mode) {
                if (i >= 0 && hits[i].action == 80) {
                    selectChoice(hits[i].index);
                }
            } else {
                RECT r{0, 0, px(side), px(height)};
                InvalidateRect(h, &r, FALSE);
            }
        }
        return 0;
    }
    case WM_NCMOUSEMOVE:
        if (hover >= 0) {
            hover = mx = my = -1;
            redraw();
        }
        break;
    case WM_MOUSEWHEEL:
        if (!mode && sidebar) {
            offset = std::clamp(offset - GET_WHEEL_DELTA_WPARAM(w) * .65f, 0.f, limit);
            redraw();
        }
        return 0;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONUP:
    case WM_MBUTTONUP: {
        int i = atPoint(GET_X_LPARAM(l), GET_Y_LPARAM(l));

        if (i < 0) {
            if (mode && !modal.Contains(GET_X_LPARAM(l) / dpi, GET_Y_LPARAM(l) / dpi))
                palette(0);
            return 0;
        }
        auto item = hits[i];
        if (m == WM_LBUTTONDOWN)
            click(item.action, item.index);
        else if (item.action == 1)
            click(m == WM_RBUTTONUP ? 5 : 2, item.index);
        else if (item.action == 4 && m == WM_RBUTTONUP)
            click(20, item.index);
        return 0;
    }
    case WM_APPCOMMAND: {
        int c = GET_APPCOMMAND_LPARAM(l);
        if (c == APPCOMMAND_BROWSER_BACKWARD || c == APPCOMMAND_BROWSER_FORWARD) {
            nav(c == APPCOMMAND_BROWSER_BACKWARD ? 53 : 54);
            return TRUE;
        }
        break;
    }
    }
    return DefWindowProcW(h, m, w, l);
}
extern "C" bool lumen_start(Bytes path, size_t n) {
    folder = wide(path, n);
    lockFile = CreateFileW((folder + L"\\session.lock").c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (lockFile == INVALID_HANDLE_VALUE) {
        auto old = FindWindowW(L"LumenBrowser", nullptr);
        if (old) {
            ShowWindow(old, SW_RESTORE);
            SetForegroundWindow(old);
        }
        return false;
    }
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
        return false;
    GdiplusStartupInput gd;
    if (GdiplusStartup(&token, &gd, nullptr) != Ok)
        return false;
    auto instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = proc;
    wc.hInstance = instance;
    wc.lpszClassName = L"LumenBrowser";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.style = CS_DBLCLKS;
    if (!RegisterClassExW(&wc))
        return false;
    RECT area;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    dpi = GetDpiForSystem() / 96.f;
    int w = std::min<int>(area.right - area.left - px(50), px(1300));
    int h = std::min<int>(area.bottom - area.top - px(50), px(865));
    win = CreateWindowExW(0, wc.lpszClassName, L"Lumen",
                          WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU |
                              WS_CLIPCHILDREN,
                          (area.left + area.right - w) / 2, (area.top + area.bottom - h) / 2, w, h, nullptr,
                          nullptr, instance, nullptr);
    if (!win)
        return false;
    dpi = GetDpiForWindow(win) / 96.f;
    DWORD dark = 1, round = 2;
    DwmSetWindowAttribute(win, 20, &dark, sizeof(dark));
    DwmSetWindowAttribute(win, 33, &round, sizeof(round));
    applyGlass(win);
    panel = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 0, 0, win,
                            nullptr, instance, nullptr);
    // GDI edit controls do not write an alpha channel. Give just the input
    // its own opaque surface so the system backdrop cannot bleed through.
    edit = CreateWindowExW(WS_EX_LAYERED, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, win, nullptr,
                           instance, nullptr);
    SetLayeredWindowAttributes(edit, 0, 255, LWA_ALPHA);
    field = CreateSolidBrush(RGB(20, 18, 21));
    fonts();
    SendMessageW(edit, EM_SETLIMITTEXT, 8192, 0);
    SetWindowSubclass(edit, editProc, 1, 0);
    layout();
    return true;
}
extern "C" void lumen_begin(U w, U i, U flags) {
    if (space != int(w)) {
        wall.reset();
        offset = 0;
    }
    reveal = reveal || space != int(w) || selected != int(i) || !(flags & 48);
    space = int(w);
    selected = int(i);
    sidebar = flags & 1;
    blocking = flags & 2;
    folded = flags & 4;
    paused = flags & 8;
    if (flags & 16)
        return;
    recent.clear();
    if (!(flags & 32)) {
        tabs.clear();
        favs.clear();
        spaces.clear();
    }
}
extern "C" void lumen_row(U k, Bytes name, size_t n, Bytes url, size_t m) {
    auto &list = k == 3 ? spaces : k == 4 ? favs : k == 17 ? recent : tabs;
    auto u = wide(url, m);
    auto host = clean(u);
    auto title = wide(name, n);
    if (title.empty() || title == u)
        title = host;
    if (k == 30 && current()) {
        tabs[selected] = {std::move(title), std::move(u), std::move(host), tabs[selected].pinned};
    } else
        list.push_back({std::move(title), std::move(u), std::move(host), k == 5});
}
extern "C" void lumen_present() {
    SetWindowTextW(win, current() ? (tabs[selected].name + L" · Lumen").c_str() : L"Lumen");
    if (side != (sidebar ? 248.f : 8.f) || !IsWindowVisible(win))
        layout();
    else {
        if (mode)
            suggestions();
        updateView();
        redraw();
    }
    if (!IsWindowVisible(win))
        ShowWindow(win, SW_SHOWNORMAL);
}
extern "C" void lumen_control(U code) {
    if (code == 31)
        SetTimer(win, 31, 650, nullptr);
    else if (code == 99)
        SetWindowTextW(win, L"Lumen · Could not save session");
    else
        click(int(code), 0);
}
static void pump() {
    MSG msg;
    if (GetMessageW(&msg, nullptr, 0, 0) <= 0) {
        enqueue(Event(0));
        return;
    }
    if (msg.message == WM_KEYDOWN) {
        if (accelerator(UINT(msg.wParam))) {
            if (mode)
                palette(0);
            keyEvent(UINT(msg.wParam));
            return;
        }
        if (!mode && msg.wParam == VK_F5) {
            nav(22);
            return;
        }
        if (!mode && msg.wParam == VK_ESCAPE && web) {
            web->Stop();
            return;
        }
    }
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
}
// The event remains pending for at most 180ms. COM callbacks must return
// before a controller is closed, including accelerator and popup callbacks.
static U captureScroll() {
    if (!web || loading || failed)
        return UINT64_MAX;
    struct Capture {
        bool ready = false;
        U y = UINT64_MAX;
    };
    auto result = std::make_shared<Capture>();
    auto hr = web->ExecuteScript(
        L"Math.max(0,Math.round(window.scrollY))",
        Callback<ICoreWebView2ExecuteScriptCompletedHandler>([result](HRESULT hr, LPCWSTR json) -> HRESULT {
            if (SUCCEEDED(hr) && json && iswdigit(json[0]))
                result->y = _wcstoui64(json, nullptr, 10);
            result->ready = true;
            return S_OK;
        }).Get());
    if (FAILED(hr))
        return UINT64_MAX;
    auto deadline = GetTickCount64() + 180;
    SetTimer(win, 98, 180, nullptr);
    while (!result->ready && GetTickCount64() < deadline)
        pump();
    KillTimer(win, 98);
    return result->y;
}
extern "C" U lumen_next(U *index, U *id, U *y, unsigned char *data, size_t n, unsigned char *title,
                        size_t m) {
    while (queue.empty())
        pump();
    auto e = std::move(queue.front());
    queue.pop_front();
    if (e.code == 0 || e.code == 1 || e.code == 3 || e.code == 4 || e.code == 7 || e.code == 10 ||
        e.code == 15 || e.code == 17 || e.code == 34 ||
        (e.code == 40 && ((e.index % 256) == 9 || e.index == 'H' || (e.index >= 49 && e.index <= 57)))) {
        e.owner = owner;
        e.y = captureScroll();
    }
    *index = e.index;
    *id = e.owner;
    *y = e.y;
    auto copy = [](unsigned char *dest, size_t size, const wstring &s) {
        auto b = utf8(s);
        if (b.size() >= size)
            b.clear();
        memcpy(dest, b.data(), b.size());
        dest[b.size()] = 0;
    };
    copy(data, n, e.text);
    copy(title, m, e.title);
    return e.code;
}
extern "C" void lumen_finish() {
    owner = 0;
    releaseView();
    env.Reset();
    wall.reset();
    preview.reset();
    DestroyWindow(win);
    DeleteObject(editFont);
    DeleteObject(field);
    GdiplusShutdown(token);
    CoUninitialize();
    CloseHandle(lockFile);
}
