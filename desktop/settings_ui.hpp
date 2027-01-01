#pragma once
#include "drawing.hpp"
#include "lan_sync.hpp"
#include <psapi.h>
#include <string_view>

// Private committed bytes, sampled at most once a second even during animations.
static size_t privateBytes() {
    static ULONGLONG sampled = 0;
    static size_t bytes = 0;
    if (sampled && GetTickCount64() - sampled < 1000)
        return bytes;
    sampled = GetTickCount64();
    auto usage = [](HANDLE process) {
        PROCESS_MEMORY_COUNTERS_EX m{};
        K32GetProcessMemoryInfo(process, reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&m), sizeof(m));
        return m.PrivateUsage;
    };
    bytes = usage(GetCurrentProcess());
    ComPtr<ICoreWebView2Environment8> e;
    ComPtr<ICoreWebView2ProcessInfoCollection> list;
    if (env && SUCCEEDED(env.As(&e)) && SUCCEEDED(e->GetProcessInfos(&list))) {
        UINT32 n = 0;
        list->get_Count(&n);
        for (UINT32 i = 0; i < n; ++i) {
            ComPtr<ICoreWebView2ProcessInfo> proc;
            INT32 pid = 0;
            if (FAILED(list->GetValueAtIndex(i, &proc)) || FAILED(proc->get_ProcessId(&pid)) || pid <= 0)
                continue;
            if (HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, DWORD(pid))) {
                bytes += usage(h);
                CloseHandle(h);
            }
        }
    }
    return bytes;
}

// Hit action IDs for the Settings modal (200..299 range).
constexpr int ACT_SET_CAT = 200;
constexpr int ACT_SET_CLOSE = 201;
constexpr int ACT_SET_AUTOREVEAL = 203;
constexpr int ACT_SET_REDUCED = 204;
constexpr int ACT_SET_ADBLOCK = 205;
constexpr int ACT_SET_COSMETIC = 206;
constexpr int ACT_SET_ALLOW_DEL = 208;
constexpr int ACT_RELEASE_IDLE = 209;
constexpr int ACT_YOUTUBE_LIGHT = 207;
constexpr int ACT_GLANCE_LINKS = 261;
constexpr int ACT_SAVE_SETTINGS = 264;
constexpr int ACT_RESTORE_TABS = 263;
constexpr int ACT_SUBPIXEL_TEXT = 262;
constexpr int ACT_SET_ENGINE = 210;
constexpr int ACT_SET_EXPORT = 211;
constexpr int ACT_SET_IMPORT = 212;
constexpr int ACT_SET_LAN_TOGGLE = 213;
constexpr int ACT_SET_LAN_COPY = 214;
constexpr int ACT_SET_COMPACT_FLOAT = 215;
constexpr int ACT_SET_TAB_DOCK = 260;
constexpr int ACT_SET_SPACE_ICON = 217;
constexpr int ACT_SET_TAB_LAYOUT = 218;
constexpr int ACT_SET_SLIDER = 220; // index = 0..10
constexpr int ACT_SET_TRANSPARENCY = 225;
constexpr int ACT_SET_BG_MODE = 226;
constexpr int ACT_SET_CORNER_NODE = 227;
constexpr int ACT_SET_CORNER_ADD = 228;
constexpr int ACT_SET_CORNER_DEL = 229;
constexpr int ACT_SET_CORNER_ROTATE = 230;
constexpr int ACT_SET_CORNER_RANDOM = 231;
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
constexpr int ACT_SET_REDIRECTS = 245;
constexpr int ACT_SET_CLICK_TO_PLAY = 246;

static const wchar_t *engNames[4] = {searchEngineName(0), searchEngineName(1), searchEngineName(2), searchEngineName(3)};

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
    {L"Midnight", 1, true, 65, 6, 0, 84, 2, {0x040036, 0x1e0021, 0, 0}},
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

static int ramTargetPresetToMb(int step) {
    static const int presets[] = {0, 400, 600, 900, 1200, 1600, 2048};
    return presets[std::clamp(step, 0, 6)];
}
static int mbToRamTargetStep(int mb) {
    if (mb <= 0)
        return 0;
    if (mb <= 500)
        return 1;
    if (mb <= 750)
        return 2;
    if (mb <= 1050)
        return 3;
    if (mb <= 1400)
        return 4;
    if (mb <= 1800)
        return 5;
    return 6;
}
static wstring ramTargetLabel(int mb) {
    if (mb <= 0)
        return L"Off";
    return std::to_wstring(mb) + L" MB";
}

// Sliders in ACT_SET_SLIDER index order. Hibernation and RAM target move between presets, so their position is a step.
struct SliderDef {
    const wchar_t *name;
    int SettingsState::*field;
    int lo, hi;
};
static constexpr int SLIDER_HIBERNATE = 3;
static constexpr int SLIDER_RAM_TARGET = 11;
static const SliderDef kSliders[12] = {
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
    {L"Recent tabs", &SettingsState::keepTabs, 0, 3},
    {L"RAM target for hibernating", &SettingsState::ramTargetMb, 0, 6},
};
static int sliderValue(int i) {
    int v = ui->settingsState.*kSliders[i].field;
    if (i == SLIDER_HIBERNATE)
        return secsToHibernateStep(v);
    if (i == SLIDER_RAM_TARGET)
        return mbToRamTargetStep(v);
    return v;
}
static void setSliderValue(int i, int v) {
    v = std::clamp(v, kSliders[i].lo, kSliders[i].hi);
    if (v == sliderValue(i))
        return;
    ui->settingsState.*kSliders[i].field = i == SLIDER_HIBERNATE ? hibernatePresetToSecs(v)
                                           : i == SLIDER_RAM_TARGET ? ramTargetPresetToMb(v)
                                                                    : v;
    if (kSliders[i].field == &SettingsState::sidebarWidth && chromeShown() && !isHorizontal()) {
        ui->sideSpring.snap(float(v));
        ui->side = float(v);
    }
    layoutPanelOnly();
    redraw();
}

static const wchar_t *kCategories[5] = {T(L"Appearance"), T(L"Privacy"), T(L"Performance"), T(L"Search & Sync"), T(L"Shortcuts")};

// Every control of the open Settings page in tab order, including those scrolled out of view.
// Keyboard navigation and UI Automation both read this list.

static void syncPickerFromCorner(int idx) {
    if (idx >= 0 && idx < int(ui->settingsState.bgColors.size()))
        rgbToHsv(ui->settingsState.bgColors[size_t(idx)], ui->pickerH, ui->pickerS, ui->pickerV);
}

static void drawToggleSwitch(ID2D1DeviceContext *ctx, RectF r, bool on, int id, float alpha = 1.f) {
    const float t = glide(Ease::Toggle, U(id), on ? 1.f : 0.f);
    DWORD track = scaleAlpha(lerpColor(0x26ffffff, activeAccentColor(), t), alpha);
    box(ctx, r, r.Height * 0.5f, track);
    float thumbD = r.Height - 4.f;
    float tx = r.X + 2.f + t * (r.Width - thumbD - 4.f);
    DWORD thumbCol = scaleAlpha(lerpColor(0xe6f5f5f7, 0xff17161b, t), alpha);
    dot(ctx, tx + thumbD * 0.5f, r.Y + r.Height * 0.5f, thumbD * 0.5f, thumbCol);
}

static void drawSlider(ID2D1DeviceContext *ctx, RectF r, float norm, int id) {
    norm = std::clamp(norm, 0.f, 1.f);
    const bool held = ui->activeSlider == id || (ui->activeSlider < 0 && r.Contains(ui->mx / ui->dpi, ui->my / ui->dpi));
    const float grow = glide(Ease::Thumb, U(id), held ? 1.4f : 0.f);
    float cy = r.Y + r.Height * 0.5f;
    box(ctx, {r.X, cy - 3.f, r.Width, 6.f}, 3.f, 0x18ffffff);
    float fillW = std::max(6.f, r.Width * norm);
    box(ctx, {r.X, cy - 3.f, fillW, 6.f}, 3.f, activeAccentColor());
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
    SpacePalette pal = ui->settingsState.bgPerSpace ? paletteForAccent(spaceAccentIndex(ui->space)) : paletteForAccent(0);
    bool useTrans = isTransparentEnabled();
    bool fullTrans = (ui->settingsState.bgMode == 0);
    float previewAlpha = useTrans
                             ? (fullTrans ? 0.22f
                                          : std::clamp(float(ui->settingsState.glassOpacity) / 100.f * 0.92f,
                                                       0.28f, 0.94f))
                             : 1.f;

    if (fullTrans) {
        drawCornerGradientPreview(ctx, miniWin, 10.f, {}, ui->settingsState.bgBlend, previewAlpha, useTrans,
                                  ui->settingsState.bgGrain);
    } else if (!ui->settingsState.bgColors.empty()) {
        drawCornerGradientPreview(ctx, miniWin, 10.f, ui->settingsState.bgColors, ui->settingsState.bgBlend,
                                  std::max(.75f, previewAlpha), false, ui->settingsState.bgGrain);
    } else {
        vector<DWORD> spCols = {pal.sideStops[0] & 0x00ffffffu, pal.sideStops[2] & 0x00ffffffu};
        drawCornerGradientPreview(ctx, miniWin, 10.f, spCols, 72, previewAlpha, useTrans,
                                  ui->settingsState.bgGrain);
    }

    float swNorm = float(std::clamp(ui->settingsState.sidebarWidth, 200, 320) - 200) / 120.f;
    float miniSideW = 66.f + swNorm * 30.f;
    float miniPad = activeCardPadding() * 0.5f;
    float miniRad = activeCardPadding() <= 0.5f ? 0.f : activeCornerRadius() * 0.65f;
    int tStyle = std::clamp(ui->settingsState.activeTabStyle, 0, 2);
    RectF miniCard{};

    if (ui->settingsState.tabLayout == 2) {
        // Single-row horizontal bar with compact Dock-collapsed icons + window controls on right.
        dot(ctx, mx0 + mw - 18.f, my0 + 8.5f, 1.8f, 0x66ffffff);
        dot(ctx, mx0 + mw - 13.f, my0 + 8.5f, 1.8f, 0x66ffffff);
        dot(ctx, mx0 + mw - 8.f, my0 + 8.5f, 1.8f, 0x66ffffff);
        box(ctx, {mx0 + 6.f, my0 + 3.5f, 10.f, 10.f}, 3.f, scaleAlpha(accCol, .55f));
        int icons = ui->settingsState.favLayout == 3 ? 0 : 3;
        for (int i = 0; i < icons; ++i)
            box(ctx, {mx0 + 20.f + 12.f*i, my0 + 3.5f, 10.f, 10.f}, 3.f, 0x28ffffff);
        RectF actPill{mx0 + 22.f + 12.f*icons, my0 + 3.5f, 76.f, 10.f};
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
        for (float x = actPill.GetRight() + 4.f; x < mx0 + mw - 35.f; x += 14.f)
            box(ctx, {x, my0 + 3.5f, 10.f, 10.f}, 3.f, 0x20ffffff);
        miniCard = {mx0 + miniPad, my0 + 17.f + miniPad * 0.4f, mw - miniPad * 2.f,
                    mh - 17.f - miniPad * 1.4f};
    } else {
        bool isRight = ui->settingsState.tabLayout == 1;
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
        if (ui->settingsState.favLayout >= 0 && ui->settingsState.favLayout <= 2) {
            int fcols = ui->settingsState.favLayout == 0 ? 2 : (ui->settingsState.favLayout == 1 ? 3 : 4);
            constexpr int frows = 2;
            float fg = 2.5f, fw = (miniSideW - 12.f - fg * float(fcols - 1)) / float(fcols);
            float fh = fcols == 2 ? 12.f : (fcols == 3 ? 9.5f : 7.5f);
            for (int i = 0; i < fcols * frows; i++)
                box(ctx, {sx0 + 6.f + float(i % fcols) * (fw + fg), my0 + 28.f + float(i / fcols) * (fh + 2.5f), fw, fh},
                    2.5f, 0x16ffffff);
            ty = my0 + 28.f + float(frows) * (fh + 2.5f) + 4.f;
        }
        float th = ui->settingsState.tabDensity == 2 ? 7.f : (ui->settingsState.tabDensity == 0 ? 11.5f : 9.f);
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
    box(ctx, miniCard, miniRad, surface(.78f, .52f), 0x20ffffff);
    box(ctx, {miniCard.X + 14.f, miniCard.Y + 16.f, miniCard.Width * 0.44f, 6.f}, 3.f,
        0x36ffffff);
    box(ctx, {miniCard.X + 14.f, miniCard.Y + 28.f, miniCard.Width - 28.f, 3.f}, 1.5f,
        0x18ffffff);
    box(ctx, {miniCard.X + 14.f, miniCard.Y + 36.f, miniCard.Width * 0.72f, 3.f}, 1.5f,
        0x14ffffff);
    box(ctx, miniWin, 10.f, 0, 0x1effffff);
}

// The first-run assistant and Settings share the same simulator, hit targets and picker.
static float colorDesigner(ID2D1DeviceContext *ctx, float colX, float top, float colW, float simH,
                           bool wide, RectF paneHits) {
    constexpr DWORD kText = 0xfff5f5f7, kSub = 0xffb4b4bf, kDim = 0xff9a9aa6;
    auto addControl = [&](RectF r, RectF visible, int action, int idx, const wchar_t *name = nullptr) {
        ui->controls.push_back({r, action, idx, name});
        if (visible.Width > 1.f && visible.Height > 1.f)
            ui->hits.push_back({visible, action, idx});
    };

    auto addPaneHit = [&](RectF r, int action, int idx, const wchar_t *name = nullptr) {
        RectF visible = r;
        visible.Intersect(paneHits);
        addControl(r, visible, action, idx, name);
    };

    auto drawSimulator = [&](float top, RectF clip) {
        RectF canvas{colX, top, colW, simH};
        const float k = simH / 150.f;
        D2D1_MATRIX_3X2_F outer;
        ctx->GetTransform(&outer);
        ctx->SetTransform(D2D1::Matrix3x2F::Scale(k, k, {canvas.X, canvas.Y}) *
                          *D2D1::Matrix3x2F::ReinterpretBaseType(&outer));
        drawMiniPreview(ctx, {canvas.X, canvas.Y, colW / k, 150.f});
        ctx->SetTransform(outer);

        const size_t cnt = ui->settingsState.bgMode == 1 ? ui->settingsState.bgColors.size() : 0;
        ui->pointCanvas = {canvas.X + 18.f, canvas.Y + 18.f, canvas.Width - 36.f, canvas.Height - 36.f};
        for (size_t i = 0; i < cnt; i++) {
            auto pos = pointAt(cnt, i);
            float nx = ui->pointCanvas.X + pos.x * ui->pointCanvas.Width;
            float ny = ui->pointCanvas.Y + pos.y * ui->pointCanvas.Height;
            RectF node{nx - 16.f, ny - 16.f, 32.f, 32.f}, visible = node;
            visible.Intersect(clip);
            addControl(node, visible, ACT_SET_CORNER_NODE, int(i), nullptr);
            const bool active = int(i) == ui->selectedCornerIdx, hot = node.Contains(ui->mx / ui->dpi, ui->my / ui->dpi);
            float radius = active || hot ? 12.f : 10.f;
            dot(ctx, nx, ny + 1.f, radius + 3.f, 0x66000000);
            if (active)
                ring(ctx, nx, ny, radius + 4.f, activeAccentColor(), 2.f);
            dot(ctx, nx, ny, radius, 0xff000000u | ui->settingsState.bgColors[i]);
            ring(ctx, nx, ny, radius, active || hot ? white : 0xbaffffff, 1.8f);
            dot(ctx, nx, ny, 2.f, 0xcaffffff);
        }
    };
    float y = top;
    drawSimulator(y, paneHits);
    y += simH + 14.f;
    if (ui->settingsState.bgMode == 1) {
        const size_t cnt = ui->settingsState.bgColors.size();
        struct Act {
            const wchar_t *icon, *name;
            int action;
            bool en;
        };
        const Act acts[4] = {{L"\uE710", T(L"Add corner"), ACT_SET_CORNER_ADD, cnt < 4},
                             {L"\uE738", T(L"Remove corner"), ACT_SET_CORNER_DEL, cnt > 0},
                             {L"\uE7AD", T(L"Swap corners"), ACT_SET_CORNER_ROTATE, cnt >= 2},
                             {L"\uE790", T(L"Shuffle colors"), ACT_SET_CORNER_RANDOM, true}};
        const wchar_t *hint = nullptr;
        const float bw = std::min(44.f, (colW - 10.f) / 4.f);
        float bx = colX + (colW - 4.f * bw) * .5f;
        box(ctx, {bx - 4.f, y - 2.f, 4.f*bw + 8.f, 40.f}, 13.f, surface(.55f, .62f), 0x28ffffff);
        for (const Act &act : acts) {
            RectF r{bx + 1.f, y + 2.f, bw - 2.f, 32.f};
            if (act.en)
                addPaneHit(r, act.action, 0, act.name);
            const bool hot = act.en && r.Contains(ui->mx / ui->dpi, ui->my / ui->dpi);
            if (hot)
                hint = act.name;
            if (hot)
                box(ctx, r, 9.f, scaleAlpha(activeAccentColor(), .22f));
            glyph(ctx, act.icon, bx + bw * .5f, y + 18.f, 13.f, !act.en ? 0x40ffffffu : hot ? activeAccentColor() : kText);
            bx += bw;
            if (act.action == ACT_SET_CORNER_DEL)
                line(ctx, bx, y + 10.f, bx, y + 26.f, 0x32ffffff);
        }
        y += 40.f;
        label(ctx, hint ? hint : cnt ? T(L"Drag a point or click to edit its color") : T(L"Following the Space colour"),
              {colX, y, colW, 16.f}, 10.5f, kDim, false, true);
        y += 26.f;
    }
    if (ui->settingsState.bgMode == 1 && ui->selectedCornerIdx >= 0 && ui->selectedCornerIdx < int(ui->settingsState.bgColors.size())) {
        DWORD curRgb = ui->settingsState.bgColors[size_t(ui->selectedCornerIdx)];
        label(ctx, T(L"Color point ") + std::to_wstring(ui->selectedCornerIdx + 1), {colX, y, 160.f, 20.f}, 11.5f,
              kText, true);
        bool justCopied = nowSec() < ui->hexCopiedUntilSec;
        RectF hexHit{colX + colW - 140.f, y, 68.f, 20.f};
        addPaneHit(hexHit, ACT_SET_PICKER_COPY, 0);
        label(ctx, justCopied ? T(L"Copied") : formatHexRGB(curRgb), hexHit, 10.5f,
              justCopied ? kText : kSub, justCopied, true, justCopied ? 0 : 3);
        RectF pasteHit{colX + colW - 68.f, y, 42.f, 20.f};
        addPaneHit(pasteHit, ACT_SET_PICKER_PASTE, 0);
        label(ctx, T(L"Paste"), pasteHit, 10.5f,
              pasteHit.Contains(ui->mx / ui->dpi, ui->my / ui->dpi) ? kText : kDim, false, true);
        RectF clsP{colX + colW - 22.f, y, 22.f, 20.f};
        addPaneHit(clsP, ACT_SET_PICKER_CLOSE, 0);
        glyph(ctx, L"\uE711", clsP.X + 11.f, clsP.Y + 10.f, 9.f, kSub);
        y += 26.f;

        RectF svRect{colX, y, colW, 110.f};
        ui->pickerSVRect = svRect;
        addPaneHit(svRect, ACT_SET_PICKER_SV, 0);
        drawSVSquare(ctx, svRect, ui->pickerH, ui->pickerS, ui->pickerV);
        y += 118.f;

        RectF hueRect{colX, y, colW, 16.f};
        ui->pickerHueRect = hueRect;
        addPaneHit(hueRect, ACT_SET_PICKER_HUE, 0);
        drawHueSlider(ctx, hueRect, ui->pickerH);
        y += 26.f;

        float step = (colW - 22.f) / 9.f;
        for (int si = 0; si < 10; si++) {
            float cx = colX + 11.f + float(si) * step;
            float cy = y + 9.f;
            addPaneHit({cx - 11.f, cy - 11.f, 22.f, 22.f}, ACT_SET_PICKER_SWATCH, si);
            bool match = ((curRgb & 0x00ffffffu) == (kDesignerSwatches[si] & 0x00ffffffu));
            if (match)
                ring(ctx, cx, cy, 10.5f, kText, 1.5f);
            dot(ctx, cx, cy, 7.8f, 0xff000000u | kDesignerSwatches[si]);
        }
        y += 30.f;
    } else {
        const bool oneRow = !wide && colW >= 320.f;
        const int perRow = oneRow ? 8 : 4;
        const float cw = colW / float(perRow), d = std::min(46.f, cw - 10.f), cellH = oneRow ? d + 8.f : d + 26.f;
        for (int i = 0; i < 8; i++) {
            const auto &pr = kMoodPresets[i];
            RectF cell{colX + float(i % perRow) * cw, y + float(i / perRow) * cellH, cw, cellH - 2.f};
            RectF sw{cell.X + (cw - d) * 0.5f, cell.Y + 2.f, d, d};
            addPaneHit(cell, ACT_SET_PRESET, i, T(pr.name));
            vector<DWORD> cols(pr.colors, pr.colors + pr.count);
            drawCornerGradientPreview(ctx, sw, d * 0.5f, cols, pr.blend, pr.bgMode == 0 ? 0.28f : 0.94f,
                                      pr.bgMode == 0, pr.grain);
            bool matches = ui->settingsState.bgMode == pr.bgMode && int(ui->settingsState.bgColors.size()) == pr.count;
            for (int c = 0; matches && c < pr.count; c++)
                matches = (ui->settingsState.bgColors[size_t(c)] & 0x00ffffffu) == (pr.colors[c] & 0x00ffffffu);
            const bool hot = cell.Contains(ui->mx / ui->dpi, ui->my / ui->dpi);
            if (matches || hot)
                ring(ctx, sw.X + d * 0.5f, sw.Y + d * 0.5f, d * 0.5f + 3.5f, matches ? kText : 0x50ffffff, 1.8f);
            else
                ring(ctx, sw.X + d * 0.5f, sw.Y + d * 0.5f, d * 0.5f, 0x22ffffff, 1.f);
            if (!oneRow)
                label(ctx, T(pr.name), {cell.X, cell.Y + d + 6.f, cw, 15.f}, 10.4f, matches ? kText : kSub, matches, true);
        }
        y += cellH * float(8 / perRow) + 4.f;
    }
    return y - top;
}

static void drawSettingsPage(ID2D1DeviceContext *ctx) {
    constexpr DWORD kText = 0xfff5f5f7;
    constexpr DWORD kSub = 0xffb4b4bf;
    constexpr DWORD kDim = 0xff9a9aa6;
    constexpr DWORD kLine = 0x12ffffff;

    RectF m = ui->settingsRect;
    auto addControl = [&](RectF r, RectF visible, int action, int idx, const wchar_t *name = nullptr) {
        ui->controls.push_back({r, action, idx, name});
        if (visible.Width > 1.f && visible.Height > 1.f)
            ui->hits.push_back({visible, action, idx});
    };

    boxGradV(ctx, m, cardRadius(), surface(.1f, .54f), surface(.9f, .72f));
    box(ctx, m, cardRadius(), 0x20000000, 0x24ffffff);

    const bool slim = m.Width < 700.f; // icons only
    // A wide window gets a centred page, not controls stretched from edge to edge.
    constexpr float PAGE_W = 1020.f;
    const RectF full = m;
    if (m.Width > PAGE_W + 222.f) {
        m.X += std::floor((m.Width - PAGE_W - 222.f) * 0.5f);
        m.Width = PAGE_W + 222.f;
    }
    const float railW = slim ? 56.f : 166.f;
    line(ctx, m.X + railW, m.Y + 18.f, m.X + railW, m.GetBottom() - 18.f, kLine);
    if (!slim)
        label(ctx, T(L"Settings"), {m.X + 22.f, m.Y + 20.f, railW - 36.f, 26.f}, 16.5f, kText, true);

    static const wchar_t *catIcons[5] = {L"\uE790", L"\uEA18", L"\uE9D9", L"\uE895", L"\uE765"};
    {
        float indY = m.Y + 62.f + ui->settingsCatSpring.pos * 36.f;
        box(ctx, {m.X + 12.f, indY, railW - 24.f, 32.f}, 8.f, scaleAlpha(activeAccentColor(), .16f), scaleAlpha(activeAccentColor(), .24f));
    }
    for (int i = 0; i < 5; i++) {
        RectF cr{m.X + 12.f, m.Y + 62.f + float(i) * 36.f, railW - 24.f, 32.f};
        addControl(cr, cr, ACT_SET_CAT, i, kCategories[i]);
        bool active = (ui->settingsCat == i);
        bool hot = cr.Contains(ui->mx / ui->dpi, ui->my / ui->dpi);
        if (!active && hot)
            box(ctx, cr, 8.f, 0x0bffffff);
        glyph(ctx, catIcons[i], cr.X + 16.f, cr.Y + 16.f, 12.5f,
              active ? activeAccentColor() : kSub);
        if (!slim)
            label(ctx, kCategories[i], {cr.X + 32.f, cr.Y, cr.Width - 38.f, cr.Height}, 12.2f,
              active ? kText : kSub, active);
    }
    if (!slim)
        label(ctx, wstring(L"GL-browser v") + GL_VERSION, {m.X + 22.f, m.GetBottom() - 32.f, railW - 36.f, 16.f}, 10.5f,
          kDim);

    RectF close{m.X + railW - 42.f, m.Y + 18.f, 28.f, 28.f};
    addControl(close, close, ACT_SET_CLOSE, 0, T(L"Close settings"));
    if (close.Contains(ui->mx / ui->dpi, ui->my / ui->dpi))
        box(ctx, close, 8.f, 0x18ffffff);
    glyph(ctx, L"\uE711", close.X + 14.f, close.Y + 14.f, 11.f, kSub);

    // Right pane. Its header stays put while the rest scrolls.
    float px0 = m.X + railW + 28.f;
    float pw = m.Width - railW - 56.f;
    label(ctx, kCategories[ui->settingsCat], {px0, m.Y + 18.f, pw, 26.f}, 17.f, kText, true);
    if (ui->settingsCat == 1) {
        wchar_t blkBadge[64] = {};
        swprintf_s(blkBadge, T(L"%llu blocked"), static_cast<unsigned long long>(ui->blockedCount));
        label(ctx, blkBadge, {px0 + pw - 124.f, m.Y + 20.f, 124.f, 20.f}, 11.5f, kDim, false, false, 0, false,
              true);
    }

    float paneTop = m.Y + 56.f;
    float paneBot = m.GetBottom() - 16.f;
    ui->settingsPaneTop = paneTop;
    ui->settingsPaneBottom = paneBot;
    float paneH = std::max(60.f, paneBot - paneTop);
    const RectF paneHits{px0 - 16.f, paneTop, pw + 32.f, paneH};
    const float fullW = pw;
    // Appearance keeps the simulator and the colours in a column of their own when there is room.
    const bool wide = ui->settingsCat == 0 && pw >= 440.f;
    const float colW = wide ? std::clamp(std::floor(pw * 0.43f), 200.f, 420.f) : pw;
    const float colX = wide ? px0 + pw - colW : px0;
    if (wide)
        pw -= colW + (pw < 560.f ? 20.f : 36.f);
    // Stacked over the controls it stays low, so the first controls are on screen with it.
    const float simH = wide ? std::clamp(colW * 0.66f, 130.f, 280.f) : std::clamp(colW * 0.4f, 110.f, 160.f);
    float yStart = paneTop + 4.f - ui->settingsOffset;
    float y = yStart, columnH = 0.f;

    ctx->PushAxisAlignedClip(D2D1::RectF(px0 - 16.f, paneTop, px0 + fullW + 16.f, paneBot),
                             D2D1_ANTIALIAS_MODE_ALIASED);
    // A new page rises into place under a veil of the panel colour, which is cheaper than an opacity layer.
    const float hidden = 1.f - glide(Ease::Page, U(ui->settingsCat), 1.f, 0.f);
    D2D1_MATRIX_3X2_F still;
    ctx->GetTransform(&still);
    ctx->SetTransform(D2D1::Matrix3x2F::Translation(0.f, 14.f * hidden) * *D2D1::Matrix3x2F::ReinterpretBaseType(&still));

    auto addPaneHit = [&](RectF r, int action, int idx, const wchar_t *name = nullptr) {
        RectF visible = r;
        visible.Intersect(paneHits);
        addControl(r, visible, action, idx, name);
    };

    auto beginGroup = [&](const wchar_t *title) {
        if (title) {
            label(ctx, title, {px0, y, pw, 22.f}, 14.f, kText, true);
            y += 32.f;
        }
    };
    auto endGroup = [&] { y += 24.f; };

    auto drawRowToggle = [&](const wchar_t *title, const wchar_t *desc, bool on, int actionId,
                             bool sep = true) {
        RectF row{px0, y, pw, desc && *desc ? 42.f : 32.f};
        addPaneHit(row, actionId, 0, title);
        if (row.Contains(ui->mx / ui->dpi, ui->my / ui->dpi))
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
            if (!active && sr.Contains(ui->mx / ui->dpi, ui->my / ui->dpi))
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
        const bool stacked = i == SLIDER_HIBERNATE || i == 10 || i == SLIDER_RAM_TARGET || pw < 380.f;
        RectF track = stacked ? RectF{px0, y + 22.f, pw, 14.f} : RectF{px0 + 124.f, y + 7.f, pw - 186.f, 14.f};
        label(ctx, title, {px0, y, stacked ? pw - 80.f : 118.f, stacked ? 18.f : 28.f}, 12.2f, kText);
        label(ctx, value, {px0 + pw - 76.f, y, 76.f, stacked ? 18.f : 28.f}, 11.5f, kSub, false, false, 0, false, true);
        ui->settingsSliderRects[i] = track;
        addPaneHit(track, ACT_SET_SLIDER, i, title);
        drawSlider(ctx, track, float(sliderValue(i) - def.lo) / float(def.hi - def.lo), i);
        y += stacked ? 42.f : 32.f;
    };

    // A choice shown as what it does: one tile per option with a small drawing.
    auto drawTiles = [&](const wchar_t *title, int count, const wchar_t *const names[], int activeIdx, int actionId,
                         int kind) {
        if (title) {
            label(ctx, title, {px0, y, pw, 18.f}, 12.2f, kSub);
            y += 24.f;
        }
        const DWORD acc = activeAccentColor();
        const float gap = 8.f, tw = (pw - gap * float(count - 1)) / float(count), th = 68.f;
        for (int i = 0; i < count; i++) {
            RectF t{px0 + float(i) * (tw + gap), y, tw, th};
            addPaneHit(t, actionId, i, names[i]);
            const bool on = activeIdx == i, hot = t.Contains(ui->mx / ui->dpi, ui->my / ui->dpi);
            box(ctx, t, 10.f, on ? scaleAlpha(acc, 0.16f) : hot ? 0x14ffffff : 0x0bffffff, on ? acc : 0x10ffffff);
            const DWORD ink = on ? acc : 0x66ffffff, faint = on ? scaleAlpha(acc, 0.4f) : 0x26ffffff;
            RectF w{t.X + (tw - 52.f) * 0.5f, t.Y + 10.f, 52.f, 32.f};
            box(ctx, w, 5.f, 0x10ffffff, 0x30ffffff);
            if (kind == 0) { // where the tabs go
                if (i == 2)
                    box(ctx, {w.X + 3.f, w.Y + 3.f, w.Width - 6.f, 6.f}, 2.f, ink);
                else
                    box(ctx, {i ? w.GetRight() - 17.f : w.X + 3.f, w.Y + 3.f, 14.f, w.Height - 6.f}, 2.f, ink);
            } else if (kind == 1) { // how tall each tab is
                const int rows = i + 2;
                const float h = (26.f - 2.f * float(rows - 1)) / float(rows);
                for (int r = 0; r < rows; r++)
                    box(ctx, {w.X + 6.f, w.Y + 3.f + float(r) * (h + 2.f), w.Width - 12.f, h}, 2.f, r ? faint : ink);
            } else if (kind == 2) { // how the active tab is marked
                box(ctx, {w.X + 6.f, w.Y + 5.f, w.Width - 12.f, 10.f}, 3.f, i == 1 ? 0x18ffffff : i == 2 ? faint : ink);
                if (i == 1)
                    box(ctx, {w.X + 6.f, w.Y + 6.f, 3.f, 8.f}, 1.5f, ink);
                box(ctx, {w.X + 9.f, w.Y + 20.f, w.Width - 18.f, 4.f}, 2.f, 0x22ffffff);
            } else if (kind == 3) { // favorites: 2, 3, 4 columns or hidden
                if (i == 0) {
                    for (int c = 0; c < 4; c++)
                        box(ctx, {w.X + 7.f + float(c % 2) * 20.f, w.Y + 4.f + float(c / 2) * 13.f, 18.f, 11.f}, 2.5f, ink);
                } else if (i == 1) {
                    for (int c = 0; c < 6; c++)
                        box(ctx, {w.X + 7.f + float(c % 3) * 13.f, w.Y + 5.f + float(c / 3) * 12.f, 11.f, 10.f}, 2.5f, ink);
                } else if (i == 2) {
                    for (int c = 0; c < 8; c++)
                        box(ctx, {w.X + 6.f + float(c % 4) * 10.f, w.Y + 6.f + float(c / 4) * 11.f, 8.f, 8.f}, 2.f, ink);
                } else {
                    line(ctx, w.X + 16.f, w.GetBottom() - 8.f, w.GetRight() - 16.f, w.Y + 8.f, ink, 2.f);
                }
            } else if (i == 0) { // glass: the desktop shows through
                drawCheckerboard(ctx, {w.X + 3.f, w.Y + 3.f, w.Width - 6.f, w.Height - 6.f}, 3.f);
            } else {
                drawCornerGradientPreview(ctx, w, 5.f, {activeAccentColor() & 0x00ffffffu, surface(.8f) & 0x00ffffffu}, 80, 1.f);
            }
            label(ctx, names[i], {t.X, t.Y + 46.f, tw, 16.f}, 11.f, on ? kText : kSub, on, true);
        }
        y += th + 14.f;
    };

    auto drawColorColumn = [&](float top) {
        return colorDesigner(ctx, colX, top, colW, simH, wide, paneHits);
    };

    if (ui->settingsCat == 0) {
        if (wide) {
            // The column follows the scroll only as far as it needs to show its own end.
            auto &lastColumnH = ui->lastColumnH;
            columnH = drawColorColumn(paneTop + 4.f - std::min(ui->settingsOffset, std::max(0.f, lastColumnH - paneH)));
            lastColumnH = columnH;
        } else {
            y += drawColorColumn(y) + 20.f;
        }

        beginGroup(T(L"Backdrop"));
        drawRowToggle(T(L"Window transparency"), T(L"Frosted glass behind the interface"),
                      ui->settingsState.transparency, ACT_SET_TRANSPARENCY, false);
        y += 6.f;
        static const wchar_t *modeNames[2] = {T(L"Transparent"), T(L"Colors")};
        drawTiles(nullptr, 2, modeNames, ui->settingsState.bgMode, ACT_SET_BG_MODE, 4);

        if (ui->settingsState.bgMode == 1) {
            drawSliderRow(4, T(L"Corner blend"), std::to_wstring(ui->settingsState.bgBlend) + L"%");
        }

        drawSliderRow(0, ui->settingsState.bgMode == 0 ? T(L"Glass density") : T(L"Opacity"),
                      std::to_wstring(ui->settingsState.glassOpacity) + L"%");
        drawSliderRow(5, T(L"Grain"), std::to_wstring(ui->settingsState.bgGrain) + L"%");
        drawSliderRow(6, T(L"Contrast"), std::to_wstring(ui->settingsState.glassContrast) + L"%");

        endGroup();

        beginGroup(T(L"Layout"));
        static const wchar_t *layLabels[3] = {T(L"Left"), T(L"Right"), T(L"Top")};
        drawTiles(T(L"Tabs position"), 3, layLabels, ui->settingsState.tabLayout, ACT_SET_TAB_LAYOUT, 0);
        static const wchar_t *denLabels[3] = {T(L"Airy"), T(L"Regular"), T(L"Compact")};
        drawTiles(T(L"Tab density"), 3, denLabels, ui->settingsState.tabDensity, ACT_SET_TAB_DENSITY, 1);
        static const wchar_t *styLabels[3] = {T(L"Pill"), T(L"Bar"), T(L"Tint")};
        drawTiles(T(L"Active tab"), 3, styLabels, ui->settingsState.activeTabStyle, ACT_SET_TAB_STYLE, 2);
        static const wchar_t *favLabels[4] = {T(L"Large"), T(L"Medium"), T(L"Small"), T(L"Hidden")};
        drawTiles(T(L"Favorites"), 4, favLabels, ui->settingsState.favLayout, ACT_SET_FAV_LAYOUT, 3);
        y += 6.f;

        drawSliderRow(1, T(L"Sidebar width"), std::to_wstring(ui->settingsState.sidebarWidth) + L" px");
        drawSliderRow(8, T(L"Frame padding"),
                      ui->settingsState.cardPadding == 0 ? T(L"Flush")
                                                     : (std::to_wstring(ui->settingsState.cardPadding) + L" px"));
        drawSliderRow(2, T(L"Card radius"), std::to_wstring(ui->settingsState.cornerRadius) + L" px");
        drawSliderRow(7, T(L"Edge sheen"),
                      ui->settingsState.rimOpacity == 0 ? T(L"Off") : (std::to_wstring(ui->settingsState.rimOpacity) + L"%"));

        endGroup();

        beginGroup(T(L"This Space"));
        label(ctx, T(L"Accent"), {px0, y + 1.f, 100.f, 22.f}, 12.2f, kText);
        int curAcc = spaceAccentIndex(ui->space);
        for (int i = 0; i < 9; i++) {
            float sx = px0 + 64.f + float(i) * std::min(29.f, (pw - 76.f) / 8.f);
            float sy = y + 12.f;
            addPaneHit({sx - 11.f, sy - 11.f, 22.f, 22.f}, 29, i);
            if (i == curAcc)
                ring(ctx, sx, sy, 9.2f, kText, 1.4f);
            dot(ctx, sx, sy, 6.4f, spaceAccentColor(i));
        }
        y += 32.f;

        label(ctx, T(L"Icon"), {px0, y + 1.f, 100.f, 24.f}, 12.2f, kText);
        int curIco = spaceIconIndex(ui->space);
        for (int i = 0; i < 9; i++) {
            RectF ir{px0 + 52.f + float(i) * std::min(29.f, (pw - 76.f) / 8.f), y, 24.f, 24.f};
            addPaneHit(ir, ACT_SET_SPACE_ICON, i);
            bool on = (i == curIco);
            if (on)
                box(ctx, ir, 6.f, 0x1cffffff);
            glyph(ctx, spaceIconGlyph(i), ir.X + 12.f, ir.Y + 12.f, 11.5f,
                  on ? kText : kDim);
        }
        y += 36.f;

        endGroup();

        beginGroup(T(L"Behavior"));
        drawRowToggle(T(L"Restore tabs on startup"), T(L"Your favorites are always saved"),
                      ui->settingsState.restoreTabs, ACT_RESTORE_TABS);
        drawRowToggle(T(L"Remember settings"), T(L"When off, restart with default preferences"),
                      ui->settingsState.saveSettings, ACT_SAVE_SETTINGS);
        drawRowToggle(T(L"Open external links in Glance"), T(L"Shift + click works on any site"),
                      ui->settingsState.glanceLinks, ACT_GLANCE_LINKS);
        drawRowToggle(T(L"Per-Space palette"), T(L"Tint the window with each Space's color"),
                      ui->settingsState.bgPerSpace, ACT_SET_BG_PER_SPACE);
        drawRowToggle(T(L"Auto-reveal sidebar"), T(L"Show it when the pointer touches the edge"),
                      ui->settingsState.sidebarAutoReveal, ACT_SET_AUTOREVEAL);
        drawRowToggle(T(L"Floating URL pill"), T(L"Show the address while the sidebar is hidden"),
                      ui->settingsState.compactFloatUrl, ACT_SET_COMPACT_FLOAT);
        drawRowToggle(T(L"Dock-style top tabs"), T(L"Centred, and they open under the pointer"),
                      ui->settingsState.tabDock, ACT_SET_TAB_DOCK);
        drawRowToggle(T(L"Subpixel text on web pages"), T(L"Use RGB smoothing after restarting GL"),
                      ui->settingsState.subpixelText, ACT_SUBPIXEL_TEXT);
        drawRowToggle(T(L"Reduced motion"), T(L"Turn off animations"),
                      ui->settingsState.reducedMotion, ACT_SET_REDUCED, false);
        endGroup();

        RectF resetHit{px0, y, 160.f, 26.f};
        addPaneHit(resetHit, ACT_SET_RESET_APPEARANCE, 0);
        label(ctx, T(L"Reset appearance"), resetHit, 11.5f,
              resetHit.Contains(ui->mx / ui->dpi, ui->my / ui->dpi) ? kText : kDim);
        y += 34.f;
    } else if (ui->settingsCat == 1) {
        static const wchar_t *tierNames[3] = {T(L"Off"), T(L"Standard"), T(L"Strict")};
        static const wchar_t *tierSubs[3] = {T(L"Block nothing"), T(L"Common ads"), T(L"Ads and trackers")};
        beginGroup(nullptr);
        drawSegButtons(3, tierNames, tierSubs, ui->settingsState.adblockLevel, ACT_SET_ADBLOCK, 46.f);
        y += 8.f;

        drawRowToggle(T(L"Hide ad gaps"), T(L"Remove the empty boxes that blocked ads leave"),
                      ui->settingsState.cosmeticFilter, ACT_SET_COSMETIC);
        drawRowToggle(T(L"Block unwanted redirects"), T(L"Stop pages from sending you elsewhere without a click"),
                      ui->settingsState.blockRedirects, ACT_SET_REDIRECTS);
        drawRowToggle(T(L"Click-to-play videos"), T(L"Load embedded players only when you press play"),
                      ui->settingsState.clickToPlay, ACT_SET_CLICK_TO_PLAY, false);
        endGroup();

        beginGroup(T(L"Sites where ads are allowed"));
        if (ui->settingsState.allowlist.empty()) {
            label(ctx, T(L"None. Blocking is on everywhere."), {px0, y, pw, 28.f}, 12.f,
                  kDim);
            y += 34.f;
        } else {
            float cx = px0, cy = y;
            for (int i = 0; i < int(ui->settingsState.allowlist.size()); i++) {
                const auto &dom = ui->settingsState.allowlist[i];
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
    } else if (ui->settingsCat == 2) {
        beginGroup(nullptr);
        drawSliderRow(SLIDER_HIBERNATE, T(L"Hibernate after minimizing"),
                      ui->settingsState.hibernateSecs == 0 ? T(L"Manual only")
                                                       : hibernateLabel(ui->settingsState.hibernateSecs));
        const wchar_t *steps[7] = {T(L"Off"), L"10s", L"15s", L"30s", L"1m", L"2m", L"5m"};
        int at = secsToHibernateStep(ui->settingsState.hibernateSecs);
        for (int i = 0; i < 7; i++) { // each label sits under its stop
            float cx = px0 + 6.f + float(i) / 6.f * (pw - 12.f);
            label(ctx, steps[i], {std::clamp(cx - 20.f, px0 - 8.f, px0 + pw - 32.f), y - 4.f, 40.f, 16.f}, 10.5f,
                  i == at ? kText : kDim, i == at, true);
        }
        y += 20.f;

        drawSliderRow(SLIDER_RAM_TARGET, T(L"RAM target for hibernating"),
                      ui->settingsState.ramTargetMb == 0 ? T(L"Always hibernate")
                                                         : ramTargetLabel(ui->settingsState.ramTargetMb));
        const wchar_t *ramSteps[7] = {T(L"Off"), L"400", L"600", L"900", L"1.2G", L"1.6G", L"2G"};
        int ramAt = mbToRamTargetStep(ui->settingsState.ramTargetMb);
        for (int i = 0; i < 7; i++) {
            float cx = px0 + 6.f + float(i) / 6.f * (pw - 12.f);
            label(ctx, ramSteps[i], {std::clamp(cx - 20.f, px0 - 8.f, px0 + pw - 32.f), y - 4.f, 40.f, 16.f}, 10.5f,
                  i == ramAt ? kText : kDim, i == ramAt, true);
        }
        y += 20.f;

        endGroup();

        beginGroup(T(L"Quick resume"));
        drawSliderRow(10, T(L"Recent tabs kept for up to 5 minutes"), std::to_wstring(ui->settingsState.keepTabs));
        endGroup();

        drawRowToggle(T(L"YouTube light mode"), T(L"Hide comments and recommendations until you ask to see them"),
                      ui->settingsState.youtubeLight, ACT_YOUTUBE_LIGHT, false);
        endGroup();

        beginGroup(T(L"Right now"));
        SetTimer(ui->win, TIMER_STATS, 1200, nullptr);
        int sleeping = 0, protectedTabs = 0;
        for (const auto &k : ui->kept) {
            sleeping += k.suspended;
            protectedTabs += k.audible() || k.hold != HOLD_NONE;
        }
        struct Stat { const wchar_t *name; wstring value; };
        Stat stats[] = {
            {T(L"Private memory"), std::to_wstring(privateBytes() >> 20) + L" MiB"},
            {T(L"Background tabs"), std::to_wstring(ui->kept.size())},
            {T(L"Suspended tabs"), std::to_wstring(sleeping)},
            {T(L"Protected"), std::to_wstring(protectedTabs)},
        };
        const int cols = pw >= 600.f ? 4 : 2;
        const float cell = (pw + 8.f) / cols;
        for (int i = 0; i < 4; ++i) {
            RectF r{px0 + (i % cols)*cell, y + (i / cols)*80.f, cell - 8.f, 72.f};
            box(ctx, r, 12.f, 0x10ffffff, 0x18ffffff);
            label(ctx, stats[i].name, {r.X + 12.f, r.Y + 10.f, r.Width - 20.f, 16.f}, 11.f, kSub);
            label(ctx, stats[i].value, {r.X + 12.f, r.Y + 29.f, r.Width - 20.f, 30.f}, 19.f,
                  i ? kText : activeAccentColor(), true);
        }
        y += 80.f * (4 / cols) + 6.f;
        RectF hBtn{px0, y, pw, 38.f};
        addPaneHit(hBtn, ACT_RELEASE_IDLE, 0);
        box(ctx, hBtn, 9.f, scaleAlpha(activeAccentColor(), hBtn.Contains(ui->mx / ui->dpi, ui->my / ui->dpi) ? .26f : .14f),
            scaleAlpha(activeAccentColor(), .32f));
        label(ctx, T(L"Release idle tabs"), hBtn, 12.2f, kText, true, true);
        y += 48.f;
        label(ctx, T(L"Audio, drafts and file selections are kept."), {px0, y, pw, 18.f}, 11.f, kSub);
        y += 26.f;
        endGroup();
    } else if (ui->settingsCat == 3) {
        beginGroup(T(L"Search engine"));
        drawSegButtons(4, engNames, nullptr, ui->settingsState.searchEngine, ACT_SET_ENGINE, 32.f);

        y -= 8.f;
        endGroup();

        beginGroup(T(L"Move your tabs"));
        float bgap = 10.f, bw = (pw - bgap) * 0.5f;
        RectF expBtn{px0, y, bw, 36.f}, impBtn{px0 + bw + bgap, y, bw, 36.f};
        addPaneHit(expBtn, ACT_SET_EXPORT, 0);
        addPaneHit(impBtn, ACT_SET_IMPORT, 0);
        box(ctx, expBtn, 9.f, expBtn.Contains(ui->mx / ui->dpi, ui->my / ui->dpi) ? 0x18ffffff : 0x0effffff);
        box(ctx, impBtn, 9.f, impBtn.Contains(ui->mx / ui->dpi, ui->my / ui->dpi) ? 0x18ffffff : 0x0effffff);
        label(ctx, T(L"Export…"), expBtn, 12.f, kText, true, true);
        label(ctx, T(L"Import…"), impBtn, 12.f, kText, true, true);
        y += 46.f;
        bool lanOn = lan::isRunning();
        drawRowToggle(T(L"Wi-Fi sync"), T(L"Share tabs with GL-browser on your phone over this network"), lanOn,
                      ACT_SET_LAN_TOGGLE, false);
        if (lanOn) {
            y += 6.f;
            label(ctx, lan::url(), {px0, y, pw - 74.f, 26.f}, 11.f, kSub, false, false, 3);
            RectF copyBtn{px0 + pw - 66.f, y, 66.f, 26.f};
            addPaneHit(copyBtn, ACT_SET_LAN_COPY, 0);
            box(ctx, copyBtn, 7.f, 0x16ffffff);
            label(ctx, T(L"Copy"), copyBtn, 11.f, kText, true, true);
            y += 32.f;
        }
        endGroup();
    } else if (ui->settingsCat == 4) {
        beginGroup(nullptr);
        struct ShortcutRow {
            const wchar_t *desc;
            const wchar_t *keys;
        };
        static const ShortcutRow sc[] = {
            {T(L"New tab"), L"Ctrl T"},
            {T(L"New window"), L"Ctrl N"},
            {T(L"Close tab"), L"Ctrl W"},
            {T(L"Next tab"), L"Ctrl Tab"},
            {T(L"Edit address"), L"Ctrl L"},
            {T(L"Find on page"), L"Ctrl F"},
            {T(L"History"), L"Ctrl Y"},
            {T(L"Hide the sidebar"), L"Ctrl S"},
            {T(L"Page zoom"), L"Ctrl + − 0"},
            {T(L"Reopen closed tab"), L"Ctrl Shift T"},
            {T(L"Sleep or wake tab"), L"Ctrl H"},
            {T(L"Add favorite"), L"Ctrl D"},
            {T(L"Switch Space"), L"Ctrl 1–9"},
            {T(L"Back / forward"), L"Alt ← →"},
            {T(L"Reload"), L"F5"},
            {T(L"Print page"), L"Ctrl P"},
            {T(L"Settings"), L"Ctrl ,"},
            {T(L"Search actions"), L"Ctrl Shift P"},
            {T(L"Open link in Glance"), T(L"Shift Click")},
            {T(L"Move tab"), T(L"Drag")},
            {T(L"Space menu"), T(L"Right-click")},
            {T(L"Tab menu"), T(L"Right-click")},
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
        box(ctx, {px0 - 16.f, paneTop, fullW + 32.f, paneH}, 0.f, scaleAlpha(surface(), hidden));

    const float needed = std::max({330.f, y - yStart + 66.f, columnH + 66.f});
    const float limit = std::max(0.f, needed - m.Height);
    if (std::abs(limit - ui->settingsLimit) > 0.5f) {
        ui->animDirty = true;
        kickAnim();
    }
    ui->settingsLimit = limit;
    ui->settingsOffset = std::clamp(ui->settingsOffset, 0.f, ui->settingsLimit);
    ui->settingsScrollTarget = std::clamp(ui->settingsScrollTarget, 0.f, ui->settingsLimit);
    if (ui->kbFocus.action) {
        for (const auto &c : ui->controls) {
            if (c.action == ui->kbFocus.action && c.index == ui->kbFocus.index) {
                bool inPane = c.action != ACT_SET_CAT && c.action != ACT_SET_CLOSE &&
                              !(wide && c.action == ACT_SET_CORNER_NODE);
                if (!inPane)
                    ctx->PopAxisAlignedClip();
                box(ctx, {c.rect.X - 3.f, c.rect.Y - 3.f, c.rect.Width + 6.f, c.rect.Height + 6.f}, 9.f, 0, 0xffffffff);
                if (!inPane)
                    ctx->PushAxisAlignedClip(full.toD2D(), D2D1_ANTIALIAS_MODE_ALIASED);
                break;
            }
        }
    }
    ctx->PopAxisAlignedClip();
    drawOverlayScrollbar(ctx, full.GetRight() - 5.f, paneTop, paneBot, ui->settingsOffset, ui->settingsLimit,
                         ui->settingsScrollBarAlpha, 2.5f, false);
}
