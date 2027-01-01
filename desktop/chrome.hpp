#pragma once
#include "settings_ui.hpp"
#include "welcome.hpp"

// Extra native chrome action IDs (150..199 range).
constexpr int ACT_SHIELD_TOGGLE = 150;
constexpr int ACT_SHIELD_LEVEL = 151;
constexpr int ACT_SHIELD_COSMETIC = 152;
constexpr int ACT_SHIELD_ALLOW = 153;
constexpr int ACT_FIND_PREV = 154;
constexpr int ACT_FIND_NEXT = 155;
constexpr int ACT_FIND_CLOSE = 156;
constexpr int ACT_PEEK_EXPAND = 157;
constexpr int ACT_PEEK_CLOSE = 158;
constexpr int ACT_SPLIT_CLOSE = 159;
constexpr int ACT_OPEN_FIND = 160;
constexpr int ACT_FOLDER_MENU = 161;
constexpr int ACT_NEW_WINDOW = 162;
constexpr int ACT_SPLIT_SWAP = 163;
constexpr int ACT_SPLIT_SNAP_TOGGLE = 164;
constexpr int ACT_SPLIT_SNAP_PRESET = 165;
constexpr int ACT_CTX_ITEM = 170;
constexpr int ACT_OPEN_SETTINGS = 171;
constexpr int ACT_OPEN_NEW_FOLDER = 172;
constexpr int ACT_OPEN_RENAME_FOLDER = 173;
constexpr int ACT_TAB_PEEK = 174;
constexpr int ACT_TAB_MOVE_FOLDER = 175;
constexpr int ACT_PRINT = 176;
constexpr int ACT_SHIELD_NIGHT = 177;
constexpr int ACT_DL_TOGGLE = 178;
constexpr int ACT_DL_OPEN = 179;
constexpr int ACT_DL_FOLDER = 180;
constexpr int ACT_DL_CANCEL = 181;
constexpr int ACT_DL_CLEAR = 182;
constexpr int ACT_DL_PAUSE = 305;
constexpr int ACT_TAB_MUTE = 183;
constexpr int ACT_TAB_DUP = 184;
constexpr int ACT_TAB_COPY_URL = 185;
constexpr int ACT_TAB_MOVE_SPACE = 186;
constexpr int ACT_ZOOM_RESET = 187;
constexpr int ACT_CLEAR_TABS = 188;
constexpr int ACT_TAB_FAVORITE = 189;
constexpr int ACT_REPLACE_FAVORITE = 190;
static bool savedFavorite(const Page &p) {
    return !p.favorite.empty() || std::any_of(ui->favs.begin(), ui->favs.end(), [&](auto &f) { return f.url == p.url; });
}

constexpr int ACT_HIST_OPEN_ROW = 191;
constexpr int ACT_HIST_DEL_ROW = 192;
constexpr int ACT_HIST_CLEAR_ALL = 193;
constexpr int ACT_OPEN_HISTORY = 194;
constexpr int ACT_SPACE_CTX = 195;
constexpr int ACT_SPACE_RENAME = 196;
constexpr int ACT_SPACE_CUSTOMIZE = 197;
constexpr int ACT_SPACE_DELETE = 198;
constexpr int ACT_NONE = 199; // swallows clicks on the blank parts of a popover

static RectF modalRect() {
    return ui->modalVisualMode == MODE_HISTORY ? ui->historyRect : ui->modal;
}
// Glides the highlight to a row of the command bar or History.
static void selectChoice(int i) {
    if (i == ui->choice)
        return;
    ui->choice = i;
    ui->rowSpring.target = float(i);
    if (effectiveAnim())
        kickAnim();
    else
        ui->rowSpring.snap(float(i));
    redraw();
}
// A WebView2 child is not part of the D2D backdrop. Sample its colors once
// when a menu opens, so the blur continues across the edge of the sidebar.
static void captureMenuBackground() {
    U token = ++ui->menuCapture;
    ui->menuBackground.Reset();
    if (!isTransparentEnabled() || activeBlurSigma() < .5f || !ui->web || !IsWindowVisible(ui->panel))
        return;
    ComPtr<IStream> stream;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)))
        return;
    ui->web->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_JPEG, stream.Get(),
        routed<ICoreWebView2CapturePreviewCompletedHandler>(
            [token, view = ui->epoch, stream](HRESULT hr) -> HRESULT {
                if (FAILED(hr) || token != ui->menuCapture || view != ui->epoch ||
                    !(ui->contextOpen || ui->downloadsOpen))
                    return S_OK;
                RawImage sample;
                if (decodeStreamPBGRA(ui->gpu.wicFactory(), stream.Get(), 80, 48, true,
                                      sample.w, sample.h, sample.pixels)) {
                    ui->gpu.uploadBitmap(nullptr, sample.w, sample.h, sample.pixels.data(), ui->menuBackground);
                    redraw();
                }
                return S_OK;
            }).Get());
}

static void showPopover(bool &flag) {
    flag = true;
    if (ui->contextOpen || ui->downloadsOpen)
        captureMenuBackground();
    if (effectiveAnim()) {
        ui->popSpring.pos = ui->popSpring.vel = 0.f;
        ui->popSpring.target = 1.f;
        kickAnim();
    } else {
        ui->popSpring.snap(1.f);
    }
    redraw();
}
static void closeContextMenu() {
    if (!ui->contextOpen)
        return;
    ui->contextOpen = false;
    ui->contextItems.clear();
    ui->contextParents.clear();
    if (GetCapture() == ui->win)
        ReleaseCapture();
    if (ui->menuDeferral) {
        auto done = std::move(ui->menuDeferral);
        ui->menuRequest.Reset();
        done->Complete();
    }
    redraw();
}
static void openContextMenu(float x, float y, vector<ContextItem> items) {
    if (items.empty())
        return;
    float menuW = std::min(258.f, std::max(160.f, ui->width - 16.f));
    ui->menuFirst = 0;
    ui->menuFocus = -1;
    const float top = isHorizontal() && !ui->menuRequest ? HORIZ_BAR_H + 6.f : 8.f;
    ui->menuRows = std::clamp(int((ui->height - top - 24.f) / 33.f), 1, int(items.size()));
    float menuH = 12.f + ui->menuRows * 33.f;
    float mx0 = std::clamp(x, 8.f, std::max(8.f, ui->width - menuW - 8.f));
    float my0 = std::clamp(y, top, std::max(top, ui->height - menuH - 12.f));
    if (ui->menuRequest) {
        menuW = std::min(288.f, ui->width - 16.f);
        mx0 = std::clamp(x, 8.f, std::max(8.f, ui->width - menuW - 8.f));
        my0 = std::clamp(y, 8.f, std::max(8.f, ui->height - menuH - 8.f));
    }
    ui->contextRect = {mx0, my0, menuW, menuH};
    ui->contextItems = std::move(items);
    ui->shieldOpen = ui->downloadsOpen = false;
    showPopover(ui->contextOpen);
    SetCapture(ui->win);
}
static void openSpaceContextMenu(int spaceIdx, float x, float y) {
    if (spaceIdx < 0 || spaceIdx >= int(ui->spaces.size()))
        return;
    vector<ContextItem> items;
    if (isHorizontal()) {
        for (int i = 0; i < int(ui->spaces.size()); i++) {
            wstring lbl = (i == ui->space ? L"• " : L"   ") + ui->spaces[i].name;
            items.push_back({3, i, lbl, L"", spaceIconGlyph(spaceIconIndex(i)), false});
        }
    }
    items.push_back({ACT_NEW_WINDOW, 0, T(L"New window"), L"Ctrl N", L"\uE78B"});
    if (ui->spaces.size() < 9)
        items.push_back({7, 0, T(L"New Space"), L"", L"\uE710", false});
    items.push_back({ACT_SPACE_RENAME, spaceIdx, T(L"Rename Space"), L"", L"\uE70F", false});
    items.push_back({ACT_SPACE_CUSTOMIZE, spaceIdx, T(L"Customize Icon / Theme"), L"", L"\uE790", false});
    if (ui->ungroupPinned && spaceIdx == ui->space) {
        items.push_back({ACT_OPEN_NEW_FOLDER, 0, L"New Folder", L"", L"\uE8F4"});
        items.push_back({57, 0, L"Restore default folder", L"", L"\uE8A7"});
    }
    if (ui->spaces.size() > 1)
        items.push_back({ACT_SPACE_DELETE, spaceIdx, T(L"Delete Space"), L"", L"\uE74D", true});
    openContextMenu(x, y, std::move(items));
}
// How well a command matches what was typed: prefix, word start, anywhere, description. -1 = no match.
static int matchRank(const wstring &title, const wstring &detail, const wstring &q) {
    if (q.empty())
        return 0;
    const wchar_t *at = StrStrIW(title.c_str(), q.c_str());
    if (at == title.c_str())
        return 0;
    if (at)
        return at[-1] == L' ' ? 1 : 2;
    return StrStrIW(detail.c_str(), q.c_str()) ? 3 : -1;
}
static void filterHistory(const wstring &q) {
    ui->filteredHistoryIndices.clear();
    for (int i = int(ui->recent.size()) - 1; i >= 0; i--)
        if (matchRank(ui->recent[i].name, ui->recent[i].url, q) >= 0)
            ui->filteredHistoryIndices.push_back(i);
}
static void suggestions() {
    auto q = fieldText(ui->edit);
    if (ui->mode == MODE_HISTORY) {
        float mw = std::min(ui->width - 64.f, 580.f), mh = std::min(ui->height - 80.f, 470.f);
        ui->historyRect = {(ui->width - mw) * 0.5f, (ui->height - mh) * 0.5f, mw, mh};
        filterHistory(q);
        ui->choice = std::clamp(ui->choice, 0, std::max(0, int(ui->filteredHistoryIndices.size()) - 1));
        ui->rowSpring.snap(float(ui->choice));
        redraw();
        return;
    }
    ui->rows.clear();
    const bool actions = ui->mode == MODE_ACTIONS;
    const wstring eng = searchEngineName(ui->settingsState.searchEngine);
    auto put = [&](int code, int i, wstring title, wstring desc, const wchar_t *icon, int rank = 0) {
        ui->rows.push_back({code, i, std::move(title), std::move(desc), L"", icon, rank});
    };
    auto add = [&](int code, int i, wstring title, wstring desc, const wchar_t *icon, const wstring &host = L"") {
        int rank = matchRank(title, desc, q);
        if (rank >= 0 && (actions || ui->rows.size() < 7))
            ui->rows.push_back({code, i, std::move(title), std::move(desc), host, icon, rank});
    };
    if (ui->mode == 19) {
        put(19, 0, q.empty() ? L"Name this space" : q, L"Rename space", L"\uE70F");
    } else if (ui->mode == 92) {
        put(24, 0, q.empty() ? L"New folder name" : q, L"Create pinned folder", L"\uE8F4");
    } else if (ui->mode == 93) {
        put(25, int(ui->renameFolderId), q.empty() ? L"Rename folder" : q, L"Update folder name", L"\uE8AC");
    } else {
        if (!q.empty() && !actions)
            put(ui->mode, 0, q, L"Search " + eng + L" or go to address", L"\uE721");
        if (ui->closedCount > 0 && ui->mode != 11)
            add(23, 0, L"Reopen closed tab (" + std::to_wstring(ui->closedCount) + L")", L"Ctrl + Shift + T", L"\uE7A7");
        if (!actions) {
            for (int i = 0; i < int(ui->tabs.size()) && ui->rows.size() < 7; i++)
                add(1, i, ui->tabs[i].name, L"Switch to tab  ·  " + ui->tabs[i].host, nullptr, ui->tabs[i].host);
            for (int i = int(ui->recent.size()) - 1; i >= 0 && ui->rows.size() < 7; i--) {
                auto &p = ui->recent[i];
                if (std::none_of(ui->tabs.begin(), ui->tabs.end(), [&](auto &v) { return p.url == v.url; }))
                    add(17, i, p.name, p.host + L"  ·  Recent", nullptr, p.host);
            }
            int count = 0;
            for (int i : {5, 2, 3, 4, 0, 1, 6, 7})
                if (i < int(ui->favs.size())) {
                    if (q.empty() && !ui->tabs.empty() && count >= 2)
                        break;
                    auto &p = ui->favs[i];
                    if (std::none_of(ui->rows.begin(), ui->rows.end(), [&](auto &v) { return p.name == v.name; })) {
                        add(4, i, p.name, p.host, nullptr, p.host);
                        ++count;
                    }
                }
        }
        if (current()) {
            add(ui->paused ? 16 : 15, 0, ui->paused ? L"Wake tab" : L"Hibernate tab", L"Ctrl + H", L"\uE708");
            bool saved = savedFavorite(ui->tabs[ui->selected]);
            if (allowed(ui->tabs[ui->selected].url) && (saved || ui->favs.size() < 8))
                add(8, 0, saved ? L"Remove favorite" : L"Add favorite", L"Ctrl + D", L"\uE734");
            if (actions || !q.empty()) {
                for (int i = 0; i < int(ui->tabs.size()); i++) {
                    if (i != ui->selected && (!splitActive() || ui->tabs[i].id == ui->splitTabId)) {
                        add(35, i, splitActive() ? L"Close split view" : L"Split view · " + ui->tabs[i].name,
                            L"Two pages side by side", L"\uE740");
                        break;
                    }
                }
                add(ACT_TAB_PEEK, ui->selected, L"Open in Glance", L"Shift + click a link", L"\uE8A7");
            }
        }
        if (actions) {
            add(ACT_OPEN_SETTINGS, 0, T(L"Settings"), T(L"Ctrl + ,  ·  Appearance, privacy, performance, sync"), L"\uE713");
            add(ACT_OPEN_HISTORY, 0, L"History", L"Ctrl + Y", L"\uE81C");
            if (ui->web && !ui->paused) {
                add(ACT_OPEN_FIND, 0, L"Find on page", L"Ctrl + F", L"\uE721");
                add(ACT_PRINT, 0, L"Print page", L"Ctrl + P", L"\uE749");
            }
            add(9, 0, ui->blocking ? L"Disable content blocking" : L"Enable content blocking",
                std::to_wstring(ui->blockedCount) + L" requests blocked this session", L"\uEA18");
            add(12, 0, ui->sidebar ? L"Hide sidebar" : L"Show sidebar", L"Ctrl + S", isRightSidebar() ? L"\uE90D" : L"\uE90C");
            add(ACT_OPEN_NEW_FOLDER, 0, L"New pinned folder", L"Organize pinned tabs", L"\uE8F4");
            add(19, 0, L"Rename space", ui->spaces[ui->space].name, L"\uE70F");
            add(18, 0, L"Clear history", L"Forget every visited page", L"\uE74D");
        }
        for (int i = 0; i < int(ui->spaces.size()); i++)
            if (i != ui->space)
                add(3, i, T(L"Switch space · ") + ui->spaces[i].name, L"Ctrl + " + std::to_wstring(i + 1), L"\uE81E");
        if (ui->spaces.size() < 9)
            add(7, 0, L"Create space", L"New workspace", L"\uE710");
    }
    size_t cap = size_t(std::clamp(int((ui->height - 110.f) / 58.f), 1, ui->mode == 10 && q.empty() ? 6 : 7));
    if (actions && !q.empty()) {
        // Commands first; searching the web is the explicit last option.
        std::stable_sort(ui->rows.begin(), ui->rows.end(), [](auto &a, auto &b) { return a.rank < b.rank; });
        if (ui->rows.size() >= cap)
            ui->rows.resize(std::max<size_t>(1, cap - 1));
        if (ui->rows.size() < cap)
            put(10, 0, L"Search " + eng + L" for “" + q + L"”", L"Open the web results in a new tab", L"\uE721");
    } else if (ui->rows.size() > cap) {
        ui->rows.resize(cap);
    }
    ui->choice = std::clamp(ui->choice, 0, std::max(0, int(ui->rows.size()) - 1));
    ui->rowSpring.target = float(ui->choice);
    if (!effectiveAnim() || ui->rowSpring.pos > float(std::max(0, int(ui->rows.size()) - 1)))
        ui->rowSpring.snap(float(ui->choice));
    float w = std::min(ui->width - 54.f, 680.f), h = 72.f + 58.f * float(ui->rows.size());
    ui->modal = {(ui->width - w) * .5f, (ui->height - h) * .5f, w, h};
    redraw();
}
static void scrollHistoryTo(int row) {
    constexpr float rowH = 44.f;
    float view = ui->historyRect.Height - 108.f, top = float(row) * rowH;
    ui->historyScrollTarget = std::clamp(ui->historyScrollTarget, std::max(0.f, top + rowH - view), top);
    ui->historyScrollLastSec = nowSec();
    if (effectiveAnim())
        kickAnim();
    else
        ui->historyOffset = ui->historyScrollTarget;
}
static void finishModal() {
    ui->modalClosing = false;
    ui->modalSpring.snap(0.f);
    if (!ui->peekOpen)
        dropPreviews();
    resetModalShadow();
    ui->gpu.releaseBlurResources();
    ui->gpu.trim();
    updateView();
    restoreFocus();
}
// Opens, switches or (kind 0) closes the modal layer: command bar, History or Settings.
static void palette(int kind) {
    updateAnimPref();
    ui->shieldOpen = ui->downloadsOpen = false;
    closeContextMenu();
    const bool wasOpen = ui->mode != 0;
    if (!kind) {
        ui->mode = 0;
        ui->activeSlider = -1;
        ui->hover = -1;
        ui->pendingCaptures = 0;
        ++ui->blurToken;
        KillTimer(ui->win, TIMER_BLUR);
        if (wasOpen && effectiveAnim() && ui->modalSpring.pos > 0.04f) {
            ui->modalClosing = true;
            ui->modalSpring.stiffness = 680.f;
            ui->modalSpring.damping = 52.f;
            ui->modalSpring.target = 0.f;
            kickAnim();
            restoreFocus();
        } else if (!ui->modalClosing) {
            finishModal();
        }
        ShowWindow(ui->edit, SW_HIDE);
        redraw();
        return;
    }
    if (!wasOpen) {
        if (ui->findOpen)
            closeFind();
        blurPage();
        ui->rowSpring.snap(0.f);
        POINT pos;
        GetCursorPos(&pos);
        ScreenToClient(ui->win, &pos);
        ui->mx = pos.x;
        ui->my = pos.y;
    }
    ui->mode = ui->modalVisualMode = kind;
    ui->choice = 0;
    ui->hover = -1;
    ui->activeSlider = -1;
    ui->modalClosing = false;
    ui->kbFocus = {};
    ui->modalSpring.stiffness = 480.f;
    ui->modalSpring.damping = 38.f;
    if (effectiveAnim())
        ui->modalSpring.target = 1.f;
    else
        ui->modalSpring.snap(1.f);
    wstring initText;
    if (kind == 11 && current())
        initText = ui->tabs[ui->selected].url;
    else if (kind == 19 && ui->renameSpaceIdx >= 0 && ui->renameSpaceIdx < int(ui->spaces.size()))
        initText = ui->spaces[ui->renameSpaceIdx].name;
    else if (kind == 93)
        for (auto &f : ui->folders)
            if (f.id == ui->renameFolderId)
                initText = f.name;
    ui->historyOffset = ui->historyScrollTarget = ui->historyScrollBarAlpha = 0.f;
    SetWindowTextW(ui->edit, initText.c_str());
    ShowWindow(ui->edit, SW_SHOWNOACTIVATE);
    SetFocus(ui->edit);
    SendMessageW(ui->edit, EM_SETSEL, 0, -1);
    suggestions();
    updateView();
    if (effectiveAnim())
        kickAnim();
    redraw();
}
static void hit(RectF r, int a, int i = 0) { ui->hits.push_back({r, a, i}); }
static bool over(RectF r) { return !ui->mode && !ui->contextOpen && r.Contains(ui->mx / ui->dpi, ui->my / ui->dpi); }
static void button(ID2D1DeviceContext *ctx, float x, float y, const wchar_t *icon, int a,
                   bool enabled = true) {
    RectF r{x - 14.f, y - 14.f, 28.f, 28.f};
    if (enabled) {
        hit(r, a);
        if (over(r))
            box(ctx, r, 7.f, 0x22ffffff, 0x10ffffff);
    }
    glyph(ctx, icon, x, y, 14.5f, enabled ? 0xffdedde5 : 0xff706f7f);
}

// The text field on screen. The EDIT behind it is invisible and only handles input, IME and the clipboard.

static ComPtr<IDWriteTextLayout> fieldLayout(const wstring &text, float size) {
    ComPtr<IDWriteTextLayout> layout;
    if (auto *fmt = ui->gpu.getFormat(0, size, false, false, false))
        ui->gpu.dwrite->CreateTextLayout(text.c_str(), UINT32(text.size()), fmt, 100000.f, 48.f, &layout);
    if (layout)
        layout->SetTrimming(nullptr, nullptr);
    return layout;
}
// Character index under a point given in DIPs.
static int fieldCharAt(float xDip) {
    auto text = fieldText(ui->field.hwnd);
    auto layout = fieldLayout(text, ui->field.size);
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS m{};
    if (!layout || FAILED(layout->HitTestPoint(xDip - ui->field.rect.X + ui->field.scroll, 24.f, &trailing, &inside, &m)))
        return 0;
    return std::min(int(text.size()), int(m.textPosition + (trailing ? m.length : 0)));
}
static void drawField(ID2D1DeviceContext *ctx, HWND h, const RectF &r, float size, const wstring &placeholder) {
    if (ui->field.hwnd != h)
        ui->field.scroll = 0.f;
    if (ui->field.hwnd != h || memcmp(&ui->field.rect, &r, sizeof(r)) != 0)
        SetWindowPos(h, HWND_TOP, px(r.X), px(r.Y), px(r.Width), px(r.Height), SWP_NOACTIVATE | SWP_NOREDRAW);
    ui->field.hwnd = h;
    ui->field.rect = r;
    ui->field.size = size;

    wstring text = fieldText(h);
    DWORD selA = 0, selB = 0;
    SendMessageW(h, EM_GETSEL, WPARAM(&selA), LPARAM(&selB));
    UINT32 len = UINT32(text.size()), a = std::min<UINT32>(selA, len), b = std::min<UINT32>(selB, len);
    auto layout = fieldLayout(text, size);
    auto xAt = [&](UINT32 pos) {
        float x = 0.f, y = 0.f;
        DWRITE_HIT_TEST_METRICS m{};
        if (layout && pos)
            layout->HitTestTextPosition(pos - 1, TRUE, &x, &y, &m);
        return x;
    };
    float xa = xAt(a), xb = a == b ? xa : xAt(b), view = r.Width - 6.f;
    float maxScroll = std::max(0.f, xAt(len) - view);
    if (a == 0 && b == len)
        ui->field.scroll = 0.f;
    else
        ui->field.scroll = std::clamp(ui->field.scroll, std::max(0.f, xb - view), std::max(0.f, xb));
    ui->field.scroll = std::min(ui->field.scroll, maxScroll);

    float mid = r.Y + r.Height * 0.5f, half = size * 0.68f, x0 = r.X - ui->field.scroll;
    ctx->PushAxisAlignedClip(r.toD2D(), D2D1_ANTIALIAS_MODE_ALIASED);
    if (b > a)
        box(ctx, {x0 + xa, mid - half, std::max(2.f, xb - xa), half * 2.f}, 4.f, 0x57c7b9ff);
    if (text.empty()) {
        label(ctx, placeholder, r, size, dim);
    } else if (layout && ui->gpu.solid) {
        ui->gpu.solid->SetColor(colorFromARGB(white));
        ctx->DrawTextLayout({x0, mid - 24.f}, layout.Get(), ui->gpu.solid.Get());
    }
    if (a == b && ui->caretOn && GetFocus() == h)
        box(ctx, {x0 + xb + 0.5f, mid - half * 0.85f, 1.6f, half * 1.7f}, 0.8f, white);
    ctx->PopAxisAlignedClip();
}

static void drawCommandBar(ID2D1DeviceContext *ctx) {
    const RectF m = ui->modal;
    drawModalSurface(ctx, m, 14.f);

    float x = m.X, y = m.Y;
    const int kind = ui->modalVisualMode;
    glyph(ctx, L"\uE721", x + 29.f, y + 31.f, 17.5f, muted);
    drawField(ctx, ui->edit, {x + 52.f, y + 14.f, std::max(10.f, m.Width - 140.f), 34.f}, 17.5f,
              kind == MODE_ACTIONS ? L"Search actions"
              : kind == 19         ? L"Space name"
              : kind == 92         ? L"New pinned folder name"
              : kind == 93         ? L"Rename pinned folder"
                                   : T(L"Search with ") + wstring(searchEngineName(ui->settingsState.searchEngine)) +
                                         T(L" or enter address"));
    RectF badge{m.GetRight() - 74.f, y + 18.f, 56.f, 25.f};
    box(ctx, badge, 6.f, 0x12ffffff, 0x1cffffff);
    label(ctx, kind == 10 ? L"Ctrl T" : kind == 11 ? L"Ctrl L" : L"Esc", badge, 11.5f, muted, false, true);
    line(ctx, x + 14.f, y + 60.f, m.GetRight() - 14.f, y + 60.f, 0x20ffffff);

    if (!ui->rows.empty()) {
        float at = std::clamp(ui->rowSpring.pos, 0.f, float(ui->rows.size() - 1));
        RectF selRect{x + 8.f, y + 66.f + 58.f * at, m.Width - 16.f, 55.f};
        box(ctx, selRect, 10.f, 0x1dffffff, 0x12ffffff);
        topSheen(ctx, selRect, 10.f, 0x14ffffff);
    }
    DWORD accCol = activeAccentColor();
    for (int i = 0; i < int(ui->rows.size()); i++) {
        auto &p = ui->rows[i];
        float top = y + 66.f + 58.f * float(i);
        hit({x + 8.f, top, m.Width - 16.f, 55.f}, 80, i);
        if (!p.host.empty())
            drawFaviconOrBrand(ctx, p.host, x + 32.f, top + 27.5f, 19.f);
        else
            glyph(ctx, p.icon ? p.icon : L"\uE774", x + 32.f, top + 27.5f, 17.f, accCol);
        label(ctx, p.name, {x + 57.f, top + 4.f, m.Width - 115.f, 24.f}, 14.5f, white, true);
        label(ctx, p.detail, {x + 57.f, top + 27.f, m.Width - 110.f, 22.f}, 13.f, muted);
        if (ui->choice == i)
            glyph(ctx, L"\uE751", m.GetRight() - 33.f, top + 28.f, 13.5f, muted);
    }
}

static void computeShieldPopRect() {
    if (isHorizontal())
        ui->shieldPopRect = {std::max(10.f, ui->width - 236.f), HORIZ_BAR_H + 6.f, 224.f, 232.f};
    else if (ui->side < 160.f) // opened from the floating address pill
        ui->shieldPopRect = {std::max(10.f, (ui->width - 224.f) * 0.5f), 42.f, 224.f, 232.f};
    else
        ui->shieldPopRect = {sidebarOriginX() + 10.f, 92.f, std::max(176.f, ui->side - 20.f), 232.f};
}

static void menuSurface(ID2D1DeviceContext *ctx, const RectF &r, int slot, float radius = 14.f) {
    // Layer low-opacity silhouettes for a soft contact shadow at any menu height.
    for (int i = 8; i > 0; --i) {
        const float spread = i * 1.5f;
        box(ctx, {r.X - spread, r.Y - spread + 4.f, r.Width + 2.f * spread, r.Height + 2.f * spread},
            radius + spread, scaleAlpha(0xff000000, .008f * (9 - i)));
    }
    const float tint = overlayOpacity();
    drawFrostedSurface(ctx, r, radius, slot, 0xff303032,
                       scaleAlpha(0xff343436, tint), scaleAlpha(0xff303032, tint),
                       overlayEdge(), 0x08ffffff);
}
static void drawShieldPopover(ID2D1DeviceContext *ctx) {
    DWORD accCol = activeAccentColor();
    RectF pop = ui->shieldPopRect;
    Fade fade(ctx, pop, ui->popSpring.pos, -8.f);
    hit(pop, ACT_NONE);
    menuSurface(ctx, pop, 1, 12.f);

    glyph(ctx, L"\uEA18", pop.X + 20.f, pop.Y + 21.f, 15.f,
          ui->settingsState.adblockLevel > 0 ? accCol : dim);
    label(ctx, L"Shields", {pop.X + 35.f, pop.Y + 8.f, 90.f, 24.f}, 13.5f, white, true);
    wstring cnt = std::to_wstring(ui->blockedCount) + L" blocked";
    label(ctx, cnt, {pop.GetRight() - 88.f, pop.Y + 9.f, 78.f, 22.f}, 11.f, accCol, true, true);

    static const wchar_t *lvls[3] = {L"Off", L"Standard", L"Strict"};
    const float sg = 3.f, sw = (pop.Width - 26.f - sg * 2.f) / 3.f;
    const RectF track{pop.X + 10.f, pop.Y + 40.f, pop.Width - 20.f, 30.f};
    const float at = glide(Ease::Segment, ACT_SHIELD_LEVEL, float(ui->settingsState.adblockLevel));
    box(ctx, track, 8.f, 0x10ffffff);
    box(ctx, {track.X + 3.f + at * (sw + sg), track.Y + 3.f, sw, 24.f}, 6.f, lerpColor(0x28ffffff, accCol, 0.30f));
    for (int i = 0; i < 3; i++) {
        RectF br{track.X + 3.f + float(i) * (sw + sg), track.Y + 3.f, sw, 24.f};
        hit(br, ACT_SHIELD_LEVEL, i);
        bool on = ui->settingsState.adblockLevel == i;
        label(ctx, lvls[i], br, 11.f, on ? white : muted, on, true);
    }

    RectF cosRow{pop.X + 10.f, pop.Y + 76.f, pop.Width - 20.f, 34.f};
    hit(cosRow, ACT_SHIELD_COSMETIC);
    box(ctx, cosRow, 8.f, cosRow.Contains(ui->mx / ui->dpi, ui->my / ui->dpi) ? 0x18ffffff : 0x0cffffff);
    label(ctx, L"Hide ad gaps", {cosRow.X + 10.f, cosRow.Y, cosRow.Width - 54.f, 34.f}, 11.5f, white);
    drawToggleSwitch(ctx, {cosRow.GetRight() - 42.f, cosRow.Y + 8.f, 34.f, 18.f}, ui->settingsState.cosmeticFilter, ACT_SHIELD_COSMETIC);

    bool curOk = current();
    bool nsOn = curOk && currentPageNightShade();
    RectF nsRow{pop.X + 10.f, pop.Y + 116.f, pop.Width - 20.f, 34.f};
    if (curOk)
        hit(nsRow, ACT_SHIELD_NIGHT);
    box(ctx, nsRow, 8.f, curOk && nsRow.Contains(ui->mx / ui->dpi, ui->my / ui->dpi) ? 0x18ffffff : 0x0cffffff);
    label(ctx, L"Night Shade", {nsRow.X + 10.f, nsRow.Y, nsRow.Width - 54.f, 34.f}, 11.5f,
          curOk ? white : dim);
    drawToggleSwitch(ctx, {nsRow.GetRight() - 42.f, nsRow.Y + 8.f, 34.f, 18.f}, nsOn, ACT_SHIELD_NIGHT,
                     curOk ? 1.f : 0.45f);

    bool isAl = curOk && currentPageAllowlisted();
    RectF alRow{pop.X + 10.f, pop.Y + 158.f, pop.Width - 20.f, 32.f};
    if (curOk)
        hit(alRow, ACT_SHIELD_ALLOW);
    box(ctx, alRow, 8.f, isAl ? 0x36ff6b6b : 0x14ffffff);
    wstring alText =
        !curOk ? L"No active site" : (isAl ? L"Allowed. Click to block again" : L"Allow ads on this site");
    label(ctx, alText, alRow, 11.f, curOk ? white : dim, curOk, true);

    RectF fullBtn{pop.X + 10.f, pop.Y + 198.f, pop.Width - 20.f, 24.f};
    hit(fullBtn, ACT_OPEN_SETTINGS, 1);
    label(ctx, L"Privacy settings", fullBtn, 10.5f, accCol, true, true);
}

static void computeDownloadsPopRect() {
    int count = int(downloads::items.size());
    ui->dlRows = std::clamp(int((ui->height - 124.f) / 58.f), 1, 5);
    ui->dlFirst = std::clamp(ui->dlFirst, 0, std::max(0, count - ui->dlRows));
    float h = count ? 54.f + std::min(count, ui->dlRows)*58.f : 132.f;
    float w = std::min(324.f, ui->width - 20.f);
    float x = isHorizontal() || isRightSidebar() ? ui->width - w - 10.f : 10.f;
    ui->dlPopRect = {x, isHorizontal() ? HORIZ_BAR_H + 6.f : std::max(10.f, ui->height - 52.f - h), w, h};
}

static void drawDownloadsPopover(ID2D1DeviceContext *ctx) {
    const auto &list = downloads::items;
    DWORD accent = activeAccentColor();
    RectF pop = ui->dlPopRect;
    Fade fade(ctx, pop, ui->popSpring.pos, isHorizontal() ? -6.f : 6.f);
    hit(pop, ACT_NONE);
    menuSurface(ctx, pop, 1);
    label(ctx, T(L"Downloads"), {pop.X + 16.f, pop.Y, pop.Width - 116.f, 44.f}, 14.f, white, true);
    if (std::any_of(list.begin(), list.end(), [](const auto &d) { return d.finished(); })) {
        RectF clear{pop.GetRight() - 94.f, pop.Y + 9.f, 84.f, 26.f};
        hit(clear, ACT_DL_CLEAR);
        if (over(clear))
            box(ctx, clear, 8.f, scaleAlpha(accent, .14f));
        label(ctx, T(L"Clear done"), clear, 11.5f, accent, true, true);
    }
    line(ctx, pop.X + 15.f, pop.Y + 43.f, pop.GetRight() - 15.f, pop.Y + 43.f, 0x16ffffff);
    if (list.empty()) {
        float cx = pop.X + pop.Width*.5f;
        dot(ctx, cx, pop.Y + 73.f, 17.f, 0x0effffff);
        glyph(ctx, L"\uE896", cx, pop.Y + 73.f, 16.f, dim);
        label(ctx, T(L"No downloads yet"), {pop.X, pop.Y + 94.f, pop.Width, 24.f}, 12.f, muted, false, true);
        return;
    }
    for (int i = ui->dlFirst; i < std::min(int(list.size()), ui->dlFirst + ui->dlRows); ++i) {
        const auto &it = list[i];
        RectF row{pop.X + 7.f, pop.Y + 48.f + 58.f*(i-ui->dlFirst), pop.Width - 14.f, 54.f};
        const bool done = it.state == 2, downloading = it.active();
        const float pulse = ui->downloadClicked == U(it.id) ? std::max(0.f, ui->downloadPulse.pos) : 0.f;
        if (done || (downloading && !it.finalizing()) || it.resumable)
            hit(row, done ? ACT_DL_OPEN : ACT_DL_PAUSE, it.id);
        DWORD tint = it.error ? 0xffff9891 : downloading || it.resumable ? accent : (done || it.saved) ? 0xff81d9b8 : 0xffff9891;
        if (over(row) || pulse > 0.f)
            box(ctx, row, 10.f, scaleAlpha(tint, (over(row) ? .10f : 0.f) + pulse * .16f));
        dot(ctx, row.X + 22.f, row.Y + 26.f, 15.f + 3.f * pulse, scaleAlpha(tint, .14f + pulse * .10f));
        glyph(ctx, it.error ? L"\uE7BA" : downloading ? L"\uE896" : it.resumable ? L"\uE769" : (done || it.saved) ? L"\uE73E" : L"\uE7BA",
              row.X + 22.f, row.Y + 26.f - 2.f * pulse, 13.f + pulse, tint);
        const float tx = row.X + 46.f, tw = row.Width - 113.f;
        label(ctx, it.filename, {tx, row.Y + 5.f, tw, 21.f}, 12.5f, white, true);
        wstring meta = it.error ? T(it.error) : it.cancelled ? T(L"Cancelled") : it.resumable ? T(L"Paused") : it.saved ? T(L"Saved to disk") : it.finalizing() ? T(L"Finalizing...") : downloading ? downloads::formatBytes(it.received)
                       : done ? wstring(T(L"Complete")) + L" · " + downloads::formatBytes(it.received)
                              : T(L"Interrupted");
        if (downloading && !it.finalizing() && it.total > 0)
            meta += L" / " + downloads::formatBytes(it.total);
        label(ctx, meta, {tx, row.Y + 25.f, tw, 17.f}, 11.f, it.error ? tint : muted);
        auto action = [&](float offset, int id, const wchar_t *icon) {
            RectF btn{row.GetRight() - offset, row.Y + 13.f, 28.f, 28.f};
            hit(btn, id, it.id);
            if (over(btn))
                box(ctx, btn, 8.f, 0x1affffff);
            glyph(ctx, icon, btn.X + 14.f, btn.Y + 14.f, 12.f, over(btn) ? white : muted);
        };
        if (downloading || it.resumable) {
            float prog = it.total > 0 ? std::clamp(float(double(it.received)/it.total), .01f, 1.f) : .35f;
            box(ctx, {tx, row.Y + 45.f, tw, 2.5f}, 1.25f, 0x20ffffff);
            box(ctx, {tx, row.Y + 45.f, tw*prog, 2.5f}, 1.25f, accent);
            if (!it.finalizing())
                action(62, ACT_DL_PAUSE, it.resumable ? L"\uE768" : L"\uE769");
            action(32, ACT_DL_CANCEL, L"\uE711");
        } else if (done || it.saved) {
            if (done)
                action(62, ACT_DL_OPEN, L"\uE8A7");
            action(32, ACT_DL_FOLDER, L"\uE8B7");
        }
    }
    drawOverlayScrollbar(ctx, pop.GetRight(), pop.Y + 48.f, pop.GetBottom() - 8.f,
                         float(ui->dlFirst), float(int(list.size()) - ui->dlRows), .75f);
}

static void drawHistoryModal(ID2D1DeviceContext *ctx) {
    DWORD accCol = activeAccentColor();
    const RectF m = ui->historyRect;
    drawModalSurface(ctx, m, 16.f);

    glyph(ctx, L"\uE81C", m.X + 26.f, m.Y + 26.f, 15.f, accCol);
    label(ctx, L"History", {m.X + 42.f, m.Y + 11.f, 140.f, 28.f}, 16.f, white, true);

    RectF clrBtn{m.GetRight() - 126.f, m.Y + 13.f, 76.f, 26.f};
    RectF clsBtn{m.GetRight() - 42.f, m.Y + 13.f, 28.f, 26.f};
    hit(clrBtn, ACT_HIST_CLEAR_ALL);
    hit(clsBtn, ACT_SET_CLOSE);
    box(ctx, clrBtn, 7.f, clrBtn.Contains(ui->mx / ui->dpi, ui->my / ui->dpi) ? 0x30ff6b6b : 0x16ffffff, 0x20ffffff);
    label(ctx, L"Clear All", clrBtn, 11.f, white, true, true);
    box(ctx, clsBtn, 7.f, clsBtn.Contains(ui->mx / ui->dpi, ui->my / ui->dpi) ? 0x36ff5f57 : 0x16ffffff);
    glyph(ctx, L"\uE711", clsBtn.X + 14.f, clsBtn.Y + 13.f, 10.5f, white);

    RectF sbox{m.X + 14.f, m.Y + 48.f, m.Width - 28.f, 34.f};
    box(ctx, sbox, 9.f, 0x2a000000, 0x20ffffff);
    glyph(ctx, L"\uE721", sbox.X + 18.f, sbox.Y + 17.f, 13.f, muted);
    drawField(ctx, ui->edit, {sbox.X + 34.f, sbox.Y + 2.f, sbox.Width - 44.f, 30.f}, 12.5f,
              L"Search history title or URL…");

    float listTop = m.Y + 94.f;
    float listBot = m.GetBottom() - 14.f;
    float rowH = 44.f;
    ui->historyLimit = std::max(0.f, float(ui->filteredHistoryIndices.size()) * rowH - (listBot - listTop));
    ui->historyOffset = std::clamp(ui->historyOffset, 0.f, ui->historyLimit);
    ui->historyScrollTarget = std::clamp(ui->historyScrollTarget, 0.f, ui->historyLimit);

    ctx->PushAxisAlignedClip(D2D1::RectF(m.X + 8.f, listTop, m.GetRight() - 8.f, listBot),
                             D2D1_ANTIALIAS_MODE_ALIASED);
    if (ui->filteredHistoryIndices.empty()) {
        label(ctx, ui->recent.empty() ? L"No browsing history yet" : L"No matching history items",
              {m.X, listTop, m.Width, listBot - listTop}, 12.5f, dim, false, true);
    } else {
        float y = listTop - ui->historyOffset;
        box(ctx, {m.X + 14.f, y + rowH * ui->rowSpring.pos, m.Width - 28.f, 40.f}, 8.f, 0x1affffff);
        for (int idx = 0; idx < int(ui->filteredHistoryIndices.size()); idx++) {
            if (ui->filteredHistoryIndices[idx] >= int(ui->recent.size()))
                break;
            const auto &p = ui->recent[ui->filteredHistoryIndices[idx]];
            RectF r{m.X + 14.f, y, m.Width - 28.f, 40.f};
            if (r.GetBottom() > listTop && r.Y < listBot) {
                RectF area = r;
                area.Intersect({m.X, listTop, m.Width, listBot - listTop});
                hit(area, ACT_HIST_OPEN_ROW, idx);
                drawFaviconOrBrand(ctx, p.host, r.X + 18.f, r.Y + 20.f, 16.f);
                label(ctx, p.name, {r.X + 36.f, r.Y + 3.f, r.Width - 78.f, 18.f}, 12.f, white, true);
                label(ctx, p.url, {r.X + 36.f, r.Y + 20.f, r.Width - 78.f, 15.f}, 10.f, dim);
                RectF del{r.GetRight() - 30.f, r.Y + 8.f, 24.f, 24.f};
                if (idx == ui->choice) {
                    RectF delArea = del;
                    delArea.Intersect(area);
                    hit(delArea, ACT_HIST_DEL_ROW, idx);
                    box(ctx, del, 6.f, del.Contains(ui->mx / ui->dpi, ui->my / ui->dpi) ? 0x36ff5f57 : 0x14ffffff);
                    glyph(ctx, L"\uE711", del.X + 12.f, del.Y + 12.f, 9.5f, muted);
                }
            }
            y += rowH;
        }
    }
    ctx->PopAxisAlignedClip();
    drawOverlayScrollbar(ctx, m.GetRight() - 4.f, listTop, listBot, ui->historyOffset, ui->historyLimit,
                         ui->historyScrollBarAlpha, 3.f, false);
}

static void copyUrlButton(ID2D1DeviceContext *ctx, const RectF &r, float size) {
    hit(r, ACT_TAB_COPY_URL, ui->selected);
    bool copied = ui->copiedTab == ui->tabs[ui->selected].id && nowSec() < ui->urlCopiedUntilSec;
    if (over(r))
        box(ctx, r, 7.f, 0x16ffffff);
    glyph(ctx, copied ? L"\uE73E" : L"\uE8C8", r.X + r.Width*.5f, r.Y + r.Height*.5f, size,
          copied ? activeAccentColor() : over(r) ? white : muted);
}
static void drawCompactFloatingUrlPill(ID2D1DeviceContext *ctx) {
    DWORD accCol = activeAccentColor();
    float leftEdge = isRightSidebar() ? 8.f : ui->side;
    float rightEdge = isRightSidebar() ? (ui->width - ui->side) : (ui->width - 8.f);
    float avail = std::max(180.f, rightEdge - leftEdge);
    float pw = std::min(380.f, avail * 0.65f);
    RectF pill{leftEdge + (avail - pw) * 0.5f, 8.f, pw, 26.f};
    hit(pill, 11);
    box(ctx, pill, 13.f, surface(.3f, overlayOpacity()), overlayEdge());
    topSheen(ctx, pill, 13.f, 0x1affffff);
    glyph(ctx, current() ? (ui->tabs[ui->selected].url.rfind(L"https:", 0) == 0 ? L"\uE72E" : L"\uE946") : L"\uE721",
          pill.X + 16.f, pill.Y + 13.f, 11.f, current() ? muted : dim);
    label(ctx, current() ? ui->tabs[ui->selected].host : welcome::addressHint(),
          {pill.X + 28.f, pill.Y, pill.Width - 86.f, 25.f}, 11.5f, current() ? white : muted, false, true);
    RectF sh{pill.GetRight() - 28.f, pill.Y + 2.f, 24.f, 22.f};
    if (current() && allowed(ui->tabs[ui->selected].url)) {
        RectF copy{sh.X - 24.f, sh.Y, 24.f, 22.f};
        copyUrlButton(ctx, copy, 11.f);
    }
    hit(sh, ACT_SHIELD_TOGGLE);
    DWORD shCol = (!ui->blocking || ui->settingsState.adblockLevel == 0 || currentPageAllowlisted()) ? dim : accCol;
    glyph(ctx, L"\uEA18", sh.X + 12.f, sh.Y + 11.f, 11.f, shCol);
}

static void drawFindBar(ID2D1DeviceContext *ctx) {
    DWORD accCol = activeAccentColor();
    const RectF card = cardRect();
    const bool flush = activeCardPadding() <= 0.5f;
    RectF bar{card.X, card.Y - 40.f, card.Width, flush ? 40.f : 36.f};
    float rad = flush ? 0.f : 9.f;
    box(ctx, bar, rad, surface(.3f, flush ? 1.f : overlayOpacity()), flush ? 0 : overlayEdge());
    if (flush)
        line(ctx, bar.X, bar.GetBottom() - 0.5f, bar.GetRight(), bar.GetBottom() - 0.5f, 0x18ffffff);
    else
        topSheen(ctx, bar, rad, 0x1effffff);

    float cy = bar.Y + bar.Height * 0.5f;
    glyph(ctx, L"\uE721", bar.X + 18.f, cy, 13.f, muted);
    RectF inputBox{bar.X + 34.f, cy - 13.f, std::max(80.f, bar.Width - 210.f), 26.f};
    box(ctx, inputBox, 7.f, 0x2c000000);
    drawField(ctx, ui->findEdit, {inputBox.X + 8.f, inputBox.Y, inputBox.Width - 16.f, 26.f}, 12.5f, L"Find on page…");
    label(ctx, std::to_wstring(ui->findMatchCur) + L" / " + std::to_wstring(ui->findMatchTotal),
          {bar.GetRight() - 168.f, bar.Y, 64.f, bar.Height}, 11.5f, ui->findMatchTotal > 0 ? accCol : dim, true, true);

    RectF prevB{bar.GetRight() - 102.f, cy - 13.f, 28.f, 26.f};
    RectF nextB{bar.GetRight() - 70.f, cy - 13.f, 28.f, 26.f};
    RectF closeB{bar.GetRight() - 38.f, cy - 13.f, 28.f, 26.f};
    hit(prevB, ACT_FIND_PREV);
    hit(nextB, ACT_FIND_NEXT);
    hit(closeB, ACT_FIND_CLOSE);
    box(ctx, prevB, 6.f, prevB.Contains(ui->mx / ui->dpi, ui->my / ui->dpi) ? 0x28ffffff : 0x12ffffff);
    box(ctx, nextB, 6.f, nextB.Contains(ui->mx / ui->dpi, ui->my / ui->dpi) ? 0x28ffffff : 0x12ffffff);
    box(ctx, closeB, 6.f, closeB.Contains(ui->mx / ui->dpi, ui->my / ui->dpi) ? 0x36ff5f57 : 0x12ffffff);
    glyph(ctx, L"\uE70E", prevB.X + 14.f, prevB.Y + 13.f, 11.f, white);
    glyph(ctx, L"\uE70D", nextB.X + 14.f, nextB.Y + 13.f, 11.f, white);
    glyph(ctx, L"\uE711", closeB.X + 14.f, closeB.Y + 13.f, 10.5f, white);
}

static RectF peekButton(int i) {
    RectF r = peekRect();
    return {r.X - 40.f, r.Y + 6.f + i * 36.f, 30.f, 30.f};
}
static void drawPeekHeader(ID2D1DeviceContext *ctx) {
    RectF r = peekRect();
    box(ctx, cardRect(), cardRadius(), surface(.88f, .52f));
    // A single continuous rim, concentric with the native child window.
    // The light catches the top edge and falls off into the contact shadow.
    const float rim = (1.f + std::round(activeRimAlpha() * 2.f)) / ui->dpi;
    const RectF frame{r.X - rim, r.Y - rim, r.Width + 2.f * rim, r.Height + 2.f * rim};
    if (!ui->modalClosing)
        drawCachedModalShadow(ctx, r);
    const DWORD light = lerpColor(surface(.12f), white, .19f);
    const DWORD shade = lerpColor(surface(.78f), white, .07f);
    boxGradV(ctx, frame, peekRadius() + rim, light, shade, lerpColor(light, shade, .60f), .38f);
    for (int i = 0; i < 2; ++i) {
        auto b = peekButton(i);
        bool hot = b.Contains(ui->mx / ui->dpi, ui->my / ui->dpi);
        hit(b, i ? ACT_PEEK_EXPAND : ACT_PEEK_CLOSE);
        box(ctx, b, 15.f, hot ? lerpColor(surface(), activeAccentColor(), .22f) : surface(.12f), overlayEdge());
        glyph(ctx, i ? L"\uE740" : L"\uE711", b.X + 15.f, b.Y + 15.f, 12.f, white);
    }
}

static void drawContextMenu(ID2D1DeviceContext *ctx) {
    Fade fade(ctx, ui->contextRect, ui->popSpring.pos, -8.f);
    hit(ui->contextRect, ACT_NONE);
    menuSurface(ctx, ui->contextRect, 2);
    if (ui->menuRows < int(ui->contextItems.size()))
        drawOverlayScrollbar(ctx, ui->contextRect.GetRight(), ui->contextRect.Y, ui->contextRect.GetBottom(),
                             float(ui->menuFirst), float(int(ui->contextItems.size()) - ui->menuRows), 1.f);
    for (int i = ui->menuFirst; i < std::min(int(ui->contextItems.size()), ui->menuFirst + ui->menuRows); i++) {
        const auto &it = ui->contextItems[i];
        RectF r{ui->contextRect.X + 6.f, ui->contextRect.Y + 7.f + float(i-ui->menuFirst)*33.f, ui->contextRect.Width - 12.f, 31.f};
        hit(r, ACT_CTX_ITEM, i);
        const bool hot = ui->menuFocus >= 0 ? i == ui->menuFocus : r.Contains(ui->mx/ui->dpi, ui->my/ui->dpi);
        const DWORD accent = it.danger ? 0xffff908d : activeAccentColor();
        if (it.danger && i > ui->menuFirst)
            line(ctx, r.X + 9.f, r.Y - 1.f, r.GetRight() - 9.f, r.Y - 1.f, 0x1affffff);
        if (hot)
            box(ctx, r, 9.f, scaleAlpha(accent, .19f), scaleAlpha(accent, .13f));
        if (it.icon)
            glyph(ctx, it.action == ACT_SUBMENU && ui->menuRequest ? L"\uE8FD" : it.icon,
                  r.X + 17.f, r.Y + 15.5f, 13.f, it.danger || hot ? accent : muted);
        const bool shortcut = (it.action == ACT_TAB_FAVORITE || it.action == ACT_NEW_WINDOW) && !it.extra.empty();
        if (shortcut)
            label(ctx, it.extra, {r.GetRight()-56.f, r.Y, 52.f, 31.f}, 10.5f, muted, false, true);
        if (it.action == ACT_SUBMENU)
            glyph(ctx, L"\uE76C", r.GetRight()-16.f, r.Y+15.5f, 10.f, muted);
        float reserve = shortcut ? 92.f : it.action == ACT_SUBMENU ? 64.f : 42.f;
        const auto &name = it.action == ACT_WEB_COMMAND || it.action == ACT_WEB_NEW_WINDOW ||
                           it.action == ACT_TAB_MOVE_SPACE || it.action == ACT_REPLACE_FAVORITE
                               ? it.label
                               : wstring(T(it.label.c_str()));
        label(ctx, name, {r.X + 34.f, r.Y, r.Width - reserve, 31.f}, 12.5f, it.danger ? accent : white);
    }
}

static int favoriteTab(int f) {
    if (f >= 0 && f < int(ui->favs.size()))
        for (int i = 0; i < int(ui->tabs.size()); ++i)
            if (ui->tabs[i].favorite == ui->favs[f].url)
                return i;
    return -1;
}
static bool inFavorites(int i, int shown) {
    if (ui->tabs[i].favorite.empty())
        return false;
    for (int f = 0; f < shown; ++f)
        if (favoriteTab(f) == i)
            return true;
    return false;
}
static void glanceBadge(ID2D1DeviceContext *ctx, int i, float x, float y) {
    if (i < 0 || ui->tabs[i].glance.empty())
        return;
    dot(ctx, x, y, 6.5f, surface(.6f));
    glyph(ctx, L"\uE8A7", x, y, 8.5f, activeAccentColor());
}
static void favoriteTile(ID2D1DeviceContext *ctx, const RectF &r, int f, float hover, float size) {
    hit(r, 4, f);
    int i = favoriteTab(f);
    bool active = i >= 0 && i == ui->selected;
    DWORD acc = activeAccentColor();
    float cx = r.X + r.Width*.5f, cy = r.Y + r.Height*.5f;
    box(ctx, r, size >= 20.f ? 12.f : 8.f,
        active ? scaleAlpha(acc, .24f) : lerpColor(0x10ffffff, 0x28ffffff, hover),
        active ? scaleAlpha(acc, .62f) : 0x12ffffff);
    drawFaviconOrBrand(ctx, ui->favs[f].host, cx, cy - (i >= 0 ? 1.f : 0.f), size);
    if (i >= 0) {
        float w = active ? 12.f : 4.f;
        box(ctx, {cx - w*.5f, r.GetBottom()-4.f, w, 2.f}, 1.f, active ? acc : muted);
        glanceBadge(ctx, i, r.X + 6.f, r.Y + 6.f);
    }
}

static void drawDownloadsGlyph(ID2D1DeviceContext *ctx, float dx, float fy, DWORD accCol, bool interactive = true) {
    RectF dr{dx - 14.f, fy - 14.f, 28.f, 28.f};
    if (interactive)
        hit(dr, ACT_DL_TOGGLE);
    if (interactive && (ui->downloadsOpen || over(dr)))
        box(ctx, dr, 7.f, ui->downloadsOpen ? 0x22ffffff : 0x16ffffff);
    float start = float((nowSec() - ui->downloadStart) / 1.1);
    if (start >= 0.f && start < 1.f) {
        float phase = fmodf(start * 2.f, 1.f);
        ring(ctx, dx, fy, 10.f + 8.f * phase, scaleAlpha(accCol, .95f * (1.f - phase)), 2.f);
        fy -= 7.f * sinf(phase * 3.14159265f);
    }
    float pulse = std::max(0.f, ui->downloadPulse.pos);
    if (pulse > 0.f) {
        dot(ctx, dx, fy, 12.f + 6.f * pulse, scaleAlpha(accCol, .20f * pulse));
        fy += 4.f * pulse;
    }
    float prog = downloads::aggregateProgress();
    if (prog >= 0.f && ui->gpu.d2dFactory && ui->gpu.solid) {
        ring(ctx, dx, fy, 10.5f, 0x28ffffff, 1.8f);
        float ang = prog * 6.2831853f;
        float sx = dx, sy = fy - 10.5f;
        float ex = dx + sinf(ang) * 10.5f, ey = fy - cosf(ang) * 10.5f;
        if (prog >= 0.995f) {
            ring(ctx, dx, fy, 10.5f, accCol, 1.9f);
        } else {
            ComPtr<ID2D1PathGeometry> arc;
            if (SUCCEEDED(ui->gpu.d2dFactory->CreatePathGeometry(&arc))) {
                ComPtr<ID2D1GeometrySink> sink;
                if (SUCCEEDED(arc->Open(&sink))) {
                    sink->BeginFigure(D2D1::Point2F(sx, sy), D2D1_FIGURE_BEGIN_HOLLOW);
                    sink->AddArc(D2D1::ArcSegment(
                        D2D1::Point2F(ex, ey), D2D1::SizeF(10.5f, 10.5f), 0.f,
                        D2D1_SWEEP_DIRECTION_CLOCKWISE,
                        prog > 0.5f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
                    sink->EndFigure(D2D1_FIGURE_END_OPEN);
                    sink->Close();
                    ui->gpu.solid->SetColor(colorFromARGB(accCol));
                    ctx->DrawGeometry(arc.Get(), ui->gpu.solid.Get(), 1.9f, ui->gpu.roundStroke.Get());
                }
            }
        }
    } else if (!downloads::items.empty()) {
        dot(ctx, dx + 8.f, fy - 8.f, 2.5f, accCol);
    }
    glyph(ctx, L"\uE896", dx, fy, 13.5f, prog >= 0.f ? accCol : 0xffdedde5);
}

static void drawTrafficDots(ID2D1DeviceContext *ctx, float x0, float yCenter, bool rightCorner = false) {
    // Left sidebar: Close · Maximize · Minimize (left -> right).
    // Right sidebar & Horizontal 1-row: Minimize · Maximize · Close (flush to top-right corner).
    const int acts[3] = {rightCorner ? 51 : 50, 52, rightCorner ? 50 : 51};
    const bool zoomed = ui->win && IsZoomed(ui->win);
    const wchar_t *glyphs[3] = {
        rightCorner ? L"\uE921" : L"\uE8BB",
        zoomed ? L"\uE923" : L"\uE922",
        rightCorner ? L"\uE8BB" : L"\uE921",
    };
    RectF trafficZone{x0 - 12.f, yCenter - 14.f, 74.f, 28.f};
    bool tHot = over(trafficZone);
    for (int i = 0; i < 3; i++) {
        float x = x0 + 23.f * float(i);
        RectF r{x - 10.f, yCenter - 12.f, 20.f, 24.f};
        bool btnHot = over(r);
        hit(r, acts[i]);
        bool isClose = (acts[i] == 50);
        DWORD restFill = lerpColor(0x1effffff, 0x28ffffff, ui->trafficHover);
        DWORD hoverFill = isClose ? 0xd9e04f47 : 0x38ffffff;
        DWORD fill = btnHot ? hoverFill : restFill;
        dot(ctx, x, yCenter, 8.f, fill);
        DWORD iconCol = btnHot ? 0xffffffff
                        : tHot ? 0xebffffff
                               : lerpColor(0xd8efedf5, 0xebffffff, ui->trafficHover);
        glyph(ctx, glyphs[i], x, yCenter, 7.2f, iconCol);
    }
}

static void sidebarPaint(ID2D1DeviceContext *ctx) {
    if (ui->side <= 16.f)
        return;
    float ox = sidebarOriginX();
    float curSideW = ui->side;
    ctx->PushAxisAlignedClip(D2D1::RectF(ox, 0.f, ox + curSideW, ui->height), D2D1_ANTIALIAS_MODE_ALIASED);
    DWORD accCol = activeAccentColor();
    bool compact = ui->settingsState.compactTabs || ui->settingsState.tabDensity == 2;
    bool airy = !compact && ui->settingsState.tabDensity == 0;
    float rowH = compact ? 30.f : (airy ? 42.f : 37.f);
    float rowPitch = compact ? 33.f : (airy ? 46.f : 41.f);

    // Window controls: Left sidebar = Close · Max · Min (left edge);
    // Right sidebar = Min · Max · Close (flush to top-right window corner).
    if (isRightSidebar()) {
        button(ctx, ox + 24.f, 26.f, L"\uE90D", 12);
        button(ctx, ox + 58.f, 26.f, L"\uE72B", 53, ui->canBack);
        button(ctx, ox + 88.f, 26.f, L"\uE72A", 54, ui->canForward);
        button(ctx, ox + 118.f, 26.f, ui->loading ? L"\uE711" : L"\uE72C", 22, current());
        drawTrafficDots(ctx, ox + curSideW - 64.f, 26.f, true);
    } else {
        drawTrafficDots(ctx, ox + 20.f, 26.f, false);
        button(ctx, ox + 100.f, 26.f, L"\uE90C", 12);
        button(ctx, ox + 140.f, 26.f, L"\uE72B", 53, ui->canBack);
        button(ctx, ox + 172.f, 26.f, L"\uE72A", 54, ui->canForward);
        button(ctx, ox + 206.f, 26.f, ui->loading ? L"\uE711" : L"\uE72C", 22, current());
    }

    // Address pill.
    RectF bar{ox + 10.f, 49.f, std::max(40.f, curSideW - 20.f), 38.f};
    RectF shieldBtn{ox + curSideW - 44.f, 52.f, 32.f, 32.f};
    hit(bar, 11);
    bool barHot = over(bar);
    DWORD barFill = barHot ? 0x1effffff : 0x1408060c;
    box(ctx, bar, 10.f, barFill);
    glyph(ctx, current() ? (ui->tabs[ui->selected].url.rfind(L"https:", 0) == 0 ? L"\uE72E" : L"\uE946") : L"\uE721",
          ox + 27.f, 68.f, 13.5f, muted);
    bool showZoom = current() && ui->currentZoomPct != 100;
    const bool page = current() && allowed(ui->tabs[ui->selected].url);
    if (page) {
        RectF copy{shieldBtn.X - 28.f, 54.f, 28.f, 28.f};
        copyUrlButton(ctx, copy, 12.5f);
    }
    const bool star = page && (!showZoom || curSideW >= 248.f);
    if (star) {
        RectF r{shieldBtn.X - 54.f, 54.f, 26.f, 28.f};
        hit(r, ACT_TAB_FAVORITE, ui->selected);
        if (over(r))
            box(ctx, r, 7.f, 0x16ffffff);
        bool saved = savedFavorite(ui->tabs[ui->selected]);
        glyph(ctx, saved ? L"\uE735" : L"\uE734", r.X + 13.f, 68.f, 13.f, saved ? accCol : over(r) ? white : muted);
    }
    float rightPad = (showZoom ? 124.f : 86.f) + (page ? 28.f : 0.f) + (star ? 26.f : 0.f);
    label(ctx, current() ? ui->tabs[ui->selected].host : welcome::addressHint(),
          {ox + 41.f, 49.f, std::max(10.f, curSideW - rightPad), 37.f}, 13.f, current() ? white : muted);
    if (showZoom) {
        RectF zb{ox + curSideW - 112.f - (star ? 26.f : 0.f), 57.f, 38.f, 22.f};
        hit(zb, ACT_ZOOM_RESET);
        box(ctx, zb, 6.f, over(zb) ? 0x24ffffff : 0x12ffffff);
        label(ctx, std::to_wstring(ui->currentZoomPct) + L"%", zb, 9.8f, accCol, true, true);
    }
    hit(shieldBtn, ACT_SHIELD_TOGGLE);
    if (ui->shieldOpen || over(shieldBtn))
        box(ctx, shieldBtn, 7.f, ui->shieldOpen ? 0x24ffffff : 0x16ffffff);
    DWORD shCol = (!ui->blocking || ui->settingsState.adblockLevel == 0 || currentPageAllowlisted()) ? dim
                  : ui->settingsState.adblockLevel == 1                                          ? 0xffffbd72
                                                                                             : accCol;
    glyph(ctx, L"\uEA18", ox + curSideW - 28.f, 68.f, 13.5f, shCol);

    // Favorites layout: 0 = large (2 cols), 1 = medium (3 cols), 2 = small (4 cols), 3 = hidden.
    float top = 99.f;
    int favLay = std::clamp(ui->settingsState.favLayout, 0, 3);
    if (favLay < 3 && !ui->favs.empty()) {
        int cols = favLay == 0 ? 2 : (favLay == 1 ? 3 : 4);
        float tileH = favLay == 0 ? 58.f : (favLay == 1 ? 52.f : 40.f);
        float rowPitchF = tileH + 7.f;
        float iconSz = favLay == 0 ? 22.f : (favLay == 1 ? 20.f : 18.f);
        float gap = favLay == 2 ? 5.f : 7.f;
        float fw = (curSideW - 20.f - gap * float(cols - 1)) / float(cols);
        D2D1_MATRIX_3X2_F baseT{};
        ctx->GetTransform(&baseT);
        for (int i = 0; i < int(ui->favs.size()); i++) {
            RectF r{ox + 10.f + float(i % cols) * (fw + gap), 99.f + float(i / cols) * rowPitchF, fw, tileH};
            float hv = i < 8 ? ui->favHover[i] : (over(r) ? 1.f : 0.f);
            if (hv > 0.005f) {
                float sc = 1.f + 0.045f * hv;
                float cx = r.X + r.Width * 0.5f, cy = r.Y + r.Height * 0.5f;
                ctx->SetTransform(D2D1::Matrix3x2F::Scale(sc, sc, D2D1::Point2F(cx, cy)) * baseT);
            }
            favoriteTile(ctx, r, i, hv, iconSz);
            if (current() && favoriteTab(i) == ui->selected && (ui->audioPlaying || ui->audioMuted)) {
                RectF ab{r.GetRight() - 19.f, r.Y + 3.f, 16.f, 16.f};
                hit(ab, ACT_TAB_MUTE, ui->selected);
                dot(ctx, ab.X + 8.f, ab.Y + 8.f, 7.5f, ui->audioMuted ? 0xccff5f57 : scaleAlpha(accCol, 0.85f));
                glyph(ctx, ui->audioMuted ? L"\uE74F" : L"\uE767", ab.X + 8.f, ab.Y + 8.f, 8.f, 0xff121018);
            }
            if (hv > 0.005f)
                ctx->SetTransform(baseT);
        }
        top = 107.f + rowPitchF * float((ui->favs.size() + cols - 1) / cols);
    } else {
        top = 100.f;
    }
    RectF spHit{ox + 10.f, top, std::max(60.f, curSideW - 70.f), 27.f};
    hit(spHit, ACT_SPACE_CTX, ui->space);
    glyph(ctx, spaceIconGlyph(spaceIconIndex(ui->space)), ox + 22.f, top + 13.5f, 13.f, accCol);
    label(ctx, ui->spaces[ui->space].name, {ox + 38.f, top, std::max(10.f, curSideW - 96.f), 27.f}, 14.f, 0xfff0eef6,
          true);
    if (ui->closedCount > 0) {
        RectF reBtn{ox + curSideW - 52.f, top + 3.f, 40.f, 21.f};
        hit(reBtn, 23);
        if (over(reBtn))
            box(ctx, reBtn, 6.f, 0x16ffffff);
        label(ctx, L"↺ " + std::to_wstring(ui->closedCount), reBtn, 10.5f, over(reBtn) ? white : muted, false,
              true);
    }
    top += 34.f;
    float bottom = ui->height - 54.f;

    int shownFavs = favLay == 3 ? 0 : int(ui->favs.size());
    bool hasPinned = std::any_of(ui->tabs.begin(), ui->tabs.end(), [](const Page &p) { return p.pinned; });
    bool hasFolders = !ui->folders.empty();

    ctx->PushAxisAlignedClip(D2D1::RectF(ox, top, ox + curSideW, std::max(top + 1.f, bottom)),
                             D2D1_ANTIALIAS_MODE_ALIASED);
    float y = top - ui->offset;
    ui->lastTabSlots.clear();
    ui->lastFolderSlots.clear();
    ui->lastRootPinnedY = -1.f;
    float targetPillY = -1.f;

    if (!hasPinned && !hasFolders && ui->ungroupPinned) {
        ui->lastRootPinnedY = y;
    } else if (!hasPinned && !hasFolders) {
        RectF chip{ox + 10.f, y + 2.f, std::max(40.f, curSideW - 20.f), 24.f};
        ui->lastRootPinnedY = y + 2.f;
        if (chip.Y >= top - 4.f && chip.GetBottom() <= bottom + 4.f)
            hit(chip, 6);
        if (over(chip))
            box(ctx, chip, 6.f, 0x0effffff);
        glyph(ctx, ui->folded ? L"\uE76C" : L"\uE70D", ox + 20.f, chip.Y + 12.f, 8.5f, dim);
        label(ctx, T(L"Pinned"), {ox + 30.f, chip.Y, std::max(10.f, curSideW - 72.f), 24.f}, 11.f, muted, true);
        RectF fAdd{ox + curSideW - 32.f, chip.Y + 2.f, 20.f, 20.f};
        if (chip.Y >= top - 4.f && chip.GetBottom() <= bottom + 4.f)
            hit(fAdd, ACT_OPEN_NEW_FOLDER);
        if (over(fAdd))
            box(ctx, fAdd, 5.f, 0x1affffff);
        glyph(ctx, L"\uE710", fAdd.X + 10.f, fAdd.Y + 10.f, 9.5f, dim);
        y += 38.f;
    } else {
        label(ctx, T(L"Pinned"), {ox + 14.f, y, curSideW - 56.f, 20.f}, 11.f, muted, true);
        RectF fAdd{ox + curSideW - 32.f, y, 20.f, 20.f};
        if (y >= top - 4.f && y + 20.f <= bottom + 4.f)
            hit(fAdd, ACT_OPEN_NEW_FOLDER);
        if (over(fAdd))
            box(ctx, fAdd, 5.f, 0x1affffff);
        glyph(ctx, L"\uE710", fAdd.X + 10.f, fAdd.Y + 10.f, 9.5f, muted);
        y += 22.f;
        ui->lastRootPinnedY = y;

        for (int fi = 0; fi < int(ui->folders.size()); fi++) {
            auto &f = ui->folders[fi];
            RectF fg{ox + 10.f, y, curSideW - 20.f, 30.f};
            ui->lastFolderSlots.push_back({f.id, y});
            if (fg.GetBottom() > top && fg.Y < bottom) {
                hit(fg, 26, int(f.id));
                if (over(fg) || (ui->draggingTab && ui->dragDropPinned && ui->dragDropFolder == f.id))
                    box(ctx, fg, 8.f,
                        ui->draggingTab && ui->dragDropFolder == f.id ? scaleAlpha(accCol, 0.20f) : 0x10ffffff);
                glyph(ctx, f.folded ? L"\uE76C" : L"\uE70D", ox + 20.f, y + 15.f, 9.f, muted);
                glyph(ctx, L"\uE8B7", ox + 39.f, y + 15.f, 13.f, accCol);
                label(ctx, f.name, {ox + 53.f, y, std::max(10.f, curSideW - 88.f), 29.f}, 12.5f, 0xffdcdbe6,
                      true);
                if (over(fg)) {
                    RectF mr{ox + curSideW - 32.f, y + 5.f, 20.f, 20.f};
                    hit(mr, ACT_FOLDER_MENU, fi);
                    glyph(ctx, L"\uE712", mr.X + 10.f, mr.Y + 10.f, 11.f, muted);
                }
            }
            y += 32.f;
            if (!f.folded) {
                for (int i = 0; i < int(ui->tabs.size()); i++) {
                    if (!ui->tabs[i].pinned || ui->tabs[i].folderId != f.id || inFavorites(i, shownFavs))
                        continue;
                    ui->lastTabSlots.push_back({i, y, rowH, true, f.id});
                    if (i == ui->selected)
                        targetPillY = y;
                    y += rowPitch;
                }
            }
        }

        bool anyRootPinned = std::any_of(ui->tabs.begin(), ui->tabs.end(), [](const Page &p) {
            if (!p.pinned)
                return false;
            if (p.folderId == 0)
                return true;
            return std::none_of(ui->folders.begin(), ui->folders.end(),
                                [&](const FolderItem &f) { return f.id == p.folderId; });
        });
        if (anyRootPinned) {
            if (!hasFolders && !ui->ungroupPinned) {
                RectF group{ox + 10.f, y, curSideW - 20.f, 32.f};
                if (group.Y >= top && group.GetBottom() <= bottom)
                    hit(group, 6);
                if (over(group))
                    box(ctx, group, 8.f, 0x0effffff);
                glyph(ctx, ui->folded ? L"\uE76C" : L"\uE70D", ox + 20.f, y + 16.f, 9.5f, muted);
                glyph(ctx, L"\uE8B7", ox + 39.f, y + 16.f, 13.f, accCol);
                label(ctx, ui->spaces[ui->space].name, {ox + 54.f, y, curSideW - 80.f, 31.f}, 13.f, 0xffcfced9);
                y += 35.f;
            }
            if (!ui->folded || hasFolders || ui->ungroupPinned) {
                for (int i = 0; i < int(ui->tabs.size()); i++) {
                    if (!ui->tabs[i].pinned || inFavorites(i, shownFavs))
                        continue;
                    bool inKnownFolder =
                        ui->tabs[i].folderId != 0 &&
                        std::any_of(ui->folders.begin(), ui->folders.end(),
                                    [&](const FolderItem &f) { return f.id == ui->tabs[i].folderId; });
                    if (inKnownFolder)
                        continue;
                    ui->lastTabSlots.push_back({i, y, rowH, true, 0});
                    if (i == ui->selected)
                        targetPillY = y;
                    y += rowPitch;
                }
            }
        }
        y += 16.f;
    }

    // Divider between pinned and regular tabs. The Clear action lives at its right end and is
    // revealed only on hover; without hover the row is just the hairline.
    const bool canClearTabs =
        std::any_of(ui->tabs.begin(), ui->tabs.end(), [](const Page &p) { return !p.pinned && p.favorite.empty(); });
    const float dividerY = y + 2.f;
    const float clearW = 100.f, clearH = 22.f;
    RectF clearRect{ox + curSideW - 12.f - clearW, dividerY - clearH * 0.5f, clearW, clearH};
    RectF dividerStrip{ox + 12.f, dividerY - 10.f, curSideW - 24.f, 20.f};
    const bool dividerInView = dividerY >= top - 2.f && dividerY <= bottom + 2.f;
    // Invisible hover target: entering the divider row changes the active hit and triggers a repaint,
    // which is what reveals the Clear action. Clicks on the empty row are swallowed.
    if (canClearTabs && dividerInView)
        hit(dividerStrip, ACT_NONE);
    const bool clearHot = canClearTabs && dividerInView && (over(dividerStrip) || over(clearRect));
    line(ctx, ox + 14.f, dividerY, clearHot ? clearRect.X - 8.f : ox + curSideW - 14.f, dividerY, 0x14ffffff);
    if (clearHot) {
        const bool clearDirect = over(clearRect);
        if (clearDirect)
            box(ctx, clearRect, 7.f, 0x16ffffff);
        glyph(ctx, L"\uE896", clearRect.X + 13.f, dividerY + 0.5f, 12.5f, clearDirect ? white : soft);
        label(ctx, T(L"Clear tabs"),
              {clearRect.X + 25.f, clearRect.Y, clearRect.Width - 27.f, clearRect.Height}, 11.5f,
              clearDirect ? white : muted);
        if (clearRect.Y >= top && clearRect.GetBottom() <= bottom)
            hit(clearRect, ACT_CLEAR_TABS);
    }

    // New tab sits right under the divider, above the first tab.
    float addH = compact ? 31.f : 37.f;
    float addY0 = dividerY + 13.f;
    float unpinnedY = addY0 + addH + 3.f;
    for (int i = 0; i < int(ui->tabs.size()); i++) {
        if (ui->tabs[i].pinned || inFavorites(i, shownFavs))
            continue;
        ui->lastTabSlots.push_back({i, unpinnedY, rowH, false, 0});
        if (i == ui->selected)
            targetPillY = unpinnedY;
        unpinnedY += rowPitch;
    }

    // Rows slide to their place and new ones fade in. Positions are kept without the scroll offset.
    auto settle = [&](U id, float at) { return glide(Ease::RowY, id, at + ui->offset) - ui->offset; };

    if (targetPillY >= 0.f) {
        if (!ui->tabPillValid || !effectiveAnim()) {
            ui->tabPillSpring.snap(targetPillY);
            ui->tabPillValid = true;
        } else if (std::abs(ui->tabPillSpring.target - targetPillY) > 0.5f) {
            ui->tabPillSpring.target = targetPillY;
            kickAnim();
        }
        // Active tab style: 0 = pill, 1 = bar, 2 = accent tint.
        RectF pill{ox + 10.f, ui->tabPillSpring.pos, std::max(40.f, curSideW - 20.f), rowH};
        int tStyle = std::clamp(ui->settingsState.activeTabStyle, 0, 2);
        if (tStyle == 1) {
            box(ctx, pill, compact ? 8.f : 10.f, 0x0affffff);
            box(ctx, {pill.X + 2.f, pill.Y + 7.f, 3.f, std::max(10.f, pill.Height - 14.f)}, 1.5f, accCol);
        } else if (tStyle == 2) {
            box(ctx, pill, compact ? 8.f : 10.f, lerpColor(0x1cffffff, accCol, 0.24f),
                scaleAlpha(accCol, 0.34f));
            topSheen(ctx, pill, compact ? 8.f : 10.f, scaleAlpha(accCol, 0.28f));
        } else {
            box(ctx, pill, compact ? 8.f : 10.f, 0x1effffff);
        }
    } else {
        ui->tabPillValid = false;
    }

    for (auto &slot : ui->lastTabSlots) {
        int i = slot.tabIdx;
        auto &p = ui->tabs[i];
        float indent = slot.folderId != 0 ? 14.f : 0.f;
        RectF r{ox + 10.f + indent, settle(p.id, slot.y), std::max(40.f, curSideW - 20.f - indent), slot.h};
        const float shown = glide(Ease::RowIn, p.id, 1.f, 0.f);
        if (r.GetBottom() <= top || r.Y >= bottom)
            continue;
        bool isSplitPartner = splitActive() && p.id == ui->splitTabId;
        bool hot = over(r) && !ui->draggingTab && (ui->my / ui->dpi) >= top && (ui->my / ui->dpi) < bottom;
        const float lit = glide(Ease::RowHover, p.id, hot && i != ui->selected ? 1.f : 0.f);
        Fade fade(ctx, r, shown, -8.f);
        RectF area = r;
        area.Intersect({ox, top, curSideW, std::max(1.f, bottom - top)});
        hit(area, 1, i);
        if (ui->draggingTab && ui->dragFromIdx == i) {
            box(ctx, r, compact ? 8.f : 10.f, 0x0cffffff);
        } else if (isSplitPartner) {
            box(ctx, r, compact ? 8.f : 10.f, scaleAlpha(accCol, 0.14f));
        }
        if (lit > 0.f)
            box(ctx, r, compact ? 8.f : 10.f, scaleAlpha(0x12ffffff, lit));
        float alphaMul = (ui->draggingTab && ui->dragFromIdx == i) ? 0.4f : 1.f;
        const TabAudio audio = tabAudio(i);
        const bool showAudio = bool(audio);
        drawFaviconOrBrand(ctx, p.host, ox + 28.f + indent, r.Y + slot.h * 0.5f, compact ? 15.f : 17.f);
        glanceBadge(ctx, i, ox + 35.f + indent, r.Y + slot.h*.5f + 6.f);
        float textRightPad = hot ? 106.f : (showAudio ? 88.f : 68.f);
        label(ctx, p.name,
              {ox + 45.f + indent, r.Y, std::max(10.f, curSideW - indent - textRightPad), slot.h - 1.f},
              compact ? 12.f : 13.5f, scaleAlpha(i == ui->selected ? white : soft, alphaMul));
        if (hot) {
            if (i != ui->selected && !showAudio) {
                glyph(ctx, L"\uE740", ox + curSideW - 52.f, r.Y + slot.h * 0.5f, 11.5f,
                      isSplitPartner ? accCol : muted);
                hit({ox + curSideW - 64.f, r.Y + 3.f, 22.f, slot.h - 6.f}, 35, i);
            } else if (showAudio) {
                glyph(ctx, audio.muted ? L"\uE74F" : L"\uE767", ox + curSideW - 52.f, r.Y + slot.h * 0.5f,
                      12.f, audio.muted ? 0xffff8f8a : accCol);
                hit({ox + curSideW - 64.f, r.Y + 3.f, 22.f, slot.h - 6.f}, ACT_TAB_MUTE, i);
            }
            glyph(ctx, L"\uE711", ox + curSideW - 27.f, r.Y + slot.h * 0.5f, 11.f);
            hit({ox + curSideW - 39.f, r.Y + 3.f, 25.f, slot.h - 6.f}, 2, i);
        } else if (showAudio) {
            RectF ab{ox + curSideW - 38.f, r.Y + 3.f, 24.f, slot.h - 6.f};
            hit(ab, ACT_TAB_MUTE, i);
            glyph(ctx, audio.muted ? L"\uE74F" : L"\uE767", ab.X + 12.f, ab.Y + ab.Height * 0.5f, 12.f,
                  audio.muted ? 0xffff8f8a : accCol);
        } else if (i == ui->selected && ui->paused) {
            float pulse = 0.55f + 0.45f * (0.5f + 0.5f * sinf(ui->breathPhase));
            glyph(ctx, L"\uE708", ox + curSideW - 27.f, r.Y + slot.h * 0.5f, 13.f, scaleAlpha(accCol, pulse));
        } else if (isSplitPartner) {
            dot(ctx, ox + curSideW - 24.f, r.Y + slot.h * 0.5f, 3.2f, accCol);
        }
    }

    if (ui->draggingTab && !ui->dragToSplit && ui->dragInsertAt >= top - 4.f && ui->dragInsertAt <= bottom + 4.f) {
        line(ctx, ox + 14.f, ui->dragInsertAt, ox + curSideW - 14.f, ui->dragInsertAt, accCol, 2.2f);
        dot(ctx, ox + 14.f, ui->dragInsertAt, 3.6f, accCol);
    }

    float addY = settle(U(1) << 40, addY0);
    RectF add{ox + 10.f, addY, std::max(40.f, curSideW - 20.f), addH};
    if (add.Y >= top && add.GetBottom() <= bottom)
        hit(add, 10);
    bool addHot = over(add) || ui->mode == 10;
    if (addHot)
        box(ctx, add, 9.f, 0x14ffffff);
    glyph(ctx, L"\uE710", ox + 28.f, addY + addH * 0.5f, 13.f, addHot ? white : muted);
    label(ctx, T(L"New tab"), {ox + 44.f, addY, std::max(10.f, curSideW - 72.f), addH - 1.f},
          compact ? 12.f : 13.f, addHot ? white : soft);

    ui->limit = std::max(0.f, unpinnedY + ui->offset + 8.f - bottom);
    ctx->PopAxisAlignedClip();

    // Bring a newly selected tab into view.
    if (ui->reveal && targetPillY >= 0.f) {
        ui->reveal = false;
        float at = targetPillY + ui->offset - top, want = std::clamp(ui->offset, at + rowH + 8.f - (bottom - top), at - 8.f);
        ui->scrollTarget = std::clamp(want, 0.f, ui->limit);
        if (!effectiveAnim())
            ui->offset = ui->scrollTarget;
        else if (std::abs(ui->scrollTarget - ui->offset) > 0.2f)
            kickAnim();
    }
    if (ui->offset > ui->limit)
        ui->offset = ui->limit;
    if (ui->scrollTarget > ui->limit)
        ui->scrollTarget = ui->limit;
    bool sbHover = ui->limit > 0.f && (ui->mx / ui->dpi) >= ox + curSideW - 12.f && (ui->mx / ui->dpi) <= ox + curSideW &&
                   (ui->my / ui->dpi) >= top && (ui->my / ui->dpi) <= bottom;
    drawOverlayScrollbar(ctx, ox + curSideW, top, bottom, ui->offset, ui->limit, ui->scrollBarAlpha, ui->scrollThumbW,
                         sbHover);

    // Footer: Settings, Space dots, Downloads.
    float fy = ui->height - 27.f;
    button(ctx, ox + 25.f, fy, L"\uE713", ACT_OPEN_SETTINGS);
    float dotsCenter = ox + curSideW * 0.5f;
    float step = std::min(24.f, 128.f / std::max(1, int(ui->spaces.size())));
    for (int i = 0; i < int(ui->spaces.size()); i++) {
        float x = dotsCenter + (float(i) - (float(ui->spaces.size()) - 1.f) * 0.5f) * step;
        RectF r{x - step * 0.5f, fy - 14.f, step, 28.f};
        hit(r, 3, i);
        DWORD col = spaceAccentColor(spaceAccentIndex(i));
        if (i == ui->space) {
            dot(ctx, x, fy, std::min(10.f, step * 0.42f), scaleAlpha(col, 0.22f));
        } else if (over(r)) {
            dot(ctx, x, fy, std::min(9.f, step * 0.40f), 0x16ffffff);
        }
        dot(ctx, x, fy, i == ui->space ? 4.4f : 3.0f, i == ui->space || over(r) ? col : (col & 0x77ffffff));
    }
    drawDownloadsGlyph(ctx, ox + curSideW - 25.f, fy, accCol);

    if (ui->draggingTab && !ui->dragToSplit) {
        float gy = std::clamp(ui->my / ui->dpi - 18.f, 8.f, ui->height - 46.f);
        RectF ghost{ox + 12.f, gy, std::max(60.f, curSideW - 24.f), 34.f};
        box(ctx, ghost, 9.f, surface(.18f, .96f), scaleAlpha(accCol, .32f));
        drawFaviconOrBrand(ctx, ui->dragHost, ghost.X + 18.f, ghost.Y + 17.f, 15.f);
        label(ctx, ui->dragLabel, {ghost.X + 34.f, ghost.Y, ghost.Width - 44.f, 34.f}, 12.f, white, true);
    }

    ctx->PopAxisAlignedClip();
}

// The dock tracks model indices separately from visible positions. A favorite
// already has its own tile and doesn't take up a second slot in the strip.
static void horizontalBarPaint(ID2D1DeviceContext *ctx) {
    float barH = ui->topBarSpring.pos;
    if (barH <= 12.f)
        return;
    ctx->PushAxisAlignedClip(D2D1::RectF(0.f, 0.f, ui->width, barH), D2D1_ANTIALIAS_MODE_ALIASED);
    DWORD accCol = activeAccentColor();
    float cy = barH * 0.5f;

    RectF spBtn{8.f, cy - 14.f, 30.f, 28.f};
    hit(spBtn, ACT_SPACE_CTX, ui->space);
    box(ctx, spBtn, 9.f, scaleAlpha(accCol, over(spBtn) ? .30f : .15f), scaleAlpha(accCol, .26f));
    glyph(ctx, spaceIconGlyph(spaceIconIndex(ui->space)), 23.f, cy, 14.f, accCol);
    button(ctx, 57.f, cy, L"\uE72B", 53, ui->canBack);
    button(ctx, 84.f, cy, L"\uE72A", 54, ui->canForward);
    button(ctx, 111.f, cy, ui->loading ? L"\uE711" : L"\uE72C", 22, current());

    float x = 136.f, rightStart = ui->width - 178.f;
    float pitch = ui->settingsState.favLayout == 0 ? 38.f : (ui->settingsState.favLayout == 2 ? 28.f : 34.f);
    int shown = ui->settingsState.favLayout == 3 ? 0 :
        std::clamp(int((rightStart - x - 210.f) / pitch), 0, int(ui->favs.size()));
    for (int i = 0; i < shown; ++i) {
        RectF r{x, cy - 14.f, pitch - 4.f, 28.f};
        favoriteTile(ctx, r, i, over(r) ? 1.f : 0.f, 16.f);
        x += pitch;
    }
    line(ctx, x+4.f, cy-9.f, x+4.f, cy+9.f, 0x28ffffff);
    x += 14.f;

    float stripRight = rightStart - 41.f;
    float availW = std::max(60.f, stripRight - x);
    vector<int> order;
    int active = -1;
    for (int i = 0; i < int(ui->tabs.size()); ++i) {
        if (inFavorites(i, shown))
            continue;
        if (i == ui->selected)
            active = int(order.size());
        order.push_back(i);
    }
    // Always reserve the close target on the active tab, including in crowded windows.
    int fit = std::max(1, 1 + int((availW - 84.f) / 30.f));
    if (int(order.size()) > fit) {
        int start = std::clamp(active - fit/2, 0, int(order.size()) - fit);
        order = vector<int>(order.begin() + start, order.begin() + start + fit);
        active -= start;
    }
    int n = int(order.size());
    if (n > 0) {
        constexpr float gap = 4.f;
        bool dock = ui->settingsState.tabDock;
        bool freeze = ui->dragPending && int(ui->lastHTabSlots.size()) == n &&
                      std::equal(order.begin(), order.end(), ui->lastHTabSlots.begin(),
                                 [](int i, const HTabSlot &sl) { return sl.tabIdx == i; });
        float usable = availW - (n - 1)*gap;
        float activeW = active < 0 ? 0.f : std::min(n == 1 ? 310.f : std::clamp(usable*.30f, 130.f, 244.f),
                                                     usable - (n-1)*26.f);
        int others = n - (active >= 0);
        float rest = std::min(dock ? 34.f : 182.f, (usable - activeW) / std::max(1, others));
        float free = std::max(0.f, usable - activeW - rest*others);
        auto &focus = ui->dockFocus;
        auto &focusX = ui->focusX;
        if (!freeze && dock && ui->my >= 0 && ui->my / ui->dpi <= barH && !ui->mode && !ui->contextOpen) {
            if (std::abs(ui->mx / ui->dpi - focusX) > 5.f) {
                focus = -1;
                for (auto &sl : ui->lastHTabSlots)
                    if (ui->mx/ui->dpi >= sl.x && ui->mx/ui->dpi < sl.x + sl.w)
                        focus = sl.tabIdx;
                focusX = ui->mx / ui->dpi;
            }
        } else if (!freeze) {
            focus = -1;
            focusX = -1.f;
        }
        // Expanding a tab only consumes unused space. The active close target stays fixed.
        float extra = dock && focus != ui->selected ? std::min(106.f, free*.5f) : 0.f;
        float start = x + (dock ? free*.5f : 0.f);
        auto &lastActive = ui->lastActive;
        bool reset = int(ui->hTabWidthSprings.size()) != n || !effectiveAnim() || lastActive != active;
        lastActive = active;
        ui->hTabWidthSprings.resize(n);
        float tx = start;
        if (!freeze) {
            ui->lastHTabSlots.clear();
            for (int j = 0; j < n; ++j) {
                int i = order[j];
                float w = j == active ? activeW : rest + (i == focus ? extra : 0.f);
                auto &spring = ui->hTabWidthSprings[j];
                if (reset || j == active || w <= 26.f || spring.pos > rest + free*.5f)
                    spring.snap(w);
                else if (std::abs(spring.target - w) > .1f) {
                    spring.target = w;
                    kickAnim();
                }
                ui->lastHTabSlots.push_back({i, tx, spring.pos});
                tx += (j == active ? activeW : rest) + gap;
            }
            float shiftLeft = 0.f, shiftRight = 0.f;
            for (int j = active-1; j >= 0; --j) {
                auto &sl = ui->lastHTabSlots[j];
                shiftLeft += sl.w - rest;
                sl.x -= shiftLeft;
            }
            for (int j = active+1; j < n; ++j) {
                auto &sl = ui->lastHTabSlots[j];
                sl.x += shiftRight;
                shiftRight += sl.w - rest;
            }
        }
        float activeTargetX = -1.f, activeTargetW = 0.f, lifted = 0.f;
        auto painted = ui->lastHTabSlots;
        for (auto &sl : painted)
            if (ui->draggingTab && sl.tabIdx == ui->dragFromIdx)
                lifted = sl.w + gap;
        for (auto &sl : painted) {
            int i = sl.tabIdx;
            float offset = 0.f;
            if (ui->draggingTab && ui->dragDropTo >= 0) {
                if (i > ui->dragFromIdx && i < ui->dragDropTo)
                    offset = -lifted;
                if (i < ui->dragFromIdx && i >= ui->dragDropTo)
                    offset = lifted;
            }
            if (ui->draggingTab)
                sl.x += glide(Ease::DragShift, ui->tabs[i].id, offset, 0.f);
            if (i == ui->selected && !(ui->draggingTab && i == ui->dragFromIdx)) {
                activeTargetX = sl.x;
                activeTargetW = sl.w;
            }
        }
        // Active tab background follows the gap during a drag.
        if (activeTargetX >= 0.f) {
            RectF pill{activeTargetX, cy - 14.f, activeTargetW, 28.f};
            int tStyle = std::clamp(ui->settingsState.activeTabStyle, 0, 2);
            if (tStyle == 1) {
                box(ctx, pill, 9.f, 0x0affffff);
                box(ctx, {pill.X + 12.f, pill.GetBottom() - 2.f, std::max(12.f, pill.Width - 24.f), 2.f},
                    1.f, accCol);
            } else if (tStyle == 2) {
                box(ctx, pill, 9.f, lerpColor(0x1cffffff, accCol, 0.24f), scaleAlpha(accCol, 0.34f));
            } else {
                box(ctx, pill, 9.f, 0x1effffff);
            }
        }

        for (const auto &sl : painted) {
            int i = sl.tabIdx;
            if (ui->draggingTab && i == ui->dragFromIdx)
                continue;
            const auto &p = ui->tabs[i];
            RectF tr{sl.x, cy - 14.f, sl.w, 28.f};
            bool hot = !ui->draggingTab && over(tr);
            bool isAct = (i == ui->selected);
            hit(tr, isAct && !ui->taken ? 11 : 1, i);
            if (!isAct)
                box(ctx, tr, 9.f, hot ? 0x1affffff : 0x0bffffff);

            // The icon moves from the centre to the left as the tab widens.
            float expandT = std::clamp((sl.w - 34.f) / 34.f, 0.f, 1.f);
            float iconX = tr.X + tr.Width * 0.5f * (1.f - expandT) + 14.f * expandT;
            if (const TabAudio audio = tabAudio(i)) {
                hit({iconX - 11.f, tr.Y, 22.f, tr.Height}, ACT_TAB_MUTE, i);
                glyph(ctx, audio.muted ? L"\uE74F" : L"\uE767", iconX, cy, 12.f, audio.muted ? 0xffff8f8a : accCol);
            } else {
                drawFaviconOrBrand(ctx, p.host, iconX, cy, 15.f);
            }

            glanceBadge(ctx, i, iconX+6.f, cy+6.f);
            if (expandT > 0.08f) {
                bool showZoom = isAct && ui->currentZoomPct != 100 && sl.w > 130.f;
                float rPad = showZoom ? 66.f : ((hot || isAct) && sl.w >= 60.f ? 28.f : 10.f);
                wstring displayTxt = isAct ? (p.name.empty() ? p.host : p.name) : p.name;
                DWORD txtCol = scaleAlpha(isAct ? white : soft, expandT);
                label(ctx, displayTxt, {tr.X + 27.f, tr.Y, std::max(4.f, tr.Width - 27.f - rPad), 27.f},
                      12.f, txtCol, isAct);
                if (showZoom) {
                    RectF zb{tr.GetRight() - 62.f, cy - 9.f, 34.f, 18.f};
                    hit(zb, ACT_ZOOM_RESET);
                    box(ctx, zb, 5.f, 0x16ffffff);
                    label(ctx, std::to_wstring(ui->currentZoomPct) + L"%", zb, 9.2f, accCol, true, true);
                }
                if ((hot || isAct) && sl.w >= 60.f) {
                    RectF xb{tr.GetRight() - 22.f, cy - 10.f, 18.f, 20.f};
                    hit(xb, 2, i);
                    if (over(xb))
                        box(ctx, xb, 6.f, 0x24ffffff);
                    glyph(ctx, L"\uE711", xb.X + 9.f, cy, 9.f, scaleAlpha(muted, expandT));
                } else if (isAct && ui->paused) {
                    glyph(ctx, L"\uE708", tr.GetRight() - 14.f, cy, 10.f, accCol);
                }
            }
        }
        x = ui->lastHTabSlots.back().x + ui->lastHTabSlots.back().w + 6.f;
        if (ui->draggingTab && !ui->dragToSplit && lifted > gap) {
            float w = lifted - gap;
            float first = ui->lastHTabSlots.front().x;
            float gx = std::clamp(ui->mx / ui->dpi - ui->dragGrab, first, std::max(first, x - 6.f - w));
            RectF ghost{gx, cy - 15.f, w, 30.f};
            box(ctx, ghost, 9.f, surface(.14f), scaleAlpha(accCol,.32f));
            drawFaviconOrBrand(ctx, ui->dragHost, gx + 14.f, cy, 16.f);
            if (w > 56.f)
                label(ctx, ui->dragLabel, {gx+28.f, ghost.Y, w-34.f, ghost.Height}, 12.f, white, true);
        }
    } else {
        ui->lastHTabSlots.clear();
        RectF urlGhost{x, cy - 14.f, std::min(260.f, availW), 28.f};
        hit(urlGhost, 11);
        box(ctx, urlGhost, 9.f, 0x1408060c);
        glyph(ctx, L"\uE721", urlGhost.X + 15.f, cy, 11.5f, dim);
        label(ctx, current() ? ui->tabs[ui->selected].host : welcome::addressHint(), {urlGhost.X + 28.f, urlGhost.Y, urlGhost.Width - 36.f, 27.f},
              12.f, dim);
        x = urlGhost.GetRight() + 4.f;
    }

    // Flat ghost '+' button (New Tab).
    if (!ui->draggingTab && x + 26.f <= rightStart - 6.f) {
        button(ctx, x + 13.f, cy, L"\uE710", 10);
    }

    // Right cluster: │ [🛡] [↓] [⚙]
    line(ctx, rightStart - 4.f, cy - 9.f, rightStart - 4.f, cy + 9.f, 0x1cffffff);
    {
        float sx = rightStart + 14.f;
        RectF sr{sx - 13.f, cy - 13.f, 26.f, 26.f};
        hit(sr, ACT_SHIELD_TOGGLE);
        if (ui->shieldOpen || over(sr))
            box(ctx, sr, 7.f, ui->shieldOpen ? 0x22ffffff : 0x14ffffff);
        DWORD shCol = (!ui->blocking || ui->settingsState.adblockLevel == 0 || currentPageAllowlisted()) ? dim
                      : ui->settingsState.adblockLevel == 1                                          ? 0xffffbd72
                                                                                                 : accCol;
        glyph(ctx, L"\uEA18", sx, cy, 13.5f, shCol);
    }
    drawDownloadsGlyph(ctx, rightStart + 46.f, cy, accCol);
    button(ctx, rightStart + 76.f, cy, L"\uE713", ACT_OPEN_SETTINGS);
    line(ctx, ui->width - 84.f, cy - 9.f, ui->width - 84.f, cy + 9.f, 0x1cffffff);
    drawTrafficDots(ctx, ui->width - 66.f, cy, true);

    ctx->PopAxisAlignedClip();
}

// Floating control pill on the divider between split view panes (Swap, Snap layouts, Close).
static bool splitControlsShown() {
    return splitActive() && !ui->mode && !ui->peekOpen && (ui->splitSnapOpen || ui->splitHoverAlpha > 0.15f);
}
static bool splitSnapShown() {
    return splitActive() && !ui->mode && !ui->peekOpen && ui->splitSnapOpen;
}
static RectF splitControlsRect() {
    const RectF card = cardRect();
    const float w = 84.f, h = 28.f;
    float cx = ui->splitLayout == 1 ? card.X + card.Width * 0.5f : ui->splitDividerPos;
    float cy = ui->splitLayout == 1 ? ui->splitDividerPos : card.Y + 21.f;
    float x = std::clamp(cx - w * 0.5f, card.X + 8.f, std::max(card.X + 8.f, card.GetRight() - w - 8.f));
    float y = std::clamp(cy - h * 0.5f, card.Y + 6.f, std::max(card.Y + 6.f, card.GetBottom() - h - 6.f));
    return pixelAligned({x, y, w, h});
}
static RectF splitSnapRect() {
    const RectF card = cardRect();
    const RectF pill = splitControlsRect();
    const float w = 204.f, h = 158.f;
    float x = std::clamp(pill.X + pill.Width * 0.5f - w * 0.5f, card.X + 8.f,
                         std::max(card.X + 8.f, card.GetRight() - w - 8.f));
    float y = pill.GetBottom() + 8.f;
    if (y + h > card.GetBottom() - 8.f)
        y = std::max(card.Y + 8.f, pill.Y - h - 8.f);
    return pixelAligned({x, y, w, h});
}

static void drawSplitSnapIcon(ID2D1DeviceContext *ctx, float cx, float cy, DWORD col) {
    // Crisp mini 2-pane icon mirroring current split orientation.
    if (ui->splitLayout == 1) {
        box(ctx, {cx - 5.5f, cy - 5.f, 11.f, 4.2f}, 1.2f, scaleAlpha(col, 0.f), col);
        box(ctx, {cx - 5.5f, cy + 0.8f, 11.f, 4.2f}, 1.2f, scaleAlpha(col, 0.f), col);
    } else {
        box(ctx, {cx - 5.5f, cy - 4.8f, 4.7f, 9.6f}, 1.2f, scaleAlpha(col, 0.f), col);
        box(ctx, {cx + 0.8f, cy - 4.8f, 4.7f, 9.6f}, 1.2f, scaleAlpha(col, 0.f), col);
    }
}

static void drawSplitDivider(ID2D1DeviceContext *ctx) {
    DWORD accCol = activeAccentColor();
    const RectF card = cardRect();
    const float alpha = ui->splitSnapOpen ? 1.f : ui->splitHoverAlpha;
    // Whisper-thin hairline that blooms into an accent grip on hover.
    float lineW = 1.f + alpha * 1.2f;
    if (ui->splitLayout == 1) {
        box(ctx, {card.X + 6.f, ui->splitDividerPos - lineW * 0.5f, std::max(16.f, card.Width - 12.f), lineW},
            lineW * 0.5f, lerpColor(0x24ffffff, accCol, alpha));
        if (alpha > 0.05f)
            box(ctx, {card.X + card.Width * 0.5f - 24.f, ui->splitDividerPos - 1.5f, 48.f, 3.f}, 1.5f,
                scaleAlpha(accCol, alpha));
    } else {
        box(ctx, {ui->splitDividerPos - lineW * 0.5f, card.Y + 6.f, lineW, std::max(16.f, card.Height - 12.f)},
            lineW * 0.5f, lerpColor(0x24ffffff, accCol, alpha));
        if (alpha > 0.05f)
            box(ctx, {ui->splitDividerPos - 1.5f, card.Y + card.Height * 0.5f - 24.f, 3.f, 48.f}, 1.5f,
                scaleAlpha(accCol, alpha));
    }
    if (splitControlsShown()) {
        RectF pill = splitControlsRect();
        box(ctx, pill, pill.Height * 0.5f, surface(.11f, .95f), 0x2cffffff);
        hit(pill, ACT_NONE);
        const float by = pill.Y + 3.f;
        // 1. Swap panes
        RectF rSwap{pill.X + 4.f, by, 22.f, 22.f};
        hit(rSwap, ACT_SPLIT_SWAP);
        if (over(rSwap))
            dot(ctx, rSwap.X + 11.f, rSwap.Y + 11.f, 11.f, 0x26ffffff);
        glyph(ctx, L"\uE8AB", rSwap.X + 11.f, rSwap.Y + 11.f, 10.f, white);
        // 2. Windows Snap layout menu
        RectF rSnap{pill.X + 31.f, by, 22.f, 22.f};
        hit(rSnap, ACT_SPLIT_SNAP_TOGGLE);
        if (ui->splitSnapOpen || over(rSnap))
            dot(ctx, rSnap.X + 11.f, rSnap.Y + 11.f, 11.f,
                ui->splitSnapOpen ? scaleAlpha(accCol, .35f) : 0x26ffffff);
        drawSplitSnapIcon(ctx, rSnap.X + 11.f, rSnap.Y + 11.f, ui->splitSnapOpen ? accCol : white);
        // 3. Close split view
        RectF rClose{pill.X + 58.f, by, 22.f, 22.f};
        hit(rClose, ACT_SPLIT_CLOSE);
        if (over(rClose))
            dot(ctx, rClose.X + 11.f, rClose.Y + 11.f, 11.f, 0xffe6524a);
        glyph(ctx, L"\uE711", rClose.X + 11.f, rClose.Y + 11.f, 9.5f, white);
    }
}

static void drawSplitSnapPopover(ID2D1DeviceContext *ctx) {
    if (!splitSnapShown())
        return;
    DWORD accCol = activeAccentColor();
    RectF r = splitSnapRect();
    box(ctx, r, 12.f, surface(.11f, .97f), 0x2cffffff);
    hit(r, ACT_NONE);
    label(ctx, T(L"Split layout"), {r.X + 12.f, r.Y + 10.f, r.Width - 24.f, 18.f}, 11.f, muted, false, true);

    struct SnapPreset {
        int layout;
        int ratio;
    };
    static constexpr SnapPreset kPresets[6] = {
        {0, 50}, {0, 65}, {0, 35},
        {1, 50}, {1, 65}, {1, 35},
    };
    const float tileW = 56.f, tileH = 36.f, gap = 6.f;
    const float startX = r.X + 12.f, startY = r.Y + 34.f;
    for (int idx = 0; idx < 6; ++idx) {
        const auto &p = kPresets[idx];
        int col = idx % 3, row = idx / 3;
        RectF tile{startX + col * (tileW + gap), startY + row * (tileH + gap), tileW, tileH};
        int encoded = p.layout * 100 + p.ratio;
        hit(tile, ACT_SPLIT_SNAP_PRESET, encoded);
        bool active = ui->splitLayout == p.layout && std::abs(ui->splitRatio - p.ratio) <= 5;
        bool hov = over(tile);
        box(ctx, tile, 6.f, active ? scaleAlpha(accCol, .16f) : hov ? 0x1cffffff : 0x0effffff,
            active ? accCol : hov ? 0x48ffffff : 0x1cffffff);
        // Inner mini-panes preview
        RectF inner{tile.X + 5.f, tile.Y + 5.f, tile.Width - 10.f, tile.Height - 10.f};
        float frac = float(p.ratio) / 100.f;
        DWORD paneA = active ? scaleAlpha(accCol, .62f) : hov ? 0x58ffffff : 0x36ffffff;
        DWORD paneB = active ? scaleAlpha(accCol, .34f) : hov ? 0x38ffffff : 0x22ffffff;
        if (p.layout == 0) {
            float avail = inner.Width - 2.5f;
            float w1 = avail * frac;
            box(ctx, {inner.X, inner.Y, w1, inner.Height}, 2.5f, ui->splitSwapped ? paneB : paneA);
            box(ctx, {inner.X + w1 + 2.5f, inner.Y, avail - w1, inner.Height}, 2.5f, ui->splitSwapped ? paneA : paneB);
        } else {
            float avail = inner.Height - 2.5f;
            float h1 = avail * frac;
            box(ctx, {inner.X, inner.Y, inner.Width, h1}, 2.5f, ui->splitSwapped ? paneB : paneA);
            box(ctx, {inner.X, inner.Y + h1 + 2.5f, inner.Width, avail - h1}, 2.5f, ui->splitSwapped ? paneA : paneB);
        }
    }

    // Divider line + Swap panes button row
    float rowY = startY + 2 * (tileH + gap) + 4.f;
    line(ctx, r.X + 12.f, rowY, r.GetRight() - 12.f, rowY, 0x1cffffff);
    RectF swapRow{r.X + 8.f, rowY + 6.f, r.Width - 16.f, 26.f};
    hit(swapRow, ACT_SPLIT_SWAP);
    if (over(swapRow))
        box(ctx, swapRow, 7.f, 0x1cffffff);
    glyph(ctx, L"\uE8AB", swapRow.X + 16.f, swapRow.Y + 13.f, 11.f, white);
    label(ctx, T(L"Swap panes"), {swapRow.X + 32.f, swapRow.Y + 4.f, swapRow.Width - 40.f, 18.f}, 11.5f, white, false, false);
}

static void drawSidebarEdge(ID2D1DeviceContext *ctx) {
    DWORD accCol = activeAccentColor();
    float ex = sidebarEdgeX();
    float lineW = 1.f + ui->sidebarHoverAlpha * 1.4f;
    float top = 8.f, h = std::max(24.f, ui->height - 16.f);
    box(ctx, {ex - lineW * 0.5f, top, lineW, h}, lineW * 0.5f,
        scaleAlpha(lerpColor(0x28ffffff, accCol, ui->sidebarHoverAlpha), ui->sidebarHoverAlpha));
    box(ctx, {ex - 1.5f, ui->height * 0.5f - 24.f, 3.f, 48.f}, 1.5f,
        scaleAlpha(accCol, ui->sidebarHoverAlpha));
}

static bool splitDropShown() {
    return ui->draggingTab && ui->dragToSplit && !ui->mode && !ui->peekOpen && !settingsOpen();
}

static RectF splitDropRect() {
    RectF c = cardRect();
    float w = std::clamp(c.Width * 0.44f, 190.f, 290.f);
    float h = 88.f;
    float cx = c.X + c.Width * 0.72f;
    float x = std::clamp(cx - w * 0.5f, c.X + 12.f, std::max(c.X + 12.f, c.GetRight() - w - 12.f));
    float y = c.Y + (c.Height - h) * 0.5f;
    return pixelAligned({x, y, w, h});
}

static void drawSplitDropIndicator(ID2D1DeviceContext *ctx) {
    DWORD accCol = activeAccentColor();
    RectF r = splitDropRect();
    box(ctx, r, 14.f, surface(.16f, .96f), scaleAlpha(accCol, .32f));
    glyph(ctx, L"\uE740", r.X + r.Width * 0.5f, r.Y + 26.f, 18.f, accCol);
    label(ctx, T(L"Drop to open in Split View"), {r.X + 14.f, r.Y + 40.f, r.Width - 28.f, 22.f},
          12.5f, white, true, true);
    drawFaviconOrBrand(ctx, ui->dragHost, r.X + r.Width * 0.5f - 62.f, r.Y + 69.f, 13.f);
    label(ctx, ui->dragLabel, {r.X + r.Width * 0.5f - 48.f, r.Y + 59.f, std::min(150.f, r.Width * 0.5f + 36.f), 20.f},
          11.f, muted, false, false);
}

static bool shieldShown() { return ui->shieldOpen && !ui->mode; }
static bool downloadsShown() { return ui->downloadsOpen && !ui->mode; }
static bool contextShown() { return ui->contextOpen && !ui->contextItems.empty() && !ui->mode; }

static int noticeIndex() {
    if (!ui->downloadNotice || chromeShown() || ui->mode || popoverOpen() || ui->peekOpen)
        return -1;
    int idx = downloads::findIndex(ui->downloadNotice);
    return idx >= 0 && downloads::items[idx].active() ? idx : -1;
}

static RectF noticeRect() {
    float width = std::min(288.f, ui->width - 28.f);
    float x = isHorizontal() || isRightSidebar() ? ui->width - width - 14.f : 14.f;
    float y = isHorizontal() ? 14.f : ui->height - 78.f;
    return {x, y, width, 64.f};
}

static void drawDownloadNotice(ID2D1DeviceContext *ctx) {
    int index = noticeIndex();
    if (index < 0)
        return;
    const auto &it = downloads::items[index];
    RectF r = noticeRect();
    DWORD tint = activeAccentColor();
    box(ctx, r, 15.f, 0xff222226, 0xff414146);
    dot(ctx, r.X + 30.f, r.Y + 32.f, 18.f, scaleAlpha(tint, .14f));
    drawDownloadsGlyph(ctx, r.X + 30.f, r.Y + 32.f, tint, false);
    float tx = r.X + 59.f, tw = r.Width - 77.f;
    label(ctx, it.filename, {tx, r.Y + 6.f, tw, 21.f}, 13.f, white, true);
    wstring meta = it.finalizing() ? T(L"Finalizing...") : downloads::formatBytes(it.received);
    if (!it.finalizing() && it.total > 0)
        meta += L" / " + downloads::formatBytes(it.total);
    label(ctx, meta, {tx, r.Y + 26.f, tw, 18.f}, 11.5f, muted);
    if (it.total > 0) {
        float fraction = std::clamp(float(double(it.received)/it.total), 0.f, 1.f);
        box(ctx, {tx, r.Y + 49.f, tw, 3.f}, 1.5f, 0xff414146);
        if (fraction > 0.f)
            box(ctx, {tx, r.Y + 49.f, tw * fraction, 3.f}, 1.5f, tint);
    }
}

// Chrome drawn above the live page. The page windows are cut away underneath it.
struct Hole {
    RectF rect;
    float radius;
};
static vector<Hole> chromeHoles() {
    vector<Hole> holes;
    if (ui->mode)
        return holes;
    if (ui->peekOpen) {
        RectF r = peekRect();
        holes.push_back({{r.X - 3.f, r.Y - 3.f, r.Width + 6.f, r.Height + 6.f}, peekRadius() + 3.f});
        holes.push_back({peekButton(0), 15.f});
        holes.push_back({peekButton(1), 15.f});
    }
    if (noticeIndex() >= 0)
        holes.push_back({noticeRect(), 15.f});
    if (shieldShown()) {
        computeShieldPopRect();
        holes.push_back({ui->shieldPopRect, 12.f});
    }
    if (downloadsShown()) {
        computeDownloadsPopRect();
        holes.push_back({ui->dlPopRect, 14.f});
    }
    if (contextShown())
        holes.push_back({ui->contextRect, 14.f});
    if (splitControlsShown()) {
        RectF p = splitControlsRect();
        holes.push_back({{p.X - 1.f, p.Y - 1.f, p.Width + 2.f, p.Height + 2.f}, p.Height * 0.5f + 1.f});
    }
    if (splitSnapShown()) {
        holes.push_back({splitSnapRect(), 12.f});
    }
    if (splitDropShown()) {
        holes.push_back({splitDropRect(), 14.f});
    }
    return holes;
}
static void renderChromeOnce() {
    layoutPanelOnly();
    // The shadow uses its own render target, so it must be ready before BeginDraw.
    const bool wantModal = ui->mode || ui->modalSpring.pos > 0.004f;
    const RectF modalAt = modalRect();
    if (wantModal && modalAt.Width > 0.f)
        ui->gpu.ensureModalShadow(int(std::round(modalAt.Width)), int(std::round(modalAt.Height)));
    else if (ui->peekOpen && !ui->mode) {
        auto sheet = peekRect();
        ui->gpu.ensureModalShadow(int(std::round(sheet.Width)), int(std::round(sheet.Height)));
    }

    if (!ui->gpu.beginFrame())
        return;
    auto *ctx = ui->gpu.d2dCtx.Get();

    // 1. Live window backdrop: Full Transparent / 1-4 Corner Gradient + Grain + Contrast Scrim.
    drawWindowBackdrop(ctx, ui->width, ui->height);

    ui->hits.clear();
    ui->controls.clear();
    const RectF card = cardRect();
    if (settingsOpen()) {
        ui->settingsRect = card;
        drawSettingsPage(ctx);
    } else if (!IsWindowVisible(ui->panel)) {
        const RectF viewport = cardRect(true);
        RectF vpPage = viewport, vpOther;
        if (ui->covering && splitActive())
            splitPanes(viewport, vpPage, vpOther);
        if (!ui->covering || ui->mode || !drawCover(ctx, intersectRect(vpPage, card), vpPage, cardRadius()))
            backdrop(ctx, card, viewport);
        if (ui->taken && ui->snapshotTab) {
            if (!ui->snapshot.empty()) {
                auto &img = ui->snapshot;
                ui->gpu.uploadBitmap(nullptr, img.w, img.h, img.pixels.data(), ui->snapshotBmp);
                img.reset();
            }
            if (ui->snapshotBmp) {
                auto *brush = ui->gpu.getBitmapBrush(ui->gpu.cardBrush, ui->snapshotBmp.Get(), .42f);
                if (brush) {
                    auto size = ui->snapshotBmp->GetPixelSize();
                    float scale = std::max(viewport.Width / float(std::max<UINT32>(1, size.width)),
                                           viewport.Height / float(std::max<UINT32>(1, size.height)));
                    brush->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale) *
                                        D2D1::Matrix3x2F::Translation(viewport.X, viewport.Y));
                    ctx->FillRoundedRectangle(D2D1::RoundedRect(card.toD2D(), cardRadius(), cardRadius()), brush);
                    box(ctx, card, cardRadius(), surface(.65f, .34f));
                }
            }
        }
        if (!welcome::active && !ui->mode && !ui->peekOpen && ui->modalSpring.pos < 0.05f &&
            (ui->taken || ui->paused || ui->failed || !ui->owner)) {
            const float cx = card.X + card.Width * 0.5f, cy = card.Y + card.Height * 0.5f;
            if (ui->taken) {
                RectF pill{cx - 125.f, cy - 21.f, 250.f, 42.f};
                box(ctx, pill, 21.f, surface(.55f, overlayOpacity()), overlayEdge());
                label(ctx, T(L"Open in another window"), pill, 13.f, muted, false, true);
            } else {
                const wchar_t *text = ui->failed ? T(L"Retry") : ui->paused ? T(L"Wake tab") : T(L"New tab");
                const wchar_t *keys = ui->failed ? L"Ctrl R" : ui->paused ? L"Ctrl H" : L"Ctrl T";
                RectF action{cx - 108.f, cy - 21.f, 216.f, 42.f}, badge{cx + 48.f, cy - 11.f, 48.f, 22.f};
                box(ctx, action, 21.f, action.Contains(ui->mx / ui->dpi, ui->my / ui->dpi) ? surface(0.f) : surface(.45f, overlayOpacity()), overlayEdge());
                hit(action, ui->failed ? 61 : ui->paused ? 16 : 10);
                float pulse = ui->paused ? 0.65f + 0.35f * (0.5f + 0.5f * sinf(ui->breathPhase)) : 1.f;
                glyph(ctx, ui->failed ? L"\uE72C" : ui->paused ? L"\uE708" : L"\uE710", cx - 84.f, cy, 14.f,
                      scaleAlpha(activeAccentColor(), pulse));
                label(ctx, text, {cx - 65.f, cy - 21.f, 110.f, 41.f}, 13.5f, white, true);
                box(ctx, badge, 11.f, 0x14ffffff);
                label(ctx, keys, badge, 10.5f, muted, false, true);
                if (ui->failed)
                    label(ctx, ui->errorText, {cx - 200.f, cy - 70.f, 400.f, 40.f}, 16.5f, white, true, true);
            }
        }
    }
    if (ui->findOpen && !ui->mode)
        drawFindBar(ctx);
    else if (compactFloatPillVisible())
        drawCompactFloatingUrlPill(ctx);
    if (splitActive() && !ui->mode && IsWindowVisible(ui->panel)) {
        drawSplitDivider(ctx);
        drawSplitSnapPopover(ctx);
    }
    if (sidebarEdgeShown() && ui->sidebarHoverAlpha > 0.05f)
        drawSidebarEdge(ctx);
    if (splitDropShown())
        drawSplitDropIndicator(ctx);
    if (ui->peekOpen && !ui->mode)
        drawPeekHeader(ctx);
    if (isHorizontal())
        horizontalBarPaint(ctx);
    else
        sidebarPaint(ctx);

    drawDownloadNotice(ctx);
    if (wantModal) // quiet the whole window so the modal stands out
        box(ctx, {0.f, 0.f, ui->width, ui->height}, 0.f, scaleAlpha(isTransparentEnabled() && !IsWindowVisible(ui->panel) ? 0x300a090e : 0x5c0a090e, std::clamp(ui->modalSpring.pos, 0.f, 1.f)));

    // Blur what is behind an open modal or popover.
    float blurSigma = activeBlurSigma();
    bool wantShield = shieldShown(), wantDl = downloadsShown(), wantCtx = contextShown();
    if (!wantDl && !wantCtx)
        ui->menuBackground.Reset();
    if (ui->menuBackground && IsWindowVisible(ui->panel) && isTransparentEnabled() && blurSigma > .5f) {
        const RECT &at = ui->panelState.at;
        auto viewport = D2D1::RectF(at.left / ui->dpi, at.top / ui->dpi, at.right / ui->dpi, at.bottom / ui->dpi);
        auto clip = (wantCtx ? ui->contextRect : ui->dlPopRect).toD2D();
        ctx->PushAxisAlignedClip(clip, D2D1_ANTIALIAS_MODE_ALIASED);
        ctx->DrawBitmap(ui->menuBackground.Get(), viewport, .28f, D2D1_INTERPOLATION_MODE_LINEAR);
        ctx->PopAxisAlignedClip();
    }
    if ((wantModal || wantShield || wantDl || wantCtx) && blurSigma > 0.5f) {
        ui->hadBlurOverlayLastFrame = true;
        if (ui->gpu.beginOverlayPass()) {
            auto bake = [&](int slot, const RectF &r, float sigma) {
                ui->gpu.bakeBlurSlot(slot, r.X, r.Y, r.Width, r.Height, std::max(1.f, sigma));
            };
            if (wantModal && modalAt.Width > 0.f)
                bake(0, modalAt, blurSigma);
            if (wantShield || wantDl)
                bake(1, wantShield ? ui->shieldPopRect : ui->dlPopRect, blurSigma);
            if (wantCtx)
                bake(2, ui->contextRect, blurSigma * 0.8f);
            ui->gpu.resumeFrame();
        }
    } else if (ui->hadBlurOverlayLastFrame) {
        ui->hadBlurOverlayLastFrame = false;
        ui->gpu.releaseBlurResources();
    }

    if (wantShield)
        drawShieldPopover(ctx);
    if (wantDl)
        drawDownloadsPopover(ctx);
    if (wantCtx)
        drawContextMenu(ctx);
    if (!ui->gpu.solid)
        return;
    // Window outline: always a crisp 1 px hairline while floating, plus the optional Edge sheen on top.
    const bool floating = windowFloating();
    float rimA = activeRimAlpha();
    DWORD rimCol = rimA > 0.01f ? scaleAlpha(0x28ffffff, rimA) : 0;
    if (floating && (rimCol >> 24) < 0x44)
        rimCol = 0x44ffffff;
    if (rimCol) {
        float wRad = floating ? 8.f : 0.f;
        ui->gpu.solid->SetColor(colorFromARGB(rimCol));
        ctx->DrawRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(0.5f, 0.5f, ui->width - 0.5f, ui->height - 0.5f), wRad, wRad),
            ui->gpu.solid.Get(), 1.f);
    }
    if (wantModal) {
        if (ui->mode)
            ui->hits.clear();
        size_t below = ui->hits.size();
        {
            Fade fade(ctx, modalAt, ui->modalSpring.pos, 14.f);
            if (ui->modalVisualMode == MODE_HISTORY)
                drawHistoryModal(ctx);
            else
                drawCommandBar(ctx);
        }
        if (!ui->mode)
            ui->hits.erase(ui->hits.begin() + ptrdiff_t(below), ui->hits.end());
    }

    if (welcome::active)
        welcome::paint(ctx, card);
    if (!ui->gpu.endFrameAndPresent() && ui->gpu.deviceLost && ui->gpu.rebuildDevice()) {
        ui->menuBackground.Reset();
        ui->snapshotBmp.Reset();
        ui->wallDirty = ui->previewDirty = true;
        renderChromeOnce();
    }
}

static void renderChrome() {
    if (!ui->win || !ui->gpu.initialized || ui->minimized || ui->width <= 0.f || ui->height <= 0.f || ui->inRenderChrome)
        return;
    ui->inRenderChrome = true;
    renderChromeOnce();
    endGlideFrame();
    if (glidesMoving())
        kickAnim();
    ValidateRect(ui->win, nullptr);
    ui->inRenderChrome = false;
}
