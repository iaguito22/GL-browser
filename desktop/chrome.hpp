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
constexpr int ACT_TAB_MUTE = 183;
constexpr int ACT_TAB_DUP = 184;
constexpr int ACT_TAB_COPY_URL = 185;
constexpr int ACT_TAB_MOVE_SPACE = 186;
constexpr int ACT_ZOOM_RESET = 187;
constexpr int ACT_CLEAR_TABS = 188;
constexpr int ACT_TAB_FAVORITE = 189;
constexpr int ACT_REPLACE_FAVORITE = 190;
static bool savedFavorite(const Page &p) {
    return !p.favorite.empty() || std::any_of(favs.begin(), favs.end(), [&](auto &f) { return f.url == p.url; });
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

static U renameFolderId = 0;
static int renameSpaceIdx = 0;
static bool hadBlurOverlayLastFrame = false;
static RectF historyRect{};
static RectF dlPopRect{};
static int dlFirst = 0, dlRows = 1;
static RectF shieldPopRect{};
static vector<int> filteredHistoryIndices;

struct Suggestion {
    int code, index;
    wstring name, detail, host;
    const wchar_t *icon;
    int rank = 0;
};
struct TabLayoutSlot {
    int tabIdx = -1;
    float y = 0.f;
    float h = 37.f;
    bool pinned = false;
    U folderId = 0;
};
struct HTabSlot {
    int tabIdx = -1;
    float x = 0.f;
    float w = 0.f;
};
struct FolderSlot {
    int folderVecIdx = -1;
    U folderId = 0;
    float y = 0.f;
};
static vector<Suggestion> rows;
static vector<TabLayoutSlot> lastTabSlots;
static vector<HTabSlot> lastHTabSlots;
static vector<FolderSlot> lastFolderSlots;
static float lastRootPinnedY = -1.f;
static RectF modal;
static int modalVisualMode = 10;

static RectF modalRect() {
    return modalVisualMode == MODE_HISTORY ? historyRect : modal;
}
// Glides the highlight to a row of the command bar or History.
static void selectChoice(int i) {
    if (i == choice)
        return;
    choice = i;
    rowSpring.target = float(i);
    if (effectiveAnim())
        kickAnim();
    else
        rowSpring.snap(float(i));
    redraw();
}
static void showPopover(bool &flag) {
    flag = true;
    if (effectiveAnim()) {
        popSpring.pos = popSpring.vel = 0.f;
        popSpring.target = 1.f;
        kickAnim();
    } else {
        popSpring.snap(1.f);
    }
    redraw();
}
static void closeContextMenu() {
    if (!contextOpen)
        return;
    contextOpen = false;
    contextItems.clear();
    contextParents.clear();
    if (GetCapture() == win)
        ReleaseCapture();
    if (menuDeferral) {
        auto done = std::move(menuDeferral);
        menuRequest.Reset();
        done->Complete();
    }
    redraw();
}
static void openContextMenu(float x, float y, vector<ContextItem> items) {
    if (items.empty())
        return;
    float menuW = std::min(258.f, std::max(160.f, width - 16.f));
    menuFirst = 0;
    menuFocus = -1;
    const float top = isHorizontal() && !menuRequest ? HORIZ_BAR_H + 6.f : 8.f;
    menuRows = std::clamp(int((height - top - 24.f) / 33.f), 1, int(items.size()));
    float menuH = 12.f + menuRows * 33.f;
    float mx0 = std::clamp(x, 8.f, std::max(8.f, width - menuW - 8.f));
    float my0 = std::clamp(y, top, std::max(top, height - menuH - 12.f));
    if (menuRequest) {
        menuW = std::min(288.f, width - 16.f);
        mx0 = std::clamp(x, 8.f, std::max(8.f, width - menuW - 8.f));
        my0 = std::clamp(y, 8.f, std::max(8.f, height - menuH - 8.f));
    }
    contextRect = {mx0, my0, menuW, menuH};
    contextItems = std::move(items);
    shieldOpen = downloadsOpen = false;
    showPopover(contextOpen);
    SetCapture(win);
}
static void openSpaceContextMenu(int spaceIdx, float x, float y) {
    if (spaceIdx < 0 || spaceIdx >= int(spaces.size()))
        return;
    vector<ContextItem> items;
    if (isHorizontal()) {
        for (int i = 0; i < int(spaces.size()); i++) {
            wstring lbl = (i == space ? L"• " : L"   ") + spaces[i].name;
            items.push_back({3, i, lbl, L"", spaceIconGlyph(spaceIconIndex(i)), false});
        }
    }
    items.push_back({ACT_NEW_WINDOW, 0, T(L"New window"), L"Ctrl N", L"\uE78B"});
    if (spaces.size() < 9)
        items.push_back({7, 0, T(L"New Space"), L"", L"\uE710", false});
    items.push_back({ACT_SPACE_RENAME, spaceIdx, T(L"Rename Space"), L"", L"\uE70F", false});
    items.push_back({ACT_SPACE_CUSTOMIZE, spaceIdx, T(L"Customize Icon / Theme"), L"", L"\uE790", false});
    if (spaces.size() > 1)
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
    filteredHistoryIndices.clear();
    for (int i = int(recent.size()) - 1; i >= 0; i--)
        if (matchRank(recent[i].name, recent[i].url, q) >= 0)
            filteredHistoryIndices.push_back(i);
}
static void suggestions() {
    auto q = fieldText(edit);
    if (mode == MODE_HISTORY) {
        float mw = std::min(width - 64.f, 580.f), mh = std::min(height - 80.f, 470.f);
        historyRect = {(width - mw) * 0.5f, (height - mh) * 0.5f, mw, mh};
        filterHistory(q);
        choice = std::clamp(choice, 0, std::max(0, int(filteredHistoryIndices.size()) - 1));
        rowSpring.snap(float(choice));
        redraw();
        return;
    }
    rows.clear();
    const bool actions = mode == MODE_ACTIONS;
    const wstring eng = searchEngineName(settingsState.searchEngine);
    auto put = [&](int code, int i, wstring title, wstring desc, const wchar_t *icon, int rank = 0) {
        rows.push_back({code, i, std::move(title), std::move(desc), L"", icon, rank});
    };
    auto add = [&](int code, int i, wstring title, wstring desc, const wchar_t *icon, const wstring &host = L"") {
        int rank = matchRank(title, desc, q);
        if (rank >= 0 && (actions || rows.size() < 7))
            rows.push_back({code, i, std::move(title), std::move(desc), host, icon, rank});
    };
    if (mode == 19) {
        put(19, 0, q.empty() ? L"Name this space" : q, L"Rename space", L"\uE70F");
    } else if (mode == 92) {
        put(24, 0, q.empty() ? L"New folder name" : q, L"Create pinned folder", L"\uE8F4");
    } else if (mode == 93) {
        put(25, int(renameFolderId), q.empty() ? L"Rename folder" : q, L"Update folder name", L"\uE8AC");
    } else {
        if (!q.empty() && !actions)
            put(mode, 0, q, L"Search " + eng + L" or go to address", L"\uE721");
        if (closedCount > 0 && mode != 11)
            add(23, 0, L"Reopen closed tab (" + std::to_wstring(closedCount) + L")", L"Ctrl + Shift + T", L"\uE7A7");
        if (!actions) {
            for (int i = 0; i < int(tabs.size()) && rows.size() < 7; i++)
                add(1, i, tabs[i].name, L"Switch to tab  ·  " + tabs[i].host, nullptr, tabs[i].host);
            for (int i = int(recent.size()) - 1; i >= 0 && rows.size() < 7; i--) {
                auto &p = recent[i];
                if (std::none_of(tabs.begin(), tabs.end(), [&](auto &v) { return p.url == v.url; }))
                    add(17, i, p.name, p.host + L"  ·  Recent", nullptr, p.host);
            }
            int count = 0;
            for (int i : {5, 2, 3, 4, 0, 1, 6, 7})
                if (i < int(favs.size())) {
                    if (q.empty() && !tabs.empty() && count >= 2)
                        break;
                    auto &p = favs[i];
                    if (std::none_of(rows.begin(), rows.end(), [&](auto &v) { return p.name == v.name; })) {
                        add(4, i, p.name, p.host, nullptr, p.host);
                        ++count;
                    }
                }
        }
        if (current()) {
            add(paused ? 16 : 15, 0, paused ? L"Wake tab" : L"Hibernate tab", L"Ctrl + H", L"\uE708");
            bool saved = savedFavorite(tabs[selected]);
            if (allowed(tabs[selected].url) && (saved || favs.size() < 8))
                add(8, 0, saved ? L"Remove favorite" : L"Add favorite", L"Ctrl + D", L"\uE734");
            if (actions || !q.empty()) {
                for (int i = 0; i < int(tabs.size()); i++) {
                    if (i != selected && (!splitActive() || tabs[i].id == splitTabId)) {
                        add(35, i, splitActive() ? L"Close split view" : L"Split view · " + tabs[i].name,
                            L"Two pages side by side", L"\uE740");
                        break;
                    }
                }
                add(ACT_TAB_PEEK, selected, L"Open in Glance", L"Shift + click a link", L"\uE8A7");
            }
        }
        if (actions) {
            add(ACT_OPEN_SETTINGS, 0, T(L"Settings"), T(L"Ctrl + ,  ·  Appearance, privacy, performance, sync"), L"\uE713");
            add(ACT_OPEN_HISTORY, 0, L"History", L"Ctrl + Y", L"\uE81C");
            if (web && !paused) {
                add(ACT_OPEN_FIND, 0, L"Find on page", L"Ctrl + F", L"\uE721");
                add(ACT_PRINT, 0, L"Print page", L"Ctrl + P", L"\uE749");
            }
            add(9, 0, blocking ? L"Disable content blocking" : L"Enable content blocking",
                std::to_wstring(blockedCount) + L" requests blocked this session", L"\uEA18");
            add(12, 0, sidebar ? L"Hide sidebar" : L"Show sidebar", L"Ctrl + S", isRightSidebar() ? L"\uE90D" : L"\uE90C");
            add(ACT_OPEN_NEW_FOLDER, 0, L"New pinned folder", L"Organize pinned tabs", L"\uE8F4");
            add(19, 0, L"Rename space", spaces[space].name, L"\uE70F");
            add(18, 0, L"Clear history", L"Forget every visited page", L"\uE74D");
        }
        for (int i = 0; i < int(spaces.size()); i++)
            if (i != space)
                add(3, i, T(L"Switch space · ") + spaces[i].name, L"Ctrl + " + std::to_wstring(i + 1), L"\uE81E");
        if (spaces.size() < 9)
            add(7, 0, L"Create space", L"New workspace", L"\uE710");
    }
    size_t cap = size_t(std::clamp(int((height - 110.f) / 58.f), 1, mode == 10 && q.empty() ? 6 : 7));
    if (actions && !q.empty()) {
        // Commands first; searching the web is the explicit last option.
        std::stable_sort(rows.begin(), rows.end(), [](auto &a, auto &b) { return a.rank < b.rank; });
        if (rows.size() >= cap)
            rows.resize(std::max<size_t>(1, cap - 1));
        if (rows.size() < cap)
            put(10, 0, L"Search " + eng + L" for “" + q + L"”", L"Open the web results in a new tab", L"\uE721");
    } else if (rows.size() > cap) {
        rows.resize(cap);
    }
    choice = std::clamp(choice, 0, std::max(0, int(rows.size()) - 1));
    rowSpring.target = float(choice);
    if (!effectiveAnim() || rowSpring.pos > float(std::max(0, int(rows.size()) - 1)))
        rowSpring.snap(float(choice));
    float w = std::min(width - 54.f, 680.f), h = 72.f + 58.f * float(rows.size());
    modal = {(width - w) * .5f, (height - h) * .5f, w, h};
    redraw();
}
static void scrollHistoryTo(int row) {
    constexpr float rowH = 44.f;
    float view = historyRect.Height - 108.f, top = float(row) * rowH;
    historyScrollTarget = std::clamp(historyScrollTarget, std::max(0.f, top + rowH - view), top);
    historyScrollLastSec = nowSec();
    if (effectiveAnim())
        kickAnim();
    else
        historyOffset = historyScrollTarget;
}
static void finishModal() {
    modalClosing = false;
    modalSpring.snap(0.f);
    if (!peekOpen)
        dropPreviews();
    resetModalShadow();
    gpu.releaseBlurResources();
    gpu.trim();
    updateView();
    restoreFocus();
}
// Opens, switches or (kind 0) closes the modal layer: command bar, History or Settings.
static void palette(int kind) {
    updateAnimPref();
    shieldOpen = downloadsOpen = false;
    closeContextMenu();
    const bool wasOpen = mode != 0;
    if (!kind) {
        mode = 0;
        activeSlider = -1;
        hover = -1;
        pendingCaptures = 0;
        ++blurToken;
        KillTimer(win, TIMER_BLUR);
        if (wasOpen && effectiveAnim() && modalSpring.pos > 0.04f) {
            modalClosing = true;
            modalSpring.stiffness = 680.f;
            modalSpring.damping = 52.f;
            modalSpring.target = 0.f;
            kickAnim();
            restoreFocus();
        } else if (!modalClosing) {
            finishModal();
        }
        ShowWindow(edit, SW_HIDE);
        redraw();
        return;
    }
    if (!wasOpen) {
        if (findOpen)
            closeFind();
        blurPage();
        rowSpring.snap(0.f);
        POINT pos;
        GetCursorPos(&pos);
        ScreenToClient(win, &pos);
        mx = pos.x;
        my = pos.y;
    }
    mode = modalVisualMode = kind;
    choice = 0;
    hover = -1;
    activeSlider = -1;
    modalClosing = false;
    kbFocus = {};
    modalSpring.stiffness = 480.f;
    modalSpring.damping = 38.f;
    if (effectiveAnim())
        modalSpring.target = 1.f;
    else
        modalSpring.snap(1.f);
    wstring initText;
    if (kind == 11 && current())
        initText = tabs[selected].url;
    else if (kind == 19 && renameSpaceIdx >= 0 && renameSpaceIdx < int(spaces.size()))
        initText = spaces[renameSpaceIdx].name;
    else if (kind == 93)
        for (auto &f : folders)
            if (f.id == renameFolderId)
                initText = f.name;
    historyOffset = historyScrollTarget = historyScrollBarAlpha = 0.f;
    SetWindowTextW(edit, initText.c_str());
    ShowWindow(edit, SW_SHOWNOACTIVATE);
    SetFocus(edit);
    SendMessageW(edit, EM_SETSEL, 0, -1);
    suggestions();
    updateView();
    if (effectiveAnim())
        kickAnim();
    redraw();
}
static void hit(RectF r, int a, int i = 0) { hits.push_back({r, a, i}); }
static bool over(RectF r) { return !mode && !contextOpen && r.Contains(mx / dpi, my / dpi); }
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
struct FieldView {
    HWND hwnd = nullptr;
    RectF rect{};
    float size = 0.f, scroll = 0.f;
};
static FieldView field;

static ComPtr<IDWriteTextLayout> fieldLayout(const wstring &text, float size) {
    ComPtr<IDWriteTextLayout> layout;
    if (auto *fmt = gpu.getFormat(0, size, false, false, false))
        gpu.dwrite->CreateTextLayout(text.c_str(), UINT32(text.size()), fmt, 100000.f, 48.f, &layout);
    if (layout)
        layout->SetTrimming(nullptr, nullptr);
    return layout;
}
// Character index under a point given in DIPs.
static int fieldCharAt(float xDip) {
    auto text = fieldText(field.hwnd);
    auto layout = fieldLayout(text, field.size);
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS m{};
    if (!layout || FAILED(layout->HitTestPoint(xDip - field.rect.X + field.scroll, 24.f, &trailing, &inside, &m)))
        return 0;
    return std::min(int(text.size()), int(m.textPosition + (trailing ? m.length : 0)));
}
static void drawField(ID2D1DeviceContext *ctx, HWND h, const RectF &r, float size, const wstring &placeholder) {
    if (field.hwnd != h)
        field.scroll = 0.f;
    if (field.hwnd != h || memcmp(&field.rect, &r, sizeof(r)) != 0)
        SetWindowPos(h, HWND_TOP, px(r.X), px(r.Y), px(r.Width), px(r.Height), SWP_NOACTIVATE | SWP_NOREDRAW);
    field.hwnd = h;
    field.rect = r;
    field.size = size;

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
        field.scroll = 0.f;
    else
        field.scroll = std::clamp(field.scroll, std::max(0.f, xb - view), std::max(0.f, xb));
    field.scroll = std::min(field.scroll, maxScroll);

    float mid = r.Y + r.Height * 0.5f, half = size * 0.68f, x0 = r.X - field.scroll;
    ctx->PushAxisAlignedClip(r.toD2D(), D2D1_ANTIALIAS_MODE_ALIASED);
    if (b > a)
        box(ctx, {x0 + xa, mid - half, std::max(2.f, xb - xa), half * 2.f}, 4.f, 0x57c7b9ff);
    if (text.empty()) {
        label(ctx, placeholder, r, size, dim);
    } else if (layout && gpu.solid) {
        gpu.solid->SetColor(colorFromARGB(white));
        ctx->DrawTextLayout({x0, mid - 24.f}, layout.Get(), gpu.solid.Get());
    }
    if (a == b && caretOn && GetFocus() == h)
        box(ctx, {x0 + xb + 0.5f, mid - half * 0.85f, 1.6f, half * 1.7f}, 0.8f, white);
    ctx->PopAxisAlignedClip();
}

static void drawCommandBar(ID2D1DeviceContext *ctx) {
    const RectF m = modal;
    drawModalSurface(ctx, m, 14.f, surface(.18f, .80f), surface(.9f, .83f));

    float x = m.X, y = m.Y;
    const int kind = modalVisualMode;
    glyph(ctx, L"\uE721", x + 29.f, y + 31.f, 17.5f, muted);
    drawField(ctx, edit, {x + 52.f, y + 14.f, std::max(10.f, m.Width - 140.f), 34.f}, 17.5f,
              kind == MODE_ACTIONS ? L"Search actions"
              : kind == 19         ? L"Space name"
              : kind == 92         ? L"New pinned folder name"
              : kind == 93         ? L"Rename pinned folder"
                                   : T(L"Search with ") + wstring(searchEngineName(settingsState.searchEngine)) +
                                         T(L" or enter address"));
    RectF badge{m.GetRight() - 74.f, y + 18.f, 56.f, 25.f};
    box(ctx, badge, 6.f, 0x12ffffff, 0x1cffffff);
    label(ctx, kind == 10 ? L"Ctrl T" : kind == 11 ? L"Ctrl L" : L"Esc", badge, 11.5f, muted, false, true);
    line(ctx, x + 14.f, y + 60.f, m.GetRight() - 14.f, y + 60.f, 0x20ffffff);

    if (!rows.empty()) {
        float at = std::clamp(rowSpring.pos, 0.f, float(rows.size() - 1));
        RectF selRect{x + 8.f, y + 66.f + 58.f * at, m.Width - 16.f, 55.f};
        box(ctx, selRect, 10.f, 0x1dffffff, 0x12ffffff);
        topSheen(ctx, selRect, 10.f, 0x14ffffff);
    }
    DWORD accCol = activeAccentColor();
    for (int i = 0; i < int(rows.size()); i++) {
        auto &p = rows[i];
        float top = y + 66.f + 58.f * float(i);
        hit({x + 8.f, top, m.Width - 16.f, 55.f}, 80, i);
        if (!p.host.empty())
            drawFaviconOrBrand(ctx, p.host, x + 32.f, top + 27.5f, 19.f);
        else
            glyph(ctx, p.icon ? p.icon : L"\uE774", x + 32.f, top + 27.5f, 17.f, accCol);
        label(ctx, p.name, {x + 57.f, top + 4.f, m.Width - 115.f, 24.f}, 14.5f, white, true);
        label(ctx, p.detail, {x + 57.f, top + 27.f, m.Width - 110.f, 22.f}, 13.f, muted);
        if (choice == i)
            glyph(ctx, L"\uE751", m.GetRight() - 33.f, top + 28.f, 13.5f, muted);
    }
}

static void computeShieldPopRect() {
    if (isHorizontal())
        shieldPopRect = {std::max(10.f, width - 236.f), HORIZ_BAR_H + 6.f, 224.f, 232.f};
    else if (side < 160.f) // opened from the floating address pill
        shieldPopRect = {std::max(10.f, (width - 224.f) * 0.5f), 42.f, 224.f, 232.f};
    else
        shieldPopRect = {sidebarOriginX() + 10.f, 92.f, std::max(176.f, side - 20.f), 232.f};
}

static void drawShieldPopover(ID2D1DeviceContext *ctx) {
    DWORD accCol = activeAccentColor();
    RectF pop = shieldPopRect;
    Fade fade(ctx, pop, popSpring.pos, -8.f);
    hit(pop, ACT_NONE);
    drawFrostedSurface(ctx, pop, 12.f, 1, surface(), surface(.1f, .92f), surface(.95f, .94f));

    glyph(ctx, L"\uEA18", pop.X + 20.f, pop.Y + 21.f, 15.f,
          settingsState.adblockLevel > 0 ? accCol : dim);
    label(ctx, L"Shields", {pop.X + 35.f, pop.Y + 8.f, 90.f, 24.f}, 13.5f, white, true);
    wstring cnt = std::to_wstring(blockedCount) + L" blocked";
    label(ctx, cnt, {pop.GetRight() - 88.f, pop.Y + 9.f, 78.f, 22.f}, 11.f, accCol, true, true);

    static const wchar_t *lvls[3] = {L"Off", L"Standard", L"Strict"};
    const float sg = 3.f, sw = (pop.Width - 26.f - sg * 2.f) / 3.f;
    const RectF track{pop.X + 10.f, pop.Y + 40.f, pop.Width - 20.f, 30.f};
    const float at = glide(Ease::Segment, ACT_SHIELD_LEVEL, float(settingsState.adblockLevel));
    box(ctx, track, 8.f, 0x10ffffff);
    box(ctx, {track.X + 3.f + at * (sw + sg), track.Y + 3.f, sw, 24.f}, 6.f, lerpColor(0x28ffffff, accCol, 0.30f));
    for (int i = 0; i < 3; i++) {
        RectF br{track.X + 3.f + float(i) * (sw + sg), track.Y + 3.f, sw, 24.f};
        hit(br, ACT_SHIELD_LEVEL, i);
        bool on = settingsState.adblockLevel == i;
        label(ctx, lvls[i], br, 11.f, on ? white : muted, on, true);
    }

    RectF cosRow{pop.X + 10.f, pop.Y + 76.f, pop.Width - 20.f, 34.f};
    hit(cosRow, ACT_SHIELD_COSMETIC);
    box(ctx, cosRow, 8.f, cosRow.Contains(mx / dpi, my / dpi) ? 0x18ffffff : 0x0cffffff);
    label(ctx, L"Hide ad gaps", {cosRow.X + 10.f, cosRow.Y, cosRow.Width - 54.f, 34.f}, 11.5f, white);
    drawToggleSwitch(ctx, {cosRow.GetRight() - 42.f, cosRow.Y + 8.f, 34.f, 18.f}, settingsState.cosmeticFilter, ACT_SHIELD_COSMETIC);

    bool curOk = current();
    bool nsOn = curOk && currentPageNightShade();
    RectF nsRow{pop.X + 10.f, pop.Y + 116.f, pop.Width - 20.f, 34.f};
    if (curOk)
        hit(nsRow, ACT_SHIELD_NIGHT);
    box(ctx, nsRow, 8.f, curOk && nsRow.Contains(mx / dpi, my / dpi) ? 0x18ffffff : 0x0cffffff);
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

static void menuSurface(ID2D1DeviceContext *ctx, const RectF &r, int slot) {
    drawFrostedSurface(ctx, r, 14.f, slot, surface(), surface(.25f, .94f), surface(.8f, .97f),
                       0x20ffffff, 0x10ffffff);
}
static void computeDownloadsPopRect() {
    int count = int(downloads::items.size());
    dlRows = std::clamp(int((height - 124.f) / 58.f), 1, 5);
    dlFirst = std::clamp(dlFirst, 0, std::max(0, count - dlRows));
    float h = count ? 54.f + std::min(count, dlRows)*58.f : 132.f;
    float w = std::min(324.f, width - 20.f);
    float x = isHorizontal() || isRightSidebar() ? width - w - 10.f : 10.f;
    dlPopRect = {x, isHorizontal() ? HORIZ_BAR_H + 6.f : std::max(10.f, height - 52.f - h), w, h};
}

static void drawDownloadsPopover(ID2D1DeviceContext *ctx) {
    const auto &list = downloads::items;
    DWORD accent = activeAccentColor();
    RectF pop = dlPopRect;
    Fade fade(ctx, pop, popSpring.pos, isHorizontal() ? -6.f : 6.f);
    hit(pop, ACT_NONE);
    menuSurface(ctx, pop, 1);
    label(ctx, T(L"Downloads"), {pop.X + 16.f, pop.Y, pop.Width - 116.f, 44.f}, 14.f, white, true);
    if (std::any_of(list.begin(), list.end(), [](const auto &d) { return d.state != 0; })) {
        RectF clear{pop.GetRight() - 94.f, pop.Y + 9.f, 84.f, 26.f};
        hit(clear, ACT_DL_CLEAR);
        if (over(clear))
            box(ctx, clear, 8.f, scaleAlpha(accent, .14f));
        label(ctx, T(L"Clear done"), clear, 11.5f, accent, true, true);
    }
    line(ctx, pop.X + 15.f, pop.Y + 43.f, pop.GetRight() - 15.f, pop.Y + 43.f, 0x16ffffff);
    if (list.empty()) {
        float cx = pop.X + pop.Width*.5f;
        dot(ctx, cx, pop.Y + 73.f, 17.f, scaleAlpha(accent, .12f));
        glyph(ctx, L"\uE896", cx, pop.Y + 73.f, 16.f, accent);
        label(ctx, T(L"No downloads yet"), {pop.X, pop.Y + 94.f, pop.Width, 24.f}, 12.f, muted, false, true);
        return;
    }
    for (int i = dlFirst; i < std::min(int(list.size()), dlFirst + dlRows); ++i) {
        const auto &it = list[i];
        RectF row{pop.X + 7.f, pop.Y + 48.f + 58.f*(i-dlFirst), pop.Width - 14.f, 54.f};
        if (over(row))
            box(ctx, row, 10.f, 0x0effffff);
        const bool done = it.state == 2, downloading = it.state == 0;
        DWORD tint = downloading ? accent : done ? 0xff81d9b8 : 0xffff9891;
        dot(ctx, row.X + 22.f, row.Y + 26.f, 15.f, scaleAlpha(tint, .12f));
        glyph(ctx, downloading ? L"\uE896" : done ? L"\uE73E" : L"\uE7BA",
              row.X + 22.f, row.Y + 26.f, 13.f, tint);
        const float tx = row.X + 46.f, tw = row.Width - (done ? 113.f : 84.f);
        label(ctx, it.filename, {tx, row.Y + 5.f, tw, 21.f}, 12.5f, white, true);
        wstring meta = downloading ? downloads::formatBytes(it.received)
                       : done ? wstring(T(L"Complete")) + L" · " + downloads::formatBytes(it.received)
                              : T(L"Interrupted");
        if (downloading && it.total > 0)
            meta += L" / " + downloads::formatBytes(it.total);
        label(ctx, meta, {tx, row.Y + 25.f, tw, 17.f}, 11.f, muted);
        auto action = [&](float offset, int id, const wchar_t *icon) {
            RectF btn{row.GetRight() - offset, row.Y + 13.f, 28.f, 28.f};
            hit(btn, id, i);
            if (over(btn))
                box(ctx, btn, 8.f, 0x1affffff);
            glyph(ctx, icon, btn.X + 14.f, btn.Y + 14.f, 12.f, over(btn) ? white : muted);
        };
        if (downloading) {
            float prog = it.total > 0 ? std::clamp(float(double(it.received)/it.total), .01f, 1.f) : .35f;
            box(ctx, {tx, row.Y + 45.f, tw, 2.5f}, 1.25f, 0x20ffffff);
            box(ctx, {tx, row.Y + 45.f, tw*prog, 2.5f}, 1.25f, accent);
            action(32, ACT_DL_CANCEL, L"\uE711");
        } else if (done) {
            action(62, ACT_DL_OPEN, L"\uE8A7");
            action(32, ACT_DL_FOLDER, L"\uE8B7");
        }
    }
    drawOverlayScrollbar(ctx, pop.GetRight(), pop.Y + 48.f, pop.GetBottom() - 8.f,
                         float(dlFirst), float(int(list.size()) - dlRows), .75f);
}

static void drawHistoryModal(ID2D1DeviceContext *ctx) {
    DWORD accCol = activeAccentColor();
    const RectF m = historyRect;
    drawModalSurface(ctx, m, 16.f, surface(.14f, .84f), surface(.88f, .86f));

    glyph(ctx, L"\uE81C", m.X + 26.f, m.Y + 26.f, 15.f, accCol);
    label(ctx, L"History", {m.X + 42.f, m.Y + 11.f, 140.f, 28.f}, 16.f, white, true);

    RectF clrBtn{m.GetRight() - 126.f, m.Y + 13.f, 76.f, 26.f};
    RectF clsBtn{m.GetRight() - 42.f, m.Y + 13.f, 28.f, 26.f};
    hit(clrBtn, ACT_HIST_CLEAR_ALL);
    hit(clsBtn, ACT_SET_CLOSE);
    box(ctx, clrBtn, 7.f, clrBtn.Contains(mx / dpi, my / dpi) ? 0x30ff6b6b : 0x16ffffff, 0x20ffffff);
    label(ctx, L"Clear All", clrBtn, 11.f, white, true, true);
    box(ctx, clsBtn, 7.f, clsBtn.Contains(mx / dpi, my / dpi) ? 0x36ff5f57 : 0x16ffffff);
    glyph(ctx, L"\uE711", clsBtn.X + 14.f, clsBtn.Y + 13.f, 10.5f, white);

    RectF sbox{m.X + 14.f, m.Y + 48.f, m.Width - 28.f, 34.f};
    box(ctx, sbox, 9.f, 0x2a000000, 0x20ffffff);
    glyph(ctx, L"\uE721", sbox.X + 18.f, sbox.Y + 17.f, 13.f, muted);
    drawField(ctx, edit, {sbox.X + 34.f, sbox.Y + 2.f, sbox.Width - 44.f, 30.f}, 12.5f,
              L"Search history title or URL…");

    float listTop = m.Y + 94.f;
    float listBot = m.GetBottom() - 14.f;
    float rowH = 44.f;
    historyLimit = std::max(0.f, float(filteredHistoryIndices.size()) * rowH - (listBot - listTop));
    historyOffset = std::clamp(historyOffset, 0.f, historyLimit);
    historyScrollTarget = std::clamp(historyScrollTarget, 0.f, historyLimit);

    ctx->PushAxisAlignedClip(D2D1::RectF(m.X + 8.f, listTop, m.GetRight() - 8.f, listBot),
                             D2D1_ANTIALIAS_MODE_ALIASED);
    if (filteredHistoryIndices.empty()) {
        label(ctx, recent.empty() ? L"No browsing history yet" : L"No matching history items",
              {m.X, listTop, m.Width, listBot - listTop}, 12.5f, dim, false, true);
    } else {
        float y = listTop - historyOffset;
        box(ctx, {m.X + 14.f, y + rowH * rowSpring.pos, m.Width - 28.f, 40.f}, 8.f, 0x1affffff);
        for (int idx = 0; idx < int(filteredHistoryIndices.size()); idx++) {
            if (filteredHistoryIndices[idx] >= int(recent.size()))
                break;
            const auto &p = recent[filteredHistoryIndices[idx]];
            RectF r{m.X + 14.f, y, m.Width - 28.f, 40.f};
            if (r.GetBottom() > listTop && r.Y < listBot) {
                RectF area = r;
                area.Intersect({m.X, listTop, m.Width, listBot - listTop});
                hit(area, ACT_HIST_OPEN_ROW, idx);
                drawFaviconOrBrand(ctx, p.host, r.X + 18.f, r.Y + 20.f, 16.f);
                label(ctx, p.name, {r.X + 36.f, r.Y + 3.f, r.Width - 78.f, 18.f}, 12.f, white, true);
                label(ctx, p.url, {r.X + 36.f, r.Y + 20.f, r.Width - 78.f, 15.f}, 10.f, dim);
                RectF del{r.GetRight() - 30.f, r.Y + 8.f, 24.f, 24.f};
                if (idx == choice) {
                    RectF delArea = del;
                    delArea.Intersect(area);
                    hit(delArea, ACT_HIST_DEL_ROW, idx);
                    box(ctx, del, 6.f, del.Contains(mx / dpi, my / dpi) ? 0x36ff5f57 : 0x14ffffff);
                    glyph(ctx, L"\uE711", del.X + 12.f, del.Y + 12.f, 9.5f, muted);
                }
            }
            y += rowH;
        }
    }
    ctx->PopAxisAlignedClip();
    drawOverlayScrollbar(ctx, m.GetRight() - 4.f, listTop, listBot, historyOffset, historyLimit,
                         historyScrollBarAlpha, 3.f, false);
}

static void copyUrlButton(ID2D1DeviceContext *ctx, const RectF &r, float size) {
    hit(r, ACT_TAB_COPY_URL, selected);
    bool copied = copiedTab == tabs[selected].id && nowSec() < urlCopiedUntilSec;
    if (over(r))
        box(ctx, r, 7.f, 0x16ffffff);
    glyph(ctx, copied ? L"\uE73E" : L"\uE8C8", r.X + r.Width*.5f, r.Y + r.Height*.5f, size,
          copied ? activeAccentColor() : over(r) ? white : muted);
}
static void drawCompactFloatingUrlPill(ID2D1DeviceContext *ctx) {
    DWORD accCol = activeAccentColor();
    float leftEdge = isRightSidebar() ? 8.f : side;
    float rightEdge = isRightSidebar() ? (width - side) : (width - 8.f);
    float avail = std::max(180.f, rightEdge - leftEdge);
    float pw = std::min(380.f, avail * 0.65f);
    RectF pill{leftEdge + (avail - pw) * 0.5f, 8.f, pw, 26.f};
    hit(pill, 11);
    box(ctx, pill, 13.f, surface(.5f, .85f), 0x20ffffff);
    topSheen(ctx, pill, 13.f, 0x1affffff);
    glyph(ctx, current() ? (tabs[selected].url.rfind(L"https:", 0) == 0 ? L"\uE72E" : L"\uE946") : L"\uE721",
          pill.X + 16.f, pill.Y + 13.f, 11.f, current() ? muted : dim);
    label(ctx, current() ? tabs[selected].host : welcome::addressHint(),
          {pill.X + 28.f, pill.Y, pill.Width - 86.f, 25.f}, 11.5f, current() ? white : muted, false, true);
    RectF sh{pill.GetRight() - 28.f, pill.Y + 2.f, 24.f, 22.f};
    if (current() && allowed(tabs[selected].url)) {
        RectF copy{sh.X - 24.f, sh.Y, 24.f, 22.f};
        copyUrlButton(ctx, copy, 11.f);
    }
    hit(sh, ACT_SHIELD_TOGGLE);
    DWORD shCol = (!blocking || settingsState.adblockLevel == 0 || currentPageAllowlisted()) ? dim : accCol;
    glyph(ctx, L"\uEA18", sh.X + 12.f, sh.Y + 11.f, 11.f, shCol);
}

static void drawFindBar(ID2D1DeviceContext *ctx) {
    DWORD accCol = activeAccentColor();
    const RectF card = cardRect();
    const bool flush = activeCardPadding() <= 0.5f;
    RectF bar{card.X, card.Y - 40.f, card.Width, flush ? 40.f : 36.f};
    float rad = flush ? 0.f : 9.f;
    box(ctx, bar, rad, surface(.6f, flush ? .94f : .84f), flush ? 0 : 0x22ffffff);
    if (flush)
        line(ctx, bar.X, bar.GetBottom() - 0.5f, bar.GetRight(), bar.GetBottom() - 0.5f, 0x18ffffff);
    else
        topSheen(ctx, bar, rad, 0x1effffff);

    float cy = bar.Y + bar.Height * 0.5f;
    glyph(ctx, L"\uE721", bar.X + 18.f, cy, 13.f, muted);
    RectF inputBox{bar.X + 34.f, cy - 13.f, std::max(80.f, bar.Width - 210.f), 26.f};
    box(ctx, inputBox, 7.f, 0x2c000000);
    drawField(ctx, findEdit, {inputBox.X + 8.f, inputBox.Y, inputBox.Width - 16.f, 26.f}, 12.5f, L"Find on page…");
    label(ctx, std::to_wstring(findMatchCur) + L" / " + std::to_wstring(findMatchTotal),
          {bar.GetRight() - 168.f, bar.Y, 64.f, bar.Height}, 11.5f, findMatchTotal > 0 ? accCol : dim, true, true);

    RectF prevB{bar.GetRight() - 102.f, cy - 13.f, 28.f, 26.f};
    RectF nextB{bar.GetRight() - 70.f, cy - 13.f, 28.f, 26.f};
    RectF closeB{bar.GetRight() - 38.f, cy - 13.f, 28.f, 26.f};
    hit(prevB, ACT_FIND_PREV);
    hit(nextB, ACT_FIND_NEXT);
    hit(closeB, ACT_FIND_CLOSE);
    box(ctx, prevB, 6.f, prevB.Contains(mx / dpi, my / dpi) ? 0x28ffffff : 0x12ffffff);
    box(ctx, nextB, 6.f, nextB.Contains(mx / dpi, my / dpi) ? 0x28ffffff : 0x12ffffff);
    box(ctx, closeB, 6.f, closeB.Contains(mx / dpi, my / dpi) ? 0x36ff5f57 : 0x12ffffff);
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
    const float rim = (1.f + std::round(activeRimAlpha() * 2.f)) / dpi;
    const RectF frame{r.X - rim, r.Y - rim, r.Width + 2.f * rim, r.Height + 2.f * rim};
    if (!modalClosing)
        drawCachedModalShadow(ctx, r);
    const DWORD light = lerpColor(surface(.12f), white, .56f);
    const DWORD shade = lerpColor(surface(.78f), white, .14f);
    boxGradV(ctx, frame, peekRadius() + rim, light, shade, lerpColor(light, shade, .60f), .38f);
    for (int i = 0; i < 2; ++i) {
        auto b = peekButton(i);
        bool hot = b.Contains(mx / dpi, my / dpi);
        hit(b, i ? ACT_PEEK_EXPAND : ACT_PEEK_CLOSE);
        box(ctx, b, 15.f, hot ? lerpColor(surface(), activeAccentColor(), .38f) : surface(.12f), 0x40ffffff);
        glyph(ctx, i ? L"\uE740" : L"\uE711", b.X + 15.f, b.Y + 15.f, 12.f, white);
    }
}

static void drawContextMenu(ID2D1DeviceContext *ctx) {
    Fade fade(ctx, contextRect, popSpring.pos, -8.f);
    hit(contextRect, ACT_NONE);
    menuSurface(ctx, contextRect, 2);
    if (menuRows < int(contextItems.size()))
        drawOverlayScrollbar(ctx, contextRect.GetRight(), contextRect.Y, contextRect.GetBottom(),
                             float(menuFirst), float(int(contextItems.size()) - menuRows), 1.f);
    for (int i = menuFirst; i < std::min(int(contextItems.size()), menuFirst + menuRows); i++) {
        const auto &it = contextItems[i];
        RectF r{contextRect.X + 6.f, contextRect.Y + 7.f + float(i-menuFirst)*33.f, contextRect.Width - 12.f, 31.f};
        hit(r, ACT_CTX_ITEM, i);
        const bool hot = menuFocus >= 0 ? i == menuFocus : r.Contains(mx/dpi, my/dpi);
        const DWORD accent = it.danger ? 0xffff908d : activeAccentColor();
        if (it.danger && i > menuFirst)
            line(ctx, r.X + 9.f, r.Y - 1.f, r.GetRight() - 9.f, r.Y - 1.f, 0x1affffff);
        if (hot)
            box(ctx, r, 8.f, scaleAlpha(accent, .15f));
        if (it.icon)
            glyph(ctx, it.action == ACT_SUBMENU && menuRequest ? L"\uE8FD" : it.icon,
                  r.X + 17.f, r.Y + 15.5f, 13.f, it.danger || hot ? accent : muted);
        const bool shortcut = (it.action == ACT_TAB_FAVORITE || it.action == ACT_NEW_WINDOW) && !it.extra.empty();
        if (shortcut)
            label(ctx, it.extra, {r.GetRight()-56.f, r.Y, 52.f, 31.f}, 10.5f, muted, false, true);
        if (it.action == ACT_SUBMENU)
            glyph(ctx, L"\uE76C", r.GetRight()-16.f, r.Y+15.5f, 10.f, muted);
        float reserve = shortcut ? 92.f : it.action == ACT_SUBMENU ? 64.f : 42.f;
        const auto &name = it.action == ACT_WEB_COMMAND || it.action == ACT_TAB_MOVE_SPACE ||
                           it.action == ACT_REPLACE_FAVORITE ? it.label : wstring(T(it.label.c_str()));
        label(ctx, name, {r.X + 34.f, r.Y, r.Width - reserve, 31.f}, 12.5f, it.danger ? accent : white);
    }
}

static int favoriteTab(int f) {
    if (f >= 0 && f < int(favs.size()))
        for (int i = 0; i < int(tabs.size()); ++i)
            if (tabs[i].favorite == favs[f].url)
                return i;
    return -1;
}
static bool inFavorites(int i, int shown) {
    if (tabs[i].favorite.empty())
        return false;
    for (int f = 0; f < shown; ++f)
        if (favoriteTab(f) == i)
            return true;
    return false;
}
static void glanceBadge(ID2D1DeviceContext *ctx, int i, float x, float y) {
    if (i < 0 || tabs[i].glance.empty())
        return;
    dot(ctx, x, y, 6.5f, surface(.6f));
    glyph(ctx, L"\uE8A7", x, y, 8.5f, activeAccentColor());
}
static void favoriteTile(ID2D1DeviceContext *ctx, const RectF &r, int f, float hover, float size) {
    hit(r, 4, f);
    int i = favoriteTab(f);
    bool active = i >= 0 && i == selected;
    DWORD acc = activeAccentColor();
    float cx = r.X + r.Width*.5f, cy = r.Y + r.Height*.5f;
    box(ctx, r, size >= 20.f ? 12.f : 8.f,
        active ? scaleAlpha(acc, .24f) : lerpColor(0x10ffffff, 0x28ffffff, hover),
        active ? scaleAlpha(acc, .62f) : 0x12ffffff);
    drawFaviconOrBrand(ctx, favs[f].host, cx, cy - (i >= 0 ? 1.f : 0.f), size);
    if (i >= 0) {
        float w = active ? 12.f : 4.f;
        box(ctx, {cx - w*.5f, r.GetBottom()-4.f, w, 2.f}, 1.f, active ? acc : muted);
        glanceBadge(ctx, i, r.X + 6.f, r.Y + 6.f);
    }
}

static void drawDownloadsGlyph(ID2D1DeviceContext *ctx, float dx, float fy, DWORD accCol) {
    RectF dr{dx - 14.f, fy - 14.f, 28.f, 28.f};
    hit(dr, ACT_DL_TOGGLE);
    if (downloadsOpen || over(dr))
        box(ctx, dr, 7.f, downloadsOpen ? 0x22ffffff : 0x16ffffff);
    float prog = downloads::aggregateProgress();
    if (prog >= 0.f && gpu.d2dFactory && gpu.solid) {
        ring(ctx, dx, fy, 10.5f, 0x28ffffff, 1.8f);
        float ang = prog * 6.2831853f;
        float sx = dx, sy = fy - 10.5f;
        float ex = dx + sinf(ang) * 10.5f, ey = fy - cosf(ang) * 10.5f;
        if (prog >= 0.995f) {
            ring(ctx, dx, fy, 10.5f, accCol, 1.9f);
        } else {
            ComPtr<ID2D1PathGeometry> arc;
            if (SUCCEEDED(gpu.d2dFactory->CreatePathGeometry(&arc))) {
                ComPtr<ID2D1GeometrySink> sink;
                if (SUCCEEDED(arc->Open(&sink))) {
                    sink->BeginFigure(D2D1::Point2F(sx, sy), D2D1_FIGURE_BEGIN_HOLLOW);
                    sink->AddArc(D2D1::ArcSegment(
                        D2D1::Point2F(ex, ey), D2D1::SizeF(10.5f, 10.5f), 0.f,
                        D2D1_SWEEP_DIRECTION_CLOCKWISE,
                        prog > 0.5f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
                    sink->EndFigure(D2D1_FIGURE_END_OPEN);
                    sink->Close();
                    gpu.solid->SetColor(colorFromARGB(accCol));
                    ctx->DrawGeometry(arc.Get(), gpu.solid.Get(), 1.9f, gpu.roundStroke.Get());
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
    const bool zoomed = win && IsZoomed(win);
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
        DWORD restFill = lerpColor(0x1effffff, 0x28ffffff, trafficHover);
        DWORD hoverFill = isClose ? 0xd9e04f47 : 0x38ffffff;
        DWORD fill = btnHot ? hoverFill : restFill;
        dot(ctx, x, yCenter, 8.f, fill);
        DWORD iconCol = btnHot ? 0xffffffff
                        : tHot ? 0xebffffff
                               : lerpColor(0xd8efedf5, 0xebffffff, trafficHover);
        glyph(ctx, glyphs[i], x, yCenter, 7.2f, iconCol);
    }
}

static void sidebarPaint(ID2D1DeviceContext *ctx) {
    if (side <= 16.f)
        return;
    float ox = sidebarOriginX();
    float curSideW = side;
    ctx->PushAxisAlignedClip(D2D1::RectF(ox, 0.f, ox + curSideW, height), D2D1_ANTIALIAS_MODE_ALIASED);
    DWORD accCol = activeAccentColor();
    bool compact = settingsState.compactTabs || settingsState.tabDensity == 2;
    bool airy = !compact && settingsState.tabDensity == 0;
    float rowH = compact ? 30.f : (airy ? 42.f : 37.f);
    float rowPitch = compact ? 33.f : (airy ? 46.f : 41.f);

    // Window controls: Left sidebar = Close · Max · Min (left edge);
    // Right sidebar = Min · Max · Close (flush to top-right window corner).
    if (isRightSidebar()) {
        button(ctx, ox + 24.f, 26.f, L"\uE90D", 12);
        button(ctx, ox + 58.f, 26.f, L"\uE72B", 53, canBack);
        button(ctx, ox + 88.f, 26.f, L"\uE72A", 54, canForward);
        button(ctx, ox + 118.f, 26.f, loading ? L"\uE711" : L"\uE72C", 22, current());
        drawTrafficDots(ctx, ox + curSideW - 64.f, 26.f, true);
    } else {
        drawTrafficDots(ctx, ox + 20.f, 26.f, false);
        button(ctx, ox + 100.f, 26.f, L"\uE90C", 12);
        button(ctx, ox + 140.f, 26.f, L"\uE72B", 53, canBack);
        button(ctx, ox + 172.f, 26.f, L"\uE72A", 54, canForward);
        button(ctx, ox + 206.f, 26.f, loading ? L"\uE711" : L"\uE72C", 22, current());
    }

    // Address pill.
    RectF bar{ox + 10.f, 49.f, std::max(40.f, curSideW - 20.f), 38.f};
    RectF shieldBtn{ox + curSideW - 44.f, 52.f, 32.f, 32.f};
    hit(bar, 11);
    bool barHot = over(bar);
    DWORD barFill = barHot ? 0x1effffff : 0x1408060c;
    box(ctx, bar, 10.f, barFill);
    glyph(ctx, current() ? (tabs[selected].url.rfind(L"https:", 0) == 0 ? L"\uE72E" : L"\uE946") : L"\uE721",
          ox + 27.f, 68.f, 13.5f, muted);
    bool showZoom = current() && currentZoomPct != 100;
    const bool page = current() && allowed(tabs[selected].url);
    if (page) {
        RectF copy{shieldBtn.X - 28.f, 54.f, 28.f, 28.f};
        copyUrlButton(ctx, copy, 12.5f);
    }
    const bool star = page && (!showZoom || curSideW >= 248.f);
    if (star) {
        RectF r{shieldBtn.X - 54.f, 54.f, 26.f, 28.f};
        hit(r, ACT_TAB_FAVORITE, selected);
        if (over(r))
            box(ctx, r, 7.f, 0x16ffffff);
        bool saved = savedFavorite(tabs[selected]);
        glyph(ctx, saved ? L"\uE735" : L"\uE734", r.X + 13.f, 68.f, 13.f, saved ? accCol : over(r) ? white : muted);
    }
    float rightPad = (showZoom ? 124.f : 86.f) + (page ? 28.f : 0.f) + (star ? 26.f : 0.f);
    label(ctx, current() ? tabs[selected].host : welcome::addressHint(),
          {ox + 41.f, 49.f, std::max(10.f, curSideW - rightPad), 37.f}, 13.f, current() ? white : muted);
    if (showZoom) {
        RectF zb{ox + curSideW - 112.f - (star ? 26.f : 0.f), 57.f, 38.f, 22.f};
        hit(zb, ACT_ZOOM_RESET);
        box(ctx, zb, 6.f, over(zb) ? 0x24ffffff : 0x12ffffff);
        label(ctx, std::to_wstring(currentZoomPct) + L"%", zb, 9.8f, accCol, true, true);
    }
    hit(shieldBtn, ACT_SHIELD_TOGGLE);
    if (shieldOpen || over(shieldBtn))
        box(ctx, shieldBtn, 7.f, shieldOpen ? 0x24ffffff : 0x16ffffff);
    DWORD shCol = (!blocking || settingsState.adblockLevel == 0 || currentPageAllowlisted()) ? dim
                  : settingsState.adblockLevel == 1                                          ? 0xffffbd72
                                                                                             : accCol;
    glyph(ctx, L"\uEA18", ox + curSideW - 28.f, 68.f, 13.5f, shCol);

    // Favorites layout: 0 = large (2 cols), 1 = medium (3 cols), 2 = small (4 cols), 3 = hidden.
    float top = 99.f;
    int favLay = std::clamp(settingsState.favLayout, 0, 3);
    if (favLay < 3 && !favs.empty()) {
        int cols = favLay == 0 ? 2 : (favLay == 1 ? 3 : 4);
        float tileH = favLay == 0 ? 58.f : (favLay == 1 ? 52.f : 40.f);
        float rowPitchF = tileH + 7.f;
        float iconSz = favLay == 0 ? 22.f : (favLay == 1 ? 20.f : 18.f);
        float gap = favLay == 2 ? 5.f : 7.f;
        float fw = (curSideW - 20.f - gap * float(cols - 1)) / float(cols);
        D2D1_MATRIX_3X2_F baseT{};
        ctx->GetTransform(&baseT);
        for (int i = 0; i < int(favs.size()); i++) {
            RectF r{ox + 10.f + float(i % cols) * (fw + gap), 99.f + float(i / cols) * rowPitchF, fw, tileH};
            float hv = i < 8 ? favHover[i] : (over(r) ? 1.f : 0.f);
            if (hv > 0.005f) {
                float sc = 1.f + 0.045f * hv;
                float cx = r.X + r.Width * 0.5f, cy = r.Y + r.Height * 0.5f;
                ctx->SetTransform(D2D1::Matrix3x2F::Scale(sc, sc, D2D1::Point2F(cx, cy)) * baseT);
            }
            favoriteTile(ctx, r, i, hv, iconSz);
            if (current() && favoriteTab(i) == selected && (audioPlaying || audioMuted)) {
                RectF ab{r.GetRight() - 19.f, r.Y + 3.f, 16.f, 16.f};
                hit(ab, ACT_TAB_MUTE, selected);
                dot(ctx, ab.X + 8.f, ab.Y + 8.f, 7.5f, audioMuted ? 0xccff5f57 : scaleAlpha(accCol, 0.85f));
                glyph(ctx, audioMuted ? L"\uE74F" : L"\uE767", ab.X + 8.f, ab.Y + 8.f, 8.f, 0xff121018);
            }
            if (hv > 0.005f)
                ctx->SetTransform(baseT);
        }
        top = 107.f + rowPitchF * float((favs.size() + cols - 1) / cols);
    } else {
        top = 100.f;
    }
    RectF spHit{ox + 10.f, top, std::max(60.f, curSideW - 70.f), 27.f};
    hit(spHit, ACT_SPACE_CTX, space);
    glyph(ctx, spaceIconGlyph(spaceIconIndex(space)), ox + 22.f, top + 13.5f, 13.f, accCol);
    label(ctx, spaces[space].name, {ox + 38.f, top, std::max(10.f, curSideW - 96.f), 27.f}, 14.f, 0xfff0eef6,
          true);
    if (closedCount > 0) {
        RectF reBtn{ox + curSideW - 52.f, top + 3.f, 40.f, 21.f};
        hit(reBtn, 23);
        if (over(reBtn))
            box(ctx, reBtn, 6.f, 0x16ffffff);
        label(ctx, L"↺ " + std::to_wstring(closedCount), reBtn, 10.5f, over(reBtn) ? white : muted, false,
              true);
    }
    top += 34.f;
    float bottom = height - 54.f;

    int shownFavs = favLay == 3 ? 0 : int(favs.size());
    bool hasPinned = std::any_of(tabs.begin(), tabs.end(), [](const Page &p) { return p.pinned; });
    bool hasFolders = !folders.empty();

    ctx->PushAxisAlignedClip(D2D1::RectF(ox, top, ox + curSideW, std::max(top + 1.f, bottom)),
                             D2D1_ANTIALIAS_MODE_ALIASED);
    float y = top - offset;
    lastTabSlots.clear();
    lastFolderSlots.clear();
    lastRootPinnedY = -1.f;
    float targetPillY = -1.f;

    if (!hasPinned && !hasFolders) {
        RectF chip{ox + 10.f, y + 2.f, std::max(40.f, curSideW - 20.f), 24.f};
        lastRootPinnedY = y + 2.f;
        if (chip.Y >= top - 4.f && chip.GetBottom() <= bottom + 4.f)
            hit(chip, 6);
        if (over(chip))
            box(ctx, chip, 6.f, 0x0effffff);
        glyph(ctx, folded ? L"\uE76C" : L"\uE70D", ox + 20.f, chip.Y + 12.f, 8.5f, dim);
        label(ctx, T(L"Pinned"), {ox + 30.f, chip.Y, std::max(10.f, curSideW - 72.f), 24.f}, 11.f, muted, true);
        RectF fAdd{ox + curSideW - 32.f, chip.Y + 2.f, 20.f, 20.f};
        if (chip.Y >= top - 4.f && chip.GetBottom() <= bottom + 4.f)
            hit(fAdd, ACT_OPEN_NEW_FOLDER);
        if (over(fAdd))
            box(ctx, fAdd, 5.f, 0x1affffff);
        glyph(ctx, L"\uE710", fAdd.X + 10.f, fAdd.Y + 10.f, 9.5f, dim);
        line(ctx, ox + 14.f, y + 31.f, ox + curSideW - 14.f, y + 31.f, 0x14ffffff);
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
        lastRootPinnedY = y;

        for (int fi = 0; fi < int(folders.size()); fi++) {
            auto &f = folders[fi];
            RectF fg{ox + 10.f, y, curSideW - 20.f, 30.f};
            lastFolderSlots.push_back({fi, f.id, y});
            if (fg.GetBottom() > top && fg.Y < bottom) {
                hit(fg, 26, int(f.id));
                if (over(fg) || (draggingTab && dragDropPinned && dragDropFolder == f.id))
                    box(ctx, fg, 8.f,
                        draggingTab && dragDropFolder == f.id ? scaleAlpha(accCol, 0.20f) : 0x10ffffff);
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
                for (int i = 0; i < int(tabs.size()); i++) {
                    if (!tabs[i].pinned || tabs[i].folderId != f.id || inFavorites(i, shownFavs))
                        continue;
                    lastTabSlots.push_back({i, y, rowH, true, f.id});
                    if (i == selected)
                        targetPillY = y;
                    y += rowPitch;
                }
            }
        }

        bool anyRootPinned = std::any_of(tabs.begin(), tabs.end(), [](const Page &p) {
            if (!p.pinned)
                return false;
            if (p.folderId == 0)
                return true;
            return std::none_of(folders.begin(), folders.end(),
                                [&](const FolderItem &f) { return f.id == p.folderId; });
        });
        if (anyRootPinned) {
            if (!hasFolders) {
                RectF group{ox + 10.f, y, curSideW - 20.f, 32.f};
                if (group.Y >= top && group.GetBottom() <= bottom)
                    hit(group, 6);
                if (over(group))
                    box(ctx, group, 8.f, 0x0effffff);
                glyph(ctx, folded ? L"\uE76C" : L"\uE70D", ox + 20.f, y + 16.f, 9.5f, muted);
                glyph(ctx, L"\uE8B7", ox + 39.f, y + 16.f, 13.f, accCol);
                label(ctx, spaces[space].name, {ox + 54.f, y, curSideW - 80.f, 31.f}, 13.f, 0xffcfced9);
                y += 35.f;
            }
            if (!folded || hasFolders) {
                for (int i = 0; i < int(tabs.size()); i++) {
                    if (!tabs[i].pinned || inFavorites(i, shownFavs))
                        continue;
                    bool inKnownFolder =
                        tabs[i].folderId != 0 &&
                        std::any_of(folders.begin(), folders.end(),
                                    [&](const FolderItem &f) { return f.id == tabs[i].folderId; });
                    if (inKnownFolder)
                        continue;
                    lastTabSlots.push_back({i, y, rowH, true, 0});
                    if (i == selected)
                        targetPillY = y;
                    y += rowPitch;
                }
            }
        }
        line(ctx, ox + 14.f, y + 6.f, ox + curSideW - 14.f, y + 6.f, 0x14ffffff);
        y += 16.f;
    }

    float todayHeaderY = y;
    label(ctx, T(L"Today"), {ox + 14.f, todayHeaderY, curSideW - 28.f, 20.f}, 11.f, muted, true);
    if (std::any_of(tabs.begin(), tabs.end(), [](const Page &p) { return !p.pinned && p.favorite.empty(); })) {
        RectF clear{ox + curSideW - 76.f, todayHeaderY - 1.f, 65.f, 22.f};
        if (clear.Y >= top && clear.GetBottom() <= bottom)
            hit(clear, ACT_CLEAR_TABS);
        if (over(clear))
            box(ctx, clear, 7.f, 0x16ffffff);
        label(ctx, T(L"Clear tabs"), clear, 11.f, over(clear) ? white : muted, false, true);
    }
    float unpinnedY = todayHeaderY + 23.f;
    for (int i = 0; i < int(tabs.size()); i++) {
        if (tabs[i].pinned || inFavorites(i, shownFavs))
            continue;
        lastTabSlots.push_back({i, unpinnedY, rowH, false, 0});
        if (i == selected)
            targetPillY = unpinnedY;
        unpinnedY += rowPitch;
    }

    // Rows slide to their place and new ones fade in. Positions are kept without the scroll offset.
    auto settle = [&](U id, float at) { return glide(Ease::RowY, id, at + offset) - offset; };

    if (targetPillY >= 0.f) {
        if (!tabPillValid || !effectiveAnim()) {
            tabPillSpring.snap(targetPillY);
            tabPillValid = true;
        } else if (std::abs(tabPillSpring.target - targetPillY) > 0.5f) {
            tabPillSpring.target = targetPillY;
            kickAnim();
        }
        // Active tab style: 0 = pill, 1 = bar, 2 = accent tint.
        RectF pill{ox + 10.f, tabPillSpring.pos, std::max(40.f, curSideW - 20.f), rowH};
        int tStyle = std::clamp(settingsState.activeTabStyle, 0, 2);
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
        tabPillValid = false;
    }

    for (auto &slot : lastTabSlots) {
        int i = slot.tabIdx;
        auto &p = tabs[i];
        float indent = slot.folderId != 0 ? 14.f : 0.f;
        RectF r{ox + 10.f + indent, settle(p.id, slot.y), std::max(40.f, curSideW - 20.f - indent), slot.h};
        const float shown = glide(Ease::RowIn, p.id, 1.f, 0.f);
        if (r.GetBottom() <= top || r.Y >= bottom)
            continue;
        bool isSplitPartner = splitActive() && p.id == splitTabId;
        bool hot = over(r) && !draggingTab && (my / dpi) >= top && (my / dpi) < bottom;
        const float lit = glide(Ease::RowHover, p.id, hot && i != selected ? 1.f : 0.f);
        Fade fade(ctx, r, shown, -8.f);
        RectF area = r;
        area.Intersect({ox, top, curSideW, std::max(1.f, bottom - top)});
        hit(area, 1, i);
        if (draggingTab && dragFromIdx == i) {
            box(ctx, r, compact ? 8.f : 10.f, 0x0cffffff);
        } else if (isSplitPartner) {
            box(ctx, r, compact ? 8.f : 10.f, scaleAlpha(accCol, 0.14f));
        }
        if (lit > 0.f)
            box(ctx, r, compact ? 8.f : 10.f, scaleAlpha(0x12ffffff, lit));
        float alphaMul = (draggingTab && dragFromIdx == i) ? 0.4f : 1.f;
        const TabAudio audio = tabAudio(i);
        const bool showAudio = bool(audio);
        drawFaviconOrBrand(ctx, p.host, ox + 28.f + indent, r.Y + slot.h * 0.5f, compact ? 15.f : 17.f);
        glanceBadge(ctx, i, ox + 35.f + indent, r.Y + slot.h*.5f + 6.f);
        float textRightPad = hot ? 106.f : (showAudio ? 88.f : 68.f);
        label(ctx, p.name,
              {ox + 45.f + indent, r.Y, std::max(10.f, curSideW - indent - textRightPad), slot.h - 1.f},
              compact ? 12.f : 13.5f, scaleAlpha(i == selected ? white : soft, alphaMul));
        if (hot) {
            if (i != selected && !showAudio) {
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
        } else if (i == selected && paused) {
            float pulse = 0.55f + 0.45f * (0.5f + 0.5f * sinf(breathPhase));
            glyph(ctx, L"\uE708", ox + curSideW - 27.f, r.Y + slot.h * 0.5f, 13.f, scaleAlpha(accCol, pulse));
        } else if (isSplitPartner) {
            dot(ctx, ox + curSideW - 24.f, r.Y + slot.h * 0.5f, 3.2f, accCol);
        }
    }

    if (draggingTab && dragInsertAt >= top - 4.f && dragInsertAt <= bottom + 4.f) {
        line(ctx, ox + 14.f, dragInsertAt, ox + curSideW - 14.f, dragInsertAt, accCol, 2.2f);
        dot(ctx, ox + 14.f, dragInsertAt, 3.6f, accCol);
    }

    float addY = settle(U(1) << 40, unpinnedY + 3.f);
    RectF add{ox + 10.f, addY, std::max(40.f, curSideW - 20.f), compact ? 31.f : 37.f};
    if (add.Y >= top && add.GetBottom() <= bottom)
        hit(add, 10);
    bool addHot = over(add) || mode == 10;
    if (addHot)
        box(ctx, add, 9.f, 0x14ffffff);
    glyph(ctx, L"\uE710", ox + 28.f, addY + add.Height * 0.5f, 13.f, addHot ? white : muted);
    label(ctx, T(L"New tab"), {ox + 44.f, addY, std::max(10.f, curSideW - 72.f), add.Height - 1.f},
          compact ? 12.f : 13.f, addHot ? white : soft);

    limit = std::max(0.f, addY + 44.f + offset - bottom);
    ctx->PopAxisAlignedClip();

    // Bring a newly selected tab into view.
    if (reveal && targetPillY >= 0.f) {
        reveal = false;
        float at = targetPillY + offset - top, want = std::clamp(offset, at + rowH + 8.f - (bottom - top), at - 8.f);
        scrollTarget = std::clamp(want, 0.f, limit);
        if (!effectiveAnim())
            offset = scrollTarget;
        else if (std::abs(scrollTarget - offset) > 0.2f)
            kickAnim();
    }
    if (offset > limit)
        offset = limit;
    if (scrollTarget > limit)
        scrollTarget = limit;
    bool sbHover = limit > 0.f && (mx / dpi) >= ox + curSideW - 12.f && (mx / dpi) <= ox + curSideW &&
                   (my / dpi) >= top && (my / dpi) <= bottom;
    drawOverlayScrollbar(ctx, ox + curSideW, top, bottom, offset, limit, scrollBarAlpha, scrollThumbW,
                         sbHover);

    // Footer: Settings, Space dots, Downloads.
    float fy = height - 27.f;
    button(ctx, ox + 25.f, fy, L"\uE713", ACT_OPEN_SETTINGS);
    float dotsCenter = ox + curSideW * 0.5f;
    float step = std::min(24.f, 128.f / std::max(1, int(spaces.size())));
    for (int i = 0; i < int(spaces.size()); i++) {
        float x = dotsCenter + (float(i) - (float(spaces.size()) - 1.f) * 0.5f) * step;
        RectF r{x - step * 0.5f, fy - 14.f, step, 28.f};
        hit(r, 3, i);
        DWORD col = spaceAccentColor(spaceAccentIndex(i));
        if (i == space) {
            dot(ctx, x, fy, std::min(10.f, step * 0.42f), scaleAlpha(col, 0.22f));
        } else if (over(r)) {
            dot(ctx, x, fy, std::min(9.f, step * 0.40f), 0x16ffffff);
        }
        dot(ctx, x, fy, i == space ? 4.4f : 3.0f, i == space || over(r) ? col : (col & 0x77ffffff));
    }
    drawDownloadsGlyph(ctx, ox + curSideW - 25.f, fy, accCol);

    if (draggingTab) {
        float gy = std::clamp(my / dpi - 18.f, 8.f, height - 46.f);
        RectF ghost{ox + 12.f, gy, std::max(60.f, curSideW - 24.f), 34.f};
        box(ctx, ghost, 9.f, surface(.18f, .96f), scaleAlpha(accCol, 0.6f));
        drawFaviconOrBrand(ctx, dragHost, ghost.X + 18.f, ghost.Y + 17.f, 15.f);
        label(ctx, dragLabel, {ghost.X + 34.f, ghost.Y, ghost.Width - 44.f, 34.f}, 12.f, white, true);
    }

    ctx->PopAxisAlignedClip();
}

// The dock tracks model indices separately from visible positions. A favorite
// already has its own tile and doesn't take up a second slot in the strip.
static void horizontalBarPaint(ID2D1DeviceContext *ctx) {
    float barH = topBarSpring.pos;
    if (barH <= 12.f)
        return;
    ctx->PushAxisAlignedClip(D2D1::RectF(0.f, 0.f, width, barH), D2D1_ANTIALIAS_MODE_ALIASED);
    DWORD accCol = activeAccentColor();
    float cy = barH * 0.5f;

    RectF spBtn{8.f, cy - 14.f, 30.f, 28.f};
    hit(spBtn, ACT_SPACE_CTX, space);
    box(ctx, spBtn, 9.f, scaleAlpha(accCol, over(spBtn) ? .30f : .15f), scaleAlpha(accCol, .26f));
    glyph(ctx, spaceIconGlyph(spaceIconIndex(space)), 23.f, cy, 14.f, accCol);
    button(ctx, 57.f, cy, L"\uE72B", 53, canBack);
    button(ctx, 84.f, cy, L"\uE72A", 54, canForward);
    button(ctx, 111.f, cy, loading ? L"\uE711" : L"\uE72C", 22, current());

    float x = 136.f, rightStart = width - 178.f;
    float pitch = settingsState.favLayout == 0 ? 38.f : (settingsState.favLayout == 2 ? 28.f : 34.f);
    int shown = settingsState.favLayout == 3 ? 0 :
        std::clamp(int((rightStart - x - 210.f) / pitch), 0, int(favs.size()));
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
    for (int i = 0; i < int(tabs.size()); ++i) {
        if (inFavorites(i, shown))
            continue;
        if (i == selected)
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
        bool dock = settingsState.tabDock;
        bool freeze = dragPending && int(lastHTabSlots.size()) == n &&
                      std::equal(order.begin(), order.end(), lastHTabSlots.begin(),
                                 [](int i, const HTabSlot &sl) { return sl.tabIdx == i; });
        float usable = availW - (n - 1)*gap;
        float activeW = active < 0 ? 0.f : std::min(n == 1 ? 310.f : std::clamp(usable*.30f, 130.f, 244.f),
                                                     usable - (n-1)*26.f);
        int others = n - (active >= 0);
        float rest = std::min(dock ? 34.f : 182.f, (usable - activeW) / std::max(1, others));
        float free = std::max(0.f, usable - activeW - rest*others);
        static int focus = -1;
        static float focusX = -1.f;
        if (!freeze && dock && my >= 0 && my / dpi <= barH && !mode && !contextOpen) {
            if (std::abs(mx / dpi - focusX) > 5.f) {
                focus = -1;
                for (auto &sl : lastHTabSlots)
                    if (mx/dpi >= sl.x && mx/dpi < sl.x + sl.w)
                        focus = sl.tabIdx;
                focusX = mx / dpi;
            }
        } else if (!freeze) {
            focus = -1;
            focusX = -1.f;
        }
        // Expanding a tab only consumes unused space. The active close target stays fixed.
        float extra = dock && focus != selected ? std::min(106.f, free*.5f) : 0.f;
        float start = x + (dock ? free*.5f : 0.f);
        static int lastActive = -1;
        bool reset = int(hTabWidthSprings.size()) != n || !effectiveAnim() || lastActive != active;
        lastActive = active;
        hTabWidthSprings.resize(n);
        float tx = start;
        if (!freeze) {
            lastHTabSlots.clear();
            for (int j = 0; j < n; ++j) {
                int i = order[j];
                float w = j == active ? activeW : rest + (i == focus ? extra : 0.f);
                auto &spring = hTabWidthSprings[j];
                if (reset || j == active || w <= 26.f || spring.pos > rest + free*.5f)
                    spring.snap(w);
                else if (std::abs(spring.target - w) > .1f) {
                    spring.target = w;
                    kickAnim();
                }
                lastHTabSlots.push_back({i, tx, spring.pos});
                tx += (j == active ? activeW : rest) + gap;
            }
            float shiftLeft = 0.f, shiftRight = 0.f;
            for (int j = active-1; j >= 0; --j) {
                auto &sl = lastHTabSlots[j];
                shiftLeft += sl.w - rest;
                sl.x -= shiftLeft;
            }
            for (int j = active+1; j < n; ++j) {
                auto &sl = lastHTabSlots[j];
                sl.x += shiftRight;
                shiftRight += sl.w - rest;
            }
        }
        float activeTargetX = -1.f, activeTargetW = 0.f, lifted = 0.f;
        auto painted = lastHTabSlots;
        for (auto &sl : painted)
            if (draggingTab && sl.tabIdx == dragFromIdx)
                lifted = sl.w + gap;
        for (auto &sl : painted) {
            int i = sl.tabIdx;
            float offset = 0.f;
            if (draggingTab && dragDropTo >= 0) {
                if (i > dragFromIdx && i < dragDropTo)
                    offset = -lifted;
                if (i < dragFromIdx && i >= dragDropTo)
                    offset = lifted;
            }
            if (draggingTab)
                sl.x += glide(Ease::DragShift, tabs[i].id, offset, 0.f);
            if (i == selected && !(draggingTab && i == dragFromIdx)) {
                activeTargetX = sl.x;
                activeTargetW = sl.w;
            }
        }
        // Active tab background follows the gap during a drag.
        if (activeTargetX >= 0.f) {
            RectF pill{activeTargetX, cy - 14.f, activeTargetW, 28.f};
            int tStyle = std::clamp(settingsState.activeTabStyle, 0, 2);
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
            if (draggingTab && i == dragFromIdx)
                continue;
            const auto &p = tabs[i];
            RectF tr{sl.x, cy - 14.f, sl.w, 28.f};
            bool hot = !draggingTab && over(tr);
            bool isAct = (i == selected);
            hit(tr, isAct && !taken ? 11 : 1, i);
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
                bool showZoom = isAct && currentZoomPct != 100 && sl.w > 130.f;
                float rPad = showZoom ? 66.f : ((hot || isAct) && sl.w >= 60.f ? 28.f : 10.f);
                wstring displayTxt = isAct ? (p.name.empty() ? p.host : p.name) : p.name;
                DWORD txtCol = scaleAlpha(isAct ? white : soft, expandT);
                label(ctx, displayTxt, {tr.X + 27.f, tr.Y, std::max(4.f, tr.Width - 27.f - rPad), 27.f},
                      12.f, txtCol, isAct);
                if (showZoom) {
                    RectF zb{tr.GetRight() - 62.f, cy - 9.f, 34.f, 18.f};
                    hit(zb, ACT_ZOOM_RESET);
                    box(ctx, zb, 5.f, 0x16ffffff);
                    label(ctx, std::to_wstring(currentZoomPct) + L"%", zb, 9.2f, accCol, true, true);
                }
                if ((hot || isAct) && sl.w >= 60.f) {
                    RectF xb{tr.GetRight() - 22.f, cy - 10.f, 18.f, 20.f};
                    hit(xb, 2, i);
                    if (over(xb))
                        box(ctx, xb, 6.f, 0x24ffffff);
                    glyph(ctx, L"\uE711", xb.X + 9.f, cy, 9.f, scaleAlpha(muted, expandT));
                } else if (isAct && paused) {
                    glyph(ctx, L"\uE708", tr.GetRight() - 14.f, cy, 10.f, accCol);
                }
            }
        }
        x = lastHTabSlots.back().x + lastHTabSlots.back().w + 6.f;
        if (draggingTab && lifted > gap) {
            float w = lifted - gap;
            float first = lastHTabSlots.front().x;
            float gx = std::clamp(mx / dpi - dragGrab, first, std::max(first, x - 6.f - w));
            RectF ghost{gx, cy - 15.f, w, 30.f};
            box(ctx, ghost, 9.f, surface(.14f), scaleAlpha(accCol,.86f));
            drawFaviconOrBrand(ctx, dragHost, gx + 14.f, cy, 16.f);
            if (w > 56.f)
                label(ctx, dragLabel, {gx+28.f, ghost.Y, w-34.f, ghost.Height}, 12.f, white, true);
        }
    } else {
        lastHTabSlots.clear();
        RectF urlGhost{x, cy - 14.f, std::min(260.f, availW), 28.f};
        hit(urlGhost, 11);
        box(ctx, urlGhost, 9.f, 0x1408060c);
        glyph(ctx, L"\uE721", urlGhost.X + 15.f, cy, 11.5f, dim);
        label(ctx, current() ? tabs[selected].host : welcome::addressHint(), {urlGhost.X + 28.f, urlGhost.Y, urlGhost.Width - 36.f, 27.f},
              12.f, dim);
        x = urlGhost.GetRight() + 4.f;
    }



    // Flat ghost '+' button (New Tab).
    if (!draggingTab && x + 26.f <= rightStart - 6.f) {
        button(ctx, x + 13.f, cy, L"\uE710", 10);
    }

    // Right cluster: │ [🛡] [↓] [⚙]
    line(ctx, rightStart - 4.f, cy - 9.f, rightStart - 4.f, cy + 9.f, 0x1cffffff);
    {
        float sx = rightStart + 14.f;
        RectF sr{sx - 13.f, cy - 13.f, 26.f, 26.f};
        hit(sr, ACT_SHIELD_TOGGLE);
        if (shieldOpen || over(sr))
            box(ctx, sr, 7.f, shieldOpen ? 0x22ffffff : 0x14ffffff);
        DWORD shCol = (!blocking || settingsState.adblockLevel == 0 || currentPageAllowlisted()) ? dim
                      : settingsState.adblockLevel == 1                                          ? 0xffffbd72
                                                                                                 : accCol;
        glyph(ctx, L"\uEA18", sx, cy, 13.5f, shCol);
    }
    drawDownloadsGlyph(ctx, rightStart + 46.f, cy, accCol);
    button(ctx, rightStart + 76.f, cy, L"\uE713", ACT_OPEN_SETTINGS);
    line(ctx, width - 84.f, cy - 9.f, width - 84.f, cy + 9.f, 0x1cffffff);
    drawTrafficDots(ctx, width - 66.f, cy, true);

    ctx->PopAxisAlignedClip();
}

// Centre of the × that appears on the divider between two pages.
static D2D1_POINT_2F splitCloseCentre() { return {splitDividerX, cardRect().Y + 21.f}; }
static bool splitCloseShown() { return splitActive() && !mode && !peekOpen && splitHoverAlpha > 0.15f; }

static void drawSplitDivider(ID2D1DeviceContext *ctx) {
    DWORD accCol = activeAccentColor();
    const RectF card = cardRect();
    // Whisper-thin hairline that blooms into an accent grip on hover.
    float lineW = 1.f + splitHoverAlpha * 1.2f;
    box(ctx, {splitDividerX - lineW * 0.5f, card.Y + 6.f, lineW, std::max(16.f, card.Height - 12.f)}, lineW * 0.5f,
        lerpColor(0x24ffffff, accCol, splitHoverAlpha));
    if (splitHoverAlpha > 0.05f)
        box(ctx, {splitDividerX - 1.5f, card.Y + card.Height * 0.5f - 24.f, 3.f, 48.f}, 1.5f,
            scaleAlpha(accCol, splitHoverAlpha));
    if (splitCloseShown()) {
        auto c = splitCloseCentre();
        RectF r{c.x - 11.f, c.y - 11.f, 22.f, 22.f};
        hit(r, ACT_SPLIT_CLOSE);
        dot(ctx, c.x, c.y, 11.f, over(r) ? 0xffe6524a : surface(.3f));
        glyph(ctx, L"\uE711", c.x, c.y, 9.5f, white);
    }
}

static bool shieldShown() { return shieldOpen && !mode; }
static bool downloadsShown() { return downloadsOpen && !mode; }
static bool contextShown() { return contextOpen && !contextItems.empty() && !mode; }

// Chrome drawn above the live page. The page windows are cut away underneath it.
struct Hole {
    RectF rect;
    float radius;
};
static vector<Hole> chromeHoles() {
    vector<Hole> holes;
    if (mode)
        return holes;
    if (peekOpen) {
        RectF r = peekRect();
        holes.push_back({{r.X - 3.f, r.Y - 3.f, r.Width + 6.f, r.Height + 6.f}, peekRadius() + 3.f});
        holes.push_back({peekButton(0), 15.f});
        holes.push_back({peekButton(1), 15.f});
    }
    if (shieldShown()) {
        computeShieldPopRect();
        holes.push_back({shieldPopRect, 12.f});
    }
    if (downloadsShown()) {
        computeDownloadsPopRect();
        holes.push_back({dlPopRect, 14.f});
    }
    if (contextShown())
        holes.push_back({contextRect, 14.f});
    if (splitCloseShown()) {
        auto c = splitCloseCentre();
        holes.push_back({{c.x - 12.f, c.y - 12.f, 24.f, 24.f}, 12.f});
    }
    return holes;
}
static void renderChromeOnce() {
    layoutPanelOnly();
    // The shadow uses its own render target, so it must be ready before BeginDraw.
    const bool wantModal = mode || modalSpring.pos > 0.004f;
    const RectF modalAt = modalRect();
    if (wantModal && modalAt.Width > 0.f)
        gpu.ensureModalShadow(int(std::round(modalAt.Width)), int(std::round(modalAt.Height)));
    else if (peekOpen && !mode) {
        auto sheet = peekRect();
        gpu.ensureModalShadow(int(std::round(sheet.Width)), int(std::round(sheet.Height)));
    }

    if (!gpu.beginFrame())
        return;
    auto *ctx = gpu.d2dCtx.Get();

    // 1. Live window backdrop: Full Transparent / 1-4 Corner Gradient + Grain + Contrast Scrim.
    drawWindowBackdrop(ctx, width, height);

    hits.clear();
    controls.clear();
    const RectF card = cardRect();
    if (settingsOpen()) {
        settingsRect = card;
        drawSettingsPage(ctx);
    } else if (!IsWindowVisible(panel)) {
        RectF page = card, other;
        if (covering && splitActive())
            splitPanes(card, page, other);
        if (!covering || mode || !drawCover(ctx, page, cardRadius()))
            backdrop(ctx, card);
        if (!welcome::active && !mode && !peekOpen && modalSpring.pos < 0.05f && (paused || failed || !owner)) {
            const float cx = card.X + card.Width * 0.5f, cy = card.Y + card.Height * 0.5f;
            const wchar_t *text = taken ? T(L"Use tab here") : failed ? T(L"Retry") : paused ? T(L"Wake tab") : T(L"New tab");
            const wchar_t *keys = taken ? L"Ctrl H" : failed ? L"Ctrl R" : paused ? L"Ctrl H" : L"Ctrl T";
            RectF action{cx - 108.f, cy - 21.f, 216.f, 42.f}, badge{cx + 48.f, cy - 11.f, 48.f, 22.f};
            box(ctx, action, 21.f, action.Contains(mx / dpi, my / dpi) ? surface(.0f, .78f) : surface(.55f, .52f), scaleAlpha(activeAccentColor(), .32f));
            hit(action, taken ? 16 : failed ? 61 : paused ? 16 : 10);
            float pulse = paused ? 0.65f + 0.35f * (0.5f + 0.5f * sinf(breathPhase)) : 1.f;
            glyph(ctx, failed ? L"\uE72C" : paused ? L"\uE708" : L"\uE710", cx - 84.f, cy, 14.f,
                  scaleAlpha(activeAccentColor(), pulse));
            label(ctx, text, {cx - 65.f, cy - 21.f, 110.f, 41.f}, 13.5f, white, true);
            box(ctx, badge, 11.f, 0x14ffffff);
            label(ctx, keys, badge, 10.5f, muted, false, true);
            if (taken)
                label(ctx, T(L"Open in another window"), {cx - 180.f, cy - 64.f, 360.f, 30.f}, 13.f, muted, false, true);
            if (failed)
                label(ctx, errorText, {cx - 200.f, cy - 70.f, 400.f, 40.f}, 16.5f, white, true, true);
        }
    }
    if (findOpen && !mode)
        drawFindBar(ctx);
    else if (compactFloatPillVisible())
        drawCompactFloatingUrlPill(ctx);
    if (splitActive() && !mode && IsWindowVisible(panel))
        drawSplitDivider(ctx);
    if (peekOpen && !mode)
        drawPeekHeader(ctx);
    if (isHorizontal())
        horizontalBarPaint(ctx);
    else
        sidebarPaint(ctx);

    if (wantModal) // quiet the whole window so the modal stands out
        box(ctx, {0.f, 0.f, width, height}, 0.f, scaleAlpha(0x5c0a090e, std::clamp(modalSpring.pos, 0.f, 1.f)));

    // Blur what is behind an open modal or popover.
    float blurSigma = activeBlurSigma();
    bool wantShield = shieldShown(), wantDl = downloadsShown(), wantCtx = contextShown();
    if ((wantModal || wantShield || wantDl || wantCtx) && blurSigma > 0.5f) {
        hadBlurOverlayLastFrame = true;
        if (gpu.beginOverlayPass()) {
            auto bake = [&](int slot, const RectF &r, float sigma) {
                gpu.bakeBlurSlot(slot, r.X, r.Y, r.Width, r.Height, std::max(1.f, sigma));
            };
            if (wantModal && modalAt.Width > 0.f)
                bake(0, modalAt, blurSigma);
            if (wantShield || wantDl)
                bake(1, wantShield ? shieldPopRect : dlPopRect, blurSigma);
            if (wantCtx)
                bake(2, contextRect, blurSigma * 0.8f);
            gpu.resumeFrame();
        }
    } else if (hadBlurOverlayLastFrame) {
        hadBlurOverlayLastFrame = false;
        gpu.releaseBlurResources();
    }

    if (wantShield)
        drawShieldPopover(ctx);
    if (wantDl)
        drawDownloadsPopover(ctx);
    if (wantCtx)
        drawContextMenu(ctx);
    if (!gpu.solid)
        return;
    // Window outline: always a crisp 1 px hairline while floating, plus the optional Edge sheen on top.
    const bool floating = windowFloating();
    float rimA = activeRimAlpha();
    DWORD rimCol = rimA > 0.01f ? scaleAlpha(0x28ffffff, rimA) : 0;
    if (floating && (rimCol >> 24) < 0x44)
        rimCol = 0x44ffffff;
    if (rimCol) {
        float wRad = floating ? 8.f : 0.f;
        gpu.solid->SetColor(colorFromARGB(rimCol));
        ctx->DrawRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(0.5f, 0.5f, width - 0.5f, height - 0.5f), wRad, wRad),
            gpu.solid.Get(), 1.f);
    }
    if (wantModal) {
        if (mode)
            hits.clear();
        size_t below = hits.size();
        {
            Fade fade(ctx, modalAt, modalSpring.pos, 14.f);
            if (modalVisualMode == MODE_HISTORY)
                drawHistoryModal(ctx);
            else
                drawCommandBar(ctx);
        }
        if (!mode)
            hits.erase(hits.begin() + ptrdiff_t(below), hits.end());
    }

    if (welcome::active)
        welcome::paint(ctx, card);
    if (!gpu.endFrameAndPresent() && gpu.deviceLost && gpu.rebuildDevice()) {
        wallDirty = previewDirty = true;
        renderChromeOnce();
    }
}

static bool inRenderChrome = false;
static void renderChrome() {
    if (!win || !gpu.initialized || minimized || width <= 0.f || height <= 0.f || inRenderChrome)
        return;
    inRenderChrome = true;
    renderChromeOnce();
    endGlideFrame();
    if (glidesMoving())
        kickAnim();
    ValidateRect(win, nullptr);
    inRenderChrome = false;
}
