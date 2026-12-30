#pragma once
#include "drawing.hpp"

struct Suggestion {
    int code, index;
    wstring name, detail, host;
    const wchar_t *icon;
};
static vector<Suggestion> rows;
static RectF modal;
static int modalVisualMode = 10;

static wstring input() {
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
    if (!animEnabled) {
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
    // Quarter-resolution cached shadow (~85 KB max) upscales ultra-softly with zero aliasing!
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
static void suggestions() {
    rows.clear();
    auto q = input();
    auto add = [&](int code, int i, wstring title, wstring desc, const wchar_t *icon,
                   const wstring &host = L"") {
        if (rows.size() >= 7)
            return;
        if (!q.empty() && code != 10 && code != 11 && code != 19 && !StrStrIW(title.c_str(), q.c_str()) &&
            !StrStrIW(desc.c_str(), q.c_str()))
            return;
        rows.push_back({code, i, std::move(title), std::move(desc), host, icon});
    };
    if (mode == 19)
        add(19, 0, q.empty() ? L"Name this space" : q, L"Rename space", L"\uE70F");
    else {
        if (!q.empty())
            add(mode == 11 ? 11 : 10, 0, q, L"Search Google or go to address", L"\uE721");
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
        }
        if (mode == 90) {
            add(9, 0, blocking ? L"Disable content blocking" : L"Enable content blocking",
                std::to_wstring(blockedCount) + L" requests blocked this session", L"\uEA18");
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
    if (kind && !mode)
        blurPage();
    POINT pos;
    GetCursorPos(&pos);
    ScreenToClient(win, &pos);
    mx = pos.x;
    my = pos.y;
    bool wasOpen = mode != 0;
    mode = kind;
    choice = 0;
    hover = -1;
    if (!mode) {
        ShowWindow(edit, SW_HIDE);
        pendingBlur = false;
        ++blurToken;
        KillTimer(win, TIMER_BLUR);
        if (animEnabled && modalSpring.pos > 0.04f && wasOpen) {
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
            if (animEnabled) {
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
        SetWindowTextW(edit, kind == 11 && current() ? tabs[selected].url.c_str()
                             : kind == 19            ? spaces[space].name.c_str()
                                                     : L"");
        suggestions();
        caretEpoch = nowSec();
        caretOn = true;
        ShowWindow(edit, SW_SHOW);
        SetFocus(edit);
        SendMessageW(edit, EM_SETSEL, 0, -1);
        if (animEnabled)
            kickAnim();
    }
    redraw();
}
static void hit(RectF r, int a, int i = 0) { hits.push_back({r, a, i}); }
static bool over(RectF r) { return !mode && r.Contains(mx / dpi, my / dpi); }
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

// Seamless owner-drawn transparent input text directly on frosted glass!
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
        const wchar_t *ph = modalVisualMode == 90 ? L"Search actions"
                            : modalVisualMode == 19 ? L"Space name"
                                                    : L"Search with Google or enter address";
        SolidBrush pb(scaleAlpha(0xffd9d7e4, 0.56f * alpha));
        g.DrawString(ph, -1, font, RectF(ix + 1.f, iy, iw, ih), cachedFormat(false), &pb);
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
    float ease = 1.f - (1.f - alpha) * (1.f - alpha);
    float dy = (1.f - ease) * 14.f;
    float inset = (1.f - ease) * 10.f;
    RectF m{modal.X + inset, modal.Y + dy + inset * 0.35f, std::max(40.f, modal.Width - inset * 2.f),
            std::max(40.f, modal.Height - inset * 0.7f)};

    // Soft cached ambient drop shadow (zero per-frame GraphicsPath churn!).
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

    // Translucent frosted glass modal surface (both header & body let desktop/backdrop glow through!).
    GraphicsPath outline;
    rounded(outline, m, 14.f);
    LinearGradientBrush surface(PointF(0.f, m.Y), PointF(0.f, m.GetBottom()),
                                Color(scaleAlpha(0x96141118, alpha)),
                                Color(scaleAlpha(0x820c0a0f, alpha)));
    Color tones[]{Color(scaleAlpha(0x96141118, alpha)), Color(scaleAlpha(0x8e100d14, alpha)),
                  Color(scaleAlpha(0x820c0a0f, alpha))};
    float locations[]{0.f, std::min(0.9f, 60.f / m.Height), 1.f};
    surface.SetInterpolationColors(tones, locations, 3);
    g.FillPath(&surface, &outline);
    // Crisp frosted top inner sheen & outer hairline glass border.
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
    for (int i = 0; i < int(rows.size()); i++) {
        auto &p = rows[i];
        float top = y + 66.f + 58.f * float(i);
        RectF r{x + 8.f, top, m.Width - 16.f, 55.f};
        if (mode)
            hit(r, 80, i);
        auto iconState = g.Save();
        if (alpha < 0.99f) {
            // Subtle crisp fade on row labels; icons scale slightly on modal entry.
            float cx = x + 32.f, cy = top + 27.5f;
            float s = 0.92f + 0.08f * ease;
            g.TranslateTransform(cx, cy);
            g.ScaleTransform(s, s);
            g.TranslateTransform(-cx, -cy);
        }
        if (!p.host.empty())
            brand(g, p.host, x + 32.f, top + 27.5f, 19.f);
        else
            glyph(g, p.icon ? p.icon : L"\uE774", x + 32.f, top + 27.5f, 17.f, scaleAlpha(accent, alpha));
        g.Restore(iconState);
        label(g, p.name, {x + 57.f, top + 4.f, m.Width - 115.f, 24.f}, 14.5f, scaleAlpha(white, alpha), true);
        label(g, p.detail, {x + 57.f, top + 27.f, m.Width - 110.f, 22.f}, 13.f, scaleAlpha(muted, alpha));
        if (choice == i)
            glyph(g, L"\uE751", m.GetRight() - 33.f, top + 28.f, 13.5f, scaleAlpha(muted, alpha));
    }
}

static void sidebarPaint(Graphics &g) {
    if (side <= 16.f)
        return;
    auto clipState = g.Save();
    g.SetClip(RectF(0.f, 0.f, side, height), CombineModeIntersect);

    // Subtle dark translucent traffic lights that bloom smoothly to red/amber/green on hover!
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

    // Navigation controls (kept aligned with smoke.py hit areas: back 148, fwd 181!).
    button(g, 96.f, 26.f, L"\uE700", 12);
    button(g, 140.f, 26.f, L"\uE72B", 53, canBack);
    button(g, 172.f, 26.f, L"\uE72A", 54, canForward);
    button(g, 206.f, 26.f, loading ? L"\uE711" : L"\uE72C", 22, current());

    // Recessed subtle dark-glass URL pill.
    RectF bar{10.f, 49.f, std::max(40.f, side - 20.f), 38.f};
    hit(bar, 11);
    bool barHot = over(bar);
    box(g, bar, 10.f, barHot ? 0x24ffffff : 0x200c090e, barHot ? 0x22ffffff : 0x16ffffff);
    topSheen(g, bar, 10.f, barHot ? 0x18ffffff : 0x0cffffff);
    glyph(g, current() ? (tabs[selected].url.rfind(L"https:", 0) == 0 ? L"\uE72E" : L"\uE946") : L"\uE721",
          27.f, 68.f, 13.5f, current() ? muted : 0x99d0ceda);
    label(g, current() ? tabs[selected].host : L"Search or enter address",
          {41.f, 49.f, std::max(10.f, side - 77.f), 37.f}, 13.f, current() ? white : 0x8cdad8e4);
    if (current())
        glyph(g, L"\uEA18", side - 28.f, 68.f, 13.5f, blocking ? accent : dim);

    // Favorites 3x2 grid with warm glass sheen & smooth 1.045x micro-pop hover!
    int cols = favs.size() > 6 ? 4 : 3;
    float fw = (side - 20.f - 7.f * float(cols - 1)) / float(cols);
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
        brand(g, favs[i].host, r.X + fw * 0.5f, r.Y + 26.f, 20.f);
        g.Restore(tState);
    }

    // Space header (• Personal).
    float top = 107.f + 59.f * float((favs.size() + cols - 1) / cols);
    dot(g, 21.f, top + 14.f, 5.2f, spaceAccentColor(space));
    label(g, spaces[space].name, {34.f, top, std::max(10.f, side - 48.f), 27.f}, 14.f, 0xfff0eef6, true);
    top += 34.f;
    float bottom = height - 54.f;

    bool hasPinned = std::any_of(tabs.begin(), tabs.end(), [](const Page &p) { return p.pinned; });
    if (reveal && current()) {
        bool pin = tabs[selected].pinned;
        float start = hasPinned ? (pin ? 57.f : 108.f) : 61.f;
        for (int i = 0; i < int(tabs.size()); i++) {
            if (tabs[i].pinned && !folded && (!pin || i < selected))
                start += 41.f;
            if (!pin && !tabs[i].pinned && i < selected)
                start += 41.f;
        }
        if (!pin || !folded)
            offset = std::min(start, std::max(offset, start + 44.f - (bottom - top)));
        reveal = false;
    }

    auto listState = g.Save();
    g.SetClip(RectF(0.f, top, side, std::max(1.f, bottom - top)), CombineModeIntersect);
    float y = top - offset;

    // Pinned section: ultra-minimal chip when empty, full collapsible folder when tabs are pinned!
    if (!hasPinned) {
        RectF chip{10.f, y + 2.f, std::max(40.f, side - 20.f), 24.f};
        if (chip.Y >= top - 4.f && chip.GetBottom() <= bottom + 4.f)
            hit(chip, 6);
        if (over(chip))
            box(g, chip, 6.f, 0x10ffffff);
        glyph(g, folded ? L"\uE76C" : L"\uE70D", 20.f, chip.Y + 12.f, 8.5f, dim);
        label(g, L"PINNED", {30.f, chip.Y, std::max(10.f, side - 48.f), 24.f}, 10.f, dim, true);
        line(g, 14.f, y + 31.f, side - 14.f, y + 31.f, 0x18ffffff);
        y += 38.f;
    } else {
        label(g, L"PINNED", {14.f, y, side - 28.f, 20.f}, 10.f, dim, true);
        y += 22.f;
        RectF group{10.f, y, side - 20.f, 32.f};
        if (group.Y >= top && group.GetBottom() <= bottom)
            hit(group, 6);
        if (over(group))
            box(g, group, 8.f, 0x12ffffff);
        glyph(g, folded ? L"\uE76C" : L"\uE70D", 20.f, y + 16.f, 9.5f, muted);
        box(g, {33.f, y + 10.f, 7.f, 5.f}, 1.5f, accent);
        box(g, {33.f, y + 12.f, 15.f, 10.5f}, 2.f, 0xff484358, accent);
        label(g, spaces[space].name, {54.f, y, side - 80.f, 31.f}, 13.f, 0xffcfced9);
        y += 35.f;
        if (!folded) {
            for (int i = 0; i < int(tabs.size()); i++) {
                if (!tabs[i].pinned)
                    continue;
                y += 41.f;
            }
        }
        line(g, 14.f, y + 6.f, side - 14.f, y + 6.f, 0x1cffffff);
        y += 16.f;
    }

    // Recompute exact tab row Y positions and draw gliding active tab pill first!
    float listStartY = top - offset + (hasPinned ? 22.f + 35.f : 38.f);
    float targetPillY = -1.f;
    vector<std::pair<int, float>> tabPositions;
    tabPositions.reserve(tabs.size());
    float curY = top - offset + (hasPinned ? 22.f + 35.f : 0.f);
    if (hasPinned && !folded) {
        for (int i = 0; i < int(tabs.size()); i++) {
            if (!tabs[i].pinned)
                continue;
            tabPositions.push_back({i, curY});
            if (i == selected)
                targetPillY = curY;
            curY += 41.f;
        }
    }
    float todayHeaderY = hasPinned ? (curY + 16.f) : listStartY;
    label(g, L"TODAY", {14.f, todayHeaderY, side - 28.f, 20.f}, 10.f, dim, true);
    float unpinnedY = todayHeaderY + 23.f;
    for (int i = 0; i < int(tabs.size()); i++) {
        if (tabs[i].pinned)
            continue;
        tabPositions.push_back({i, unpinnedY});
        if (i == selected)
            targetPillY = unpinnedY;
        unpinnedY += 41.f;
    }

    if (targetPillY >= 0.f) {
        if (!tabPillValid || !animEnabled) {
            tabPillSpring.snap(targetPillY);
            tabPillValid = true;
        } else if (std::abs(tabPillSpring.target - targetPillY) > 0.5f) {
            tabPillSpring.target = targetPillY;
            kickAnim();
        }
        RectF pill{10.f, tabPillSpring.pos, std::max(40.f, side - 20.f), 37.f};
        box(g, pill, 10.f, 0x26ffffff, 0x16ffffff);
        topSheen(g, pill, 10.f, 0x1cffffff);
    } else {
        tabPillValid = false;
    }

    for (auto &[i, ty] : tabPositions) {
        auto &p = tabs[i];
        RectF r{10.f, ty, std::max(40.f, side - 20.f), 37.f};
        if (r.GetBottom() <= top || r.Y >= bottom)
            continue;
        bool hot = over(r) && (my / dpi) >= top && (my / dpi) < bottom;
        RectF area = r;
        area.Intersect({0.f, top, side, std::max(1.f, bottom - top)});
        hit(area, 1, i);
        if (hot && i != selected)
            box(g, r, 10.f, 0x14ffffff);
        brand(g, p.host, 28.f, r.Y + 18.5f, 17.f);
        label(g, p.name, {45.f, r.Y, std::max(10.f, side - (hot ? 112.f : 68.f)), 36.f}, 13.5f,
              i == selected ? white : 0xffcccad6);
        if (hot) {
            glyph(g, L"\uE718", side - 52.f, r.Y + 18.5f, 12.5f, muted);
            hit({side - 64.f, r.Y + 4.f, 24.f, 28.f}, 5, i);
            glyph(g, L"\uE711", side - 27.f, r.Y + 18.5f, 11.5f);
            hit({side - 39.f, r.Y + 4.f, 25.f, 28.f}, 2, i);
        } else if (i == selected && paused) {
            float pulse = 0.55f + 0.45f * (0.5f + 0.5f * sinf(breathPhase));
            glyph(g, L"\uE708", side - 27.f, r.Y + 18.5f, 13.f, scaleAlpha(accent, pulse));
        }
    }

    // Signature Zen frosted rounded "+ New Tab" pill right below the tabs!
    float addY = unpinnedY + 3.f;
    RectF add{10.f, addY, std::max(40.f, side - 20.f), 39.f};
    if (add.Y >= top && add.GetBottom() <= bottom)
        hit(add, 10);
    bool addHot = over(add) || mode == 10;
    box(g, add, 10.f, addHot ? 0x2effffff : 0x1dffffff, addHot ? 0x24ffffff : 0x16ffffff);
    topSheen(g, add, 10.f, addHot ? 0x24ffffff : 0x18ffffff);
    glyph(g, L"\uE710", 28.f, addY + 19.5f, 13.5f, addHot ? white : 0xffdad8e4);
    label(g, L"New Tab", {44.f, addY, std::max(10.f, side - 72.f), 38.f}, 13.5f,
          addHot ? white : 0xffe4e2ec, addHot);

    limit = std::max(0.f, addY + 44.f + offset - bottom);
    g.Restore(listState);

    if (offset > limit) {
        offset = limit;
        redraw();
    }
    if (limit > 0.f) {
        float track = bottom - top, len = track * track / (limit + track);
        box(g, {side - 5.f, top + (track - len) * offset / limit, 2.f, len}, 1.f, 0x4affffff);
    }

    // Footer: gear left, minimal glowing Space dots center, + button right.
    float fy = height - 27.f;
    button(g, 25.f, fy, L"\uE713", 90);
    float step = std::min(28.f, 144.f / std::max(1, int(spaces.size())));
    for (int i = 0; i < int(spaces.size()); i++) {
        float x = side * 0.5f + (float(i) - (float(spaces.size()) - 1.f) * 0.5f) * step;
        RectF r{x - step * 0.5f, fy - 14.f, step, 28.f};
        hit(r, 3, i);
        DWORD col = spaceAccentColor(i);
        if (i == space) {
            dot(g, x, fy, std::min(11.f, step * 0.44f), scaleAlpha(col, 0.20f));
            Pen ring(scaleAlpha(col, 0.50f), 1.f);
            g.DrawEllipse(&ring, x - 8.5f, fy - 8.5f, 17.f, 17.f);
        } else if (over(r)) {
            dot(g, x, fy, std::min(10.f, step * 0.42f), 0x1affffff);
        }
        dot(g, x, fy, i == space ? 4.8f : 3.4f, i == space || over(r) ? col : (col & 0x77ffffff));
    }
    button(g, side - 25.f, fy, L"\uE710", 7, spaces.size() < 9);
    g.Restore(clipState);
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
            // Premultiplied SourceCopy keeps the glass backdrop crisp across repaints.
            g.SetCompositingMode(CompositingModeSourceCopy);
            SpacePalette pal = blendedPalette();
            LinearGradientBrush bg(PointF(0, 0), PointF(0.f, height), Color(0xff242430), Color(0xff1a1a22));
            Color colors[] = {
                Color(glass ? pal.sideStops[0] : (0xff000000 | (pal.sideStops[0] & 0x00ffffff))),
                Color(glass ? pal.sideStops[1] : (0xff000000 | (pal.sideStops[1] & 0x00ffffff))),
                Color(glass ? pal.sideStops[2] : (0xff000000 | (pal.sideStops[2] & 0x00ffffff)))};
            float stops[] = {0.f, 0.54f, 1.f};
            bg.SetInterpolationColors(colors, stops, 3);
            g.FillRectangle(&bg, 0.f, 0.f, width, height);
            g.SetCompositingMode(CompositingModeSourceOver);

            hits.clear();
            RectF card{side, 8.f, std::max(1.f, width - side - 8.f), std::max(1.f, height - 16.f)};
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
                    glyph(g, paused ? L"\uE708" : L"\uE721", cx - 101.f, cy, 17.f, scaleAlpha(accent, pulse));
                    label(g,
                          failed   ? L"Retry"
                          : paused ? L"Wake tab"
                                   : L"New Tab     ·     Ctrl T",
                          {cx - 90.f, cy - 24.f, 192.f, 47.f}, 14.5f, white, true, true);
                    if (failed)
                        label(g, errorText, {cx - 200.f, cy - 70.f, 400.f, 40.f}, 16.5f, white, true, true);
                }
            }
            sidebarPaint(g);
            // Crisp subtle outer window rim echoing Zen's glass frame.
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
