#pragma once
#include "drawing.hpp"
#include "lan_sync.hpp"

// Hit action IDs for the Settings modal (200..299 range).
constexpr int ACT_SET_CAT = 200;
constexpr int ACT_SET_CLOSE = 201;
constexpr int ACT_SET_COMPACT = 202;
constexpr int ACT_SET_AUTOREVEAL = 203;
constexpr int ACT_SET_REDUCED = 204;
constexpr int ACT_SET_ADBLOCK = 205;
constexpr int ACT_SET_COSMETIC = 206;
constexpr int ACT_SET_ALLOW_CUR = 207;
constexpr int ACT_SET_ALLOW_DEL = 208;
constexpr int ACT_SET_HIBERNATE_NOW = 209;
constexpr int ACT_SET_ENGINE = 210;
constexpr int ACT_SET_EXPORT = 211;
constexpr int ACT_SET_IMPORT = 212;
constexpr int ACT_SET_LAN_TOGGLE = 213;
constexpr int ACT_SET_LAN_COPY = 214;
constexpr int ACT_SET_SLIDER = 220; // index = 0..3

static int hibernatePresetToSecs(int step) {
    static const int presets[] = {0, 10, 15, 30, 60, 120, 300};
    return presets[std::clamp(step, 0, 6)];
}
static int secsToHibernateStep(int secs) {
    if (secs <= 0)
        return 0;
    if (secs <= 12)
        return 1;
    if (secs <= 22)
        return 2;
    if (secs <= 45)
        return 3;
    if (secs <= 90)
        return 4;
    if (secs <= 210)
        return 5;
    return 6;
}
static wstring hibernateLabel(int secs) {
    if (secs <= 0)
        return L"Off";
    if (secs >= 60 && secs % 60 == 0)
        return std::to_wstring(secs / 60) + L"m";
    return std::to_wstring(secs) + L"s";
}

static void drawToggleSwitch(Graphics &g, RectF r, bool on, DWORD accentCol, float alpha) {
    DWORD track = on ? scaleAlpha(accentCol, 0.88f * alpha) : scaleAlpha(0x32ffffff, alpha);
    DWORD edge = on ? scaleAlpha(accentCol, 0.95f * alpha) : scaleAlpha(0x28ffffff, alpha);
    box(g, r, r.Height * 0.5f, track, edge);
    float thumbD = r.Height - 6.f;
    float tx = on ? (r.GetRight() - thumbD - 3.f) : (r.X + 3.f);
    dot(g, tx + thumbD * 0.5f, r.Y + r.Height * 0.5f, thumbD * 0.5f, scaleAlpha(0xffffffff, alpha));
}

static void drawSlider(Graphics &g, RectF r, float norm, DWORD accentCol, float alpha) {
    norm = std::clamp(norm, 0.f, 1.f);
    float cy = r.Y + r.Height * 0.5f;
    RectF track{r.X, cy - 3.f, r.Width, 6.f};
    box(g, track, 3.f, scaleAlpha(0x26ffffff, alpha));
    float fillW = std::max(6.f, r.Width * norm);
    box(g, {r.X, cy - 3.f, fillW, 6.f}, 3.f, scaleAlpha(accentCol, 0.92f * alpha));
    float kx = r.X + r.Width * norm;
    dot(g, kx, cy, 8.5f, scaleAlpha(0x30000000, alpha));
    dot(g, kx, cy, 7.2f, scaleAlpha(white, alpha));
    dot(g, kx, cy, 3.2f, scaleAlpha(accentCol, alpha));
}

static void drawLiveSimulator(Graphics &g, RectF boxRect, float alpha) {
    DWORD accCol = activeAccentColor();
    box(g, boxRect, 12.f, scaleAlpha(0x660e0c14, alpha), scaleAlpha(0x2affffff, alpha));
    topSheen(g, boxRect, 12.f, scaleAlpha(0x20ffffff, alpha));

    // Tiny miniature Lumen window centered cleanly inside the showcase box.
    float mw = std::min(boxRect.Width - 28.f, 340.f);
    float mh = boxRect.Height - 28.f;
    float mx0 = boxRect.X + 16.f;
    float my0 = boxRect.Y + 14.f;
    RectF miniWin{mx0, my0, mw, mh};

    // Soft smoky atmospheric gradient inside mini window representing desktop wallpaper glow.
    auto clipState = g.Save();
    GraphicsPath winClip;
    rounded(winClip, miniWin, 8.f);
    g.SetClip(&winClip, CombineModeIntersect);

    SpacePalette pal = paletteForAccent(spaceAccentIndex(space));
    LinearGradientBrush bg(PointF(mx0, my0), PointF(mx0 + mw, my0 + mh),
                           Color(scaleAlpha(0xff2c2430, alpha)),
                           Color(scaleAlpha(lerpColor(0xff1e2430, accCol, 0.34f), alpha)));
    g.FillRectangle(&bg, miniWin);

    // Mini sidebar scaling LIVE with Sidebar Width & Glass Opacity!
    float swNorm = float(std::clamp(settingsState.sidebarWidth, 200, 320) - 200) / 120.f;
    float miniSideW = 68.f + swNorm * 38.f;
    float glassK = float(std::clamp(settingsState.glassOpacity, 25, 95)) / 100.f;
    DWORD sideTint = scaleAlpha((DWORD(std::clamp(int(std::round(235.f * glassK)), 40, 240)) << 24) |
                                    (pal.sideStops[1] & 0x00ffffff),
                                alpha);
    SolidBrush sb(sideTint);
    g.FillRectangle(&sb, mx0, my0, miniSideW, mh);

    // Mini traffic dots.
    dot(g, mx0 + 8.f, my0 + 9.f, 2.2f, scaleAlpha(0xffff5f57, alpha));
    dot(g, mx0 + 15.f, my0 + 9.f, 2.2f, scaleAlpha(0xffffbd2e, alpha));
    dot(g, mx0 + 22.f, my0 + 9.f, 2.2f, scaleAlpha(0xff28c840, alpha));

    // Mini URL pill with live Shield badge.
    RectF miniUrl{mx0 + 6.f, my0 + 16.f, miniSideW - 12.f, 11.f};
    box(g, miniUrl, 3.5f, scaleAlpha(0x30000000, alpha), scaleAlpha(0x20ffffff, alpha));
    box(g, {miniUrl.X + 4.f, miniUrl.Y + 4.f, miniUrl.Width - 20.f, 3.f}, 1.5f, scaleAlpha(0x88ffffff, alpha));
    DWORD shCol = settingsState.adblockLevel == 0   ? 0xff706f7f
                  : settingsState.adblockLevel == 1 ? 0xffffbd72
                                                    : 0xff8ae2b0;
    dot(g, miniUrl.GetRight() - 6.f, miniUrl.Y + 5.5f, 2.8f, scaleAlpha(shCol, alpha));

    // Mini Favorites 3x2 grid.
    float fgap = 3.f, fw = (miniSideW - 12.f - fgap * 2.f) / 3.f;
    for (int i = 0; i < 6; i++) {
        RectF ft{mx0 + 6.f + float(i % 3) * (fw + fgap), my0 + 31.f + float(i / 3) * 14.f, fw, 11.f};
        box(g, ft, 3.f, scaleAlpha(0x24ffffff, alpha));
    }

    // Mini Space dot + tabs (compact mode shrinks height LIVE!).
    float tabH = settingsState.compactTabs ? 9.f : 12.5f;
    float ty = my0 + 62.f;
    dot(g, mx0 + 10.f, ty, 2.4f, scaleAlpha(accCol, alpha));
    box(g, {mx0 + 16.f, ty - 1.5f, std::min(36.f, miniSideW - 24.f), 3.f}, 1.5f, scaleAlpha(0xbbffffff, alpha));
    ty += 7.f;
    for (int i = 0; i < 3 && ty + tabH < my0 + mh - 6.f; i++) {
        RectF tr{mx0 + 6.f, ty, miniSideW - 12.f, tabH};
        if (i == 0)
            box(g, tr, 3.5f, scaleAlpha(lerpColor(0x36ffffff, accCol, 0.25f), alpha),
                scaleAlpha(0x22ffffff, alpha));
        dot(g, tr.X + 6.f, tr.Y + tabH * 0.5f, 2.f,
            scaleAlpha(i == 0 ? accCol : 0x77b3b1c0, alpha));
        box(g, {tr.X + 12.f, tr.Y + tabH * 0.5f - 1.5f, tr.Width - 20.f, 3.f}, 1.5f,
            scaleAlpha(i == 0 ? 0xe0ffffff : 0x66ffffff, alpha));
        ty += tabH + 2.5f;
    }

    // Mini rounded WebView card curving LIVE with Corner Radius!
    float miniRad = activeCornerRadius() * 0.72f;
    RectF miniCard{mx0 + miniSideW + 2.f, my0 + 5.f, mw - miniSideW - 7.f, mh - 10.f};
    box(g, miniCard, miniRad, scaleAlpha(0xe6181720, alpha), scaleAlpha(0x2cffffff, alpha));
    // Mini webpage skeleton content inside card.
    box(g, {miniCard.X + 12.f, miniCard.Y + 14.f, miniCard.Width * 0.52f, 7.f}, 3.f,
        scaleAlpha(lerpColor(0x40ffffff, accCol, 0.4f), alpha));
    box(g, {miniCard.X + 12.f, miniCard.Y + 26.f, miniCard.Width - 24.f, 3.5f}, 1.5f, scaleAlpha(0x28ffffff, alpha));
    box(g, {miniCard.X + 12.f, miniCard.Y + 34.f, miniCard.Width * 0.78f, 3.5f}, 1.5f, scaleAlpha(0x22ffffff, alpha));
    if (splitActive()) {
        float sx = miniCard.X + miniCard.Width * float(splitRatio) / 100.f;
        line(g, sx, miniCard.Y + 4.f, sx, miniCard.GetBottom() - 4.f, scaleAlpha(accCol, 0.7f * alpha), 1.5f);
    }
    // Mini badge inside card showing Hibernate status & adblock tier.
    RectF chip{miniCard.X + 12.f, miniCard.GetBottom() - 25.f, std::min(120.f, miniCard.Width - 24.f), 15.f};
    box(g, chip, 4.f, scaleAlpha(0x20ffffff, alpha));
    wstring chipTxt = (settingsState.adblockLevel == 0 ? L"Shield Off"
                       : settingsState.adblockLevel == 1 ? L"Std · 199"
                                                         : L"Agg · 381");
    label(g, chipTxt, chip, 9.5f, scaleAlpha(shCol, alpha), true, true);

    g.Restore(clipState);
    Pen rim(scaleAlpha(0x36ffffff, alpha), 1.f);
    g.DrawPath(&rim, &winClip);

    // Live telemetry summary on the right side of the simulator card.
    float rx = mx0 + mw + 16.f;
    float rw = std::max(40.f, boxRect.GetRight() - rx - 14.f);
    if (rw > 90.f) {
        label(g, L"LIVE PREVIEW", {rx, my0 + 2.f, rw, 16.f}, 10.f, scaleAlpha(accCol, alpha), true);
        label(g, L"Changes apply immediately", {rx, my0 + 18.f, rw, 18.f}, 12.f, scaleAlpha(muted, alpha));
        wchar_t stats[160] = {};
        swprintf_s(stats, L"Glass %d%%  ·  Side %dpx\nRadius %dpx  ·  %s", settingsState.glassOpacity,
                   settingsState.sidebarWidth, settingsState.cornerRadius,
                   settingsState.compactTabs ? L"Compact" : L"Regular");
        label(g, stats, {rx, my0 + 44.f, rw, 44.f}, 11.5f, scaleAlpha(white, 0.9f * alpha));
        wstring hib = settingsState.hibernateSecs == 0 ? L"Manual sleep"
                                                       : (L"Sleep " + hibernateLabel(settingsState.hibernateSecs));
        RectF pill{rx, my0 + 92.f, std::min(rw, 130.f), 22.f};
        box(g, pill, 6.f, scaleAlpha(0x18ffffff, alpha), scaleAlpha(0x22ffffff, alpha));
        label(g, hib, pill, 10.5f, scaleAlpha(accCol, alpha), true, true);
    }
}

static void drawSettingsModal(Graphics &g, float alpha) {
    float ease = 1.f - (1.f - alpha) * (1.f - alpha);
    float mw = std::min(width - 48.f, 840.f);
    float mh = std::min(height - 52.f, 584.f);
    RectF base{(width - mw) * 0.5f, (height - mh) * 0.5f, mw, mh};
    settingsRect = base;
    float dy = (1.f - ease) * 14.f;
    RectF m{base.X, base.Y + dy, base.Width, base.Height};

    // Cached shadow underneath modal.
    int sw = int(std::round(base.Width)), sh = int(std::round(base.Height));
    if (modalShadowBmp && shadowKeyW == sw && shadowKeyH == sh) {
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

    DWORD accCol = activeAccentColor();
    GraphicsPath outline;
    rounded(outline, m, 16.f);
    LinearGradientBrush bg(PointF(0.f, m.Y), PointF(0.f, m.GetBottom()),
                           Color(scaleAlpha(0xc815121c, alpha)), Color(scaleAlpha(0xbe0e0c13, alpha)));
    g.FillPath(&bg, &outline);
    topSheen(g, {m.X + 2.f, m.Y + 0.5f, m.Width - 4.f, 1.f}, 14.f, scaleAlpha(0x2effffff, alpha));
    Pen border(scaleAlpha(0x3affffff, alpha), 1.f);
    g.DrawPath(&border, &outline);

    // Left category rail.
    float railW = 176.f;
    box(g, {m.X, m.Y, railW, m.Height}, 16.f, scaleAlpha(0x240a0810, alpha));
    line(g, m.X + railW, m.Y + 12.f, m.X + railW, m.GetBottom() - 12.f, scaleAlpha(0x1cffffff, alpha));
    label(g, L"Settings", {m.X + 20.f, m.Y + 18.f, railW - 36.f, 28.f}, 18.f, scaleAlpha(white, alpha), true);
    label(g, L"Lumen v2", {m.X + 20.f, m.Y + 42.f, railW - 36.f, 16.f}, 11.f, scaleAlpha(muted, alpha));

    struct CatDef {
        const wchar_t *name;
        const wchar_t *icon;
    };
    static const CatDef cats[5] = {
        {L"Appearance", L"\uE790"},
        {L"Adblock & Privacy", L"\uEA18"},
        {L"Performance", L"\uE9D9"},
        {L"Search & Sync", L"\uE895"},
        {L"Shortcuts", L"\uE765"},
    };
    for (int i = 0; i < 5; i++) {
        RectF cr{m.X + 10.f, m.Y + 74.f + float(i) * 40.f, railW - 20.f, 34.f};
        hits.push_back({cr, ACT_SET_CAT, i});
        bool active = (settingsCat == i);
        bool hot = cr.Contains(mx / dpi, my / dpi);
        if (active)
            box(g, cr, 9.f, scaleAlpha(lerpColor(0x22ffffff, accCol, 0.25f), alpha),
                scaleAlpha(lerpColor(0x18ffffff, accCol, 0.45f), alpha));
        else if (hot)
            box(g, cr, 9.f, scaleAlpha(0x14ffffff, alpha));
        glyph(g, cats[i].icon, cr.X + 18.f, cr.Y + 17.f, 13.5f,
              scaleAlpha(active ? accCol : muted, alpha));
        label(g, cats[i].name, {cr.X + 34.f, cr.Y, cr.Width - 40.f, cr.Height}, 12.5f,
              scaleAlpha(active ? white : muted, alpha), active);
    }

    // Close button at bottom-left of rail.
    RectF doneBtn{m.X + 14.f, m.GetBottom() - 48.f, railW - 28.f, 32.f};
    hits.push_back({doneBtn, ACT_SET_CLOSE, 0});
    box(g, doneBtn, 8.f, scaleAlpha(doneBtn.Contains(mx / dpi, my / dpi) ? 0x26ffffff : 0x16ffffff, alpha),
        scaleAlpha(0x20ffffff, alpha));
    label(g, L"Done   ·   Esc", doneBtn, 12.f, scaleAlpha(white, alpha), true, true);

    // Right pane coordinates.
    float px0 = m.X + railW + 20.f;
    float pw = m.Width - railW - 40.f;
    float py0 = m.Y + 16.f;

    // Live interactive visual simulator at top of right pane!
    RectF simRect{px0, py0, pw, 144.f};
    drawLiveSimulator(g, simRect, alpha);
    float y = simRect.GetBottom() + 18.f;

    auto drawRowToggle = [&](const wchar_t *title, const wchar_t *desc, bool on, int actionId) {
        RectF row{px0, y, pw, 44.f};
        hits.push_back({row, actionId, 0});
        box(g, row, 10.f, scaleAlpha(row.Contains(mx / dpi, my / dpi) ? 0x14ffffff : 0x0affffff, alpha),
            scaleAlpha(0x12ffffff, alpha));
        label(g, title, {row.X + 14.f, row.Y + 4.f, pw - 90.f, 20.f}, 13.f, scaleAlpha(white, alpha), true);
        label(g, desc, {row.X + 14.f, row.Y + 23.f, pw - 90.f, 16.f}, 11.f, scaleAlpha(muted, alpha));
        drawToggleSwitch(g, {row.GetRight() - 56.f, row.Y + 10.f, 44.f, 24.f}, on, accCol, alpha);
        y += 50.f;
    };

    if (settingsCat == 0) {
        // Appearance: sliders + Space accent swatches + 3 toggles.
        auto drawSliderRow = [&](int sliderIdx, const wchar_t *title, const wstring &valText, float norm) {
            label(g, title, {px0 + 2.f, y, 220.f, 20.f}, 12.5f, scaleAlpha(white, alpha), true);
            label(g, valText, {px0 + pw - 90.f, y, 88.f, 20.f}, 12.f, scaleAlpha(accCol, alpha), true, true);
            RectF sr{px0 + 2.f, y + 20.f, pw - 4.f, 20.f};
            settingsSliderRects[sliderIdx] = sr;
            hits.push_back({sr, ACT_SET_SLIDER, sliderIdx});
            drawSlider(g, sr, norm, accCol, alpha);
            y += 46.f;
        };
        drawSliderRow(0, L"Glass Opacity", std::to_wstring(settingsState.glassOpacity) + L"%",
                      float(settingsState.glassOpacity - 25) / 70.f);
        drawSliderRow(1, L"Sidebar Width", std::to_wstring(settingsState.sidebarWidth) + L" px",
                      float(settingsState.sidebarWidth - 200) / 120.f);
        drawSliderRow(2, L"Card Corner Radius", std::to_wstring(settingsState.cornerRadius) + L" px",
                      float(settingsState.cornerRadius) / 20.f);

        // Per-Space Accent swatch picker (9 dots).
        label(g, L"Space Accent Color", {px0 + 2.f, y + 2.f, 180.f, 22.f}, 12.5f, scaleAlpha(white, alpha),
              true);
        int curAcc = spaceAccentIndex(space);
        for (int i = 0; i < 9; i++) {
            float sx = px0 + 190.f + float(i) * 32.f;
            float sy = y + 13.f;
            RectF hitR{sx - 12.f, sy - 12.f, 24.f, 24.f};
            hits.push_back({hitR, 29, i});
            DWORD col = spaceAccentColor(i);
            if (i == curAcc) {
                dot(g, sx, sy, 11.5f, scaleAlpha(col, 0.28f * alpha));
                Pen ring(scaleAlpha(white, alpha), 1.6f);
                g.DrawEllipse(&ring, sx - 9.5f, sy - 9.5f, 19.f, 19.f);
            }
            dot(g, sx, sy, 7.2f, scaleAlpha(col, alpha));
        }
        y += 38.f;

        drawRowToggle(L"Compact Tabs", L"Tighter 30px tab rows for dense workspaces", settingsState.compactTabs,
                      ACT_SET_COMPACT);
        drawRowToggle(L"Auto-reveal Sidebar", L"Hover left 8px edge when collapsed to float sidebar open",
                      settingsState.sidebarAutoReveal, ACT_SET_AUTOREVEAL);
        drawRowToggle(L"Reduced Motion", L"Disable spring transitions for instant snaps",
                      settingsState.reducedMotion, ACT_SET_REDUCED);
    } else if (settingsCat == 1) {
        // Adblock & Privacy.
        label(g, L"Blocking Strength", {px0 + 2.f, y, 220.f, 20.f}, 13.f, scaleAlpha(white, alpha), true);
        wchar_t blkBadge[64] = {};
        swprintf_s(blkBadge, L"%llu blocked this session", static_cast<unsigned long long>(blockedCount));
        label(g, blkBadge, {px0 + pw - 200.f, y, 198.f, 20.f}, 11.5f, scaleAlpha(accCol, alpha), true, true);
        y += 26.f;

        struct Tier {
            const wchar_t *name;
            const wchar_t *sub;
        };
        static const Tier tiers[3] = {
            {L"Off", L"0 rules"},
            {L"Standard", L"199 domains"},
            {L"Aggressive", L"381 + 19 path"},
        };
        float segGap = 8.f, segW = (pw - segGap * 2.f) / 3.f;
        for (int i = 0; i < 3; i++) {
            RectF sr{px0 + float(i) * (segW + segGap), y, segW, 56.f};
            hits.push_back({sr, ACT_SET_ADBLOCK, i});
            bool active = (settingsState.adblockLevel == i);
            box(g, sr, 10.f,
                scaleAlpha(active ? lerpColor(0x28ffffff, accCol, 0.25f) : 0x10ffffff, alpha),
                scaleAlpha(active ? accCol : 0x1cffffff, alpha));
            label(g, tiers[i].name, {sr.X, sr.Y + 8.f, sr.Width, 22.f}, 13.5f,
                  scaleAlpha(active ? white : muted, alpha), true, true);
            label(g, tiers[i].sub, {sr.X, sr.Y + 30.f, sr.Width, 16.f}, 10.5f,
                  scaleAlpha(active ? accCol : dim, alpha), false, true);
        }
        y += 70.f;

        drawRowToggle(L"Cosmetic Ad Hiding",
                      L"Static 347 B CSS (zero MutationObservers, zero Speedometer cost)",
                      settingsState.cosmeticFilter, ACT_SET_COSMETIC);

        y += 6.f;
        label(g, L"Site Allowlist", {px0 + 2.f, y, 200.f, 20.f}, 13.f, scaleAlpha(white, alpha), true);
        if (current()) {
            bool isAl = currentPageAllowlisted();
            RectF addBtn{px0 + pw - 190.f, y - 3.f, 188.f, 26.f};
            hits.push_back({addBtn, ACT_SET_ALLOW_CUR, 0});
            box(g, addBtn, 7.f, scaleAlpha(isAl ? 0x30ff6b6b : 0x24ffffff, alpha),
                scaleAlpha(isAl ? 0x55ff6b6b : 0x26ffffff, alpha));
            wstring txt = (isAl ? L"Remove " : L"+ Allow ") + tabs[selected].host;
            label(g, txt, addBtn, 11.f, scaleAlpha(white, alpha), true, true);
        }
        y += 32.f;

        RectF chipBox{px0, y, pw, std::max(60.f, m.GetBottom() - y - 20.f)};
        box(g, chipBox, 10.f, scaleAlpha(0x0cffffff, alpha), scaleAlpha(0x16ffffff, alpha));
        if (settingsState.allowlist.empty()) {
            label(g, L"No sites allowlisted yet. Protection is active everywhere.", chipBox, 12.f,
                  scaleAlpha(dim, alpha), false, true);
        } else {
            float cx = chipBox.X + 12.f, cy = chipBox.Y + 12.f;
            for (int i = 0; i < int(settingsState.allowlist.size()); i++) {
                const auto &dom = settingsState.allowlist[i];
                float cw = std::clamp(float(dom.size()) * 7.2f + 36.f, 74.f, 220.f);
                if (cx + cw > chipBox.GetRight() - 10.f) {
                    cx = chipBox.X + 12.f;
                    cy += 34.f;
                }
                if (cy + 26.f > chipBox.GetBottom() - 6.f)
                    break;
                RectF cr{cx, cy, cw, 26.f};
                hits.push_back({cr, ACT_SET_ALLOW_DEL, i});
                box(g, cr, 7.f, scaleAlpha(0x1cffffff, alpha), scaleAlpha(0x20ffffff, alpha));
                label(g, dom, {cr.X + 10.f, cr.Y, cw - 30.f, 25.f}, 11.5f, scaleAlpha(white, alpha));
                label(g, L"×", {cr.GetRight() - 22.f, cr.Y, 18.f, 25.f}, 13.f, scaleAlpha(muted, alpha),
                      true, true);
                cx += cw + 8.f;
            }
        }
    } else if (settingsCat == 2) {
        // Performance & RAM.
        label(g, L"Auto-Hibernate Timeout", {px0 + 2.f, y, 240.f, 20.f}, 13.f, scaleAlpha(white, alpha), true);
        label(g, settingsState.hibernateSecs == 0 ? L"Manual only"
                                                  : hibernateLabel(settingsState.hibernateSecs),
              {px0 + pw - 110.f, y, 108.f, 20.f}, 12.f, scaleAlpha(accCol, alpha), true, true);
        RectF sr{px0 + 2.f, y + 24.f, pw - 4.f, 20.f};
        settingsSliderRects[3] = sr;
        hits.push_back({sr, ACT_SET_SLIDER, 3});
        drawSlider(g, sr, float(secsToHibernateStep(settingsState.hibernateSecs)) / 6.f, accCol, alpha);
        y += 50.f;
        label(g, L"Off   ·   10s   ·   15s   ·   30s   ·   1m   ·   2m   ·   5m", {px0, y, pw, 16.f}, 10.5f,
              scaleAlpha(dim, alpha), false, true);
        y += 30.f;

        // 4 live metric cards.
        wstring wvState = !owner ? L"Idle (0 proc)"
                          : paused ? L"Sleeping"
                          : isViewSuspended ? L"Suspended"
                                            : L"Active";
        struct Card {
            const wchar_t *k;
            wstring v;
        };
        Card cards[4] = {
            {L"WebView2 State", wvState},
            {L"Ads Blocked", std::to_wstring(blockedCount)},
            {L"Favicon Cache", std::to_wstring(cachedFaviconCount()) + L" / 48"},
            {L"Tabs / Closed", std::to_wstring(tabs.size()) + L" / " + std::to_wstring(closedCount)},
        };
        float cg = 10.f, cw = (pw - cg) * 0.5f;
        for (int i = 0; i < 4; i++) {
            RectF cr{px0 + float(i % 2) * (cw + cg), y + float(i / 2) * 68.f, cw, 58.f};
            box(g, cr, 10.f, scaleAlpha(0x12ffffff, alpha), scaleAlpha(0x1cffffff, alpha));
            label(g, cards[i].k, {cr.X + 14.f, cr.Y + 8.f, cr.Width - 28.f, 16.f}, 11.f,
                  scaleAlpha(muted, alpha));
            label(g, cards[i].v, {cr.X + 14.f, cr.Y + 26.f, cr.Width - 28.f, 24.f}, 16.f,
                  scaleAlpha(i == 0 ? accCol : white, alpha), true);
        }
        y += 148.f;

        // Action button: Hibernate Now / Wake Tab.
        RectF hBtn{px0, y, pw, 42.f};
        hits.push_back({hBtn, ACT_SET_HIBERNATE_NOW, 0});
        box(g, hBtn, 10.f, scaleAlpha(lerpColor(0x1cffffff, accCol, 0.22f), alpha),
            scaleAlpha(accCol, 0.48f * alpha));
        label(g, paused ? L"Wake Active Tab" : L"Hibernate Active Tab Now   ·   Ctrl + H", hBtn, 13.f,
              scaleAlpha(white, alpha), true, true);
        y += 52.f;
        label(g, L"Single shared WebView2 env · Extensions, autofill & unused subsystems OFF · Default V8 + HW GPU ON.",
              {px0, y, pw, 18.f}, 10.5f, scaleAlpha(dim, alpha), false, true);
    } else if (settingsCat == 3) {
        // Search & Sync.
        label(g, L"Default Search Engine", {px0 + 2.f, y, 220.f, 20.f}, 13.f, scaleAlpha(white, alpha), true);
        y += 26.f;
        float eg = 8.f, ew = (pw - eg * 3.f) / 4.f;
        for (int i = 0; i < 4; i++) {
            RectF er{px0 + float(i) * (ew + eg), y, ew, 42.f};
            hits.push_back({er, ACT_SET_ENGINE, i});
            bool active = (settingsState.searchEngine == i);
            box(g, er, 9.f,
                scaleAlpha(active ? lerpColor(0x28ffffff, accCol, 0.25f) : 0x10ffffff, alpha),
                scaleAlpha(active ? accCol : 0x1cffffff, alpha));
            label(g, searchEngineName(i), er, 12.5f, scaleAlpha(active ? white : muted, alpha), active, true);
        }
        y += 62.f;

        label(g, L"Sync Bundle (Spaces, Favorites & History)", {px0 + 2.f, y, pw, 20.f}, 13.f,
              scaleAlpha(white, alpha), true);
        y += 28.f;
        float bgap = 10.f, bw = (pw - bgap) * 0.5f;
        RectF expBtn{px0, y, bw, 42.f}, impBtn{px0 + bw + bgap, y, bw, 42.f};
        hits.push_back({expBtn, ACT_SET_EXPORT, 0});
        hits.push_back({impBtn, ACT_SET_IMPORT, 0});
        box(g, expBtn, 10.f, scaleAlpha(0x18ffffff, alpha), scaleAlpha(0x24ffffff, alpha));
        box(g, impBtn, 10.f, scaleAlpha(0x18ffffff, alpha), scaleAlpha(0x24ffffff, alpha));
        label(g, L"Export Sync JSON…", expBtn, 13.f, scaleAlpha(white, alpha), true, true);
        label(g, L"Import Sync JSON…", impBtn, 13.f, scaleAlpha(white, alpha), true, true);
        y += 62.f;

        // Optional LAN Wi-Fi Sync server.
        bool lanOn = lan::isRunning();
        drawRowToggle(L"LAN Wi-Fi Sync Server",
                      L"Optional local HTTP server for Lumen Mobile (0 threads when off)", lanOn,
                      ACT_SET_LAN_TOGGLE);
        if (lanOn) {
            RectF urlBox{px0, y, pw - 96.f, 38.f};
            box(g, urlBox, 9.f, scaleAlpha(0x20000000, alpha), scaleAlpha(accCol, 0.42f * alpha));
            label(g, lan::url(), {urlBox.X + 12.f, urlBox.Y, urlBox.Width - 20.f, urlBox.Height}, 11.f,
                  scaleAlpha(white, alpha), false, false, 3);
            RectF copyBtn{px0 + pw - 86.f, y, 86.f, 38.f};
            hits.push_back({copyBtn, ACT_SET_LAN_COPY, 0});
            box(g, copyBtn, 9.f, scaleAlpha(0x24ffffff, alpha), scaleAlpha(0x28ffffff, alpha));
            label(g, L"Copy URL", copyBtn, 12.f, scaleAlpha(white, alpha), true, true);
        }
    } else if (settingsCat == 4) {
        // Shortcuts reference card.
        struct ShortcutRow {
            const wchar_t *keys;
            const wchar_t *desc;
        };
        static const ShortcutRow sc[14] = {
            {L"Ctrl + T", L"New tab / Command Bar"},
            {L"Ctrl + L", L"Focus URL bar"},
            {L"Ctrl + F", L"Find on page"},
            {L"Ctrl + S", L"Toggle sidebar"},
            {L"Ctrl + Shift + T", L"Reopen closed tab"},
            {L"Ctrl + H", L"Hibernate / wake tab"},
            {L"Ctrl + D", L"Favorite current site"},
            {L"Ctrl + 1..9", L"Switch Space"},
            {L"Ctrl + ,", L"Open Settings"},
            {L"Ctrl + Shift + P", L"Command Palette"},
            {L"Shift + Click", L"Peek floating preview"},
            {L"Drag Tab", L"Reorder / drop in folder"},
            {L"Shift+R-Click", L"Tab menu (Split, Move)"},
            {L"F5 / Esc", L"Reload / Stop or close"},
        };
        float cg = 14.f, cw = (pw - cg) * 0.5f;
        for (int i = 0; i < 14; i++) {
            int col = i / 7, row = i % 7;
            float rx = px0 + float(col) * (cw + cg);
            float ry = y + float(row) * 44.f;
            RectF card{rx, ry, cw, 36.f};
            box(g, card, 8.f, scaleAlpha(0x0fffffff, alpha), scaleAlpha(0x16ffffff, alpha));
            RectF keycap{rx + 8.f, ry + 7.f, 108.f, 22.f};
            box(g, keycap, 5.f, scaleAlpha(0x1cffffff, alpha), scaleAlpha(0x28ffffff, alpha));
            label(g, sc[i].keys, keycap, 10.5f, scaleAlpha(accCol, alpha), true, true);
            label(g, sc[i].desc, {rx + 124.f, ry, cw - 130.f, 36.f}, 11.5f, scaleAlpha(white, alpha));
        }
    }
}
