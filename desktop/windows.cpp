#include "webview.hpp"
#include <commctrl.h>
#include "chrome.hpp"

static HANDLE lockFile = INVALID_HANDLE_VALUE;
static int lastTabRowAdded = -1;

// Dynamic comdlg32 dialogs (zero extra static link libs, loaded only when user clicks Export/Import).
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
static bool promptSaveSyncFile(wstring &outPath) {
    HMODULE mod = LoadLibraryW(L"comdlg32.dll");
    if (!mod)
        return false;
    auto fn = reinterpret_cast<BOOL(WINAPI *)(OpenFileNameMinW *)>(
        reinterpret_cast<void *>(GetProcAddress(mod, "GetSaveFileNameW")));
    if (!fn)
        return false;
    wchar_t file[MAX_PATH] = L"lumen-sync.json";
    OpenFileNameMinW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = win;
    ofn.lpstrFilter = L"JSON Files (*.json)\0*.json\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"Export Lumen Sync JSON";
    ofn.lpstrDefExt = L"json";
    ofn.Flags = 0x00000002 | 0x00000800 | 0x00080000; // OVERWRITEPROMPT | PATHMUSTEXIST | EXPLORER
    if (fn(&ofn)) {
        outPath = file;
        return true;
    }
    return false;
}
static bool promptOpenSyncFile(wstring &outPath) {
    HMODULE mod = LoadLibraryW(L"comdlg32.dll");
    if (!mod)
        return false;
    auto fn = reinterpret_cast<BOOL(WINAPI *)(OpenFileNameMinW *)>(
        reinterpret_cast<void *>(GetProcAddress(mod, "GetOpenFileNameW")));
    if (!fn)
        return false;
    wchar_t file[MAX_PATH] = {};
    OpenFileNameMinW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = win;
    ofn.lpstrFilter = L"JSON Files (*.json)\0*.json\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"Import Lumen Sync JSON";
    ofn.Flags = 0x00001000 | 0x00000800 | 0x00080000; // FILEMUSTEXIST | PATHMUSTEXIST | EXPLORER
    if (fn(&ofn)) {
        outPath = file;
        return true;
    }
    return false;
}

static void sendSetting(const wstring &kv) {
    enqueue(Event(37, 0, kv));
}

static void copyTextToClipboard(const wstring &text) {
    if (text.empty() || !OpenClipboard(win))
        return;
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (mem) {
        void *p = GlobalLock(mem);
        if (p) {
            memcpy(p, text.c_str(), bytes);
            GlobalUnlock(mem);
            SetClipboardData(CF_UNICODETEXT, mem);
        } else {
            GlobalFree(mem);
        }
    }
    CloseClipboard();
}

static LRESULT CALLBACK findEditProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (m == WM_GETDLGCODE)
        return DLGC_WANTALLKEYS;
    if (m == WM_KEYDOWN) {
        if (w == VK_ESCAPE) {
            closeFind();
            return 0;
        }
        if (w == VK_RETURN) {
            bool shift = GetKeyState(VK_SHIFT) < 0;
            runFind(!shift, false);
            return 0;
        }
    }
    if (m == WM_CHAR && (w == 13 || w == 27))
        return 0;
    auto res = DefSubclassProc(h, m, w, l);
    if (m == WM_CHAR || m == WM_KEYUP || m == WM_PASTE || m == WM_CUT) {
        SetTimer(win, TIMER_FIND_DEBOUNCE, 90, nullptr);
        redraw();
    }
    return res;
}

static LRESULT CALLBACK historyEditProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (m == WM_GETDLGCODE)
        return DLGC_WANTALLKEYS;
    if (m == WM_KEYDOWN && w == VK_ESCAPE) {
        closeHistory();
        return 0;
    }
    if (m == WM_CHAR && w == 27)
        return 0;
    auto res = DefSubclassProc(h, m, w, l);
    if (m == WM_CHAR || m == WM_KEYUP || m == WM_PASTE || m == WM_CUT) {
        int len = GetWindowTextLengthW(h);
        historyQuery.assign(size_t(std::max(0, len)), L'\0');
        if (len > 0)
            GetWindowTextW(h, historyQuery.data(), len + 1);
        historyOffset = 0.f;
        redraw();
    }
    return res;
}

static bool closeTopOverlay() {
    if (contextOpen) {
        closeContextMenu();
        return true;
    }
    if (shieldOpen || downloadsOpen) {
        shieldOpen = downloadsOpen = false;
        redraw();
        return true;
    }
    if (historyOpen) {
        closeHistory();
        return true;
    }
    if (findOpen) {
        closeFind();
        return true;
    }
    if (peekOpen) {
        closePeek();
        return true;
    }
    return false;
}

static void openHistory() {
    if (mode)
        palette(0);
    shieldOpen = downloadsOpen = false;
    closeContextMenu();
    if (findOpen)
        closeFind();
    if (!historyEdit) {
        historyEdit = CreateWindowExW(WS_EX_LAYERED, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, win,
                                      nullptr, GetModuleHandleW(nullptr), nullptr);
        if (historyEdit) {
            SetLayeredWindowAttributes(historyEdit, 0, 0, LWA_ALPHA);
            if (!historyFont)
                historyFont = CreateFontW(-px(12.5f), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                                          CLEARTYPE_QUALITY, 0, L"Segoe UI");
            SendMessageW(historyEdit, WM_SETFONT, WPARAM(historyFont), TRUE);
            SetWindowSubclass(historyEdit, historyEditProc, 3, 0);
        }
    }
    historyOpen = true;
    historyQuery.clear();
    historyOffset = 0.f;
    if (historyEdit) {
        SetWindowTextW(historyEdit, L"");
        float mw = std::min(width - 64.f, 580.f);
        float mh = std::min(height - 80.f, 470.f);
        float mx0 = (width - mw) * 0.5f, my0 = (height - mh) * 0.5f;
        SetWindowPos(historyEdit, HWND_TOP, px(mx0 + 48.f), px(my0 + 54.f), px(mw - 78.f), px(22.f),
                     SWP_NOACTIVATE);
        ShowWindow(historyEdit, SW_SHOW);
        SetFocus(historyEdit);
    }
    if (controller)
        controller->put_IsVisible(FALSE);
    if (panel)
        ShowWindow(panel, SW_HIDE);
    redraw();
}

static void closeHistory() {
    if (!historyOpen)
        return;
    historyOpen = false;
    if (historyEdit)
        ShowWindow(historyEdit, SW_HIDE);
    updateView();
    if (controller && !paused && !mode)
        controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
    redraw();
}

static void openFind() {
    if (!web || mode)
        return;
    shieldOpen = downloadsOpen = false;
    if (historyOpen)
        closeHistory();
    closeContextMenu();
    if (!findEdit) {
        // Created lazily AFTER command bar `edit` so FindWindowExW(win, NULL, "Edit", NULL) always gets command bar!
        findEdit = CreateWindowExW(WS_EX_LAYERED, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, win,
                                   nullptr, GetModuleHandleW(nullptr), nullptr);
        if (findEdit) {
            SetLayeredWindowAttributes(findEdit, 0, 0, LWA_ALPHA);
            if (!findFont)
                findFont = CreateFontW(-px(12.5f), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                                       CLEARTYPE_QUALITY, 0, L"Segoe UI");
            SendMessageW(findEdit, WM_SETFONT, WPARAM(findFont), TRUE);
            SetWindowSubclass(findEdit, findEditProc, 2, 0);
        }
    }
    findOpen = true;
    layoutPanelOnly();
    if (findEdit) {
        ShowWindow(findEdit, SW_SHOW);
        SetFocus(findEdit);
        SendMessageW(findEdit, EM_SETSEL, 0, -1);
    }
    redraw();
}

static void closeFind() {
    if (!findOpen)
        return;
    findOpen = false;
    KillTimer(win, TIMER_FIND_DEBOUNCE);
    if (findEdit)
        ShowWindow(findEdit, SW_HIDE);
    findMatchCur = findMatchTotal = 0;
    findLastQuery.clear();
    if (web)
        web->ExecuteScript(L"window.getSelection&&window.getSelection().removeAllRanges()", nullptr);
    layoutPanelOnly();
    if (controller && !paused && !mode)
        controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
    redraw();
}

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

static void layoutPanelOnly() {
    if (!panel || IsIconic(win))
        return;
    RECT r;
    GetClientRect(win, &r);
    int topInset = (findOpen && !mode) ? px(48.f) : (compactFloatPillVisible() ? px(40.f) : px(8.f));
    int cardX = px(side);
    int totalW = std::max<int>(1, int(r.right) - cardX - px(8));
    int ph = std::max<int>(1, int(r.bottom) - topInset - px(8));
    int radPx = px(activeCornerRadius() * 2.f);

    if (splitActive()) {
        int ratio = std::clamp(splitRatio, 25, 75);
        int gap = px(24.f);
        int w1 = std::max<int>(1, (totalW - gap) * ratio / 100);
        int w2 = std::max<int>(1, totalW - gap - w1);
        splitDividerX = side + (float(w1) + float(gap) * 0.5f) / dpi;
        MoveWindow(panel, cardX, topInset, w1, ph, TRUE);
        if (splitPanel)
            MoveWindow(splitPanel, cardX + w1 + gap, topInset, w2, ph, TRUE);
        if (radPx > 0) {
            HRGN r1 = CreateRoundRectRgn(0, 0, w1 + 1, ph + 1, radPx, radPx);
            if (r1 && !SetWindowRgn(panel, r1, TRUE))
                DeleteObject(r1);
            if (splitPanel) {
                HRGN r2 = CreateRoundRectRgn(0, 0, w2 + 1, ph + 1, radPx, radPx);
                if (r2 && !SetWindowRgn(splitPanel, r2, TRUE))
                    DeleteObject(r2);
            }
        } else {
            SetWindowRgn(panel, nullptr, TRUE);
            if (splitPanel)
                SetWindowRgn(splitPanel, nullptr, TRUE);
        }
        lastPanelW = w1;
        lastSplitW = w2;
        lastSplitH = ph;
        lastPanelH = ph;
        lastPanelDpi = dpi;
    } else {
        MoveWindow(panel, cardX, topInset, totalW, ph, TRUE);
        if (totalW != lastPanelW || ph != lastPanelH || dpi != lastPanelDpi || lastSplitW != -1) {
            if (radPx > 0) {
                HRGN rgn = CreateRoundRectRgn(0, 0, totalW + 1, ph + 1, radPx, radPx);
                if (rgn && !SetWindowRgn(panel, rgn, TRUE))
                    DeleteObject(rgn);
            } else {
                SetWindowRgn(panel, nullptr, TRUE);
            }
            lastPanelW = totalW;
            lastPanelH = ph;
            lastSplitW = -1;
            lastPanelDpi = dpi;
        }
    }

    if (controller && IsWindowVisible(panel)) {
        RECT cr{};
        GetClientRect(panel, &cr);
        controller->put_Bounds(cr);
    }
    if (splitController && splitPanel && IsWindowVisible(splitPanel)) {
        RECT sr{};
        GetClientRect(splitPanel, &sr);
        splitController->put_Bounds(sr);
    }
    if (findOpen && findEdit) {
        int fx = px(side + 36.f);
        int fw = std::max(80, px(width - side - 224.f));
        SetWindowPos(findEdit, HWND_TOP, fx, px(16.f), fw, px(22.f), SWP_NOACTIVATE);
    }
    if (peekOpen && peekPanel) {
        float cardW = std::max(300.f, width - side - 8.f);
        float cardH = std::max(260.f, height - 16.f);
        float pw = std::min(cardW - 44.f, 820.f);
        float ph2 = std::min(cardH - 44.f, 560.f);
        float px0 = side + (cardW - pw) * 0.5f;
        float py0 = 8.f + (cardH - ph2) * 0.5f;
        int pwx = px(pw), pwy = px(std::max(100.f, ph2 - 38.f));
        MoveWindow(peekPanel, px(px0), px(py0 + 38.f), pwx, pwy, TRUE);
        if (pwx != lastPeekW || pwy != lastPeekH) {
            HRGN prgn = CreateRoundRectRgn(0, 0, pwx + 1, pwy + 1, px(18.f), px(18.f));
            if (prgn && !SetWindowRgn(peekPanel, prgn, TRUE))
                DeleteObject(prgn);
            lastPeekW = pwx;
            lastPeekH = pwy;
        }
        if (peekController && IsWindowVisible(peekPanel)) {
            RECT pcr{0, 0, pwx, pwy};
            peekController->put_Bounds(pcr);
        }
    }
}

static void layout() {
    if (!panel || !edit || IsIconic(win))
        return;
    RECT r;
    GetClientRect(win, &r);
    width = r.right / dpi;
    height = r.bottom / dpi;
    bool showSide = sidebar || (autoRevealing && settingsState.sidebarAutoReveal);
    float targetSide = showSide ? activeSidebarWidth() : SIDE_MIN;
    sideSpring.target = targetSide;
    if (!effectiveAnim() || !IsWindowVisible(win)) {
        sideSpring.snap(targetSide);
        side = targetSide;
    } else if (std::abs(sideSpring.pos - targetSide) > 0.35f) {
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
    if (editFont)
        DeleteObject(editFont);
    editFont = CreateFontW(-px(17.5f), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY,
                           0, L"Segoe UI");
    SendMessageW(edit, WM_SETFONT, WPARAM(editFont), TRUE);
    if (findFont)
        DeleteObject(findFont);
    findFont = CreateFontW(-px(12.5f), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY,
                           0, L"Segoe UI");
    if (findEdit)
        SendMessageW(findEdit, WM_SETFONT, WPARAM(findFont), TRUE);
    if (historyFont)
        DeleteObject(historyFont);
    historyFont = CreateFontW(-px(12.5f), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                              CLEARTYPE_QUALITY, 0, L"Segoe UI");
    if (historyEdit)
        SendMessageW(historyEdit, WM_SETFONT, WPARAM(historyFont), TRUE);
}

static void kickAnim() {
    if (animActive || minimized)
        return;
    lastQpcSec = nowSec();
    animActive = true;
    SetTimer(win, TIMER_ANIM, 8, nullptr);
}

static void tickAnim() {
    double now = nowSec();
    float dt = std::clamp(float(now - lastQpcSec), 0.001f, 0.05f);
    lastQpcSec = now;
    bool more = false;
    bool anyDirty = false;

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

    float prevModalPos = modalSpring.pos;
    if (modalSpring.step(dt)) {
        anyDirty = true;
        more = true;
    } else if (modalClosing) {
        modalClosing = false;
        modalSpring.snap(0.f);
        previewData.reset();
        previewDirty = true;
        gpu.releasePreview();
        resetModalShadow();
        updateView();
        if (controller && !paused)
            controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        else
            SetFocus(win);
        anyDirty = true;
    } else if (std::abs(modalSpring.pos - prevModalPos) > 0.0001f) {
        anyDirty = true;
    }

    if (rowSpring.step(dt)) {
        anyDirty = true;
        more = true;
    }

    if (tabPillValid && tabPillSpring.step(dt)) {
        anyDirty = true;
        more = true;
    }

    if (spaceBlend < 1.f) {
        spaceBlend = std::min(1.f, spaceBlend + dt * 3.8f);
        anyDirty = true;
        if (spaceBlend < 1.f)
            more = true;
    }

    float ease = 1.f - expf(-16.f * dt);
    bool tTarget = !mode && RectF{8.f, 12.f, 64.f, 28.f}.Contains(mx / dpi, my / dpi);
    float tGoal = tTarget ? 1.f : 0.f;
    if (std::abs(trafficHover - tGoal) > 0.008f) {
        trafficHover += (tGoal - trafficHover) * ease;
        if (std::abs(trafficHover - tGoal) <= 0.008f)
            trafficHover = tGoal;
        else
            more = true;
        anyDirty = true;
    }
    int cols = favs.size() > 6 ? 4 : 3;
    float fw = (side - 20.f - 7.f * float(cols - 1)) / float(cols);
    for (int i = 0; i < 8; i++) {
        float goal = 0.f;
        if (!mode && i < int(favs.size())) {
            RectF r{10.f + float(i % cols) * (fw + 7.f), 99.f + float(i / cols) * 59.f, fw, 52.f};
            if (r.Contains(mx / dpi, my / dpi))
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

    static double lastBreathSec = 0.0;
    if (paused && !minimized && !mode) {
        if (now - lastBreathSec >= 0.05) {
            lastBreathSec = now;
            breathPhase += 0.12f;
            if (breathPhase > 6.2831853f)
                breathPhase -= 6.2831853f;
            anyDirty = true;
        }
        more = true;
    }

    if (mode && mode != 91 && GetFocus() == edit) {
        bool nextCaret = (int((now - caretEpoch) / 0.53) % 2) == 0;
        if (nextCaret != caretOn) {
            caretOn = nextCaret;
            anyDirty = true;
        }
        more = true;
    }

    if (anyDirty)
        renderChrome();

    if (!more) {
        KillTimer(win, TIMER_ANIM);
        animActive = false;
    }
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
    if (row.code == ACT_OPEN_SETTINGS) {
        palette(91);
        return;
    }
    if (row.code == ACT_OPEN_NEW_FOLDER) {
        palette(92);
        return;
    }
    if (row.code == ACT_TAB_PEEK) {
        palette(0);
        if (row.index >= 0 && row.index < int(tabs.size()))
            openPeek(tabs[row.index].url, tabs[row.index].name);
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

static void updateSliderAt(int sliderIdx, int xPx) {
    if (sliderIdx < 0 || sliderIdx > 3)
        return;
    const auto &sr = settingsSliderRects[sliderIdx];
    if (sr.Width <= 4.f)
        return;
    float norm = std::clamp((float(xPx) / dpi - sr.X) / sr.Width, 0.f, 1.f);
    if (sliderIdx == 0) {
        int val = std::clamp(int(std::round(25.f + norm * 70.f)), 25, 95);
        if (val != settingsState.glassOpacity) {
            settingsState.glassOpacity = val;
            redraw();
        }
    } else if (sliderIdx == 1) {
        int val = std::clamp(int(std::round(200.f + norm * 120.f)), 200, 320);
        if (val != settingsState.sidebarWidth) {
            settingsState.sidebarWidth = val;
            if (sidebar) {
                sideSpring.snap(float(val));
                side = float(val);
                layoutPanelOnly();
            }
            redraw();
        }
    } else if (sliderIdx == 2) {
        int val = std::clamp(int(std::round(norm * 20.f)), 0, 20);
        if (val != settingsState.cornerRadius) {
            settingsState.cornerRadius = val;
            lastPanelW = -1;
            layoutPanelOnly();
            redraw();
        }
    } else if (sliderIdx == 3) {
        int step = std::clamp(int(std::round(norm * 6.f)), 0, 6);
        int val = hibernatePresetToSecs(step);
        if (val != settingsState.hibernateSecs) {
            settingsState.hibernateSecs = val;
            redraw();
        }
    }
}

static void commitSlider(int sliderIdx) {
    if (sliderIdx == 0)
        sendSetting(L"glass_opacity=" + std::to_wstring(settingsState.glassOpacity));
    else if (sliderIdx == 1)
        sendSetting(L"sidebar_width=" + std::to_wstring(settingsState.sidebarWidth));
    else if (sliderIdx == 2)
        sendSetting(L"corner_radius=" + std::to_wstring(settingsState.cornerRadius));
    else if (sliderIdx == 3)
        sendSetting(L"hibernate_secs=" + std::to_wstring(settingsState.hibernateSecs));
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
    items.push_back({5, tabIdx, t.pinned ? L"Unpin Tab" : L"Pin Tab", L"", L"\uE718", false});
    items.push_back({ACT_TAB_DUP, tabIdx, L"Duplicate Tab", L"", L"\uE8C8", false});
    items.push_back({ACT_TAB_COPY_URL, tabIdx, L"Copy URL", L"", L"\uE8C8", false});
    if (tabIdx == selected && (audioPlaying || audioMuted))
        items.push_back({ACT_TAB_MUTE, tabIdx, audioMuted ? L"Unmute Tab" : L"Mute Tab", L"",
                         audioMuted ? L"\uE767" : L"\uE74F", false});
    bool nsOn = isNightShadeHost(t.host);
    items.push_back({ACT_SHIELD_NIGHT, tabIdx, nsOn ? L"Disable Night Shade" : L"Enable Night Shade", L"",
                     L"\uE708", false});
    if (tabIdx != selected)
        items.push_back({35, tabIdx, splitActive() && t.id == splitTabId ? L"Close Split View" : L"Split View",
                         L"", L"\uE740", false});
    items.push_back({ACT_TAB_PEEK, tabIdx, L"Open in Glance", L"", L"\uE8A7", false});
    for (int si = 0; si < int(spaces.size()); si++) {
        if (si != space)
            items.push_back({ACT_TAB_MOVE_SPACE, tabIdx, L"Move to " + spaces[si].name, std::to_wstring(si),
                             L"\uE81E", false});
    }
    for (auto &f : folders) {
        if (t.folderId != f.id)
            items.push_back({ACT_TAB_MOVE_FOLDER, tabIdx, L"Folder → " + f.name, std::to_wstring(f.id),
                             L"\uE8B7", false});
    }
    items.push_back({2, tabIdx, L"Close Tab", L"", L"\uE711", true});
    openContextMenu(x, y, std::move(items));
}

static void click(int a, int i) {
    if (a != ACT_SHIELD_TOGGLE && a != ACT_SHIELD_LEVEL && a != ACT_SHIELD_COSMETIC &&
        a != ACT_SHIELD_ALLOW && a != ACT_SHIELD_NIGHT && a != ACT_CTX_ITEM) {
        shieldOpen = false;
    }
    if (a != ACT_DL_TOGGLE && a != ACT_DL_OPEN && a != ACT_DL_FOLDER && a != ACT_DL_CANCEL &&
        a != ACT_DL_CLEAR) {
        downloadsOpen = false;
    }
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
    case ACT_OPEN_SETTINGS:
        if (i >= 0 && i <= 4)
            settingsCat = i;
        palette(91);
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
        env.Reset();
        targetView();
        break;
    case ACT_SHIELD_TOGGLE:
        shieldOpen = !shieldOpen;
        downloadsOpen = false;
        closeContextMenu();
        redraw();
        break;
    case ACT_DL_TOGGLE:
        downloadsOpen = !downloadsOpen;
        shieldOpen = false;
        closeContextMenu();
        redraw();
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
    case ACT_SHIELD_NIGHT:
    case ACT_SET_NIGHT_SHADE: {
        int ti = (a == ACT_SHIELD_NIGHT && i >= 0 && i < int(tabs.size())) ? i : selected;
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
        toggleAudioMute();
        break;
    case ACT_TAB_DUP:
        if (i >= 0 && i < int(tabs.size()))
            enqueue(Event(45, U(i)));
        break;
    case ACT_TAB_COPY_URL:
        if (i >= 0 && i < int(tabs.size()))
            copyTextToClipboard(tabs[i].url);
        break;
    case ACT_ZOOM_RESET:
        applyZoomForActive(100);
        if (current())
            enqueue(Event(46, 0, tabs[selected].host));
        break;
    case ACT_PEEK_BACK:
        peekNav(0);
        break;
    case ACT_PEEK_FWD:
        peekNav(1);
        break;
    case ACT_PEEK_RELOAD:
        peekNav(2);
        break;
    case ACT_HIST_OPEN_ROW:
        closeHistory();
        if (i >= 0 && i < int(recent.size()))
            enqueue(Event(17, U(i)));
        break;
    case ACT_HIST_DEL_ROW:
        if (i >= 0 && i < int(recent.size())) {
            wstring u = recent[i].url;
            enqueue(Event(49, 0, u));
            recent.erase(recent.begin() + i);
            redraw();
        }
        break;
    case ACT_HIST_CLEAR_ALL:
        enqueue(Event(18));
        recent.clear();
        historyOffset = 0.f;
        redraw();
        break;
    case ACT_HIST_CLOSE:
        closeHistory();
        break;
    case ACT_SHIELD_LEVEL:
        settingsState.adblockLevel = std::clamp(i, 0, 2);
        blocking = settingsState.adblockLevel > 0;
        sendSetting(L"adblock_level=" + std::to_wstring(settingsState.adblockLevel));
        redraw();
        break;
    case ACT_SHIELD_COSMETIC:
        settingsState.cosmeticFilter = !settingsState.cosmeticFilter;
        sendSetting(wstring(L"cosmetic_filter=") + (settingsState.cosmeticFilter ? L"true" : L"false"));
        redraw();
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
            openPeek(tabs[i].url, tabs[i].name);
        break;
    case ACT_CTX_ITEM: {
        if (i >= 0 && i < int(contextItems.size())) {
            auto item = contextItems[i];
            closeContextMenu();
            if (item.action == ACT_TAB_MOVE_FOLDER) {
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
        redraw();
        break;
    case ACT_SET_CLOSE:
        palette(0);
        break;
    case ACT_SET_COMPACT:
        settingsState.compactTabs = !settingsState.compactTabs;
        sendSetting(wstring(L"compact_tabs=") + (settingsState.compactTabs ? L"true" : L"false"));
        redraw();
        break;
    case ACT_SET_AUTOREVEAL:
        settingsState.sidebarAutoReveal = !settingsState.sidebarAutoReveal;
        sendSetting(wstring(L"sidebar_auto_reveal=") + (settingsState.sidebarAutoReveal ? L"true" : L"false"));
        redraw();
        break;
    case ACT_SET_REDUCED:
        settingsState.reducedMotion = !settingsState.reducedMotion;
        sendSetting(wstring(L"reduced_motion=") + (settingsState.reducedMotion ? L"true" : L"false"));
        redraw();
        break;
    case ACT_SET_COMPACT_FLOAT:
        settingsState.compactFloatUrl = !settingsState.compactFloatUrl;
        sendSetting(wstring(L"compact_float_url=") + (settingsState.compactFloatUrl ? L"true" : L"false"));
        layoutPanelOnly();
        redraw();
        break;
    case ACT_SET_SPACE_ICON:
        if (space >= 0 && space < int(spaces.size()))
            spaces[space].icon = std::clamp(i, 0, 8);
        enqueue(Event(43, U(std::clamp(i, 0, 8))));
        redraw();
        break;
    case ACT_SET_ADBLOCK:
        settingsState.adblockLevel = std::clamp(i, 0, 2);
        blocking = settingsState.adblockLevel > 0;
        sendSetting(L"adblock_level=" + std::to_wstring(settingsState.adblockLevel));
        redraw();
        break;
    case ACT_SET_COSMETIC:
        settingsState.cosmeticFilter = !settingsState.cosmeticFilter;
        sendSetting(wstring(L"cosmetic_filter=") + (settingsState.cosmeticFilter ? L"true" : L"false"));
        redraw();
        break;
    case ACT_SET_ALLOW_CUR:
        if (current())
            enqueue(Event(38, 0, tabs[selected].host));
        redraw();
        break;
    case ACT_SET_ALLOW_DEL:
        if (i >= 0 && i < int(settingsState.allowlist.size()))
            enqueue(Event(38, 0, settingsState.allowlist[i]));
        redraw();
        break;
    case ACT_SET_HIBERNATE_NOW:
        palette(0);
        enqueue(Event(paused ? 16 : 15));
        break;
    case ACT_SET_ENGINE:
        settingsState.searchEngine = std::clamp(i, 0, 3);
        sendSetting(L"search_engine=" + std::to_wstring(settingsState.searchEngine));
        redraw();
        break;
    case ACT_SET_EXPORT: {
        wstring path;
        if (promptSaveSyncFile(path))
            enqueue(Event(41, 0, path));
        break;
    }
    case ACT_SET_IMPORT: {
        wstring path;
        if (promptOpenSyncFile(path))
            enqueue(Event(42, 0, path));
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
    default:
        enqueue(Event(a, i));
    }
}

static void pokeCaret() {
    caretEpoch = nowSec();
    caretOn = true;
    invalidateModalHeader();
    if (mode && mode != 91)
        kickAnim();
}

static void updateDragTarget(float yDip) {
    dragDropTo = std::clamp(dragFromIdx, 0, std::max(0, int(tabs.size()) - 1));
    dragDropPinned = false;
    dragDropFolder = 0;
    dragInsertY = -1.f;
    // Check if hovering directly over a custom folder header.
    for (const auto &fs : lastFolderSlots) {
        if (yDip >= fs.y && yDip <= fs.y + 30.f) {
            dragDropPinned = true;
            dragDropFolder = fs.folderId;
            dragDropTo = 0;
            dragInsertY = fs.y + 30.f;
            return;
        }
    }
    // Check closest tab slot.
    float bestDist = 1e9f;
    for (const auto &sl : lastTabSlots) {
        float mid = sl.y + sl.h * 0.5f;
        float d = std::abs(yDip - mid);
        if (d < bestDist) {
            bestDist = d;
            bool after = yDip >= mid;
            dragDropPinned = sl.pinned;
            dragDropFolder = sl.folderId;
            dragDropTo = sl.tabIdx + (after ? 1 : 0);
            dragInsertY = after ? (sl.y + sl.h + 2.f) : (sl.y - 2.f);
        }
    }
    if (lastRootPinnedY >= 0.f && yDip >= lastRootPinnedY && yDip < lastRootPinnedY + 26.f) {
        dragDropPinned = true;
        dragDropFolder = 0;
        dragDropTo = 0;
        dragInsertY = lastRootPinnedY + 24.f;
    }
    dragDropTo = std::clamp(dragDropTo, 0, std::max(0, int(tabs.size()) - 1));
}

static LRESULT CALLBACK editProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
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
            pokeCaret();
            return 0;
        }
        auto res = DefSubclassProc(h, m, w, l);
        pokeCaret();
        return res;
    }
    if (m == WM_CHAR && (w == 13 || w == 27 || w == 1))
        return 0;
    if (m == WM_KEYUP || m == WM_CHAR || m == WM_LBUTTONDOWN || m == WM_LBUTTONUP || m == WM_SETFOCUS ||
        m == WM_KILLFOCUS || m == WM_PASTE || m == WM_CUT || (m == WM_MOUSEMOVE && (w & MK_LBUTTON))) {
        auto res = DefSubclassProc(h, m, w, l);
        pokeCaret();
        return res;
    }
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
        if (!mode && atPoint(p.x, p.y) < 0 && !draggingSplit &&
            (p.x < px(side) || p.y < px(8) || p.y >= px(height - 8)))
            return HTCAPTION;
        return HTCLIENT;
    }
    case WM_ERASEBKGND:
        return 1;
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
        if (HWND(l) == edit && HIWORD(w) == EN_CHANGE && mode && mode != 91) {
            choice = 0;
            suggestions();
            pokeCaret();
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
        return 0;
    }
    case WM_TIMER:
        if (w == TIMER_ANIM) {
            tickAnim();
            return 0;
        }
        KillTimer(h, w);
        if (w == TIMER_SAVE || w == TIMER_SLEEP)
            enqueue(Event(w));
        if (w == TIMER_BLUR) {
            pendingBlur = false;
            updateView();
            redraw();
        }
        if (w == TIMER_AUTOREVEAL_HIDE) {
            autoRevealTimerArmed = false;
            if (!sidebar && autoRevealing && mx > px(activeSidebarWidth())) {
                autoRevealing = false;
                layout();
            }
        }
        if (w == TIMER_FIND_DEBOUNCE && findOpen) {
            runFind(true, true);
        }
        return 0;
    case WM_LUMEN_LAN_IMPORT: {
        auto path = lan::getImportPath();
        if (!path.empty())
            enqueue(Event(42, 0, path));
        return 0;
    }
    case WM_CLOSE:
        enqueue(Event(0));
        return 0;
    case WM_MOUSELEAVE:
        mx = my = hover = -1;
        if (!sidebar && autoRevealing && settingsState.sidebarAutoReveal && !autoRevealTimerArmed) {
            autoRevealTimerArmed = true;
            SetTimer(h, TIMER_AUTOREVEAL_HIDE, 260, nullptr);
        }
        if (effectiveAnim() && !mode)
            kickAnim();
        else
            redraw();
        return 0;
    case WM_MOUSEMOVE: {
        mx = GET_X_LPARAM(l);
        my = GET_Y_LPARAM(l);
        if (activeSlider >= 0) {
            updateSliderAt(activeSlider, mx);
            return 0;
        }
        if (draggingSplit) {
            float avail = std::max(100.f, width - side - 8.f);
            int ratio = std::clamp(int(std::round(((mx / dpi) - side) / avail * 100.f)), 25, 75);
            if (ratio != splitRatio) {
                splitRatio = ratio;
                layoutPanelOnly();
                redraw();
            }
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
            updateDragTarget(my / dpi);
            redraw();
            return 0;
        }
        // Sidebar auto-reveal edge detection!
        if (!mode && !sidebar && settingsState.sidebarAutoReveal && flagAutoReveal) {
            if (!autoRevealing && mx <= px(8.f)) {
                autoRevealing = true;
                KillTimer(h, TIMER_AUTOREVEAL_HIDE);
                autoRevealTimerArmed = false;
                layout();
            } else if (autoRevealing) {
                if (mx <= px(activeSidebarWidth())) {
                    KillTimer(h, TIMER_AUTOREVEAL_HIDE);
                    autoRevealTimerArmed = false;
                } else if (!autoRevealTimerArmed) {
                    autoRevealTimerArmed = true;
                    SetTimer(h, TIMER_AUTOREVEAL_HIDE, 260, nullptr);
                }
            }
        }
        TRACKMOUSEEVENT track = {sizeof(track), TME_LEAVE, h, 0};
        TrackMouseEvent(&track);
        int i = atPoint(mx, my);
        bool onDivider = splitActive() && !mode && std::abs(mx / dpi - splitDividerX) <= 5.f;
        SetCursor(LoadCursorW(nullptr, onDivider ? IDC_SIZEWE : i >= 0 ? IDC_HAND : IDC_ARROW));
        if (i != hover) {
            hover = i;
            if (mode == 91) {
                redraw();
            } else if (mode) {
                if (i >= 0 && hits[i].action == 80)
                    selectChoice(hits[i].index);
            } else {
                RECT r{0, 0, px(side) + 2, px(height)};
                InvalidateRect(h, &r, FALSE);
                if (effectiveAnim())
                    kickAnim();
            }
        }
        return 0;
    }
    case WM_NCMOUSEMOVE:
        if (hover >= 0) {
            hover = mx = my = -1;
            if (effectiveAnim())
                kickAnim();
            else
                redraw();
        }
        break;
    case WM_MOUSEWHEEL:
        if (historyOpen) {
            historyOffset = std::clamp(historyOffset - GET_WHEEL_DELTA_WPARAM(w) * 0.45f, 0.f, historyLimit);
            redraw();
        } else if (!mode && side > 160.f) {
            offset = std::clamp(offset - GET_WHEEL_DELTA_WPARAM(w) * .65f, 0.f, limit);
            tabPillValid = false;
            redraw();
        }
        return 0;
    case WM_MOUSEHWHEEL:
        if (!mode && !historyOpen && mx < px(side) && spaces.size() > 1) {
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
    case WM_LBUTTONUP:
        if (activeSlider >= 0) {
            int s = activeSlider;
            activeSlider = -1;
            ReleaseCapture();
            commitSlider(s);
            return 0;
        }
        if (draggingSplit) {
            draggingSplit = false;
            ReleaseCapture();
            enqueue(Event(36, U(std::clamp(splitRatio, 25, 75))));
            return 0;
        }
        if (draggingTab) {
            int from = dragFromIdx;
            int to = dragDropTo;
            bool pin = dragDropPinned;
            U fid = dragDropFolder;
            draggingTab = false;
            dragPending = false;
            dragFromIdx = -1;
            dragInsertY = -1.f;
            ReleaseCapture();
            if (from >= 0 && from < int(tabs.size())) {
                wstring payload =
                    std::to_wstring(to) + L"," + (pin ? L"1" : L"0") + L"," + std::to_wstring(fid);
                enqueue(Event(28, U(from), payload));
            }
            redraw();
            return 0;
        }
        dragPending = false;
        dragFromIdx = -1;
        return 0;
    case WM_LBUTTONDOWN: {
        int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
        mx = x;
        my = y;
        // Split divider drag check.
        if (splitActive() && !mode && std::abs(x / dpi - splitDividerX) <= 6.f &&
            y / dpi > (findOpen ? 72.f : 32.f)) {
            draggingSplit = true;
            SetCapture(h);
            return 0;
        }
        int i = atPoint(x, y);
        if (i < 0) {
            if (contextOpen) {
                closeContextMenu();
                return 0;
            }
            if (shieldOpen || downloadsOpen) {
                shieldOpen = downloadsOpen = false;
                redraw();
                return 0;
            }
            if (historyOpen && !historyRect.Contains(x / dpi, y / dpi)) {
                closeHistory();
                return 0;
            }
            if (mode == 91 && !settingsRect.Contains(x / dpi, y / dpi))
                palette(0);
            else if (mode && mode != 91 && !modal.Contains(x / dpi, y / dpi))
                palette(0);
            return 0;
        }
        auto item = hits[i];
        if (item.action == 1 && !mode && !contextOpen && !shieldOpen) {
            // Prepare potential drag-and-drop; if mouse moves <= 6px, LBUTTONUP/here fires normal select!
            dragPending = true;
            dragFromIdx = item.index;
            dragStartX = x;
            dragStartY = y;
        }
        click(item.action, item.index);
        return 0;
    }
    case WM_RBUTTONUP:
    case WM_MBUTTONUP: {
        int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
        int i = atPoint(x, y);
        if (i < 0) {
            if (contextOpen)
                closeContextMenu();
            return 0;
        }
        auto item = hits[i];
        if (item.action == 1) {
            if (m == WM_RBUTTONUP && GetKeyState(VK_SHIFT) < 0)
                openTabContextMenu(item.index, x / dpi, y / dpi);
            else
                click(m == WM_RBUTTONUP ? 5 : 2, item.index); // Preserves smoke.py right-click to pin!
        } else if (item.action == 26 && m == WM_RBUTTONUP) {
            for (int fi = 0; fi < int(folders.size()); fi++) {
                if (int(folders[fi].id) == item.index) {
                    openFolderContextMenu(fi, x / dpi, y / dpi);
                    break;
                }
            }
        } else if (item.action == 4 && m == WM_RBUTTONUP) {
            click(20, item.index);
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (w == VK_ESCAPE) {
            if (closeTopOverlay())
                return 0;
            if (mode == 91) {
                palette(0);
                return 0;
            }
        }
        break;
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
    QueryPerformanceFrequency(&qpcFreq);
    updateAnimPref();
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
    if (!gpu.init(win, w, h, dpi))
        return false;
    panel = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 0, 0, win,
                            nullptr, instance, nullptr);
    splitPanel = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 0, 0,
                                 win, nullptr, instance, nullptr);
    peekPanel = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 0, 0,
                                win, nullptr, instance, nullptr);
    edit = CreateWindowExW(WS_EX_LAYERED, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, win, nullptr,
                           instance, nullptr);
    SetLayeredWindowAttributes(edit, 0, 0, LWA_ALPHA);
    fonts();
    SendMessageW(edit, EM_SETLIMITTEXT, 8192, 0);
    SetWindowSubclass(edit, editProc, 1, 0);
    layout();
    return true;
}

extern "C" void lumen_begin(U w, U i, U flags) {
    int nextSpace = int(w);
    if (space != nextSpace) {
        prevColorSpace = space;
        space = nextSpace;
        spaceBlend = effectiveAnim() && IsWindowVisible(win) ? 0.f : 1.f;
        offset = 0.f;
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
    flagCompact = (flags & FLAG_COMPACT) != 0;
    flagReducedMotion = (flags & FLAG_REDUCED_MOTION) != 0;
    flagAutoReveal = (flags & FLAG_AUTO_REVEAL) != 0;
    bool nextPaused = (flags & FLAG_PAUSED) != 0;
    if (nextPaused != paused) {
        paused = nextPaused;
        syncMemoryTarget();
        if (paused)
            kickAnim();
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

extern "C" void lumen_row(U k, Bytes name, size_t n, Bytes url, size_t m) {
    std::string nameUtf8(reinterpret_cast<const char *>(name), n);
    std::string urlUtf8(reinterpret_cast<const char *>(url), m);
    if (k == 3) {
        // Space: name = space.name, url = "${space.accent},${space.icon}"
        vector<std::string> parts;
        splitComma(urlUtf8, parts);
        U acc = 0, ico = 0;
        if (!parts.empty()) {
            size_t p = 0;
            parseU64(parts[0], p, acc);
        }
        if (parts.size() > 1) {
            size_t p = 0;
            parseU64(parts[1], p, ico);
        }
        spaces.push_back({wide(name, n), L"", L"", false, 0, 0, int(acc % 9), int(ico % 9)});
        return;
    }
    if (k == 41) {
        // Folder: name = folder.name, url = "${folder.id},${folded_0_or_1}"
        vector<std::string> parts;
        splitComma(urlUtf8, parts);
        U fid = 0, fold = 0;
        if (!parts.empty()) {
            size_t p = 0;
            parseU64(parts[0], p, fid);
        }
        if (parts.size() > 1) {
            size_t p = 0;
            parseU64(parts[1], p, fold);
        }
        folders.push_back({fid, wide(name, n), fold != 0});
        return;
    }
    if (k == 44) {
        // Tab meta emitted immediately after each kind 1/5 tab row.
        if (lastTabRowAdded >= 0 && lastTabRowAdded < int(tabs.size())) {
            size_t p1 = 0, p2 = 0;
            U tid = 0, fid = 0;
            parseU64(nameUtf8, p1, tid);
            parseU64(urlUtf8, p2, fid);
            tabs[lastTabRowAdded].id = tid;
            tabs[lastTabRowAdded].folderId = fid;
        }
        return;
    }
    if (k == 42) {
        // Session meta: name = "${split_tab},${split_ratio},${closed.len()}", url = "${cosmetic_filter_0_or_1}"
        vector<std::string> parts;
        splitComma(nameUtf8, parts);
        if (!parts.empty()) {
            size_t p = 0;
            parseU64(parts[0], p, splitTabId);
        }
        if (parts.size() > 1) {
            size_t p = 0;
            U r = 50;
            if (parseU64(parts[1], p, r))
                splitRatio = std::clamp(int(r), 25, 75);
        }
        if (parts.size() > 2) {
            size_t p = 0;
            U cc = 0;
            if (parseU64(parts[2], p, cc))
                closedCount = int(cc);
        }
        cosmeticMeta = (!urlUtf8.empty() && urlUtf8[0] != '0');
        return;
    }
    if (k == 43) {
        // Split tab target: name = "${scroll}", url = split_page.url
        size_t p = 0;
        splitScrollY = 0;
        parseU64(nameUtf8, p, splitScrollY);
        splitUrl = wide(url, m);
        return;
    }
    if (k == 45) {
        // Settings JSON.
        parseSettingsJson(urlUtf8);
        return;
    }
    auto &list = k == 4 ? favs : k == 17 ? recent : tabs;
    auto u = wide(url, m);
    auto host = clean(u);
    auto title = wide(name, n);
    if (title.empty() || title == u)
        title = host;
    if (k == 30 && current()) {
        auto old = tabs[selected];
        tabs[selected] = {std::move(title), std::move(u), std::move(host), old.pinned, old.id, old.folderId,
                          old.accent, old.icon};
    } else {
        list.push_back({std::move(title), std::move(u), std::move(host), k == 5, 0, 0, 0, 0});
        if (k == 1 || k == 5)
            lastTabRowAdded = int(tabs.size()) - 1;
    }
}

extern "C" void lumen_present() {
    SetWindowTextW(win, current() ? (tabs[selected].name + L" · Lumen").c_str() : L"Lumen");
    if (splitActive())
        targetSplitView();
    else
        releaseSplitView();
    lan::refreshExportIfRunning();
    bool showSide = sidebar || (autoRevealing && settingsState.sidebarAutoReveal);
    float targetSide = showSide ? activeSidebarWidth() : SIDE_MIN;
    if (!IsWindowVisible(win)) {
        sideSpring.snap(targetSide);
        side = targetSide;
        layout();
        ShowWindow(win, SW_SHOWNORMAL);
    } else if (std::abs(sideSpring.target - targetSide) > 0.5f || splitActive() != (lastSplitW != -1)) {
        layout();
    } else {
        if (mode)
            suggestions();
        updateView();
        redraw();
    }
}

extern "C" void lumen_control(U code) {
    if (code == TIMER_SAVE)
        SetTimer(win, TIMER_SAVE, 650, nullptr);
    else if (code == 48)
        openHistory();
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
            UINT k = UINT(msg.wParam);
            if (k == 'F') {
                if (mode)
                    palette(0);
                openFind();
                return;
            }
            if (k == 'Y') {
                openHistory();
                return;
            }
            if (k == VK_OEM_PLUS || k == VK_OEM_MINUS || k == '0') {
                int nextPct = k == '0'           ? 100
                              : k == VK_OEM_PLUS ? std::min(200, currentZoomPct + 10)
                                                 : std::max(50, currentZoomPct - 10);
                applyZoomForActive(nextPct);
                if (current())
                    enqueue(Event(46, U(nextPct == 100 ? 0 : nextPct), tabs[selected].host));
                return;
            }
            if (k == VK_OEM_COMMA) {
                palette(91);
                return;
            }
            if (k == 'P' && GetKeyState(VK_SHIFT) < 0) {
                palette(90);
                return;
            }
            if (mode)
                palette(0);
            keyEvent(k);
            return;
        }
        if (!mode && msg.wParam == VK_F5) {
            nav(22);
            return;
        }
        if (!mode && msg.wParam == VK_ESCAPE) {
            if (closeTopOverlay())
                return;
            if (web) {
                web->Stop();
                return;
            }
        }
    }
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
}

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
    SetTimer(win, TIMER_SCROLL_GUARD, 180, nullptr);
    while (!result->ready && GetTickCount64() < deadline)
        pump();
    KillTimer(win, TIMER_SCROLL_GUARD);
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
    KillTimer(win, TIMER_ANIM);
    KillTimer(win, TIMER_AUTOREVEAL_HIDE);
    KillTimer(win, TIMER_FIND_DEBOUNCE);
    animActive = false;
    owner = 0;
    lan::stop();
    downloads::releaseAll();
    releaseSplitView();
    closePeek();
    releaseView();
    env.Reset();
    wallData.reset();
    previewData.reset();
    releaseFaviconCache();
    releaseDrawCache();
    gpu.shutdown();
    DestroyWindow(win);
    if (editFont)
        DeleteObject(editFont);
    if (findFont)
        DeleteObject(findFont);
    if (historyFont)
        DeleteObject(historyFont);
    CoUninitialize();
    CloseHandle(lockFile);
}
