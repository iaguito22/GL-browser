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
constexpr int ACT_SET_SLIDER = 220; // index = 0..9
constexpr int ACT_SET_TRANSPARENCY = 225;
constexpr int ACT_SET_BG_MODE = 226;
constexpr int ACT_SET_CORNER_NODE = 227;
constexpr int ACT_SET_CORNER_ADD = 228;
constexpr int ACT_SET_CORNER_DEL = 229;
constexpr int ACT_SET_CORNER_ROTATE = 230;
constexpr int ACT_SET_CORNER_RANDOM = 231;
constexpr int ACT_SET_CORNER_USE_SPACE = 232;
constexpr int ACT_SET_PICKER_SV = 233;
constexpr int ACT_SET_PICKER_HUE = 234;
constexpr int ACT_SET_PICKER_SWATCH = 235;
constexpr int ACT_SET_PICKER_COPY = 236;
constexpr int ACT_SET_PICKER_PASTE = 237;
constexpr int ACT_SET_PICKER_CLOSE = 238;
constexpr int ACT_SET_PRESET = 239;
constexpr int ACT_SET_BG_PER_SPACE = 240;
constexpr int ACT_SET_TAB_STYLE = 241;
constexpr int ACT_SET_TAB_DENSITY = 242;
constexpr int ACT_SET_FAV_LAYOUT = 243;
constexpr int ACT_SET_RESET_APPEARANCE = 244;

struct MoodPreset {
    const wchar_t *name;
    int bgMode; // 0 = Full Transparent, 1 = Colors
    bool transparency;
    int blend;
    int grain;
    int rim;
    int opacity;
    int count;
    DWORD colors[4];
};
static const MoodPreset kMoodPresets[8] = {
    {L"Aurora", 1, true, 72, 14, 12, 68, 4, {0x1e1b4b, 0x0f766e, 0x312e81, 0x111827}},
    {L"Sunset", 1, true, 68, 12, 10, 70, 2, {0x3b1d2e, 0xb45309, 0, 0}},
    {L"Nordic", 1, true, 74, 10, 10, 66, 3, {0x0f172a, 0x1e3a5f, 0x334155, 0}},
    {L"Ember", 1, true, 62, 16, 12, 72, 3, {0x1c1112, 0x7f1d1d, 0x9a3412, 0}},
    {L"Sakura", 1, true, 75, 10, 12, 66, 3, {0x2d1b2e, 0x831843, 0x3b2f63, 0}},
    {L"Forest", 1, true, 70, 14, 10, 70, 3, {0x0f1f18, 0x1e3a2f, 0x0f2930, 0}},
    {L"Obsidian", 1, true, 50, 8, 8, 84, 1, {0x0d0d11, 0, 0, 0}},
    {L"Clear", 0, true, 65, 6, 8, 44, 0, {0, 0, 0, 0}},
};

static const DWORD kDesignerSwatches[10] = {
    0x0d0d11, 0x1e1b4b, 0x0f766e, 0x1e3a5f, 0x7f1d1d,
    0x9a3412, 0x831843, 0xb45309, 0x1e3a2f, 0x334155,
};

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

static const wchar_t *cornerLabel(size_t count, size_t idx) {
    if (count <= 1)
        return L"ALL";
    if (count == 2)
        return idx == 0 ? L"TL" : L"BR";
    if (count == 3)
        return idx == 0 ? L"TL" : idx == 1 ? L"TR" : L"BR";
    return idx == 0 ? L"TL" : idx == 1 ? L"TR" : idx == 2 ? L"BR" : L"BL";
}
static const wchar_t *cornerFullLabel(size_t count, size_t idx) {
    if (count <= 1)
        return L"Uniform";
    if (count == 2)
        return idx == 0 ? L"Top-Left" : L"Bottom-Right";
    if (count == 3)
        return idx == 0 ? L"Top-Left" : idx == 1 ? L"Top-Right" : L"Bottom-Right";
    return idx == 0 ? L"Top-Left" : idx == 1 ? L"Top-Right" : idx == 2 ? L"Bottom-Right" : L"Bottom-Left";
}
static void cornerNodeNormPos(size_t count, size_t idx, float &u, float &v) {
    if (count <= 1) {
        u = 0.5f;
        v = 0.5f;
    } else if (count == 2) {
        u = idx == 0 ? 0.14f : 0.86f;
        v = idx == 0 ? 0.24f : 0.76f;
    } else if (count == 3) {
        u = idx == 0 ? 0.14f : 0.86f;
        v = idx == 2 ? 0.76f : 0.24f;
    } else {
        u = (idx == 0 || idx == 3) ? 0.14f : 0.86f;
        v = (idx == 0 || idx == 1) ? 0.24f : 0.76f;
    }
}
static void syncPickerFromCorner(int idx) {
    if (idx >= 0 && idx < int(settingsState.bgColors.size()))
        rgbToHsv(settingsState.bgColors[size_t(idx)], pickerH, pickerS, pickerV);
}

// Calm, minimal macOS-grade pill switch (neutral white when on, zero loud orange/borders).
static void drawToggleSwitch(ID2D1DeviceContext *ctx, RectF r, bool on, DWORD, float alpha) {
    DWORD track = on ? scaleAlpha(0xdcf5f5f7, alpha) : scaleAlpha(0x26ffffff, alpha);
    box(ctx, r, r.Height * 0.5f, track);
    float thumbD = r.Height - 4.f;
    float tx = on ? (r.GetRight() - thumbD - 2.f) : (r.X + 2.f);
    DWORD thumbCol = on ? scaleAlpha(0xff141418, alpha) : scaleAlpha(0xe6f5f5f7, alpha);
    dot(ctx, tx + thumbD * 0.5f, r.Y + r.Height * 0.5f, thumbD * 0.5f, thumbCol);
}

// Razor-minimal Linear/macOS slider: whisper 2.5px track, crisp white fill, clean round thumb.
static void drawSlider(ID2D1DeviceContext *ctx, RectF r, float norm, DWORD, float alpha) {
    norm = std::clamp(norm, 0.f, 1.f);
    float cy = r.Y + r.Height * 0.5f;
    box(ctx, {r.X, cy - 1.25f, r.Width, 2.5f}, 1.25f, scaleAlpha(0x22ffffff, alpha));
    float fillW = std::max(3.f, r.Width * norm);
    box(ctx, {r.X, cy - 1.25f, fillW, 2.5f}, 1.25f, scaleAlpha(0xd8f5f5f7, alpha));
    float kx = r.X + r.Width * norm;
    dot(ctx, kx, cy + 0.5f, 6.8f, scaleAlpha(0x38000000, alpha));
    dot(ctx, kx, cy, 5.8f, scaleAlpha(0xffffffff, alpha));
}

static void drawHueSlider(ID2D1DeviceContext *ctx, RectF r, float hue, float alpha) {
    float cy = r.Y + r.Height * 0.5f;
    RectF track{r.X, cy - 3.f, r.Width, 6.f};
    static const DWORD stops[7] = {0xffff3b30, 0xffffcc00, 0xff34c759, 0xff32ade6,
                                   0xff007aff, 0xffaf52de, 0xffff3b30};
    D2D1_GRADIENT_STOP gs[7];
    for (int i = 0; i < 7; i++)
        gs[i] = {float(i) / 6.f, colorFromARGB(scaleAlpha(stops[i], alpha))};
    ComPtr<ID2D1GradientStopCollection> gsc;
    ComPtr<ID2D1LinearGradientBrush> br;
    if (SUCCEEDED(ctx->CreateGradientStopCollection(gs, 7, &gsc)) &&
        SUCCEEDED(ctx->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(track.X, cy),
                                                D2D1::Point2F(track.GetRight(), cy)),
            gsc.Get(), &br))) {
        ctx->FillRoundedRectangle(D2D1::RoundedRect(track.toD2D(), 3.f, 3.f), br.Get());
    }
    float norm = std::clamp(fmodf(fmodf(hue, 360.f) + 360.f, 360.f) / 360.f, 0.f, 1.f);
    float kx = track.X + track.Width * norm;
    dot(ctx, kx, cy, 7.2f, scaleAlpha(0x40000000, alpha));
    dot(ctx, kx, cy, 6.f, scaleAlpha(0xffffffff, alpha));
    dot(ctx, kx, cy, 3.6f, scaleAlpha(0xff000000u | hsvToRgb(hue, 1.f, 1.f), alpha));
}

static void drawSVSquare(ID2D1DeviceContext *ctx, RectF r, float hue, float sat, float val, float alpha) {
    DWORD pure = 0xff000000u | hsvToRgb(hue, 1.f, 1.f);
    float rad = 8.f;
    {
        D2D1_GRADIENT_STOP gs[2] = {
            {0.f, colorFromARGB(scaleAlpha(0xffffffff, alpha))},
            {1.f, colorFromARGB(scaleAlpha(pure, alpha))},
        };
        ComPtr<ID2D1GradientStopCollection> gsc;
        ComPtr<ID2D1LinearGradientBrush> br;
        if (SUCCEEDED(ctx->CreateGradientStopCollection(gs, 2, &gsc)) &&
            SUCCEEDED(ctx->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties(D2D1::Point2F(r.X, r.Y),
                                                    D2D1::Point2F(r.GetRight(), r.Y)),
                gsc.Get(), &br))) {
            ctx->FillRoundedRectangle(D2D1::RoundedRect(r.toD2D(), rad, rad), br.Get());
        }
    }
    {
        D2D1_GRADIENT_STOP gs[2] = {
            {0.f, colorFromARGB(0x00000000)},
            {1.f, colorFromARGB(scaleAlpha(0xff000000, alpha))},
        };
        ComPtr<ID2D1GradientStopCollection> gsc;
        ComPtr<ID2D1LinearGradientBrush> br;
        if (SUCCEEDED(ctx->CreateGradientStopCollection(gs, 2, &gsc)) &&
            SUCCEEDED(ctx->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties(D2D1::Point2F(r.X, r.Y),
                                                    D2D1::Point2F(r.X, r.GetBottom())),
                gsc.Get(), &br))) {
            ctx->FillRoundedRectangle(D2D1::RoundedRect(r.toD2D(), rad, rad), br.Get());
        }
    }
    float px = r.X + std::clamp(sat, 0.f, 1.f) * r.Width;
    float py = r.Y + (1.f - std::clamp(val, 0.f, 1.f)) * r.Height;
    DWORD curRgb = 0xff000000u | hsvToRgb(hue, sat, val);
    dot(ctx, px, py, 7.6f, scaleAlpha(0x48000000, alpha));
    dot(ctx, px, py, 6.2f, scaleAlpha(0xffffffff, alpha));
    dot(ctx, px, py, 4.0f, scaleAlpha(curRgb, alpha));
}

// Quiet, borderless miniature browser preview floating directly on the Settings glass canvas.
static void drawMiniPreview(ID2D1DeviceContext *ctx, RectF miniWin, float alpha) {
    float mx0 = miniWin.X, my0 = miniWin.Y, mw = miniWin.Width, mh = miniWin.Height;
    DWORD accCol = activeAccentColor();
    SpacePalette pal = settingsState.bgPerSpace ? paletteForAccent(spaceAccentIndex(space)) : paletteForAccent(0);
    bool useTrans = isTransparentEnabled();
    bool fullTrans = (settingsState.bgMode == 0);
    float previewAlpha = useTrans
                             ? (fullTrans ? 0.22f
                                          : std::clamp(float(settingsState.glassOpacity) / 100.f * 0.92f,
                                                       0.28f, 0.94f))
                             : 1.f;

    if (fullTrans) {
        drawCornerGradientPreview(ctx, miniWin, 10.f, {}, settingsState.bgBlend, previewAlpha, useTrans,
                                  settingsState.bgGrain);
    } else if (!settingsState.bgColors.empty()) {
        drawCornerGradientPreview(ctx, miniWin, 10.f, settingsState.bgColors, settingsState.bgBlend,
                                  previewAlpha, useTrans, settingsState.bgGrain);
    } else {
        vector<DWORD> spCols = {pal.sideStops[0] & 0x00ffffffu, pal.sideStops[2] & 0x00ffffffu};
        drawCornerGradientPreview(ctx, miniWin, 10.f, spCols, 72, previewAlpha, useTrans,
                                  settingsState.bgGrain);
    }

    float swNorm = float(std::clamp(settingsState.sidebarWidth, 200, 320) - 200) / 120.f;
    float miniSideW = 66.f + swNorm * 30.f;
    float miniPad = activeCardPadding() * 0.5f;
    float miniRad = activeCardPadding() <= 0.5f ? 0.f : activeCornerRadius() * 0.65f;
    int tStyle = std::clamp(settingsState.activeTabStyle, 0, 2);
    RectF miniCard{};

    if (settingsState.tabLayout == 2) {
        // Single-row horizontal bar with compact Dock-collapsed icons + window controls on right.
        dot(ctx, mx0 + mw - 18.f, my0 + 8.5f, 1.8f, scaleAlpha(0x66ffffff, alpha));
        dot(ctx, mx0 + mw - 13.f, my0 + 8.5f, 1.8f, scaleAlpha(0x66ffffff, alpha));
        dot(ctx, mx0 + mw - 8.f, my0 + 8.5f, 1.8f, scaleAlpha(0x66ffffff, alpha));
        RectF actPill{mx0 + 12.f, my0 + 3.5f, 76.f, 10.f};
        if (tStyle == 1) {
            box(ctx, actPill, 3.f, scaleAlpha(0x0fffffff, alpha));
            box(ctx, {actPill.X + 6.f, actPill.GetBottom() - 1.5f, actPill.Width - 12.f, 1.5f}, 0.75f,
                scaleAlpha(accCol, alpha));
        } else if (tStyle == 2) {
            box(ctx, actPill, 3.f, scaleAlpha(lerpColor(0x1fffffff, accCol, 0.25f), alpha));
        } else {
            box(ctx, actPill, 3.f, scaleAlpha(0x24ffffff, alpha));
        }
        box(ctx, {actPill.X + 8.f, actPill.Y + 3.5f, 52.f, 3.f}, 1.5f, scaleAlpha(0xccffffff, alpha));
        for (int i = 0; i < 4; i++)
            box(ctx, {mx0 + 93.f + float(i) * 14.f, my0 + 3.5f, 10.f, 10.f}, 3.f, scaleAlpha(0x20ffffff, alpha));
        miniCard = {mx0 + miniPad, my0 + 17.f + miniPad * 0.4f, mw - miniPad * 2.f,
                    mh - 17.f - miniPad * 1.4f};
    } else {
        bool isRight = settingsState.tabLayout == 1;
        float sx0 = isRight ? (mx0 + mw - miniSideW) : mx0;
        if (isRight) {
            dot(ctx, sx0 + miniSideW - 19.f, my0 + 8.f, 1.8f, scaleAlpha(0x55ffffff, alpha));
            dot(ctx, sx0 + miniSideW - 13.5f, my0 + 8.f, 1.8f, scaleAlpha(0x55ffffff, alpha));
            dot(ctx, sx0 + miniSideW - 8.f, my0 + 8.f, 1.8f, scaleAlpha(0x55ffffff, alpha));
        } else {
            dot(ctx, sx0 + 8.f, my0 + 8.f, 1.8f, scaleAlpha(0x55ffffff, alpha));
            dot(ctx, sx0 + 13.5f, my0 + 8.f, 1.8f, scaleAlpha(0x55ffffff, alpha));
            dot(ctx, sx0 + 19.f, my0 + 8.f, 1.8f, scaleAlpha(0x55ffffff, alpha));
        }
        box(ctx, {sx0 + 6.f, my0 + 15.f, miniSideW - 12.f, 9.f}, 3.f, scaleAlpha(0x24000000, alpha));
        float ty = my0 + 29.f;
        if (settingsState.favLayout == 0) {
            float fg = 2.5f, fw = (miniSideW - 12.f - fg * 2.f) / 3.f;
            for (int i = 0; i < 6; i++)
                box(ctx, {sx0 + 6.f + float(i % 3) * (fw + fg), my0 + 28.f + float(i / 3) * 12.f, fw, 9.5f},
                    2.5f, scaleAlpha(0x16ffffff, alpha));
            ty = my0 + 56.f;
        } else if (settingsState.favLayout == 1) {
            float fg = 2.f, fw = (miniSideW - 12.f - fg * 5.f) / 6.f;
            for (int i = 0; i < 6; i++)
                box(ctx, {sx0 + 6.f + float(i) * (fw + fg), my0 + 28.f, fw, 7.5f}, 2.f,
                    scaleAlpha(0x16ffffff, alpha));
            ty = my0 + 40.f;
        }
        float th = settingsState.tabDensity == 2 ? 7.f : (settingsState.tabDensity == 0 ? 11.5f : 9.f);
        for (int i = 0; i < 3 && ty + th < my0 + mh - 6.f; i++) {
            RectF tr{sx0 + 6.f, ty, miniSideW - 12.f, th};
            if (i == 0) {
                if (tStyle == 1) {
                    box(ctx, tr, 2.5f, scaleAlpha(0x0cffffff, alpha));
                    box(ctx, {tr.X + 1.f, tr.Y + 1.5f, 1.5f, th - 3.f}, 0.75f, scaleAlpha(accCol, alpha));
                } else if (tStyle == 2) {
                    box(ctx, tr, 2.5f, scaleAlpha(lerpColor(0x1effffff, accCol, 0.25f), alpha));
                } else {
                    box(ctx, tr, 2.5f, scaleAlpha(0x20ffffff, alpha));
                }
            }
            box(ctx, {tr.X + 5.f, tr.Y + th * 0.5f - 1.2f, tr.Width - 12.f, 2.4f}, 1.2f,
                scaleAlpha(i == 0 ? 0xccffffff : 0x44ffffff, alpha));
            ty += th + 3.f;
        }
        miniCard = isRight ? RectF{mx0 + miniPad, my0 + miniPad, mw - miniSideW - miniPad, mh - miniPad * 2.f}
                           : RectF{mx0 + miniSideW, my0 + miniPad, mw - miniSideW - miniPad, mh - miniPad * 2.f};
    }

    // Crisp dark content surface (flush outer edges with seamless inner seam — zero picture frame!).
    box(ctx, miniCard, miniRad, scaleAlpha(0xf2111116, alpha));
    box(ctx, {miniCard.X + 14.f, miniCard.Y + 16.f, miniCard.Width * 0.44f, 6.f}, 3.f,
        scaleAlpha(0x36ffffff, alpha));
    box(ctx, {miniCard.X + 14.f, miniCard.Y + 28.f, miniCard.Width - 28.f, 3.f}, 1.5f,
        scaleAlpha(0x18ffffff, alpha));
    box(ctx, {miniCard.X + 14.f, miniCard.Y + 36.f, miniCard.Width * 0.72f, 3.f}, 1.5f,
        scaleAlpha(0x14ffffff, alpha));
    box(ctx, miniWin, 10.f, 0, scaleAlpha(0x1effffff, alpha));
}

static void drawSettingsModal(ID2D1DeviceContext *ctx, float alpha) {
    constexpr DWORD kText = 0xfff5f5f7;
    constexpr DWORD kSub = 0xff9898a3;
    constexpr DWORD kDim = 0xff666672;
    constexpr DWORD kLine = 0x12ffffff;

    float ease = 1.f - (1.f - alpha) * (1.f - alpha);
    float mw = std::min(width - 56.f, 780.f);
    float mh = std::min(height - 52.f, 590.f);
    RectF base{(width - mw) * 0.5f, (height - mh) * 0.5f, mw, mh};
    settingsRect = base;
    float dy = (1.f - ease) * 12.f;
    RectF m{base.X, base.Y + dy, base.Width, base.Height};

    drawCachedModalShadow(ctx, m, int(std::round(base.Width)), int(std::round(base.Height)), alpha);

    // Pure crystalline frosted glass surface — neutral, airy, zero muddy purple slab!
    gpu.fillBlurredRounded(ctx, 0, m.toD2D(), 18.f, alpha * 0.96f, false);
    box(ctx, m, 18.f, scaleAlpha(0xc6121216, alpha), scaleAlpha(0x1effffff, alpha));

    // Clean flat left navigation rail (NO extra box behind it, just one whisper hairline!).
    float railW = 166.f;
    line(ctx, m.X + railW, m.Y + 18.f, m.X + railW, m.GetBottom() - 18.f, scaleAlpha(kLine, alpha));
    label(ctx, L"Settings", {m.X + 22.f, m.Y + 20.f, railW - 36.f, 26.f}, 16.5f, scaleAlpha(kText, alpha),
          true);

    struct CatDef {
        const wchar_t *name;
        const wchar_t *icon;
    };
    static const CatDef cats[5] = {
        {L"Appearance", L"\uE790"},
        {L"Privacy", L"\uEA18"},
        {L"Performance", L"\uE9D9"},
        {L"Search & Sync", L"\uE895"},
        {L"Shortcuts", L"\uE765"},
    };
    {
        float indY = m.Y + 62.f + settingsCatSpring.pos * 36.f;
        box(ctx, {m.X + 12.f, indY, railW - 24.f, 32.f}, 8.f, scaleAlpha(0x16ffffff, alpha));
    }
    for (int i = 0; i < 5; i++) {
        RectF cr{m.X + 12.f, m.Y + 62.f + float(i) * 36.f, railW - 24.f, 32.f};
        hits.push_back({cr, ACT_SET_CAT, i});
        bool active = (settingsCat == i);
        bool hot = cr.Contains(mx / dpi, my / dpi);
        if (!active && hot)
            box(ctx, cr, 8.f, scaleAlpha(0x0bffffff, alpha));
        glyph(ctx, cats[i].icon, cr.X + 16.f, cr.Y + 16.f, 12.5f,
              scaleAlpha(active ? kText : kSub, alpha));
        label(ctx, cats[i].name, {cr.X + 32.f, cr.Y, cr.Width - 38.f, cr.Height}, 12.2f,
              scaleAlpha(active ? kText : kSub, alpha), active);
    }
    label(ctx, L"GL v0.0.6", {m.X + 22.f, m.GetBottom() - 32.f, railW - 36.f, 16.f}, 10.5f,
          scaleAlpha(kDim, alpha));

    // Clean top-right '×' close button (replaces clunky bottom-left Done rectangle!).
    RectF clsBtn{m.GetRight() - 40.f, m.Y + 16.f, 26.f, 26.f};
    hits.push_back({clsBtn, ACT_SET_CLOSE, 0});
    if (clsBtn.Contains(mx / dpi, my / dpi))
        box(ctx, clsBtn, 7.f, scaleAlpha(0x18ffffff, alpha));
    glyph(ctx, L"\uE711", clsBtn.X + 13.f, clsBtn.Y + 13.f, 10.5f,
          scaleAlpha(clsBtn.Contains(mx / dpi, my / dpi) ? kText : kSub, alpha));

    // Right pane coordinates with pinned clean header (nothing ever scrolls under '×'!).
    float px0 = m.X + railW + 28.f;
    float pw = m.Width - railW - 56.f;
    static const wchar_t *catTitles[5] = {L"Appearance", L"Privacy", L"Performance", L"Search & Sync",
                                          L"Shortcuts"};
    label(ctx, catTitles[std::clamp(settingsCat, 0, 4)], {px0, m.Y + 18.f, pw - 36.f, 26.f}, 17.f,
          scaleAlpha(kText, alpha), true);
    if (settingsCat == 1) {
        wchar_t blkBadge[64] = {};
        swprintf_s(blkBadge, L"%llu blocked", static_cast<unsigned long long>(blockedCount));
        label(ctx, blkBadge, {px0 + pw - 160.f, m.Y + 22.f, 118.f, 18.f}, 11.f, scaleAlpha(kDim, alpha),
              false, false, 3, false, true);
    }
    line(ctx, px0, m.Y + 51.f, px0 + pw, m.Y + 51.f, scaleAlpha(kLine, alpha));

    float paneTop = m.Y + 56.f;
    float paneBot = m.GetBottom() - 16.f;
    float paneH = std::max(60.f, paneBot - paneTop);
    float yStart = paneTop + 8.f - settingsOffset;
    float y = yStart;

    // Quiet category heading at top of right pane (non-scrolling? Scrolling cleanly feels airy!).
    DWORD accCol = activeAccentColor();
    ctx->PushAxisAlignedClip(D2D1::RectF(px0 - 6.f, paneTop, px0 + pw + 12.f, paneBot),
                             D2D1_ANTIALIAS_MODE_ALIASED);

    auto addPaneHit = [&](RectF r, int actionId, int idx) {
        if (r.GetBottom() <= paneTop || r.Y >= paneBot)
            return;
        RectF clipped = r;
        clipped.Intersect({px0 - 6.f, paneTop, pw + 18.f, paneH});
        if (clipped.Height > 1.f && clipped.Width > 1.f)
            hits.push_back({clipped, actionId, idx});
    };

    auto drawHairline = [&](float gap = 14.f) {
        y += gap * 0.5f;
        line(ctx, px0, y, px0 + pw, y, scaleAlpha(kLine, alpha));
        y += gap * 0.5f;
    };

    auto drawSectionLabel = [&](const wchar_t *title) {
        label(ctx, title, {px0, y, pw, 18.f}, 11.f, scaleAlpha(kDim, alpha), true);
        y += 24.f;
    };

    // Flat typographic toggle row — ZERO box around each row!
    auto drawRowToggle = [&](const wchar_t *title, const wchar_t *desc, bool on, int actionId,
                             bool sep = true) {
        RectF row{px0, y, pw, desc && *desc ? 42.f : 32.f};
        addPaneHit(row, actionId, 0);
        if (row.Contains(mx / dpi, my / dpi))
            box(ctx, {row.X - 8.f, row.Y, row.Width + 16.f, row.Height}, 8.f, scaleAlpha(0x08ffffff, alpha));
        if (desc && *desc) {
            label(ctx, title, {row.X, row.Y + 4.f, pw - 56.f, 18.f}, 12.5f, scaleAlpha(kText, alpha), true);
            label(ctx, desc, {row.X, row.Y + 21.f, pw - 56.f, 16.f}, 10.8f, scaleAlpha(kDim, alpha));
        } else {
            label(ctx, title, {row.X, row.Y, pw - 56.f, row.Height}, 12.5f, scaleAlpha(kText, alpha), true);
        }
        drawToggleSwitch(ctx, {row.GetRight() - 36.f, row.Y + (row.Height - 20.f) * 0.5f, 36.f, 20.f}, on,
                         accCol, alpha);
        y += row.Height;
        if (sep)
            line(ctx, px0, y + 3.f, px0 + pw, y + 3.f, scaleAlpha(kLine, alpha));
        y += 6.f;
    };

    // Whisper-clean borderless segmented switch.
    auto drawSegButtons = [&](int count, const wchar_t *const titles[], const wchar_t *const subs[],
                              int activeIdx, int actionId, float segH = 28.f) {
        float gap = 3.f, sw = (pw - 6.f - gap * float(count - 1)) / float(count);
        box(ctx, {px0, y, pw, segH}, 8.f, scaleAlpha(0x10ffffff, alpha));
        for (int i = 0; i < count; i++) {
            RectF sr{px0 + 3.f + float(i) * (sw + gap), y + 3.f, sw, segH - 6.f};
            addPaneHit(sr, actionId, i);
            bool active = (activeIdx == i);
            bool hot = sr.Contains(mx / dpi, my / dpi);
            if (active)
                box(ctx, sr, 6.f, scaleAlpha(0x22ffffff, alpha));
            else if (hot)
                box(ctx, sr, 6.f, scaleAlpha(0x0cffffff, alpha));
            if (subs) {
                label(ctx, titles[i], {sr.X, sr.Y + 4.f, sr.Width, 18.f}, 12.f,
                      scaleAlpha(active ? kText : kSub, alpha), active, true);
                label(ctx, subs[i], {sr.X, sr.Y + 21.f, sr.Width, 14.f}, 9.8f,
                      scaleAlpha(active ? kSub : kDim, alpha), false, true);
            } else {
                label(ctx, titles[i], sr, 11.6f, scaleAlpha(active ? kText : kSub, alpha), active, true);
            }
        }
        y += segH + 10.f;
    };

    // Inline labeled slider (label left, right-aligned mono value, thin white track below).
    auto drawSliderRow = [&](int sliderIdx, const wchar_t *title, const wstring &valText, float norm) {
        label(ctx, title, {px0, y, 220.f, 18.f}, 12.2f, scaleAlpha(kText, alpha), false);
        label(ctx, valText, {px0 + pw - 104.f, y, 104.f, 18.f}, 11.f, scaleAlpha(kSub, alpha), false, false,
              3, false, true);
        RectF sr{px0, y + 19.f, pw, 14.f};
        settingsSliderRects[sliderIdx] = sr;
        addPaneHit(sr, ACT_SET_SLIDER, sliderIdx);
        drawSlider(ctx, sr, norm, accCol, alpha);
        y += 38.f;
    };

    // Compact horizontal inline row for label + segmented selector (macOS System Settings feel!).
    auto drawInlineSeg3 = [&](const wchar_t *title, const wchar_t *const labels[3], int activeIdx,
                              int actionId) {
        float segW = 286.f;
        float sx0 = px0 + pw - segW;
        label(ctx, title, {px0, y, pw - segW - 12.f, 28.f}, 12.2f, scaleAlpha(kText, alpha));
        box(ctx, {sx0, y, segW, 28.f}, 8.f, scaleAlpha(0x10ffffff, alpha));
        float bw = (segW - 6.f) / 3.f;
        for (int i = 0; i < 3; i++) {
            RectF sr{sx0 + 3.f + float(i) * bw, y + 3.f, bw, 22.f};
            addPaneHit(sr, actionId, i);
            bool active = (activeIdx == i);
            bool hot = sr.Contains(mx / dpi, my / dpi);
            if (active)
                box(ctx, sr, 6.f, scaleAlpha(0x22ffffff, alpha));
            else if (hot)
                box(ctx, sr, 6.f, scaleAlpha(0x0cffffff, alpha));
            label(ctx, labels[i], sr, 11.2f, scaleAlpha(active ? kText : kSub, alpha), active, true);
        }
        y += 36.f;
    };

    if (settingsCat == 0) {
        // Borderless floating miniature preview directly below pinned header!
        RectF miniWin{px0, y, 250.f, 108.f};
        drawMiniPreview(ctx, miniWin, alpha);
        float rx = miniWin.GetRight() + 24.f;
        float rw = std::max(60.f, px0 + pw - rx);
        wstring modeLbl = !settingsState.transparency ? L"Solid surface"
                          : settingsState.bgMode == 0  ? L"Clear acrylic glass"
                          : settingsState.bgColors.empty()
                              ? L"Adaptive Space theme"
                              : (settingsState.bgColors.size() == 1   ? L"1 color · uniform"
                                 : settingsState.bgColors.size() == 2 ? L"2 corners · TL → BR"
                                                                      : (std::to_wstring(settingsState.bgColors.size()) +
                                                                         L" corner gradient"));
        const wchar_t *layName = settingsState.tabLayout == 1 ? L"Right sidebar"
                                 : settingsState.tabLayout == 2 ? L"Single-row bar"
                                                                : L"Left sidebar";
        label(ctx, modeLbl, {rx, y + 20.f, rw, 22.f}, 13.5f, scaleAlpha(kText, alpha), true);
        wchar_t sub[128] = {};
        swprintf_s(sub, L"%s  ·  %d%% opacity\n%s  ·  %d%% grain", layName, settingsState.glassOpacity,
                   settingsState.cardPadding == 0 ? L"Edge-to-edge" : L"Floating card",
                   settingsState.bgGrain);
        label(ctx, sub, {rx, y + 46.f, rw, 42.f}, 11.2f, scaleAlpha(kSub, alpha), false, false, 0, true);
        y += 120.f;

        drawHairline(18.f);

        // Backdrop & Transparency
        drawSectionLabel(L"BACKDROP");
        drawRowToggle(L"Window transparency", L"Translucent DWM acrylic behind chrome",
                      settingsState.transparency, ACT_SET_TRANSPARENCY, false);
        y += 6.f;
        static const wchar_t *modeNames[2] = {L"Full Transparent", L"Colors"};
        drawSegButtons(2, modeNames, nullptr, settingsState.bgMode, ACT_SET_BG_MODE, 30.f);

        if (settingsState.bgMode == 1) {
            // Pure borderless Corner Gradient Pad!
            RectF canvas{px0, y, pw, 108.f};
            bool hasCustom = !settingsState.bgColors.empty();
            float cAlpha = settingsState.transparency ? 0.88f : 1.f;
            if (hasCustom) {
                drawCornerGradientPreview(ctx, canvas, 12.f, settingsState.bgColors, settingsState.bgBlend,
                                          cAlpha, settingsState.transparency, settingsState.bgGrain);
            } else {
                SpacePalette sp = paletteForAccent(spaceAccentIndex(space));
                vector<DWORD> spCols = {sp.sideStops[0] & 0x00ffffffu, sp.sideStops[1] & 0x00ffffffu};
                drawCornerGradientPreview(ctx, canvas, 12.f, spCols, 72,
                                          settingsState.transparency ? 0.72f : 1.f,
                                          settingsState.transparency, settingsState.bgGrain);
            }
            box(ctx, canvas, 12.f, 0, scaleAlpha(0x1effffff, alpha));

            if (hasCustom) {
                size_t cnt = settingsState.bgColors.size();
                if (cnt == 2) {
                    float u0, v0, u1, v1;
                    cornerNodeNormPos(2, 0, u0, v0);
                    cornerNodeNormPos(2, 1, u1, v1);
                    line(ctx, canvas.X + u0 * canvas.Width, canvas.Y + v0 * canvas.Height,
                         canvas.X + u1 * canvas.Width, canvas.Y + v1 * canvas.Height,
                         scaleAlpha(0x48ffffff, alpha), 1.f);
                }
                for (size_t i = 0; i < cnt; i++) {
                    float u, v;
                    cornerNodeNormPos(cnt, i, u, v);
                    float nx = canvas.X + u * canvas.Width;
                    float ny = canvas.Y + v * canvas.Height;
                    bool sel = (selectedCornerIdx == int(i));
                    addPaneHit({nx - 24.f, ny - 22.f, 48.f, 44.f}, ACT_SET_CORNER_NODE, int(i));
                    DWORD rgb = 0xff000000u | (settingsState.bgColors[i] & 0x00ffffffu);
                    if (sel)
                        ring(ctx, nx, ny, 14.5f, scaleAlpha(0xffffffff, alpha), 2.f);
                    else
                        ring(ctx, nx, ny, 12.5f, scaleAlpha(0xaaffffff, alpha), 1.2f);
                    dot(ctx, nx, ny, 10.5f, scaleAlpha(rgb, alpha));
                    label(ctx, cornerLabel(cnt, i), {nx - 18.f, ny + (v < 0.5f ? 14.f : -28.f), 36.f, 14.f},
                          8.6f, scaleAlpha(0xd8ffffff, alpha), true, true);
                }
            } else {
                label(ctx, L"Following active Space  ·  add colors to customize corners", canvas, 11.2f,
                      scaleAlpha(0xd8f5f5f7, alpha), false, true);
            }
            y += 116.f;

            // Ghost text actions (zero boxy button row!).
            {
                float bx = px0;
                auto ghostAct = [&](const wchar_t *txt, float w, int actId, bool en = true) {
                    RectF r{bx, y, w, 24.f};
                    if (en)
                        addPaneHit(r, actId, 0);
                    bool hot = en && r.Contains(mx / dpi, my / dpi);
                    if (hot)
                        box(ctx, r, 6.f, scaleAlpha(0x14ffffff, alpha));
                    label(ctx, txt, r, 11.2f,
                          scaleAlpha(en ? (hot ? kText : kSub) : kDim, alpha), hot, true);
                    bx += w + 8.f;
                };
                size_t cnt = settingsState.bgColors.size();
                ghostAct(cnt < 4 ? L"+ Add corner" : L"Max 4", 84.f, ACT_SET_CORNER_ADD, cnt < 4);
                ghostAct(L"Remove", 62.f, ACT_SET_CORNER_DEL, cnt > 0);
                ghostAct(L"Swap", 48.f, ACT_SET_CORNER_ROTATE, cnt >= 2);
                ghostAct(L"Shuffle", 56.f, ACT_SET_CORNER_RANDOM, true);
                if (hasCustom)
                    ghostAct(L"Use Space", 72.f, ACT_SET_CORNER_USE_SPACE, true);
                y += 32.f;
            }

            // Minimal frameless inline HSV Picker (only when a corner node is selected!).
            if (selectedCornerIdx >= 0 && selectedCornerIdx < int(settingsState.bgColors.size())) {
                size_t cnt = settingsState.bgColors.size();
                DWORD curRgb = settingsState.bgColors[size_t(selectedCornerIdx)];
                label(ctx, cornerFullLabel(cnt, size_t(selectedCornerIdx)), {px0, y, 160.f, 20.f}, 11.5f,
                      scaleAlpha(kText, alpha), true);
                bool justCopied = nowSec() < hexCopiedUntilSec;
                RectF hexHit{px0 + pw - 140.f, y, 68.f, 20.f};
                addPaneHit(hexHit, ACT_SET_PICKER_COPY, 0);
                label(ctx, justCopied ? L"Copied" : formatHexRGB(curRgb), hexHit, 10.5f,
                      scaleAlpha(justCopied ? kText : kSub, alpha), justCopied, true, justCopied ? 0 : 3);
                RectF pasteHit{px0 + pw - 68.f, y, 42.f, 20.f};
                addPaneHit(pasteHit, ACT_SET_PICKER_PASTE, 0);
                label(ctx, L"Paste", pasteHit, 10.5f,
                      scaleAlpha(pasteHit.Contains(mx / dpi, my / dpi) ? kText : kDim, alpha), false, true);
                RectF clsP{px0 + pw - 22.f, y, 22.f, 20.f};
                addPaneHit(clsP, ACT_SET_PICKER_CLOSE, 0);
                glyph(ctx, L"\uE711", clsP.X + 11.f, clsP.Y + 10.f, 9.f, scaleAlpha(kSub, alpha));
                y += 26.f;

                RectF svRect{px0, y, pw, 84.f};
                pickerSVRect = svRect;
                addPaneHit(svRect, ACT_SET_PICKER_SV, 0);
                drawSVSquare(ctx, svRect, pickerH, pickerS, pickerV, alpha);
                y += 92.f;

                RectF hueRect{px0, y, pw, 16.f};
                pickerHueRect = hueRect;
                addPaneHit(hueRect, ACT_SET_PICKER_HUE, 0);
                drawHueSlider(ctx, hueRect, pickerH, alpha);
                y += 26.f;

                // Clean circular swatches (no boxy bordered tiles!).
                float step = 28.f;
                for (int si = 0; si < 10; si++) {
                    float cx = px0 + 11.f + float(si) * step;
                    float cy = y + 9.f;
                    addPaneHit({cx - 11.f, cy - 11.f, 22.f, 22.f}, ACT_SET_PICKER_SWATCH, si);
                    bool match = ((curRgb & 0x00ffffffu) == (kDesignerSwatches[si] & 0x00ffffffu));
                    if (match)
                        ring(ctx, cx, cy, 10.5f, scaleAlpha(kText, alpha), 1.5f);
                    dot(ctx, cx, cy, 7.8f, scaleAlpha(0xff000000u | kDesignerSwatches[si], alpha));
                }
                y += 30.f;
            }
            drawSliderRow(4, L"Corner blend", std::to_wstring(settingsState.bgBlend) + L"%",
                          float(settingsState.bgBlend) / 100.f);
        }

        drawSliderRow(0, settingsState.bgMode == 0 ? L"Glass density" : L"Opacity",
                      std::to_wstring(settingsState.glassOpacity) + L"%",
                      float(settingsState.glassOpacity - 25) / 70.f);
        drawSliderRow(5, L"Grain", std::to_wstring(settingsState.bgGrain) + L"%",
                      float(settingsState.bgGrain) / 100.f);
        drawSliderRow(6, L"Contrast", std::to_wstring(settingsState.glassContrast) + L"%",
                      float(settingsState.glassContrast) / 100.f);

        drawHairline(16.f);

        // Pure borderless Preset thumbnails with clean micro-label BELOW each swatch!
        drawSectionLabel(L"PRESETS");
        {
            float pg = 12.f, pcw = (pw - pg * 3.f) / 4.f, pch = 38.f;
            for (int i = 0; i < 8; i++) {
                const auto &pr = kMoodPresets[i];
                float colX = px0 + float(i % 4) * (pcw + pg);
                float rowY = y + float(i / 4) * (pch + 26.f);
                RectF swRect{colX, rowY, pcw, pch};
                addPaneHit({colX, rowY, pcw, pch + 18.f}, ACT_SET_PRESET, i);
                vector<DWORD> cols;
                for (int c = 0; c < pr.count; c++)
                    cols.push_back(pr.colors[c]);
                drawCornerGradientPreview(ctx, swRect, 8.f, cols, pr.blend, pr.bgMode == 0 ? 0.28f : 0.94f,
                                          pr.bgMode == 0, pr.grain);
                bool matches = (settingsState.bgMode == pr.bgMode &&
                                int(settingsState.bgColors.size()) == pr.count);
                if (matches) {
                    for (int c = 0; c < pr.count; c++)
                        if ((settingsState.bgColors[size_t(c)] & 0x00ffffffu) != (pr.colors[c] & 0x00ffffffu))
                            matches = false;
                }
                if (matches)
                    box(ctx, {swRect.X - 2.f, swRect.Y - 2.f, swRect.Width + 4.f, swRect.Height + 4.f}, 10.f,
                        0, scaleAlpha(0xb8ffffff, alpha));
                else
                    box(ctx, swRect, 8.f, 0, scaleAlpha(0x16ffffff, alpha));
                label(ctx, pr.name, {colX, rowY + pch + 3.f, pcw, 15.f}, 10.2f,
                      scaleAlpha(matches ? kText : kSub, alpha), matches, true);
            }
            y += (pch + 26.f) * 2.f;
        }

        drawHairline(14.f);

        // Layout & Chrome
        drawSectionLabel(L"LAYOUT");
        static const wchar_t *layLabels[3] = {L"Left", L"Right", L"Top 1-Row"};
        drawInlineSeg3(L"Tabs position", layLabels, settingsState.tabLayout, ACT_SET_TAB_LAYOUT);
        static const wchar_t *denLabels[3] = {L"Airy", L"Regular", L"Compact"};
        drawInlineSeg3(L"Tab density", denLabels, settingsState.tabDensity, ACT_SET_TAB_DENSITY);
        static const wchar_t *styLabels[3] = {L"Pill", L"Bar", L"Tint"};
        drawInlineSeg3(L"Active tab", styLabels, settingsState.activeTabStyle, ACT_SET_TAB_STYLE);
        static const wchar_t *favLabels[3] = {L"Grid", L"Strip", L"Hidden"};
        drawInlineSeg3(L"Favorites", favLabels, settingsState.favLayout, ACT_SET_FAV_LAYOUT);
        y += 6.f;

        drawSliderRow(1, L"Sidebar width", std::to_wstring(settingsState.sidebarWidth) + L" px",
                      float(settingsState.sidebarWidth - 200) / 120.f);
        drawSliderRow(8, L"Frame padding",
                      settingsState.cardPadding == 0 ? L"Flush"
                                                     : (std::to_wstring(settingsState.cardPadding) + L" px"),
                      float(settingsState.cardPadding) / 16.f);
        drawSliderRow(2, L"Card radius", std::to_wstring(settingsState.cornerRadius) + L" px",
                      float(settingsState.cornerRadius) / 20.f);
        drawSliderRow(7, L"Edge sheen",
                      settingsState.rimOpacity == 0 ? L"Off" : (std::to_wstring(settingsState.rimOpacity) + L"%"),
                      float(settingsState.rimOpacity) / 100.f);
        drawSliderRow(9, L"Overlay blur",
                      settingsState.overlayBlur == 0 ? L"Off"
                                                     : (std::to_wstring(settingsState.overlayBlur) + L" px"),
                      float(settingsState.overlayBlur) / 32.f);

        drawHairline(16.f);

        // Space identity (clean inline dots + naked glyphs!)
        drawSectionLabel(L"SPACE");
        label(ctx, L"Accent", {px0, y + 1.f, 100.f, 22.f}, 12.2f, scaleAlpha(kText, alpha));
        int curAcc = spaceAccentIndex(space);
        for (int i = 0; i < 9; i++) {
            float sx = px0 + pw - 248.f + float(i) * 29.f;
            float sy = y + 12.f;
            addPaneHit({sx - 11.f, sy - 11.f, 22.f, 22.f}, 29, i);
            if (i == curAcc)
                ring(ctx, sx, sy, 9.2f, scaleAlpha(kText, alpha), 1.4f);
            dot(ctx, sx, sy, 6.4f, scaleAlpha(spaceAccentColor(i), alpha));
        }
        y += 32.f;

        label(ctx, L"Icon", {px0, y + 1.f, 100.f, 24.f}, 12.2f, scaleAlpha(kText, alpha));
        int curIco = spaceIconIndex(space);
        for (int i = 0; i < 9; i++) {
            RectF ir{px0 + pw - 258.f + float(i) * 29.f, y, 24.f, 24.f};
            addPaneHit(ir, ACT_SET_SPACE_ICON, i);
            bool on = (i == curIco);
            if (on)
                box(ctx, ir, 6.f, scaleAlpha(0x1cffffff, alpha));
            glyph(ctx, spaceIconGlyph(i), ir.X + 12.f, ir.Y + 12.f, 11.5f,
                  scaleAlpha(on ? kText : kDim, alpha));
        }
        y += 36.f;

        drawHairline(14.f);

        drawSectionLabel(L"BEHAVIOR");
        drawRowToggle(L"Per-Space palette", L"Shift default atmosphere per Space",
                      settingsState.bgPerSpace, ACT_SET_BG_PER_SPACE);
        drawRowToggle(L"Auto-reveal sidebar", L"Peek chrome when hovering the edge",
                      settingsState.sidebarAutoReveal, ACT_SET_AUTOREVEAL);
        drawRowToggle(L"Floating URL pill", L"Show compact pill when collapsed",
                      settingsState.compactFloatUrl, ACT_SET_COMPACT_FLOAT);
        drawRowToggle(L"Reduced motion", L"Disable spring animations",
                      settingsState.reducedMotion, ACT_SET_REDUCED, false);

        y += 14.f;
        RectF resetHit{px0, y, 160.f, 26.f};
        addPaneHit(resetHit, ACT_SET_RESET_APPEARANCE, 0);
        label(ctx, L"Reset appearance", resetHit, 11.5f,
              scaleAlpha(resetHit.Contains(mx / dpi, my / dpi) ? kText : kDim, alpha));
        y += 34.f;
    } else if (settingsCat == 1) {
        static const wchar_t *tierNames[3] = {L"Off", L"Standard", L"Aggressive"};
        static const wchar_t *tierSubs[3] = {L"0 rules", L"199 domains", L"381 + 19 path"};
        drawSegButtons(3, tierNames, tierSubs, settingsState.adblockLevel, ACT_SET_ADBLOCK, 46.f);
        y += 8.f;

        drawRowToggle(L"Cosmetic ad hiding", L"Static 347 B CSS (zero runtime observer cost)",
                      settingsState.cosmeticFilter, ACT_SET_COSMETIC);
        drawRowToggle(L"Night Shade",
                      current() ? L"Force dark mode on active site"
                                : L"Open a webpage to toggle per-site dark mode",
                      currentPageNightShade(), ACT_SET_NIGHT_SHADE, false);

        drawHairline(22.f);
        drawSectionLabel(L"ALLOWLIST");
        if (current()) {
            bool isAl = currentPageAllowlisted();
            RectF addBtn{px0 + pw - 170.f, y - 28.f, 170.f, 22.f};
            addPaneHit(addBtn, ACT_SET_ALLOW_CUR, 0);
            label(ctx, (isAl ? L"Remove " : L"+ Allow ") + tabs[selected].host, addBtn, 11.2f,
                  scaleAlpha(kSub, alpha), false, true);
        }
        if (settingsState.allowlist.empty()) {
            label(ctx, L"No sites allowlisted. Protection is active everywhere.", {px0, y, pw, 28.f}, 12.f,
                  scaleAlpha(kDim, alpha));
            y += 34.f;
        } else {
            float cx = px0, cy = y;
            for (int i = 0; i < int(settingsState.allowlist.size()); i++) {
                const auto &dom = settingsState.allowlist[i];
                float cw = std::clamp(float(dom.size()) * 7.2f + 34.f, 70.f, 210.f);
                if (cx + cw > px0 + pw) {
                    cx = px0;
                    cy += 32.f;
                }
                RectF cr{cx, cy, cw, 25.f};
                addPaneHit(cr, ACT_SET_ALLOW_DEL, i);
                box(ctx, cr, 12.5f, scaleAlpha(0x14ffffff, alpha));
                label(ctx, dom, {cr.X + 10.f, cr.Y, cw - 28.f, 24.f}, 11.2f, scaleAlpha(kText, alpha));
                label(ctx, L"×", {cr.GetRight() - 20.f, cr.Y, 16.f, 24.f}, 12.f, scaleAlpha(kDim, alpha),
                      false, true);
                cx += cw + 8.f;
            }
            y = cy + 38.f;
        }
    } else if (settingsCat == 2) {
        drawSliderRow(3, L"Auto-hibernate timeout",
                      settingsState.hibernateSecs == 0 ? L"Manual only"
                                                       : hibernateLabel(settingsState.hibernateSecs),
                      float(secsToHibernateStep(settingsState.hibernateSecs)) / 6.f);
        label(ctx, L"Off   ·   10s   ·   15s   ·   30s   ·   1m   ·   2m   ·   5m", {px0, y - 4.f, pw, 16.f},
              10.f, scaleAlpha(kDim, alpha), false, true);
        y += 20.f;

        drawHairline(20.f);

        // Typographic 4-column stat strip (NO boxed cards!).
        wstring wvState = !owner          ? L"Idle"
                          : paused        ? L"Asleep"
                          : isViewSuspended ? L"Suspended"
                                            : L"Active";
        struct Stat {
            const wchar_t *k;
            wstring v;
        };
        Stat stats[4] = {
            {L"Renderer", wvState},
            {L"Blocked", std::to_wstring(blockedCount)},
            {L"Favicons", std::to_wstring(cachedFaviconCount())},
            {L"Tabs", std::to_wstring(tabs.size())},
        };
        float colW = pw / 4.f;
        for (int i = 0; i < 4; i++) {
            float sx = px0 + float(i) * colW;
            if (i > 0)
                line(ctx, sx, y + 4.f, sx, y + 44.f, scaleAlpha(kLine, alpha));
            label(ctx, stats[i].v, {sx + (i > 0 ? 14.f : 0.f), y, colW - 16.f, 28.f}, 20.f,
                  scaleAlpha(kText, alpha), true);
            label(ctx, stats[i].k, {sx + (i > 0 ? 14.f : 0.f), y + 28.f, colW - 16.f, 16.f}, 10.5f,
                  scaleAlpha(kDim, alpha));
        }
        y += 58.f;
        drawHairline(20.f);

        RectF hBtn{px0, y, pw, 38.f};
        addPaneHit(hBtn, ACT_SET_HIBERNATE_NOW, 0);
        box(ctx, hBtn, 9.f, scaleAlpha(hBtn.Contains(mx / dpi, my / dpi) ? 0x18ffffff : 0x0effffff, alpha));
        label(ctx, paused ? L"Wake active tab" : L"Hibernate active tab   ·   Ctrl H", hBtn, 12.2f,
              scaleAlpha(kText, alpha), true, true);
        y += 52.f;
        label(ctx, L"Direct2D GPU chrome · Single shared WebView2 profile · Hardware rasterization ON",
              {px0, y, pw, 18.f}, 10.5f, scaleAlpha(kDim, alpha), false, true);
        y += 24.f;
    } else if (settingsCat == 3) {
        drawSectionLabel(L"SEARCH ENGINE");
        static const wchar_t *engNames[4] = {L"Google", L"DuckDuckGo", L"Brave", L"Kagi"};
        drawSegButtons(4, engNames, nullptr, settingsState.searchEngine, ACT_SET_ENGINE, 32.f);

        drawHairline(22.f);
        drawSectionLabel(L"PORTABLE SYNC");
        float bgap = 10.f, bw = (pw - bgap) * 0.5f;
        RectF expBtn{px0, y, bw, 36.f}, impBtn{px0 + bw + bgap, y, bw, 36.f};
        addPaneHit(expBtn, ACT_SET_EXPORT, 0);
        addPaneHit(impBtn, ACT_SET_IMPORT, 0);
        box(ctx, expBtn, 9.f, scaleAlpha(expBtn.Contains(mx / dpi, my / dpi) ? 0x18ffffff : 0x0effffff, alpha));
        box(ctx, impBtn, 9.f, scaleAlpha(impBtn.Contains(mx / dpi, my / dpi) ? 0x18ffffff : 0x0effffff, alpha));
        label(ctx, L"Export JSON…", expBtn, 12.f, scaleAlpha(kText, alpha), true, true);
        label(ctx, L"Import JSON…", impBtn, 12.f, scaleAlpha(kText, alpha), true, true);
        y += 50.f;

        drawHairline(18.f);
        bool lanOn = lan::isRunning();
        drawRowToggle(L"LAN Wi-Fi Sync", L"Local server for GL Mobile (0 threads when off)", lanOn,
                      ACT_SET_LAN_TOGGLE, false);
        if (lanOn) {
            y += 6.f;
            label(ctx, lan::url(), {px0, y, pw - 74.f, 26.f}, 11.f, scaleAlpha(kSub, alpha), false, false, 3);
            RectF copyBtn{px0 + pw - 66.f, y, 66.f, 26.f};
            addPaneHit(copyBtn, ACT_SET_LAN_COPY, 0);
            box(ctx, copyBtn, 7.f, scaleAlpha(0x16ffffff, alpha));
            label(ctx, L"Copy", copyBtn, 11.f, scaleAlpha(kText, alpha), true, true);
            y += 32.f;
        }
    } else if (settingsCat == 4) {
        struct ShortcutRow {
            const wchar_t *desc;
            const wchar_t *keys;
        };
        static const ShortcutRow sc[16] = {
            {L"New tab / Command Bar", L"Ctrl T"},
            {L"Focus URL bar", L"Ctrl L"},
            {L"Find on page", L"Ctrl F"},
            {L"History", L"Ctrl Y"},
            {L"Toggle Full Compact", L"Ctrl S"},
            {L"Page zoom", L"Ctrl +/-/0"},
            {L"Reopen closed tab", L"Ctrl ⇧ T"},
            {L"Hibernate / wake tab", L"Ctrl H"},
            {L"Toggle favorite", L"Ctrl D"},
            {L"Switch Space", L"Ctrl 1–9"},
            {L"Settings", L"Ctrl ,"},
            {L"Command Palette", L"Ctrl ⇧ P"},
            {L"Glance preview", L"⇧ Click"},
            {L"Reorder / folder tab", L"Drag"},
            {L"Space menu", L"R-Click dot"},
            {L"Tab menu", L"⇧ R-Click"},
        };
        float cg = 28.f, cw = (pw - cg) * 0.5f;
        for (int i = 0; i < 16; i++) {
            int col = i / 8, row = i % 8;
            float rx = px0 + float(col) * (cw + cg);
            float ry = y + float(row) * 38.f;
            label(ctx, sc[i].desc, {rx, ry, cw - 86.f, 32.f}, 11.8f, scaleAlpha(kText, alpha));
            RectF kc{rx + cw - 78.f, ry + 6.f, 78.f, 20.f};
            box(ctx, kc, 5.f, scaleAlpha(0x12ffffff, alpha));
            label(ctx, sc[i].keys, kc, 10.f, scaleAlpha(kSub, alpha), false, true, 3);
            if (row < 7)
                line(ctx, rx, ry + 35.f, rx + cw, ry + 35.f, scaleAlpha(kLine, alpha));
        }
        y += 312.f;
    }

    settingsLimit = std::max(0.f, (y - yStart) - paneH + 14.f);
    settingsOffset = std::clamp(settingsOffset, 0.f, settingsLimit);
    settingsScrollTarget = std::clamp(settingsScrollTarget, 0.f, settingsLimit);
    ctx->PopAxisAlignedClip();
    drawOverlayScrollbar(ctx, m.GetRight() - 5.f, paneTop, paneBot, settingsOffset, settingsLimit,
                         settingsScrollBarAlpha * alpha, 2.5f, false);
}
