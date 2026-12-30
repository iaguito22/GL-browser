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
constexpr int ACT_TAB_SPLIT = 160;
constexpr int ACT_FOLDER_MENU = 161;
constexpr int ACT_CTX_ITEM = 170;
constexpr int ACT_OPEN_SETTINGS = 171;
constexpr int ACT_OPEN_NEW_FOLDER = 172;
constexpr int ACT_OPEN_RENAME_FOLDER = 173;
constexpr int ACT_TAB_PEEK = 174;
constexpr int ACT_TAB_MOVE_FOLDER = 175;
constexpr int ACT_TAB_CTX_OPEN = 176;

static U renameFolderId = 0;

struct Suggestion {
    int code, index;
    wstring name, detail, host;
    const wchar_t *icon;
};
struct TabLayoutSlot {
    int tabIdx = -1;
    float y = 0.f;
    float h = 37.f;
    bool pinned = false;
    U folderId = 0;
};
struct FolderSlot {
    int folderVecIdx = -1;
    U folderId = 0;
    float y = 0.f;
};
static vector<Suggestion> rows;
static vector<TabLayoutSlot> lastTabSlots;
static vector<FolderSlot> lastFolderSlots;
static float lastRootPinnedY = -1.f;
static float lastTodayStartY = -1.f;
static RectF modal;
static int modalVisualMode = 10;

static wstring input() {
    if (!edit)
        return {};
    int len = GetWindowTextLengthW(edit);
    if (len <= 0)
        return {};
    wstring text(size_t(len), L'\0');
    GetWindowTextW(edit, text.data(), len + 1);
    return text;
}
static void invalidateModalHeader() {
    if (modal.Width <= 0.f)
        return;
    RECT dirty{px(modal.X + 4), px(modal.Y + 4), px(modal.GetRight() - 4), px(modal.Y + 66)};
    InvalidateRect(win, &dirty, FALSE);
}
static void selectChoice(int i) {
    if (i == choice)
        return;
    choice = i;
    rowSpring.target = float(i);
    if (!effectiveAnim()) {
        rowSpring.snap(float(i));
        RECT dirty{px(modal.X + 4), px(modal.Y + 60), px(modal.GetRight() - 4), px(modal.GetBottom() - 2)};
        InvalidateRect(win, &dirty, FALSE);
    } else {
        kickAnim();
    }
}
static void ensureModalShadow(int w, int h) {
    if (modalShadowBmp && shadowKeyW == w && shadowKeyH == h)
        return;
    shadowKeyW = w;
    shadowKeyH = h;
    constexpr int pad = 28;
    int bw = std::max(4, (w + pad * 2) / 4);
    int bh = std::max(4, (h + pad * 2) / 4);
    modalShadowBmp = std::make_unique<Bitmap>(bw, bh, PixelFormat32bppPARGB);
    Graphics g(modalShadowBmp.get());
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.Clear(Color(0));
    constexpr int passes = 10;
    for (int j = passes; j > 0; j--) {
        float t = float(j) / float(passes);
        float d = t * 22.f;
        DWORD a = DWORD(std::clamp(int(std::round(13.f * (1.f - t * 0.65f) * (1.f - t * 0.35f))), 2, 18));
        RectF sr{(float(pad) - d) * 0.25f, (float(pad) - d * 0.45f + 7.f) * 0.25f,
                 (float(w) + d * 2.f) * 0.25f, (float(h) + d * 1.6f) * 0.25f};
        box(g, sr, (13.f + d * 0.72f) * 0.25f, (a << 24));
    }
}
static void closeContextMenu() {
    if (!contextOpen)
        return;
    contextOpen = false;
    contextItems.clear();
    contextHover = -1;
    redraw();
}
static void openContextMenu(float x, float y, vector<ContextItem> items) {
    if (items.empty())
        return;
    float menuW = std::min(206.f, std::max(168.f, side - 16.f));
    float menuH = 12.f + float(items.size()) * 31.f;
    float mx0 = std::clamp(x, 8.f, std::max(8.f, side - menuW - 8.f));
    float my0 = std::clamp(y, 8.f, std::max(8.f, height - menuH - 12.f));
    contextRect = {mx0, my0, menuW, menuH};
    contextItems = std::move(items);
    contextHover = -1;
    contextOpen = true;
    shieldOpen = false;
    redraw();
}
static void suggestions() {
    if (mode == 91) {
        // Settings modal manages its own layout; ensure edit hidden.
        float mw = std::min(width - 48.f, 840.f);
        float mh = std::min(height - 52.f, 584.f);
        settingsRect = {(width - mw) * 0.5f, (height - mh) * 0.5f, mw, mh};
        ensureModalShadow(int(std::round(mw)), int(std::round(mh)));
        redraw();
        return;
    }
    rows.clear();
    auto q = input();
    wstring eng = searchEngineName(settingsState.searchEngine);
    auto add = [&](int code, int i, wstring title, wstring desc, const wchar_t *icon,
                   const wstring &host = L"") {
        if (rows.size() >= 7)
            return;
        if (!q.empty() && code != 10 && code != 11 && code != 19 && code != 24 && code != 25 &&
            !StrStrIW(title.c_str(), q.c_str()) && !StrStrIW(desc.c_str(), q.c_str()))
            return;
        rows.push_back({code, i, std::move(title), std::move(desc), host, icon});
    };
    if (mode == 19) {
        add(19, 0, q.empty() ? L"Name this space" : q, L"Rename space", L"\uE70F");
    } else if (mode == 92) {
        add(24, 0, q.empty() ? L"New folder name" : q, L"Create pinned folder", L"\uE8F4");
    } else if (mode == 93) {
        add(25, int(renameFolderId), q.empty() ? L"Rename folder" : q, L"Update folder name", L"\uE8AC");
    } else {
        if (!q.empty())
            add(mode == 11 ? 11 : 10, 0, q, L"Search " + eng + L" or go to address", L"\uE721");
        if (closedCount > 0 && mode != 11) {
            add(23, 0, L"Reopen closed tab (" + std::to_wstring(closedCount) + L")", L"Ctrl + Shift + T",
                L"\uE7A7");
        }
        if (mode != 90) {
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
            bool saved =
                std::any_of(favs.begin(), favs.end(), [](auto &p) { return p.url == tabs[selected].url; });
            if (saved || favs.size() < 8)
                add(8, 0, saved ? L"Remove favorite" : L"Add favorite", L"Ctrl + D", L"\uE734");
            if (mode == 90 || !q.empty()) {
                for (int i = 0; i < int(tabs.size()); i++) {
                    if (i != selected && rows.size() < 7) {
                        add(35, i,
                            splitActive() && tabs[i].id == splitTabId ? L"Close Split View"
                                                                      : (L"Split View · " + tabs[i].name),
                            L"Side-by-side preview", L"\uE740");
                        break;
                    }
                }
                add(ACT_TAB_PEEK, selected, L"Open in Peek Preview", L"Shift + Click links", L"\uE8A7");
            }
        }
        if (mode == 90) {
            add(ACT_OPEN_SETTINGS, 0, L"Settings", L"Ctrl + ,  ·  Appearance, Adblock, RAM, Sync", L"\uE713");
            add(9, 0, blocking ? L"Disable content blocking" : L"Enable content blocking",
                std::to_wstring(blockedCount) + L" requests blocked this session", L"\uEA18");
            add(ACT_OPEN_NEW_FOLDER, 0, L"New pinned folder", L"Organize pinned tabs", L"\uE8F4");
            add(19, 0, L"Rename space", spaces[space].name, L"\uE70F");
            add(18, 0, L"Clear recent history", L"Lumen suggestions", L"\uE74D");
            add(12, 0, sidebar ? L"Hide sidebar" : L"Show sidebar", L"Ctrl + S", L"\uE700");
        }
        for (int i = 0; i < int(spaces.size()); i++)
            if (i != space)
                add(3, i, L"Switch space · " + spaces[i].name, L"Ctrl + " + std::to_wstring(i + 1),
                    L"\uE81E");
        if (spaces.size() < 9)
            add(7, 0, L"Create space", L"New workspace", L"\uE710");
    }
    int cap = std::clamp(int((height - 110.f) / 58.f), 1, 7);
    if (int(rows.size()) > cap)
        rows.resize(cap);
    if (mode == 10 && q.empty() && rows.size() > 6)
        rows.resize(6);
    choice = std::clamp(choice, 0, std::max(0, int(rows.size()) - 1));
    rowSpring.target = float(choice);
    if (rowSpring.pos > float(std::max(0, int(rows.size()) - 1)))
        rowSpring.snap(float(choice));
    float w = std::min(width - 54.f, 680.f), h = 72.f + 58.f * float(rows.size());
    modal = {(width - w) * .5f, (height - h) * .5f, w, h};
    SetWindowPos(edit, HWND_TOP, px(modal.X + 51.f), px(modal.Y + 15.f), px(w - 140.f), px(32.f),
                 SWP_NOACTIVATE);
    redraw();
}
static void palette(int kind) {
    updateAnimPref();
    shieldOpen = false;
    closeContextMenu();
    if (kind && !mode) {
        if (findOpen)
            closeFind();
        blurPage();
    }
    POINT pos;
    GetCursorPos(&pos);
    ScreenToClient(win, &pos);
    mx = pos.x;
    my = pos.y;
    bool wasOpen = mode != 0;
    mode = kind;
    choice = 0;
    hover = -1;
    activeSlider = -1;
    if (!mode) {
        ShowWindow(edit, SW_HIDE);
        pendingBlur = false;
        ++blurToken;
        KillTimer(win, TIMER_BLUR);
        if (effectiveAnim() && modalSpring.pos > 0.04f && wasOpen) {
            modalClosing = true;
            modalSpring.stiffness = 680.f;
            modalSpring.damping = 52.f;
            modalSpring.target = 0.f;
            kickAnim();
        } else {
            modalClosing = false;
            modalSpring.snap(0.f);
            preview.reset();
            resetModalShadow();
            updateView();
        }
        if (controller && !paused && !modalClosing)
            controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        else
            SetFocus(win);
    } else {
        modalClosing = false;
        modalVisualMode = kind;
        modalSpring.stiffness = 480.f;
        modalSpring.damping = 38.f;
        if (!wasOpen) {
            if (effectiveAnim()) {
                modalSpring.pos = 0.0f;
                modalSpring.vel = 0.0f;
                modalSpring.target = 1.0f;
            } else {
                modalSpring.snap(1.0f);
            }
            rowSpring.snap(0.f);
        } else {
            modalSpring.target = 1.f;
        }
        updateView();
        if (kind == 91) {
            ShowWindow(edit, SW_HIDE);
            SetFocus(win);
            suggestions();
        } else {
            wstring initText = L"";
            if (kind == 11 && current())
                initText = tabs[selected].url;
            else if (kind == 19 && space >= 0 && space < int(spaces.size()))
                initText = spaces[space].name;
            else if (kind == 93) {
                for (auto &f : folders)
                    if (f.id == renameFolderId)
                        initText = f.name;
            }
            SetWindowTextW(edit, initText.c_str());
            suggestions();
            caretEpoch = nowSec();
            caretOn = true;
            ShowWindow(edit, SW_SHOW);
            SetFocus(edit);
            SendMessageW(edit, EM_SETSEL, 0, -1);
        }
        if (effectiveAnim())
            kickAnim();
    }
    redraw();
}
static void hit(RectF r, int a, int i = 0) { hits.push_back({r, a, i}); }
static bool over(RectF r) { return !mode && !contextOpen && r.Contains(mx / dpi, my / dpi); }
static void button(Graphics &g, float x, float y, const wchar_t *icon, int a, bool enabled = true) {
    RectF r{x - 14.f, y - 14.f, 28.f, 28.f};
    if (enabled) {
        hit(r, a);
        if (over(r))
            box(g, r, 7.f, 0x22ffffff, 0x10ffffff);
    }
    glyph(g, icon, x, y, 14.5f, enabled ? 0xffdedde5 : 0xff706f7f);
}

static float measurePrefix(Graphics &g, const wstring &text, size_t len, Font *font) {
    if (len == 0)
        return 0.f;
    RectF bound{};
    g.MeasureString(text.c_str(), int(len), font, PointF(0.f, 0.f), measureFormat(), &bound);
    return bound.Width;
}

static void drawModalInput(Graphics &g, const RectF &m, float alpha) {
    float ix = m.X + 52.f;
    float iy = m.Y + 14.f;
    float iw = std::max(10.f, m.Width - 140.f);
    float ih = 34.f;
    RectF clipRect{ix, iy, iw, ih};
    auto *font = cachedFont(0, 17.5f, false);
    wstring text = mode ? input() : wstring{};
    bool focused = mode && GetFocus() == edit;

    auto state = g.Save();
    g.SetClip(clipRect, CombineModeIntersect);
    if (text.empty()) {
        wstring eng = searchEngineName(settingsState.searchEngine);
        wstring ph = modalVisualMode == 90   ? L"Search actions"
                     : modalVisualMode == 19 ? L"Space name"
                     : modalVisualMode == 92 ? L"New pinned folder name"
                     : modalVisualMode == 93 ? L"Rename pinned folder"
                                             : (L"Search with " + eng + L" or enter address");
        SolidBrush pb(scaleAlpha(0xffd9d7e4, 0.56f * alpha));
        g.DrawString(ph.c_str(), -1, font, RectF(ix + 1.f, iy, iw, ih), cachedFormat(false), &pb);
        if (focused && caretOn) {
            box(g, {ix + 0.5f, iy + 7.f, 1.6f, 20.f}, 0.8f, scaleAlpha(0xfff6f5fa, alpha));
        }
        g.Restore(state);
        return;
    }

    DWORD selA = 0, selB = 0;
    SendMessageW(edit, EM_GETSEL, WPARAM(&selA), LPARAM(&selB));
    size_t len = text.size();
    size_t a = std::min<size_t>(selA, len), b = std::min<size_t>(selB, len);
    if (a > b)
        std::swap(a, b);
    float xA = measurePrefix(g, text, a, font);
    float xB = (b == a) ? xA : measurePrefix(g, text, b, font);
    float scrollX = 0.f;
    if (xB > iw - 6.f && !(a == 0 && b == len))
        scrollX = xB - (iw - 6.f);

    if (b > a) {
        box(g, {ix + xA - scrollX, iy + 5.f, std::max(2.f, xB - xA), 24.f}, 4.f,
            scaleAlpha(0xffc7b9ff, 0.34f * alpha));
    }
    SolidBrush tb(scaleAlpha(white, alpha));
    g.DrawString(text.c_str(), int(len), font, PointF(ix - scrollX, iy + 5.5f), measureFormat(), &tb);
    if (focused && caretOn && a == b) {
        box(g, {ix + xB - scrollX + 0.5f, iy + 7.f, 1.6f, 20.f}, 0.8f, scaleAlpha(0xfff6f5fa, alpha));
    }
    g.Restore(state);
}

static void drawModal(Graphics &g) {
    float alpha = std::clamp(modalSpring.pos, 0.f, 1.f);
    if (alpha <= 0.004f)
        return;
    if (modalVisualMode == 91) {
        drawSettingsModal(g, alpha);
        return;
    }
    float ease = 1.f - (1.f - alpha) * (1.f - alpha);
    float dy = (1.f - ease) * 14.f;
    float inset = (1.f - ease) * 10.f;
    RectF m{modal.X + inset, modal.Y + dy + inset * 0.35f, std::max(40.f, modal.Width - inset * 2.f),
            std::max(40.f, modal.Height - inset * 0.7f)};

    int sw = int(std::round(modal.Width)), sh = int(std::round(modal.Height));
    ensureModalShadow(sw, sh);
    if (modalShadowBmp) {
        constexpr float pad = 28.f;
        RectF dst{m.X - pad, m.Y - pad, m.Width + pad * 2.f, m.Height + pad * 2.f};
        ImageAttributes ia;
        ColorMatrix cm = {{{1, 0, 0, 0, 0},
                           {0, 1, 0, 0, 0},
                           {0, 0, 1, 0, 0},
                           {0, 0, 0, alpha, 0},
                           {0, 0, 0, 0, 1}}};
        ia.SetColorMatrix(&cm);
        g.DrawImage(modalShadowBmp.get(), dst, 0.f, 0.f, float(modalShadowBmp->GetWidth()),
                    float(modalShadowBmp->GetHeight()), UnitPixel, &ia);
    }

    // Translucent frosted glass modal surface scaled by user Glass Opacity (exact match at 68!).
    GraphicsPath outline;
    rounded(outline, m, 14.f);
    DWORD cTop = glassScaled(0x96141118, alpha);
    DWORD cMid = glassScaled(0x8e100d14, alpha);
    DWORD cBot = glassScaled(0x820c0a0f, alpha);
    LinearGradientBrush surface(PointF(0.f, m.Y), PointF(0.f, m.GetBottom()), Color(cTop), Color(cBot));
    Color tones[]{Color(cTop), Color(cMid), Color(cBot)};
    float locations[]{0.f, std::min(0.9f, 60.f / m.Height), 1.f};
    surface.SetInterpolationColors(tones, locations, 3);
    g.FillPath(&surface, &outline);
    topSheen(g, {m.X + 2.f, m.Y + 0.5f, m.Width - 4.f, 1.f}, 12.f, scaleAlpha(0x26ffffff, alpha));
    Pen border(scaleAlpha(0x36ffffff, alpha), 1.f);
    g.DrawPath(&border, &outline);

    float x = m.X, y = m.Y;
    glyph(g, L"\uE721", x + 29.f, y + 31.f, 17.5f, scaleAlpha(muted, alpha));
    drawModalInput(g, m, alpha);
    RectF badge{m.GetRight() - 74.f, y + 18.f, 56.f, 25.f};
    box(g, badge, 6.f, scaleAlpha(0x12ffffff, alpha), scaleAlpha(0x1cffffff, alpha));
    label(g,
          modalVisualMode == 10   ? L"Ctrl T"
          : modalVisualMode == 11 ? L"Ctrl L"
                                  : L"Esc",
          {badge.X, badge.Y - 0.5f, badge.Width, badge.Height + 1.f}, 11.5f, scaleAlpha(muted, alpha),
          false, true);
    line(g, x + 14.f, y + 60.f, m.GetRight() - 14.f, y + 60.f, scaleAlpha(0x20ffffff, alpha));

    if (!rows.empty()) {
        float clampedRow = std::clamp(rowSpring.pos, 0.f, float(rows.size() - 1));
        RectF selRect{x + 8.f, y + 66.f + 58.f * clampedRow, m.Width - 16.f, 55.f};
        box(g, selRect, 10.f, scaleAlpha(0x1dffffff, alpha), scaleAlpha(0x12ffffff, alpha));
        topSheen(g, selRect, 10.f, scaleAlpha(0x14ffffff, alpha));
    }
    DWORD accCol = activeAccentColor();
    for (int i = 0; i < int(rows.size()); i++) {
        auto &p = rows[i];
        float top = y + 66.f + 58.f * float(i);
        RectF r{x + 8.f, top, m.Width - 16.f, 55.f};
        if (mode)
            hit(r, 80, i);
        auto iconState = g.Save();
        if (alpha < 0.99f) {
            float cx = x + 32.f, cy = top + 27.5f;
            float s = 0.92f + 0.08f * ease;
            g.TranslateTransform(cx, cy);
            g.ScaleTransform(s, s);
            g.TranslateTransform(-cx, -cy);
        }
        if (!p.host.empty())
            drawFaviconOrBrand(g, p.host, x + 32.f, top + 27.5f, 19.f);
        else
            glyph(g, p.icon ? p.icon : L"\uE774", x + 32.f, top + 27.5f, 17.f, scaleAlpha(accCol, alpha));
        g.Restore(iconState);
        label(g, p.name, {x + 57.f, top + 4.f, m.Width - 115.f, 24.f}, 14.5f, scaleAlpha(white, alpha), true);
        label(g, p.detail, {x + 57.f, top + 27.f, m.Width - 110.f, 22.f}, 13.f, scaleAlpha(muted, alpha));
        if (choice == i)
            glyph(g, L"\uE751", m.GetRight() - 33.f, top + 28.f, 13.5f, scaleAlpha(muted, alpha));
    }
}

static void drawShieldPopover(Graphics &g) {
    if (!shieldOpen || mode || side < 160.f)
        return;
    DWORD accCol = activeAccentColor();
    RectF pop{10.f, 92.f, std::max(176.f, side - 20.f), 192.f};
    box(g, pop, 12.f, 0xf514121b, 0x38ffffff);
    topSheen(g, pop, 12.f, 0x22ffffff);

    glyph(g, L"\uEA18", pop.X + 20.f, pop.Y + 21.f, 15.f,
          settingsState.adblockLevel > 0 ? accCol : dim);
    label(g, L"Shields", {pop.X + 35.f, pop.Y + 8.f, 90.f, 24.f}, 13.5f, white, true);
    wstring cnt = std::to_wstring(blockedCount) + L" blocked";
    label(g, cnt, {pop.GetRight() - 88.f, pop.Y + 9.f, 78.f, 22.f}, 11.f, accCol, true, true);

    // Off / Std / Agg segmented buttons.
    static const wchar_t *lvls[3] = {L"Off", L"Std", L"Agg"};
    float sg = 5.f, sw = (pop.Width - 20.f - sg * 2.f) / 3.f;
    for (int i = 0; i < 3; i++) {
        RectF br{pop.X + 10.f + float(i) * (sw + sg), pop.Y + 40.f, sw, 28.f};
        hit(br, ACT_SHIELD_LEVEL, i);
        bool on = settingsState.adblockLevel == i;
        box(g, br, 7.f, on ? lerpColor(0x28ffffff, accCol, 0.30f) : 0x12ffffff,
            on ? accCol : 0x1effffff);
        label(g, lvls[i], br, 11.5f, on ? white : muted, on, true);
    }

    // Cosmetic filter toggle row.
    RectF cosRow{pop.X + 10.f, pop.Y + 78.f, pop.Width - 20.f, 34.f};
    hit(cosRow, ACT_SHIELD_COSMETIC);
    box(g, cosRow, 8.f, cosRow.Contains(mx / dpi, my / dpi) ? 0x1cffffff : 0x10ffffff, 0x16ffffff);
    label(g, L"Cosmetic hiding", {cosRow.X + 10.f, cosRow.Y, cosRow.Width - 54.f, 34.f}, 11.5f, white);
    drawToggleSwitch(g, {cosRow.GetRight() - 42.f, cosRow.Y + 8.f, 34.f, 18.f}, settingsState.cosmeticFilter,
                     accCol, 1.f);

    // Current site allowlist button.
    bool curOk = current();
    bool isAl = curOk && currentPageAllowlisted();
    RectF alRow{pop.X + 10.f, pop.Y + 120.f, pop.Width - 20.f, 32.f};
    if (curOk)
        hit(alRow, ACT_SHIELD_ALLOW);
    box(g, alRow, 8.f, isAl ? 0x36ff6b6b : 0x16ffffff, isAl ? 0x60ff6b6b : 0x22ffffff);
    wstring alText = !curOk ? L"No active site" : (isAl ? L"Allowlisted (click to shield)" : L"Allowlist this site");
    label(g, alText, alRow, 11.f, curOk ? white : dim, curOk, true);

    // Quick link to full Adblock settings.
    RectF fullBtn{pop.X + 10.f, pop.Y + 158.f, pop.Width - 20.f, 24.f};
    hit(fullBtn, ACT_OPEN_SETTINGS, 1);
    label(g, L"Open Adblock Settings →", fullBtn, 10.5f, accCol, true, true);
}

static void drawFindBar(Graphics &g) {
    if (!findOpen || mode)
        return;
    DWORD accCol = activeAccentColor();
    float bx = side;
    float bw = std::max(220.f, width - side - 8.f);
    RectF bar{bx, 8.f, bw, 36.f};
    box(g, bar, 9.f, 0xd8181620, 0x2affffff);
    topSheen(g, bar, 9.f, 0x1effffff);

    glyph(g, L"\uE721", bar.X + 18.f, bar.Y + 18.f, 13.f, muted);
    wstring fq;
    if (findEdit) {
        int len = GetWindowTextLengthW(findEdit);
        if (len > 0) {
            fq.resize(size_t(len));
            GetWindowTextW(findEdit, fq.data(), len + 1);
        }
    }
    RectF inputBox{bar.X + 34.f, bar.Y + 5.f, std::max(80.f, bw - 210.f), 26.f};
    box(g, inputBox, 6.f, 0x28000000, 0x18ffffff);
    label(g, fq.empty() ? L"Find on page…" : fq, {inputBox.X + 8.f, inputBox.Y, inputBox.Width - 16.f, 25.f},
          12.5f, fq.empty() ? dim : white);

    wchar_t cntBuf[32] = {};
    if (!fq.empty())
        swprintf_s(cntBuf, L"%d / %d", findMatchCur, findMatchTotal);
    else
        wcscpy_s(cntBuf, L"0 / 0");
    label(g, cntBuf, {bar.GetRight() - 168.f, bar.Y, 64.f, 36.f}, 11.5f,
          findMatchTotal > 0 ? accCol : dim, true, true);

    RectF prevB{bar.GetRight() - 102.f, bar.Y + 5.f, 28.f, 26.f};
    RectF nextB{bar.GetRight() - 70.f, bar.Y + 5.f, 28.f, 26.f};
    RectF closeB{bar.GetRight() - 38.f, bar.Y + 5.f, 28.f, 26.f};
    hit(prevB, ACT_FIND_PREV);
    hit(nextB, ACT_FIND_NEXT);
    hit(closeB, ACT_FIND_CLOSE);
    box(g, prevB, 6.f, prevB.Contains(mx / dpi, my / dpi) ? 0x28ffffff : 0x12ffffff);
    box(g, nextB, 6.f, nextB.Contains(mx / dpi, my / dpi) ? 0x28ffffff : 0x12ffffff);
    box(g, closeB, 6.f, closeB.Contains(mx / dpi, my / dpi) ? 0x36ff5f57 : 0x12ffffff);
    glyph(g, L"\uE70E", prevB.X + 14.f, prevB.Y + 13.f, 11.f, white);
    glyph(g, L"\uE70D", nextB.X + 14.f, nextB.Y + 13.f, 11.f, white);
    glyph(g, L"\uE711", closeB.X + 14.f, closeB.Y + 13.f, 10.5f, white);
}

static void drawPeekHeader(Graphics &g) {
    if (!peekOpen || mode)
        return;
    DWORD accCol = activeAccentColor();
    float cardW = std::max(300.f, width - side - 8.f);
    float cardH = std::max(260.f, height - 16.f);
    float pw = std::min(cardW - 44.f, 820.f);
    float ph = std::min(cardH - 44.f, 560.f);
    float px0 = side + (cardW - pw) * 0.5f;
    float py0 = 8.f + (cardH - ph) * 0.5f;

    // Frosted frame header sitting right above peekPanel!
    RectF frame{px0 - 6.f, py0 - 6.f, pw + 12.f, ph + 12.f};
    box(g, frame, 16.f, 0xe815131d, 0x3cffffff);
    topSheen(g, frame, 16.f, 0x2affffff);

    drawFaviconOrBrand(g, peekHost, px0 + 16.f, py0 + 19.f, 18.f);
    label(g, peekTitle, {px0 + 32.f, py0 + 3.f, std::max(40.f, pw - 220.f), 19.f}, 12.5f, white, true);
    label(g, peekHost, {px0 + 32.f, py0 + 21.f, std::max(40.f, pw - 220.f), 14.f}, 10.5f, muted);

    RectF expBtn{px0 + pw - 164.f, py0 + 6.f, 122.f, 26.f};
    RectF clsBtn{px0 + pw - 34.f, py0 + 6.f, 28.f, 26.f};
    hit(expBtn, ACT_PEEK_EXPAND);
    hit(clsBtn, ACT_PEEK_CLOSE);
    box(g, expBtn, 7.f, lerpColor(0x20ffffff, accCol, 0.25f), scaleAlpha(accCol, 0.5f));
    label(g, L"Expand to Tab", expBtn, 11.5f, white, true, true);
    box(g, clsBtn, 7.f, clsBtn.Contains(mx / dpi, my / dpi) ? 0x44ff5f57 : 0x1affffff);
    glyph(g, L"\uE711", clsBtn.X + 14.f, clsBtn.Y + 13.f, 10.5f, white);
}

static void drawContextMenu(Graphics &g) {
    if (!contextOpen || contextItems.empty())
        return;
    box(g, {contextRect.X + 1.f, contextRect.Y + 4.f, contextRect.Width, contextRect.Height}, 11.f,
        0x50000000);
    box(g, contextRect, 11.f, 0xee191722, 0x36ffffff);
    topSheen(g, contextRect, 11.f, 0x22ffffff);
    for (int i = 0; i < int(contextItems.size()); i++) {
        auto &it = contextItems[i];
        RectF r{contextRect.X + 6.f, contextRect.Y + 6.f + float(i) * 31.f, contextRect.Width - 12.f, 29.f};
        hit(r, ACT_CTX_ITEM, i);
        bool hot = r.Contains(mx / dpi, my / dpi);
        if (hot)
            box(g, r, 7.f, it.danger ? 0x36ff5f57 : 0x22ffffff);
        if (it.icon)
            glyph(g, it.icon, r.X + 15.f, r.Y + 14.5f, 12.5f, it.danger ? 0xffff8f8a : muted);
        label(g, it.label, {r.X + (it.icon ? 30.f : 10.f), r.Y, r.Width - 36.f, 29.f}, 12.f,
              it.danger ? 0xffff9b97 : white);
    }
}

static void sidebarPaint(Graphics &g) {
    if (side <= 16.f)
        return;
    auto clipState = g.Save();
    g.SetClip(RectF(0.f, 0.f, side, height), CombineModeIntersect);
    DWORD accCol = activeAccentColor();
    float curSideW = side;
    bool compact = settingsState.compactTabs || flagCompact;
    float rowH = compact ? 30.f : 37.f;
    float rowPitch = compact ? 33.f : 41.f;

    // Traffic lights.
    RectF trafficZone{8.f, 12.f, 64.f, 28.f};
    bool tHot = over(trafficZone);
    static const DWORD tColors[3] = {0xffff5f57, 0xffffbd2e, 0xff28c840};
    for (int i = 0; i < 3; i++) {
        float x = 20.f + 20.f * float(i);
        RectF r{x - 9.f, 14.f, 18.f, 24.f};
        hit(r, 50 + i);
        DWORD col = lerpColor(0x28ffffff, tColors[i], trafficHover);
        dot(g, x, 26.f, 5.8f, col);
        Pen rim(lerpColor(0x16ffffff, 0x22000000, trafficHover), 0.8f);
        g.DrawEllipse(&rim, x - 5.8f, 26.f - 5.8f, 11.6f, 11.6f);
        if (tHot && trafficHover > 0.25f)
            label(g, i == 0 ? L"×" : i == 1 ? L"−" : L"+", r, 10.5f, scaleAlpha(0xd8201218, trafficHover),
                  true, true);
    }

    // Navigation controls (exact smoke.py coordinates: back 140, fwd 172, reload 206!).
    button(g, 96.f, 26.f, L"\uE700", 12);
    button(g, 140.f, 26.f, L"\uE72B", 53, canBack);
    button(g, 172.f, 26.f, L"\uE72A", 54, canForward);
    button(g, 206.f, 26.f, loading ? L"\uE711" : L"\uE72C", 22, current());

    // Recessed subtle dark-glass URL pill + clickable live Shield icon!
    RectF bar{10.f, 49.f, std::max(40.f, curSideW - 20.f), 38.f};
    RectF shieldBtn{curSideW - 44.f, 52.f, 32.f, 32.f};
    hit(bar, 11);
    bool barHot = over(bar);
    box(g, bar, 10.f, barHot ? 0x24ffffff : 0x200c090e, barHot ? 0x22ffffff : 0x16ffffff);
    topSheen(g, bar, 10.f, barHot ? 0x18ffffff : 0x0cffffff);
    glyph(g, current() ? (tabs[selected].url.rfind(L"https:", 0) == 0 ? L"\uE72E" : L"\uE946") : L"\uE721",
          27.f, 68.f, 13.5f, current() ? muted : 0x99d0ceda);
    label(g, current() ? tabs[selected].host : L"Search or enter address",
          {41.f, 49.f, std::max(10.f, curSideW - 86.f), 37.f}, 13.f, current() ? white : 0x8cdad8e4);
    // Shield icon on URL pill (clickable popover toggle!).
    hit(shieldBtn, ACT_SHIELD_TOGGLE);
    if (shieldOpen || over(shieldBtn))
        box(g, shieldBtn, 7.f, shieldOpen ? 0x2affffff : 0x1cffffff);
    DWORD shCol = (!blocking || settingsState.adblockLevel == 0 || currentPageAllowlisted()) ? dim
                  : settingsState.adblockLevel == 1 ? 0xffffbd72
                                                    : accCol;
    glyph(g, L"\uEA18", curSideW - 28.f, 68.f, 13.5f, shCol);
    if (blockedCount > 0 && blocking && settingsState.adblockLevel > 0) {
        dot(g, curSideW - 19.f, 59.f, 3.2f, accCol);
    }

    // Favorites 3x2 grid.
    int cols = favs.size() > 6 ? 4 : 3;
    float fw = (curSideW - 20.f - 7.f * float(cols - 1)) / float(cols);
    for (int i = 0; i < int(favs.size()); i++) {
        RectF r{10.f + float(i % cols) * (fw + 7.f), 99.f + float(i / cols) * 59.f, fw, 52.f};
        hit(r, 4, i);
        float hv = i < 8 ? favHover[i] : (over(r) ? 1.f : 0.f);
        auto tState = g.Save();
        if (hv > 0.005f) {
            float sc = 1.f + 0.045f * hv;
            float cx = r.X + r.Width * 0.5f, cy = r.Y + r.Height * 0.5f;
            g.TranslateTransform(cx, cy);
            g.ScaleTransform(sc, sc);
            g.TranslateTransform(-cx, -cy);
        }
        DWORD fill = lerpColor(0x1effffff, 0x36ffffff, hv);
        DWORD edge = lerpColor(0x12ffffff, 0x2affffff, hv);
        box(g, r, 11.f, fill, edge);
        topSheen(g, r, 11.f, lerpColor(0x16ffffff, 0x30ffffff, hv));
        drawFaviconOrBrand(g, favs[i].host, r.X + fw * 0.5f, r.Y + 26.f, 20.f);
        g.Restore(tState);
    }

    // Space header (• Personal) + tiny Split View / Closed badge when active!
    float top = 107.f + 59.f * float((favs.size() + cols - 1) / cols);
    dot(g, 21.f, top + 14.f, 5.2f, accCol);
    label(g, spaces[space].name, {34.f, top, std::max(10.f, curSideW - 92.f), 27.f}, 14.f, 0xfff0eef6, true);
    if (closedCount > 0) {
        RectF reBtn{curSideW - 56.f, top + 3.f, 44.f, 21.f};
        hit(reBtn, 23);
        box(g, reBtn, 6.f, over(reBtn) ? 0x2affffff : 0x16ffffff, 0x1cffffff);
        label(g, L"↺ " + std::to_wstring(closedCount), reBtn, 10.f, muted, true, true);
    }
    top += 34.f;
    float bottom = height - 54.f;

    bool hasPinned = std::any_of(tabs.begin(), tabs.end(), [](const Page &p) { return p.pinned; });
    bool hasFolders = !folders.empty();

    if (reveal && current()) {
        // Keep active tab visible on switch without disturbing default offset 0.
        reveal = false;
    }

    auto listState = g.Save();
    g.SetClip(RectF(0.f, top, curSideW, std::max(1.f, bottom - top)), CombineModeIntersect);
    float y = top - offset;
    lastTabSlots.clear();
    lastFolderSlots.clear();
    lastRootPinnedY = -1.f;
    float targetPillY = -1.f;

    // Pinned section + custom folders! (Exact smoke.py geometry when !hasPinned && !hasFolders!)
    if (!hasPinned && !hasFolders) {
        RectF chip{10.f, y + 2.f, std::max(40.f, curSideW - 20.f), 24.f};
        lastRootPinnedY = y + 2.f;
        if (chip.Y >= top - 4.f && chip.GetBottom() <= bottom + 4.f)
            hit(chip, 6);
        if (over(chip))
            box(g, chip, 6.f, 0x10ffffff);
        glyph(g, folded ? L"\uE76C" : L"\uE70D", 20.f, chip.Y + 12.f, 8.5f, dim);
        label(g, L"PINNED", {30.f, chip.Y, std::max(10.f, curSideW - 72.f), 24.f}, 10.f, dim, true);
        // Tiny "+" button to create a custom pinned folder!
        RectF fAdd{curSideW - 32.f, chip.Y + 2.f, 20.f, 20.f};
        if (chip.Y >= top - 4.f && chip.GetBottom() <= bottom + 4.f)
            hit(fAdd, ACT_OPEN_NEW_FOLDER);
        if (over(fAdd))
            box(g, fAdd, 5.f, 0x22ffffff);
        glyph(g, L"\uE710", fAdd.X + 10.f, fAdd.Y + 10.f, 9.5f, dim);
        line(g, 14.f, y + 31.f, curSideW - 14.f, y + 31.f, 0x18ffffff);
        y += 38.f;
    } else {
        label(g, L"PINNED", {14.f, y, curSideW - 56.f, 20.f}, 10.f, dim, true);
        RectF fAdd{curSideW - 32.f, y, 20.f, 20.f};
        if (y >= top - 4.f && y + 20.f <= bottom + 4.f)
            hit(fAdd, ACT_OPEN_NEW_FOLDER);
        if (over(fAdd))
            box(g, fAdd, 5.f, 0x22ffffff);
        glyph(g, L"\uE710", fAdd.X + 10.f, fAdd.Y + 10.f, 9.5f, muted);
        y += 22.f;
        lastRootPinnedY = y;

        // Custom folders.
        for (int fi = 0; fi < int(folders.size()); fi++) {
            auto &f = folders[fi];
            RectF fg{10.f, y, curSideW - 20.f, 30.f};
            lastFolderSlots.push_back({fi, f.id, y});
            if (fg.GetBottom() > top && fg.Y < bottom) {
                hit(fg, 26, int(f.id));
                if (over(fg) || (draggingTab && dragDropPinned && dragDropFolder == f.id))
                    box(g, fg, 8.f,
                        draggingTab && dragDropFolder == f.id ? scaleAlpha(accCol, 0.24f) : 0x14ffffff);
                glyph(g, f.folded ? L"\uE76C" : L"\uE70D", 20.f, y + 15.f, 9.f, muted);
                box(g, {33.f, y + 9.f, 7.f, 4.5f}, 1.5f, accCol);
                box(g, {33.f, y + 11.f, 14.f, 9.5f}, 2.f, 0xff423d52, accCol);
                label(g, f.name, {53.f, y, std::max(10.f, curSideW - 88.f), 29.f}, 12.5f, 0xffdcdbe6, true);
                if (over(fg)) {
                    RectF mr{curSideW - 32.f, y + 5.f, 20.f, 20.f};
                    hit(mr, ACT_FOLDER_MENU, fi);
                    glyph(g, L"\uE712", mr.X + 10.f, mr.Y + 10.f, 11.f, muted);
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

        // Root pinned tabs (folderId == 0 or orphan).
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
                RectF group{10.f, y, curSideW - 20.f, 32.f};
                if (group.Y >= top && group.GetBottom() <= bottom)
                    hit(group, 6);
                if (over(group))
                    box(g, group, 8.f, 0x12ffffff);
                glyph(g, folded ? L"\uE76C" : L"\uE70D", 20.f, y + 16.f, 9.5f, muted);
                box(g, {33.f, y + 10.f, 7.f, 5.f}, 1.5f, accCol);
                box(g, {33.f, y + 12.f, 15.f, 10.5f}, 2.f, 0xff484358, accCol);
                label(g, spaces[space].name, {54.f, y, curSideW - 80.f, 31.f}, 13.f, 0xffcfced9);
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
        line(g, 14.f, y + 6.f, curSideW - 14.f, y + 6.f, 0x1cffffff);
        y += 16.f;
    }

    // TODAY section (exact y = 297 -> header 20 + 3 = 320 when no pinned/folders!).
    float todayHeaderY = y;
    lastTodayStartY = todayHeaderY + 23.f;
    label(g, L"TODAY", {14.f, todayHeaderY, curSideW - 28.f, 20.f}, 10.f, dim, true);
    float unpinnedY = todayHeaderY + 23.f;
    for (int i = 0; i < int(tabs.size()); i++) {
        if (tabs[i].pinned)
            continue;
        lastTabSlots.push_back({i, unpinnedY, rowH, false, 0});
        if (i == selected)
            targetPillY = unpinnedY;
        unpinnedY += rowPitch;
    }

    // Gliding active tab pill.
    if (targetPillY >= 0.f) {
        if (!tabPillValid || !effectiveAnim()) {
            tabPillSpring.snap(targetPillY);
            tabPillValid = true;
        } else if (std::abs(tabPillSpring.target - targetPillY) > 0.5f) {
            tabPillSpring.target = targetPillY;
            kickAnim();
        }
        RectF pill{10.f, tabPillSpring.pos, std::max(40.f, curSideW - 20.f), rowH};
        box(g, pill, compact ? 8.f : 10.f, 0x26ffffff, 0x16ffffff);
        topSheen(g, pill, compact ? 8.f : 10.f, 0x1cffffff);
    } else {
        tabPillValid = false;
    }

    // Draw tab rows.
    for (auto &slot : lastTabSlots) {
        int i = slot.tabIdx;
        auto &p = tabs[i];
        float indent = slot.folderId != 0 ? 14.f : 0.f;
        RectF r{10.f + indent, slot.y, std::max(40.f, curSideW - 20.f - indent), slot.h};
        if (r.GetBottom() <= top || r.Y >= bottom)
            continue;
        bool isSplitPartner = splitActive() && p.id == splitTabId;
        bool hot = over(r) && !draggingTab && (my / dpi) >= top && (my / dpi) < bottom;
        RectF area = r;
        area.Intersect({0.f, top, curSideW, std::max(1.f, bottom - top)});
        hit(area, 1, i);
        if (draggingTab && dragFromIdx == i) {
            box(g, r, compact ? 8.f : 10.f, 0x0cffffff, 0x22ffffff);
        } else if (hot && i != selected) {
            box(g, r, compact ? 8.f : 10.f, 0x14ffffff);
        } else if (isSplitPartner) {
            box(g, r, compact ? 8.f : 10.f, scaleAlpha(accCol, 0.14f), scaleAlpha(accCol, 0.35f));
        }
        float alphaMul = (draggingTab && dragFromIdx == i) ? 0.4f : 1.f;
        drawFaviconOrBrand(g, p.host, 28.f + indent, r.Y + slot.h * 0.5f, compact ? 15.f : 17.f);
        label(g, p.name,
              {45.f + indent, r.Y, std::max(10.f, curSideW - indent - (hot ? 130.f : 68.f)), slot.h - 1.f},
              compact ? 12.f : 13.5f, scaleAlpha(i == selected ? white : 0xffcccad6, alphaMul));
        if (hot) {
            // Split View quick button on hover!
            if (i != selected) {
                glyph(g, L"\uE740", curSideW - 76.f, r.Y + slot.h * 0.5f, 11.5f,
                      isSplitPartner ? accCol : muted);
                hit({curSideW - 88.f, r.Y + 3.f, 22.f, slot.h - 6.f}, 35, i);
            }
            glyph(g, L"\uE718", curSideW - 52.f, r.Y + slot.h * 0.5f, 12.f, muted);
            hit({curSideW - 64.f, r.Y + 3.f, 24.f, slot.h - 6.f}, 5, i);
            glyph(g, L"\uE711", curSideW - 27.f, r.Y + slot.h * 0.5f, 11.f);
            hit({curSideW - 39.f, r.Y + 3.f, 25.f, slot.h - 6.f}, 2, i);
        } else if (i == selected && paused) {
            float pulse = 0.55f + 0.45f * (0.5f + 0.5f * sinf(breathPhase));
            glyph(g, L"\uE708", curSideW - 27.f, r.Y + slot.h * 0.5f, 13.f, scaleAlpha(accCol, pulse));
        } else if (isSplitPartner) {
            dot(g, curSideW - 24.f, r.Y + slot.h * 0.5f, 3.2f, accCol);
        }
    }

    // Drag-and-drop insertion indicator line!
    if (draggingTab && dragInsertY >= top - 4.f && dragInsertY <= bottom + 4.f) {
        line(g, 14.f, dragInsertY, curSideW - 14.f, dragInsertY, accCol, 2.2f);
        dot(g, 14.f, dragInsertY, 3.6f, accCol);
    }

    // Signature "+ New Tab" pill.
    float addY = unpinnedY + 3.f;
    RectF add{10.f, addY, std::max(40.f, curSideW - 20.f), compact ? 33.f : 39.f};
    if (add.Y >= top && add.GetBottom() <= bottom)
        hit(add, 10);
    bool addHot = over(add) || mode == 10;
    box(g, add, 10.f, addHot ? 0x2effffff : 0x1dffffff, addHot ? 0x24ffffff : 0x16ffffff);
    topSheen(g, add, 10.f, addHot ? 0x24ffffff : 0x18ffffff);
    glyph(g, L"\uE710", 28.f, addY + add.Height * 0.5f, 13.5f, addHot ? white : 0xffdad8e4);
    label(g, L"New Tab", {44.f, addY, std::max(10.f, curSideW - 72.f), add.Height - 1.f},
          compact ? 12.5f : 13.5f, addHot ? white : 0xffe4e2ec, addHot);

    limit = std::max(0.f, addY + 44.f + offset - bottom);
    g.Restore(listState);

    if (offset > limit) {
        offset = limit;
        redraw();
    }
    if (limit > 0.f) {
        float track = bottom - top, len = track * track / (limit + track);
        box(g, {curSideW - 5.f, top + (track - len) * offset / limit, 2.f, len}, 1.f, 0x4affffff);
    }

    // Footer: gear left (opens Settings UI!), glowing Space dots center, + button right.
    float fy = height - 27.f;
    button(g, 25.f, fy, L"\uE713", ACT_OPEN_SETTINGS);
    float step = std::min(28.f, 144.f / std::max(1, int(spaces.size())));
    for (int i = 0; i < int(spaces.size()); i++) {
        float x = curSideW * 0.5f + (float(i) - (float(spaces.size()) - 1.f) * 0.5f) * step;
        RectF r{x - step * 0.5f, fy - 14.f, step, 28.f};
        hit(r, 3, i);
        DWORD col = spaceAccentColor(spaceAccentIndex(i));
        if (i == space) {
            dot(g, x, fy, std::min(11.f, step * 0.44f), scaleAlpha(col, 0.20f));
            Pen ring(scaleAlpha(col, 0.50f), 1.f);
            g.DrawEllipse(&ring, x - 8.5f, fy - 8.5f, 17.f, 17.f);
        } else if (over(r)) {
            dot(g, x, fy, std::min(10.f, step * 0.42f), 0x1affffff);
        }
        dot(g, x, fy, i == space ? 4.8f : 3.4f, i == space || over(r) ? col : (col & 0x77ffffff));
    }
    button(g, curSideW - 25.f, fy, L"\uE710", 7, spaces.size() < 9);

    // Floating drag ghost preview card!
    if (draggingTab) {
        float gy = std::clamp(my / dpi - 18.f, 8.f, height - 46.f);
        RectF ghost{12.f, gy, std::max(60.f, curSideW - 24.f), 34.f};
        box(g, ghost, 9.f, 0xdc1e1b28, scaleAlpha(accCol, 0.8f));
        drawFaviconOrBrand(g, dragHost, ghost.X + 18.f, ghost.Y + 17.f, 15.f);
        label(g, dragLabel, {ghost.X + 34.f, ghost.Y, ghost.Width - 44.f, 34.f}, 12.f, white, true);
    }

    drawShieldPopover(g);
    drawContextMenu(g);
    g.Restore(clipState);
}

static void drawSplitDivider(Graphics &g) {
    if (!splitActive() || mode || !IsWindowVisible(panel))
        return;
    DWORD accCol = activeAccentColor();
    float top = findOpen ? 48.f : 8.f;
    float h = std::max(20.f, height - top - 8.f);
    RectF track{splitDividerX - 4.f, top, 8.f, h};
    bool hot = draggingSplit || track.Contains(mx / dpi, my / dpi);
    box(g, {splitDividerX - 1.5f, top + 24.f, 3.f, std::max(20.f, h - 48.f)}, 1.5f,
        hot ? accCol : 0x30ffffff);
    // Pill grip handle centered on divider.
    RectF grip{splitDividerX - 3.f, top + h * 0.5f - 24.f, 6.f, 48.f};
    box(g, grip, 3.f, hot ? accCol : 0x60ffffff);
    // Small close button at top of divider.
    RectF cls{splitDividerX - 10.f, top + 4.f, 20.f, 20.f};
    hit(cls, ACT_SPLIT_CLOSE);
    box(g, cls, 10.f, cls.Contains(mx / dpi, my / dpi) ? 0xccff5f57 : 0x99201e2a, 0x30ffffff);
    glyph(g, L"\uE711", splitDividerX, top + 14.f, 8.5f, white);
}

static void paint(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT dirty = ps.rcPaint;
    int w = dirty.right - dirty.left, h = dirty.bottom - dirty.top;
    if (w > 0 && h > 0) {
        Bitmap buffer(w, h, PixelFormat32bppPARGB);
        {
            Graphics g(&buffer);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
            g.TranslateTransform(float(-dirty.left), float(-dirty.top));
            g.ScaleTransform(dpi, dpi);
            g.SetCompositingMode(CompositingModeSourceCopy);
            SpacePalette pal = blendedPalette();
            auto sStop = [&](int idx) -> Color {
                DWORD c = pal.sideStops[idx];
                return Color(glass ? glassScaled(c) : (0xff000000 | (c & 0x00ffffff)));
            };
            LinearGradientBrush bg(PointF(0, 0), PointF(0.f, height), Color(0xff242430), Color(0xff1a1a22));
            Color colors[] = {sStop(0), sStop(1), sStop(2)};
            float stops[] = {0.f, 0.54f, 1.f};
            bg.SetInterpolationColors(colors, stops, 3);
            g.FillRectangle(&bg, 0.f, 0.f, width, height);
            g.SetCompositingMode(CompositingModeSourceOver);

            hits.clear();
            float cardTop = findOpen && !mode ? 48.f : 8.f;
            RectF card{side, cardTop, std::max(1.f, width - side - 8.f),
                       std::max(1.f, height - cardTop - 8.f)};
            if (!IsWindowVisible(panel)) {
                if (dirty.right > px(side))
                    backdrop(g, card);
                if (!mode && modalSpring.pos < 0.05f && (paused || failed || !owner)) {
                    float cx = card.X + card.Width * 0.5f, cy = height * 0.5f;
                    RectF action{cx - 130.f, cy - 24.f, 260.f, 48.f};
                    box(g, action, 14.f, 0xc218161f, 0x30ffffff);
                    topSheen(g, action, 14.f, 0x1cffffff);
                    hit(action, failed ? 61 : paused ? 16 : 10);
                    float pulse = paused ? (0.65f + 0.35f * (0.5f + 0.5f * sinf(breathPhase))) : 1.f;
                    DWORD accCol = activeAccentColor();
                    glyph(g, paused ? L"\uE708" : L"\uE721", cx - 101.f, cy, 17.f, scaleAlpha(accCol, pulse));
                    label(g,
                          failed   ? L"Retry"
                          : paused ? L"Wake tab"
                                   : L"New Tab     ·     Ctrl T",
                          {cx - 90.f, cy - 24.f, 192.f, 47.f}, 14.5f, white, true, true);
                    if (failed)
                        label(g, errorText, {cx - 200.f, cy - 70.f, 400.f, 40.f}, 16.5f, white, true, true);
                }
            }
            if (findOpen && !mode)
                drawFindBar(g);
            if (splitActive() && !mode)
                drawSplitDivider(g);
            if (peekOpen && !mode)
                drawPeekHeader(g);
            sidebarPaint(g);
            Pen winRim(0x22ffffff, 1.f);
            g.DrawRectangle(&winRim, 0.5f, 0.5f, width - 1.f, height - 1.f);
            if (mode || modalSpring.pos > 0.004f) {
                if (mode)
                    hits.clear();
                drawModal(g);
            }
        }
        BitmapData data{};
        Rect bounds(0, 0, w, h);
        if (buffer.LockBits(&bounds, ImageLockModeRead, PixelFormat32bppPARGB, &data) == Ok) {
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = data.Stride / 4;
            info.bmiHeader.biHeight = -h;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            SetDIBitsToDevice(dc, dirty.left, dirty.top, w, h, 0, 0, 0, h, data.Scan0, &info, DIB_RGB_COLORS);
            buffer.UnlockBits(&data);
        }
    }
    EndPaint(hwnd, &ps);
}
