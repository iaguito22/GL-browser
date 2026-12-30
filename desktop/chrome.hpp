#pragma once
#include "drawing.hpp"

struct Suggestion {
    int code, index;
    wstring name, detail, host;
    const wchar_t *icon;
};
static vector<Suggestion> rows;
static RectF modal;
static float highlight, fromRow;
static ULONGLONG motionStart;
static void animateChoice() {
    float t = std::min(1.f, (GetTickCount64() - motionStart) / 90.f);
    highlight = choice + (fromRow - choice) * (1 - t) * (1 - t) * (1 - t);
    RECT dirty{px(modal.X + 4), px(modal.Y + 62), px(modal.GetRight() - 4), px(modal.GetBottom() - 3)};
    InvalidateRect(win, &dirty, FALSE);
    if (t < 1)
        SetTimer(win, 36, 16, nullptr);
}
static void selectChoice(int i) {
    if (i == choice)
        return;
    fromRow = highlight;
    choice = i;
    motionStart = GetTickCount64();
    BOOL animate = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
    if (!animate || std::abs(fromRow - i) > 1.1f)
        motionStart -= 100;
    animateChoice();
}
static wstring input() {
    wchar_t text[16384];
    GetWindowTextW(edit, text, 16384);
    return text;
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
    int cap = std::clamp(int((height - 110) / 58), 1, 7);
    if (int(rows.size()) > cap)
        rows.resize(cap);
    if (mode == 10 && q.empty() && rows.size() > 6)
        rows.resize(6);
    choice = std::clamp(choice, 0, std::max(0, int(rows.size()) - 1));
    highlight = float(choice);
    KillTimer(win, 36);
    float w = std::min(width - 54, 680.f), h = 72 + 58.f * rows.size();
    modal = {(width - w) * .5f, (height - h) * .5f, w, h};
    SetWindowPos(edit, HWND_TOP, px(modal.X + 51), px(modal.Y + 16), px(w - 145), px(30), SWP_NOACTIVATE);
    redraw();
}
static void palette(int kind) {
    if (kind && !mode)
        blurPage();
    POINT pos;
    GetCursorPos(&pos);
    ScreenToClient(win, &pos);
    mx = pos.x;
    my = pos.y;
    mode = kind;
    choice = 0;
    hover = -1;
    if (!mode) {
        ShowWindow(edit, SW_HIDE);
        pendingBlur = false;
        ++blurToken;
        KillTimer(win, 35);
        preview.reset();
        updateView();
        if (controller && !paused)
            controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        else
            SetFocus(win);
    } else {
        updateView();
        SetWindowTextW(edit, kind == 11 && current() ? tabs[selected].url.c_str()
                             : kind == 19            ? spaces[space].name.c_str()
                                                     : L"");
        InvalidateRect(edit, nullptr, TRUE);
        suggestions();
        ShowWindow(edit, SW_SHOW);
        SetFocus(edit);
        SendMessageW(edit, EM_SETSEL, 0, -1);
    }
    redraw();
}
static void hit(RectF r, int a, int i = 0) { hits.push_back({r, a, i}); }
static bool over(RectF r) { return !mode && r.Contains(mx / dpi, my / dpi); }
static void button(Graphics &g, float x, float y, const wchar_t *icon, int a, bool enabled = true) {
    RectF r{x - 14, y - 14, 28, 28};
    if (enabled) {
        hit(r, a);
        if (over(r))
            box(g, r, 7, 0x1fffffff);
    }
    glyph(g, icon, x, y, 15, enabled ? 0xffdedde5 : 0xff747382);
}
static void drawModal(Graphics &g) {
    auto m = modal;
    for (int j = 20; j > 0; j--) {
        float d = float(j);
        box(g, {m.X - d, m.Y - d * .55f + 6, m.Width + d * 2, m.Height + d * 1.65f}, 14 + d, 0x05000000);
    }
    GraphicsPath outline;
    rounded(outline, m, 13);
    LinearGradientBrush surface(PointF(0.f, m.Y), PointF(0.f, m.GetBottom()), Color(0xff141215),
                                Color(0xe70e0c10));
    Color tones[]{Color(0xff141215), Color(0xff141215), Color(0xeb0e0c10)};
    float locations[]{0.f, 54.f / m.Height, 1.f};
    surface.SetInterpolationColors(tones, locations, 3);
    g.FillPath(&surface, &outline);
    Pen border(0x3affffff, 1);
    g.DrawPath(&border, &outline);
    float x = m.X, y = m.Y;
    glyph(g, L"\uE721", x + 29, y + 31, 18, muted);
    box(g, {m.GetRight() - 74, y + 18, 56, 25}, 6, 0x09ffffff, 0x16ffffff);
    label(g,
          mode == 10   ? L"Ctrl T"
          : mode == 11 ? L"Ctrl L"
                       : L"Esc",
          {m.GetRight() - 74, y + 17, 56, 26}, 12, muted, false, true);
    line(g, x + 13, y + 60, m.GetRight() - 13, y + 60, 0x24ffffff);
    if (!rows.empty())
        box(g, {x + 8, y + 66 + 58 * highlight, m.Width - 16, 56}, 9, 0x16ffffff);
    for (int i = 0; i < int(rows.size()); i++) {
        auto &p = rows[i];
        float top = y + 66 + 58 * i;
        RectF r{x + 8, top, m.Width - 16, 56};
        hit(r, 80, i);

        if (!p.host.empty())
            brand(g, p.host, x + 32, top + 27, 19);
        else
            glyph(g, p.icon ? p.icon : L"\uE774", x + 32, top + 27, 17, accent);
        label(g, p.name, {x + 57, top + 4, m.Width - 115, 24}, 15, white, true);
        label(g, p.detail, {x + 57, top + 27, m.Width - 110, 23}, 14, muted);
        if (choice == i)
            glyph(g, L"\uE751", m.GetRight() - 33, top + 28, 14, muted);
    }
}
static void sidebarPaint(Graphics &g) {
    for (int i = 0; i < 3; i++) {
        float x = 22 + 21.f * i;
        RectF r{x - 10, 15, 20, 24};
        hit(r, 50 + i);
        DWORD colors[] = {0xffff6964, 0xffffbf49, 0xff38cc77};
        dot(g, x, 27, 6.1f, mode ? 0x30ffffff : colors[i]);
        if (over(r))
            label(g, i == 0 ? L"×" : i == 1 ? L"−" : L"+", r, 12, 0xdd271923, true, true);
    }
    button(g, 101, 27, L"\uE700", 12);
    button(g, 148, 27, L"\uE72B", 53, canBack);
    button(g, 181, 27, L"\uE72A", 54, canForward);
    button(g, 217, 27, loading ? L"\uE711" : L"\uE72C", 22, current());
    RectF bar{10, 54, side - 20, 40};
    hit(bar, 11);
    box(g, bar, 10, over(bar) ? 0x2dffffff : 0x1affffff, 0x0fffffff);
    glyph(g, current() ? (tabs[selected].url.rfind(L"https:", 0) == 0 ? L"\uE72E" : L"\uE946") : L"\uE721",
          29, 74, 14, muted);
    label(g, current() ? tabs[selected].host : L"Search or enter address", {43, 54, side - 79, 39}, 13.5f,
          current() ? white : muted);
    if (current())
        glyph(g, L"\uEA18", side - 30, 74, 14, blocking ? accent : dim);
    int cols = favs.size() > 6 ? 4 : 3;
    float fw = (side - 20 - 7 * (cols - 1)) / cols;
    for (int i = 0; i < int(favs.size()); i++) {
        RectF r{10 + (i % cols) * (fw + 7), 104.f + (i / cols) * 58, fw, 51};
        hit(r, 4, i);
        box(g, r, 11, over(r) ? 0x35ffffff : 0x20ffffff, 0x10ffffff);
        brand(g, favs[i].host, r.X + fw / 2, r.Y + 25.5f, 21);
    }
    float top = 112 + 58.f * ((favs.size() + cols - 1) / cols);
    DWORD colors[] = {0xffffbd72, 0xff76c8d6, 0xffb5a0fe, 0xffec96ac, 0xff96c2ff,
                      0xff94d2ac, 0xfffab185, 0xffda9ada, 0xffbecee1};
    dot(g, 23, top + 9, 6, colors[space]);
    label(g, spaces[space].name, {36, top - 5, side - 52, 27}, 14, 0xffedebf3, true);
    top += 35;
    float bottom = height - 56;
    if (reveal && current()) {
        bool pin = tabs[selected].pinned;
        float start = pin ? 61.f : 111.f;
        for (int i = 0; i < int(tabs.size()); i++) {
            if (tabs[i].pinned && !folded && (!pin || i < selected))
                start += 40;
            if (!pin && !tabs[i].pinned && i < selected)
                start += 40;
        }
        if (!pin || !folded) {
            offset = std::min(start, std::max(offset, start + 42 - (bottom - top)));
        }
        reveal = false;
    }
    auto state = g.Save();
    g.SetClip(RectF(0, top, side, bottom - top), CombineModeIntersect);
    float y = top - offset;
    auto section = [&](const wchar_t *title) {
        label(g, title, {16, y, side - 32, 21}, 10.8f, dim, true);
        y += 26;
    };
    auto tab = [&](int i) {
        auto &p = tabs[i];
        RectF r{10, y, side - 20, 37};
        y += 40;
        if (r.GetBottom() <= top || r.Y >= bottom)
            return;
        bool hot = over(r) && my / dpi >= top && my / dpi < bottom;
        RectF area = r;
        area.Intersect({0, top, side, bottom - top});
        hit(area, 1, i);
        if (i == selected || hot)
            box(g, r, 9, i == selected ? 0x24ffffff : 0x11ffffff);
        brand(g, p.host, 29, r.Y + 18.5f, 17);
        label(g, p.name, {46, r.Y, side - (hot ? 116.f : 70.f), 36}, 14, i == selected ? white : 0xffc7c6d1);
        if (hot) {
            glyph(g, L"\uE718", side - 54, r.Y + 18, 13, muted);
            hit({side - 66, r.Y + 4, 24, 28}, 5, i);
            glyph(g, L"\uE711", side - 28, r.Y + 18, 12);
            hit({side - 40, r.Y + 4, 25, 28}, 2, i);
        } else if (i == selected && paused)
            glyph(g, L"\uE708", side - 28, r.Y + 18, 13, accent);
    };
    section(L"P I N N E D");
    RectF group{10, y, side - 20, 32};
    if (group.Y >= top && group.GetBottom() <= bottom)
        hit(group, 6);
    if (over(group))
        box(g, group, 8, 0x11ffffff);
    glyph(g, folded ? L"\uE76C" : L"\uE70D", 22, y + 16, 10, muted);
    box(g, {35, y + 10, 7, 5}, 1.5f, accent);
    box(g, {35, y + 12, 16, 11}, 2, 0xff484358, accent);
    label(g, spaces[space].name, {57, y, side - 85, 31}, 13.5f, 0xffcfced9);
    y += 35;
    if (!folded)
        for (int i = 0; i < int(tabs.size()); i++)
            if (tabs[i].pinned)
                tab(i);
    line(g, 14, y + 10, side - 14, y + 10, 0x1effffff);
    y += 24;
    section(L"T O D A Y");
    for (int i = 0; i < int(tabs.size()); i++)
        if (!tabs[i].pinned)
            tab(i);
    RectF add{10, y, side - 20, 37};
    if (add.Y >= top && add.GetBottom() <= bottom)
        hit(add, 10);
    if (over(add) || mode == 10)
        box(g, add, 9, 0x19ffffff);
    glyph(g, L"\uE710", 29, y + 18, 14, muted);
    label(g, L"New Tab", {45, y, side - 75, 36}, 14, 0xffdedce6);
    limit = std::max(0.f, y + 42 + offset - bottom);
    g.Restore(state);
    if (offset > limit) {
        offset = limit;
        redraw();
    }
    if (limit > 0) {
        float track = bottom - top, len = track * track / (limit + track);
        box(g, {side - 5, top + (track - len) * offset / limit, 2, len}, 1, 0x55ffffff);
    }
    float fy = height - 28;
    button(g, 26, fy, L"\uE713", 90);
    float step = std::min(29.f, 150.f / spaces.size());
    for (int i = 0; i < int(spaces.size()); i++) {
        float x = side * .5f + (i - (spaces.size() - 1) * .5f) * step;
        RectF r{x - step * .5f, fy - 14, step, 28};
        hit(r, 3, i);
        if (i == space || over(r))
            dot(g, x, fy, std::min(12.f, step * .5f), 0x1affffff);
        dot(g, x, fy, i == space ? 5.4f : 3.6f, i == space || over(r) ? colors[i] : (colors[i] & 0x77ffffff));
    }
    button(g, side - 26, fy, L"\uE710", 7, spaces.size() < 9);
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
            // Write premultiplied pixels to the compositor. Painting over the
            // previous frame would make the glass opaque after a few repaints.
            g.SetCompositingMode(CompositingModeSourceCopy);
            LinearGradientBrush bg(PointF(0, 0), PointF(0.f, height), Color(0xff242430), Color(0xff1a1a22));
            Color colors[] = {Color(glass ? 0x9b251e25 : 0xff32262c), Color(glass ? 0x96533324 : 0xff51342d),
                              Color(glass ? 0xa01c2128 : 0xff20212a)};
            float stops[] = {0, .53f, 1};
            bg.SetInterpolationColors(colors, stops, 3);
            g.FillRectangle(&bg, 0.f, 0.f, width, height);
            g.SetCompositingMode(CompositingModeSourceOver);
            hits.clear();
            RectF card{side, 8, width - side - 8, height - 16};
            if (!IsWindowVisible(panel)) {
                if (dirty.right > px(side))
                    backdrop(g, card);
                if (!mode && (paused || failed || !owner)) {
                    float cx = card.X + card.Width / 2, cy = height * .5f;
                    RectF action{cx - 130, cy - 24, 260, 48};
                    box(g, action, 14, 0xcd1a1922, 0x35ffffff);
                    hit(action, failed ? 61 : paused ? 16 : 10);
                    glyph(g, paused ? L"\uE708" : L"\uE721", cx - 103, cy, 17, accent);
                    label(g,
                          failed   ? L"Retry"
                          : paused ? L"Wake tab"
                                   : L"New Tab     ·     Ctrl T",
                          {cx - 95, cy - 24, 197, 47}, 15, white, true, true);
                    if (failed)
                        label(g, errorText, {cx - 200, cy - 70, 400, 40}, 17, white, true, true);
                }
            }
            if (sidebar)
                sidebarPaint(g);
            if (mode) {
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
