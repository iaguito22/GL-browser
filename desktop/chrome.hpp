#pragma once
#include "settings_ui.hpp"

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
constexpr int ACT_PEEK_BACK = 188;
constexpr int ACT_PEEK_FWD = 189;
constexpr int ACT_PEEK_RELOAD = 190;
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
    return modalVisualMode == MODE_SETTINGS ? settingsRect : modalVisualMode == MODE_HISTORY ? historyRect : modal;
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
    redraw();
}
static void openContextMenu(float x, float y, vector<ContextItem> items) {
    if (items.empty())
        return;
    float menuW = isHorizontal() ? 214.f : std::min(214.f, std::max(172.f, side - 16.f));
    float menuH = 12.f + float(items.size()) * 29.f;
    float minX = isHorizontal() ? 8.f : (sidebarOriginX() + 8.f);
    float maxX = isHorizontal() ? std::max(8.f, width - menuW - 8.f)
                                : std::max(minX, sidebarOriginX() + side - menuW - 8.f);
    float mx0 = std::clamp(x, minX, maxX);
    float my0 = std::clamp(y, isHorizontal() ? (HORIZ_BAR_H + 6.f) : 8.f,
                           std::max(8.f, height - menuH - 12.f));
    contextRect = {mx0, my0, menuW, menuH};
    contextItems = std::move(items);
    shieldOpen = downloadsOpen = false;
    showPopover(contextOpen);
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
    if (spaces.size() < 9)
        items.push_back({7, 0, L"New Space", L"", L"\uE710", false});
    items.push_back({ACT_SPACE_RENAME, spaceIdx, L"Rename Space", L"", L"\uE70F", false});
    items.push_back({ACT_SPACE_CUSTOMIZE, spaceIdx, L"Customize Icon / Theme", L"", L"\uE790", false});
    if (spaces.size() > 1)
        items.push_back({ACT_SPACE_DELETE, spaceIdx, L"Delete Space", L"", L"\uE74D", true});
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
    if (mode == MODE_SETTINGS) {
        float mw = std::min(width - 56.f, 780.f), mh = settingsMaxHeight();
        settingsRect = {(width - mw) * 0.5f, (height - mh) * 0.5f, mw, mh};
        redraw();
        return;
    }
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
            add(5, selected, tabs[selected].pinned ? L"Unpin tab" : L"Pin tab", L"Pinned folder", L"\uE718");
            bool saved = std::any_of(favs.begin(), favs.end(), [](auto &p) { return p.url == tabs[selected].url; });
            if (saved || favs.size() < 8)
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
            add(12, 0, sidebar ? L"Hide sidebar" : L"Show sidebar", L"Ctrl + S", L"\uE700");
            add(ACT_OPEN_NEW_FOLDER, 0, L"New pinned folder", L"Organize pinned tabs", L"\uE8F4");
            add(19, 0, L"Rename space", spaces[space].name, L"\uE70F");
            add(18, 0, L"Clear history", L"Forget every visited page", L"\uE74D");
        }
        for (int i = 0; i < int(spaces.size()); i++)
            if (i != space)
                add(3, i, L"Switch space · " + spaces[i].name, L"Ctrl + " + std::to_wstring(i + 1), L"\uE81E");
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
    if (kind == MODE_SETTINGS) {
        settingsFit = settingsOffset = settingsScrollTarget = 0.f;
        SetFocus(win);
        ShowWindow(edit, SW_HIDE);
    } else {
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
    }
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
    drawModalSurface(ctx, m, 14.f, glassScaled(0xb4171420), glassScaled(0xb40e0c14));

    float x = m.X, y = m.Y;
    const int kind = modalVisualMode;
    glyph(ctx, L"\uE721", x + 29.f, y + 31.f, 17.5f, muted);
    drawField(ctx, edit, {x + 52.f, y + 14.f, std::max(10.f, m.Width - 140.f), 34.f}, 17.5f,
              kind == MODE_ACTIONS ? L"Search actions"
              : kind == 19         ? L"Space name"
              : kind == 92         ? L"New pinned folder name"
              : kind == 93         ? L"Rename pinned folder"
                                   : L"Search with " + wstring(searchEngineName(settingsState.searchEngine)) +
                                         L" or enter address");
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
    drawFrostedSurface(ctx, pop, 12.f, 1, 0xf514121b, 0xe8161320, 0xee100e17);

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

static void computeDownloadsPopRect() {
    float h = downloads::items.empty() ? 108.f : std::min(300.f, 82.f + float(downloads::items.size()) * 54.f);
    if (isHorizontal() || side < 160.f) {
        dlPopRect = {std::max(10.f, width - 276.f), isHorizontal() ? HORIZ_BAR_H + 6.f : 12.f, 264.f, h};
    } else {
        dlPopRect = {sidebarOriginX() + 10.f, std::max(16.f, height - 52.f - h), std::max(180.f, side - 20.f), h};
    }
}

static void drawDownloadsPopover(ID2D1DeviceContext *ctx) {
    DWORD accCol = activeAccentColor();
    RectF pop = dlPopRect;
    Fade fade(ctx, pop, popSpring.pos, isHorizontal() ? -8.f : 8.f);
    hit(pop, ACT_NONE);
    drawFrostedSurface(ctx, pop, 12.f, 1, 0xf514121b, 0xe8161320, 0xee100e17);

    glyph(ctx, L"\uE896", pop.X + 20.f, pop.Y + 20.f, 14.f, accCol);
    label(ctx, L"Downloads", {pop.X + 35.f, pop.Y + 8.f, 110.f, 24.f}, 13.f, white, true);
    if (!downloads::items.empty()) {
        RectF clr{pop.GetRight() - 88.f, pop.Y + 9.f, 78.f, 22.f};
        hit(clr, ACT_DL_CLEAR);
        box(ctx, clr, 6.f, clr.Contains(mx / dpi, my / dpi) ? 0x22ffffff : 0x10ffffff);
        label(ctx, L"Clear done", clr, 10.f, muted, true, true);
    }
    line(ctx, pop.X + 10.f, pop.Y + 38.f, pop.GetRight() - 10.f, pop.Y + 38.f, 0x1cffffff);

    if (downloads::items.empty()) {
        label(ctx, L"No downloads yet", {pop.X, pop.Y + 46.f, pop.Width, 48.f}, 12.f, dim, false, true);
        return;
    }

    float y = pop.Y + 44.f;
    for (int i = 0; i < int(downloads::items.size()) && y + 50.f <= pop.GetBottom() - 6.f; i++) {
        const auto &it = downloads::items[i];
        RectF row{pop.X + 8.f, y, pop.Width - 16.f, 48.f};
        box(ctx, row, 8.f, 0x10ffffff, 0x14ffffff);
        label(ctx, it.filename, {row.X + 10.f, row.Y + 4.f, row.Width - 74.f, 20.f}, 11.5f, white, true);
        wstring meta;
        if (it.state == 0) {
            meta = downloads::formatBytes(it.received);
            if (it.total > 0)
                meta += L" / " + downloads::formatBytes(it.total);
        } else if (it.state == 2) {
            meta = L"Complete · " + downloads::formatBytes(it.received);
        } else {
            meta = L"Interrupted";
        }
        label(ctx, meta, {row.X + 10.f, row.Y + 23.f, row.Width - 74.f, 16.f}, 10.f,
              it.state != 0 && it.state != 2 ? 0xffff8f8a : muted);

        if (it.state == 0) {
            float prog = it.total > 0 ? std::clamp(float(double(it.received) / double(it.total)), 0.04f, 1.f)
                                      : 0.35f;
            box(ctx, {row.X + 10.f, row.GetBottom() - 6.f, row.Width - 20.f, 3.f}, 1.5f, 0x22ffffff);
            box(ctx, {row.X + 10.f, row.GetBottom() - 6.f, (row.Width - 20.f) * prog, 3.f}, 1.5f, accCol);
            RectF cb{row.GetRight() - 28.f, row.Y + 11.f, 22.f, 22.f};
            hit(cb, ACT_DL_CANCEL, i);
            box(ctx, cb, 6.f, cb.Contains(mx / dpi, my / dpi) ? 0x36ff5f57 : 0x16ffffff);
            glyph(ctx, L"\uE711", cb.X + 11.f, cb.Y + 11.f, 9.5f, white);
        } else if (it.state == 2) {
            RectF ob{row.GetRight() - 56.f, row.Y + 11.f, 24.f, 24.f};
            RectF fb{row.GetRight() - 28.f, row.Y + 11.f, 24.f, 24.f};
            hit(ob, ACT_DL_OPEN, i);
            hit(fb, ACT_DL_FOLDER, i);
            box(ctx, ob, 6.f, ob.Contains(mx / dpi, my / dpi) ? 0x26ffffff : 0x14ffffff);
            box(ctx, fb, 6.f, fb.Contains(mx / dpi, my / dpi) ? 0x26ffffff : 0x14ffffff);
            glyph(ctx, L"\uE8A7", ob.X + 12.f, ob.Y + 12.f, 10.5f, white);
            glyph(ctx, L"\uE8B7", fb.X + 12.f, fb.Y + 12.f, 10.5f, muted);
        }
        y += 54.f;
    }
}

static void drawHistoryModal(ID2D1DeviceContext *ctx) {
    DWORD accCol = activeAccentColor();
    const RectF m = historyRect;
    drawModalSurface(ctx, m, 16.f, 0xcc15121c, 0xd40e0c14);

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

static void drawCompactFloatingUrlPill(ID2D1DeviceContext *ctx) {
    DWORD accCol = activeAccentColor();
    float leftEdge = isRightSidebar() ? 8.f : side;
    float rightEdge = isRightSidebar() ? (width - side) : (width - 8.f);
    float avail = std::max(180.f, rightEdge - leftEdge);
    float pw = std::min(380.f, avail * 0.65f);
    RectF pill{leftEdge + (avail - pw) * 0.5f, 8.f, pw, 26.f};
    hit(pill, 11);
    box(ctx, pill, 13.f, 0xcc181520, 0x20ffffff);
    topSheen(ctx, pill, 13.f, 0x1affffff);
    glyph(ctx, current() ? (tabs[selected].url.rfind(L"https:", 0) == 0 ? L"\uE72E" : L"\uE946") : L"\uE721",
          pill.X + 16.f, pill.Y + 13.f, 11.f, current() ? muted : dim);
    label(ctx, current() ? tabs[selected].host : L"Search or enter address",
          {pill.X + 28.f, pill.Y, pill.Width - 64.f, 25.f}, 11.5f, current() ? white : muted, false, true);
    RectF sh{pill.GetRight() - 28.f, pill.Y + 2.f, 24.f, 22.f};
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
    box(ctx, bar, rad, flush ? 0xee13111a : 0xd8181620, flush ? 0 : 0x22ffffff);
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

static void drawPeekHeader(ID2D1DeviceContext *ctx) {
    DWORD accCol = activeAccentColor();
    const RectF r = peekRect();
    const float px0 = r.X, py0 = r.Y, pw = r.Width;
    RectF frame{px0 - 6.f, py0 - 6.f, pw + 12.f, r.Height + 12.f};
    box(ctx, frame, 16.f, 0xe815131d, 0x3cffffff);
    topSheen(ctx, frame, 16.f, 0x2affffff);

    drawFaviconOrBrand(ctx, peekHost, px0 + 16.f, py0 + 19.f, 18.f);
    // Glance navigation buttons (← → ↻).
    RectF pb{px0 + 34.f, py0 + 8.f, 24.f, 22.f};
    RectF pf{px0 + 60.f, py0 + 8.f, 24.f, 22.f};
    RectF pr{px0 + 86.f, py0 + 8.f, 24.f, 22.f};
    if (peekCanBack)
        hit(pb, ACT_PEEK_BACK);
    if (peekCanFwd)
        hit(pf, ACT_PEEK_FWD);
    hit(pr, ACT_PEEK_RELOAD);
    if (peekCanBack && pb.Contains(mx / dpi, my / dpi))
        box(ctx, pb, 6.f, 0x20ffffff);
    if (peekCanFwd && pf.Contains(mx / dpi, my / dpi))
        box(ctx, pf, 6.f, 0x20ffffff);
    if (pr.Contains(mx / dpi, my / dpi))
        box(ctx, pr, 6.f, 0x20ffffff);
    glyph(ctx, L"\uE72B", pb.X + 12.f, pb.Y + 11.f, 11.5f, peekCanBack ? white : dim);
    glyph(ctx, L"\uE72A", pf.X + 12.f, pf.Y + 11.f, 11.5f, peekCanFwd ? white : dim);
    glyph(ctx, L"\uE72C", pr.X + 12.f, pr.Y + 11.f, 11.5f, muted);

    label(ctx, peekTitle, {px0 + 118.f, py0 + 3.f, std::max(40.f, pw - 296.f), 19.f}, 12.5f, white, true);
    label(ctx, peekHost, {px0 + 118.f, py0 + 21.f, std::max(40.f, pw - 296.f), 14.f}, 10.5f, muted);

    RectF expBtn{px0 + pw - 164.f, py0 + 6.f, 122.f, 26.f};
    RectF clsBtn{px0 + pw - 34.f, py0 + 6.f, 28.f, 26.f};
    hit(expBtn, ACT_PEEK_EXPAND);
    hit(clsBtn, ACT_PEEK_CLOSE);
    box(ctx, expBtn, 7.f, lerpColor(0x20ffffff, accCol, 0.25f), scaleAlpha(accCol, 0.5f));
    label(ctx, L"Expand to Tab", expBtn, 11.5f, white, true, true);
    box(ctx, clsBtn, 7.f, clsBtn.Contains(mx / dpi, my / dpi) ? 0x44ff5f57 : 0x1affffff);
    glyph(ctx, L"\uE711", clsBtn.X + 14.f, clsBtn.Y + 13.f, 10.5f, white);
}

static void drawContextMenu(ID2D1DeviceContext *ctx) {
    Fade fade(ctx, contextRect, popSpring.pos, -8.f);
    hit(contextRect, ACT_NONE);
    drawFrostedSurface(ctx, contextRect, 11.f, 2, 0xee191722, 0xe01a1724, 0xe812101a, 0x36ffffff,
                       0x22ffffff);
    for (int i = 0; i < int(contextItems.size()); i++) {
        auto &it = contextItems[i];
        RectF r{contextRect.X + 6.f, contextRect.Y + 6.f + float(i) * 29.f, contextRect.Width - 12.f, 27.f};
        hit(r, ACT_CTX_ITEM, i);
        bool hot = r.Contains(mx / dpi, my / dpi);
        if (hot)
            box(ctx, r, 7.f, it.danger ? 0x36ff5f57 : 0x22ffffff);
        if (it.icon)
            glyph(ctx, it.icon, r.X + 14.f, r.Y + 13.5f, 12.f, it.danger ? 0xffff8f8a : muted);
        label(ctx, it.label, {r.X + (it.icon ? 28.f : 10.f), r.Y, r.Width - 32.f, 27.f}, 11.5f,
              it.danger ? 0xffff9b97 : white);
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
        button(ctx, ox + 24.f, 26.f, L"\uE700", 12);
        button(ctx, ox + 58.f, 26.f, L"\uE72B", 53, canBack);
        button(ctx, ox + 88.f, 26.f, L"\uE72A", 54, canForward);
        button(ctx, ox + 118.f, 26.f, loading ? L"\uE711" : L"\uE72C", 22, current());
        drawTrafficDots(ctx, ox + curSideW - 64.f, 26.f, true);
    } else {
        drawTrafficDots(ctx, ox + 20.f, 26.f, false);
        button(ctx, ox + 100.f, 26.f, L"\uE700", 12);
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
    float rightPad = showZoom ? 124.f : 86.f;
    label(ctx, current() ? tabs[selected].host : L"Search or enter address",
          {ox + 41.f, 49.f, std::max(10.f, curSideW - rightPad), 37.f}, 13.f, current() ? white : muted);
    if (showZoom) {
        RectF zb{ox + curSideW - 84.f, 57.f, 38.f, 22.f};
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

    // Favorites layout: 0 = grid (3x2), 1 = strip (6x1), 2 = hidden.
    float top = 99.f;
    int favLay = std::clamp(settingsState.favLayout, 0, 2);
    if (favLay == 0 && !favs.empty()) {
        int cols = favs.size() > 6 ? 4 : 3;
        float fw = (curSideW - 20.f - 7.f * float(cols - 1)) / float(cols);
        D2D1_MATRIX_3X2_F baseT{};
        ctx->GetTransform(&baseT);
        for (int i = 0; i < int(favs.size()); i++) {
            RectF r{ox + 10.f + float(i % cols) * (fw + 7.f), 99.f + float(i / cols) * 59.f, fw, 52.f};
            hit(r, 4, i);
            float hv = i < 8 ? favHover[i] : (over(r) ? 1.f : 0.f);
            if (hv > 0.005f) {
                float sc = 1.f + 0.045f * hv;
                float cx = r.X + r.Width * 0.5f, cy = r.Y + r.Height * 0.5f;
                ctx->SetTransform(D2D1::Matrix3x2F::Scale(sc, sc, D2D1::Point2F(cx, cy)) * baseT);
            }
            box(ctx, r, 11.f, lerpColor(0x14ffffff, 0x26ffffff, hv));
            if (hv > 0.05f)
                topSheen(ctx, r, 11.f, scaleAlpha(0x28ffffff, hv));
            drawFaviconOrBrand(ctx, favs[i].host, r.X + fw * 0.5f, r.Y + 26.f, 20.f);
            if (current() && favs[i].host == tabs[selected].host && (audioPlaying || audioMuted)) {
                RectF ab{r.GetRight() - 19.f, r.Y + 3.f, 16.f, 16.f};
                hit(ab, ACT_TAB_MUTE);
                dot(ctx, ab.X + 8.f, ab.Y + 8.f, 7.5f, audioMuted ? 0xccff5f57 : scaleAlpha(accCol, 0.85f));
                glyph(ctx, audioMuted ? L"\uE74F" : L"\uE767", ab.X + 8.f, ab.Y + 8.f, 8.f, 0xff121018);
            }
            if (hv > 0.005f)
                ctx->SetTransform(baseT);
        }
        top = 107.f + 59.f * float((favs.size() + cols - 1) / cols);
    } else if (favLay == 1 && !favs.empty()) {
        int cnt = int(favs.size());
        float fw = (curSideW - 20.f - 4.f * float(std::max(0, cnt - 1))) / float(std::max(1, cnt));
        for (int i = 0; i < cnt; i++) {
            RectF r{ox + 10.f + float(i) * (fw + 4.f), 97.f, fw, 32.f};
            hit(r, 4, i);
            float hv = i < 8 ? favHover[i] : (over(r) ? 1.f : 0.f);
            box(ctx, r, 9.f, lerpColor(0x10ffffff, 0x24ffffff, hv));
            drawFaviconOrBrand(ctx, favs[i].host, r.X + fw * 0.5f, r.Y + 16.f, 16.f);
        }
        top = 139.f;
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
        label(ctx, L"Pinned", {ox + 30.f, chip.Y, std::max(10.f, curSideW - 72.f), 24.f}, 11.f, muted, true);
        RectF fAdd{ox + curSideW - 32.f, chip.Y + 2.f, 20.f, 20.f};
        if (chip.Y >= top - 4.f && chip.GetBottom() <= bottom + 4.f)
            hit(fAdd, ACT_OPEN_NEW_FOLDER);
        if (over(fAdd))
            box(ctx, fAdd, 5.f, 0x1affffff);
        glyph(ctx, L"\uE710", fAdd.X + 10.f, fAdd.Y + 10.f, 9.5f, dim);
        line(ctx, ox + 14.f, y + 31.f, ox + curSideW - 14.f, y + 31.f, 0x14ffffff);
        y += 38.f;
    } else {
        label(ctx, L"Pinned", {ox + 14.f, y, curSideW - 56.f, 20.f}, 11.f, muted, true);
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
                    if (!tabs[i].pinned || tabs[i].folderId != f.id)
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
                    if (!tabs[i].pinned)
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
    label(ctx, L"Today", {ox + 14.f, todayHeaderY, curSideW - 28.f, 20.f}, 11.f, muted, true);
    float unpinnedY = todayHeaderY + 23.f;
    for (int i = 0; i < int(tabs.size()); i++) {
        if (tabs[i].pinned)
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
        bool showAudio = (i == selected && (audioPlaying || audioMuted));
        drawFaviconOrBrand(ctx, p.host, ox + 28.f + indent, r.Y + slot.h * 0.5f, compact ? 15.f : 17.f);
        float textRightPad = hot ? 130.f : (showAudio ? 88.f : 68.f);
        label(ctx, p.name,
              {ox + 45.f + indent, r.Y, std::max(10.f, curSideW - indent - textRightPad), slot.h - 1.f},
              compact ? 12.f : 13.5f, scaleAlpha(i == selected ? white : soft, alphaMul));
        if (hot) {
            if (i != selected) {
                glyph(ctx, L"\uE740", ox + curSideW - 76.f, r.Y + slot.h * 0.5f, 11.5f,
                      isSplitPartner ? accCol : muted);
                hit({ox + curSideW - 88.f, r.Y + 3.f, 22.f, slot.h - 6.f}, 35, i);
            } else if (showAudio) {
                glyph(ctx, audioMuted ? L"\uE74F" : L"\uE767", ox + curSideW - 76.f, r.Y + slot.h * 0.5f,
                      12.f, audioMuted ? 0xffff8f8a : accCol);
                hit({ox + curSideW - 88.f, r.Y + 3.f, 22.f, slot.h - 6.f}, ACT_TAB_MUTE);
            }
            glyph(ctx, L"\uE718", ox + curSideW - 52.f, r.Y + slot.h * 0.5f, 12.f, muted);
            hit({ox + curSideW - 64.f, r.Y + 3.f, 24.f, slot.h - 6.f}, 5, i);
            glyph(ctx, L"\uE711", ox + curSideW - 27.f, r.Y + slot.h * 0.5f, 11.f);
            hit({ox + curSideW - 39.f, r.Y + 3.f, 25.f, slot.h - 6.f}, 2, i);
        } else if (showAudio) {
            RectF ab{ox + curSideW - 38.f, r.Y + 3.f, 24.f, slot.h - 6.f};
            hit(ab, ACT_TAB_MUTE);
            glyph(ctx, audioMuted ? L"\uE74F" : L"\uE767", ab.X + 12.f, ab.Y + ab.Height * 0.5f, 12.f,
                  audioMuted ? 0xffff8f8a : accCol);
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
    label(ctx, L"New Tab", {ox + 44.f, addY, std::max(10.f, curSideW - 72.f), add.Height - 1.f},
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
        box(ctx, ghost, 9.f, 0xdc1e1b28, scaleAlpha(accCol, 0.6f));
        drawFaviconOrBrand(ctx, dragHost, ghost.X + 18.f, ghost.Y + 17.f, 15.f);
        label(ctx, dragLabel, {ghost.X + 34.f, ghost.Y, ghost.Width - 44.f, 34.f}, 12.f, white, true);
    }

    ctx->PopAxisAlignedClip();
}

// Top layout: one 40 px row.
// [• • •]  [← → ↻]  [Space Icon]  [Favs icons]  │  [Tab1] [ACTIVE = inline URL bar!] [Tab3] [+]  │  [🛡] [↓] [⚙]
static void horizontalBarPaint(ID2D1DeviceContext *ctx) {
    float barH = topBarSpring.pos;
    if (barH <= 12.f)
        return;
    ctx->PushAxisAlignedClip(D2D1::RectF(0.f, 0.f, width, barH), D2D1_ANTIALIAS_MODE_ALIASED);
    DWORD accCol = activeAccentColor();
    float cy = barH * 0.5f;

    // Left: navigation and Space icon. The window buttons are on the far right.
    button(ctx, 20.f, cy, L"\uE72B", 53, canBack);
    button(ctx, 46.f, cy, L"\uE72A", 54, canForward);
    button(ctx, 72.f, cy, loading ? L"\uE711" : L"\uE72C", 22, current());

    RectF spBtn{90.f, cy - 13.f, 26.f, 26.f};
    hit(spBtn, ACT_SPACE_CTX, space);
    if (over(spBtn))
        box(ctx, spBtn, 7.f, 0x16ffffff);
    glyph(ctx, spaceIconGlyph(spaceIconIndex(space)), 103.f, cy, 13.f, accCol);

    float x = 122.f;
    // Right cluster reserved width: [🛡] [↓] [⚙] │ [Min] [Max] [Close]
    float rightStart = width - 178.f;

    // Favorites, if there is room.
    int maxFavsFit = int((rightStart - x - 340.f) / 28.f);
    if (settingsState.favLayout != 2 && !favs.empty() && maxFavsFit > 0) {
        int showFavs = std::min(int(favs.size()), std::min(6, maxFavsFit));
        for (int i = 0; i < showFavs; i++) {
            RectF fr{x, cy - 13.f, 26.f, 26.f};
            hit(fr, 4, i);
            if (over(fr))
                box(ctx, fr, 7.f, 0x14ffffff);
            drawFaviconOrBrand(ctx, favs[i].host, fr.X + 13.f, cy, 15.f);
            x += 28.f;
        }
        x += 4.f;
    }

    line(ctx, x, cy - 9.f, x, cy + 9.f, 0x1cffffff);
    x += 8.f;

    // Tabs rest as 32 px icons. With the pointer on the strip they open so their titles can be read.
    float stripRight = rightStart - 41.f;
    float availW = std::max(60.f, stripRight - x);
    int n = int(tabs.size());
    if (n > 0) {
        constexpr float kGap = 4.f;
        constexpr float kIconW = 32.f;
        float totalGap = float(std::max(0, n - 1)) * kGap;
        bool barHover = !mode && !contextOpen && mx >= 0 && my >= 0 && (my / dpi) <= barH + 8.f &&
                        (mx / dpi) >= x - 16.f && (mx / dpi) <= stripRight + 24.f;
        float mxDip = mx / dpi;
        // A short grace period, so a small slip off the strip does not close them.
        static double openUntil = 0.0;
        static int focus = -1;
        static float focusX = -1.f;
        if (barHover) {
            openUntil = nowSec() + 0.25;
            // Only a pointer that moves picks another tab: tabs sliding under a still one must not.
            if (std::abs(mxDip - focusX) > 6.f)
                for (const auto &sl : lastHTabSlots)
                    if (mxDip >= sl.x && mxDip < sl.x + sl.w) {
                        focus = sl.tabIdx;
                        focusX = mxDip;
                    }
        }
        const bool dock = settingsState.tabDock;
        const bool open = dock && nowSec() < openUntil;
        if (open && !barHover)
            SetTimer(win, TIMER_REPAINT, UINT((openUntil - nowSec()) * 1000.0) + 20u, nullptr);
        if (!open) {
            focus = -1;
            focusX = -1.f;
        }

        // Resize per-tab width springs cleanly when tab count changes.
        if (int(hTabWidthSprings.size()) != n) {
            hTabWidthSprings.resize(size_t(n));
            hTabPrevCenters.resize(size_t(n), x + kIconW * 0.5f);
            float seedX = x;
            for (int i = 0; i < n; i++) {
                float w0 = (i == selected) ? std::clamp(availW * 0.34f, 168.f, 290.f) : kIconW;
                hTabWidthSprings[size_t(i)] = Spring{w0, 0.f, w0, 460.f, 38.f, 0.35f};
                hTabPrevCenters[size_t(i)] = seedX + w0 * 0.5f;
                seedX += w0 + kGap;
            }
        }

        const float activeW = (n == 1) ? std::min(availW, 320.f) : std::clamp(availW * 0.3f, 168.f, 260.f);
        // The tab under the pointer and one on each side open. The strip is centred and anchored on that
        // tab's resting centre, so it grows both ways and the tab being aimed at stays put.
        const bool pick = open && focus >= 0 && focus < n;
        const auto opens = [&](int i) { return pick && i >= 0 && i < n && i != selected && std::abs(i - focus) <= 1; };
        const float restTotal = activeW + float(n - 1) * kIconW + totalGap;
        const float openW = std::clamp(kIconW + (availW - restTotal) / 3.f, 96.f, 150.f);
        vector<float> tgtW(size_t(n), kIconW);
        float sumTgt = 0.f;
        for (int i = 0; i < n; i++) {
            if (i == selected)
                tgtW[size_t(i)] = activeW;
            else if (opens(i))
                tgtW[size_t(i)] = openW;
            else if (!dock) // plain tabs stay wide, and narrow only once the strip is full
                tgtW[size_t(i)] = std::clamp((availW - totalGap - activeW) / float(n - 1), kIconW, 180.f);
            sumTgt += tgtW[size_t(i)];
        }
        float maxSum = std::max(float(n) * 24.f, availW - totalGap);
        if (sumTgt > maxSum && sumTgt > 0.01f) {
            float scale = maxSum / sumTgt;
            for (int i = 0; i < n; i++)
                tgtW[size_t(i)] = std::max(24.f, tgtW[size_t(i)] * scale);
        }

        bool anyNeedKick = false;
        for (int i = 0; i < n; i++) {
            auto &sp = hTabWidthSprings[size_t(i)];
            if (!effectiveAnim()) {
                sp.snap(tgtW[size_t(i)]);
            } else if (std::abs(sp.target - tgtW[size_t(i)]) > 0.5f) {
                sp.target = tgtW[size_t(i)];
                anyNeedKick = true;
            }
        }
        // Where the strip starts. It moves on a spring like the widths, so the anchored tab holds still.
        float startX = x;
        if (dock) {
            startX = x + (availW - restTotal) * 0.5f;
            if (pick)
                startX -= (opens(focus - 1) ? openW - kIconW : 0.f) +
                          (opens(focus) ? (openW - kIconW) * 0.5f : 0.f);
            float total = totalGap;
            for (float w : tgtW)
                total += w;
            startX = std::max(x, std::min(startX, stripRight - total));
        }
        if (!effectiveAnim() || !dock || hTabStartSpring.target <= 0.f) {
            hTabStartSpring = Spring{startX, 0.f, startX, 460.f, 38.f, 0.35f};
        } else if (std::abs(hTabStartSpring.target - startX) > 0.5f) {
            hTabStartSpring.target = startX;
            anyNeedKick = true;
        }
        if (anyNeedKick)
            kickAnim();

        lastHTabSlots.clear(); // kept until here: the pointer is matched against the last frame
        float tx = dock ? std::max(x, hTabStartSpring.pos) : x;
        float activeTargetX = -1.f, activeTargetW = 0.f;
        for (int i = 0; i < n; i++) {
            float tw = std::max(24.f, hTabWidthSprings[size_t(i)].pos);
            if (tx + tw > stripRight + 1.f)
                tw = std::max(0.f, stripRight - tx);
            if (tw < 20.f)
                break;
            lastHTabSlots.push_back({i, tx, tw});
            hTabPrevCenters[size_t(i)] = tx + tw * 0.5f;
            if (i == selected) {
                activeTargetX = tx;
                activeTargetW = tw;
            }
            tx += tw + kGap;
        }

        // Gliding whisper-soft active tab pill.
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

        for (const auto &sl : lastHTabSlots) {
            int i = sl.tabIdx;
            const auto &p = tabs[i];
            RectF tr{sl.x, cy - 14.f, sl.w, 28.f};
            bool hot = over(tr);
            bool isAct = (i == selected);
            hit(tr, isAct ? 11 : 1, i);
            if (!isAct)
                box(ctx, tr, 9.f, hot ? 0x1affffff : 0x0bffffff);

            // The icon moves from the centre to the left as the tab widens.
            float expandT = std::clamp((sl.w - 34.f) / 34.f, 0.f, 1.f);
            float iconX = tr.X + tr.Width * 0.5f * (1.f - expandT) + 14.f * expandT;
            drawFaviconOrBrand(ctx, p.host, iconX, cy, 15.f);

            if (expandT > 0.08f) {
                bool showZoom = isAct && currentZoomPct != 100 && sl.w > 130.f;
                float rPad = showZoom ? 62.f : (hot && !isAct && sl.w >= 76.f ? 26.f : 10.f);
                wstring displayTxt = isAct ? (p.name.empty() ? p.host : p.name) : p.name;
                DWORD txtCol = scaleAlpha(isAct ? white : soft, expandT);
                label(ctx, displayTxt, {tr.X + 27.f, tr.Y, std::max(4.f, tr.Width - 27.f - rPad), 27.f},
                      12.f, txtCol, isAct);
                if (showZoom) {
                    RectF zb{tr.GetRight() - 56.f, cy - 9.f, 34.f, 18.f};
                    hit(zb, ACT_ZOOM_RESET);
                    box(ctx, zb, 5.f, 0x16ffffff);
                    label(ctx, std::to_wstring(currentZoomPct) + L"%", zb, 9.2f, accCol, true, true);
                }
                if (hot && !isAct && sl.w >= 76.f) {
                    RectF xb{tr.GetRight() - 22.f, cy - 10.f, 18.f, 20.f};
                    hit(xb, 2, i);
                    glyph(ctx, L"\uE711", xb.X + 9.f, cy, 9.f, scaleAlpha(muted, expandT));
                } else if (isAct && paused) {
                    glyph(ctx, L"\uE708", tr.GetRight() - 14.f, cy, 10.f, accCol);
                }
            }
        }
        x = tx + 2.f;
    } else {
        RectF urlGhost{x, cy - 14.f, std::min(260.f, availW), 28.f};
        hit(urlGhost, 11);
        box(ctx, urlGhost, 9.f, 0x1408060c);
        glyph(ctx, L"\uE721", urlGhost.X + 15.f, cy, 11.5f, dim);
        label(ctx, L"Search or enter address", {urlGhost.X + 28.f, urlGhost.Y, urlGhost.Width - 36.f, 27.f},
              12.f, dim);
        x = urlGhost.GetRight() + 4.f;
    }

    if (draggingTab && dragInsertAt >= 0.f)
        line(ctx, dragInsertAt, cy - 12.f, dragInsertAt, cy + 12.f, accCol, 2.2f);

    // Flat ghost '+' button (New Tab).
    if (x + 26.f <= rightStart - 6.f) {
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
        dot(ctx, c.x, c.y, 11.f, over(r) ? 0xffe6524a : 0xff24212e);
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
        holes.push_back({{r.X - 6.f, r.Y - 6.f, r.Width + 12.f, r.Height + 12.f}, 16.f});
    }
    if (shieldShown()) {
        computeShieldPopRect();
        holes.push_back({shieldPopRect, 12.f});
    }
    if (downloadsShown()) {
        computeDownloadsPopRect();
        holes.push_back({dlPopRect, 12.f});
    }
    if (contextShown())
        holes.push_back({contextRect, 11.f});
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
    if (wantModal && modalVisualMode == MODE_SETTINGS && settingsFit > 0.f)
        settingsRect.Height = glide(Ease::ModalHeight, 0, std::min(settingsFit, settingsMaxHeight()));
    const RectF modalAt = modalRect();
    // Settings changes height as it animates. Its shadow and blur keep the full size so nothing is reallocated.
    RectF modalFull = modalAt;
    if (modalVisualMode == MODE_SETTINGS)
        modalFull.Height = settingsMaxHeight();
    if (wantModal && modalAt.Width > 0.f)
        gpu.ensureModalShadow(int(std::round(modalFull.Width)), int(std::round(modalFull.Height)));

    if (!gpu.beginFrame())
        return;
    auto *ctx = gpu.d2dCtx.Get();

    // 1. Live window backdrop: Full Transparent / 1-4 Corner Gradient + Grain + Contrast Scrim.
    drawWindowBackdrop(ctx, width, height);

    hits.clear();
    if (mode != MODE_SETTINGS && !(!mode && settingsTabActive()))
        controls.clear();
    const RectF card = cardRect();
    if (!mode && settingsTabActive()) {
        settingsRect = cardRect();
        drawSettingsModal(ctx);
    } else if (!IsWindowVisible(panel)) {
        backdrop(ctx, card);
        if (!mode && !peekOpen && modalSpring.pos < 0.05f && (paused || failed || !owner)) {
            const float cx = card.X + card.Width * 0.5f, cy = card.Y + card.Height * 0.5f;
            const wchar_t *text = failed ? L"Retry" : paused ? L"Wake tab" : L"New tab";
            const wchar_t *keys = failed ? L"Ctrl R" : paused ? L"Ctrl H" : L"Ctrl T";
            RectF action{cx - 92.f, cy - 21.f, 184.f, 42.f}, badge{cx + 34.f, cy - 11.f, 48.f, 22.f};
            box(ctx, action, 21.f, action.Contains(mx / dpi, my / dpi) ? 0xd22a2734 : 0xb41a1822, 0x22ffffff);
            hit(action, failed ? 61 : paused ? 16 : 10);
            float pulse = paused ? 0.65f + 0.35f * (0.5f + 0.5f * sinf(breathPhase)) : 1.f;
            glyph(ctx, failed ? L"\uE72C" : paused ? L"\uE708" : L"\uE710", cx - 68.f, cy, 14.f,
                  scaleAlpha(activeAccentColor(), pulse));
            label(ctx, text, {cx - 50.f, cy - 21.f, 84.f, 41.f}, 13.5f, white, true);
            box(ctx, badge, 11.f, 0x14ffffff);
            label(ctx, keys, badge, 10.5f, muted, false, true);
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
                bake(0, modalFull, blurSigma);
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
    const bool floating = !IsZoomed(win) && !IsWindowArranged(win);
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
            if (modalVisualMode == MODE_SETTINGS)
                drawSettingsModal(ctx);
            else if (modalVisualMode == MODE_HISTORY)
                drawHistoryModal(ctx);
            else
                drawCommandBar(ctx);
        }
        if (!mode)
            hits.erase(hits.begin() + ptrdiff_t(below), hits.end());
    }

    if (!gpu.endFrameAndPresent() && gpu.deviceLost && gpu.rebuildDevice()) {
        wallDirty = previewDirty = bgMeshDirty = true;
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
