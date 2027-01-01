#include "webview.hpp"
#include <commctrl.h>
#include "chrome.hpp"
#include "live.hpp"

static HANDLE lockFile = INVALID_HANDLE_VALUE;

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
    ofn.hwndOwner = ui->win;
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
        if (OpenClipboard(ui->win)) {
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
    if (GetActiveWindow() != ui->win)
        return;
    if (HWND f = activeField())
        SetFocus(f);
    else if (ui->peekOpen && ui->peekController && !ui->mode && !ui->modalClosing)
        ui->peekController->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
    else if (ui->mode || ui->modalClosing || !ui->controller || !IsWindowVisible(ui->panel))
        SetFocus(ui->win);
    else
        ui->controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}

static bool closeTopOverlay() {
    if (ui->contextOpen) {
        closeContextMenu();
    } else if (ui->splitSnapOpen) {
        ui->splitSnapOpen = false;
        restoreFocus();
        redraw();
    } else if (ui->shieldOpen || ui->downloadsOpen) {
        ui->shieldOpen = ui->downloadsOpen = false;
        restoreFocus();
        redraw();
    } else if (ui->mode) {
        palette(0);
    } else if (ui->findOpen) {
        closeFind();
    } else if (settingsTabActive()) {
        enqueue(Event(2, ui->selected));
    } else if (ui->peekOpen) {
        closePeek();
        restoreFocus();
    } else {
        return false;
    }
    return true;
}

static void pokeCaret() {
    ui->caretOn = true;
    ui->caretSince = GetTickCount64();
    SetTimer(ui->win, TIMER_CARET, 530, nullptr);
    redraw();
}
static void accept(int i);
static void moveChoice(int d) {
    int n = ui->mode == MODE_HISTORY ? int(ui->filteredHistoryIndices.size()) : int(ui->rows.size());
    if (!n)
        return;
    selectChoice((ui->choice + d + n) % n);
    if (ui->mode == MODE_HISTORY)
        scrollHistoryTo(ui->choice);
}
static LRESULT CALLBACK fieldProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    WindowScope scope(windowFor(h));
    const bool shift = GetKeyState(VK_SHIFT) < 0;
    if (m == WM_GETDLGCODE)
        return DLGC_WANTALLKEYS;
    if (m == WM_KEYDOWN) {
        if (w == VK_ESCAPE) {
            closeTopOverlay();
            return 0;
        }
        if (w == VK_RETURN) {
            if (h == ui->findEdit)
                runFind(!shift, false);
            else
                accept(ui->choice);
            return 0;
        }
        if (w == 'A' && GetKeyState(VK_CONTROL) < 0) {
            SendMessageW(h, EM_SETSEL, 0, -1);
            return 0;
        }
        if (h == ui->edit && (w == VK_UP || w == VK_DOWN || w == VK_TAB)) {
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
    HWND h = CreateWindowExW(WS_EX_LAYERED, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, ui->win, nullptr,
                             GetModuleHandleW(nullptr), nullptr);
    SetLayeredWindowAttributes(h, 0, 0, LWA_ALPHA);
    SendMessageW(h, WM_SETFONT, WPARAM(ui->fieldFont), FALSE);
    SendMessageW(h, EM_SETLIMITTEXT, 8192, 0);
    SetWindowSubclass(h, fieldProc, 1, 0);
    return h;
}

static void openFind() {
    if (!ui->web || ui->mode || ui->paused)
        return;
    ui->shieldOpen = ui->downloadsOpen = false;
    closeContextMenu();
    if (!ui->findEdit) // created after the command bar field, which automation expects to find first
        ui->findEdit = makeField();
    ui->findOpen = true;
    ShowWindow(ui->findEdit, SW_SHOWNOACTIVATE);
    SetFocus(ui->findEdit);
    SendMessageW(ui->findEdit, EM_SETSEL, 0, -1);
    if (GetWindowTextLengthW(ui->findEdit))
        runFind(true, true);
    redraw();
}

static void closeFind() {
    if (!ui->findOpen)
        return;
    ui->findOpen = false;
    KillTimer(ui->win, TIMER_FIND_DEBOUNCE);
    stopFind();
    restoreFocus();
    if (ui->findEdit)
        ShowWindow(ui->findEdit, SW_HIDE);
    redraw();
}

static void printPage() {
    ComPtr<ICoreWebView2_16> v16;
    if (ui->web && !ui->paused && SUCCEEDED(ui->web.As(&v16)))
        v16->ShowPrintUI(COREWEBVIEW2_PRINT_DIALOG_KIND_BROWSER);
}

static void applyGlass(HWND window) {
    HIGHCONTRASTW contrast = {};
    contrast.cbSize = sizeof(contrast);
    SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0);
    const bool highContrast = (contrast.dwFlags & HCF_HIGHCONTRASTON) != 0;
    const bool wantGlass = !highContrast && ui->settingsState.transparency;
    DWM_SYSTEMBACKDROP_TYPE material = wantGlass ? DWMSBT_TRANSIENTWINDOW : DWMSBT_NONE;
    HRESULT hr = DwmSetWindowAttribute(window, DWMWA_SYSTEMBACKDROP_TYPE, &material, sizeof(material));
    ui->glass = wantGlass && SUCCEEDED(hr);
    MARGINS margins = ui->glass ? MARGINS{-1, -1, -1, -1} : MARGINS{1, 1, 1, 1};
    if (FAILED(DwmExtendFrameIntoClientArea(window, &margins)))
        ui->glass = false;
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
        if (c && (IsWindowVisible(h) || (h == ui->panel && ui->covering)))
            c->put_Bounds({0, 0, w, ht});
    }
    int d = px(radius * 2.f);
    int winW = 0, winH = 0;
    if (clipToFrame && ui->win) {
        RECT cr{};
        GetClientRect(ui->win, &cr);
        winW = cr.right;
        winH = cr.bottom;
    }
    auto &shape = state.pendingShape;
    shape = {w, ht, d, flush ? ui->settingsState.tabLayout + 1 : 0, clipToFrame ? 1 : 0, winW, winH,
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
    state.shape.swap(shape);
}

static void layoutPanelOnly() {
    if (!ui->panel || IsIconic(ui->win))
        return;
    auto &splitState = ui->splitState, &peekState = ui->peekState;
    RectF a = cardRect(true), b;
    const bool windowRound = windowFloating();
    ui->laidOutSplit = splitActive();
    const bool flush = ui->sidebar && !ui->laidOutSplit && activeCardPadding() <= 0.5f;
    const float radius = cardRadius();
    if (ui->laidOutSplit) {
        splitPanes(cardRect(true), a, b);
        const RectF &first = ui->splitSwapped ? b : a;
        ui->splitDividerPos = ui->splitLayout == 1 ? first.GetBottom() + SPLIT_GAP * 0.5f : first.GetRight() + SPLIT_GAP * 0.5f;
    }
    auto holes = chromeHoles();
    if (!ui->sidebar) {
        if (!isHorizontal() && ui->side > activeCardPadding())
            holes.push_back({{sidebarOriginX(), 0, ui->side, ui->height}, 0});
        if (cardRect().Y > a.Y)
            holes.push_back({{0, 0, ui->width, cardRect().Y}, 0});
    }
    placePane(ui->panel, ui->controller.Get(), a, radius, flush, holes, ui->panelState, windowRound);
    if (ui->laidOutSplit)
        placePane(ui->splitPanel, ui->splitController.Get(), b, radius, false, holes, splitState, windowRound);
    if (ui->peekOpen) {
        RectF r = peekRect();
        if (!holes.empty())
            holes.erase(holes.begin(), holes.begin() + 3); // sheet and two controls
        placePane(ui->peekPanel, ui->peekController.Get(), r, peekRadius(), false, holes,
                  peekState, windowRound);
    }
    floatPlace();
}

static void watchEdges() {
    // Watch for the pointer only in the active window, while there is hidden chrome it can bring back.
    auto &watching = ui->watching;
    // A maximised page can reach the top of the screen, so the drag strip there needs watching too.
    const bool watch = ui->windowActive && ((!isHorizontal() && (IsZoomed(ui->win) || !ui->sidebar)) || (!ui->sidebar && ui->settingsState.sidebarAutoReveal));
    if (watch != watching) {
        watching = watch;
        if (watch)
            SetTimer(ui->win, TIMER_EDGE, 60, nullptr);
        else
            KillTimer(ui->win, TIMER_EDGE);
    }
}

static void layout() {
    if (!ui->panel || !ui->edit || IsIconic(ui->win))
        return;
    RECT r;
    GetClientRect(ui->win, &r);
    ui->width = r.right / ui->dpi;
    ui->height = r.bottom / ui->dpi;
    float targetSide = !isHorizontal() && chromeShown() ? activeSidebarWidth() : activeCardPadding();
    float targetTop = isHorizontal() && chromeShown() ? HORIZ_BAR_H : 0.f;
    watchEdges();
    ui->sideSpring.target = targetSide;
    ui->topBarSpring.target = targetTop;
    bool snapNow = !effectiveAnim() || !IsWindowVisible(ui->win) || ui->lastTabLayoutMode != ui->settingsState.tabLayout || ui->draggingSidebar;
    if (ui->lastTabLayoutMode != ui->settingsState.tabLayout) {
        ui->lastTabLayoutMode = ui->settingsState.tabLayout;
        ui->tabPillValid = false;
    }
    if (snapNow) {
        ui->sideSpring.snap(targetSide);
        ui->side = targetSide;
        ui->topBarSpring.snap(targetTop);
    } else if (std::abs(ui->sideSpring.pos - targetSide) > 0.35f ||
               std::abs(ui->topBarSpring.pos - targetTop) > 0.25f) {
        kickAnim();
    } else {
        ui->side = targetSide;
    }
    layoutPanelOnly();
    if (ui->mode)
        suggestions();
    updateView();
    redraw();
}

static void fonts() {
    HFONT old = ui->fieldFont;
    ui->fieldFont = CreateFontW(-px(17.5f), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                            L"Segoe UI");
    for (HWND h : {ui->edit, ui->findEdit})
        if (h)
            SendMessageW(h, WM_SETFONT, WPARAM(ui->fieldFont), FALSE);
    if (old)
        DeleteObject(old);
}

static void kickAnim() {
    ui->animAgain = true; // also keeps a tick alive when drawing its last frame started something new
    if (ui->animActive || ui->minimized || !ui->win)
        return;
    ui->lastQpcSec = nowSec();
    ui->animActive = true;
    while (ui->gpu.frameReady && WaitForSingleObject(ui->gpu.frameReady, 0) == WAIT_OBJECT_0) // forget old frames
        ui->gpu.frameCredit = true;
    // pump() paces frames; the timer only matters inside system loops such as moving or resizing.
    SetTimer(ui->win, TIMER_ANIM, 15, nullptr);
}

static void tickAnim() {
    double now = nowSec();
    float dt = std::clamp(float(now - ui->lastQpcSec), 0.001f, 0.05f);
    ui->lastQpcSec = now;
    bool more = false;
    if (now - ui->downloadStart < 1.1)
        more = true;
    if (welcome::tick(now))
        more = true;
    bool anyDirty = ui->animDirty || more;
    ui->animDirty = ui->animAgain = false;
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

    if (ui->sideSpring.step(dt)) {
        ui->side = ui->sideSpring.pos;
        anyDirty = true;
        more = true;
    } else if (ui->side != ui->sideSpring.target) {
        ui->side = ui->sideSpring.target;
        anyDirty = true;
    }

    if (!ui->topEdgeSpring.settled()) {
        more |= ui->topEdgeSpring.step(dt);
        anyDirty = true;
    }

    if (ui->topBarSpring.step(dt)) {
        anyDirty = true;
        more = true;
    } else if (std::abs(ui->topBarSpring.pos - ui->topBarSpring.target) > 0.01f) {
        ui->topBarSpring.pos = ui->topBarSpring.target;
        anyDirty = true;
    }

    // The opening animation starts once the page behind it has been captured.
    if (ui->pendingCaptures && ui->mode) {
        more = true;
    } else {
        bool moved = !ui->modalSpring.settled();
        if (!spring(ui->modalSpring) && ui->modalClosing) {
            finishModal();
            anyDirty = true;
        }
        anyDirty |= moved;
    }
    for (Spring *sp : {&ui->rowSpring, &ui->settingsCatSpring, &ui->popSpring, &ui->downloadPulse}) {
        anyDirty |= !sp->settled();
        spring(*sp);
    }
    if (ui->tabPillValid) {
        anyDirty |= !ui->tabPillSpring.settled();
        spring(ui->tabPillSpring);
    }
    for (auto &ws : ui->hTabWidthSprings) {
        anyDirty |= !ws.settled();
        spring(ws);
    }

    // Wheel scrolling, and scrollbars that fade out after 0.8 s.
    float scrollEase = 1.f - expf(-16.f * dt);
    if (std::abs(ui->scrollTarget - ui->offset) > 0.2f) {
        ui->offset += (ui->scrollTarget - ui->offset) * scrollEase;
        if (std::abs(ui->scrollTarget - ui->offset) <= 0.2f)
            ui->offset = ui->scrollTarget;
        else
            more = true;
        ui->tabPillValid = false;
        anyDirty = true;
    }
    if (std::abs(ui->historyScrollTarget - ui->historyOffset) > 0.2f) {
        ui->historyOffset += (ui->historyScrollTarget - ui->historyOffset) * scrollEase;
        if (std::abs(ui->historyScrollTarget - ui->historyOffset) <= 0.2f)
            ui->historyOffset = ui->historyScrollTarget;
        else
            more = true;
        anyDirty = true;
    }
    if (std::abs(ui->settingsScrollTarget - ui->settingsOffset) > 0.2f) {
        ui->settingsOffset += (ui->settingsScrollTarget - ui->settingsOffset) * scrollEase;
        if (std::abs(ui->settingsScrollTarget - ui->settingsOffset) <= 0.2f)
            ui->settingsOffset = ui->settingsScrollTarget;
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
    bool sbHot = isSidebarLayout() && !ui->mode && ui->limit > 0.f && (ui->mx / ui->dpi) >= ox + ui->side - 12.f &&
                 (ui->mx / ui->dpi) <= ox + ui->side;
    if (sbHot)
        ui->scrollLastSec = now;
    tickScrollbarAlpha(ui->scrollBarAlpha, ui->scrollLastSec, isSidebarLayout() && !ui->mode && ui->limit > 0.f);
    tickScrollbarAlpha(ui->historyScrollBarAlpha, ui->historyScrollLastSec, ui->mode == MODE_HISTORY && ui->historyLimit > 0.f);
    tickScrollbarAlpha(ui->settingsScrollBarAlpha, ui->settingsScrollLastSec,
                       settingsOpen() && ui->settingsLimit > 0.f);

    float twGoal = sbHot ? 5.f : 2.5f;
    if (std::abs(ui->scrollThumbW - twGoal) > 0.05f) {
        ui->scrollThumbW += (twGoal - ui->scrollThumbW) * scrollEase;
        if (std::abs(ui->scrollThumbW - twGoal) <= 0.05f)
            ui->scrollThumbW = twGoal;
        else
            more = true;
        anyDirty = true;
    }

    // Split View divider hover bloom.
    auto overSplitDivider = [&](float mx, float my, float pad) {
        if (mx < 0 || my < 0 || !cardRect().Contains(mx, my))
            return false;
        float dist = ui->splitLayout == 1 ? std::abs(my - ui->splitDividerPos) : std::abs(mx - ui->splitDividerPos);
        return dist <= pad;
    };
    bool overSplitPill = splitControlsShown() && ui->mx >= 0 && splitControlsRect().Contains(ui->mx / ui->dpi, ui->my / ui->dpi);
    bool divHot = splitActive() && !ui->mode &&
                  (ui->draggingSplit || ui->splitSnapOpen || overSplitPill ||
                   overSplitDivider(ui->mx / ui->dpi, ui->my / ui->dpi, 14.f));
    float divGoal = divHot ? 1.f : 0.f;
    if (std::abs(ui->splitHoverAlpha - divGoal) > 0.01f) {
        ui->splitHoverAlpha += (divGoal - ui->splitHoverAlpha) * scrollEase;
        if (std::abs(ui->splitHoverAlpha - divGoal) <= 0.01f)
            ui->splitHoverAlpha = divGoal;
        else
            more = true;
        anyDirty = true;
    }

    // Sidebar resize edge hover bloom.
    bool edgeHot = sidebarEdgeShown() && !popoverOpen() && !ui->draggingTab &&
                   (ui->draggingSidebar || (ui->mx >= 0 && std::abs(ui->mx / ui->dpi - sidebarEdgeX()) <= 8.f));
    float edgeGoal = edgeHot ? 1.f : 0.f;
    if (std::abs(ui->sidebarHoverAlpha - edgeGoal) > 0.01f) {
        ui->sidebarHoverAlpha += (edgeGoal - ui->sidebarHoverAlpha) * scrollEase;
        if (std::abs(ui->sidebarHoverAlpha - edgeGoal) <= 0.01f)
            ui->sidebarHoverAlpha = edgeGoal;
        else
            more = true;
        anyDirty = true;
    }

    if (ui->spaceBlend < 1.f) {
        ui->spaceBlend = std::min(1.f, ui->spaceBlend + dt * 3.8f);
        anyDirty = true;
        if (ui->spaceBlend < 1.f)
            more = true;
    }

    if (ui->bgFade < 1.f) {
        ui->bgFade = std::min(1.f, ui->bgFade + dt * 4.2f);
        anyDirty = true;
        if (ui->bgFade < 1.f)
            more = true;
    }

    float ease = 1.f - expf(-16.f * dt);
    float trafX0 = isHorizontal()     ? (ui->width - 78.f)
                   : isRightSidebar() ? (ox + ui->side - 76.f)
                                      : (ox + 8.f);
    float trafY0 = isHorizontal() ? 6.f : 12.f;
    bool tTarget = !ui->mode && RectF{trafX0, trafY0, 76.f, 28.f}.Contains(ui->mx / ui->dpi, ui->my / ui->dpi);
    float tGoal = tTarget ? 1.f : 0.f;
    if (std::abs(ui->trafficHover - tGoal) > 0.008f) {
        ui->trafficHover += (tGoal - ui->trafficHover) * ease;
        if (std::abs(ui->trafficHover - tGoal) <= 0.008f)
            ui->trafficHover = tGoal;
        else
            more = true;
        anyDirty = true;
    }
    int favLay = std::clamp(ui->settingsState.favLayout, 0, 3);
    int cols = favLay == 0 ? 2 : (favLay == 1 ? 3 : 4);
    float tileH = favLay == 0 ? 58.f : (favLay == 1 ? 52.f : 40.f);
    float rowPitchF = tileH + 7.f;
    float gap = favLay == 2 ? 5.f : 7.f;
    float fw = (ui->side - 20.f - gap * float(cols - 1)) / float(cols);
    for (int i = 0; i < 8; i++) {
        float goal = 0.f;
        if (!ui->mode && isSidebarLayout() && favLay < 3 && i < int(ui->favs.size())) {
            RectF r{ox + 10.f + float(i % cols) * (fw + gap), 99.f + float(i / cols) * rowPitchF, fw, tileH};
            if (!popoverOpen() && r.Contains(ui->mx / ui->dpi, ui->my / ui->dpi))
                goal = 1.f;
        }
        if (std::abs(ui->favHover[i] - goal) > 0.008f) {
            ui->favHover[i] += (goal - ui->favHover[i]) * ease;
            if (std::abs(ui->favHover[i] - goal) <= 0.008f)
                ui->favHover[i] = goal;
            else
                more = true;
            anyDirty = true;
        }
    }

    // The sleeping moon breathes a couple of times, then rests so a hibernated window costs no CPU.
    if (ui->breathsLeft && ui->paused && !ui->minimized && !ui->mode) {
        ui->breathPhase += dt * 2.6f;
        if (ui->breathPhase >= 7.8539816f) { // a full turn past the bright rest pose at pi/2
            ui->breathPhase -= 6.2831853f;
            if (!--ui->breathsLeft)
                ui->breathPhase = 1.5707963f;
        }
        anyDirty = more = true;
    }

    if (anyDirty)
        renderChrome();

    if (!more && !ui->animAgain) {
        KillTimer(ui->win, TIMER_ANIM);
        ui->animActive = false;
    }
}

namespace uia {
static void dialogOpened();
}
static void click(int a, int i);
static void nav(int k) {
    if (ui->peekOpen && ui->peekWeb) {
        if (k == 53)
            ui->peekWeb->GoBack();
        else if (k == 54)
            ui->peekWeb->GoForward();
        else
            ui->peekWeb->Reload();
        return;
    }
    if (!ui->web)
        return;
    if (k == 53)
        goHistory(-1);
    else if (k == 54)
        goHistory(1);
    else if (ui->loading)
        ui->web->Stop();
    else
        ui->web->Reload();
}

static void accept(int i) {
    if (ui->mode == MODE_HISTORY) {
        click(ACT_HIST_OPEN_ROW, i);
        return;
    }
    if (i < 0 || i >= int(ui->rows.size()))
        return;
    auto row = ui->rows[i];
    auto q = fieldText(ui->edit);
    if (row.code == 19 && ui->mode != 19) {
        click(ACT_SPACE_RENAME, ui->space);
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
    for (int i = int(ui->hits.size()) - 1; i >= 0; i--)
        if (ui->hits[i].rect.Contains(x / ui->dpi, y / ui->dpi))
            return i;
    return -1;
}

static void updateSliderAt(int i, int xPx) {
    const auto &r = ui->settingsSliderRects[i];
    const auto &def = kSliders[i];
    if (r.Width > 4.f)
        setSliderValue(i, def.lo + int(std::round(std::clamp((float(xPx) / ui->dpi - r.X) / r.Width, 0.f, 1.f) *
                                                  float(def.hi - def.lo))));
}

static void setPickedColor() {
    if (ui->selectedCornerIdx < 0 || ui->selectedCornerIdx >= int(ui->settingsState.bgColors.size()))
        return;
    ui->settingsState.bgColors[size_t(ui->selectedCornerIdx)] = hsvToRgb(ui->pickerH, ui->pickerS, ui->pickerV);
    redraw();
}
static void updatePickerSVAt(int xPx, int yPx) {
    if (ui->pickerSVRect.Width <= 4.f || ui->pickerSVRect.Height <= 4.f)
        return;
    ui->pickerS = std::clamp((float(xPx) / ui->dpi - ui->pickerSVRect.X) / ui->pickerSVRect.Width, 0.f, 1.f);
    ui->pickerV = std::clamp(1.f - (float(yPx) / ui->dpi - ui->pickerSVRect.Y) / ui->pickerSVRect.Height, 0.f, 1.f);
    setPickedColor();
}

static void updatePickerHueAt(int xPx) {
    if (ui->pickerHueRect.Width <= 4.f)
        return;
    float norm = std::clamp((float(xPx) / ui->dpi - ui->pickerHueRect.X) / ui->pickerHueRect.Width, 0.f, 1.f);
    ui->pickerH = norm * 359.5f;
    setPickedColor();
}

static void commitBgColors() {
    if (ui->settingsState.bgPoints.size() != 2 * ui->settingsState.bgColors.size())
        ui->settingsState.bgPoints.clear();
    wstring patch = L"{\"bg_colors\":[";
    for (size_t i = 0; i < ui->settingsState.bgColors.size(); ++i)
        patch += (i ? L",\"" : L"\"") + formatHexRGB(ui->settingsState.bgColors[i]) + L"\"";
    patch += L"],\"bg_points\":[";
    for (size_t i = 0; i < ui->settingsState.bgPoints.size(); ++i)
        patch += (i ? L"," : L"") + std::to_wstring(ui->settingsState.bgPoints[i]);
    sendSetting(patch + L"]}");
}

static wstring readClipboardText() {
    if (!OpenClipboard(ui->win))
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
    if (fi < 0 || fi >= int(ui->folders.size()))
        return;
    U fid = ui->folders[fi].id;
    vector<ContextItem> items = {
        {ACT_OPEN_RENAME_FOLDER, int(fid), L"Rename Folder", L"", L"\uE8AC", false},
        {ACT_OPEN_NEW_FOLDER, 0, L"New Folder", L"", L"\uE8F4", false},
        {27, int(fid), L"Delete Folder", L"", L"\uE74D", true},
    };
    openContextMenu(x, y, std::move(items));
}

static void openTabContextMenu(int tabIdx, float x, float y) {
    if (tabIdx < 0 || tabIdx >= int(ui->tabs.size()))
        return;
    auto &t = ui->tabs[tabIdx];
    vector<ContextItem> items;
    items.push_back({5, tabIdx, t.pinned ? L"Unpin tab" : L"Pin tab", L"", L"\uE718", false});
    if (allowed(t.url))
        items.push_back({ACT_TAB_FAVORITE, tabIdx, savedFavorite(t) ? T(L"Remove favorite") : T(L"Add favorite"),
                         tabIdx == ui->selected ? L"Ctrl D" : L"", L"\uE734"});
    items.push_back({ACT_TAB_DUP, tabIdx, L"Duplicate tab", L"", L"\uE8C8", false});
    items.push_back({ACT_TAB_COPY_URL, tabIdx, L"Copy URL", L"", L"\uE71B", false});
    if (const TabAudio audio = tabAudio(tabIdx))
        items.push_back({ACT_TAB_MUTE, tabIdx, audio.muted ? L"Unmute tab" : L"Mute tab", L"",
                         audio.muted ? L"\uE767" : L"\uE74F", false});
    bool nsOn = isNightShadeHost(t.host);
    items.push_back({ACT_SHIELD_NIGHT, tabIdx, nsOn ? L"Disable Night Shade" : L"Enable Night Shade", L"",
                     L"\uE708", false});
    if (tabIdx != ui->selected)
        items.push_back({35, tabIdx, splitActive() && t.id == ui->splitTabId ? L"Close split view" : L"Open in split view",
                         L"", L"\uE740", false});
    items.push_back({ACT_TAB_PEEK, tabIdx, L"Open in Glance", L"", L"\uE8A7", false});
    ContextItem move{ACT_SUBMENU, 0, T(L"Move to"), L"", L"\uE8B7"};
    move.children.push_back({ACT_MENU_BACK, 0, T(L"Back"), L"", L"\uE72B"});
    for (int si = 0; si < int(ui->spaces.size()); si++) {
        if (si != ui->space)
            move.children.push_back({ACT_TAB_MOVE_SPACE, tabIdx, ui->spaces[si].name, std::to_wstring(si),
                             L"\uE81E", false});
    }
    for (auto &f : ui->folders) {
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
        ui->shieldOpen = false;
    if (!(a >= ACT_DL_TOGGLE && a <= ACT_DL_CLEAR) && a != ACT_DL_PAUSE)
        ui->downloadsOpen = false;
    if (a != ACT_CTX_ITEM)
        closeContextMenu();
    redraw();
    switch (a) {
    case welcome::Next:
    case welcome::Finish:
    case welcome::Back:
    case welcome::Favorite:
    case welcome::GoogleSignIn:
        welcome::navigate(a, i);
        break;
    case 50:
        PostMessageW(ui->win, WM_CLOSE, 0, 0);
        break;
    case 51:
        ShowWindow(ui->win, SW_MINIMIZE);
        break;
    case 52:
        ShowWindow(ui->win, IsZoomed(ui->win) ? SW_RESTORE : SW_MAXIMIZE);
        break;
    case 53:
    case 54:
    case 22:
        if (a == 22 && ui->paused)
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
        if (ui->mode)
            palette(0); // Settings is a tab, so whatever was floating gets out of its way
        if (i >= 0 && i <= 4)
            ui->settingsCat = i;
        ui->settingsCatSpring.snap(float(ui->settingsCat));
        if (auto it = std::find_if(ui->tabs.begin(), ui->tabs.end(), [](const auto &t) { return isSettingsUrl(t.url); });
            it != ui->tabs.end())
            enqueue(Event(1, U(it - ui->tabs.begin())));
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
        ui->renameFolderId = U(i);
        palette(93);
        break;
    case 80:
        accept(i);
        break;
    case 61:
        releaseView();
        closeAllKept();
        targetView();
        break;
    case ACT_SHIELD_TOGGLE:
        ui->shieldOpen = !ui->shieldOpen;
        if (ui->shieldOpen)
            showPopover(ui->shieldOpen);
        break;
    case ACT_DL_TOGGLE:
        if (!ui->sidebar)
            break;
        downloads::pulse(0);
        ui->dlFirst = 0;
        ui->downloadsOpen = !ui->downloadsOpen;
        if (ui->downloadsOpen) {
            SetFocus(ui->win);
            showPopover(ui->downloadsOpen);
        } else {
            restoreFocus();
        }
        break;
    case ACT_SPACE_CTX:
        openSpaceContextMenu(i >= 0 ? i : ui->space, ui->mx / ui->dpi, ui->my / ui->dpi);
        break;
    case ACT_SPACE_RENAME:
        if (i >= 0 && i < int(ui->spaces.size()) && i != ui->space)
            enqueue(Event(3, U(i)));
        ui->renameSpaceIdx = i;
        palette(19);
        break;
    case ACT_SPACE_CUSTOMIZE:
        if (i >= 0 && i < int(ui->spaces.size()) && i != ui->space)
            enqueue(Event(3, U(i)));
        click(ACT_OPEN_SETTINGS, 0);
        break;
    case ACT_SPACE_DELETE:
        if (ui->spaces.size() > 1 && i >= 0 && i < int(ui->spaces.size()))
            enqueue(Event(50, U(i)));
        break;
    case ACT_DL_OPEN:
        downloads::open(i, false);
        break;
    case ACT_DL_FOLDER:
        downloads::open(i, true);
        break;
    case ACT_DL_CANCEL:
        downloads::control(i, true);
        break;
    case ACT_DL_PAUSE:
        downloads::control(i, false);
        break;
    case ACT_DL_CLEAR:
        downloads::clearFinished();
        break;
    case ACT_SHIELD_NIGHT: {
        int ti = (i >= 0 && i < int(ui->tabs.size())) ? i : ui->selected;
        if (ti >= 0 && ti < int(ui->tabs.size())) {
            wstring host = ui->tabs[ti].host;
            toggleLocalNightShade(host);
            enqueue(Event(47, 0, host));
            if (ti == ui->selected && ui->web)
                applyNightShade(ui->web.Get(), ui->tabs[ti].url);
            if (ui->splitWeb && !ui->splitUrl.empty())
                applyNightShade(ui->splitWeb.Get(), ui->splitUrl);
            if (ui->peekWeb && !ui->peekUrl.empty())
                applyNightShade(ui->peekWeb.Get(), ui->peekUrl);
            redraw();
        }
        break;
    }
    case ACT_TAB_MUTE:
        toggleAudioMute(i);
        break;
    case ACT_TAB_DUP:
        if (i >= 0 && i < int(ui->tabs.size()))
            enqueue(Event(45, U(i)));
        break;
    case ACT_NEW_WINDOW:
        PostMessageW(ui->win, live::openWindow, 0, 0);
        break;
    case ACT_CLEAR_TABS:
        enqueue(Event(53));
        break;
    case ACT_TAB_FAVORITE:
        if (i >= 0 && i < int(ui->tabs.size())) {
            if (ui->favs.size() >= 8 && !savedFavorite(ui->tabs[i])) {
                vector<ContextItem> items{{ACT_NONE, 0, T(L"Replace a favorite"), L"", L"\uE734"}};
                for (int f = 0; f < int(ui->favs.size()); ++f)
                    items.push_back({ACT_REPLACE_FAVORITE, i, ui->favs[f].name, std::to_wstring(f), L"\uE735"});
                openContextMenu(ui->mx/ui->dpi, ui->my/ui->dpi, std::move(items));
            } else
                enqueue(Event(54, U(i)));
        }
        break;
    case ACT_TAB_COPY_URL:
        if (i >= 0 && i < int(ui->tabs.size()) && copyTextToClipboard(ui->tabs[i].url)) {
            ui->copiedTab = ui->tabs[i].id;
            ui->urlCopiedUntilSec = nowSec() + 1.1;
            SetTimer(ui->win, TIMER_REPAINT, 1150, nullptr);
        }
        break;
    case ACT_ZOOM_RESET:
        stepZoom(0);
        break;

    case ACT_HIST_OPEN_ROW:
    case ACT_HIST_DEL_ROW: {
        if (i < 0 || i >= int(ui->filteredHistoryIndices.size()))
            break;
        int ri = ui->filteredHistoryIndices[i];
        if (ri >= int(ui->recent.size()))
            break;
        if (a == ACT_HIST_OPEN_ROW) {
            palette(0);
            enqueue(Event(17, U(ri)));
        } else {
            enqueue(Event(49, 0, ui->recent[ri].url));
            ui->recent.erase(ui->recent.begin() + ri);
            suggestions();
        }
        break;
    }
    case ACT_HIST_CLEAR_ALL:
        enqueue(Event(18));
        ui->recent.clear();
        suggestions();
        break;
    case ACT_SHIELD_LEVEL:
    case ACT_SET_ADBLOCK:
        setSetting(&SettingsState::adblockLevel, i);
        ui->blocking = ui->settingsState.adblockLevel > 0;
        refreshVideoAds();
        break;
    case ACT_YOUTUBE_ADS:
        toggleSetting(&SettingsState::youtubeAds);
        refreshVideoAds();
        break;
    case ACT_TWITCH_ADS:
        toggleSetting(&SettingsState::twitchAds);
        refreshVideoAds();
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
            enqueue(Event(38, 0, ui->tabs[ui->selected].host));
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
        ui->splitSnapOpen = false;
        ui->splitSwapped = false;
        enqueue(Event(35, ui->selected >= 0 ? ui->selected : 0));
        break;
    case ACT_SPLIT_SWAP:
        if (splitActive()) {
            ui->splitSwapped = !ui->splitSwapped;
            layoutPanelOnly();
            redraw();
            enqueue(Event(60, 0));
        }
        break;
    case ACT_SPLIT_SNAP_TOGGLE:
        if (splitActive()) {
            ui->splitSnapOpen = !ui->splitSnapOpen;
            if (ui->splitSnapOpen) {
                ui->shieldOpen = ui->downloadsOpen = false;
                ui->splitHoverAlpha = 1.f;
            }
            layoutPanelOnly();
            redraw();
        }
        break;
    case ACT_SPLIT_SNAP_PRESET:
        if (splitActive()) {
            int layout = (i / 100) == 1 ? 1 : 0;
            int ratio = std::clamp(i % 100, 25, 75);
            ui->splitLayout = layout;
            ui->splitRatio = ratio;
            ui->splitSnapOpen = false;
            layoutPanelOnly();
            redraw();
            enqueue(Event(61, U(layout * 100 + ratio)));
        }
        break;
    case ACT_FOLDER_MENU:
        openFolderContextMenu(i, ui->mx / ui->dpi, ui->my / ui->dpi);
        break;
    case ACT_TAB_PEEK:
        if (i >= 0 && i < int(ui->tabs.size()))
            openPeek(ui->tabs[i].url);
        break;
    case ACT_CTX_ITEM: {
        if (i >= 0 && i < int(ui->contextItems.size())) {
            auto item = ui->contextItems[i];
            if (item.action == ACT_SUBMENU) {
                ui->contextParents.push_back(std::move(ui->contextItems));
                openContextMenu(ui->contextRect.X, ui->contextRect.Y, std::move(item.children));
                break;
            }
            if (item.action == ACT_MENU_BACK && !ui->contextParents.empty()) {
                auto parent = std::move(ui->contextParents.back());
                ui->contextParents.pop_back();
                openContextMenu(ui->contextRect.X, ui->contextRect.Y, std::move(parent));
                break;
            }
            if (item.action == ACT_WEB_COMMAND && ui->menuRequest)
                ui->menuRequest->put_SelectedCommandId(item.index);
            closeContextMenu();
            if (item.action == ACT_WEB_COMMAND)
                break;
            if (item.action == ACT_WEB_GLANCE) {
                openPeek(item.extra);
                break;
            }
            if (item.action == ACT_WEB_NEW_WINDOW) {
                enqueue(Event(10, 1, item.extra));
                showPageToast(ui->web.Get(), T(L"Opened in a new window"));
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
        ui->settingsCat = std::clamp(i, 0, 4);
        ui->settingsCatSpring.target = float(ui->settingsCat);
        if (!effectiveAnim())
            ui->settingsCatSpring.snap(float(ui->settingsCat));
        ui->settingsOffset = ui->settingsScrollTarget = 0.f;
        ui->settingsScrollBarAlpha = 0.f;
        if (effectiveAnim())
            kickAnim();
        redraw();
        break;
    case ACT_SET_CLOSE:
        if (settingsTabActive())
            enqueue(Event(2, ui->selected));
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
        if (ui->space >= 0 && ui->space < int(ui->spaces.size()))
            ui->spaces[ui->space].icon = std::clamp(i, 0, 8);
        enqueue(Event(43, U(std::clamp(i, 0, 8))));
        redraw();
        break;
    case ACT_SET_ALLOW_DEL:
        if (i >= 0 && i < int(ui->settingsState.allowlist.size()))
            enqueue(Event(38, 0, ui->settingsState.allowlist[i]));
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
    case ACT_EXTREME_RAM_SAVER:
        toggleSetting(&SettingsState::extremeRamSaver);
        break;
    case ACT_DISABLE_SITE_ISOLATION:
        toggleSetting(&SettingsState::disableSiteIsolation);
        break;
    case ACT_GLANCE_LINKS:
        toggleSetting(&SettingsState::glanceLinks);
        if (ui->web)
            setLinkMode(ui->web.Get());
        break;
    case ACT_YOUTUBE_LIGHT:
        toggleSetting(&SettingsState::youtubeLight);
        refreshYouTubeLight();
        break;
    case ACT_RELEASE_IDLE:
        for (size_t j = ui->kept.size(); j-- > 0;)
            if (!ui->kept[j].audible() && !ui->kept[j].hold && !ui->kept[j].shooting)
                closeKept(j);
        if (!ui->peekOpen && ui->peekController)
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
        ui->activeSlider = i;
        SetCapture(ui->win);
        updateSliderAt(i, ui->mx);
        break;
    case ACT_SET_TRANSPARENCY:
        toggleSetting(&SettingsState::transparency);
        applyGlass(ui->win);
        break;
    case ACT_SET_BG_MODE:
        setSetting(&SettingsState::bgMode, i);
        if (ui->settingsState.bgMode == 0)
            ui->selectedCornerIdx = -1;
        break;
    case ACT_SET_CORNER_NODE:
        if (i >= 0 && i < int(ui->settingsState.bgColors.size())) {
            ui->selectedCornerIdx = (ui->selectedCornerIdx == i) ? -1 : i;
            if (ui->selectedCornerIdx >= 0)
                syncPickerFromCorner(ui->selectedCornerIdx);
            redraw();
        }
        break;
    case ACT_SET_CORNER_ADD: {
        static const DWORD defaults[4] = {0x1e1b4b, 0x0f766e, 0xb45309, 0x831843};
        if (ui->settingsState.bgColors.size() < 4) {
            DWORD next = defaults[ui->settingsState.bgColors.size()];
            if (!ui->settingsState.bgPoints.empty()) {
                // Keep moved handles in place. Add at the furthest free corner.
                int best = -1, x = 0, y = 0;
                for (int u : {0, 1000}) {
                    for (int v : {0, 1000}) {
                        int distance = 2000000;
                        for (size_t j = 0; j + 1 < ui->settingsState.bgPoints.size(); j += 2) {
                            int dx = u - ui->settingsState.bgPoints[j], dy = v - ui->settingsState.bgPoints[j+1];
                            distance = std::min(distance, dx*dx + dy*dy);
                        }
                        if (distance > best) {
                            best = distance;
                            x = u;
                            y = v;
                        }
                    }
                }
                ui->settingsState.bgPoints.push_back(x);
                ui->settingsState.bgPoints.push_back(y);
            }
            ui->settingsState.bgColors.push_back(next);
            ui->selectedCornerIdx = int(ui->settingsState.bgColors.size()) - 1;
            syncPickerFromCorner(ui->selectedCornerIdx);
            commitBgColors();
            redraw();
        }
        break;
    }
    case ACT_SET_CORNER_DEL:
        if (!ui->settingsState.bgColors.empty()) {
            int rem = (ui->selectedCornerIdx >= 0 && ui->selectedCornerIdx < int(ui->settingsState.bgColors.size()))
                          ? ui->selectedCornerIdx
                          : int(ui->settingsState.bgColors.size()) - 1;
            auto &points = ui->settingsState.bgPoints;
            if (points.size() == ui->settingsState.bgColors.size()*2)
                points.erase(points.begin()+2*rem, points.begin()+2*rem+2);
            ui->settingsState.bgColors.erase(ui->settingsState.bgColors.begin() + rem);
            if (ui->settingsState.bgColors.empty())
                ui->selectedCornerIdx = -1;
            else
                ui->selectedCornerIdx = std::min(rem, int(ui->settingsState.bgColors.size()) - 1);
            if (ui->selectedCornerIdx >= 0)
                syncPickerFromCorner(ui->selectedCornerIdx);
            commitBgColors();
            redraw();
        }
        break;
    case ACT_SET_CORNER_ROTATE:
        if (ui->settingsState.bgColors.size() >= 2) {
            DWORD last = ui->settingsState.bgColors.back();
            ui->settingsState.bgColors.pop_back();
            ui->settingsState.bgColors.insert(ui->settingsState.bgColors.begin(), last);
            if (ui->selectedCornerIdx >= 0)
                ui->selectedCornerIdx = (ui->selectedCornerIdx + 1) % int(ui->settingsState.bgColors.size());
            if (ui->selectedCornerIdx >= 0)
                syncPickerFromCorner(ui->selectedCornerIdx);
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
        ui->settingsState.bgColors.clear();
        for (int c = 0; c < cnt; c++) {
            float h, s, v;
            rgbToHsv(pr->colors[c], h, s, v);
            ui->settingsState.bgColors.push_back(hsvToRgb(h + hueShift, std::clamp(s, 0.35f, 0.85f),
                                                      std::clamp(v, 0.16f, 0.62f)));
        }
        ui->settingsState.bgMode = 1;
        ui->selectedCornerIdx = 0;
        syncPickerFromCorner(0);
        commitBgColors();
        redraw();
        break;
    }
    case ACT_SET_PICKER_SV:
        ui->draggingPickerSV = true;
        SetCapture(ui->win);
        updatePickerSVAt(ui->mx, ui->my);
        break;
    case ACT_SET_PICKER_HUE:
        ui->draggingPickerHue = true;
        SetCapture(ui->win);
        updatePickerHueAt(ui->mx);
        break;
    case ACT_SET_PICKER_SWATCH:
        if (ui->selectedCornerIdx >= 0 && ui->selectedCornerIdx < int(ui->settingsState.bgColors.size()) &&
            i >= 0 && i < 10) {
            ui->settingsState.bgColors[size_t(ui->selectedCornerIdx)] = kDesignerSwatches[i];
            syncPickerFromCorner(ui->selectedCornerIdx);
            commitBgColors();
            redraw();
        }
        break;
    case ACT_SET_PICKER_COPY:
        if (ui->selectedCornerIdx >= 0 && ui->selectedCornerIdx < int(ui->settingsState.bgColors.size())) {
            copyTextToClipboard(formatHexRGB(ui->settingsState.bgColors[size_t(ui->selectedCornerIdx)]));
            ui->hexCopiedUntilSec = nowSec() + 1.1;
            SetTimer(ui->win, TIMER_REPAINT, 1150, nullptr);
            redraw();
        }
        break;
    case ACT_SET_PICKER_PASTE:
        if (ui->selectedCornerIdx >= 0 && ui->selectedCornerIdx < int(ui->settingsState.bgColors.size())) {
            DWORD rgb = 0;
            if (parseHexRGB(utf8(readClipboardText()), rgb)) {
                ui->settingsState.bgColors[size_t(ui->selectedCornerIdx)] = rgb;
                syncPickerFromCorner(ui->selectedCornerIdx);
                commitBgColors();
                redraw();
            }
        }
        break;
    case ACT_SET_PICKER_CLOSE:
        ui->selectedCornerIdx = -1;
        redraw();
        break;
    case ACT_SET_PRESET:
        if (i >= 0 && i < 8) {
            const auto &pr = kMoodPresets[i];
            ui->settingsState.bgMode = pr.bgMode;
            if (!welcome::active)
                ui->settingsState.transparency = pr.transparency;
            ui->settingsState.bgBlend = pr.blend;
            ui->settingsState.bgGrain = pr.grain;
            ui->settingsState.rimOpacity = pr.rim;
            ui->settingsState.glassOpacity = pr.opacity;
            ui->settingsState.bgColors.clear();
            ui->settingsState.bgPoints.clear();
            for (int c = 0; c < pr.count; c++)
                ui->settingsState.bgColors.push_back(pr.colors[c]);
            ui->selectedCornerIdx = -1;
            applyGlass(ui->win);
            wstring patch = L"{\"bg_mode\":" + std::to_wstring(pr.bgMode) + L",\"transparency\":" +
                            (ui->settingsState.transparency ? L"true" : L"false") + L",\"bg_blend\":" +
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
        ui->settingsState.compactTabs = i == 2;
        ui->tabPillValid = false;
        setSetting(&SettingsState::tabDensity, i);
        break;
    case ACT_SET_FAV_LAYOUT:
        ui->tabPillValid = false;
        setSetting(&SettingsState::favLayout, i);
        break;
    case ACT_SET_RESET_APPEARANCE: {
        // Everything on the Appearance page goes back to its default; the rest is kept.
        SettingsState fresh;
        fresh.hibernateSecs = ui->settingsState.hibernateSecs;
        fresh.ramTargetMb = ui->settingsState.ramTargetMb;
        fresh.keepTabs = ui->settingsState.keepTabs;
        fresh.youtubeLight = ui->settingsState.youtubeLight;
        fresh.youtubeAds = ui->settingsState.youtubeAds;
        fresh.twitchAds = ui->settingsState.twitchAds;
        fresh.blockRedirects = ui->settingsState.blockRedirects;
        fresh.clickToPlay = ui->settingsState.clickToPlay;
        fresh.adblockLevel = ui->settingsState.adblockLevel;
        fresh.cosmeticFilter = ui->settingsState.cosmeticFilter;
        fresh.searchEngine = ui->settingsState.searchEngine;
        fresh.allowlist = std::move(ui->settingsState.allowlist);
        fresh.zooms = std::move(ui->settingsState.zooms);
        fresh.nightShadeHosts = std::move(ui->settingsState.nightShadeHosts);
        ui->settingsState = std::move(fresh);
        ui->selectedCornerIdx = -1;
        applyGlass(ui->win);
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
    const auto c = ui->controls[size_t(i)];
    ui->kbFocus = {c.rect, c.action, c.index};
    if (c.action != ACT_SET_CAT && c.action != ACT_SET_CLOSE) {
        float lo = c.rect.GetBottom() + 24.f - ui->settingsPaneBottom, hi = c.rect.Y - 24.f - ui->settingsPaneTop;
        float by = hi < 0.f ? hi : lo > 0.f ? std::min(lo, hi) : 0.f;
        ui->settingsScrollTarget = std::clamp(ui->settingsOffset + by, 0.f, ui->settingsLimit);
        if (effectiveAnim())
            kickAnim();
        else
            ui->settingsOffset = ui->settingsScrollTarget;
    }
    uia::focusChanged();
    redraw();
}
static bool settingsKey(UINT k) {
    const int n = int(ui->controls.size());
    if (!n)
        return false;
    int at = -1;
    for (int i = 0; i < n && at < 0; i++)
        if (ui->controls[size_t(i)].action == ui->kbFocus.action && ui->controls[size_t(i)].index == ui->kbFocus.index)
            at = i;
    const bool shift = GetKeyState(VK_SHIFT) < 0;
    if (k == VK_TAB) {
        const int dir = shift ? -1 : 1;
        int i = at < 0 ? (shift ? 0 : n - 1) : at;
        do
            i = (i + dir + n) % n;
        while (at >= 0 && i != at && isGroup(ui->kbFocus.action) && ui->controls[size_t(i)].action == ui->kbFocus.action);
        const int action = ui->controls[size_t(i)].action;
        if (isGroup(action)) { // one stop per group: its selected option, or the first one
            while (i > 0 && ui->controls[size_t(i - 1)].action == action)
                --i;
            for (int j = i; j < n && ui->controls[size_t(j)].action == action; j++)
                if (controlState(action, ui->controls[size_t(j)].index) == 1) {
                    i = j;
                    break;
                }
        }
        focusControl(i);
        return true;
    }
    if (at < 0)
        return false;
    const auto c = ui->controls[size_t(at)];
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
            ui->pickerH = std::clamp(ui->pickerH + float(dx + dy) * 4.f, 0.f, 359.5f);
        } else {
            ui->pickerS = std::clamp(ui->pickerS + float(dx) * 0.02f, 0.f, 1.f);
            ui->pickerV = std::clamp(ui->pickerV + float(dy) * 0.02f, 0.f, 1.f);
        }
        setPickedColor();
        commitBgColors();
        return true;
    }
    if ((dx || dy) && isGroup(c.action)) {
        int next = at + (dx > 0 || dy < 0 ? 1 : -1);
        if (next >= 0 && next < n && ui->controls[size_t(next)].action == c.action) {
            focusControl(next);
            if (isRadio(c.action))
                click(c.action, ui->controls[size_t(next)].index);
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
    ui->dragToSplit = false;
    ui->dragDropTo = ui->dragFromIdx;
    ui->dragDropPinned = false;
    ui->dragDropFolder = 0;
    ui->dragInsertAt = -1.f;
    if (!ui->mode && !popoverOpen() && !ui->peekOpen && !settingsOpen() &&
        ui->dragFromIdx >= 0 && ui->dragFromIdx < int(ui->tabs.size()) &&
        ui->dragFromIdx != ui->selected &&
        ui->tabs[ui->dragFromIdx].id != ui->splitTabId &&
        cardRect().Contains(xDip, yDip)) {
        ui->dragToSplit = true;
        return;
    }
    float best = 1e9f;
    if (isHorizontal()) {
        // Use the frozen slots, never the positions of their animated neighbours.
        if (ui->dragFromIdx < 0 || ui->dragFromIdx >= int(ui->tabs.size()))
            return;
        ui->dragDropPinned = ui->tabs[ui->dragFromIdx].pinned;
        ui->dragDropFolder = ui->tabs[ui->dragFromIdx].folderId;
        for (const auto &sl : ui->lastHTabSlots) {
            if (sl.tabIdx == ui->dragFromIdx)
                continue;
            if (xDip < sl.x + sl.w*.5f) {
                ui->dragDropTo = sl.tabIdx;
                break;
            }
            ui->dragDropTo = sl.tabIdx + 1;
        }
        kickAnim();
        return;
    }
    // Over a folder header: drop into that folder.
    for (const auto &fs : ui->lastFolderSlots) {
        if (yDip >= fs.y && yDip <= fs.y + 30.f) {
            ui->dragDropPinned = true;
            ui->dragDropFolder = fs.folderId;
            ui->dragDropTo = 0;
            ui->dragInsertAt = fs.y + 30.f;
            return;
        }
    }
    for (const auto &sl : ui->lastTabSlots) {
        float mid = sl.y + sl.h * 0.5f, d = std::abs(yDip - mid);
        if (d >= best)
            continue;
        best = d;
        ui->dragDropPinned = sl.pinned;
        ui->dragDropFolder = sl.folderId;
        ui->dragDropTo = sl.tabIdx + (yDip >= mid ? 1 : 0);
        ui->dragInsertAt = yDip >= mid ? sl.y + sl.h + 2.f : sl.y - 2.f;
    }
    if (ui->lastRootPinnedY >= 0.f && yDip >= ui->lastRootPinnedY && yDip < ui->lastRootPinnedY + 26.f) {
        ui->dragDropPinned = true;
        ui->dragDropFolder = 0;
        ui->dragDropTo = 0;
        ui->dragInsertAt = ui->lastRootPinnedY + 24.f;
    }
}

// Ends whichever drag is running. `drop` is false when Windows took the mouse away.
static bool finishDrag(bool drop) {
    if (ui->draggingPoint) {
        ui->draggingPoint = false;
        commitBgColors();
    } else if (ui->activeSlider >= 0) {
        int i = ui->activeSlider;
        ui->activeSlider = -1;
        sendSetting(kSliders[i].field);
    } else if (ui->draggingPickerSV || ui->draggingPickerHue) {
        ui->draggingPickerSV = ui->draggingPickerHue = false;
        commitBgColors();
    } else if (ui->draggingSidebar) {
        ui->draggingSidebar = false;
        sendSetting(&SettingsState::sidebarWidth);
    } else if (ui->draggingSplit) {
        ui->draggingSplit = false;
        enqueue(Event(36, U(std::clamp(ui->splitRatio, 25, 75))));
    } else if (ui->fieldAnchor >= 0) {
        ui->fieldAnchor = -1;
    } else if (ui->draggingTab) {
        int from = ui->dragFromIdx, to = ui->dragDropTo;
        bool toSplit = ui->dragToSplit;
        if (from < to) // the tab leaves its old slot first
            --to;
        ui->draggingTab = ui->dragPending = ui->dragToSplit = false;
        ui->dragFromIdx = -1;
        ui->dragInsertAt = -1.f;
        if (toSplit)
            layoutPanelOnly();
        if (isHorizontal())
            ui->hTabWidthSprings.clear();
        if (drop && toSplit && from >= 0 && from < int(ui->tabs.size()) &&
            ui->tabs[from].id == ui->dragTabId && from != ui->selected &&
            ui->tabs[from].id != ui->splitTabId) {
            enqueue(Event(35, U(from)));
        } else if (drop && from >= 0 && from < int(ui->tabs.size()) && ui->tabs[from].id == ui->dragTabId &&
                   ui->tabs[from].pinned == ui->dragDropPinned &&
                   (!isHorizontal() || from != to)) {
            enqueue(Event(28, U(from),
                          std::to_wstring(to) + (ui->dragDropPinned ? L",1," : L",0,") + std::to_wstring(ui->dragDropFolder)));
        }
    } else if (ui->dragPending) {
        int from = ui->dragFromIdx;
        ui->dragPending = false;
        ui->dragFromIdx = -1;
        if (drop && from >= 0 && from < int(ui->tabs.size()) && ui->tabs[from].id == ui->dragTabId)
            click(ui->dragAction, from);
    } else {
        ui->dragPending = false;
        ui->dragFromIdx = -1;
        return false;
    }
    if (GetCapture() == ui->win)
        ReleaseCapture();
    redraw();
    return true;
}
static bool overField(int x, int y) {
    HWND f = activeField();
    return f && ui->field.hwnd == f && ui->field.rect.Contains(float(x) / ui->dpi, float(y) / ui->dpi);
}
// Pointer inside the strip that a revealed sidebar or top bar occupies, plus a small outer margin
// so slightly overshooting onto an adjacent monitor does not collapse or block auto-reveal.
static constexpr float AUTO_REVEAL_OUTER_MARGIN = 28.f;
static bool overOuterRevealMargin(int x, int y) {
    const int pad = px(AUTO_REVEAL_OUTER_MARGIN);
    if (isHorizontal())
        return x >= 0 && x <= px(ui->width) && y >= -pad && y <= 0;
    if (y < 0 || y > px(ui->height))
        return false;
    return isRightSidebar() ? (x >= px(ui->width) && x <= px(ui->width) + pad)
                            : (x >= -pad && x <= 0);
}
static bool overChromeStrip() {
    POINT p;
    RECT r;
    if (!GetCursorPos(&p) || !ScreenToClient(ui->win, &p) || !GetClientRect(ui->win, &r))
        return false;
    const int pad = px(AUTO_REVEAL_OUTER_MARGIN);
    if (isHorizontal())
        return p.x >= 0 && p.x <= r.right && p.y >= -pad && p.y <= px(HORIZ_BAR_H);
    if (p.y < 0 || p.y > r.bottom)
        return false;
    return isRightSidebar() ? (p.x >= px(ui->width - activeSidebarWidth()) && p.x <= r.right + pad)
                            : (p.x >= -pad && p.x <= px(activeSidebarWidth()));
}
static void setTopEdgeHover(bool on) {
    if (on == ui->topEdgeHover)
        return;
    ui->topEdgeHover = on;
    ui->topEdgeSpring.target = on ? 1.f : 0.f;
    if (effectiveAnim()) {
        kickAnim();
    } else {
        ui->topEdgeSpring.snap(ui->topEdgeSpring.target);
        layoutPanelOnly();
        redraw();
    }
}
static void cancelAutoHide(HWND h) {
    KillTimer(h, TIMER_AUTOREVEAL_HIDE);
    ui->autoRevealTimerArmed = false;
}
static void armAutoHide(HWND h) {
    if (!ui->sidebar && ui->autoRevealing && !ui->autoRevealTimerArmed) {
        ui->autoRevealTimerArmed = true;
        SetTimer(h, TIMER_AUTOREVEAL_HIDE, 260, nullptr);
    }
}
// Window edges that react to the pointer. Most of the frame around the page is caption to Windows,
// so this runs for non-client moves too.
static void edgeHover(HWND h, int x, int y) {
    // The strip under the top edge grows into a comfortable drag handle while the pointer is on it.
    setTopEdgeHover(!ui->mode && !isHorizontal() &&
                    y <= px(ui->topEdgeHover ? ui->TOP_GRAB + 2.f : 10.f));
    if (ui->mode || ui->sidebar || !ui->settingsState.sidebarAutoReveal)
        return;
    const float zone = std::max(SIDE_MIN, activeCardPadding()); // the whole frame on that side
    const bool onEdge = isHorizontal()     ? y <= px(zone)
                        : isRightSidebar() ? x >= px(ui->width - zone)
                                           : x <= px(zone);
    if (!ui->autoRevealing) {
        if (onEdge) {
            ui->autoRevealing = true;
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
    WindowScope scope(windowFor(h));
    switch (m) {
    case WM_LBUTTONDBLCLK:
        if (settingsOpen() || welcome::active) {
            int at = atPoint(GET_X_LPARAM(l), GET_Y_LPARAM(l));
            if (at >= 0 && ui->hits[at].action == ACT_SET_SLIDER) {
                int i = ui->hits[at].index;
                SettingsState defaults{};
                int defVal = i == SLIDER_HIBERNATE ? secsToHibernateStep(defaults.*kSliders[i].field)
                             : i == SLIDER_RAM_TARGET ? mbToRamTargetStep(defaults.*kSliders[i].field)
                                                      : defaults.*kSliders[i].field;
                setSliderValue(i, defVal);
                sendSetting(kSliders[i].field);
                return 0;
            }
        }
        break;
    case WM_ACTIVATE:
        // Bringing this window forward takes its live tab back from the other window.
        if (LOWORD(w) != WA_INACTIVE && !welcome::active && windows.size() > 1)
            enqueue(Event(58));
        break;
    case WM_NCACTIVATE:
        ui->windowActive = w != 0;
        if (!ui->windowActive) {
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
            bool left = p.x < px(6), right = p.x >= px(ui->width - 6), top = p.y < px(6),
                 bottom = p.y >= px(ui->height - 6);
            if (top)
                return left ? HTTOPLEFT : right ? HTTOPRIGHT : HTTOP;
            if (bottom)
                return left ? HTBOTTOMLEFT : right ? HTBOTTOMRIGHT : HTBOTTOM;
            if (left || right)
                return left ? HTLEFT : HTRIGHT;
        }
        const int at = ui->mode || GetCapture() == h ? -1 : atPoint(p.x, p.y);
        if (at >= 0 && ui->hits[at].action == 52)
            return HTMAXBUTTON; // Windows shows its Snap Layouts here
        if (!ui->mode && !ui->draggingSplit && !ui->draggingSidebar && at < 0 && !overField(p.x, p.y) &&
            !(sidebarEdgeShown() && std::abs(float(p.x) / ui->dpi - sidebarEdgeX()) <= 6.f) &&
            !cardRect().Contains(float(p.x) / ui->dpi, float(p.y) / ui->dpi))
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
        if (!ui->downloadsOpen)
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
        if (HIWORD(w) == EN_CHANGE && HWND(l) == ui->edit && ui->mode) {
            ui->choice = 0;
            ui->historyOffset = ui->historyScrollTarget = 0.f;
            suggestions();
        } else if (HIWORD(w) == EN_CHANGE && HWND(l) == ui->findEdit && ui->findOpen) {
            SetTimer(h, TIMER_FIND_DEBOUNCE, 90, nullptr);
        }
        return 0;
    case WM_DPICHANGED: {
        ui->dpi = HIWORD(w) / 96.f;
        ui->gpu.setDpi(ui->dpi);
        auto r = reinterpret_cast<RECT *>(l);
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        fonts();
        layout();
        return 0;
    }
    case WM_ENTERSIZEMOVE:
    case WM_EXITSIZEMOVE:
        ui->systemLoop = m == WM_ENTERSIZEMOVE;
        redraw();
        return 0;
    case WM_MOVE:
        if (ui->controller)
            ui->controller->NotifyParentWindowPositionChanged();
        if (ui->splitController)
            ui->splitController->NotifyParentWindowPositionChanged();
        if (ui->peekController)
            ui->peekController->NotifyParentWindowPositionChanged();
        floatPlace();
        return 0;
    case WM_SIZE: {
        bool next = w == SIZE_MINIMIZED;
        if (next != ui->minimized) {
            ui->minimized = next;
            if (next) {
                if (ui->settingsState.hibernateSecs > 0)
                    SetTimer(h, TIMER_SLEEP, UINT(ui->settingsState.hibernateSecs) * 1000U + 30U, nullptr);
                KillTimer(h, TIMER_ANIM);
                ui->animActive = false;
                ui->gpu.trim();
                trimWorkingSet();
            } else {
                KillTimer(h, TIMER_SLEEP);
                if (ui->paused || ui->mode)
                    kickAnim();
            }
            syncMemoryTarget();
            enqueue(Event(next ? 32 : 33));
        }
        if (next)
            return 0;
        if (LOWORD(l) > 0 && HIWORD(l) > 0)
            ui->gpu.resize(LOWORD(l), HIWORD(l));
        layout();
        restoreFocus();
        return 0;
    }
    case WM_TIMER:
        if (w == TIMER_DOWNLOAD) {
            downloads::poll();
            return 0;
        }
        if (w == TIMER_ANIM) {
            if (nowSec() - ui->lastQpcSec > 0.03)
                tickAnim();
            return 0;
        }
        if (w == TIMER_CARET && activeField() && GetFocus() == activeField()) {
            ui->caretOn = !ui->caretOn;
            if (GetTickCount64() - ui->caretSince > 5000) { // like Windows, it rests lit when nobody types
                ui->caretOn = true;
                KillTimer(h, w);
            }
            redraw();
            return 0;
        }
        if (w == TIMER_EDGE) {
            auto &last = ui->edgeCursor;
            POINT p;
            if (!GetCursorPos(&p) || (!ui->autoRevealing && !ui->topEdgeHover && p.x == last.x && p.y == last.y))
                return 0;
            last = p;
            // A page that reaches the window edge takes the pointer's messages, so look for it here.
            // Also watch a narrow strip just outside the window edge for adjacent-monitor overshoot.
            if (GetForegroundWindow() == h && GetAsyncKeyState(VK_LBUTTON) >= 0) {
                HWND under = WindowFromPoint(p);
                POINT cp = p;
                if (ScreenToClient(h, &cp)) {
                    if (GetAncestor(under, GA_ROOT) == h) {
                        edgeHover(h, cp.x, cp.y);
                    } else if (!ui->sidebar && !ui->mode && ui->settingsState.sidebarAutoReveal) {
                        const bool inMargin = overOuterRevealMargin(cp.x, cp.y);
                        if (!ui->autoRevealing && inMargin) {
                            ui->autoRevealing = true;
                            cancelAutoHide(h);
                            layout();
                        } else if (ui->autoRevealing) {
                            if (inMargin || popoverOpen())
                                cancelAutoHide(h);
                            else
                                armAutoHide(h);
                        }
                    }
                }
            }
            return 0;
        }
        if (w == TIMER_STATS) {
            if (settingsOpen() && ui->settingsCat == 2 && !ui->minimized)
                redraw();
            else
                KillTimer(h, TIMER_STATS);
            return 0;
        }
        if (w == TIMER_FLOAT)
            return floatTick(), 0;
        if (w == TIMER_KEEP) {
            keepTick();
            return 0;
        }
        if (w == TIMER_RESTORE) {
            restoreTick();
            return 0;
        }
        if (w == TIMER_SLEEP) {
            const bool belowTarget = ui->settingsState.ramTargetMb > 0 &&
                                     systemMemoryLoad() < RAM_TIGHT_LOAD &&
                                     privateBytes() < (UINT64(ui->settingsState.ramTargetMb) << 20);
            if (pagesBusy() || belowTarget) { // keep playing, downloading, or staying under the RAM target
                SetTimer(h, TIMER_SLEEP, 15000, nullptr);
                return 0;
            }
        }
        KillTimer(h, w);
        if (w == TIMER_SAVE || w == TIMER_SLEEP)
            enqueue(Event(w));
        if (w == TIMER_BLUR)
            endBlurCapture();
        if (w == TIMER_REPAINT)
            redraw();
        if (w == TIMER_AUTOREVEAL_HIDE) {
            ui->autoRevealTimerArmed = false;
            if (!ui->sidebar && ui->autoRevealing && !popoverOpen() && !overChromeStrip()) {
                ui->autoRevealing = false;
                layout();
            }
        }
        if (w == TIMER_FIND_DEBOUNCE && ui->findOpen) {
            runFind(true, true);
        }
        return 0;
    case live::openWindow:
        if (!welcome::active && live::requests + windows.size() < 64)
            ++live::requests;
        return 0;
    case live::changed:
        if (ui->queue.empty() || ui->queue.back().code != 55)
            enqueue(Event(55));
        return 0;
    case WM_GL_LAN_IMPORT: {
        auto path = lan::getImportPath();
        if (!path.empty()) {
            closeAllKept(); // the tabs it brings may reuse their numbers
            ui->memories.clear();
            enqueue(Event(42, 0, path));
        }
        return 0;
    }
    case WM_CLOSE:
        enqueue(Event(0));
        return 0;
    case WM_MOUSELEAVE:
        ui->mx = ui->my = ui->hover = -1;
        setTopEdgeHover(false);
        armAutoHide(h);
        if (effectiveAnim() && !ui->mode)
            kickAnim();
        redraw();
        return 0;
    case WM_MOUSEMOVE: {
        ui->menuFocus = -1;
        ui->mx = GET_X_LPARAM(l);
        ui->my = GET_Y_LPARAM(l);
        if (ui->draggingPoint) {
            auto &pts = ui->settingsState.bgPoints;
            int k = ui->selectedCornerIdx * 2;
            if (k >= 0 && k+1 < int(pts.size())) {
                int u = std::clamp(int(std::round(1000.f * ((ui->mx - ui->pointOffsetX)/ui->dpi - ui->pointCanvas.X) / ui->pointCanvas.Width)), 0, 1000);
                int v = std::clamp(int(std::round(1000.f * ((ui->my - ui->pointOffsetY)/ui->dpi - ui->pointCanvas.Y) / ui->pointCanvas.Height)), 0, 1000);
                for (int j = 0; j + 1 < int(pts.size()); j += 2) {
                    if (j == k)
                        continue;
                    float dx = (u - pts[j]) * ui->pointCanvas.Width * .001f;
                    float dy = (v - pts[j+1]) * ui->pointCanvas.Height * .001f;
                    if (dx*dx + dy*dy < 28.f*28.f)
                        return 0;
                }
                pts[k] = u;
                pts[k+1] = v;
                redraw();
            }
            return 0;
        }
        if (ui->activeSlider >= 0) {
            updateSliderAt(ui->activeSlider, ui->mx);
            return 0;
        }
        if (ui->draggingPickerSV) {
            updatePickerSVAt(ui->mx, ui->my);
            return 0;
        }
        if (ui->draggingPickerHue) {
            updatePickerHueAt(ui->mx);
            return 0;
        }
        if (ui->draggingSidebar) {
            float raw = isRightSidebar() ? (ui->width - ui->mx / ui->dpi) : (ui->mx / ui->dpi);
            int w = std::clamp(int(std::round(raw)), 200, 320);
            if (w != ui->settingsState.sidebarWidth) {
                ui->settingsState.sidebarWidth = w;
                layout();
            }
            return 0;
        }
        if (ui->draggingSplit) {
            RectF card = cardRect();
            int ratio = ui->splitLayout == 1
                            ? std::clamp(int(std::round((ui->my / ui->dpi - card.Y) / std::max(1.f, card.Height) * 100.f)), 25, 75)
                            : std::clamp(int(std::round((ui->mx / ui->dpi - card.X) / std::max(1.f, card.Width) * 100.f)), 25, 75);
            if (ratio != ui->splitRatio) {
                ui->splitRatio = ratio;
                layoutPanelOnly();
                redraw();
            }
            return 0;
        }
        if (ui->fieldAnchor >= 0) {
            SendMessageW(ui->field.hwnd, EM_SETSEL, WPARAM(ui->fieldAnchor), fieldCharAt(ui->mx / ui->dpi));
            return 0;
        }
        if (ui->dragPending && !ui->draggingTab && ui->dragFromIdx >= 0 && ui->dragFromIdx < int(ui->tabs.size())) {
            int dx = ui->mx - ui->dragStartX, dy = ui->my - ui->dragStartY;
            if (dx * dx + dy * dy > px(6.f) * px(6.f)) {
                ui->draggingTab = true;
                ui->dragLabel = ui->tabs[ui->dragFromIdx].name;
                ui->dragHost = ui->tabs[ui->dragFromIdx].host;
                SetCapture(h);
            }
        }
        if (ui->draggingTab) {
            bool wasSplit = ui->dragToSplit;
            updateDragTarget(ui->mx / ui->dpi, ui->my / ui->dpi);
            if (wasSplit != ui->dragToSplit)
                layoutPanelOnly();
            SetCursor(LoadCursorW(nullptr, ui->dragToSplit ? IDC_HAND : IDC_ARROW));
            redraw();
            return 0;
        }
        edgeHover(h, ui->mx, ui->my);
        TRACKMOUSEEVENT track = {sizeof(track), TME_LEAVE, h, 0};
        TrackMouseEvent(&track);
        int i = atPoint(ui->mx, ui->my);
        float mdx = ui->mx / ui->dpi, mdy = ui->my / ui->dpi;
        float divDist = ui->splitLayout == 1 ? std::abs(mdy - ui->splitDividerPos) : std::abs(mdx - ui->splitDividerPos);
        bool onDivider = splitActive() && !ui->mode && !popoverOpen() && divDist <= 6.f && cardRect().Contains(mdx, mdy) && i < 0;
        bool onSideEdge = sidebarEdgeShown() && !popoverOpen() && std::abs(mdx - sidebarEdgeX()) <= 6.f && i < 0;
        if (splitActive() && ui->splitHoverAlpha < 0.99f && divDist <= 14.f && cardRect().Contains(mdx, mdy))
            kickAnim();
        if (sidebarEdgeShown() && ui->sidebarHoverAlpha < 0.99f && std::abs(mdx - sidebarEdgeX()) <= 8.f)
            kickAnim();
        SetCursor(LoadCursorW(nullptr, onDivider ? (ui->splitLayout == 1 ? IDC_SIZENS : IDC_SIZEWE)
                                          : onSideEdge ? IDC_SIZEWE
                                          : i >= 0 && ui->hits[i].action != ACT_NONE ? IDC_HAND
                                          : overField(ui->mx, ui->my)                    ? IDC_IBEAM
                                                                                 : IDC_ARROW));
        bool inBar = isHorizontal() && !ui->mode && ui->my >= 0 && ui->my <= px(HORIZ_BAR_H + 8.f);
        if (inBar && effectiveAnim())
            kickAnim();
        if (i != ui->hover) {
            ui->hover = i;
            if (ui->mode == MODE_HISTORY && i >= 0 &&
                (ui->hits[i].action == ACT_HIST_OPEN_ROW || ui->hits[i].action == ACT_HIST_DEL_ROW))
                selectChoice(ui->hits[i].index);
            else if (ui->mode && i >= 0 && ui->hits[i].action == 80)
                selectChoice(ui->hits[i].index);
            redraw();
            if (!ui->mode && effectiveAnim())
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
        ui->mx = ui->my = ui->hover = -1;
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
            ui->mx = p.x;
            ui->my = p.y;
            if (int i = atPoint(ui->mx, ui->my); i != ui->hover) {
                ui->hover = i;
                kickAnim();
                redraw();
            }
            return 0;
        }
        if (ui->hover >= 0) {
            ui->hover = ui->mx = ui->my = -1;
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
        if (ui->downloadsOpen && over(ui->dlPopRect)) {
            ui->dlFirst = std::clamp(ui->dlFirst + (wheelDelta < 0 ? 1 : -1), 0, std::max(0, int(downloads::items.size()) - ui->dlRows));
            redraw();
            return 0;
        }
        if (ui->contextOpen) {
            ui->menuFocus = -1;
            ui->menuFirst = std::clamp(ui->menuFirst + (wheelDelta < 0 ? 2 : -2), 0, int(ui->contextItems.size()) - ui->menuRows);
            redraw();
            return 0;
        }
        double tNow = nowSec();
        if (ui->covering && cardRect().Contains(ui->mx / ui->dpi, ui->my / ui->dpi))
            endCover();
        if (ui->mode == MODE_HISTORY) {
            ui->historyScrollTarget = std::clamp(ui->historyScrollTarget - wheelDelta * 0.55f, 0.f, ui->historyLimit);
            ui->historyScrollLastSec = tNow;
            if (!effectiveAnim())
                ui->historyOffset = ui->historyScrollTarget;
            else
                kickAnim();
            redraw();
        } else if (settingsOpen() && ui->settingsLimit > 0.f) {
            ui->settingsScrollTarget = std::clamp(ui->settingsScrollTarget - wheelDelta * 0.55f, 0.f, ui->settingsLimit);
            ui->settingsScrollLastSec = tNow;
            if (!effectiveAnim())
                ui->settingsOffset = ui->settingsScrollTarget;
            else
                kickAnim();
            redraw();
        } else if (!ui->mode && isSidebarLayout() && ui->side > 160.f && ui->limit > 0.f) {
            ui->scrollTarget = std::clamp(ui->scrollTarget - wheelDelta * 0.65f, 0.f, ui->limit);
            ui->scrollLastSec = tNow;
            if (!effectiveAnim())
                ui->offset = ui->scrollTarget;
            else
                kickAnim();
            ui->tabPillValid = false;
            redraw();
        }
        return 0;
    }
    case WM_MOUSEHWHEEL: {
        bool inChrome = isHorizontal()     ? (ui->my < px(HORIZ_BAR_H))
                        : isRightSidebar() ? (ui->mx >= px(ui->width - ui->side))
                                           : (ui->mx < px(ui->side));
        if (!ui->mode && inChrome && ui->spaces.size() > 1) {
            auto &lastSwipeMs = ui->lastSwipeMs;
            ULONGLONG now = GetTickCount64();
            short delta = GET_WHEEL_DELTA_WPARAM(w);
            if (std::abs(delta) >= 60 && now - lastSwipeMs >= 220) {
                lastSwipeMs = now;
                int dir = delta > 0 ? 1 : -1;
                int nextSp = (ui->space + int(ui->spaces.size()) + dir) % int(ui->spaces.size());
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
            if (ui->contextOpen)
                closeContextMenu();
            finishDrag(false);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
        if (ui->covering && cardRect().Contains(x / ui->dpi, y / ui->dpi))
            endCover();
        ui->mx = x;
        ui->my = y;
        ui->kbFocus = {};
        welcome::focus = -1;
        int i = atPoint(x, y);
        if (ui->contextOpen && !ui->contextRect.Contains(x / ui->dpi, y / ui->dpi)) {
            closeContextMenu();
            return 0;
        }
        if (i < 0 && overField(x, y)) {
            auto &lastFieldClick = ui->lastFieldClick;
            ULONGLONG now = GetTickCount64();
            SetFocus(ui->field.hwnd);
            if (now - lastFieldClick < GetDoubleClickTime()) {
                SendMessageW(ui->field.hwnd, EM_SETSEL, 0, -1);
            } else {
                int at = fieldCharAt(x / ui->dpi);
                SendMessageW(ui->field.hwnd, EM_SETSEL, at, at);
                ui->fieldAnchor = at;
                SetCapture(h);
            }
            lastFieldClick = now;
            return 0;
        }
        if (i < 0 && sidebarEdgeShown() && !popoverOpen() && std::abs(x / ui->dpi - sidebarEdgeX()) <= 6.f) {
            ui->draggingSidebar = true;
            SetCapture(h);
            return 0;
        }
        float cx = x / ui->dpi, cy = y / ui->dpi;
        float divDist = ui->splitLayout == 1 ? std::abs(cy - ui->splitDividerPos) : std::abs(cx - ui->splitDividerPos);
        if (i < 0 && splitActive() && !ui->mode && !popoverOpen() && divDist <= 6.f &&
            cardRect().Contains(cx, cy)) {
            ui->draggingSplit = true;
            SetCapture(h);
            return 0;
        }
        if (i < 0) {
            if (popoverOpen())
                closeTopOverlay();
            else if (!ui->mode && ui->peekOpen && cardRect().Contains(x / ui->dpi, y / ui->dpi))
                closePeek();
            else if (ui->mode && !modalRect().Contains(x / ui->dpi, y / ui->dpi))
                palette(0);
            return 0;
        }
        auto item = ui->hits[i];
        if (ui->contextOpen && item.action != ACT_CTX_ITEM)
            return 0;
        if (item.action == ACT_SET_CORNER_NODE && item.index >= 0 && item.index < int(ui->settingsState.bgColors.size())) {
            ui->selectedCornerIdx = item.index;
            syncPickerFromCorner(item.index);
            auto count = ui->settingsState.bgColors.size();
            if (ui->settingsState.bgPoints.size() != count * 2) {
                vector<int> pts;
                for (size_t j = 0; j < count; ++j) {
                    auto p = pointAt(count, j);
                    pts.push_back(int(p.x*1000));
                    pts.push_back(int(p.y*1000));
                }
                ui->settingsState.bgPoints = std::move(pts);
            }
            auto p = pointAt(count, item.index);
            ui->pointOffsetX = x - px(ui->pointCanvas.X + p.x * ui->pointCanvas.Width);
            ui->pointOffsetY = y - px(ui->pointCanvas.Y + p.y * ui->pointCanvas.Height);
            ui->draggingPoint = true;
            SetCapture(h);
            redraw();
            return 0;
        }
        if ((item.action == 1 || (item.action == 11 && isHorizontal() && !ui->lastHTabSlots.empty())) &&
            !ui->mode && !popoverOpen() && item.index >= 0 && item.index < int(ui->tabs.size())) {
            ui->dragTabId = ui->tabs[item.index].id;
            ui->dragAction = item.action;
            ui->dragGrab = x / ui->dpi - item.rect.X;
            ui->dragPending = true;
            ui->dragFromIdx = item.index;
            ui->dragStartX = x;
            ui->dragStartY = y;
            SetCapture(h);
            return 0;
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
            if (ui->contextOpen)
                closeContextMenu();
            return 0;
        }
        auto item = ui->hits[i];
        if (item.action == 1 || (item.action == 11 && isHorizontal() && !ui->lastHTabSlots.empty()) || item.action == 2) {
            if (m == WM_RBUTTONUP)
                openTabContextMenu(item.index, x / ui->dpi, y / ui->dpi);
            else
                click(2, item.index);
        } else if ((item.action == 3 || item.action == ACT_SPACE_CTX) && m == WM_RBUTTONUP) {
            openSpaceContextMenu(item.index, x / ui->dpi, y / ui->dpi);
        } else if (item.action == 6 && m == WM_RBUTTONUP) {
            openContextMenu(x / ui->dpi, y / ui->dpi, {
                {ACT_OPEN_NEW_FOLDER, 0, L"New Folder", L"", L"\uE8F4"},
                {57, 1, L"Delete Folder", L"", L"\uE74D", true}
            });
        } else if (item.action == 26 && m == WM_RBUTTONUP) {
            for (int fi = 0; fi < int(ui->folders.size()); fi++) {
                if (int(ui->folders[fi].id) == item.index) {
                    openFolderContextMenu(fi, x / ui->dpi, y / ui->dpi);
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
                openContextMenu(x / ui->dpi, y / ui->dpi, std::move(items));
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

static wstring placementPath() { return folder + L"\\window.dat"; }
static void savePlacement() {
    WINDOWPLACEMENT at{};
    at.length = sizeof(at);
    if (GetWindowPlacement(ui->win, &at))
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
    ui->startMaximized = at.showCmd == SW_SHOWMAXIMIZED || (at.flags & WPF_RESTORETOMAXIMIZED);
    at.showCmd = SW_HIDE;
    SetWindowPlacement(ui->win, &at);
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

extern "C" U gl_start(Bytes path, size_t n) {
    QueryPerformanceFrequency(&qpcFreq);
    folder = wide(path, n);
    if (!adoptOldFolder())
        return 2;
    lockFile = CreateFileW((folder + L"\\session.lock").c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                          nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(lockFile, &info))
        return 2;
    live::profileKey = L"GL.profile." + std::to_wstring(info.dwVolumeSerialNumber) + L"." +
                       std::to_wstring((U(info.nFileIndexHigh) << 32) | info.nFileIndexLow);
    live::profileMutex = CreateMutexW(nullptr, FALSE, (L"Local\\" + live::profileKey).c_str());
    if (!live::profileMutex)
        return 2;
    // A second launch requests a window on the existing WebView2 apartment.
    for (int i = 0; ; ++i) {
        DWORD result = WaitForSingleObject(live::profileMutex, 0);
        if (result == WAIT_OBJECT_0 || result == WAIT_ABANDONED)
            break;
        if (i == 200 || result != WAIT_TIMEOUT)
            return 2;
        HWND h = nullptr;
        while ((h = FindWindowExW(nullptr, h, L"GLBrowser", nullptr))) {
            if (GetPropW(h, live::profileKey.c_str())) {
                DWORD pid = 0;
                GetWindowThreadProcessId(h, &pid);
                AllowSetForegroundWindow(pid);
                if (PostMessageW(h, live::openWindow, 0, 0))
                    return 1;
            }
        }
        Sleep(25);
    }
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
        return 2;
    return 0;
}

static bool createWindow() {
    updateAnimPref();
    auto instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = proc;
    wc.hInstance = instance;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.lpszClassName = L"GLBrowser";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (windows.size() == 1 && !RegisterClassExW(&wc))
        return false;
    RECT area;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    ui->dpi = GetDpiForSystem() / 96.f;
    int w = std::min<int>(area.right - area.left - px(50), px(1300));
    int h = std::min<int>(area.bottom - area.top - px(50), px(865));
    // No WS_SYSMENU: it would bring back the native caption buttons. No redirection surface: everything visible
    // is composed, and an unpainted GDI surface would show up as a grey block after resizing.
    ui->win = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP, wc.lpszClassName, L"GL-browser",
                          WS_POPUP | WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX |
                              WS_CLIPCHILDREN,
                          (area.left + area.right - w) / 2, (area.top + area.bottom - h) / 2, w, h, nullptr,
                          nullptr, instance, nullptr);
    if (!ui->win)
        return false;
    ui->dpi = GetDpiForWindow(ui->win) / 96.f;
    DWORD dark = 1, round = 2;
    DwmSetWindowAttribute(ui->win, 20, &dark, sizeof(dark));
    DwmSetWindowAttribute(ui->win, 33, &round, sizeof(round));
    applyGlass(ui->win);
    if (!ui->gpu.init(ui->win, w, h, ui->dpi))
        return false;
    ui->panel = makePane();
    ui->splitPanel = makePane();
    ui->peekPanel = makePane();
    ui->edit = makeField();
    fonts();
    restorePlacement();
    // gl_present lays out the window once the session and its settings are ready.
    if (!SetPropW(ui->win, live::profileKey.c_str(), HANDLE(1)))
        return false;
    lan::receiver = ui->win;
    return true;
}

extern "C" void gl_begin(U w, U i, U flags) {
    welcome::active = (flags & FLAG_SETUP) != 0;
    int nextSpace = int(w);
    if (ui->space != nextSpace) {
        ui->prevColorSpace = ui->space;
        ui->space = nextSpace;
        ui->spaceBlend = effectiveAnim() && IsWindowVisible(ui->win) ? 0.f : 1.f;
        ui->offset = ui->scrollTarget = 0.f;
        ui->tabPillValid = false;
        releaseSplitView();
        if (ui->spaceBlend < 1.f)
            kickAnim();
    }
    ui->reveal = ui->reveal || ui->selected != int(i) || !(flags & (FLAG_REUSE | FLAG_TITLE_UPDATE));
    ui->selected = int(i);
    ui->sidebar = (flags & FLAG_SIDEBAR) != 0;
    if (!ui->sidebar)
        ui->downloadsOpen = false;
    if (ui->sidebar)
        ui->autoRevealing = false;
    if (ui->blocking != ((flags & FLAG_BLOCKING) != 0)) {
        ui->blocking = (flags & FLAG_BLOCKING) != 0;
        refreshVideoAds();
    }
    ui->folded = (flags & FLAG_FOLDED) != 0;
    ui->ungroupPinned = (flags & FLAG_UNGROUP_PINNED) != 0;
    ui->flagSplit = (flags & FLAG_SPLIT) != 0;
    bool nextPaused = (flags & FLAG_PAUSED) != 0;
    if (nextPaused != ui->paused) {
        ui->paused = nextPaused;
        syncMemoryTarget();
        if (ui->paused) {
            ui->breathsLeft = 2;
            ui->breathPhase = 1.5707963f;
            kickAnim();
        }
    }
    if (flags & FLAG_REUSE)
        return;
    ui->recent.clear();
    ui->lastTabRowAdded = -1;
    if (!(flags & FLAG_TITLE_UPDATE)) {
        ui->tabs.clear();
        ui->folders.clear();
        ui->favs.clear();
        ui->spaces.clear();
        ui->splitTabId = 0;
        ui->splitUrl.clear();
        ui->splitScrollY = 0;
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
        ui->spaces.push_back({wide(name, n), L"", L"", false, 0, 0, int(num(0) % 9), int(num(1) % 9)});
        return;
    case 41: // Folder: name, "id,folded"
        splitComma(urlUtf8, parts);
        ui->folders.push_back({num(0), wide(name, n), num(1) != 0});
        return;
    case 42: // Session: "split_tab,split_ratio,closed_count,split_layout,split_swapped"
        splitComma(nameUtf8, parts);
        ui->splitTabId = num(0);
        ui->splitRatio = std::clamp(int(num(1, 50)), 25, 75);
        ui->closedCount = int(num(2));
        ui->splitLayout = num(3) == 1 ? 1 : 0;
        ui->splitSwapped = num(4) != 0;
        return;
    case 43: // Split page: scroll, url
        parts = {nameUtf8};
        ui->splitScrollY = num(0);
        ui->splitUrl = wide(url, m);
        return;
    case 44: // Id and folder of the tab row just added
        if (ui->lastTabRowAdded >= 0 && ui->lastTabRowAdded < int(ui->tabs.size())) {
            parts = {nameUtf8, urlUtf8};
            ui->tabs[ui->lastTabRowAdded].id = num(0);
            ui->tabs[ui->lastTabRowAdded].folderId = num(1);
        }
        return;
    case 46:
        if (ui->lastTabRowAdded >= 0 && ui->lastTabRowAdded < int(ui->tabs.size())) {
            ui->tabs[ui->lastTabRowAdded].favorite = wide(name, n);
            ui->tabs[ui->lastTabRowAdded].glance = wide(url, m);
        }
        return;
    case 45: { // Settings JSON
        bool before = ui->settingsState.transparency;
        bool oldLinks = ui->settingsState.glanceLinks;
        bool oldYouTubeLight = ui->settingsState.youtubeLight;
        const bool twitch = ui->settingsState.twitchAds && adblockOn();
        const bool ads = ui->settingsState.youtubeAds && adblockOn();
        const auto allowed = ui->settingsState.allowlist;
        parseSettingsJson(urlUtf8);
        if (twitch != (ui->settingsState.twitchAds && adblockOn()) ||
            ads != (ui->settingsState.youtubeAds && adblockOn()) || allowed != ui->settingsState.allowlist)
            refreshVideoAds();
        if (oldYouTubeLight != ui->settingsState.youtubeLight)
            refreshYouTubeLight();
        if (ui->web && oldLinks != ui->settingsState.glanceLinks)
            setLinkMode(ui->web.Get());
        if (ui->win && before != ui->settingsState.transparency)
            applyGlass(ui->win);
        return;
    }
    }
    auto &list = k == 4 ? ui->favs : k == 17 ? ui->recent : ui->tabs;
    auto u = wide(url, m);
    auto host = clean(u);
    auto title = wide(name, n);
    if (title.empty() || title == u)
        title = host;
    if (isSettingsUrl(u))
        title = T(L"Settings");
    if (k == 30 && current()) {
        auto old = ui->tabs[ui->selected];
        ui->tabs[ui->selected] = {std::move(title), std::move(u), std::move(host), old.pinned, old.id, old.folderId,
                          old.accent, old.icon, std::move(old.favorite), std::move(old.glance)};
    } else {
        list.push_back({std::move(title), std::move(u), std::move(host), k == 5, 0, 0, 0, 0});
        if (k == 1 || k == 5)
            ui->lastTabRowAdded = int(ui->tabs.size()) - 1;
    }
}

extern "C" void gl_present() {
    // All controllers using the same WebView2 profile must start with identical flags.
    static bool configured = false;
    if (!configured) {
        runtimeSubpixel = ui->settingsState.subpixelText;
        runtimeExtremeRamSaver = ui->settingsState.extremeRamSaver;
        runtimeDisableSiteIsolation = ui->settingsState.disableSiteIsolation;
        configured = true;
    }
    if (welcome::active) {
        if (!IsWindowVisible(ui->win)) {
            welcome::started = nowSec();
            welcome::suggestions = ui->favs;
            kickAnim();
        }
        welcome::previewFavorites();
    }
    pruneKept();
    if (ui->peekOwner && !ui->peekOpen && ui->peekSpace == ui->space &&
        std::none_of(ui->tabs.begin(), ui->tabs.end(), [](const Page &p) { return p.id == ui->peekOwner; }))
        releasePeek();
    SetWindowTextW(ui->win, current() ? (ui->tabs[ui->selected].name + L" · GL-browser").c_str() : L"GL-browser");
    if (splitActive())
        targetSplitView();
    else {
        ui->splitSnapOpen = false;
        releaseSplitView();
    }
    lan::refreshExportIfRunning();
    watchEdges();
    float targetSide = !isHorizontal() && chromeShown() ? activeSidebarWidth() : activeCardPadding();
    float targetTop = isHorizontal() && chromeShown() ? HORIZ_BAR_H : 0.f;
    if (!IsWindowVisible(ui->win)) {
        layout();
        // A new window that just took over a playing tab comes to the front; any other stays out of the way.
        if (windows.size() > 1 && !(ui->primary && !ui->taken))
            ShowWindow(ui->win, SW_SHOWNOACTIVATE);
        else
            ShowWindow(ui->win, ui->startMaximized ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL);
    } else if (ui->lastTabLayoutMode != ui->settingsState.tabLayout ||
               std::abs(ui->sideSpring.target - targetSide) > 0.5f ||
               std::abs(ui->topBarSpring.target - targetTop) > 0.5f ||
               splitActive() != ui->laidOutSplit) {
        layout();
    } else {
        if (ui->mode)
            suggestions();
        updateView();
        redraw();
    }
}

extern "C" void gl_control(U code) {
    if (code == TIMER_SAVE)
        SetTimer(ui->win, TIMER_SAVE, 650, nullptr);
    else if (code == 99)
        SetWindowTextW(ui->win, L"GL-browser · Could not save session");
    else
        click(int(code), 0);
}

// GL-browser shortcuts. Called for keys pressed in the window and for keys pressed inside a page.
static bool runAccelerator(UINT k) {
    const bool ctrl = GetKeyState(VK_CONTROL) < 0, alt = GetKeyState(VK_MENU) < 0, shift = GetKeyState(VK_SHIFT) < 0;
    if (welcome::active && alt)
        return k != VK_F4 && k != VK_SPACE;
    if (welcome::active) {
        if (welcome::leaving || GetCapture() == ui->win)
            return true;
        if (welcome::age() < 1.4f) {
            welcome::started = nowSec() - 2;
            redraw();
            return true;
        }
        int &focus = welcome::focus;
        if (k == VK_ESCAPE) {
            if (ui->selectedCornerIdx >= 0)
                click(ACT_SET_PICKER_CLOSE, 0);
            else
                welcome::navigate(welcome::page ? welcome::Back : welcome::Finish, 0);
        } else if (k == VK_TAB && !ui->hits.empty()) {
            int n = int(ui->hits.size());
            for (int j = 0; j < n; ++j) {
                focus = ((focus < 0 ? (shift ? 0 : n-1) : focus) + (shift ? n-1 : 1)) % n;
                auto &hit = ui->hits[focus];
                if (hit.action > 52 && hit.rect.Height > 1.f && hit.rect.Width > 1.f)
                    break;
            }
            redraw();
        } else if (k == VK_PRIOR || k == VK_NEXT) {
            welcome::scroll = std::clamp(welcome::scroll + (k == VK_NEXT ? 110.f : -110.f), 0.f, welcome::limit);
            focus = -1;
            redraw();
        } else if (focus >= 0 && focus < int(ui->hits.size()) && ui->hits[focus].action == ACT_SET_SLIDER &&
                   (k == VK_LEFT || k == VK_RIGHT)) {
            int i = ui->hits[focus].index;
            setSliderValue(i, sliderValue(i) + (k == VK_LEFT ? -1 : 1));
            sendSetting(kSliders[i].field);
        } else if (k == VK_RETURN || k == VK_SPACE) {
            if (focus < 0 || focus >= int(ui->hits.size()))
                welcome::navigate(welcome::Next, 0);
            else {
                auto item = ui->hits[focus];
                if (item.action != ACT_SET_SLIDER && item.action != ACT_SET_PICKER_SV && item.action != ACT_SET_PICKER_HUE)
                    click(item.action, item.index);
            }
        }
        return true;
    }
    if (ui->contextOpen && !ctrl && !alt) {
        int count = int(ui->contextItems.size());
        if (k == VK_UP || k == VK_DOWN) {
            ui->menuFocus = ui->menuFocus < 0 ? (k == VK_UP ? count-1 : 0) : (ui->menuFocus + (k == VK_UP ? -1 : 1) + count) % count;
            ui->menuFirst = std::clamp(ui->menuFirst, ui->menuFocus - ui->menuRows + 1, ui->menuFocus);
            redraw();
            return true;
        }
        if (k == VK_LEFT && !ui->contextParents.empty()) {
            click(ACT_CTX_ITEM, 0);
            return true;
        }
        if (ui->menuFocus >= 0 && (k == VK_RETURN || (k == VK_RIGHT && ui->contextItems[ui->menuFocus].action == ACT_SUBMENU))) {
            click(ACT_CTX_ITEM, ui->menuFocus);
            return true;
        }
    }
    if (ctrl && alt)
        return false; // AltGr types characters
    if (!ctrl) {
        if (ui->mode)
            return false;
        if (k == VK_F5)
            click(22, 0);
        else if (alt && k == 'V')
            floatToggle();
        else if (alt && (k == VK_LEFT || k == VK_RIGHT))
            nav(k == VK_LEFT ? 53 : 54);
        else
            return false;
        return true;
    }
    switch (k) {
    case 'D':
        if (!shift && current() && !settingsTabActive()) {
            if (ui->mode)
                palette(0);
            click(ACT_TAB_FAVORITE, ui->selected);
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
    case 'J':
        if (ui->mode)
            palette(0);
        click(ACT_DL_TOGGLE, 0);
        return true;
    case 'Y':
        palette(ui->mode == MODE_HISTORY ? 0 : MODE_HISTORY);
        return true;
    case 'F':
        if (ui->mode)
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
    if (ui->peekOpen && !ui->mode && k == 'W' && GetKeyState(VK_SHIFT) >= 0) {
        closePeek();
        return true;
    }
    if (k != VK_TAB && !(k >= '1' && k <= '9') && !wcschr(L"TLWSRDH", wchar_t(k)))
        return false;
    if (ui->mode)
        palette(0);
    keyEvent(k);
    return true;
}

// Handles one message, or one animation frame as soon as the monitor is ready for it.
static void pump() {
    MSG msg;
    if (ui->animActive) {
        HANDLE ready = ui->gpu.frameReady;
        const DWORD n = ready && !ui->gpu.frameCredit ? 1 : 0;
        // The monitor is already waiting for a repaint: paint as soon as the pending input is handled.
        const DWORD wait = n ? 33 : ui->gpu.frameCredit && ui->animDirty ? 0 : 8;
        DWORD r = MsgWaitForMultipleObjectsEx(n, &ready, wait, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (r == WAIT_TIMEOUT || (n && r == WAIT_OBJECT_0) || nowSec() - ui->lastQpcSec > 0.03) {
            ui->gpu.frameCredit |= r == WAIT_OBJECT_0 && n;
            tickAnim();
            return;
        }
        if (!PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            return;
    } else if (GetMessageW(&msg, nullptr, 0, 0) <= 0) {
        enqueue(Event(0));
        return;
    }
    WindowScope scope(windowFor(msg.hwnd));
    if (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) {
        if (runAccelerator(UINT(msg.wParam)))
            return;
        if (msg.wParam == VK_ESCAPE && activeField() != msg.hwnd) {
            if (!closeTopOverlay() && ui->web)
                ui->web->Stop();
            return;
        }
    }
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
}

// Reads the live page: returns its scroll, and leaves the rest in leftState and leftHold.
static U captureState(U patience = 180) {
    ui->leftState.clear();
    ui->leftHold = HOLD_NONE;
    if (!ui->web || ui->loading || ui->failed || ui->restoring)
        return UINT64_MAX;
    struct Capture {
        bool ready = false;
        U y = UINT64_MAX;
        int hold = HOLD_NONE;
        wstring state;
    };
    auto result = std::make_shared<Capture>();
    auto hr = ui->web->ExecuteScript(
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
    SetTimer(ui->win, TIMER_SCROLL_GUARD, UINT(patience), nullptr);
    while (!result->ready && GetTickCount64() < deadline)
        pump();
    KillTimer(ui->win, TIMER_SCROLL_GUARD);
    ui->leftState = std::move(result->state);
    ui->leftHold = result->hold;
    return result->y;
}

// The whole window is going to sleep: keep a picture of the page to wake up to.
static void shootLive() {
    rememberPage();
    auto done = std::make_shared<bool>(false);
    if (!takeShot(ui->web.Get(), ui->controller.Get(), ui->owner, [done] { *done = true; }))
        return;
    const auto deadline = GetTickCount64() + 400;
    SetTimer(ui->win, TIMER_SCROLL_GUARD, 400, nullptr);
    while (!*done && GetTickCount64() < deadline)
        pump();
    KillTimer(ui->win, TIMER_SCROLL_GUARD);
}

// Indices match the Blood WindowSession vector. Window creation and removal
// occur only at the outer dispatch boundary, never from a nested COM pump.
extern "C" U gl_wait_window() {
    static size_t cursor = 0;
    for (;;) {
        if (live::requests) {
            --live::requests;
            windows.push_back(std::make_unique<WindowState>());
            ui = windows.back().get();
            if (createWindow())
                return windows.size() - 1;
            if (ui->win)
                DestroyWindow(ui->win);
            windows.pop_back();
            if (windows.empty())
                ExitProcess(2);
            ui = windows.front().get();
        }
        for (size_t j = 0; j < windows.size(); ++j) {
            auto i = (cursor + j) % windows.size();
            if (!windows[i]->queue.empty()) {
                ui = windows[i].get();
                cursor = i + 1;
                return i;
            }
        }
        ui = windowFor(GetForegroundWindow());
        pump();
    }
}

extern "C" U gl_next(U *index, U *id, U *y, unsigned char *data, size_t n, unsigned char *title,
                     size_t m) {
    auto e = std::move(ui->queue.front());
    ui->queue.pop_front();
    if (e.code == 0 || e.code == 1 || e.code == 3 || e.code == 4 || e.code == 7 || e.code == 10 ||
        e.code == 15 || e.code == 17 || e.code == 34 ||
        (e.code == 40 && ((e.index % 256) == 9 || e.index == 'H' || (e.index >= 49 && e.index <= 57)))) {
        e.owner = ui->owner;
        const bool sleeping = e.code == 34 || (e.code == 15 && !ui->paused);
        if (ComPtr<ICoreWebView2_3> v3; sleeping && ui->web && SUCCEEDED(ui->web.As(&v3))) {
            v3->Resume(); // a suspended page cannot answer
            ui->controller->put_IsVisible(TRUE);
        }
        e.y = captureState(sleeping ? 800 : 180);
        if (sleeping && ui->web && !ui->leftState.empty())
            shootLive();
    }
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
    if (ui->floater.win)
        ShowWindow(ui->floater.win, SW_HIDE);
    ShowWindow(ui->win, SW_HIDE);
    RemovePropW(ui->win, live::profileKey.c_str());
    for (auto &w : windows)
        if (w.get() != ui) {
            lan::receiver = w->win;
            break;
        }
    KillTimer(ui->win, TIMER_ANIM);
    KillTimer(ui->win, TIMER_AUTOREVEAL_HIDE);
    KillTimer(ui->win, TIMER_FIND_DEBOUNCE);
    ui->animActive = false;
    ui->lifetime.reset();
    ui->owner = 0;
    closeAllKept();
    if (windows.size() == 1) {
        lan::stop();
        downloads::releaseAll();
    }
    releaseSplitView();
    closeContextMenu();
    releasePeek();
    releaseView();
    ui->wallData.reset();
    dropPreviews();
    releaseFaviconCache();
    releaseDrawCache();
    ui->gpu.shutdown();
    DestroyWindow(ui->win);
    if (ui->fieldFont)
        DeleteObject(ui->fieldFont);
    windows.erase(std::find_if(windows.begin(), windows.end(), [](auto &w) { return w.get() == ui; }));
    if (!windows.empty()) {
        ui = windows.front().get();
        return;
    }
    ui = nullptr;
    env.Reset();
    ReleaseMutex(live::profileMutex);
    CloseHandle(live::profileMutex);
    CoUninitialize();
    CloseHandle(lockFile);
}
