#include "webview.hpp"
#include <commctrl.h>
#include "chrome.hpp"
#include "live.hpp"

static HANDLE lockFile = INVALID_HANDLE_VALUE;
static int lastTabRowAdded = -1;

// comdlg32 is loaded only for Export and Import.
struct OpenFileNameMinW {
    DWORD lStructSize;
    HWND hwndOwner;
    HINSTANCE hInstance;
    LPCWSTR lpstrFilter;
    LPWSTR lpstrCustomFilter;
    DWORD nMaxCustFilter;
    DWORD nFilterIndex;
    LPWSTR lpstrFile;
    DWORD nMaxFile;
    LPWSTR lpstrFileTitle;
    DWORD nMaxFileTitle;
    LPCWSTR lpstrInitialDir;
    LPCWSTR lpstrTitle;
    DWORD Flags;
    WORD nFileOffset;
    WORD nFileExtension;
    LPCWSTR lpstrDefExt;
    LPARAM lCustData;
    void *lpfnHook;
    LPCWSTR lpTemplateName;
    void *pvReserved;
    DWORD dwReserved;
    DWORD FlagsEx;
};
static bool promptSyncFile(bool save, wstring &outPath) {
    HMODULE mod = LoadLibraryW(L"comdlg32.dll");
    if (!mod)
        return false;
    auto fn = reinterpret_cast<BOOL(WINAPI *)(OpenFileNameMinW *)>(
        reinterpret_cast<void *>(GetProcAddress(mod, save ? "GetSaveFileNameW" : "GetOpenFileNameW")));
    wchar_t file[MAX_PATH] = L"";
    if (save)
        wcscpy_s(file, L"gl-sync.json");
    OpenFileNameMinW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = win;
    ofn.lpstrFilter = L"JSON Files (*.json)\0*.json\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = save ? L"Export GL-browser Sync JSON" : L"Import GL-browser Sync JSON";
    ofn.lpstrDefExt = L"json";
    ofn.Flags = (save ? 0x00000002 : 0x00001000) | 0x00000800 | 0x00080000; // OVERWRITEPROMPT / FILEMUSTEXIST | PATHMUSTEXIST | EXPLORER
    bool ok = fn && fn(&ofn);
    FreeLibrary(mod);
    if (ok)
        outPath = file;
    return ok;
}

static bool copyTextToClipboard(const wstring &text) {
    if (text.empty())
        return false;
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!mem)
        return false;
    bool copied = false;
    if (void *p = GlobalLock(mem)) {
        memcpy(p, text.c_str(), bytes);
        GlobalUnlock(mem);
        if (OpenClipboard(win)) {
            copied = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, mem);
            CloseClipboard();
        }
    }
    if (!copied)
        GlobalFree(mem);
    return copied;
}

// Puts the keyboard where the user expects it: the text field on screen, else the page, else the window.
static void restoreFocus() {
    if (GetActiveWindow() != win)
        return;
    if (HWND f = activeField())
        SetFocus(f);
    else if (peekOpen && peekController && !mode && !modalClosing)
        peekController->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
    else if (mode || modalClosing || !controller || !IsWindowVisible(panel))
        SetFocus(win);
    else
        controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}

static bool closeTopOverlay() {
    if (contextOpen) {
        closeContextMenu();
    } else if (shieldOpen || downloadsOpen) {
        shieldOpen = downloadsOpen = false;
        redraw();
    } else if (mode) {
        palette(0);
    } else if (findOpen) {
        closeFind();
    } else if (settingsTabActive()) {
        enqueue(Event(2, selected));
    } else if (peekOpen) {
        closePeek();
        restoreFocus();
    } else {
        return false;
    }
    return true;
}

static ULONGLONG caretSince = 0;
static void pokeCaret() {
    caretOn = true;
    caretSince = GetTickCount64();
    SetTimer(win, TIMER_CARET, 530, nullptr);
    redraw();
}
static void accept(int i);
static void moveChoice(int d) {
    int n = mode == MODE_HISTORY ? int(filteredHistoryIndices.size()) : int(rows.size());
    if (!n)
        return;
    selectChoice((choice + d + n) % n);
    if (mode == MODE_HISTORY)
        scrollHistoryTo(choice);
}
static LRESULT CALLBACK fieldProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    const bool shift = GetKeyState(VK_SHIFT) < 0;
    if (m == WM_GETDLGCODE)
        return DLGC_WANTALLKEYS;
    if (m == WM_KEYDOWN) {
        if (w == VK_ESCAPE) {
            closeTopOverlay();
            return 0;
        }
        if (w == VK_RETURN) {
            if (h == findEdit)
                runFind(!shift, false);
            else
                accept(choice);
            return 0;
        }
        if (w == 'A' && GetKeyState(VK_CONTROL) < 0) {
            SendMessageW(h, EM_SETSEL, 0, -1);
            return 0;
        }
        if (h == edit && (w == VK_UP || w == VK_DOWN || w == VK_TAB)) {
            moveChoice(w == VK_UP || (w == VK_TAB && shift) ? -1 : 1);
            return 0;
        }
    }
    if (m == WM_CHAR && w == 127) { // Ctrl+Backspace deletes the previous word
        DWORD a = 0, b = 0;
        SendMessageW(h, EM_GETSEL, WPARAM(&a), LPARAM(&b));
        auto text = fieldText(h);
        if (a == b) {
            while (a > 0 && iswspace(text[a - 1]))
                --a;
            while (a > 0 && !iswspace(text[a - 1]))
                --a;
        }
        SendMessageW(h, EM_SETSEL, a, b);
        SendMessageW(h, EM_REPLACESEL, TRUE, LPARAM(L""));
        return 0;
    }
    if (m == WM_CHAR && (w == 1 || w == 9 || w == 13 || w == 27))
        return 0;
    auto res = DefSubclassProc(h, m, w, l);
    if (m == WM_KEYDOWN || m == WM_CHAR || m == EM_SETSEL || m == WM_SETFOCUS || m == WM_KILLFOCUS)
        pokeCaret();
    return res;
}
// Invisible EDIT: drawField() paints the text, this handles typing, IME, undo and the clipboard.
static HWND makeField() {
    HWND h = CreateWindowExW(WS_EX_LAYERED, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, win, nullptr,
                             GetModuleHandleW(nullptr), nullptr);
    SetLayeredWindowAttributes(h, 0, 0, LWA_ALPHA);
    SendMessageW(h, WM_SETFONT, WPARAM(fieldFont), FALSE);
    SendMessageW(h, EM_SETLIMITTEXT, 8192, 0);
    SetWindowSubclass(h, fieldProc, 1, 0);
    return h;
}

static void openFind() {
    if (!web || mode || paused)
        return;
    shieldOpen = downloadsOpen = false;
    closeContextMenu();
    if (!findEdit) // created after the command bar field, which automation expects to find first
        findEdit = makeField();
    findOpen = true;
    ShowWindow(findEdit, SW_SHOWNOACTIVATE);
    SetFocus(findEdit);
    SendMessageW(findEdit, EM_SETSEL, 0, -1);
    if (GetWindowTextLengthW(findEdit))
        runFind(true, true);
    redraw();
}

static void closeFind() {
    if (!findOpen)
        return;
    findOpen = false;
    KillTimer(win, TIMER_FIND_DEBOUNCE);
    stopFind();
    restoreFocus();
    if (findEdit)
        ShowWindow(findEdit, SW_HIDE);
    redraw();
}

static void printPage() {
    ComPtr<ICoreWebView2_16> v16;
    if (web && !paused && SUCCEEDED(web.As(&v16)))
        v16->ShowPrintUI(COREWEBVIEW2_PRINT_DIALOG_KIND_BROWSER);
}

static void applyGlass(HWND window) {
    HIGHCONTRASTW contrast = {};
    contrast.cbSize = sizeof(contrast);
    SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0);
    const bool highContrast = (contrast.dwFlags & HCF_HIGHCONTRASTON) != 0;
    const bool wantGlass = !highContrast && settingsState.transparency;
    DWM_SYSTEMBACKDROP_TYPE material = wantGlass ? DWMSBT_TRANSIENTWINDOW : DWMSBT_NONE;
    HRESULT hr = DwmSetWindowAttribute(window, DWMWA_SYSTEMBACKDROP_TYPE, &material, sizeof(material));
    glass = wantGlass && SUCCEEDED(hr);
    MARGINS margins = glass ? MARGINS{-1, -1, -1, -1} : MARGINS{1, 1, 1, 1};
    if (FAILED(DwmExtendFrameIntoClientArea(window, &margins)))
        glass = false;
    InvalidateRect(window, nullptr, FALSE);
}

static void placePane(HWND h, ICoreWebView2Controller *c, const RectF &r, float radius, bool flush,
                      const vector<Hole> &holes, PaneState &state, bool clipToFrame = false) {
    if (!h)
        return;
    RECT at{px(r.X), px(r.Y), px(r.GetRight()), px(r.GetBottom())};
    int w = std::max<int>(1, at.right - at.left), ht = std::max<int>(1, at.bottom - at.top);
    if (!EqualRect(&at, &state.at)) {
        state.at = at;
        SetWindowPos(h, nullptr, at.left, at.top, w, ht, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
        if (c && (IsWindowVisible(h) || (h == panel && covering)))
            c->put_Bounds({0, 0, w, ht});
    }
    int d = px(radius * 2.f);
    int winW = 0, winH = 0;
    if (clipToFrame && win) {
        RECT cr{};
        GetClientRect(win, &cr);
        winW = cr.right;
        winH = cr.bottom;
    }
    vector<int> shape{w, ht, d, flush ? settingsState.tabLayout + 1 : 0, clipToFrame ? 1 : 0, winW, winH,
                      int(at.left), int(at.top)};
    for (const auto &o : holes) {
        RectF cutout = o.rect;
        cutout.Intersect(r);
        if (cutout.Width > 0.f)
            shape.insert(shape.end(), {px(o.rect.X) - int(at.left), px(o.rect.Y) - int(at.top),
                                       px(o.rect.GetRight()) - int(at.left), px(o.rect.GetBottom()) - int(at.top),
                                       px(o.radius * 2.f)});
    }
    if (shape == state.shape)
        return;
    HRGN rgn = nullptr;
    auto combine = [&](HRGN part, int op) {
        if (!part)
            return;
        CombineRgn(rgn, rgn, part, op);
        DeleteObject(part);
    };
    if (d > 0 || clipToFrame || shape.size() > 9)
        rgn = d > 0 ? CreateRoundRectRgn(0, 0, w + 1, ht + 1, d, d) : CreateRectRgn(0, 0, w, ht);
    if (flush && d > 0) {
        // Edge-to-edge pages only round the side that meets the chrome.
        int half = std::max(1, d / 2 + 2);
        combine(isHorizontal()     ? CreateRectRgn(0, std::min(ht, half), w + 1, ht + 1)
                : isRightSidebar() ? CreateRectRgn(0, 0, std::max(0, w - half), ht + 1)
                                   : CreateRectRgn(std::min(w, half), 0, w + 1, ht + 1),
                RGN_OR);
    }
    if (clipToFrame && winW > 2 && winH > 2) {
        // Leave the outer 1 px and DWM's 8 DIP rounded corners uncovered so the native window border stays crisp.
        // CreateRoundRectRgn treats its bottom-right edges like a 1-px-smaller box, hence winW/winH instead of -1.
        int fd = px(15.f);
        combine(CreateRoundRectRgn(1 - int(at.left), 1 - int(at.top), winW - int(at.left),
                                   winH - int(at.top), fd, fd),
                RGN_AND);
    }
    for (size_t i = 9; i + 4 < shape.size(); i += 5)
        combine(CreateRoundRectRgn(shape[i], shape[i + 1], shape[i + 2] + 1, shape[i + 3] + 1, shape[i + 4], shape[i + 4]),
                RGN_DIFF);
    if (!SetWindowRgn(h, rgn, TRUE) && rgn)
        DeleteObject(rgn);
    state.shape = std::move(shape);
}

static bool laidOutSplit = false;
static void layoutPanelOnly() {
    if (!panel || IsIconic(win))
        return;
    static PaneState splitState, peekState;
    RectF a = cardRect(true), b;
    const bool windowRound = windowFloating();
    laidOutSplit = splitActive();
    const bool flush = sidebar && !laidOutSplit && activeCardPadding() <= 0.5f;
    const float radius = sidebar ? cardRadius() : (windowRound ? 7.f : 0.f);
    if (laidOutSplit) {
        splitPanes(cardRect(true), a, b);
        splitDividerX = a.GetRight() + SPLIT_GAP * 0.5f;
    }
    auto holes = chromeHoles();
    if (!sidebar) {
        if (!isHorizontal() && side > activeCardPadding())
            holes.push_back({{sidebarOriginX(), 0, side, height}, 0});
        if (cardRect().Y > a.Y)
            holes.push_back({{0, 0, width, cardRect().Y}, 0});
    }
    placePane(panel, controller.Get(), a, radius, flush, holes, panelState, windowRound);
    if (laidOutSplit)
        placePane(splitPanel, splitController.Get(), b, radius, false, holes, splitState, windowRound);
    if (peekOpen) {
        RectF r = peekRect();
        if (!holes.empty())
            holes.erase(holes.begin(), holes.begin() + 3); // sheet and two controls
        placePane(peekPanel, peekController.Get(), r, peekRadius(), false, holes,
                  peekState, windowRound);
    }
}

static bool windowActive = false;
static void watchEdges() {
    // Watch for the pointer only in the active window, while there is hidden chrome it can bring back.
    static bool watching = false;
    // A maximised page can reach the top of the screen, so the drag strip there needs watching too.
    const bool watch = windowActive && ((!isHorizontal() && (IsZoomed(win) || !sidebar)) || (!sidebar && settingsState.sidebarAutoReveal));
    if (watch != watching) {
        watching = watch;
        if (watch)
            SetTimer(win, TIMER_EDGE, 60, nullptr);
        else
            KillTimer(win, TIMER_EDGE);
    }
}

static void layout() {
    if (!panel || !edit || IsIconic(win))
        return;
    RECT r;
    GetClientRect(win, &r);
    width = r.right / dpi;
    height = r.bottom / dpi;
    float targetSide = !isHorizontal() && chromeShown() ? activeSidebarWidth() : activeCardPadding();
    float targetTop = isHorizontal() && chromeShown() ? HORIZ_BAR_H : 0.f;
    watchEdges();
    sideSpring.target = targetSide;
    topBarSpring.target = targetTop;
    bool snapNow = !effectiveAnim() || !IsWindowVisible(win) || lastTabLayoutMode != settingsState.tabLayout;
    if (lastTabLayoutMode != settingsState.tabLayout) {
        lastTabLayoutMode = settingsState.tabLayout;
        tabPillValid = false;
    }
    if (snapNow) {
        sideSpring.snap(targetSide);
        side = targetSide;
        topBarSpring.snap(targetTop);
    } else if (std::abs(sideSpring.pos - targetSide) > 0.35f ||
               std::abs(topBarSpring.pos - targetTop) > 0.25f) {
        kickAnim();
    } else {
        side = targetSide;
    }
    layoutPanelOnly();
    if (mode)
        suggestions();
    updateView();
    redraw();
}

static void fonts() {
    HFONT old = fieldFont;
    fieldFont = CreateFontW(-px(17.5f), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                            L"Segoe UI");
    for (HWND h : {edit, findEdit})
        if (h)
            SendMessageW(h, WM_SETFONT, WPARAM(fieldFont), FALSE);
    if (old)
        DeleteObject(old);
}

static void kickAnim() {
    animAgain = true; // also keeps a tick alive when drawing its last frame started something new
    if (animActive || minimized || !win)
        return;
    lastQpcSec = nowSec();
    animActive = true;
    while (gpu.frameReady && WaitForSingleObject(gpu.frameReady, 0) == WAIT_OBJECT_0) // forget old frames
        gpu.frameCredit = true;
    // pump() paces frames; the timer only matters inside system loops such as moving or resizing.
    SetTimer(win, TIMER_ANIM, 15, nullptr);
}

static void tickAnim() {
    double now = nowSec();
    float dt = std::clamp(float(now - lastQpcSec), 0.001f, 0.05f);
    lastQpcSec = now;
    bool more = false;
    if (welcome::tick(now))
        more = true;
    bool anyDirty = animDirty || more;
    animDirty = animAgain = false;
    if (glidesMoving()) {
        stepGlides(dt);
        anyDirty = true;
    }
    auto spring = [&](Spring &sp) {
        bool moving = sp.step(dt);
        anyDirty |= moving;
        more |= moving;
        return moving;
    };

    if (sideSpring.step(dt)) {
        side = sideSpring.pos;
        layoutPanelOnly();
        anyDirty = true;
        more = true;
    } else if (side != sideSpring.target) {
        side = sideSpring.target;
        layoutPanelOnly();
        anyDirty = true;
    }

    if (!topEdgeSpring.settled()) {
        more |= topEdgeSpring.step(dt);
        layoutPanelOnly();
        anyDirty = true;
    }

    if (topBarSpring.step(dt)) {
        layoutPanelOnly();
        anyDirty = true;
        more = true;
    } else if (std::abs(topBarSpring.pos - topBarSpring.target) > 0.01f) {
        topBarSpring.pos = topBarSpring.target;
        layoutPanelOnly();
        anyDirty = true;
    }

    // The opening animation starts once the page behind it has been captured.
    if (pendingCaptures && mode) {
        more = true;
    } else {
        bool moved = !modalSpring.settled();
        if (!spring(modalSpring) && modalClosing) {
            finishModal();
            anyDirty = true;
        }
        anyDirty |= moved;
    }
    for (Spring *sp : {&rowSpring, &settingsCatSpring, &popSpring}) {
        anyDirty |= !sp->settled();
        spring(*sp);
    }
    if (tabPillValid) {
        anyDirty |= !tabPillSpring.settled();
        spring(tabPillSpring);
    }
    for (auto &ws : hTabWidthSprings) {
        anyDirty |= !ws.settled();
        spring(ws);
    }

    // Wheel scrolling, and scrollbars that fade out after 0.8 s.
    float scrollEase = 1.f - expf(-16.f * dt);
    if (std::abs(scrollTarget - offset) > 0.2f) {
        offset += (scrollTarget - offset) * scrollEase;
        if (std::abs(scrollTarget - offset) <= 0.2f)
            offset = scrollTarget;
        else
            more = true;
        tabPillValid = false;
        anyDirty = true;
    }
    if (std::abs(historyScrollTarget - historyOffset) > 0.2f) {
        historyOffset += (historyScrollTarget - historyOffset) * scrollEase;
        if (std::abs(historyScrollTarget - historyOffset) <= 0.2f)
            historyOffset = historyScrollTarget;
        else
            more = true;
        anyDirty = true;
    }
    if (std::abs(settingsScrollTarget - settingsOffset) > 0.2f) {
        settingsOffset += (settingsScrollTarget - settingsOffset) * scrollEase;
        if (std::abs(settingsScrollTarget - settingsOffset) <= 0.2f)
            settingsOffset = settingsScrollTarget;
        else
            more = true;
        anyDirty = true;
    }

    auto tickScrollbarAlpha = [&](float &alphaVal, double lastSec, bool active) {
        if (!active) {
            if (alphaVal > 0.01f) {
                alphaVal = 0.f;
                anyDirty = true;
            }
            return;
        }
        double idle = now - lastSec;
        float goal = idle < 0.8 ? 1.f : 0.f;
        float fadeEase = goal > alphaVal ? (1.f - expf(-20.f * dt)) : (1.f - expf(-6.f * dt));
        if (std::abs(alphaVal - goal) > 0.01f) {
            alphaVal += (goal - alphaVal) * fadeEase;
            if (std::abs(alphaVal - goal) <= 0.01f)
                alphaVal = goal;
            else
                more = true;
            anyDirty = true;
        } else if (goal == 1.f) {
            more = true; // keep ticking to fade out after 800ms
        }
    };
    float ox = sidebarOriginX();
    bool sbHot = isSidebarLayout() && !mode && limit > 0.f && (mx / dpi) >= ox + side - 12.f &&
                 (mx / dpi) <= ox + side;
    if (sbHot)
        scrollLastSec = now;
    tickScrollbarAlpha(scrollBarAlpha, scrollLastSec, isSidebarLayout() && !mode && limit > 0.f);
    tickScrollbarAlpha(historyScrollBarAlpha, historyScrollLastSec, mode == MODE_HISTORY && historyLimit > 0.f);
    tickScrollbarAlpha(settingsScrollBarAlpha, settingsScrollLastSec,
                       settingsOpen() && settingsLimit > 0.f);

    float twGoal = sbHot ? 5.f : 2.5f;
    if (std::abs(scrollThumbW - twGoal) > 0.05f) {
        scrollThumbW += (twGoal - scrollThumbW) * scrollEase;
        if (std::abs(scrollThumbW - twGoal) <= 0.05f)
            scrollThumbW = twGoal;
        else
            more = true;
        anyDirty = true;
    }

    // Split View divider hover bloom.
    bool divHot = splitActive() && !mode &&
                  (draggingSplit || (mx >= 0 && std::abs(mx / dpi - splitDividerX) <= 14.f));
    float divGoal = divHot ? 1.f : 0.f;
    if (std::abs(splitHoverAlpha - divGoal) > 0.01f) {
        splitHoverAlpha += (divGoal - splitHoverAlpha) * scrollEase;
        if (std::abs(splitHoverAlpha - divGoal) <= 0.01f)
            splitHoverAlpha = divGoal;
        else
            more = true;
        anyDirty = true;
    }

    if (spaceBlend < 1.f) {
        spaceBlend = std::min(1.f, spaceBlend + dt * 3.8f);
        anyDirty = true;
        if (spaceBlend < 1.f)
            more = true;
    }

    if (bgFade < 1.f) {
        bgFade = std::min(1.f, bgFade + dt * 4.2f);
        anyDirty = true;
        if (bgFade < 1.f)
            more = true;
    }

    float ease = 1.f - expf(-16.f * dt);
    float trafX0 = isHorizontal()     ? (width - 78.f)
                   : isRightSidebar() ? (ox + side - 76.f)
                                      : (ox + 8.f);
    float trafY0 = isHorizontal() ? 6.f : 12.f;
    bool tTarget = !mode && RectF{trafX0, trafY0, 76.f, 28.f}.Contains(mx / dpi, my / dpi);
    float tGoal = tTarget ? 1.f : 0.f;
    if (std::abs(trafficHover - tGoal) > 0.008f) {
        trafficHover += (tGoal - trafficHover) * ease;
        if (std::abs(trafficHover - tGoal) <= 0.008f)
            trafficHover = tGoal;
        else
            more = true;
        anyDirty = true;
    }
    int favLay = std::clamp(settingsState.favLayout, 0, 3);
    int cols = favLay == 0 ? 2 : (favLay == 1 ? 3 : 4);
    float tileH = favLay == 0 ? 58.f : (favLay == 1 ? 52.f : 40.f);
    float rowPitchF = tileH + 7.f;
    float gap = favLay == 2 ? 5.f : 7.f;
    float fw = (side - 20.f - gap * float(cols - 1)) / float(cols);
    for (int i = 0; i < 8; i++) {
        float goal = 0.f;
        if (!mode && isSidebarLayout() && favLay < 3 && i < int(favs.size())) {
            RectF r{ox + 10.f + float(i % cols) * (fw + gap), 99.f + float(i / cols) * rowPitchF, fw, tileH};
            if (!popoverOpen() && r.Contains(mx / dpi, my / dpi))
                goal = 1.f;
        }
        if (std::abs(favHover[i] - goal) > 0.008f) {
            favHover[i] += (goal - favHover[i]) * ease;
            if (std::abs(favHover[i] - goal) <= 0.008f)
                favHover[i] = goal;
            else
                more = true;
            anyDirty = true;
        }
    }

    // The sleeping moon breathes a couple of times, then rests so a hibernated window costs no CPU.
    if (breathsLeft && paused && !minimized && !mode) {
        breathPhase += dt * 2.6f;
        if (breathPhase >= 7.8539816f) { // a full turn past the bright rest pose at pi/2
            breathPhase -= 6.2831853f;
            if (!--breathsLeft)
                breathPhase = 1.5707963f;
        }
        anyDirty = more = true;
    }

    if (anyDirty)
        renderChrome();

    if (!more && !animAgain) {
        KillTimer(win, TIMER_ANIM);
        animActive = false;
    }
}

namespace uia {
static void dialogOpened();
}
static void click(int a, int i);
static void nav(int k) {
    if (peekOpen && peekWeb) {
        if (k == 53)
            peekWeb->GoBack();
        else if (k == 54)
            peekWeb->GoForward();
        else
            peekWeb->Reload();
        return;
    }
    if (!web)
        return;
    if (k == 53)
        goHistory(-1);
    else if (k == 54)
        goHistory(1);
    else if (loading)
        web->Stop();
    else
        web->Reload();
}

static void accept(int i) {
    if (mode == MODE_HISTORY) {
        click(ACT_HIST_OPEN_ROW, i);
        return;
    }
    if (i < 0 || i >= int(rows.size()))
        return;
    auto row = rows[i];
    auto q = fieldText(edit);
    if (row.code == 19 && mode != 19) {
        click(ACT_SPACE_RENAME, space);
        return;
    }
    if (row.code != ACT_OPEN_SETTINGS && row.code != ACT_OPEN_HISTORY && row.code != ACT_OPEN_NEW_FOLDER)
        palette(0);
    if (row.code >= 150)
        click(row.code, row.index);
    else
        enqueue(Event(row.code, row.index, q));
}

static int atPoint(int x, int y) {
    for (int i = int(hits.size()) - 1; i >= 0; i--)
        if (hits[i].rect.Contains(x / dpi, y / dpi))
            return i;
    return -1;
}

static void updateSliderAt(int i, int xPx) {
    const auto &r = settingsSliderRects[i];
    const auto &def = kSliders[i];
    if (r.Width > 4.f)
        setSliderValue(i, def.lo + int(std::round(std::clamp((float(xPx) / dpi - r.X) / r.Width, 0.f, 1.f) *
                                                  float(def.hi - def.lo))));
}

static void setPickedColor() {
    if (selectedCornerIdx < 0 || selectedCornerIdx >= int(settingsState.bgColors.size()))
        return;
    settingsState.bgColors[size_t(selectedCornerIdx)] = hsvToRgb(pickerH, pickerS, pickerV);
    redraw();
}
static void updatePickerSVAt(int xPx, int yPx) {
    if (pickerSVRect.Width <= 4.f || pickerSVRect.Height <= 4.f)
        return;
    pickerS = std::clamp((float(xPx) / dpi - pickerSVRect.X) / pickerSVRect.Width, 0.f, 1.f);
    pickerV = std::clamp(1.f - (float(yPx) / dpi - pickerSVRect.Y) / pickerSVRect.Height, 0.f, 1.f);
    setPickedColor();
}

static void updatePickerHueAt(int xPx) {
    if (pickerHueRect.Width <= 4.f)
        return;
    float norm = std::clamp((float(xPx) / dpi - pickerHueRect.X) / pickerHueRect.Width, 0.f, 1.f);
    pickerH = norm * 359.5f;
    setPickedColor();
}

static void commitBgColors() {
    if (settingsState.bgPoints.size() != 2 * settingsState.bgColors.size())
        settingsState.bgPoints.clear();
    wstring patch = L"{\"bg_colors\":[";
    for (size_t i = 0; i < settingsState.bgColors.size(); ++i)
        patch += (i ? L",\"" : L"\"") + formatHexRGB(settingsState.bgColors[i]) + L"\"";
    patch += L"],\"bg_points\":[";
    for (size_t i = 0; i < settingsState.bgPoints.size(); ++i)
        patch += (i ? L"," : L"") + std::to_wstring(settingsState.bgPoints[i]);
    sendSetting(patch + L"]}");
}

static wstring readClipboardText() {
    if (!OpenClipboard(win))
        return {};
    wstring out;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        auto *p = static_cast<const wchar_t *>(GlobalLock(h));
        if (p) {
            out = p;
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return out;
}

static void openFolderContextMenu(int fi, float x, float y) {
    if (fi < 0 || fi >= int(folders.size()))
        return;
    U fid = folders[fi].id;
    vector<ContextItem> items = {
        {ACT_OPEN_RENAME_FOLDER, int(fid), L"Rename Folder", L"", L"\uE8AC", false},
        {ACT_OPEN_NEW_FOLDER, 0, L"New Folder", L"", L"\uE8F4", false},
        {27, int(fid), L"Delete Folder", L"", L"\uE74D", true},
    };
    openContextMenu(x, y, std::move(items));
}

static void openTabContextMenu(int tabIdx, float x, float y) {
    if (tabIdx < 0 || tabIdx >= int(tabs.size()))
        return;
    auto &t = tabs[tabIdx];
    vector<ContextItem> items;
    items.push_back({5, tabIdx, t.pinned ? L"Unpin tab" : L"Pin tab", L"", L"\uE718", false});
    if (allowed(t.url))
        items.push_back({ACT_TAB_FAVORITE, tabIdx, savedFavorite(t) ? T(L"Remove favorite") : T(L"Add favorite"),
                         tabIdx == selected ? L"Ctrl D" : L"", L"\uE734"});
    items.push_back({ACT_TAB_DUP, tabIdx, L"Duplicate tab", L"", L"\uE8C8", false});
    items.push_back({ACT_TAB_COPY_URL, tabIdx, L"Copy URL", L"", L"\uE71B", false});
    if (const TabAudio audio = tabAudio(tabIdx))
        items.push_back({ACT_TAB_MUTE, tabIdx, audio.muted ? L"Unmute tab" : L"Mute tab", L"",
                         audio.muted ? L"\uE767" : L"\uE74F", false});
    bool nsOn = isNightShadeHost(t.host);
    items.push_back({ACT_SHIELD_NIGHT, tabIdx, nsOn ? L"Disable Night Shade" : L"Enable Night Shade", L"",
                     L"\uE708", false});
    if (tabIdx != selected)
        items.push_back({35, tabIdx, splitActive() && t.id == splitTabId ? L"Close split view" : L"Open in split view",
                         L"", L"\uE740", false});
    items.push_back({ACT_TAB_PEEK, tabIdx, L"Open in Glance", L"", L"\uE8A7", false});
    ContextItem move{ACT_SUBMENU, 0, T(L"Move to"), L"", L"\uE8B7"};
    move.children.push_back({ACT_MENU_BACK, 0, T(L"Back"), L"", L"\uE72B"});
    for (int si = 0; si < int(spaces.size()); si++) {
        if (si != space)
            move.children.push_back({ACT_TAB_MOVE_SPACE, tabIdx, spaces[si].name, std::to_wstring(si),
                             L"\uE81E", false});
    }
    for (auto &f : folders) {
        if (t.folderId != f.id)
            move.children.push_back({ACT_TAB_MOVE_FOLDER, tabIdx, T(L"Folder") + wstring(L" · ") + f.name, std::to_wstring(f.id),
                             L"\uE8B7", false});
    }
    if (move.children.size() > 1)
        items.push_back(std::move(move));
    items.push_back({2, tabIdx, L"Close tab", L"", L"\uE711", true});
    openContextMenu(x, y, std::move(items));
}

static void click(int a, int i) {
    if (a == ACT_NONE)
        return;
    if (!(a >= ACT_SHIELD_TOGGLE && a <= ACT_SHIELD_ALLOW) && a != ACT_SHIELD_NIGHT && a != ACT_CTX_ITEM)
        shieldOpen = false;
    if (!(a >= ACT_DL_TOGGLE && a <= ACT_DL_CLEAR))
        downloadsOpen = false;
    if (a != ACT_CTX_ITEM)
        closeContextMenu();
    redraw();
    switch (a) {
    case welcome::Next:
    case welcome::Finish:
    case welcome::Back:
    case welcome::Favorite:
        welcome::navigate(a, i);
        break;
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
    case ACT_OPEN_SETTINGS:
        if (mode)
            palette(0); // Settings is a tab, so whatever was floating gets out of its way
        if (i >= 0 && i <= 4)
            settingsCat = i;
        settingsCatSpring.snap(float(settingsCat));
        if (auto it = std::find_if(tabs.begin(), tabs.end(), [](const auto &t) { return isSettingsUrl(t.url); });
            it != tabs.end())
            enqueue(Event(1, U(it - tabs.begin())));
        else
            enqueue(Event(10, 0, L"gl://settings"));
        uia::dialogOpened();
        break;
    case ACT_OPEN_HISTORY:
    case 48:
        palette(MODE_HISTORY);
        break;
    case ACT_OPEN_FIND:
        openFind();
        break;
    case ACT_PRINT:
        printPage();
        break;
    case ACT_OPEN_NEW_FOLDER:
        palette(92);
        break;
    case ACT_OPEN_RENAME_FOLDER:
        renameFolderId = U(i);
        palette(93);
        break;
    case 80:
        accept(i);
        break;
    case 61:
        releaseView();
        closeAllKept();
        env.Reset();
        targetView();
        break;
    case ACT_SHIELD_TOGGLE:
        shieldOpen = !shieldOpen;
        if (shieldOpen)
            showPopover(shieldOpen);
        break;
    case ACT_DL_TOGGLE:
        dlFirst = 0;
        downloadsOpen = !downloadsOpen;
        if (downloadsOpen)
            showPopover(downloadsOpen);
        break;
    case ACT_SPACE_CTX:
        openSpaceContextMenu(i >= 0 ? i : space, mx / dpi, my / dpi);
        break;
    case ACT_SPACE_RENAME:
        if (i >= 0 && i < int(spaces.size()) && i != space)
            enqueue(Event(3, U(i)));
        renameSpaceIdx = i;
        palette(19);
        break;
    case ACT_SPACE_CUSTOMIZE:
        if (i >= 0 && i < int(spaces.size()) && i != space)
            enqueue(Event(3, U(i)));
        click(ACT_OPEN_SETTINGS, 0);
        break;
    case ACT_SPACE_DELETE:
        if (spaces.size() > 1 && i >= 0 && i < int(spaces.size()))
            enqueue(Event(50, U(i)));
        break;
    case ACT_DL_OPEN:
        downloads::openFile(i);
        break;
    case ACT_DL_FOLDER:
        downloads::showInFolder(i);
        break;
    case ACT_DL_CANCEL:
        downloads::cancel(i);
        break;
    case ACT_DL_CLEAR:
        downloads::clearFinished();
        break;
    case ACT_SHIELD_NIGHT: {
        int ti = (i >= 0 && i < int(tabs.size())) ? i : selected;
        if (ti >= 0 && ti < int(tabs.size())) {
            wstring host = tabs[ti].host;
            toggleLocalNightShade(host);
            enqueue(Event(47, 0, host));
            if (ti == selected && web)
                applyNightShade(web.Get(), tabs[ti].url);
            if (splitWeb && !splitUrl.empty())
                applyNightShade(splitWeb.Get(), splitUrl);
            if (peekWeb && !peekUrl.empty())
                applyNightShade(peekWeb.Get(), peekUrl);
            redraw();
        }
        break;
    }
    case ACT_TAB_MUTE:
        toggleAudioMute(i);
        break;
    case ACT_TAB_DUP:
        if (i >= 0 && i < int(tabs.size()))
            enqueue(Event(45, U(i)));
        break;
    case ACT_NEW_WINDOW: {
        wchar_t exe[32768]{};
        if (GetModuleFileNameW(nullptr, exe, DWORD(std::size(exe)))) {
            STARTUPINFOW info{};
            info.cb = sizeof(info);
            PROCESS_INFORMATION process{};
            if (CreateProcessW(exe, nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &info, &process)) {
                CloseHandle(process.hThread);
                CloseHandle(process.hProcess);
            }
        }
        break;
    }
    case ACT_CLEAR_TABS:
        enqueue(Event(53));
        break;
    case ACT_TAB_FAVORITE:
        if (i >= 0 && i < int(tabs.size())) {
            if (favs.size() >= 8 && !savedFavorite(tabs[i])) {
                vector<ContextItem> items{{ACT_NONE, 0, T(L"Replace a favorite"), L"", L"\uE734"}};
                for (int f = 0; f < int(favs.size()); ++f)
                    items.push_back({ACT_REPLACE_FAVORITE, i, favs[f].name, std::to_wstring(f), L"\uE735"});
                openContextMenu(mx/dpi, my/dpi, std::move(items));
            } else
                enqueue(Event(54, U(i)));
        }
        break;
    case ACT_TAB_COPY_URL:
        if (i >= 0 && i < int(tabs.size()) && copyTextToClipboard(tabs[i].url)) {
            copiedTab = tabs[i].id;
            urlCopiedUntilSec = nowSec() + 1.1;
            SetTimer(win, TIMER_REPAINT, 1150, nullptr);
        }
        break;
    case ACT_ZOOM_RESET:
        stepZoom(0);
        break;

    case ACT_HIST_OPEN_ROW:
    case ACT_HIST_DEL_ROW: {
        if (i < 0 || i >= int(filteredHistoryIndices.size()))
            break;
        int ri = filteredHistoryIndices[i];
        if (ri >= int(recent.size()))
            break;
        if (a == ACT_HIST_OPEN_ROW) {
            palette(0);
            enqueue(Event(17, U(ri)));
        } else {
            enqueue(Event(49, 0, recent[ri].url));
            recent.erase(recent.begin() + ri);
            suggestions();
        }
        break;
    }
    case ACT_HIST_CLEAR_ALL:
        enqueue(Event(18));
        recent.clear();
        suggestions();
        break;
    case ACT_SHIELD_LEVEL:
    case ACT_SET_ADBLOCK:
        setSetting(&SettingsState::adblockLevel, i);
        blocking = settingsState.adblockLevel > 0;
        break;
    case ACT_SHIELD_COSMETIC:
    case ACT_SET_COSMETIC:
        toggleSetting(&SettingsState::cosmeticFilter);
        break;
    case ACT_SET_REDIRECTS:
        toggleSetting(&SettingsState::blockRedirects);
        break;
    case ACT_SET_CLICK_TO_PLAY:
        toggleSetting(&SettingsState::clickToPlay);
        break;
    case ACT_SHIELD_ALLOW:
        if (current())
            enqueue(Event(38, 0, tabs[selected].host));
        redraw();
        break;
    case ACT_FIND_PREV:
        runFind(false, false);
        break;
    case ACT_FIND_NEXT:
        runFind(true, false);
        break;
    case ACT_FIND_CLOSE:
        closeFind();
        break;
    case ACT_PEEK_EXPAND:
        expandPeekToTab();
        break;
    case ACT_PEEK_CLOSE:
        closePeek();
        break;
    case ACT_SPLIT_CLOSE:
        enqueue(Event(35, selected >= 0 ? selected : 0));
        break;
    case ACT_FOLDER_MENU:
        openFolderContextMenu(i, mx / dpi, my / dpi);
        break;
    case ACT_TAB_PEEK:
        if (i >= 0 && i < int(tabs.size()))
            openPeek(tabs[i].url);
        break;
    case ACT_CTX_ITEM: {
        if (i >= 0 && i < int(contextItems.size())) {
            auto item = contextItems[i];
            if (item.action == ACT_SUBMENU) {
                contextParents.push_back(std::move(contextItems));
                openContextMenu(contextRect.X, contextRect.Y, std::move(item.children));
                break;
            }
            if (item.action == ACT_MENU_BACK && !contextParents.empty()) {
                auto parent = std::move(contextParents.back());
                contextParents.pop_back();
                openContextMenu(contextRect.X, contextRect.Y, std::move(parent));
                break;
            }
            if (item.action == ACT_WEB_COMMAND && menuRequest)
                menuRequest->put_SelectedCommandId(item.index);
            closeContextMenu();
            if (item.action == ACT_WEB_COMMAND)
                break;
            if (item.action == ACT_WEB_GLANCE) {
                openPeek(item.extra);
                break;
            }
            if (item.action == ACT_REPLACE_FAVORITE) {
                enqueue(Event(56, U(item.index), item.extra));
            } else if (item.action == ACT_TAB_MOVE_FOLDER) {
                wstring payload = std::to_wstring(item.index) + L",1," + item.extra;
                enqueue(Event(28, U(item.index), payload));
            } else if (item.action == ACT_TAB_MOVE_SPACE) {
                enqueue(Event(44, U(item.index), item.extra));
            } else {
                click(item.action, item.index);
            }
        }
        break;
    }
    // Settings UI actions:
    case ACT_SET_CAT:
        settingsCat = std::clamp(i, 0, 4);
        settingsCatSpring.target = float(settingsCat);
        if (!effectiveAnim())
            settingsCatSpring.snap(float(settingsCat));
        settingsOffset = settingsScrollTarget = 0.f;
        settingsScrollBarAlpha = 0.f;
        if (effectiveAnim())
            kickAnim();
        redraw();
        break;
    case ACT_SET_CLOSE:
        if (settingsTabActive())
            enqueue(Event(2, selected));
        break;
    case ACT_SET_TAB_LAYOUT:
        setSetting(&SettingsState::tabLayout, i);
        layout();
        break;
    case ACT_SET_AUTOREVEAL:
        toggleSetting(&SettingsState::sidebarAutoReveal);
        break;
    case ACT_SET_REDUCED:
        toggleSetting(&SettingsState::reducedMotion);
        break;
    case ACT_SET_TAB_DOCK:
        toggleSetting(&SettingsState::tabDock);
        break;
    case ACT_SET_COMPACT_FLOAT:
        toggleSetting(&SettingsState::compactFloatUrl);
        break;
    case ACT_SET_SPACE_ICON:
        if (space >= 0 && space < int(spaces.size()))
            spaces[space].icon = std::clamp(i, 0, 8);
        enqueue(Event(43, U(std::clamp(i, 0, 8))));
        redraw();
        break;
    case ACT_SET_ALLOW_DEL:
        if (i >= 0 && i < int(settingsState.allowlist.size()))
            enqueue(Event(38, 0, settingsState.allowlist[i]));
        redraw();
        break;
    case ACT_SAVE_SETTINGS:
        toggleSetting(&SettingsState::saveSettings);
        break;
    case ACT_RESTORE_TABS:
        toggleSetting(&SettingsState::restoreTabs);
        break;
    case ACT_SUBPIXEL_TEXT:
        toggleSetting(&SettingsState::subpixelText);
        break;
    case ACT_GLANCE_LINKS:
        toggleSetting(&SettingsState::glanceLinks);
        if (web)
            setLinkMode(web.Get());
        break;
    case ACT_RELEASE_IDLE:
        for (size_t j = kept.size(); j-- > 0;)
            if (!kept[j].audible() && !kept[j].hold && !kept[j].shooting)
                closeKept(j);
        if (!peekOpen && peekController)
            releasePeek();
        trimWorkingSet();
        redraw();
        break;
    case ACT_SET_ENGINE:
        setSetting(&SettingsState::searchEngine, i);
        break;
    case ACT_SET_EXPORT:
    case ACT_SET_IMPORT: {
        wstring path;
        if (promptSyncFile(a == ACT_SET_EXPORT, path))
            enqueue(Event(a == ACT_SET_EXPORT ? 41 : 42, 0, path));
        break;
    }
    case ACT_SET_LAN_TOGGLE:
        if (lan::isRunning())
            lan::stop();
        else
            lan::start(folder);
        redraw();
        break;
    case ACT_SET_LAN_COPY:
        if (lan::isRunning())
            copyTextToClipboard(lan::url());
        break;
    case ACT_SET_SLIDER:
        activeSlider = i;
        SetCapture(win);
        updateSliderAt(i, mx);
        break;
    case ACT_SET_TRANSPARENCY:
        toggleSetting(&SettingsState::transparency);
        applyGlass(win);
        break;
    case ACT_SET_BG_MODE:
        setSetting(&SettingsState::bgMode, i);
        if (settingsState.bgMode == 0)
            selectedCornerIdx = -1;
        break;
    case ACT_SET_CORNER_NODE:
        if (i >= 0 && i < int(settingsState.bgColors.size())) {
            selectedCornerIdx = (selectedCornerIdx == i) ? -1 : i;
            if (selectedCornerIdx >= 0)
                syncPickerFromCorner(selectedCornerIdx);
            redraw();
        }
        break;
    case ACT_SET_CORNER_ADD: {
        static const DWORD defaults[4] = {0x1e1b4b, 0x0f766e, 0xb45309, 0x831843};
        if (settingsState.bgColors.size() < 4) {
            DWORD next = defaults[settingsState.bgColors.size()];
            if (!settingsState.bgPoints.empty()) {
                // Keep moved handles in place. Add at the furthest free corner.
                int best = -1, x = 0, y = 0;
                for (int u : {0, 1000}) {
                    for (int v : {0, 1000}) {
                        int distance = 2000000;
                        for (size_t j = 0; j + 1 < settingsState.bgPoints.size(); j += 2) {
                            int dx = u - settingsState.bgPoints[j], dy = v - settingsState.bgPoints[j+1];
                            distance = std::min(distance, dx*dx + dy*dy);
                        }
                        if (distance > best) {
                            best = distance;
                            x = u;
                            y = v;
                        }
                    }
                }
                settingsState.bgPoints.push_back(x);
                settingsState.bgPoints.push_back(y);
            }
            settingsState.bgColors.push_back(next);
            selectedCornerIdx = int(settingsState.bgColors.size()) - 1;
            syncPickerFromCorner(selectedCornerIdx);
            commitBgColors();
            redraw();
        }
        break;
    }
    case ACT_SET_CORNER_DEL:
        if (!settingsState.bgColors.empty()) {
            int rem = (selectedCornerIdx >= 0 && selectedCornerIdx < int(settingsState.bgColors.size()))
                          ? selectedCornerIdx
                          : int(settingsState.bgColors.size()) - 1;
            auto &points = settingsState.bgPoints;
            if (points.size() == settingsState.bgColors.size()*2)
                points.erase(points.begin()+2*rem, points.begin()+2*rem+2);
            settingsState.bgColors.erase(settingsState.bgColors.begin() + rem);
            if (settingsState.bgColors.empty())
                selectedCornerIdx = -1;
            else
                selectedCornerIdx = std::min(rem, int(settingsState.bgColors.size()) - 1);
            if (selectedCornerIdx >= 0)
                syncPickerFromCorner(selectedCornerIdx);
            commitBgColors();
            redraw();
        }
        break;
    case ACT_SET_CORNER_ROTATE:
        if (settingsState.bgColors.size() >= 2) {
            DWORD last = settingsState.bgColors.back();
            settingsState.bgColors.pop_back();
            settingsState.bgColors.insert(settingsState.bgColors.begin(), last);
            if (selectedCornerIdx >= 0)
                selectedCornerIdx = (selectedCornerIdx + 1) % int(settingsState.bgColors.size());
            if (selectedCornerIdx >= 0)
                syncPickerFromCorner(selectedCornerIdx);
            commitBgColors();
            redraw();
        }
        break;
    case ACT_SET_CORNER_RANDOM: {
        static int seedIdx = 0;
        const auto *pr = &kMoodPresets[(seedIdx++) % 6];
        float hueShift = float((GetTickCount64() / 37) % 360);
        int cnt = pr->count;
        if (cnt < 2)
            cnt = 2;
        settingsState.bgColors.clear();
        for (int c = 0; c < cnt; c++) {
            float h, s, v;
            rgbToHsv(pr->colors[c], h, s, v);
            settingsState.bgColors.push_back(hsvToRgb(h + hueShift, std::clamp(s, 0.35f, 0.85f),
                                                      std::clamp(v, 0.16f, 0.62f)));
        }
        settingsState.bgMode = 1;
        selectedCornerIdx = 0;
        syncPickerFromCorner(0);
        commitBgColors();
        redraw();
        break;
    }
    case ACT_SET_PICKER_SV:
        draggingPickerSV = true;
        SetCapture(win);
        updatePickerSVAt(mx, my);
        break;
    case ACT_SET_PICKER_HUE:
        draggingPickerHue = true;
        SetCapture(win);
        updatePickerHueAt(mx);
        break;
    case ACT_SET_PICKER_SWATCH:
        if (selectedCornerIdx >= 0 && selectedCornerIdx < int(settingsState.bgColors.size()) &&
            i >= 0 && i < 10) {
            settingsState.bgColors[size_t(selectedCornerIdx)] = kDesignerSwatches[i];
            syncPickerFromCorner(selectedCornerIdx);
            commitBgColors();
            redraw();
        }
        break;
    case ACT_SET_PICKER_COPY:
        if (selectedCornerIdx >= 0 && selectedCornerIdx < int(settingsState.bgColors.size())) {
            copyTextToClipboard(formatHexRGB(settingsState.bgColors[size_t(selectedCornerIdx)]));
            hexCopiedUntilSec = nowSec() + 1.1;
            SetTimer(win, TIMER_REPAINT, 1150, nullptr);
            redraw();
        }
        break;
    case ACT_SET_PICKER_PASTE:
        if (selectedCornerIdx >= 0 && selectedCornerIdx < int(settingsState.bgColors.size())) {
            DWORD rgb = 0;
            if (parseHexRGB(utf8(readClipboardText()), rgb)) {
                settingsState.bgColors[size_t(selectedCornerIdx)] = rgb;
                syncPickerFromCorner(selectedCornerIdx);
                commitBgColors();
                redraw();
            }
        }
        break;
    case ACT_SET_PICKER_CLOSE:
        selectedCornerIdx = -1;
        redraw();
        break;
    case ACT_SET_PRESET:
        if (i >= 0 && i < 8) {
            const auto &pr = kMoodPresets[i];
            settingsState.bgMode = pr.bgMode;
            if (!welcome::active)
                settingsState.transparency = pr.transparency;
            settingsState.bgBlend = pr.blend;
            settingsState.bgGrain = pr.grain;
            settingsState.rimOpacity = pr.rim;
            settingsState.glassOpacity = pr.opacity;
            settingsState.bgColors.clear();
            settingsState.bgPoints.clear();
            for (int c = 0; c < pr.count; c++)
                settingsState.bgColors.push_back(pr.colors[c]);
            selectedCornerIdx = -1;
            applyGlass(win);
            wstring patch = L"{\"bg_mode\":" + std::to_wstring(pr.bgMode) + L",\"transparency\":" +
                            (settingsState.transparency ? L"true" : L"false") + L",\"bg_blend\":" +
                            std::to_wstring(pr.blend) + L",\"bg_grain\":" + std::to_wstring(pr.grain) +
                            L",\"rim_opacity\":" + std::to_wstring(pr.rim) + L",\"glass_opacity\":" +
                            std::to_wstring(pr.opacity) + L",\"bg_colors\":[";
            for (int c = 0; c < pr.count; c++) {
                if (c > 0)
                    patch += L",";
                patch += L"\"" + formatHexRGB(pr.colors[c]) + L"\"";
            }
            patch += L"]}";
            sendSetting(patch);
            redraw();
        }
        break;
    case ACT_SET_BG_PER_SPACE:
        toggleSetting(&SettingsState::bgPerSpace);
        break;
    case ACT_SET_TAB_STYLE:
        setSetting(&SettingsState::activeTabStyle, i);
        break;
    case ACT_SET_TAB_DENSITY:
        settingsState.compactTabs = i == 2;
        tabPillValid = false;
        setSetting(&SettingsState::tabDensity, i);
        break;
    case ACT_SET_FAV_LAYOUT:
        tabPillValid = false;
        setSetting(&SettingsState::favLayout, i);
        break;
    case ACT_SET_RESET_APPEARANCE: {
        // Everything on the Appearance page goes back to its default; the rest is kept.
        SettingsState fresh;
        fresh.hibernateSecs = settingsState.hibernateSecs;
        fresh.keepTabs = settingsState.keepTabs;
        fresh.blockRedirects = settingsState.blockRedirects;
        fresh.clickToPlay = settingsState.clickToPlay;
        fresh.adblockLevel = settingsState.adblockLevel;
        fresh.cosmeticFilter = settingsState.cosmeticFilter;
        fresh.searchEngine = settingsState.searchEngine;
        fresh.allowlist = std::move(settingsState.allowlist);
        fresh.zooms = std::move(settingsState.zooms);
        fresh.nightShadeHosts = std::move(settingsState.nightShadeHosts);
        settingsState = std::move(fresh);
        selectedCornerIdx = -1;
        applyGlass(win);
        sendSetting(L"reset_appearance=1");
        layout();
        break;
    }
    default:
        enqueue(Event(a, i));
    }
}

// Settings controls that behave as one-of-many choices, and those that share a single Tab stop.
static bool isRadio(int a) {
    return a == ACT_SET_CAT || a == ACT_SET_ADBLOCK || a == ACT_SET_ENGINE || a == ACT_SET_TAB_LAYOUT ||
           a == ACT_SET_BG_MODE || a == ACT_SET_TAB_STYLE || a == ACT_SET_TAB_DENSITY || a == ACT_SET_FAV_LAYOUT ||
           a == ACT_SET_SPACE_ICON || a == 29;
}
static bool isGroup(int a) {
    return isRadio(a) || a == ACT_SET_PRESET || a == ACT_SET_PICKER_SWATCH || a == ACT_SET_CORNER_NODE ||
           a == ACT_SET_ALLOW_DEL;
}
static void focusControl(int i);
#include "accessibility.hpp"

// Settings keyboard: Tab moves between controls, arrows inside a group or slider, Enter or Space activates.
static void focusControl(int i) {
    const auto c = controls[size_t(i)];
    kbFocus = {c.rect, c.action, c.index};
    if (c.action != ACT_SET_CAT && c.action != ACT_SET_CLOSE) {
        float lo = c.rect.GetBottom() + 24.f - settingsPaneBottom, hi = c.rect.Y - 24.f - settingsPaneTop;
        float by = hi < 0.f ? hi : lo > 0.f ? std::min(lo, hi) : 0.f;
        settingsScrollTarget = std::clamp(settingsOffset + by, 0.f, settingsLimit);
        if (effectiveAnim())
            kickAnim();
        else
            settingsOffset = settingsScrollTarget;
    }
    uia::focusChanged();
    redraw();
}
static bool settingsKey(UINT k) {
    const int n = int(controls.size());
    if (!n)
        return false;
    int at = -1;
    for (int i = 0; i < n && at < 0; i++)
        if (controls[size_t(i)].action == kbFocus.action && controls[size_t(i)].index == kbFocus.index)
            at = i;
    const bool shift = GetKeyState(VK_SHIFT) < 0;
    if (k == VK_TAB) {
        const int dir = shift ? -1 : 1;
        int i = at < 0 ? (shift ? 0 : n - 1) : at;
        do
            i = (i + dir + n) % n;
        while (at >= 0 && i != at && isGroup(kbFocus.action) && controls[size_t(i)].action == kbFocus.action);
        const int action = controls[size_t(i)].action;
        if (isGroup(action)) { // one stop per group: its selected option, or the first one
            while (i > 0 && controls[size_t(i - 1)].action == action)
                --i;
            for (int j = i; j < n && controls[size_t(j)].action == action; j++)
                if (controlState(action, controls[size_t(j)].index) == 1) {
                    i = j;
                    break;
                }
        }
        focusControl(i);
        return true;
    }
    if (at < 0)
        return false;
    const auto c = controls[size_t(at)];
    const int dx = k == VK_RIGHT ? 1 : k == VK_LEFT ? -1 : 0, dy = k == VK_UP ? 1 : k == VK_DOWN ? -1 : 0;
    if (c.action == ACT_SET_SLIDER) {
        const auto &def = kSliders[c.index];
        int v = sliderValue(c.index), page = std::max(1, (def.hi - def.lo) / 10);
        int next = dx + dy         ? v + dx + dy
                   : k == VK_PRIOR ? v + page
                   : k == VK_NEXT  ? v - page
                   : k == VK_HOME  ? def.lo
                   : k == VK_END   ? def.hi
                                   : v;
        if (next == v)
            return false;
        setSliderValue(c.index, next);
        sendSetting(def.field);
        return true;
    }
    if ((dx || dy) && (c.action == ACT_SET_PICKER_SV || c.action == ACT_SET_PICKER_HUE)) {
        if (c.action == ACT_SET_PICKER_HUE) {
            pickerH = std::clamp(pickerH + float(dx + dy) * 4.f, 0.f, 359.5f);
        } else {
            pickerS = std::clamp(pickerS + float(dx) * 0.02f, 0.f, 1.f);
            pickerV = std::clamp(pickerV + float(dy) * 0.02f, 0.f, 1.f);
        }
        setPickedColor();
        commitBgColors();
        return true;
    }
    if ((dx || dy) && isGroup(c.action)) {
        int next = at + (dx > 0 || dy < 0 ? 1 : -1);
        if (next >= 0 && next < n && controls[size_t(next)].action == c.action) {
            focusControl(next);
            if (isRadio(c.action))
                click(c.action, controls[size_t(next)].index);
        }
        return true;
    }
    if (k == VK_RETURN || k == VK_SPACE) {
        if (c.action != ACT_SET_PICKER_SV && c.action != ACT_SET_PICKER_HUE)
            click(c.action, c.index);
        return true;
    }
    return false;
}

static void updateDragTarget(float xDip, float yDip) {
    dragDropTo = dragFromIdx;
    dragDropPinned = false;
    dragDropFolder = 0;
    dragInsertAt = -1.f;
    float best = 1e9f;
    if (isHorizontal()) {
        // Use the frozen slots, never the positions of their animated neighbours.
        if (dragFromIdx < 0 || dragFromIdx >= int(tabs.size()))
            return;
        dragDropPinned = tabs[dragFromIdx].pinned;
        dragDropFolder = tabs[dragFromIdx].folderId;
        for (const auto &sl : lastHTabSlots) {
            if (sl.tabIdx == dragFromIdx)
                continue;
            if (xDip < sl.x + sl.w*.5f) {
                dragDropTo = sl.tabIdx;
                break;
            }
            dragDropTo = sl.tabIdx + 1;
        }
        kickAnim();
        return;
    }
    // Over a folder header: drop into that folder.
    for (const auto &fs : lastFolderSlots) {
        if (yDip >= fs.y && yDip <= fs.y + 30.f) {
            dragDropPinned = true;
            dragDropFolder = fs.folderId;
            dragDropTo = 0;
            dragInsertAt = fs.y + 30.f;
            return;
        }
    }
    for (const auto &sl : lastTabSlots) {
        float mid = sl.y + sl.h * 0.5f, d = std::abs(yDip - mid);
        if (d >= best)
            continue;
        best = d;
        dragDropPinned = sl.pinned;
        dragDropFolder = sl.folderId;
        dragDropTo = sl.tabIdx + (yDip >= mid ? 1 : 0);
        dragInsertAt = yDip >= mid ? sl.y + sl.h + 2.f : sl.y - 2.f;
    }
    if (lastRootPinnedY >= 0.f && yDip >= lastRootPinnedY && yDip < lastRootPinnedY + 26.f) {
        dragDropPinned = true;
        dragDropFolder = 0;
        dragDropTo = 0;
        dragInsertAt = lastRootPinnedY + 24.f;
    }
}

static int fieldAnchor = -1; // selection start while dragging inside a text field, -1 = not dragging
// Ends whichever drag is running. `drop` is false when Windows took the mouse away.
static bool finishDrag(bool drop) {
    if (draggingPoint) {
        draggingPoint = false;
        commitBgColors();
    } else if (activeSlider >= 0) {
        int i = activeSlider;
        activeSlider = -1;
        sendSetting(kSliders[i].field);
    } else if (draggingPickerSV || draggingPickerHue) {
        draggingPickerSV = draggingPickerHue = false;
        commitBgColors();
    } else if (draggingSplit) {
        draggingSplit = false;
        enqueue(Event(36, U(std::clamp(splitRatio, 25, 75))));
    } else if (fieldAnchor >= 0) {
        fieldAnchor = -1;
    } else if (draggingTab) {
        int from = dragFromIdx, to = dragDropTo;
        if (from < to) // the tab leaves its old slot first
            --to;
        draggingTab = dragPending = false;
        dragFromIdx = -1;
        dragInsertAt = -1.f;
        if (isHorizontal())
            hTabWidthSprings.clear();
        if (drop && from >= 0 && from < int(tabs.size()) && tabs[from].id == dragTabId &&
            tabs[from].pinned == dragDropPinned &&
            (!isHorizontal() || from != to))
            enqueue(Event(28, U(from),
                          std::to_wstring(to) + (dragDropPinned ? L",1," : L",0,") + std::to_wstring(dragDropFolder)));
    } else if (dragPending && isHorizontal()) {
        int from = dragFromIdx;
        dragPending = false;
        dragFromIdx = -1;
        if (drop && from >= 0 && from < int(tabs.size()) && tabs[from].id == dragTabId)
            click(dragAction, from);
    } else {
        dragPending = false;
        dragFromIdx = -1;
        return false;
    }
    if (GetCapture() == win)
        ReleaseCapture();
    redraw();
    return true;
}
static bool overField(int x, int y) {
    HWND f = activeField();
    return f && field.hwnd == f && field.rect.Contains(float(x) / dpi, float(y) / dpi);
}
// Pointer inside the strip that a revealed sidebar or top bar occupies.
static bool overChromeStrip() {
    POINT p;
    RECT r;
    if (!GetCursorPos(&p) || !ScreenToClient(win, &p) || !GetClientRect(win, &r) || !PtInRect(&r, p))
        return false;
    return isHorizontal()     ? p.y <= px(HORIZ_BAR_H)
           : isRightSidebar() ? p.x >= px(width - activeSidebarWidth())
                              : p.x <= px(activeSidebarWidth());
}
static void setTopEdgeHover(bool on) {
    if (on == topEdgeHover)
        return;
    topEdgeHover = on;
    topEdgeSpring.target = on ? 1.f : 0.f;
    if (effectiveAnim()) {
        kickAnim();
    } else {
        topEdgeSpring.snap(topEdgeSpring.target);
        layoutPanelOnly();
        redraw();
    }
}
static void cancelAutoHide(HWND h) {
    KillTimer(h, TIMER_AUTOREVEAL_HIDE);
    autoRevealTimerArmed = false;
}
static void armAutoHide(HWND h) {
    if (!sidebar && autoRevealing && !autoRevealTimerArmed) {
        autoRevealTimerArmed = true;
        SetTimer(h, TIMER_AUTOREVEAL_HIDE, 260, nullptr);
    }
}
// Window edges that react to the pointer. Most of the frame around the page is caption to Windows,
// so this runs for non-client moves too.
static void edgeHover(HWND h, int x, int y) {
    // The strip under the top edge grows into a comfortable drag handle while the pointer is on it.
    setTopEdgeHover(!mode && !isHorizontal() &&
                    y <= px(topEdgeHover ? TOP_GRAB + 2.f : 10.f));
    if (mode || sidebar || !settingsState.sidebarAutoReveal)
        return;
    const float zone = std::max(SIDE_MIN, activeCardPadding()); // the whole frame on that side
    const bool onEdge = isHorizontal()     ? y <= px(zone)
                        : isRightSidebar() ? x >= px(width - zone)
                                           : x <= px(zone);
    if (!autoRevealing) {
        if (onEdge) {
            autoRevealing = true;
            cancelAutoHide(h);
            layout();
        }
    } else if (overChromeStrip() || popoverOpen()) {
        cancelAutoHide(h);
    } else {
        armAutoHide(h);
    }
}

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_LBUTTONDBLCLK:
        if (settingsOpen() || welcome::active) {
            int at = atPoint(GET_X_LPARAM(l), GET_Y_LPARAM(l));
            if (at >= 0 && hits[at].action == ACT_SET_SLIDER) {
                int i = hits[at].index;
                SettingsState defaults{};
                int defVal = i == SLIDER_HIBERNATE ? secsToHibernateStep(defaults.*kSliders[i].field)
                                                   : defaults.*kSliders[i].field;
                setSliderValue(i, defVal);
                sendSetting(kSliders[i].field);
                return 0;
            }
        }
        break;
    case WM_NCACTIVATE:
        windowActive = w != 0;
        if (!windowActive) {
            closeContextMenu();
            setTopEdgeHover(false);
        }
        watchEdges();
        // Update activation state without letting DefWindowProc paint the classic dark caption bar over acrylic.
        return DefWindowProcW(h, m, w, -1);
    case WM_NCPAINT:
        return 0;
    case WM_NCCALCSIZE:
        if (w && IsZoomed(h)) {
            MONITORINFO info = {};
            info.cbSize = sizeof(info);
            GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &info);
            RECT &area = reinterpret_cast<NCCALCSIZE_PARAMS *>(l)->rgrc[0];
            area = info.rcWork;
            // An auto-hidden taskbar needs one free pixel on its edge to notice the pointer.
            for (UINT edge : {ABE_LEFT, ABE_TOP, ABE_RIGHT, ABE_BOTTOM}) {
                APPBARDATA bar = {sizeof(bar), nullptr, 0, edge, info.rcMonitor, 0};
                if (!SHAppBarMessage(ABM_GETAUTOHIDEBAREX, &bar))
                    continue;
                area.left += edge == ABE_LEFT;
                area.top += edge == ABE_TOP;
                area.right -= edge == ABE_RIGHT;
                area.bottom -= edge == ABE_BOTTOM;
            }
        }
        return 0;
    case WM_GETMINMAXINFO: {
        auto p = reinterpret_cast<MINMAXINFO *>(l);
        p->ptMinTrackSize = {px(500), px(380)}; // small enough for thirds and quarters of a 1080p screen at 125%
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
        const int at = mode || GetCapture() == h ? -1 : atPoint(p.x, p.y);
        if (at >= 0 && hits[at].action == 52)
            return HTMAXBUTTON; // Windows shows its Snap Layouts here
        if (!mode && !draggingSplit && at < 0 && !overField(p.x, p.y) &&
            !cardRect().Contains(float(p.x) / dpi, float(p.y) / dpi))
            return HTCAPTION;
        return HTCLIENT;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_GETOBJECT:
        if (auto res = uia::getObject(w, l))
            return res;
        break;
    case WM_SETFOCUS:
        restoreFocus();
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT)
            return TRUE; // WM_MOUSEMOVE picks it
        break;
    case WM_DWMCOMPOSITIONCHANGED:
    case WM_SETTINGCHANGE:
        updateAnimPref();
        applyGlass(h);
        break;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(h, &ps);
        renderChrome();
        EndPaint(h, &ps);
        return 0;
    }
    case WM_COMMAND:
        if (HIWORD(w) == EN_CHANGE && HWND(l) == edit && mode) {
            choice = 0;
            historyOffset = historyScrollTarget = 0.f;
            suggestions();
        } else if (HIWORD(w) == EN_CHANGE && HWND(l) == findEdit && findOpen) {
            SetTimer(h, TIMER_FIND_DEBOUNCE, 90, nullptr);
        }
        return 0;
    case WM_DPICHANGED: {
        dpi = HIWORD(w) / 96.f;
        gpu.setDpi(dpi);
        auto r = reinterpret_cast<RECT *>(l);
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        fonts();
        layout();
        return 0;
    }
    case WM_ENTERSIZEMOVE:
    case WM_EXITSIZEMOVE:
        systemLoop = m == WM_ENTERSIZEMOVE;
        redraw();
        return 0;
    case WM_MOVE:
        if (controller)
            controller->NotifyParentWindowPositionChanged();
        if (splitController)
            splitController->NotifyParentWindowPositionChanged();
        if (peekController)
            peekController->NotifyParentWindowPositionChanged();
        return 0;
    case WM_SIZE: {
        bool next = w == SIZE_MINIMIZED;
        if (next != minimized) {
            minimized = next;
            if (next) {
                if (settingsState.hibernateSecs > 0)
                    SetTimer(h, TIMER_SLEEP, UINT(settingsState.hibernateSecs) * 1000U + 30U, nullptr);
                KillTimer(h, TIMER_ANIM);
                animActive = false;
                gpu.trim();
                trimWorkingSet();
            } else {
                KillTimer(h, TIMER_SLEEP);
                if (paused || mode)
                    kickAnim();
            }
            syncMemoryTarget();
            enqueue(Event(next ? 32 : 33));
        }
        if (!next && LOWORD(l) > 0 && HIWORD(l) > 0)
            gpu.resize(LOWORD(l), HIWORD(l));
        layout();
        restoreFocus();
        return 0;
    }
    case WM_TIMER:
        if (w == TIMER_ANIM) {
            if (nowSec() - lastQpcSec > 0.03)
                tickAnim();
            return 0;
        }
        if (w == TIMER_CARET && activeField() && GetFocus() == activeField()) {
            caretOn = !caretOn;
            if (GetTickCount64() - caretSince > 5000) { // like Windows, it rests lit when nobody types
                caretOn = true;
                KillTimer(h, w);
            }
            redraw();
            return 0;
        }
        if (w == TIMER_EDGE) {
            static POINT last{};
            POINT p;
            if (!GetCursorPos(&p) || (!autoRevealing && !topEdgeHover && p.x == last.x && p.y == last.y))
                return 0;
            last = p;
            // A page that reaches the window edge takes the pointer's messages, so look for it here.
            if (GetForegroundWindow() == h && GetAsyncKeyState(VK_LBUTTON) >= 0) {
                HWND under = WindowFromPoint(p);
                if (GetAncestor(under, GA_ROOT) == h && ScreenToClient(h, &p))
                    edgeHover(h, p.x, p.y);
            }
            return 0;
        }
        if (w == TIMER_STATS) {
            if (settingsOpen() && settingsCat == 2 && !minimized)
                redraw();
            else
                KillTimer(h, TIMER_STATS);
            return 0;
        }
        if (w == TIMER_KEEP) {
            if (!live::locked)
                keepTick();
            return 0;
        }
        if (w == TIMER_RESTORE) {
            restoreTick();
            return 0;
        }
        if (w == TIMER_SLEEP && pagesBusy()) { // music keeps playing while minimised; sleep when it ends
            SetTimer(h, TIMER_SLEEP, 15000, nullptr);
            return 0;
        }
        KillTimer(h, w);
        if (w == TIMER_SAVE || w == TIMER_SLEEP)
            enqueue(Event(w));
        if (w == TIMER_BLUR)
            endBlurCapture();
        if (w == TIMER_REPAINT)
            redraw();
        if (w == TIMER_AUTOREVEAL_HIDE) {
            autoRevealTimerArmed = false;
            if (!sidebar && autoRevealing && !popoverOpen() && !overChromeStrip()) {
                autoRevealing = false;
                layout();
            }
        }
        if (w == TIMER_FIND_DEBOUNCE && findOpen) {
            runFind(true, true);
        }
        return 0;
    case live::changed:
        if (queue.empty() || queue.back().code != 55)
            enqueue(Event(55));
        return 0;
    case WM_GL_LAN_IMPORT: {
        auto path = lan::getImportPath();
        if (!path.empty()) {
            closeAllKept(); // the tabs it brings may reuse their numbers
            memories.clear();
            enqueue(Event(42, 0, path));
        }
        return 0;
    }
    case WM_CLOSE:
        enqueue(Event(0));
        return 0;
    case WM_MOUSELEAVE:
        mx = my = hover = -1;
        setTopEdgeHover(false);
        armAutoHide(h);
        if (effectiveAnim() && !mode)
            kickAnim();
        redraw();
        return 0;
    case WM_MOUSEMOVE: {
        menuFocus = -1;
        mx = GET_X_LPARAM(l);
        my = GET_Y_LPARAM(l);
        if (draggingPoint) {
            auto &pts = settingsState.bgPoints;
            int k = selectedCornerIdx * 2;
            if (k >= 0 && k+1 < int(pts.size())) {
                int u = std::clamp(int(std::round(1000.f * ((mx - pointOffsetX)/dpi - pointCanvas.X) / pointCanvas.Width)), 0, 1000);
                int v = std::clamp(int(std::round(1000.f * ((my - pointOffsetY)/dpi - pointCanvas.Y) / pointCanvas.Height)), 0, 1000);
                for (int j = 0; j + 1 < int(pts.size()); j += 2) {
                    if (j == k)
                        continue;
                    float dx = (u - pts[j]) * pointCanvas.Width * .001f;
                    float dy = (v - pts[j+1]) * pointCanvas.Height * .001f;
                    if (dx*dx + dy*dy < 28.f*28.f)
                        return 0;
                }
                pts[k] = u;
                pts[k+1] = v;
                redraw();
            }
            return 0;
        }
        if (activeSlider >= 0) {
            updateSliderAt(activeSlider, mx);
            return 0;
        }
        if (draggingPickerSV) {
            updatePickerSVAt(mx, my);
            return 0;
        }
        if (draggingPickerHue) {
            updatePickerHueAt(mx);
            return 0;
        }
        if (draggingSplit) {
            RectF card = cardRect();
            int ratio = std::clamp(int(std::round((mx / dpi - card.X) / card.Width * 100.f)), 25, 75);
            if (ratio != splitRatio) {
                splitRatio = ratio;
                layoutPanelOnly();
                redraw();
            }
            return 0;
        }
        if (fieldAnchor >= 0) {
            SendMessageW(field.hwnd, EM_SETSEL, WPARAM(fieldAnchor), fieldCharAt(mx / dpi));
            return 0;
        }
        if (dragPending && !draggingTab && dragFromIdx >= 0 && dragFromIdx < int(tabs.size())) {
            int dx = mx - dragStartX, dy = my - dragStartY;
            if (dx * dx + dy * dy > px(6.f) * px(6.f)) {
                draggingTab = true;
                dragLabel = tabs[dragFromIdx].name;
                dragHost = tabs[dragFromIdx].host;
                SetCapture(h);
            }
        }
        if (draggingTab) {
            updateDragTarget(mx / dpi, my / dpi);
            redraw();
            return 0;
        }
        edgeHover(h, mx, my);
        TRACKMOUSEEVENT track = {sizeof(track), TME_LEAVE, h, 0};
        TrackMouseEvent(&track);
        int i = atPoint(mx, my);
        bool onDivider = splitActive() && !mode && std::abs(mx / dpi - splitDividerX) <= 6.f && i < 0;
        if (splitActive() && splitHoverAlpha < 0.99f && std::abs(mx / dpi - splitDividerX) <= 14.f)
            kickAnim();
        SetCursor(LoadCursorW(nullptr, onDivider ? IDC_SIZEWE
                                          : i >= 0 && hits[i].action != ACT_NONE ? IDC_HAND
                                          : overField(mx, my)                    ? IDC_IBEAM
                                                                                 : IDC_ARROW));
        bool inBar = isHorizontal() && !mode && my >= 0 && my <= px(HORIZ_BAR_H + 8.f);
        if (inBar && effectiveAnim())
            kickAnim();
        if (i != hover) {
            hover = i;
            if (mode == MODE_HISTORY && i >= 0 &&
                (hits[i].action == ACT_HIST_OPEN_ROW || hits[i].action == ACT_HIST_DEL_ROW))
                selectChoice(hits[i].index);
            else if (mode && i >= 0 && hits[i].action == 80)
                selectChoice(hits[i].index);
            redraw();
            if (!mode && effectiveAnim())
                kickAnim();
        } else if (inBar) {
            redraw();
        }
        return 0;
    }
    case WM_NCLBUTTONDOWN:
        if (w == HTMAXBUTTON)
            return 0;
        break;
    case WM_NCLBUTTONUP:
        if (w == HTMAXBUTTON) {
            click(52, 0);
            return 0;
        }
        break;
    case WM_NCMOUSELEAVE:
        mx = my = hover = -1;
        setTopEdgeHover(false);
        armAutoHide(h);
        kickAnim();
        redraw();
        break;
    case WM_NCMOUSEMOVE: {
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        ScreenToClient(h, &p);
        TRACKMOUSEEVENT track = {sizeof(track), TME_LEAVE | TME_NONCLIENT, h, 0};
        TrackMouseEvent(&track);
        edgeHover(h, p.x, p.y);
        if (w == HTMAXBUTTON) {
            mx = p.x;
            my = p.y;
            if (int i = atPoint(mx, my); i != hover) {
                hover = i;
                kickAnim();
                redraw();
            }
            return 0;
        }
        if (hover >= 0) {
            hover = mx = my = -1;
            if (effectiveAnim())
                kickAnim();
            else
                redraw();
        }
        break;
    }
    case WM_MOUSEWHEEL: {
        float wheelDelta = float(GET_WHEEL_DELTA_WPARAM(w));
        if (welcome::active) {
            welcome::scroll = std::clamp(welcome::scroll - wheelDelta*.54f, 0.f, welcome::limit);
            redraw();
            return 0;
        }
        if (downloadsOpen && over(dlPopRect)) {
            dlFirst = std::clamp(dlFirst + (wheelDelta < 0 ? 1 : -1), 0, std::max(0, int(downloads::items.size()) - dlRows));
            redraw();
            return 0;
        }
        if (contextOpen) {
            menuFocus = -1;
            menuFirst = std::clamp(menuFirst + (wheelDelta < 0 ? 2 : -2), 0, int(contextItems.size()) - menuRows);
            redraw();
            return 0;
        }
        double tNow = nowSec();
        if (covering && cardRect().Contains(mx / dpi, my / dpi))
            endCover();
        if (mode == MODE_HISTORY) {
            historyScrollTarget = std::clamp(historyScrollTarget - wheelDelta * 0.55f, 0.f, historyLimit);
            historyScrollLastSec = tNow;
            if (!effectiveAnim())
                historyOffset = historyScrollTarget;
            else
                kickAnim();
            redraw();
        } else if (settingsOpen() && settingsLimit > 0.f) {
            settingsScrollTarget = std::clamp(settingsScrollTarget - wheelDelta * 0.55f, 0.f, settingsLimit);
            settingsScrollLastSec = tNow;
            if (!effectiveAnim())
                settingsOffset = settingsScrollTarget;
            else
                kickAnim();
            redraw();
        } else if (!mode && isSidebarLayout() && side > 160.f && limit > 0.f) {
            scrollTarget = std::clamp(scrollTarget - wheelDelta * 0.65f, 0.f, limit);
            scrollLastSec = tNow;
            if (!effectiveAnim())
                offset = scrollTarget;
            else
                kickAnim();
            tabPillValid = false;
            redraw();
        }
        return 0;
    }
    case WM_MOUSEHWHEEL: {
        bool inChrome = isHorizontal()     ? (my < px(HORIZ_BAR_H))
                        : isRightSidebar() ? (mx >= px(width - side))
                                           : (mx < px(side));
        if (!mode && inChrome && spaces.size() > 1) {
            static ULONGLONG lastSwipeMs = 0;
            ULONGLONG now = GetTickCount64();
            short delta = GET_WHEEL_DELTA_WPARAM(w);
            if (std::abs(delta) >= 60 && now - lastSwipeMs >= 220) {
                lastSwipeMs = now;
                int dir = delta > 0 ? 1 : -1;
                int nextSp = (space + int(spaces.size()) + dir) % int(spaces.size());
                enqueue(Event(3, U(nextSp)));
            }
        }
        return 0;
    }
    case WM_LBUTTONUP:
        finishDrag(true);
        return 0;
    case WM_CANCELMODE:
        closeContextMenu();
        break;
    case WM_CAPTURECHANGED:
        if (HWND(l) != h) {
            if (contextOpen)
                closeContextMenu();
            finishDrag(false);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
        if (covering && cardRect().Contains(x / dpi, y / dpi))
            endCover();
        mx = x;
        my = y;
        kbFocus = {};
        welcome::focus = -1;
        int i = atPoint(x, y);
        if (contextOpen && !contextRect.Contains(x / dpi, y / dpi)) {
            closeContextMenu();
            return 0;
        }
        if (i < 0 && overField(x, y)) {
            static ULONGLONG lastFieldClick = 0;
            ULONGLONG now = GetTickCount64();
            SetFocus(field.hwnd);
            if (now - lastFieldClick < GetDoubleClickTime()) {
                SendMessageW(field.hwnd, EM_SETSEL, 0, -1);
            } else {
                int at = fieldCharAt(x / dpi);
                SendMessageW(field.hwnd, EM_SETSEL, at, at);
                fieldAnchor = at;
                SetCapture(h);
            }
            lastFieldClick = now;
            return 0;
        }
        if (i < 0 && splitActive() && !mode && !popoverOpen() && std::abs(x / dpi - splitDividerX) <= 6.f &&
            cardRect().Contains(x / dpi, y / dpi)) {
            draggingSplit = true;
            SetCapture(h);
            return 0;
        }
        if (i < 0) {
            if (popoverOpen())
                closeTopOverlay();
            else if (!mode && peekOpen && cardRect().Contains(x / dpi, y / dpi))
                closePeek();
            else if (mode && !modalRect().Contains(x / dpi, y / dpi))
                palette(0);
            return 0;
        }
        auto item = hits[i];
        if (contextOpen && item.action != ACT_CTX_ITEM)
            return 0;
        if (item.action == ACT_SET_CORNER_NODE && item.index >= 0 && item.index < int(settingsState.bgColors.size())) {
            selectedCornerIdx = item.index;
            syncPickerFromCorner(item.index);
            auto count = settingsState.bgColors.size();
            if (settingsState.bgPoints.size() != count * 2) {
                vector<int> pts;
                for (size_t j = 0; j < count; ++j) {
                    auto p = pointAt(count, j);
                    pts.push_back(int(p.x*1000));
                    pts.push_back(int(p.y*1000));
                }
                settingsState.bgPoints = std::move(pts);
            }
            auto p = pointAt(count, item.index);
            pointOffsetX = x - px(pointCanvas.X + p.x * pointCanvas.Width);
            pointOffsetY = y - px(pointCanvas.Y + p.y * pointCanvas.Height);
            draggingPoint = true;
            SetCapture(h);
            redraw();
            return 0;
        }
        if ((item.action == 1 || (item.action == 11 && isHorizontal() && !lastHTabSlots.empty())) &&
            !mode && !popoverOpen() && item.index >= 0 && item.index < int(tabs.size())) {
            dragTabId = tabs[item.index].id;
            dragAction = item.action;
            dragGrab = x / dpi - item.rect.X;
            dragPending = true;
            dragFromIdx = item.index;
            dragStartX = x;
            dragStartY = y;
            if (isHorizontal()) {
                SetCapture(h);
                return 0;
            }
        }
        click(item.action, item.index);
        return 0;
    }
    case WM_RBUTTONUP:
    case WM_MBUTTONUP: {
        if (welcome::active) return 0;
        int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
        int i = atPoint(x, y);
        if (i < 0) {
            if (contextOpen)
                closeContextMenu();
            return 0;
        }
        auto item = hits[i];
        if (item.action == 1 || (item.action == 11 && isHorizontal() && !lastHTabSlots.empty()) || item.action == 2) {
            if (m == WM_RBUTTONUP)
                openTabContextMenu(item.index, x / dpi, y / dpi);
            else
                click(2, item.index);
        } else if ((item.action == 3 || item.action == ACT_SPACE_CTX) && m == WM_RBUTTONUP) {
            openSpaceContextMenu(item.index, x / dpi, y / dpi);
        } else if (item.action == 26 && m == WM_RBUTTONUP) {
            for (int fi = 0; fi < int(folders.size()); fi++) {
                if (int(folders[fi].id) == item.index) {
                    openFolderContextMenu(fi, x / dpi, y / dpi);
                    break;
                }
            }
        } else if (item.action == 4) {
            int tab = favoriteTab(item.index);
            if (m == WM_MBUTTONUP) {
                if (tab >= 0)
                    click(2, tab);
            } else {
                vector<ContextItem> items;
                if (tab >= 0)
                    items.push_back({2, tab, T(L"Close tab"), L"", L"\uE711"});
                items.push_back({20, item.index, T(L"Remove favorite"), L"", L"\uE734", true});
                openContextMenu(x / dpi, y / dpi, std::move(items));
            }
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (settingsOpen() && settingsKey(UINT(w)))
            return 0;
        break;
    case WM_APPCOMMAND: {
        if (welcome::active) return TRUE;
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

// The window reopens where it was closed. Windows moves it back on screen if that monitor is gone.
static bool startMaximized = false;
static wstring placementPath() { return folder + L"\\window.dat"; }
static void savePlacement() {
    WINDOWPLACEMENT at{};
    at.length = sizeof(at);
    if (GetWindowPlacement(win, &at))
        lan::writeFileBytes(placementPath(), reinterpret_cast<const char *>(&at), sizeof(at));
}
static void restorePlacement() {
    auto bytes = lan::readFileBytes(placementPath());
    WINDOWPLACEMENT at;
    if (bytes.size() != sizeof(at))
        return;
    memcpy(&at, bytes.data(), sizeof(at));
    if (at.length != sizeof(at))
        return;
    startMaximized = at.showCmd == SW_SHOWMAXIMIZED || (at.flags & WPF_RESTORETOMAXIMIZED);
    at.showCmd = SW_HIDE;
    SetWindowPlacement(win, &at);
}

static bool exists(const wstring &path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }
// Up to v0.0.7 the session and the web profile lived in %LOCALAPPDATA%\GL. Moves them here on the first start.
static bool adoptOldFolder() {
    const wstring old = folder.substr(0, folder.find_last_of(L"\\/") + 1) + L"GL";
    if (GetEnvironmentVariableW(L"GL_HOME", nullptr, 0) || exists(folder + L"\\session.json") ||
        !exists(old + L"\\session.json") || !RemoveDirectoryW(folder.c_str()))
        return true;
    for (int i = 0; i < 20; i++) { // the old version's web processes take a moment to let go of their files
        if (MoveFileW(old.c_str(), folder.c_str()))
            return true;
        Sleep(100);
    }
    MessageBoxW(nullptr, T(L"Close the old GL window and open GL-browser again to keep your tabs."), L"GL-browser",
                MB_ICONINFORMATION);
    return false;
}

// Replace only after Blood has closed a complete snapshot on the same volume.
extern "C" bool gl_replace(Bytes path, size_t n) {
    auto dest = wide(path, n);
    return MoveFileExW((dest + L".tmp").c_str(), dest.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

extern "C" bool gl_start(Bytes path, size_t n) {
    QueryPerformanceFrequency(&qpcFreq);
    updateAnimPref();
    folder = wide(path, n);
    if (!adoptOldFolder())
        return false;
    lockFile = CreateFileW((folder + L"\\session.lock").c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (lockFile == INVALID_HANDLE_VALUE) {
        auto old = FindWindowW(L"GLBrowser", nullptr);
        if (old) {
            ShowWindow(old, SW_RESTORE);
            SetForegroundWindow(old);
        }
        return false;
    }
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
        return false;
    auto instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = proc;
    wc.hInstance = instance;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.lpszClassName = L"GLBrowser";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!RegisterClassExW(&wc))
        return false;
    RECT area;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    dpi = GetDpiForSystem() / 96.f;
    int w = std::min<int>(area.right - area.left - px(50), px(1300));
    int h = std::min<int>(area.bottom - area.top - px(50), px(865));
    // No WS_SYSMENU: it would bring back the native caption buttons. No redirection surface: everything visible
    // is composed, and an unpainted GDI surface would show up as a grey block after resizing.
    win = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP, wc.lpszClassName, L"GL-browser",
                          WS_POPUP | WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX |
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
    if (!gpu.init(win, w, h, dpi))
        return false;
    panel = makePane();
    splitPanel = makePane();
    peekPanel = makePane();
    edit = makeField();
    fonts();
    restorePlacement();
    layout();
    return live::open(lockFile);
}

extern "C" void gl_begin(U w, U i, U flags) {
    welcome::active = (flags & FLAG_SETUP) != 0;
    int nextSpace = int(w);
    if (space != nextSpace) {
        prevColorSpace = space;
        space = nextSpace;
        spaceBlend = effectiveAnim() && IsWindowVisible(win) ? 0.f : 1.f;
        offset = scrollTarget = 0.f;
        tabPillValid = false;
        releaseSplitView();
        if (spaceBlend < 1.f)
            kickAnim();
    }
    reveal = reveal || selected != int(i) || !(flags & (FLAG_REUSE | FLAG_TITLE_UPDATE));
    selected = int(i);
    sidebar = (flags & FLAG_SIDEBAR) != 0;
    if (sidebar)
        autoRevealing = false;
    blocking = (flags & FLAG_BLOCKING) != 0;
    folded = (flags & FLAG_FOLDED) != 0;
    flagSplit = (flags & FLAG_SPLIT) != 0;
    bool nextPaused = (flags & FLAG_PAUSED) != 0;
    if (nextPaused != paused) {
        paused = nextPaused;
        syncMemoryTarget();
        if (paused) {
            breathsLeft = 2;
            breathPhase = 1.5707963f;
            kickAnim();
        }
    }
    if (flags & FLAG_REUSE)
        return;
    recent.clear();
    lastTabRowAdded = -1;
    if (!(flags & FLAG_TITLE_UPDATE)) {
        tabs.clear();
        folders.clear();
        favs.clear();
        spaces.clear();
        splitTabId = 0;
        splitUrl.clear();
        splitScrollY = 0;
    }
}

extern "C" void gl_row(U k, Bytes name, size_t n, Bytes url, size_t m) {
    std::string nameUtf8(reinterpret_cast<const char *>(name), n);
    std::string urlUtf8(reinterpret_cast<const char *>(url), m);
    vector<std::string> parts;
    auto num = [&](size_t i, U fallback = 0) {
        size_t p = 0;
        if (i < parts.size())
            parseU64(parts[i], p, fallback);
        return fallback;
    };
    switch (k) {
    case 3: // Space: name, "accent,icon"
        splitComma(urlUtf8, parts);
        spaces.push_back({wide(name, n), L"", L"", false, 0, 0, int(num(0) % 9), int(num(1) % 9)});
        return;
    case 41: // Folder: name, "id,folded"
        splitComma(urlUtf8, parts);
        folders.push_back({num(0), wide(name, n), num(1) != 0});
        return;
    case 42: // Session: "split_tab,split_ratio,closed_count"
        splitComma(nameUtf8, parts);
        splitTabId = num(0);
        splitRatio = std::clamp(int(num(1, 50)), 25, 75);
        closedCount = int(num(2));
        return;
    case 43: // Split page: scroll, url
        parts = {nameUtf8};
        splitScrollY = num(0);
        splitUrl = wide(url, m);
        return;
    case 44: // Id and folder of the tab row just added
        if (lastTabRowAdded >= 0 && lastTabRowAdded < int(tabs.size())) {
            parts = {nameUtf8, urlUtf8};
            tabs[lastTabRowAdded].id = num(0);
            tabs[lastTabRowAdded].folderId = num(1);
        }
        return;
    case 46:
        if (lastTabRowAdded >= 0 && lastTabRowAdded < int(tabs.size())) {
            tabs[lastTabRowAdded].favorite = wide(name, n);
            tabs[lastTabRowAdded].glance = wide(url, m);
        }
        return;
    case 45: { // Settings JSON
        bool before = settingsState.transparency;
        bool oldLinks = settingsState.glanceLinks;
        parseSettingsJson(urlUtf8);
        if (web && oldLinks != settingsState.glanceLinks)
            setLinkMode(web.Get());
        if (win && before != settingsState.transparency)
            applyGlass(win);
        return;
    }
    }
    auto &list = k == 4 ? favs : k == 17 ? recent : tabs;
    auto u = wide(url, m);
    auto host = clean(u);
    auto title = wide(name, n);
    if (title.empty() || title == u)
        title = host;
    if (isSettingsUrl(u))
        title = T(L"Settings");
    if (k == 30 && current()) {
        auto old = tabs[selected];
        tabs[selected] = {std::move(title), std::move(u), std::move(host), old.pinned, old.id, old.folderId,
                          old.accent, old.icon, std::move(old.favorite), std::move(old.glance)};
    } else {
        list.push_back({std::move(title), std::move(u), std::move(host), k == 5, 0, 0, 0, 0});
        if (k == 1 || k == 5)
            lastTabRowAdded = int(tabs.size()) - 1;
    }
}

extern "C" void gl_present() {
    // All controllers using the same WebView2 profile must start with identical flags.
    if (!live::model->configured) {
        live::model->subpixel = settingsState.subpixelText;
        live::model->configured = true;
    }
    runtimeSubpixel = live::model->subpixel;
    if (welcome::active) {
        if (!IsWindowVisible(win)) {
            welcome::started = nowSec();
            welcome::suggestions = favs;
            kickAnim();
        }
        welcome::previewFavorites();
    }
    pruneKept();
    if (peekOwner && !peekOpen && peekSpace == space &&
        std::none_of(tabs.begin(), tabs.end(), [](const Page &p) { return p.id == peekOwner; }))
        releasePeek();
    SetWindowTextW(win, current() ? (tabs[selected].name + L" · GL-browser").c_str() : L"GL-browser");
    if (splitActive())
        targetSplitView();
    else
        releaseSplitView();
    lan::refreshExportIfRunning();
    watchEdges();
    float targetSide = !isHorizontal() && chromeShown() ? activeSidebarWidth() : activeCardPadding();
    float targetTop = isHorizontal() && chromeShown() ? HORIZ_BAR_H : 0.f;
    if (!IsWindowVisible(win)) {
        lastTabLayoutMode = settingsState.tabLayout;
        sideSpring.snap(targetSide);
        side = targetSide;
        topBarSpring.snap(targetTop);
        layout();
        ShowWindow(win, startMaximized ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL);
    } else if (lastTabLayoutMode != settingsState.tabLayout ||
               std::abs(sideSpring.target - targetSide) > 0.5f ||
               std::abs(topBarSpring.target - targetTop) > 0.5f ||
               splitActive() != laidOutSplit) {
        layout();
    } else {
        if (mode)
            suggestions();
        updateView();
        redraw();
    }
}

extern "C" void gl_control(U code) {
    if (code == TIMER_SAVE)
        SetTimer(win, TIMER_SAVE, 650, nullptr);
    else if (code == 99)
        SetWindowTextW(win, L"GL-browser · Could not save session");
    else
        click(int(code), 0);
}

// GL-browser shortcuts. Called for keys pressed in the window and for keys pressed inside a page.
static bool runAccelerator(UINT k) {
    const bool ctrl = GetKeyState(VK_CONTROL) < 0, alt = GetKeyState(VK_MENU) < 0, shift = GetKeyState(VK_SHIFT) < 0;
    if (welcome::active && alt)
        return k != VK_F4 && k != VK_SPACE;
    if (welcome::active) {
        if (welcome::leaving || GetCapture() == win)
            return true;
        if (welcome::age() < 1.4f) {
            welcome::started = nowSec() - 2;
            redraw();
            return true;
        }
        int &focus = welcome::focus;
        if (k == VK_ESCAPE) {
            if (selectedCornerIdx >= 0)
                click(ACT_SET_PICKER_CLOSE, 0);
            else
                welcome::navigate(welcome::page ? welcome::Back : welcome::Finish, 0);
        } else if (k == VK_TAB && !hits.empty()) {
            int n = int(hits.size());
            for (int j = 0; j < n; ++j) {
                focus = ((focus < 0 ? (shift ? 0 : n-1) : focus) + (shift ? n-1 : 1)) % n;
                auto &hit = hits[focus];
                if (hit.action > 52 && hit.rect.Height > 1.f && hit.rect.Width > 1.f)
                    break;
            }
            redraw();
        } else if (k == VK_PRIOR || k == VK_NEXT) {
            welcome::scroll = std::clamp(welcome::scroll + (k == VK_NEXT ? 110.f : -110.f), 0.f, welcome::limit);
            focus = -1;
            redraw();
        } else if (focus >= 0 && focus < int(hits.size()) && hits[focus].action == ACT_SET_SLIDER &&
                   (k == VK_LEFT || k == VK_RIGHT)) {
            int i = hits[focus].index;
            setSliderValue(i, sliderValue(i) + (k == VK_LEFT ? -1 : 1));
            sendSetting(kSliders[i].field);
        } else if (k == VK_RETURN || k == VK_SPACE) {
            if (focus < 0 || focus >= int(hits.size()))
                welcome::navigate(welcome::Next, 0);
            else {
                auto item = hits[focus];
                if (item.action != ACT_SET_SLIDER && item.action != ACT_SET_PICKER_SV && item.action != ACT_SET_PICKER_HUE)
                    click(item.action, item.index);
            }
        }
        return true;
    }
    if (contextOpen && !ctrl && !alt) {
        int count = int(contextItems.size());
        if (k == VK_UP || k == VK_DOWN) {
            menuFocus = menuFocus < 0 ? (k == VK_UP ? count-1 : 0) : (menuFocus + (k == VK_UP ? -1 : 1) + count) % count;
            menuFirst = std::clamp(menuFirst, menuFocus - menuRows + 1, menuFocus);
            redraw();
            return true;
        }
        if (k == VK_LEFT && !contextParents.empty()) {
            click(ACT_CTX_ITEM, 0);
            return true;
        }
        if (menuFocus >= 0 && (k == VK_RETURN || (k == VK_RIGHT && contextItems[menuFocus].action == ACT_SUBMENU))) {
            click(ACT_CTX_ITEM, menuFocus);
            return true;
        }
    }
    if (ctrl && alt)
        return false; // AltGr types characters
    if (!ctrl) {
        if (mode)
            return false;
        if (k == VK_F5)
            click(22, 0);
        else if (alt && (k == VK_LEFT || k == VK_RIGHT))
            nav(k == VK_LEFT ? 53 : 54);
        else
            return false;
        return true;
    }
    switch (k) {
    case 'D':
        if (!shift && current() && !settingsTabActive()) {
            if (mode)
                palette(0);
            click(ACT_TAB_FAVORITE, selected);
            return true;
        }
        break;
    case VK_OEM_PLUS:
    case VK_ADD:
        stepZoom(10);
        return true;
    case VK_OEM_MINUS:
    case VK_SUBTRACT:
        stepZoom(-10);
        return true;
    case '0':
    case VK_NUMPAD0:
        stepZoom(0);
        return true;
    case 'N':
        click(ACT_NEW_WINDOW, 0);
        return true;
    case VK_OEM_COMMA:
        click(ACT_OPEN_SETTINGS, -1);
        return true;
    case 'Y':
        palette(mode == MODE_HISTORY ? 0 : MODE_HISTORY);
        return true;
    case 'F':
        if (mode)
            palette(0);
        openFind();
        return true;
    case 'P':
        if (shift)
            palette(MODE_ACTIONS);
        else
            printPage();
        return true;
    }
    if (peekOpen && !mode && k == 'W' && GetKeyState(VK_SHIFT) >= 0) {
        closePeek();
        return true;
    }
    if (k != VK_TAB && !(k >= '1' && k <= '9') && !wcschr(L"TLWSRDH", wchar_t(k)))
        return false;
    if (mode)
        palette(0);
    keyEvent(k);
    return true;
}

// Handles one message, or one animation frame as soon as the monitor is ready for it.
static void pump() {
    MSG msg;
    if (animActive) {
        HANDLE ready = gpu.frameReady;
        const DWORD n = ready && !gpu.frameCredit ? 1 : 0;
        // The monitor is already waiting for a repaint: paint as soon as the pending input is handled.
        const DWORD wait = n ? 33 : gpu.frameCredit && animDirty ? 0 : 8;
        DWORD r = MsgWaitForMultipleObjectsEx(n, &ready, wait, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (r == WAIT_TIMEOUT || (n && r == WAIT_OBJECT_0) || nowSec() - lastQpcSec > 0.03) {
            gpu.frameCredit |= r == WAIT_OBJECT_0 && n;
            tickAnim();
            return;
        }
        if (!PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            return;
    } else if (GetMessageW(&msg, nullptr, 0, 0) <= 0) {
        enqueue(Event(0));
        return;
    }
    if (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) {
        if (runAccelerator(UINT(msg.wParam)))
            return;
        if (msg.wParam == VK_ESCAPE && activeField() != msg.hwnd) {
            if (!closeTopOverlay() && web)
                web->Stop();
            return;
        }
    }
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
}

// Ask the outgoing view for its last frame before closing it. Bound the wait
// even when Chromium is suspended or the renderer is unresponsive.
static void live::sendPosition(Window &to, ICoreWebView2 *view, U tab, bool muted) {
    if (!view || tab != to.primary)
        return;
    struct Result { bool ready = false; U position = 0; };
    auto result = std::make_shared<Result>();
    const U url = fnv1a64(utf8(sourceOf(view)));
    auto hr = view->ExecuteScript(LR"JS((()=>{
const v=document.querySelector('video.html5-main-video')||document.querySelector('video');
if(!v||!v.readyState)return 0;
const t=2+2*Math.round(v.currentTime*1000)+Number(!v.paused);v.pause();return t})())JS",
        Callback<ICoreWebView2ExecuteScriptCompletedHandler>([result](HRESULT hr, LPCWSTR json) -> HRESULT {
            if (SUCCEEDED(hr) && json)
                result->position = _wcstoui64(json, nullptr, 10);
            result->ready = true;
            return S_OK;
        }).Get());
    if (FAILED(hr))
        return;
    auto deadline = GetTickCount64() + 150;
    SetTimer(win, TIMER_SCROLL_GUARD, 150, nullptr);
    while (!result->ready && GetTickCount64() < deadline)
        pump();
    KillTimer(win, TIMER_SCROLL_GUARD);
    if (result->position >= 2) {
        to.incoming = {tab, url, result->position / 2 - 1, bool(result->position % 2), muted};
        PostMessageW(to.hwnd, changed, 0, 0);
    }
}

// Reads the live page: returns its scroll, and leaves the rest in leftState and leftHold.
static U captureState(U patience = 180) {
    leftState.clear();
    leftHold = HOLD_NONE;
    if (!web || loading || failed || restoring)
        return UINT64_MAX;
    struct Capture {
        bool ready = false;
        U y = UINT64_MAX;
        int hold = HOLD_NONE;
        wstring state;
    };
    auto result = std::make_shared<Capture>();
    auto hr = web->ExecuteScript(
        kStateScript,
        Callback<ICoreWebView2ExecuteScriptCompletedHandler>([result](HRESULT hr, LPCWSTR json) -> HRESULT {
            if (SUCCEEDED(hr) && json && json[0] == L'[' && iswdigit(json[1])) { // [scroll,hold,{state}]
                wchar_t *end = nullptr;
                result->y = _wcstoui64(json + 1, &end, 10);
                result->hold = *end == L',' ? int(wcstol(end + 1, &end, 10)) : HOLD_NONE;
                if (*end == L',')
                    result->state.assign(end + 1, wcslen(end + 1) - 1);
            }
            result->ready = true;
            return S_OK;
        }).Get());
    if (FAILED(hr))
        return UINT64_MAX;
    auto deadline = GetTickCount64() + patience;
    SetTimer(win, TIMER_SCROLL_GUARD, UINT(patience), nullptr);
    while (!result->ready && GetTickCount64() < deadline)
        pump();
    KillTimer(win, TIMER_SCROLL_GUARD);
    leftState = std::move(result->state);
    leftHold = result->hold;
    return result->y;
}

// The whole window is going to sleep: keep a picture of the page to wake up to.
static void shootLive() {
    rememberPage();
    auto done = std::make_shared<bool>(false);
    if (!takeShot(web.Get(), controller.Get(), owner, [done] { *done = true; }))
        return;
    const auto deadline = GetTickCount64() + 400;
    SetTimer(win, TIMER_SCROLL_GUARD, 400, nullptr);
    while (!*done && GetTickCount64() < deadline)
        pump();
    KillTimer(win, TIMER_SCROLL_GUARD);
}

extern "C" U gl_next(U *index, U *id, U *y, unsigned char *data, size_t n, unsigned char *title,
                     size_t m) {
    live::unlock();
    while (queue.empty())
        pump();
    auto e = std::move(queue.front());
    queue.pop_front();
    if (e.code == 0 || e.code == 1 || e.code == 3 || e.code == 4 || e.code == 7 || e.code == 10 ||
        e.code == 15 || e.code == 17 || e.code == 34 ||
        (e.code == 40 && ((e.index % 256) == 9 || e.index == 'H' || (e.index >= 49 && e.index <= 57)))) {
        e.owner = owner;
        const bool sleeping = e.code == 34 || (e.code == 15 && !paused);
        if (ComPtr<ICoreWebView2_3> v3; sleeping && web && SUCCEEDED(web.As(&v3))) {
            v3->Resume(); // a suspended page cannot answer
            controller->put_IsVisible(TRUE);
        }
        e.y = captureState(sleeping ? 800 : 180);
        if (sleeping && web && !leftState.empty())
            shootLive();
    }
    live::lock();
    // Discard metadata queued before another window took this particular view.
    if (e.code == 30 && live::other(e.owner))
        e.code = 55;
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

extern "C" void gl_finish() {
    savePlacement();
    live::close();
    KillTimer(win, TIMER_ANIM);
    KillTimer(win, TIMER_AUTOREVEAL_HIDE);
    KillTimer(win, TIMER_FIND_DEBOUNCE);
    animActive = false;
    owner = 0;
    closeAllKept();
    lan::stop();
    downloads::releaseAll();
    releaseSplitView();
    closeContextMenu();
    releasePeek();
    releaseView();
    env.Reset();
    wallData.reset();
    dropPreviews();
    releaseFaviconCache();
    releaseDrawCache();
    gpu.shutdown();
    DestroyWindow(win);
    if (fieldFont)
        DeleteObject(fieldFont);
    CoUninitialize();
    CloseHandle(lockFile);
}
