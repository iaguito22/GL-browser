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
                    std::to_wstring(ui->dpi) + L")");
}
// The labels also switch the button on, so only full tabs offer it (a Glance sheet cannot float).
static void floatArm(ICoreWebView2 *v) {
    auto q = [](const wchar_t *s) { return L"'" + jsEscape(T(s)) + L"'"; };
    floatRun(v, L"arm({float:" + q(L"Float") + L",note:" + q(L"This video is playing in a floating window") +
                    L",here:" + q(L"Back here") + L",close:" + q(L"Close") + L",back:" + q(L"Back to the tab") +
                    L",play:" + q(L"Play or pause") + L"})");
}

// Where the window goes: a corner of the page area, 16:9.
static RECT floatTarget() {
    auto &f = ui->floater;
    static constexpr float widths[] = {340.f, 440.f, 600.f};
    RectF a = cardRect(true);
    POINT at{px(a.X), px(a.Y)};
    ClientToScreen(ui->win, &at);
    const int aw = px(a.Width), ah = px(a.Height), m = px(18.f);
    const int w = std::max(px(160.f), std::min(px(widths[f.size % 3]), aw - 2 * m)), h = w * 9 / 16;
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
    if (f.out && !f.dragging && !f.since && !IsIconic(ui->win))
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
    f.out = f.dragging = false;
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
    else if (ui->web && !settingsTabActive())
        floatRun(ui->web.Get(), L"toggle()");
}

static void floatSelect(U tab) {
    for (size_t i = 0; i < ui->tabs.size(); ++i)
        if (ui->tabs[i].id == tab) {
            enqueue(Event(1, U(i)));
            return;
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
    if (body == L"on") {
        if (tab != ui->owner)
            return;
        if (f.tab != tab)
            floatStop(); // the previous video goes back first
        f.tab = tab;
        floatMode(sender, L"dock");
        return;
    }
    if (tab != f.tab)
        return;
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
        f.since = 0;
        SetTimer(ui->win, TIMER_FLOAT, 10, nullptr);
    } else if (body.rfind(L"place|", 0) == 0 && body.size() == 10) {
        for (int c = 0; c < 4; ++c)
            if (body.compare(6, 2, kCorners[c]) == 0)
                f.corner = c;
        f.size = std::clamp(int(body[9] - L'0'), 0, 2);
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
    if (f.dragging) {
        const int button = GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;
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
                                      if (SUCCEEDED(a->TryGetWebMessageAsString(&text)) && text)
                                          floatMessage(sender, text);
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
