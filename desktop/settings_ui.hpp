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
constexpr int ACT_SET_COMPACT_FLOAT = 215;
constexpr int ACT_SET_NIGHT_SHADE = 216;
constexpr int ACT_SET_SPACE_ICON = 217;
constexpr int ACT_SET_TAB_LAYOUT = 218;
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

static void drawToggleSwitch(ID2D1DeviceContext *ctx, RectF r, bool on, DWORD accentCol, float alpha) {
    DWORD track = on ? scaleAlpha(accentCol, 0.88f * alpha) : scaleAlpha(0x32ffffff, alpha);
    DWORD edge = on ? scaleAlpha(accentCol, 0.95f * alpha) : scaleAlpha(0x28ffffff, alpha);
    box(ctx, r, r.Height * 0.5f, track, edge);
    float thumbD = r.Height - 6.f;
    float tx = on ? (r.GetRight() - thumbD - 3.f) : (r.X + 3.f);
    dot(ctx, tx + thumbD * 0.5f, r.Y + r.Height * 0.5f, thumbD * 0.5f, scaleAlpha(0xffffffff, alpha));
}

static void drawSlider(ID2D1DeviceContext *ctx, RectF r, float norm, DWORD accentCol, float alpha) {
    norm = std::clamp(norm, 0.f, 1.f);
    float cy = r.Y + r.Height * 0.5f;
    RectF track{r.X, cy - 3.f, r.Width, 6.f};
    box(ctx, track, 3.f, scaleAlpha(0x26ffffff, alpha));
    float fillW = std::max(6.f, r.Width * norm);
    box(ctx, {r.X, cy - 3.f, fillW, 6.f}, 3.f, scaleAlpha(accentCol, 0.92f * alpha));
    float kx = r.X + r.Width * norm;
    dot(ctx, kx, cy, 8.5f, scaleAlpha(0x30000000, alpha));
    dot(ctx, kx, cy, 7.2f, scaleAlpha(white, alpha));
    dot(ctx, kx, cy, 3.2f, scaleAlpha(accentCol, alpha));
}

static void drawLiveSimulator(ID2D1DeviceContext *ctx, RectF boxRect, float alpha) {
    DWORD accCol = activeAccentColor();
    box(ctx, boxRect, 12.f, scaleAlpha(0x660e0c14, alpha), scaleAlpha(0x2affffff, alpha));
    topSheen(ctx, boxRect, 12.f, scaleAlpha(0x20ffffff, alpha));

    // Tiny miniature GL window centered cleanly inside the showcase box.
    float mw = std::min(boxRect.Width - 28.f, 340.f);
    float mh = boxRect.Height - 28.f;
    float mx0 = boxRect.X + 16.f;
    float my0 = boxRect.Y + 14.f;
    RectF miniWin{mx0, my0, mw, mh};

    // Diagonal atmospheric gradient inside mini window representing desktop wallpaper glow.
    SpacePalette pal = paletteForAccent(spaceAccentIndex(space));
    {
        D2D1_GRADIENT_STOP gs[2] = {
            {0.f, colorFromARGB(scaleAlpha(0xff2c2430, alpha))},
            {1.f, colorFromARGB(scaleAlpha(lerpColor(0xff1e2430, accCol, 0.34f), alpha))},
        };
        ComPtr<ID2D1GradientStopCollection> gsc;
        ComPtr<ID2D1LinearGradientBrush> bg;
        if (SUCCEEDED(ctx->CreateGradientStopCollection(gs, 2, &gsc)) &&
            SUCCEEDED(ctx->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties(D2D1::Point2F(mx0, my0),
                                                    D2D1::Point2F(mx0 + mw, my0 + mh)),
                gsc.Get(), &bg))) {
            ctx->FillRoundedRectangle(D2D1::RoundedRect(miniWin.toD2D(), 8.f, 8.f), bg.Get());
        }
    }

    float swNorm = float(std::clamp(settingsState.sidebarWidth, 200, 320) - 200) / 120.f;
    float miniSideW = 68.f + swNorm * 38.f;
    float glassK = float(std::clamp(settingsState.glassOpacity, 25, 95)) / 100.f;
    DWORD sideTint = scaleAlpha((DWORD(std::clamp(int(std::round(235.f * glassK)), 40, 240)) << 24) |
                                    (pal.sideStops[1] & 0x00ffffff),
                                alpha);
    float miniRad = activeCornerRadius() * 0.72f;
    DWORD shCol = settingsState.adblockLevel == 0   ? 0xff706f7f
                  : settingsState.adblockLevel == 1 ? 0xffffbd72
                                                    : 0xff8ae2b0;
    RectF miniCard{};

    if (settingsState.tabLayout == 2) {
        // LIVE PREVIEW: Single-Row Horizontal Tabs (~95% pure webpage!)
        box(ctx, {mx0, my0, mw, 18.f}, 6.f, sideTint);
        dot(ctx, mx0 + 8.f, my0 + 9.f, 2.f, scaleAlpha(0xffff5f57, alpha));
        dot(ctx, mx0 + 14.f, my0 + 9.f, 2.f, scaleAlpha(0xffffbd2e, alpha));
        dot(ctx, mx0 + 20.f, my0 + 9.f, 2.f, scaleAlpha(0xff28c840, alpha));
        glyph(ctx, spaceIconGlyph(spaceIconIndex(space)), mx0 + 34.f, my0 + 9.f, 7.5f, scaleAlpha(accCol, alpha));
        line(ctx, mx0 + 44.f, my0 + 4.f, mx0 + 44.f, my0 + 14.f, scaleAlpha(0x28ffffff, alpha));
        // Compact tab 1 + expanded active tab pill + tab 3 + '+'
        box(ctx, {mx0 + 50.f, my0 + 6.f, 24.f, 5.f}, 2.f, scaleAlpha(0x44ffffff, alpha));
        RectF actPill{mx0 + 80.f, my0 + 3.5f, 88.f, 11.f};
        box(ctx, actPill, 4.f, scaleAlpha(0x28ffffff, alpha));
        dot(ctx, actPill.X + 7.f, actPill.Y + 5.5f, 2.f, scaleAlpha(accCol, alpha));
        box(ctx, {actPill.X + 13.f, actPill.Y + 4.f, 60.f, 3.f}, 1.5f, scaleAlpha(0xddffffff, alpha));
        box(ctx, {mx0 + 174.f, my0 + 6.f, 24.f, 5.f}, 2.f, scaleAlpha(0x44ffffff, alpha));
        label(ctx, L"+", {mx0 + 202.f, my0 + 1.f, 12.f, 15.f}, 9.f, scaleAlpha(muted, alpha), true, true);
        dot(ctx, mx0 + mw - 24.f, my0 + 9.f, 2.2f, scaleAlpha(shCol, alpha));
        dot(ctx, mx0 + mw - 14.f, my0 + 9.f, 2.f, scaleAlpha(0x99ffffff, alpha));
        miniCard = {mx0 + 5.f, my0 + 20.f, mw - 10.f, mh - 25.f};
    } else {
        bool isRight = settingsState.tabLayout == 1;
        float sx0 = isRight ? (mx0 + mw - miniSideW) : mx0;
        box(ctx, {sx0, my0, miniSideW, mh}, 8.f, sideTint);
        if (!isRight) {
            dot(ctx, sx0 + 8.f, my0 + 9.f, 2.2f, scaleAlpha(0xffff5f57, alpha));
            dot(ctx, sx0 + 15.f, my0 + 9.f, 2.2f, scaleAlpha(0xffffbd2e, alpha));
            dot(ctx, sx0 + 22.f, my0 + 9.f, 2.2f, scaleAlpha(0xff28c840, alpha));
        } else {
            dot(ctx, sx0 + miniSideW - 22.f, my0 + 9.f, 2.2f, scaleAlpha(0xff28c840, alpha));
            dot(ctx, sx0 + miniSideW - 15.f, my0 + 9.f, 2.2f, scaleAlpha(0xffffbd2e, alpha));
            dot(ctx, sx0 + miniSideW - 8.f, my0 + 9.f, 2.2f, scaleAlpha(0xffff5f57, alpha));
        }
        // Mini recessed borderless URL pill with Shield dot.
        RectF miniUrl{sx0 + 6.f, my0 + 16.f, miniSideW - 12.f, 11.f};
        box(ctx, miniUrl, 3.5f, scaleAlpha(0x28000000, alpha));
        box(ctx, {miniUrl.X + 4.f, miniUrl.Y + 4.f, miniUrl.Width - 20.f, 3.f}, 1.5f,
            scaleAlpha(0x88ffffff, alpha));
        dot(ctx, miniUrl.GetRight() - 6.f, miniUrl.Y + 5.5f, 2.8f, scaleAlpha(shCol, alpha));

        // Mini borderless Favorites 3x2 grid.
        float fgap = 3.f, fw = (miniSideW - 12.f - fgap * 2.f) / 3.f;
        for (int i = 0; i < 6; i++) {
            RectF ft{sx0 + 6.f + float(i % 3) * (fw + fgap), my0 + 31.f + float(i / 3) * 14.f, fw, 11.f};
            box(ctx, ft, 3.f, scaleAlpha(0x18ffffff, alpha));
        }

        // Mini Space icon + tabs (compact mode shrinks height LIVE!).
        float tabH = settingsState.compactTabs ? 9.f : 12.5f;
        float ty = my0 + 62.f;
        glyph(ctx, spaceIconGlyph(spaceIconIndex(space)), sx0 + 10.f, ty, 6.5f, scaleAlpha(accCol, alpha));
        box(ctx, {sx0 + 17.f, ty - 1.5f, std::min(36.f, miniSideW - 25.f), 3.f}, 1.5f,
            scaleAlpha(0xbbffffff, alpha));
        ty += 7.f;
        for (int i = 0; i < 3 && ty + tabH < my0 + mh - 6.f; i++) {
            RectF tr{sx0 + 6.f, ty, miniSideW - 12.f, tabH};
            if (i == 0)
                box(ctx, tr, 3.5f, scaleAlpha(0x22ffffff, alpha));
            dot(ctx, tr.X + 6.f, tr.Y + tabH * 0.5f, 2.f, scaleAlpha(i == 0 ? accCol : 0x77b3b1c0, alpha));
            box(ctx, {tr.X + 12.f, tr.Y + tabH * 0.5f - 1.5f, tr.Width - 20.f, 3.f}, 1.5f,
                scaleAlpha(i == 0 ? 0xe0ffffff : 0x66ffffff, alpha));
            ty += tabH + 2.5f;
        }
        miniCard = isRight ? RectF{mx0 + 5.f, my0 + 5.f, mw - miniSideW - 7.f, mh - 10.f}
                           : RectF{mx0 + miniSideW + 2.f, my0 + 5.f, mw - miniSideW - 7.f, mh - 10.f};
    }

    // Mini rounded WebView card curving LIVE with Corner Radius, Split View & Night Shade!
    bool simNight = currentPageNightShade() || !settingsState.nightShadeHosts.empty();
    box(ctx, miniCard, miniRad, scaleAlpha(simNight ? 0xf20b0a10 : 0xe6181720, alpha),
        scaleAlpha(0x2cffffff, alpha));
    box(ctx, {miniCard.X + 12.f, miniCard.Y + 14.f, miniCard.Width * 0.52f, 7.f}, 3.f,
        scaleAlpha(lerpColor(0x40ffffff, accCol, 0.4f), alpha));
    box(ctx, {miniCard.X + 12.f, miniCard.Y + 26.f, miniCard.Width - 24.f, 3.5f}, 1.5f,
        scaleAlpha(0x28ffffff, alpha));
    box(ctx, {miniCard.X + 12.f, miniCard.Y + 34.f, miniCard.Width * 0.78f, 3.5f}, 1.5f,
        scaleAlpha(0x22ffffff, alpha));
    if (splitActive()) {
        float sx = miniCard.X + miniCard.Width * float(splitRatio) / 100.f;
        line(ctx, sx, miniCard.Y + 4.f, sx, miniCard.GetBottom() - 4.f, scaleAlpha(accCol, 0.75f * alpha),
             1.5f);
        label(ctx, L"SPLIT", {sx + 4.f, miniCard.Y + 5.f, 32.f, 12.f}, 8.f, scaleAlpha(accCol, alpha), true);
    }
    if (simNight) {
        RectF nsBadge{miniCard.GetRight() - 44.f, miniCard.Y + 6.f, 36.f, 13.f};
        box(ctx, nsBadge, 4.f, scaleAlpha(0x28ffffff, alpha));
        label(ctx, L"DARK", nsBadge, 7.5f, scaleAlpha(accCol, alpha), true, true);
    }
    if (settingsState.compactFloatUrl) {
        RectF floatPill{miniCard.X + miniCard.Width * 0.25f, miniCard.Y + 4.f, miniCard.Width * 0.5f, 8.f};
        box(ctx, floatPill, 4.f, scaleAlpha(0x22ffffff, alpha), scaleAlpha(0x1effffff, alpha));
    }
    RectF chip{miniCard.X + 12.f, miniCard.GetBottom() - 25.f, std::min(120.f, miniCard.Width - 24.f), 15.f};
    box(ctx, chip, 4.f, scaleAlpha(0x20ffffff, alpha));
    wstring chipTxt = (settingsState.adblockLevel == 0   ? L"Shield Off"
                       : settingsState.adblockLevel == 1 ? L"Std · 199"
                                                         : L"Agg · 381");
    label(ctx, chipTxt, chip, 9.5f, scaleAlpha(shCol, alpha), true, true);

    box(ctx, miniWin, 8.f, 0, scaleAlpha(0x36ffffff, alpha));

    // Live telemetry summary on the right side of the simulator card.
    float rx = mx0 + mw + 16.f;
    float rw = std::max(40.f, boxRect.GetRight() - rx - 14.f);
    if (rw > 90.f) {
        label(ctx, L"LIVE PREVIEW", {rx, my0 + 2.f, rw, 16.f}, 10.f, scaleAlpha(accCol, alpha), true);
        label(ctx, L"Changes apply immediately", {rx, my0 + 18.f, rw, 18.f}, 12.f, scaleAlpha(muted, alpha));
        wchar_t stats[160] = {};
        const wchar_t *layName = settingsState.tabLayout == 1 ? L"Right"
                                 : settingsState.tabLayout == 2 ? L"1-Row"
                                                                : L"Left";
        swprintf_s(stats, L"Glass %d%%  ·  %s\nRadius %dpx  ·  %s", settingsState.glassOpacity, layName,
                   settingsState.cornerRadius, settingsState.compactTabs ? L"Compact" : L"Regular");
        label(ctx, stats, {rx, my0 + 44.f, rw, 44.f}, 11.5f, scaleAlpha(white, 0.9f * alpha), false, false, 0,
              true);
        wstring hib = settingsState.hibernateSecs == 0 ? L"Manual sleep"
                                                       : (L"Sleep " + hibernateLabel(settingsState.hibernateSecs));
        RectF pill{rx, my0 + 92.f, std::min(rw, 130.f), 22.f};
        box(ctx, pill, 6.f, scaleAlpha(0x18ffffff, alpha), scaleAlpha(0x22ffffff, alpha));
        label(ctx, hib, pill, 10.5f, scaleAlpha(accCol, alpha), true, true);
    }
}

static void drawSettingsModal(ID2D1DeviceContext *ctx, float alpha) {
    float ease = 1.f - (1.f - alpha) * (1.f - alpha);
    float mw = std::min(width - 48.f, 840.f);
    float mh = std::min(height - 44.f, 626.f);
    RectF base{(width - mw) * 0.5f, (height - mh) * 0.5f, mw, mh};
    settingsRect = base;
    float dy = (1.f - ease) * 14.f;
    RectF m{base.X, base.Y + dy, base.Width, base.Height};

    // Cached 1/4-res GPU shadow underneath modal.
    drawCachedModalShadow(ctx, m, int(std::round(base.Width)), int(std::round(base.Height)), alpha);

    DWORD accCol = activeAccentColor();
    gpu.fillBlurredRounded(ctx, 0, m.toD2D(), 16.f, alpha * 0.92f, false);
    boxGradV(ctx, m, 16.f, scaleAlpha(0xcc15121c, alpha), scaleAlpha(0xc60e0c13, alpha));
    topSheen(ctx, {m.X + 2.f, m.Y + 0.5f, m.Width - 4.f, 1.f}, 14.f, scaleAlpha(0x2effffff, alpha));
    box(ctx, m, 16.f, 0, scaleAlpha(0x3affffff, alpha));

    // Left category rail.
    float railW = 176.f;
    box(ctx, {m.X, m.Y, railW, m.Height}, 16.f, scaleAlpha(0x240a0810, alpha));
    line(ctx, m.X + railW, m.Y + 12.f, m.X + railW, m.GetBottom() - 12.f, scaleAlpha(0x1cffffff, alpha));
    label(ctx, L"Settings", {m.X + 20.f, m.Y + 18.f, railW - 36.f, 28.f}, 18.f, scaleAlpha(white, alpha),
          true);
    label(ctx, L"GL v0.0.5", {m.X + 20.f, m.Y + 42.f, railW - 36.f, 16.f}, 11.f, scaleAlpha(muted, alpha));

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
    // Smoothly gliding active category pill!
    {
        float indY = m.Y + 74.f + settingsCatSpring.pos * 40.f;
        RectF ind{m.X + 10.f, indY, railW - 20.f, 34.f};
        box(ctx, ind, 9.f, scaleAlpha(lerpColor(0x20ffffff, accCol, 0.22f), alpha));
    }
    for (int i = 0; i < 5; i++) {
        RectF cr{m.X + 10.f, m.Y + 74.f + float(i) * 40.f, railW - 20.f, 34.f};
        hits.push_back({cr, ACT_SET_CAT, i});
        bool active = (settingsCat == i);
        bool hot = cr.Contains(mx / dpi, my / dpi);
        if (!active && hot)
            box(ctx, cr, 9.f, scaleAlpha(0x10ffffff, alpha));
        glyph(ctx, cats[i].icon, cr.X + 18.f, cr.Y + 17.f, 13.5f, scaleAlpha(active ? accCol : muted, alpha));
        label(ctx, cats[i].name, {cr.X + 34.f, cr.Y, cr.Width - 40.f, cr.Height}, 12.5f,
              scaleAlpha(active ? white : muted, alpha), active);
    }

    // Close button at bottom-left of rail.
    RectF doneBtn{m.X + 14.f, m.GetBottom() - 48.f, railW - 28.f, 32.f};
    hits.push_back({doneBtn, ACT_SET_CLOSE, 0});
    box(ctx, doneBtn, 8.f, scaleAlpha(doneBtn.Contains(mx / dpi, my / dpi) ? 0x26ffffff : 0x16ffffff, alpha),
        scaleAlpha(0x20ffffff, alpha));
    label(ctx, L"Done   ·   Esc", doneBtn, 12.f, scaleAlpha(white, alpha), true, true);

    // Right pane coordinates.
    float px0 = m.X + railW + 20.f;
    float pw = m.Width - railW - 40.f;
    float py0 = m.Y + 16.f;

    // Live interactive visual simulator at top of right pane!
    RectF simRect{px0, py0, pw, 130.f};
    drawLiveSimulator(ctx, simRect, alpha);
    float paneTop = simRect.GetBottom() + 12.f;
    float paneBot = m.GetBottom() - 14.f;
    float paneH = std::max(60.f, paneBot - paneTop);
    float yStart = paneTop - settingsOffset;
    float y = yStart;

    ctx->PushAxisAlignedClip(D2D1::RectF(px0 - 4.f, paneTop, px0 + pw + 10.f, paneBot),
                             D2D1_ANTIALIAS_MODE_ALIASED);

    auto addPaneHit = [&](RectF r, int actionId, int idx) {
        if (r.GetBottom() <= paneTop || r.Y >= paneBot)
            return;
        RectF clipped = r;
        clipped.Intersect({px0 - 4.f, paneTop, pw + 14.f, paneH});
        if (clipped.Height > 1.f && clipped.Width > 1.f)
            hits.push_back({clipped, actionId, idx});
    };

    auto drawRowToggle = [&](const wchar_t *title, const wchar_t *desc, bool on, int actionId,
                             float rowH = 42.f) {
        RectF row{px0, y, pw, rowH};
        addPaneHit(row, actionId, 0);
        box(ctx, row, 10.f, scaleAlpha(row.Contains(mx / dpi, my / dpi) ? 0x16ffffff : 0x0affffff, alpha));
        label(ctx, title, {row.X + 14.f, row.Y + 3.f, pw - 90.f, 19.f}, 12.5f, scaleAlpha(white, alpha),
              true);
        label(ctx, desc, {row.X + 14.f, row.Y + 21.f, pw - 90.f, 16.f}, 10.5f, scaleAlpha(muted, alpha));
        drawToggleSwitch(ctx, {row.GetRight() - 56.f, row.Y + (rowH - 22.f) * 0.5f, 44.f, 22.f}, on, accCol,
                         alpha);
        y += rowH + 6.f;
    };

    if (settingsCat == 0) {
        // Tab Layout segmented selector: Left · Right · Single Row
        label(ctx, L"Tab Layout", {px0 + 2.f, y, 160.f, 18.f}, 12.f, scaleAlpha(white, alpha), true);
        y += 22.f;
        static const wchar_t *layLabels[3] = {L"Left", L"Right", L"Single Row"};
        float lg = 8.f, lw = (pw - lg * 2.f) / 3.f;
        for (int i = 0; i < 3; i++) {
            RectF lr{px0 + float(i) * (lw + lg), y, lw, 32.f};
            addPaneHit(lr, ACT_SET_TAB_LAYOUT, i);
            bool active = (settingsState.tabLayout == i);
            box(ctx, lr, 8.f,
                scaleAlpha(active ? lerpColor(0x26ffffff, accCol, 0.25f) : 0x10ffffff, alpha),
                scaleAlpha(active ? accCol : 0x18ffffff, alpha));
            label(ctx, layLabels[i], lr, 12.f, scaleAlpha(active ? white : muted, alpha), active, true);
        }
        y += 42.f;

        auto drawSliderRow = [&](int sliderIdx, const wchar_t *title, const wstring &valText, float norm) {
            label(ctx, title, {px0 + 2.f, y, 220.f, 18.f}, 12.f, scaleAlpha(white, alpha), true);
            label(ctx, valText, {px0 + pw - 90.f, y, 88.f, 18.f}, 11.5f, scaleAlpha(accCol, alpha), true,
                  true);
            RectF sr{px0 + 2.f, y + 18.f, pw - 4.f, 18.f};
            settingsSliderRects[sliderIdx] = sr;
            addPaneHit(sr, ACT_SET_SLIDER, sliderIdx);
            drawSlider(ctx, sr, norm, accCol, alpha);
            y += 40.f;
        };
        drawSliderRow(0, L"Glass Opacity", std::to_wstring(settingsState.glassOpacity) + L"%",
                      float(settingsState.glassOpacity - 25) / 70.f);
        drawSliderRow(1, L"Sidebar Width", std::to_wstring(settingsState.sidebarWidth) + L" px",
                      float(settingsState.sidebarWidth - 200) / 120.f);
        drawSliderRow(2, L"Card Corner Radius", std::to_wstring(settingsState.cornerRadius) + L" px",
                      float(settingsState.cornerRadius) / 20.f);

        label(ctx, L"Space Theme", {px0 + 2.f, y + 2.f, 140.f, 22.f}, 12.f, scaleAlpha(white, alpha), true);
        int curAcc = spaceAccentIndex(space);
        for (int i = 0; i < 9; i++) {
            float sx = px0 + 168.f + float(i) * 30.f;
            float sy = y + 13.f;
            addPaneHit({sx - 11.f, sy - 11.f, 22.f, 22.f}, 29, i);
            DWORD col = spaceAccentColor(i);
            if (i == curAcc) {
                dot(ctx, sx, sy, 10.5f, scaleAlpha(col, 0.28f * alpha));
                ring(ctx, sx, sy, 8.8f, scaleAlpha(white, alpha), 1.5f);
            }
            dot(ctx, sx, sy, 6.8f, scaleAlpha(col, alpha));
        }
        y += 30.f;

        label(ctx, L"Space Icon", {px0 + 2.f, y + 2.f, 140.f, 22.f}, 12.f, scaleAlpha(white, alpha), true);
        int curIco = spaceIconIndex(space);
        for (int i = 0; i < 9; i++) {
            RectF ir{px0 + 156.f + float(i) * 30.f, y + 1.f, 24.f, 24.f};
            addPaneHit(ir, ACT_SET_SPACE_ICON, i);
            bool on = (i == curIco);
            box(ctx, ir, 6.f, scaleAlpha(on ? lerpColor(0x28ffffff, accCol, 0.30f) : 0x0effffff, alpha));
            glyph(ctx, spaceIconGlyph(i), ir.X + 12.f, ir.Y + 12.f, 11.5f,
                  scaleAlpha(on ? accCol : muted, alpha));
        }
        y += 34.f;

        drawRowToggle(L"Compact Tabs", L"Tighter 30px tab rows for dense workspaces",
                      settingsState.compactTabs, ACT_SET_COMPACT, 39.f);
        drawRowToggle(L"Auto-reveal Sidebar", L"Hover edge when collapsed to peek sidebar or bar",
                      settingsState.sidebarAutoReveal, ACT_SET_AUTOREVEAL, 39.f);
        drawRowToggle(L"Compact Floating URL Pill", L"Off = 100% pure edge-to-edge webpage when collapsed",
                      settingsState.compactFloatUrl, ACT_SET_COMPACT_FLOAT, 39.f);
        drawRowToggle(L"Reduced Motion", L"Disable spring transitions for instant snaps",
                      settingsState.reducedMotion, ACT_SET_REDUCED, 39.f);
    } else if (settingsCat == 1) {
        label(ctx, L"Blocking Strength", {px0 + 2.f, y, 220.f, 20.f}, 13.f, scaleAlpha(white, alpha), true);
        wchar_t blkBadge[64] = {};
        swprintf_s(blkBadge, L"%llu blocked this session", static_cast<unsigned long long>(blockedCount));
        label(ctx, blkBadge, {px0 + pw - 200.f, y, 198.f, 20.f}, 11.5f, scaleAlpha(accCol, alpha), true,
              true);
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
            addPaneHit(sr, ACT_SET_ADBLOCK, i);
            bool active = (settingsState.adblockLevel == i);
            box(ctx, sr, 10.f,
                scaleAlpha(active ? lerpColor(0x28ffffff, accCol, 0.25f) : 0x10ffffff, alpha),
                scaleAlpha(active ? accCol : 0x1cffffff, alpha));
            label(ctx, tiers[i].name, {sr.X, sr.Y + 8.f, sr.Width, 22.f}, 13.5f,
                  scaleAlpha(active ? white : muted, alpha), true, true);
            label(ctx, tiers[i].sub, {sr.X, sr.Y + 30.f, sr.Width, 16.f}, 10.5f,
                  scaleAlpha(active ? accCol : dim, alpha), false, true);
        }
        y += 70.f;

        drawRowToggle(L"Cosmetic Ad Hiding",
                      L"Static 347 B CSS (zero MutationObservers, zero Speedometer cost)",
                      settingsState.cosmeticFilter, ACT_SET_COSMETIC);
        drawRowToggle(L"Night Shade (This Site)",
                      current() ? L"Force dark mode CSS on active site (keeps images & video natural)"
                                : L"Open a webpage to toggle per-site forced dark mode",
                      currentPageNightShade(), ACT_SET_NIGHT_SHADE);

        y += 6.f;
        label(ctx, L"Site Allowlist", {px0 + 2.f, y, 200.f, 20.f}, 13.f, scaleAlpha(white, alpha), true);
        if (current()) {
            bool isAl = currentPageAllowlisted();
            RectF addBtn{px0 + pw - 190.f, y - 3.f, 188.f, 26.f};
            addPaneHit(addBtn, ACT_SET_ALLOW_CUR, 0);
            box(ctx, addBtn, 7.f, scaleAlpha(isAl ? 0x30ff6b6b : 0x24ffffff, alpha),
                scaleAlpha(isAl ? 0x55ff6b6b : 0x26ffffff, alpha));
            wstring txt = (isAl ? L"Remove " : L"+ Allow ") + tabs[selected].host;
            label(ctx, txt, addBtn, 11.f, scaleAlpha(white, alpha), true, true);
        }
        y += 32.f;

        RectF chipBox{px0, y, pw, 110.f};
        box(ctx, chipBox, 10.f, scaleAlpha(0x0cffffff, alpha));
        if (settingsState.allowlist.empty()) {
            label(ctx, L"No sites allowlisted yet. Protection is active everywhere.", chipBox, 12.f,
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
                addPaneHit(cr, ACT_SET_ALLOW_DEL, i);
                box(ctx, cr, 7.f, scaleAlpha(0x1cffffff, alpha));
                label(ctx, dom, {cr.X + 10.f, cr.Y, cw - 30.f, 25.f}, 11.5f, scaleAlpha(white, alpha));
                label(ctx, L"×", {cr.GetRight() - 22.f, cr.Y, 18.f, 25.f}, 13.f, scaleAlpha(muted, alpha),
                      true, true);
                cx += cw + 8.f;
            }
        }
        y += 116.f;
    } else if (settingsCat == 2) {
        label(ctx, L"Auto-Hibernate Timeout", {px0 + 2.f, y, 240.f, 20.f}, 13.f, scaleAlpha(white, alpha),
              true);
        label(ctx, settingsState.hibernateSecs == 0 ? L"Manual only"
                                                    : hibernateLabel(settingsState.hibernateSecs),
              {px0 + pw - 110.f, y, 108.f, 20.f}, 12.f, scaleAlpha(accCol, alpha), true, true);
        RectF sr{px0 + 2.f, y + 24.f, pw - 4.f, 20.f};
        settingsSliderRects[3] = sr;
        addPaneHit(sr, ACT_SET_SLIDER, 3);
        drawSlider(ctx, sr, float(secsToHibernateStep(settingsState.hibernateSecs)) / 6.f, accCol, alpha);
        y += 50.f;
        label(ctx, L"Off   ·   10s   ·   15s   ·   30s   ·   1m   ·   2m   ·   5m", {px0, y, pw, 16.f}, 10.5f,
              scaleAlpha(dim, alpha), false, true);
        y += 30.f;

        wstring wvState = !owner          ? L"Idle (0 proc)"
                          : paused        ? L"Sleeping"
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
            box(ctx, cr, 10.f, scaleAlpha(0x12ffffff, alpha));
            label(ctx, cards[i].k, {cr.X + 14.f, cr.Y + 8.f, cr.Width - 28.f, 16.f}, 11.f,
                  scaleAlpha(muted, alpha));
            label(ctx, cards[i].v, {cr.X + 14.f, cr.Y + 26.f, cr.Width - 28.f, 24.f}, 16.f,
                  scaleAlpha(i == 0 ? accCol : white, alpha), true);
        }
        y += 148.f;

        RectF hBtn{px0, y, pw, 42.f};
        addPaneHit(hBtn, ACT_SET_HIBERNATE_NOW, 0);
        box(ctx, hBtn, 10.f, scaleAlpha(lerpColor(0x1cffffff, accCol, 0.22f), alpha),
            scaleAlpha(accCol, 0.48f * alpha));
        label(ctx, paused ? L"Wake Active Tab" : L"Hibernate Active Tab Now   ·   Ctrl + H", hBtn, 13.f,
              scaleAlpha(white, alpha), true, true);
        y += 52.f;
        label(ctx, L"Direct2D GPU chrome · Single WebView2 env · Extensions & autofill OFF · HW GPU ON.",
              {px0, y, pw, 18.f}, 10.5f, scaleAlpha(dim, alpha), false, true);
        y += 24.f;
    } else if (settingsCat == 3) {
        label(ctx, L"Default Search Engine", {px0 + 2.f, y, 220.f, 20.f}, 13.f, scaleAlpha(white, alpha),
              true);
        y += 26.f;
        float eg = 8.f, ew = (pw - eg * 3.f) / 4.f;
        for (int i = 0; i < 4; i++) {
            RectF er{px0 + float(i) * (ew + eg), y, ew, 42.f};
            addPaneHit(er, ACT_SET_ENGINE, i);
            bool active = (settingsState.searchEngine == i);
            box(ctx, er, 9.f,
                scaleAlpha(active ? lerpColor(0x28ffffff, accCol, 0.25f) : 0x10ffffff, alpha),
                scaleAlpha(active ? accCol : 0x1cffffff, alpha));
            label(ctx, searchEngineName(i), er, 12.5f, scaleAlpha(active ? white : muted, alpha), active,
                  true);
        }
        y += 62.f;

        label(ctx, L"Sync Bundle (Spaces, Favorites & History)", {px0 + 2.f, y, pw, 20.f}, 13.f,
              scaleAlpha(white, alpha), true);
        y += 28.f;
        float bgap = 10.f, bw = (pw - bgap) * 0.5f;
        RectF expBtn{px0, y, bw, 42.f}, impBtn{px0 + bw + bgap, y, bw, 42.f};
        addPaneHit(expBtn, ACT_SET_EXPORT, 0);
        addPaneHit(impBtn, ACT_SET_IMPORT, 0);
        box(ctx, expBtn, 10.f, scaleAlpha(0x18ffffff, alpha));
        box(ctx, impBtn, 10.f, scaleAlpha(0x18ffffff, alpha));
        label(ctx, L"Export Sync JSON…", expBtn, 13.f, scaleAlpha(white, alpha), true, true);
        label(ctx, L"Import Sync JSON…", impBtn, 13.f, scaleAlpha(white, alpha), true, true);
        y += 62.f;

        bool lanOn = lan::isRunning();
        drawRowToggle(L"LAN Wi-Fi Sync Server",
                      L"Optional local HTTP server for GL Mobile (0 threads when off)", lanOn,
                      ACT_SET_LAN_TOGGLE);
        if (lanOn) {
            RectF urlBox{px0, y, pw - 96.f, 38.f};
            box(ctx, urlBox, 9.f, scaleAlpha(0x20000000, alpha), scaleAlpha(accCol, 0.42f * alpha));
            label(ctx, lan::url(), {urlBox.X + 12.f, urlBox.Y, urlBox.Width - 20.f, urlBox.Height}, 11.f,
                  scaleAlpha(white, alpha), false, false, 3);
            RectF copyBtn{px0 + pw - 86.f, y, 86.f, 38.f};
            addPaneHit(copyBtn, ACT_SET_LAN_COPY, 0);
            box(ctx, copyBtn, 9.f, scaleAlpha(0x24ffffff, alpha));
            label(ctx, L"Copy URL", copyBtn, 12.f, scaleAlpha(white, alpha), true, true);
            y += 44.f;
        }
    } else if (settingsCat == 4) {
        struct ShortcutRow {
            const wchar_t *keys;
            const wchar_t *desc;
        };
        static const ShortcutRow sc[16] = {
            {L"Ctrl + T", L"New tab / Command Bar"},
            {L"Ctrl + L", L"Focus URL bar"},
            {L"Ctrl + F", L"Find on page"},
            {L"Ctrl + Y", L"Searchable History"},
            {L"Ctrl + S", L"Toggle Full Compact"},
            {L"Ctrl + = / - / 0", L"Per-domain Zoom"},
            {L"Ctrl + Shift + T", L"Reopen closed tab"},
            {L"Ctrl + H", L"Hibernate / wake tab"},
            {L"Ctrl + D", L"Favorite current site"},
            {L"Ctrl + 1..9", L"Switch Space"},
            {L"Ctrl + ,", L"Open Settings"},
            {L"Ctrl + Shift + P", L"Command Palette"},
            {L"Shift + Click", L"Glance floating preview"},
            {L"Drag Tab", L"Reorder / drop in folder"},
            {L"R-Click Space", L"New / Rename / Delete Space"},
            {L"Shift+R-Click", L"Tab menu (Split, Move)"},
        };
        float cg = 14.f, cw = (pw - cg) * 0.5f;
        for (int i = 0; i < 16; i++) {
            int col = i / 8, row = i % 8;
            float rx = px0 + float(col) * (cw + cg);
            float ry = y + float(row) * 40.f;
            RectF card{rx, ry, cw, 34.f};
            box(ctx, card, 8.f, scaleAlpha(0x0fffffff, alpha));
            RectF keycap{rx + 8.f, ry + 6.f, 112.f, 22.f};
            box(ctx, keycap, 5.f, scaleAlpha(0x1cffffff, alpha));
            label(ctx, sc[i].keys, keycap, 10.f, scaleAlpha(accCol, alpha), true, true);
            label(ctx, sc[i].desc, {rx + 126.f, ry, cw - 132.f, 34.f}, 11.2f, scaleAlpha(white, alpha));
        }
        y += 326.f;
    }

    settingsLimit = std::max(0.f, (y - yStart) - paneH + 8.f);
    settingsOffset = std::clamp(settingsOffset, 0.f, settingsLimit);
    settingsScrollTarget = std::clamp(settingsScrollTarget, 0.f, settingsLimit);
    ctx->PopAxisAlignedClip();
    drawOverlayScrollbar(ctx, m.GetRight() - 4.f, paneTop, paneBot, settingsOffset, settingsLimit,
                         settingsScrollBarAlpha * alpha, 3.f, false);
}
