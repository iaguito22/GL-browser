#pragma once
// Floating video. float_video.js draws the panel inside the video's own page; while that tab shows, nothing else is
// needed. On any other tab its sleeping view moves to a small window over the page area, where the video fills it,
// and moves back untouched when the tab returns. One floating video per window.

constexpr ULONGLONG FLOAT_MOVE_MS = 240;
static constexpr const wchar_t *kCorners[] = {L"tl", L"tr", L"bl", L"br"};

static ICoreWebView2 *floatWeb() {
    auto &f = ui->floater;
    if (!f.tab)
        return nullptr;
    if (ui->owner == f.tab && ui->web)
        return ui->web.Get();
    auto *k = keptTab(f.tab);
    return k ? k->web.Get() : nullptr;
}
static void floatRun(ICoreWebView2 *v, const wstring &call) {
    if (v)
        v->ExecuteScript((L"window.__glFloat?." + call).c_str(), nullptr);
}
static void floatMode(ICoreWebView2 *v, const wchar_t *mode) {
    auto &f = ui->floater;
    floatRun(v, wstring(mode) + L"('" + kCorners[f.corner] + L"'," + std::to_wstring(f.size) + L"," +
                    std::to_wstring(ui->dpi) + L"," + std::to_wstring(int(std::lround(f.width))) + L")");
}
// Only inject the 26.7 KB floatScript once a page actually has a <video> element (or when toggled).
static constexpr const wchar_t *kFloatProbeScript =
    L"(()=>{if(window!==top||window.__glFloat||window.__glFP)return;window.__glFP=1;"
    L"const ask=()=>{if(document.getElementsByTagName('video').length){window.__glFP=2;"
    L"window.chrome?.webview?.postMessage('glhasvideo');return true;}return false;};"
    L"if(!ask()){document.addEventListener('DOMContentLoaded',ask,{once:true});"
    L"addEventListener('load',ask,{once:true});"
    L"addEventListener('play',ask,{capture:true,once:true});}})()";

static void floatArmNow(ICoreWebView2 *v) {
    if (!v)
        return;
    v->ExecuteScript(floatScript, nullptr);
    auto q = [](const wchar_t *s) { return L"'" + jsEscape(T(s)) + L"'"; };
    floatRun(v, L"arm({float:" + q(L"Float") + L",note:" + q(L"This video is playing in a floating window") +
                    L",here:" + q(L"Back here") + L",close:" + q(L"Close") + L",back:" + q(L"Back to the tab") +
                    L",play:" + q(L"Play or pause") + L"})");
}

// The labels also switch the button on, so only full tabs offer it (a Glance sheet cannot float).
static void floatArm(ICoreWebView2 *v) {
    if (!v)
        return;
    v->ExecuteScript(kFloatProbeScript, nullptr);
}

// Where the window goes: a corner of the page area, matching the video's aspect ratio.
static float floatAspect() {
    const float a = ui->floater.aspect;
    return a > 0.f ? std::clamp(a, 0.4f, 3.0f) : (16.f / 9.f);
}
static RECT floatTarget() {
    auto &f = ui->floater;
    static constexpr float widths[] = {340.f, 440.f, 600.f};
    RectF a = cardRect(true);
    POINT at{px(a.X), px(a.Y)};
    ClientToScreen(ui->win, &at);
    const int aw = px(a.Width), ah = px(a.Height), m = px(18.f);
    const float ar = floatAspect();
    const float wantW = f.width > 0.f ? f.width : widths[f.size % 3];
    const int maxW = std::max(px(160.f), std::min(aw - 2 * m, int(std::lround((ah - 2 * m) * ar))));
    const int w = std::max(px(160.f), std::min(px(wantW), maxW));
    const int h = std::max(1, int(std::lround(w / ar)));
    const int x = at.x + ((f.corner & 1) ? aw - m - w : m), y = at.y + ((f.corner & 2) ? ah - m - h : m);
    return {x, y, x + w, y + h};
}
static void floatMoveTo(const RECT &r) {
    auto &f = ui->floater;
    SetWindowPos(f.win, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
    if (auto *k = keptTab(f.tab)) {
        k->controller->put_Bounds({0, 0, r.right - r.left, r.bottom - r.top});
        k->controller->NotifyParentWindowPositionChanged();
    }
}
static void floatPlace() {
    auto &f = ui->floater;
    if (f.out && !f.dragging && !f.resizing && !f.since && !IsIconic(ui->win))
        floatMoveTo(floatTarget());
}
static void floatGlide() {
    auto &f = ui->floater;
    GetWindowRect(f.win, &f.from);
    f.since = GetTickCount64();
    SetTimer(ui->win, TIMER_FLOAT, 15, nullptr);
}

static void floatHide() {
    auto &f = ui->floater;
    KillTimer(ui->win, TIMER_FLOAT);
    f.out = f.dragging = f.resizing = false;
    f.resizeEdges = 0;
    f.since = 0;
    if (f.win)
        ShowWindow(f.win, SW_HIDE);
}

static LRESULT CALLBACK floatProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_MOUSEACTIVATE)
        return MA_NOACTIVATE;
    if (m == WM_CLOSE)
        return 0;
    return DefWindowProcW(h, m, w, l);
}

// The tab was just put away: its view goes on in the small window.
static void floatOut(KeptView &k) {
    auto &f = ui->floater;
    if (!f.win) {
        static const bool registered = [] {
            WNDCLASSW wc{};
            wc.style = CS_DROPSHADOW;
            wc.lpfnWndProc = floatProc;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
            wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
            wc.lpszClassName = L"GLFloat";
            return RegisterClassW(&wc) != 0;
        }();
        if (registered)
            f.win = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"GLFloat", L"GL-browser",
                                    WS_POPUP | WS_CLIPCHILDREN, 0, 0, 0, 0, ui->win, nullptr,
                                    GetModuleHandleW(nullptr), nullptr);
        if (!f.win)
            return;
        const DWORD round = 2 /* DWMWCP_ROUND */;
        DwmSetWindowAttribute(f.win, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &round, sizeof(round));
        const COLORREF edge = RGB(70, 70, 78);
        DwmSetWindowAttribute(f.win, 34 /* DWMWA_BORDER_COLOR */, &edge, sizeof(edge));
    }
    const RECT r = floatTarget();
    SetWindowPos(f.win, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE);
    if (FAILED(k.controller->put_ParentWindow(f.win)))
        return;
    f.out = true;
    k.controller->put_ZoomFactor(1.0);
    floatMode(k.web.Get(), L"fill");
    floatMoveTo(r);
    k.controller->put_IsVisible(TRUE);
    ShowWindow(f.win, SW_SHOWNOACTIVATE);
}

// The view is on screen again as a tab.
static void floatIn() {
    if (!ui->floater.out || !ui->controller)
        return;
    ui->controller->put_ParentWindow(ui->panel);
    floatHide();
    floatMode(ui->web.Get(), L"dock");
}

// Forgets the float, putting an outside view back in its own pane. The page is not told.
static void floatDrop() {
    auto &f = ui->floater;
    if (f.out)
        if (auto *k = keptTab(f.tab)) {
            RECT r{};
            GetClientRect(k->pane, &r);
            k->controller->put_ParentWindow(k->pane);
            if (r.right > 0 && r.bottom > 0)
                k->controller->put_Bounds(r);
            k->controller->put_IsVisible(FALSE);
            k->quiet = GetTickCount64();
            SetTimer(ui->win, TIMER_KEEP, 1500, nullptr);
        }
    floatHide();
    f.tab = 0;
}
// Ends floating from the browser's side: the video goes back to its place in the page.
static void floatStop() {
    floatRun(floatWeb(), L"off(false)");
    floatDrop();
}

static void floatToggle() {
    auto &f = ui->floater;
    if (f.tab && f.tab != ui->owner)
        floatStop();
    else if (ui->web && !settingsTabActive()) {
        floatArmNow(ui->web.Get());
        floatRun(ui->web.Get(), L"toggle()");
    }
}

static void floatSelect(U tab) {
    for (size_t i = 0; i < ui->tabs.size(); ++i)
        if (ui->tabs[i].id == tab) {
            enqueue(Event(1, U(i)));
            return;
        }
}

static void floatParseAspect(const wstring &s) {
    try {
        const float a = std::stof(s);
        if (a > 0.1f && a < 10.f)
            ui->floater.aspect = std::clamp(a, 0.4f, 3.0f);
    } catch (...) {
    }
}
static void floatMessage(ICoreWebView2 *sender, const wstring &msg) {
    auto &f = ui->floater;
    if (msg.rfind(L"glfloat|", 0) != 0)
        return;
    const wstring body = msg.substr(8);
    KeptView *kept = nullptr;
    for (auto &k : ui->kept)
        if (k.web.Get() == sender)
            kept = &k;
    const U tab = sender == ui->web.Get() ? ui->owner : kept ? kept->tab : 0;
    if (!tab)
        return;
    if (body == L"on" || body.rfind(L"on|", 0) == 0) {
        if (tab != ui->owner)
            return;
        if (f.tab != tab)
            floatStop(); // the previous video goes back first
        f.tab = tab;
        if (body.size() > 3)
            floatParseAspect(body.substr(3));
        floatMode(sender, L"dock");
        return;
    }
    if (tab != f.tab)
        return;
    if (body.rfind(L"aspect|", 0) == 0 && body.size() > 7) {
        floatParseAspect(body.substr(7));
        if (f.out)
            floatPlace();
        return;
    }
    if (body == L"off") {
        floatDrop();
    } else if (body == L"back") {
        const int space = kept ? kept->space : ui->space;
        floatDrop();
        if (tab == ui->owner)
            return;
        SetForegroundWindow(ui->win);
        if (space == ui->space)
            floatSelect(tab);
        else {
            f.select = tab;
            enqueue(Event(3, U(space)));
        }
    } else if (body == L"drag" && f.out) {
        RECT r{};
        POINT at{};
        GetWindowRect(f.win, &r);
        GetCursorPos(&at);
        f.grab = {at.x - r.left, at.y - r.top};
        f.dragging = true;
        f.resizing = false;
        f.resizeEdges = 0;
        f.since = 0;
        SetTimer(ui->win, TIMER_FLOAT, 10, nullptr);
    } else if (body.rfind(L"resize|", 0) == 0 && body.size() > 7 && f.out) {
        const int edges = std::stoi(body.substr(7)) & 15;
        if (!edges)
            return;
        GetWindowRect(f.win, &f.resizeStart);
        GetCursorPos(&f.resizeCursor);
        f.resizeEdges = edges;
        f.resizing = true;
        f.dragging = false;
        f.since = 0;
        SetTimer(ui->win, TIMER_FLOAT, 10, nullptr);
    } else if (body.rfind(L"place|", 0) == 0 && body.size() >= 10) {
        for (int c = 0; c < 4; ++c)
            if (body.compare(6, 2, kCorners[c]) == 0)
                f.corner = c;
        f.size = std::clamp(int(body[9] - L'0'), 0, 2);
        if (body.size() > 11 && body[10] == L'|') {
            int cw = 0;
            try {
                cw = std::stoi(body.substr(11));
            } catch (...) {
                cw = 0;
            }
            f.width = cw > 0 ? float(std::clamp(cw, 160, 2400)) : 0.f;
        }
        if (f.out)
            floatGlide();
    }
}

static void floatTick() {
    auto &f = ui->floater;
    if (!f.out) {
        KillTimer(ui->win, TIMER_FLOAT);
        return;
    }
    RECT r{};
    GetWindowRect(f.win, &r);
    const int button = GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;
    if (f.resizing) {
        POINT at{};
        GetCursorPos(&at);
        if (GetAsyncKeyState(button) < 0) {
            RectF a = cardRect(true);
            const int aw = px(a.Width), ah = px(a.Height), m = px(18.f);
            const float ar = floatAspect();
            const int minW = px(160.f);
            const int maxW = std::max(minW, std::min(aw - 2 * m, int(std::lround((ah - 2 * m) * ar))));
            const int r0w = f.resizeStart.right - f.resizeStart.left;
            const int dx = at.x - f.resizeCursor.x, dy = at.y - f.resizeCursor.y;
            const int e = f.resizeEdges;
            int dwX = 0, dwY = 0;
            const bool hasX = (e & 3) != 0, hasY = (e & 12) != 0;
            if (e & 1)
                dwX = -dx;
            else if (e & 2)
                dwX = dx;
            if (e & 4)
                dwY = int(std::lround(-dy * ar));
            else if (e & 8)
                dwY = int(std::lround(dy * ar));
            const int dw = (hasX && hasY) ? (std::abs(dwX) >= std::abs(dwY) ? dwX : dwY) : (hasX ? dwX : dwY);
            const int nw = std::clamp(r0w + dw, minW, maxW);
            const int nh = std::max(1, int(std::lround(nw / ar)));
            const LONG left = (e & 1) ? f.resizeStart.right - nw : f.resizeStart.left;
            const LONG top = (e & 4) ? f.resizeStart.bottom - nh : f.resizeStart.top;
            f.width = float(nw) / std::max(0.5f, ui->dpi);
            floatMoveTo({left, top, left + nw, top + nh});
            return;
        }
        // Released: keep the new width and settle into the nearest corner.
        f.resizing = false;
        f.resizeEdges = 0;
        RectF a = cardRect(true);
        POINT mid{px(a.X + a.Width / 2), px(a.Y + a.Height / 2)};
        ClientToScreen(ui->win, &mid);
        f.corner = ((r.left + r.right) / 2 >= mid.x ? 1 : 0) | ((r.top + r.bottom) / 2 >= mid.y ? 2 : 0);
        floatGlide();
        return;
    }
    if (f.dragging) {
        POINT at{};
        GetCursorPos(&at);
        if (GetAsyncKeyState(button) < 0) {
            SetWindowPos(f.win, nullptr, at.x - f.grab.x, at.y - f.grab.y, 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            return;
        }
        // Released: it settles in the nearest corner of the page area.
        f.dragging = false;
        RectF a = cardRect(true);
        POINT mid{px(a.X + a.Width / 2), px(a.Y + a.Height / 2)};
        ClientToScreen(ui->win, &mid);
        f.corner = ((r.left + r.right) / 2 >= mid.x ? 1 : 0) | ((r.top + r.bottom) / 2 >= mid.y ? 2 : 0);
        floatGlide();
        return;
    }
    const float t = std::min(1.f, float(GetTickCount64() - f.since) / FLOAT_MOVE_MS);
    const float e = 1.f - (1.f - t) * (1.f - t) * (1.f - t);
    const RECT to = floatTarget();
    auto mix = [e](LONG a, LONG b) { return LONG(std::lround(a + (b - a) * e)); };
    floatMoveTo({mix(f.from.left, to.left), mix(f.from.top, to.top), mix(f.from.right, to.right),
                 mix(f.from.bottom, to.bottom)});
    if (t >= 1.f) {
        f.since = 0;
        KillTimer(ui->win, TIMER_FLOAT);
        floatMode(floatWeb(), L"fill");
    }
}

static void attachFloat(ICoreWebView2 *v) {
    EventRegistrationToken t;
    v->add_WebMessageReceived(routed<ICoreWebView2WebMessageReceivedEventHandler>(
                                  [](ICoreWebView2 *sender, auto *a) -> HRESULT {
                                      LPWSTR text = nullptr;
                                      if (SUCCEEDED(a->TryGetWebMessageAsString(&text)) && text) {
                                          if (wcscmp(text, L"glgesture") == 0)
                                              ui->lastRealGestureTick = GetTickCount64();
                                          else if (wcscmp(text, L"glhasvideo") == 0)
                                              floatArmNow(sender);
                                          else
                                              floatMessage(sender, text);
                                      }
                                      CoTaskMemFree(text);
                                      return S_OK;
                                  })
                                  .Get(),
                              &t);
    v->add_ContentLoading(routed<ICoreWebView2ContentLoadingEventHandler>([](ICoreWebView2 *sender, auto *) -> HRESULT {
                              if (sender == floatWeb()) // a new document has no floating video
                                  floatDrop();
                              floatArm(sender);
                              return S_OK;
                          })
                              .Get(),
                          &t);
}
