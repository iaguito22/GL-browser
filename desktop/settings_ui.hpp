#pragma once
#include "drawing.hpp"
#include "lan_sync.hpp"
#include <psapi.h>
#include <string_view>

static size_t privateBytes() {
    PROCESS_MEMORY_COUNTERS_EX m{};
    K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&m), sizeof(m));
    return m.PrivateUsage;
}

// Hit action IDs for the Settings modal (200..299 range).
constexpr int ACT_SET_CAT = 200;
constexpr int ACT_SET_CLOSE = 201;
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

// Sliders in ACT_SET_SLIDER index order. Hibernation moves between presets, so its position is a step.
struct SliderDef {
    const wchar_t *name;
    int SettingsState::*field;
    int lo, hi;
};
static constexpr int SLIDER_HIBERNATE = 3;
static const SliderDef kSliders[10] = {
    {L"Opacity", &SettingsState::glassOpacity, 25, 95},
    {L"Sidebar width", &SettingsState::sidebarWidth, 200, 320},
    {L"Card radius", &SettingsState::cornerRadius, 0, 20},
    {L"Auto-hibernate timeout", &SettingsState::hibernateSecs, 0, 6},
    {L"Corner blend", &SettingsState::bgBlend, 0, 100},
    {L"Grain", &SettingsState::bgGrain, 0, 100},
    {L"Contrast", &SettingsState::glassContrast, 0, 100},
    {L"Edge sheen", &SettingsState::rimOpacity, 0, 100},
    {L"Frame padding", &SettingsState::cardPadding, 0, 16},
    {L"Overlay blur", &SettingsState::overlayBlur, 0, 32},
};
static int sliderValue(int i) {
    int v = settingsState.*kSliders[i].field;
    return i == SLIDER_HIBERNATE ? secsToHibernateStep(v) : v;
}
static void setSliderValue(int i, int v) {
    v = std::clamp(v, kSliders[i].lo, kSliders[i].hi);
    if (v == sliderValue(i))
        return;
    settingsState.*kSliders[i].field = i == SLIDER_HIBERNATE ? hibernatePresetToSecs(v) : v;
    if (kSliders[i].field == &SettingsState::sidebarWidth && chromeShown() && !isHorizontal()) {
        sideSpring.snap(float(v));
        side = float(v);
    }
    bgMeshDirty = true;
    layoutPanelOnly();
    redraw();
}

static const wchar_t *kCategories[5] = {L"Appearance", L"Privacy", L"Performance", L"Search & Sync", L"Shortcuts"};

// Every control of the open Settings page in tab order, including those scrolled out of view.
// Keyboard navigation and UI Automation both read this list.
struct Control {
    RectF rect;
    int action, index;
    const wchar_t *name; // null when the action alone says what it is
};
static vector<Control> controls;
static Hit kbFocus{{}, 0, 0}; // action 0 = no visible keyboard focus
static float settingsPaneTop = 0.f, settingsPaneBottom = 0.f;
static float settingsFit = 0.f; // height the open page needs, known once it has been drawn
static float settingsMaxHeight() { return std::min(height - 52.f, 620.f); }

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

static void drawToggleSwitch(ID2D1DeviceContext *ctx, RectF r, bool on, int id, float alpha = 1.f) {
    const float t = glide(Ease::Toggle, U(id), on ? 1.f : 0.f);
    DWORD track = scaleAlpha(lerpColor(0x26ffffff, 0xdcf5f5f7, t), alpha);
    box(ctx, r, r.Height * 0.5f, track);
    float thumbD = r.Height - 4.f;
    float tx = r.X + 2.f + t * (r.Width - thumbD - 4.f);
    DWORD thumbCol = scaleAlpha(lerpColor(0xe6f5f5f7, 0xff141418, t), alpha);
    dot(ctx, tx + thumbD * 0.5f, r.Y + r.Height * 0.5f, thumbD * 0.5f, thumbCol);
}

static void drawSlider(ID2D1DeviceContext *ctx, RectF r, float norm, int id) {
    norm = std::clamp(norm, 0.f, 1.f);
    const bool held = activeSlider == id || (activeSlider < 0 && r.Contains(mx / dpi, my / dpi));
    const float grow = glide(Ease::Thumb, U(id), held ? 1.4f : 0.f);
    float cy = r.Y + r.Height * 0.5f;
    box(ctx, {r.X, cy - 1.25f, r.Width, 2.5f}, 1.25f, 0x22ffffff);
    float fillW = std::max(3.f, r.Width * norm);
    box(ctx, {r.X, cy - 1.25f, fillW, 2.5f}, 1.25f, 0xd8f5f5f7);
    float kx = r.X + r.Width * norm;
    dot(ctx, kx, cy + 0.5f, 6.8f + grow, 0x38000000);
    dot(ctx, kx, cy, 5.8f + grow, 0xffffffff);
}

static void drawHueSlider(ID2D1DeviceContext *ctx, RectF r, float hue) {
    float cy = r.Y + r.Height * 0.5f;
    RectF track{r.X, cy - 3.f, r.Width, 6.f};
    static const DWORD stops[7] = {0xffff3b30, 0xffffcc00, 0xff34c759, 0xff32ade6,
                                   0xff007aff, 0xffaf52de, 0xffff3b30};
    D2D1_GRADIENT_STOP gs[7];
    for (int i = 0; i < 7; i++)
        gs[i] = {float(i) / 6.f, colorFromARGB(stops[i])};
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
    dot(ctx, kx, cy, 7.2f, 0x40000000);
    dot(ctx, kx, cy, 6.f, 0xffffffff);
    dot(ctx, kx, cy, 3.6f, 0xff000000u | hsvToRgb(hue, 1.f, 1.f));
}

static void drawSVSquare(ID2D1DeviceContext *ctx, RectF r, float hue, float sat, float val) {
    DWORD pure = 0xff000000u | hsvToRgb(hue, 1.f, 1.f);
    float rad = 8.f;
    {
        D2D1_GRADIENT_STOP gs[2] = {
            {0.f, colorFromARGB(0xffffffff)},
            {1.f, colorFromARGB(pure)},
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
            {1.f, colorFromARGB(0xff000000)},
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
    dot(ctx, px, py, 7.6f, 0x48000000);
    dot(ctx, px, py, 6.2f, 0xffffffff);
    dot(ctx, px, py, 4.0f, curRgb);
}

// Quiet, borderless miniature browser preview floating directly on the Settings glass canvas.
static void drawMiniPreview(ID2D1DeviceContext *ctx, RectF miniWin) {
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
        dot(ctx, mx0 + mw - 18.f, my0 + 8.5f, 1.8f, 0x66ffffff);
        dot(ctx, mx0 + mw - 13.f, my0 + 8.5f, 1.8f, 0x66ffffff);
        dot(ctx, mx0 + mw - 8.f, my0 + 8.5f, 1.8f, 0x66ffffff);
        RectF actPill{mx0 + 12.f, my0 + 3.5f, 76.f, 10.f};
        if (tStyle == 1) {
            box(ctx, actPill, 3.f, 0x0fffffff);
            box(ctx, {actPill.X + 6.f, actPill.GetBottom() - 1.5f, actPill.Width - 12.f, 1.5f}, 0.75f,
                accCol);
        } else if (tStyle == 2) {
            box(ctx, actPill, 3.f, lerpColor(0x1fffffff, accCol, 0.25f));
        } else {
            box(ctx, actPill, 3.f, 0x24ffffff);
        }
        box(ctx, {actPill.X + 8.f, actPill.Y + 3.5f, 52.f, 3.f}, 1.5f, 0xccffffff);
        for (int i = 0; i < 4; i++)
            box(ctx, {mx0 + 93.f + float(i) * 14.f, my0 + 3.5f, 10.f, 10.f}, 3.f, 0x20ffffff);
        miniCard = {mx0 + miniPad, my0 + 17.f + miniPad * 0.4f, mw - miniPad * 2.f,
                    mh - 17.f - miniPad * 1.4f};
    } else {
        bool isRight = settingsState.tabLayout == 1;
        float sx0 = isRight ? (mx0 + mw - miniSideW) : mx0;
        if (isRight) {
            dot(ctx, sx0 + miniSideW - 19.f, my0 + 8.f, 1.8f, 0x55ffffff);
            dot(ctx, sx0 + miniSideW - 13.5f, my0 + 8.f, 1.8f, 0x55ffffff);
            dot(ctx, sx0 + miniSideW - 8.f, my0 + 8.f, 1.8f, 0x55ffffff);
        } else {
            dot(ctx, sx0 + 8.f, my0 + 8.f, 1.8f, 0x55ffffff);
            dot(ctx, sx0 + 13.5f, my0 + 8.f, 1.8f, 0x55ffffff);
            dot(ctx, sx0 + 19.f, my0 + 8.f, 1.8f, 0x55ffffff);
        }
        box(ctx, {sx0 + 6.f, my0 + 15.f, miniSideW - 12.f, 9.f}, 3.f, 0x24000000);
        float ty = my0 + 29.f;
        if (settingsState.favLayout == 0) {
            float fg = 2.5f, fw = (miniSideW - 12.f - fg * 2.f) / 3.f;
            for (int i = 0; i < 6; i++)
                box(ctx, {sx0 + 6.f + float(i % 3) * (fw + fg), my0 + 28.f + float(i / 3) * 12.f, fw, 9.5f},
                    2.5f, 0x16ffffff);
            ty = my0 + 56.f;
        } else if (settingsState.favLayout == 1) {
            float fg = 2.f, fw = (miniSideW - 12.f - fg * 5.f) / 6.f;
            for (int i = 0; i < 6; i++)
                box(ctx, {sx0 + 6.f + float(i) * (fw + fg), my0 + 28.f, fw, 7.5f}, 2.f,
                    0x16ffffff);
            ty = my0 + 40.f;
        }
        float th = settingsState.tabDensity == 2 ? 7.f : (settingsState.tabDensity == 0 ? 11.5f : 9.f);
        for (int i = 0; i < 3 && ty + th < my0 + mh - 6.f; i++) {
            RectF tr{sx0 + 6.f, ty, miniSideW - 12.f, th};
            if (i == 0) {
                if (tStyle == 1) {
                    box(ctx, tr, 2.5f, 0x0cffffff);
                    box(ctx, {tr.X + 1.f, tr.Y + 1.5f, 1.5f, th - 3.f}, 0.75f, accCol);
                } else if (tStyle == 2) {
                    box(ctx, tr, 2.5f, lerpColor(0x1effffff, accCol, 0.25f));
                } else {
                    box(ctx, tr, 2.5f, 0x20ffffff);
                }
            }
            box(ctx, {tr.X + 5.f, tr.Y + th * 0.5f - 1.2f, tr.Width - 12.f, 2.4f}, 1.2f,
                i == 0 ? 0xccffffff : 0x44ffffff);
            ty += th + 3.f;
        }
        miniCard = isRight ? RectF{mx0 + miniPad, my0 + miniPad, mw - miniSideW - miniPad, mh - miniPad * 2.f}
                           : RectF{mx0 + miniSideW, my0 + miniPad, mw - miniSideW - miniPad, mh - miniPad * 2.f};
    }

    // Page.
    box(ctx, miniCard, miniRad, 0xf2111116);
    box(ctx, {miniCard.X + 14.f, miniCard.Y + 16.f, miniCard.Width * 0.44f, 6.f}, 3.f,
        0x36ffffff);
    box(ctx, {miniCard.X + 14.f, miniCard.Y + 28.f, miniCard.Width - 28.f, 3.f}, 1.5f,
        0x18ffffff);
    box(ctx, {miniCard.X + 14.f, miniCard.Y + 36.f, miniCard.Width * 0.72f, 3.f}, 1.5f,
        0x14ffffff);
    box(ctx, miniWin, 10.f, 0, 0x1effffff);
}

static void drawSettingsModal(ID2D1DeviceContext *ctx) {
    constexpr DWORD kText = 0xfff5f5f7;
    constexpr DWORD kSub = 0xffb4b4bf;
    constexpr DWORD kDim = 0xff9a9aa6;
    constexpr DWORD kLine = 0x12ffffff;

    const bool inTab = !mode && settingsTabActive();
    RectF m = inTab ? cardRect() : settingsRect;
    settingsRect = m;
    controls.clear();
    auto addControl = [&](RectF r, RectF visible, int action, int idx, const wchar_t *name = nullptr) {
        controls.push_back({r, action, idx, name});
        if (visible.Width > 1.f && visible.Height > 1.f)
            hits.push_back({visible, action, idx});
    };

    if (inTab) {
        float rad = chromeShown() ? activeCornerRadius() : ((!IsZoomed(win) && !IsWindowArranged(win)) ? 7.f : 0.f);
        box(ctx, m, rad, 0xe8141318, 0x16ffffff);
    } else {
        drawModalSurface(ctx, m, 18.f, 0xd8141318, 0xe0100f14);
    }

    const bool slim = m.Width < 600.f; // icons only
    const float railW = slim ? 56.f : 166.f;
    line(ctx, m.X + railW, m.Y + 18.f, m.X + railW, m.GetBottom() - 18.f, kLine);
    if (!slim)
        label(ctx, L"Settings", {m.X + 22.f, m.Y + 20.f, railW - 36.f, 26.f}, 16.5f, kText, true);

    static const wchar_t *catIcons[5] = {L"\uE790", L"\uEA18", L"\uE9D9", L"\uE895", L"\uE765"};
    {
        float indY = m.Y + 62.f + settingsCatSpring.pos * 36.f;
        box(ctx, {m.X + 12.f, indY, railW - 24.f, 32.f}, 8.f, 0x16ffffff);
    }
    for (int i = 0; i < 5; i++) {
        RectF cr{m.X + 12.f, m.Y + 62.f + float(i) * 36.f, railW - 24.f, 32.f};
        addControl(cr, cr, ACT_SET_CAT, i, kCategories[i]);
        bool active = (settingsCat == i);
        bool hot = cr.Contains(mx / dpi, my / dpi);
        if (!active && hot)
            box(ctx, cr, 8.f, 0x0bffffff);
        glyph(ctx, catIcons[i], cr.X + 16.f, cr.Y + 16.f, 12.5f,
              active ? kText : kSub);
        if (!slim)
            label(ctx, kCategories[i], {cr.X + 32.f, cr.Y, cr.Width - 38.f, cr.Height}, 12.2f,
              active ? kText : kSub, active);
    }
    if (!slim)
        label(ctx, wstring(L"GL v") + GL_VERSION, {m.X + 22.f, m.GetBottom() - 32.f, railW - 36.f, 16.f}, 10.5f,
          kDim);

    RectF clsBtn{m.GetRight() - 40.f, m.Y + 16.f, 26.f, 26.f};
    addControl(clsBtn, clsBtn, ACT_SET_CLOSE, 0);
    if (clsBtn.Contains(mx / dpi, my / dpi))
        box(ctx, clsBtn, 7.f, 0x18ffffff);
    glyph(ctx, L"\uE711", clsBtn.X + 13.f, clsBtn.Y + 13.f, 10.5f,
          clsBtn.Contains(mx / dpi, my / dpi) ? kText : kSub);

    // Right pane. Its header stays put while the rest scrolls.
    float px0 = m.X + railW + 28.f;
    float pw = m.Width - railW - 56.f;
    label(ctx, kCategories[settingsCat], {px0, m.Y + 18.f, pw - 36.f, 26.f}, 17.f, kText, true);
    if (settingsCat == 1) {
        wchar_t blkBadge[64] = {};
        swprintf_s(blkBadge, L"%llu blocked", static_cast<unsigned long long>(blockedCount));
        label(ctx, blkBadge, {px0 + pw - 160.f, m.Y + 20.f, 124.f, 20.f}, 11.5f, kDim, false, false, 0, false,
              true);
    }

    float paneTop = m.Y + 56.f;
    float paneBot = m.GetBottom() - 16.f;
    settingsPaneTop = paneTop;
    settingsPaneBottom = paneBot;
    float paneH = std::max(60.f, paneBot - paneTop);
    float yStart = paneTop + 4.f - settingsOffset;
    float y = yStart;

    ctx->PushAxisAlignedClip(D2D1::RectF(px0 - 16.f, paneTop, px0 + pw + 16.f, paneBot),
                             D2D1_ANTIALIAS_MODE_ALIASED);
    // A new page rises into place under a veil of the panel colour, which is cheaper than an opacity layer.
    const float hidden = 1.f - glide(Ease::Page, U(settingsCat), 1.f, 0.f);
    D2D1_MATRIX_3X2_F still;
    ctx->GetTransform(&still);
    ctx->SetTransform(D2D1::Matrix3x2F::Translation(0.f, 14.f * hidden) * *D2D1::Matrix3x2F::ReinterpretBaseType(&still));

    auto addPaneHit = [&](RectF r, int action, int idx, const wchar_t *name = nullptr) {
        RectF visible = r;
        visible.Intersect({px0 - 6.f, paneTop, pw + 18.f, paneH});
        addControl(r, visible, action, idx, name);
    };

    // Related controls sit on one card. Its height comes from the previous frame.
    static float groupHeights[5][8] = {};
    int group = 0;
    float groupTop = 0.f;
    auto beginGroup = [&](const wchar_t *title) {
        if (title) {
            label(ctx, title, {px0 - 2.f, y, pw, 18.f}, 11.8f, kSub, true);
            y += 25.f;
        }
        groupTop = y;
        const float h = groupHeights[settingsCat][group];
        if (h > 0.f)
            box(ctx, {px0 - 14.f, y, pw + 28.f, glide(Ease::Group, U(settingsCat * 8 + group), h)}, 12.f, 0x0bffffff,
                0x0dffffff);
        y += 9.f;
    };
    auto endGroup = [&] {
        y += 7.f;
        float &h = groupHeights[settingsCat][group++];
        if (std::abs(h - (y - groupTop)) > 0.5f) {
            h = y - groupTop;
            animDirty = true;
            kickAnim();
        }
        y += 18.f;
    };

    auto drawRowToggle = [&](const wchar_t *title, const wchar_t *desc, bool on, int actionId,
                             bool sep = true) {
        RectF row{px0, y, pw, desc && *desc ? 42.f : 32.f};
        addPaneHit(row, actionId, 0, title);
        if (row.Contains(mx / dpi, my / dpi))
            box(ctx, {row.X - 8.f, row.Y, row.Width + 16.f, row.Height}, 8.f, 0x08ffffff);
        if (desc && *desc) {
            label(ctx, title, {row.X, row.Y + 4.f, pw - 56.f, 18.f}, 12.5f, kText, true);
            label(ctx, desc, {row.X, row.Y + 21.f, pw - 56.f, 16.f}, 10.8f, kDim);
        } else {
            label(ctx, title, {row.X, row.Y, pw - 56.f, row.Height}, 12.5f, kText, true);
        }
        drawToggleSwitch(ctx, {row.GetRight() - 36.f, row.Y + (row.Height - 20.f) * 0.5f, 36.f, 20.f}, on, actionId);
        y += row.Height;
        if (sep)
            line(ctx, px0, y + 3.f, px0 + pw, y + 3.f, kLine);
        y += 6.f;
    };

    // Segmented switch. `x0`/`w` let it sit inline beside a label.
    auto drawSegments = [&](float x0, float w, int count, const wchar_t *const titles[], const wchar_t *const subs[],
                            int activeIdx, int actionId, float segH) {
        float gap = 3.f, sw = (w - 6.f - gap * float(count - 1)) / float(count);
        box(ctx, {x0, y, w, segH}, 8.f, 0x10ffffff);
        const float at = glide(Ease::Segment, U(actionId), float(activeIdx));
        box(ctx, {x0 + 3.f + at * (sw + gap), y + 3.f, sw, segH - 6.f}, 6.f, 0x24ffffff);
        for (int i = 0; i < count; i++) {
            RectF sr{x0 + 3.f + float(i) * (sw + gap), y + 3.f, sw, segH - 6.f};
            addPaneHit(sr, actionId, i, titles[i]);
            bool active = activeIdx == i;
            if (!active && sr.Contains(mx / dpi, my / dpi))
                box(ctx, sr, 6.f, 0x0cffffff);
            RectF tr = subs ? RectF{sr.X, sr.Y + 4.f, sr.Width, 18.f} : sr;
            label(ctx, titles[i], tr, 11.8f, active ? kText : kSub, active, true);
            if (subs)
                label(ctx, subs[i], {sr.X, sr.Y + 21.f, sr.Width, 14.f}, 10.f, active ? kSub : kDim, false, true);
        }
    };
    auto drawSegButtons = [&](int count, const wchar_t *const titles[], const wchar_t *const subs[], int activeIdx,
                              int actionId, float segH) {
        drawSegments(px0, pw, count, titles, subs, activeIdx, actionId, segH);
        y += segH + 10.f;
    };

    auto drawSliderRow = [&](int i, const wchar_t *title, const wstring &value) {
        const auto &def = kSliders[i];
        const bool stacked = i == SLIDER_HIBERNATE || pw < 380.f;
        RectF track = stacked ? RectF{px0, y + 22.f, pw, 14.f} : RectF{px0 + 124.f, y + 7.f, pw - 186.f, 14.f};
        label(ctx, title, {px0, y, stacked ? pw - 80.f : 118.f, stacked ? 18.f : 28.f}, 12.2f, kText);
        label(ctx, value, {px0 + pw - 76.f, y, 76.f, stacked ? 18.f : 28.f}, 11.5f, kSub, false, false, 0, false, true);
        settingsSliderRects[i] = track;
        addPaneHit(track, ACT_SET_SLIDER, i, title);
        drawSlider(ctx, track, float(sliderValue(i) - def.lo) / float(def.hi - def.lo), i);
        y += stacked ? 42.f : 32.f;
    };

    auto drawInlineSeg3 = [&](const wchar_t *title, const wchar_t *const labels[3], int activeIdx,
                              int actionId) {
        float segW = std::min(286.f, pw * 0.68f);
        label(ctx, title, {px0, y, pw - segW - 12.f, 28.f}, 12.2f, kText);
        drawSegments(px0 + pw - segW, segW, 3, labels, nullptr, activeIdx, actionId, 28.f);
        y += 36.f;
    };

    if (settingsCat == 0) {
        const bool roomForText = pw >= 430.f;
        RectF miniWin{px0, y, roomForText ? 250.f : pw, 108.f};
        drawMiniPreview(ctx, miniWin);
        float rx = miniWin.GetRight() + 24.f;
        float rw = px0 + pw - rx;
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
        if (roomForText)
            label(ctx, modeLbl, {rx, y + 20.f, rw, 22.f}, 13.5f, kText, true);
        wchar_t sub[128] = {};
        swprintf_s(sub, L"%s  ·  %d%% opacity\n%s  ·  %d%% grain", layName, settingsState.glassOpacity,
                   settingsState.cardPadding == 0 ? L"Edge-to-edge" : L"Floating card",
                   settingsState.bgGrain);
        if (roomForText)
            label(ctx, sub, {rx, y + 46.f, rw, 42.f}, 11.2f, kSub, false, false, 0, true);
        y += 126.f;

        beginGroup(L"Presets");
        {
            float pg = 12.f, pcw = (pw - pg * 3.f) / 4.f, pch = 38.f;
            for (int i = 0; i < 8; i++) {
                const auto &pr = kMoodPresets[i];
                float colX = px0 + float(i % 4) * (pcw + pg);
                float rowY = y + float(i / 4) * (pch + 26.f);
                RectF swRect{colX, rowY, pcw, pch};
                addPaneHit({colX, rowY, pcw, pch + 18.f}, ACT_SET_PRESET, i, pr.name);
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
                        0, 0xb8ffffff);
                else
                    box(ctx, swRect, 8.f, 0, 0x16ffffff);
                label(ctx, pr.name, {colX, rowY + pch + 3.f, pcw, 15.f}, 10.2f,
                      matches ? kText : kSub, matches, true);
            }
            y += (pch + 26.f) * 2.f;
        }
        endGroup();

        beginGroup(L"Backdrop");
        drawRowToggle(L"Window transparency", L"Frosted glass behind the interface",
                      settingsState.transparency, ACT_SET_TRANSPARENCY, false);
        y += 6.f;
        static const wchar_t *modeNames[2] = {L"Transparent", L"Colors"};
        drawSegButtons(2, modeNames, nullptr, settingsState.bgMode, ACT_SET_BG_MODE, 30.f);

        if (settingsState.bgMode == 1) {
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
            box(ctx, canvas, 12.f, 0, 0x1effffff);

            if (hasCustom) {
                size_t cnt = settingsState.bgColors.size();
                if (cnt == 2) {
                    float u0, v0, u1, v1;
                    cornerNodeNormPos(2, 0, u0, v0);
                    cornerNodeNormPos(2, 1, u1, v1);
                    line(ctx, canvas.X + u0 * canvas.Width, canvas.Y + v0 * canvas.Height,
                         canvas.X + u1 * canvas.Width, canvas.Y + v1 * canvas.Height,
                         0x48ffffff, 1.f);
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
                        ring(ctx, nx, ny, 14.5f, 0xffffffff, 2.f);
                    else
                        ring(ctx, nx, ny, 12.5f, 0xaaffffff, 1.2f);
                    dot(ctx, nx, ny, 10.5f, rgb);
                    label(ctx, cornerLabel(cnt, i), {nx - 18.f, ny + (v < 0.5f ? 14.f : -28.f), 36.f, 14.f},
                          8.6f, 0xd8ffffff, true, true);
                }
            } else {
                label(ctx, L"Following active Space  ·  add colors to customize corners", canvas, 11.2f,
                      0xd8f5f5f7, false, true);
            }
            y += 116.f;

            {
                float bx = px0;
                auto ghostAct = [&](const wchar_t *txt, float w, int actId, bool en = true) {
                    RectF r{bx, y, w, 24.f};
                    if (en)
                        addPaneHit(r, actId, 0, txt);
                    bool hot = en && r.Contains(mx / dpi, my / dpi);
                    if (hot)
                        box(ctx, r, 6.f, 0x14ffffff);
                    label(ctx, txt, r, 11.2f,
                          en ? (hot ? kText : kSub) : kDim, hot, true);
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

            // Colour picker for the selected corner.
            if (selectedCornerIdx >= 0 && selectedCornerIdx < int(settingsState.bgColors.size())) {
                size_t cnt = settingsState.bgColors.size();
                DWORD curRgb = settingsState.bgColors[size_t(selectedCornerIdx)];
                label(ctx, cornerFullLabel(cnt, size_t(selectedCornerIdx)), {px0, y, 160.f, 20.f}, 11.5f,
                      kText, true);
                bool justCopied = nowSec() < hexCopiedUntilSec;
                RectF hexHit{px0 + pw - 140.f, y, 68.f, 20.f};
                addPaneHit(hexHit, ACT_SET_PICKER_COPY, 0);
                label(ctx, justCopied ? L"Copied" : formatHexRGB(curRgb), hexHit, 10.5f,
                      justCopied ? kText : kSub, justCopied, true, justCopied ? 0 : 3);
                RectF pasteHit{px0 + pw - 68.f, y, 42.f, 20.f};
                addPaneHit(pasteHit, ACT_SET_PICKER_PASTE, 0);
                label(ctx, L"Paste", pasteHit, 10.5f,
                      pasteHit.Contains(mx / dpi, my / dpi) ? kText : kDim, false, true);
                RectF clsP{px0 + pw - 22.f, y, 22.f, 20.f};
                addPaneHit(clsP, ACT_SET_PICKER_CLOSE, 0);
                glyph(ctx, L"\uE711", clsP.X + 11.f, clsP.Y + 10.f, 9.f, kSub);
                y += 26.f;

                RectF svRect{px0, y, pw, 84.f};
                pickerSVRect = svRect;
                addPaneHit(svRect, ACT_SET_PICKER_SV, 0);
                drawSVSquare(ctx, svRect, pickerH, pickerS, pickerV);
                y += 92.f;

                RectF hueRect{px0, y, pw, 16.f};
                pickerHueRect = hueRect;
                addPaneHit(hueRect, ACT_SET_PICKER_HUE, 0);
                drawHueSlider(ctx, hueRect, pickerH);
                y += 26.f;

                float step = 28.f;
                for (int si = 0; si < 10; si++) {
                    float cx = px0 + 11.f + float(si) * step;
                    float cy = y + 9.f;
                    addPaneHit({cx - 11.f, cy - 11.f, 22.f, 22.f}, ACT_SET_PICKER_SWATCH, si);
                    bool match = ((curRgb & 0x00ffffffu) == (kDesignerSwatches[si] & 0x00ffffffu));
                    if (match)
                        ring(ctx, cx, cy, 10.5f, kText, 1.5f);
                    dot(ctx, cx, cy, 7.8f, 0xff000000u | kDesignerSwatches[si]);
                }
                y += 30.f;
            }
            drawSliderRow(4, L"Corner blend", std::to_wstring(settingsState.bgBlend) + L"%");
        }

        drawSliderRow(0, settingsState.bgMode == 0 ? L"Glass density" : L"Opacity",
                      std::to_wstring(settingsState.glassOpacity) + L"%");
        drawSliderRow(5, L"Grain", std::to_wstring(settingsState.bgGrain) + L"%");
        drawSliderRow(6, L"Contrast", std::to_wstring(settingsState.glassContrast) + L"%");

        endGroup();

        beginGroup(L"Layout");
        static const wchar_t *layLabels[3] = {L"Left", L"Right", L"Top"};
        drawInlineSeg3(L"Tabs position", layLabels, settingsState.tabLayout, ACT_SET_TAB_LAYOUT);
        static const wchar_t *denLabels[3] = {L"Airy", L"Regular", L"Compact"};
        drawInlineSeg3(L"Tab density", denLabels, settingsState.tabDensity, ACT_SET_TAB_DENSITY);
        static const wchar_t *styLabels[3] = {L"Pill", L"Bar", L"Tint"};
        drawInlineSeg3(L"Active tab", styLabels, settingsState.activeTabStyle, ACT_SET_TAB_STYLE);
        static const wchar_t *favLabels[3] = {L"Grid", L"Strip", L"Hidden"};
        drawInlineSeg3(L"Favorites", favLabels, settingsState.favLayout, ACT_SET_FAV_LAYOUT);
        y += 6.f;

        drawSliderRow(1, L"Sidebar width", std::to_wstring(settingsState.sidebarWidth) + L" px");
        drawSliderRow(8, L"Frame padding",
                      settingsState.cardPadding == 0 ? L"Flush"
                                                     : (std::to_wstring(settingsState.cardPadding) + L" px"));
        drawSliderRow(2, L"Card radius", std::to_wstring(settingsState.cornerRadius) + L" px");
        drawSliderRow(7, L"Edge sheen",
                      settingsState.rimOpacity == 0 ? L"Off" : (std::to_wstring(settingsState.rimOpacity) + L"%"));
        drawSliderRow(9, L"Overlay blur",
                      settingsState.overlayBlur == 0 ? L"Off"
                                                     : (std::to_wstring(settingsState.overlayBlur) + L" px"));

        endGroup();

        beginGroup(L"This Space");
        label(ctx, L"Accent", {px0, y + 1.f, 100.f, 22.f}, 12.2f, kText);
        int curAcc = spaceAccentIndex(space);
        for (int i = 0; i < 9; i++) {
            float sx = px0 + pw - 248.f + float(i) * 29.f;
            float sy = y + 12.f;
            addPaneHit({sx - 11.f, sy - 11.f, 22.f, 22.f}, 29, i);
            if (i == curAcc)
                ring(ctx, sx, sy, 9.2f, kText, 1.4f);
            dot(ctx, sx, sy, 6.4f, spaceAccentColor(i));
        }
        y += 32.f;

        label(ctx, L"Icon", {px0, y + 1.f, 100.f, 24.f}, 12.2f, kText);
        int curIco = spaceIconIndex(space);
        for (int i = 0; i < 9; i++) {
            RectF ir{px0 + pw - 258.f + float(i) * 29.f, y, 24.f, 24.f};
            addPaneHit(ir, ACT_SET_SPACE_ICON, i);
            bool on = (i == curIco);
            if (on)
                box(ctx, ir, 6.f, 0x1cffffff);
            glyph(ctx, spaceIconGlyph(i), ir.X + 12.f, ir.Y + 12.f, 11.5f,
                  on ? kText : kDim);
        }
        y += 36.f;

        endGroup();

        beginGroup(L"Behavior");
        drawRowToggle(L"Per-Space palette", L"Tint the window with each Space's color",
                      settingsState.bgPerSpace, ACT_SET_BG_PER_SPACE);
        drawRowToggle(L"Auto-reveal sidebar", L"Show it when the pointer touches the edge",
                      settingsState.sidebarAutoReveal, ACT_SET_AUTOREVEAL);
        drawRowToggle(L"Floating URL pill", L"Show the address while the sidebar is hidden",
                      settingsState.compactFloatUrl, ACT_SET_COMPACT_FLOAT);
        drawRowToggle(L"Reduced motion", L"Turn off animations",
                      settingsState.reducedMotion, ACT_SET_REDUCED, false);
        endGroup();

        RectF resetHit{px0, y, 160.f, 26.f};
        addPaneHit(resetHit, ACT_SET_RESET_APPEARANCE, 0);
        label(ctx, L"Reset appearance", resetHit, 11.5f,
              resetHit.Contains(mx / dpi, my / dpi) ? kText : kDim);
        y += 34.f;
    } else if (settingsCat == 1) {
        static const wchar_t *tierNames[3] = {L"Off", L"Standard", L"Strict"};
        static const wchar_t *tierSubs[3] = {L"Block nothing", L"Common ads", L"Ads and trackers"};
        beginGroup(nullptr);
        drawSegButtons(3, tierNames, tierSubs, settingsState.adblockLevel, ACT_SET_ADBLOCK, 46.f);
        y += 8.f;

        drawRowToggle(L"Hide ad gaps", L"Remove the empty boxes that blocked ads leave",
                      settingsState.cosmeticFilter, ACT_SET_COSMETIC);
        drawRowToggle(L"Night Shade",
                      current() ? L"Dark colors on this site"
                                : L"Open a page to turn it on for that site",
                      currentPageNightShade(), ACT_SET_NIGHT_SHADE, false);

        endGroup();

        beginGroup(L"Sites where ads are allowed");
        if (current()) {
            bool isAl = currentPageAllowlisted();
            RectF addBtn{px0 + pw - 190.f, y - 36.f, 200.f, 22.f};
            addPaneHit(addBtn, ACT_SET_ALLOW_CUR, 0);
            label(ctx, (isAl ? L"Remove " : L"+ Allow ") + tabs[selected].host, addBtn, 11.5f,
                  addBtn.Contains(mx / dpi, my / dpi) ? kText : kSub, false, false, 0, false, true);
        }
        if (settingsState.allowlist.empty()) {
            label(ctx, L"None. Blocking is on everywhere.", {px0, y, pw, 28.f}, 12.f,
                  kDim);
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
                box(ctx, cr, 12.5f, 0x14ffffff);
                label(ctx, dom, {cr.X + 10.f, cr.Y, cw - 28.f, 24.f}, 11.2f, kText);
                label(ctx, L"×", {cr.GetRight() - 20.f, cr.Y, 16.f, 24.f}, 12.f, kDim,
                      false, true);
                cx += cw + 8.f;
            }
            y = cy + 32.f;
        }
        endGroup();
    } else if (settingsCat == 2) {
        beginGroup(nullptr);
        drawSliderRow(3, L"Put a page in the background to sleep after",
                      settingsState.hibernateSecs == 0 ? L"Manual only"
                                                       : hibernateLabel(settingsState.hibernateSecs));
        static const wchar_t *steps[7] = {L"Off", L"10s", L"15s", L"30s", L"1m", L"2m", L"5m"};
        int at = secsToHibernateStep(settingsState.hibernateSecs);
        for (int i = 0; i < 7; i++) { // each label sits under its stop
            float cx = px0 + 6.f + float(i) / 6.f * (pw - 12.f);
            label(ctx, steps[i], {std::clamp(cx - 20.f, px0 - 8.f, px0 + pw - 32.f), y - 4.f, 40.f, 16.f}, 10.5f,
                  i == at ? kText : kDim, i == at, true);
        }
        y += 20.f;

        endGroup();

        beginGroup(L"Right now");
        wstring wvState = !owner          ? L"Idle"
                          : paused        ? L"Asleep"
                          : isViewSuspended ? L"Suspended"
                                            : L"Active";
        struct Stat {
            const wchar_t *k;
            wstring v;
        };
        Stat stats[4] = {
            {L"Page", wvState},
            {L"GL memory", std::to_wstring(privateBytes() >> 20) + L" MB"},
            {L"Blocked", std::to_wstring(blockedCount)},
            {L"Tabs", std::to_wstring(tabs.size())},
        };
        float colW = pw / 4.f;
        for (int i = 0; i < 4; i++) {
            float sx = px0 + float(i) * colW;
            if (i > 0)
                line(ctx, sx, y + 4.f, sx, y + 44.f, kLine);
            label(ctx, stats[i].v, {sx + (i > 0 ? 14.f : 0.f), y, colW - 16.f, 28.f}, 20.f,
                  kText, true);
            label(ctx, stats[i].k, {sx + (i > 0 ? 14.f : 0.f), y + 28.f, colW - 16.f, 16.f}, 10.5f,
                  kDim);
        }
        y += 60.f;

        RectF hBtn{px0, y, pw, 38.f};
        addPaneHit(hBtn, ACT_SET_HIBERNATE_NOW, 0);
        box(ctx, hBtn, 9.f, hBtn.Contains(mx / dpi, my / dpi) ? 0x18ffffff : 0x0effffff);
        label(ctx, paused ? L"Wake active tab" : L"Hibernate active tab   ·   Ctrl H", hBtn, 12.2f,
              kText, true, true);
        y += 42.f;
        endGroup();
        label(ctx, L"Only the page you see is loaded. The other tabs wait without using memory.",
              {px0 - 2.f, y - 8.f, pw, 18.f}, 11.f, kDim);
        y += 26.f;
    } else if (settingsCat == 3) {
        beginGroup(L"Search engine");
        static const wchar_t *engNames[4] = {L"Google", L"DuckDuckGo", L"Brave", L"Kagi"};
        drawSegButtons(4, engNames, nullptr, settingsState.searchEngine, ACT_SET_ENGINE, 32.f);

        y -= 8.f;
        endGroup();

        beginGroup(L"Move your tabs");
        float bgap = 10.f, bw = (pw - bgap) * 0.5f;
        RectF expBtn{px0, y, bw, 36.f}, impBtn{px0 + bw + bgap, y, bw, 36.f};
        addPaneHit(expBtn, ACT_SET_EXPORT, 0);
        addPaneHit(impBtn, ACT_SET_IMPORT, 0);
        box(ctx, expBtn, 9.f, expBtn.Contains(mx / dpi, my / dpi) ? 0x18ffffff : 0x0effffff);
        box(ctx, impBtn, 9.f, impBtn.Contains(mx / dpi, my / dpi) ? 0x18ffffff : 0x0effffff);
        label(ctx, L"Export…", expBtn, 12.f, kText, true, true);
        label(ctx, L"Import…", impBtn, 12.f, kText, true, true);
        y += 46.f;
        bool lanOn = lan::isRunning();
        drawRowToggle(L"Wi-Fi sync", L"Share tabs with GL on your phone over this network", lanOn,
                      ACT_SET_LAN_TOGGLE, false);
        if (lanOn) {
            y += 6.f;
            label(ctx, lan::url(), {px0, y, pw - 74.f, 26.f}, 11.f, kSub, false, false, 3);
            RectF copyBtn{px0 + pw - 66.f, y, 66.f, 26.f};
            addPaneHit(copyBtn, ACT_SET_LAN_COPY, 0);
            box(ctx, copyBtn, 7.f, 0x16ffffff);
            label(ctx, L"Copy", copyBtn, 11.f, kText, true, true);
            y += 32.f;
        }
        endGroup();
    } else if (settingsCat == 4) {
        beginGroup(nullptr);
        struct ShortcutRow {
            const wchar_t *desc;
            const wchar_t *keys;
        };
        static const ShortcutRow sc[] = {
            {L"New tab", L"Ctrl T"},
            {L"Close tab", L"Ctrl W"},
            {L"Next tab", L"Ctrl Tab"},
            {L"Edit address", L"Ctrl L"},
            {L"Find on page", L"Ctrl F"},
            {L"History", L"Ctrl Y"},
            {L"Hide the sidebar", L"Ctrl S"},
            {L"Page zoom", L"Ctrl + − 0"},
            {L"Reopen closed tab", L"Ctrl Shift T"},
            {L"Sleep or wake tab", L"Ctrl H"},
            {L"Add favorite", L"Ctrl D"},
            {L"Switch Space", L"Ctrl 1–9"},
            {L"Back / forward", L"Alt ← →"},
            {L"Reload", L"F5"},
            {L"Print page", L"Ctrl P"},
            {L"Settings", L"Ctrl ,"},
            {L"Search actions", L"Ctrl Shift P"},
            {L"Open link in Glance", L"Shift Click"},
            {L"Move tab", L"Drag"},
            {L"Space menu", L"Right-click"},
            {L"Tab menu", L"Right-click"},
        };
        // One column when two would clip the descriptions.
        constexpr int n = int(ARRAYSIZE(sc));
        int cols = pw >= 520.f ? 2 : 1, perCol = (n + cols - 1) / cols;
        float cg = 28.f, cw = (pw - cg * float(cols - 1)) / float(cols);
        for (int i = 0; i < n; i++) {
            int row = i % perCol;
            float rx = px0 + float(i / perCol) * (cw + cg), ry = y + float(row) * 38.f;
            label(ctx, sc[i].desc, {rx, ry, cw - 104.f, 32.f}, 12.f, kText);
            float right = rx + cw; // one cap per key, laid out from the right
            for (std::wstring_view rest = sc[i].keys; !rest.empty();) {
                size_t cut = rest.rfind(L' ');
                wstring key(cut == std::wstring_view::npos ? rest : rest.substr(cut + 1));
                rest = cut == std::wstring_view::npos ? std::wstring_view{} : rest.substr(0, cut);
                float kw = std::max(22.f, float(key.size()) * 6.f + 12.f);
                RectF cap{right - kw, ry + 6.f, kw, 20.f};
                box(ctx, cap, 5.f, 0x14ffffff, 0x12ffffff);
                label(ctx, key, cap, 10.5f, kSub, false, true);
                right -= kw + 4.f;
            }
            if (row < perCol - 1)
                line(ctx, rx, ry + 35.f, rx + cw, ry + 35.f, kLine);
        }
        y += float(perCol) * 38.f - 6.f;
        endGroup();
    }
    ctx->SetTransform(still);
    if (hidden > 0.f)
        box(ctx, {px0 - 16.f, paneTop, pw + 32.f, paneH}, 0.f, scaleAlpha(0xff131217, hidden));

    const float needed = std::max(330.f, y - yStart + 66.f);
    if (std::abs(needed - settingsFit) > 0.5f) {
        settingsFit = needed;
        animDirty = true;
        kickAnim();
    }
    settingsLimit = std::max(0.f, needed - (inTab ? m.Height : settingsMaxHeight()));
    settingsOffset = std::clamp(settingsOffset, 0.f, settingsLimit);
    settingsScrollTarget = std::clamp(settingsScrollTarget, 0.f, settingsLimit);
    if (kbFocus.action) {
        for (const auto &c : controls) {
            if (c.action == kbFocus.action && c.index == kbFocus.index) {
                bool inPane = c.action != ACT_SET_CAT && c.action != ACT_SET_CLOSE;
                if (!inPane)
                    ctx->PopAxisAlignedClip();
                box(ctx, {c.rect.X - 3.f, c.rect.Y - 3.f, c.rect.Width + 6.f, c.rect.Height + 6.f}, 9.f, 0, 0xffffffff);
                if (!inPane)
                    ctx->PushAxisAlignedClip(m.toD2D(), D2D1_ANTIALIAS_MODE_ALIASED);
                break;
            }
        }
    }
    ctx->PopAxisAlignedClip();
    drawOverlayScrollbar(ctx, m.GetRight() - 5.f, paneTop, paneBot, settingsOffset, settingsLimit,
                         settingsScrollBarAlpha, 2.5f, false);
}
