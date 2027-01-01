#pragma once
#include "settings_ui.hpp"

// The assistant is part of the native chrome. Only the six suggested sites are
// staged locally, so going back and changing the selection is lossless.
namespace welcome {
constexpr int Next = 310, Back = 311, Finish = 312, Favorite = 313;
constexpr DWORD lilac = 0xffd0c3ff, ink = 0xff1a152d, secondary = 0xffbfbccf;
static bool active = false;
static int page = 0, focus = -1;
static U excluded = 0;
static double started = 0, leaving = 0;
static float scroll = 0.f, limit = 0.f;
static vector<Page> suggestions;
static float smooth(float x) {
    x = std::clamp(x, 0.f, 1.f);
    return x * x * (3.f - 2.f * x);
}
static float age() { return effectiveAnim() ? float(nowSec() - started) : 2.f; }

static wstring addressHint() {
    if (active && page >= 2)
        return wstring(T(L"Search with ")) + engNames[ui->settingsState.searchEngine];
    return T(L"Search or enter address");
}

static void previewFavorites() {
    ui->favs.clear();
    for (size_t i = 0; i < suggestions.size(); ++i)
        if (!(excluded & (U(1) << i)))
            ui->favs.push_back(suggestions[i]);
}

static bool tick(double now) {
    if (!active)
        return false;
    if (leaving && (!effectiveAnim() || now - leaving >= .22)) {
        leaving = 0;
        active = false;
        ui->selectedCornerIdx = -1;
        enqueue(Event(52, excluded));
        return true;
    }
    return leaving || age() < 1.65f;
}

static void navigate(int action, int index) {
    if (leaving)
        return;
    if (action == Favorite) {
        excluded ^= U(1) << index;
        previewFavorites();
    } else if (action == Finish || (action == Next && page == 3)) {
        leaving = nowSec();
        tick(leaving);
    } else {
        page = std::clamp(page + (action == Back ? -1 : 1), 0, 3);
        scroll = limit = 0.f;
        focus = ui->selectedCornerIdx = -1;
    }
    redraw();
    kickAnim();
}

static void glow(ID2D1DeviceContext *ctx, float x, float y, float radius, DWORD color) {
    D2D1_GRADIENT_STOP stops[] = {{0.f, colorFromARGB(color)}, {1.f, colorFromARGB(color & 0xffffff)}};
    ComPtr<ID2D1GradientStopCollection> gradient;
    ComPtr<ID2D1RadialGradientBrush> brush;
    if (SUCCEEDED(ctx->CreateGradientStopCollection(stops, 2, &gradient)) &&
        SUCCEEDED(ctx->CreateRadialGradientBrush(
            D2D1::RadialGradientBrushProperties({x, y}, {0, 0}, radius, radius), gradient.Get(), &brush)))
        ctx->FillEllipse(D2D1::Ellipse({x, y}, radius, radius), brush.Get());
}

// Trace the two strokes of the launcher mark, then carry it into the header.
static void logo(ID2D1DeviceContext *ctx, float x, float y, float r, float time) {
    constexpr float pi = 3.14159265f;
    const float sweep = smooth(time / .70f);
    const float meridian = smooth((time - .25f) / .49f);
    if (!ui->gpu.d2dFactory || !ui->gpu.solid || sweep <= 0.f)
        return;
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> pen;
    if (FAILED(ui->gpu.d2dFactory->CreatePathGeometry(&path)) || FAILED(path->Open(&pen)))
        return;
    auto arc = [&](float angle, float length, float rx) {
        for (int i = 0; i <= 80; ++i) {
            float a = angle - length * float(i) / 80.f;
            D2D1_POINT_2F p{x + rx * cosf(a), y + r * sinf(a)};
            if (!i)
                pen->BeginFigure(p, D2D1_FIGURE_BEGIN_HOLLOW);
            else
                pen->AddLine(p);
        }
    };
    float length = sweep * (1.75f * pi + 1.f);
    arc(-.25f * pi, std::min(length, 1.75f * pi), r);
    if (length > 1.75f * pi)
        pen->AddLine({x + r * (1.f - (length - 1.75f * pi)), y});
    pen->EndFigure(D2D1_FIGURE_END_OPEN);
    if (meridian > 0) {
        arc(-.5f * pi, meridian * pi, .42f * r);
        pen->EndFigure(D2D1_FIGURE_END_OPEN);
    }
    if (FAILED(pen->Close()))
        return;
    auto *brush = ui->gpu.verticalGradient(0xfff6f1ff, 0, 0xffbba6ff, .5f);
    if (brush) {
        brush->SetStartPoint({x - r, y - r});
        brush->SetEndPoint({x + r, y + r});
        ctx->DrawGeometry(path.Get(), brush, r * 8.f / 29.f, ui->gpu.roundStroke.Get());
    }
}

static float hoverAmount(RectF r, int a, int i = 0) {
    ui->hits.push_back({r, a, i});
    return glide(Ease::RowHover, 0x700000 + U(a) * 16 + U(i), r.Contains(ui->mx / ui->dpi, ui->my / ui->dpi) ? 1.f : 0.f);
}
static void check(ID2D1DeviceContext *ctx, float x, float y, bool on) {
    dot(ctx, x, y, 9.f, on ? lilac : 0x18ffffff);
    if (!on) {
        ring(ctx, x, y, 8.5f, 0x45ffffff, 1.f);
        return;
    }
    line(ctx, x - 3.5f, y, x - 1.f, y + 2.5f, ink, 1.65f);
    line(ctx, x - 1.f, y + 2.5f, x + 3.8f, y - 2.5f, ink, 1.65f);
}
static void tile(ID2D1DeviceContext *ctx, RectF r, int action, int i, bool on) {
    float hot = hoverAmount(r, action, i);
    float selected = glide(Ease::Group, 0x600000 + U(action) * 16 + U(i), on ? 1.f : 0.f);
    box(ctx, r, 16.f, lerpColor(0x0affffff, 0x24b09aff, selected),
        lerpColor(0x20ffffff, 0xffc7b5ff, selected));
    box(ctx, r, 16.f, scaleAlpha(0x0fffffff, hot), scaleAlpha(0x55ffffff, hot));
}
static void layouts(ID2D1DeviceContext *ctx, RectF area) {
    const wchar_t *names[] = {T(L"Left"), T(L"Right"), T(L"Top")};
    float w = (area.Width - 24.f) / 3.f;
    for (int i = 0; i < 3; ++i) {
        bool on = ui->settingsState.tabLayout == i;
        RectF r{area.X + (w + 12.f) * i, area.Y, w, 156.f};
        tile(ctx, r, ACT_SET_TAB_LAYOUT, i, on);
        float x = r.X + 14, y = r.Y + 16, sw = w - 28;
        box(ctx, {x, y, sw, 85}, 9, 0xff171622, 0x36ffffff);
        float bar = i == 2 ? 0.f : sw * .26f;
        RectF web{x + 5 + (i == 0 ? bar : 0), y + (i == 2 ? 24.f : 5.f), sw - bar - 10, i == 2 ? 56.f : 75.f};
        drawCornerGradientPreview(ctx, web, 6, {0x302a5c, 0x685699, 0x373660, 0x9b85cd}, 76, on ? 1.f : .53f);
        for (int j = 0; j < 3; ++j) {
            RectF tab = i == 2 ? RectF{x + 6 + j * (sw - 12) / 3, y + 7, (sw - 22) / 3, 10}
                               : RectF{x + 6 + (i == 1 ? sw - bar - 5 : 0), y + 9 + 15.f * j, bar - 7, 10};
            box(ctx, tab, 3, j ? 0x2affffff : lilac);
        }
        check(ctx, r.X + 23, r.Y + 126, on);
        label(ctx, names[i], {r.X + 41, r.Y + 107, w - 44, 38}, 13.5f, white, true);
    }
}

static void engines(ID2D1DeviceContext *ctx, RectF area) {
    float w = (area.Width - 12) * .5f;
    for (int i = 0; i < 4; i++) {
        RectF r{area.X + (i % 2) * (w + 12), area.Y + (i / 2) * 83, w, 71};
        bool on = ui->settingsState.searchEngine == i;
        tile(ctx, r, ACT_SET_ENGINE, i, on);
        dot(ctx, r.X + 32, r.Y + 35, 17, 0x16ffffff);
        searchEngineIcon(ctx, i, r.X + 32, r.Y + 35, 22);
        label(ctx, engNames[i], {r.X + 60, r.Y, w - 100, 70}, 14.f, white, true);
        check(ctx, r.GetRight() - 24, r.Y + 35, on);
    }
}
static void favorites(ID2D1DeviceContext *ctx, RectF area) {
    float w = (area.Width - 20) / 3;
    for (int i = 0; i < int(suggestions.size()); i++) {
        RectF r{area.X + (i % 3) * (w + 10), area.Y + (i / 3) * 82, w, 72};
        bool on = !(excluded & (U(1) << i));
        tile(ctx, r, Favorite, i, on);
        brand(ctx, suggestions[i].host, r.X + 26, r.Y + 36, 23);
        label(ctx, suggestions[i].name, {r.X + 45, r.Y, w - 78, 72}, w < 150 ? 12.f : 13.5f,
              on ? white : secondary, true);
        check(ctx, r.GetRight() - 20, r.Y + 36, on);
    }
}

static float appearance(ID2D1DeviceContext *ctx, RectF area, RectF clip) {
    bool wide = area.Width >= 540;
    float w = wide ? area.Width * .46f : area.Width;
    float designW = wide ? area.Width - w - 32 : w;
    float designerH = 3 + colorDesigner(ctx, area.X, area.Y + 3, designW, wide ? 148.f : 134.f, wide, clip);
    float x = area.GetRight() - w, y = area.Y + (wide ? 0 : designerH + 20);
    RectF trans{x, y, w, 34};
    hoverAmount(trans, ACT_SET_TRANSPARENCY);
    label(ctx, T(L"Window transparency"), trans, 14, white, true);
    drawToggleSwitch(ctx, {x + w - 40, y + 7, 40, 21}, ui->settingsState.transparency, ACT_SET_TRANSPARENCY);
    y += 46;
    box(ctx, {x, y, w, 38}, 11, 0x50000000);
    for (int i = 0; i < 2; ++i) {
        RectF r{x + 3 + i * w * .5f, y + 3, w * .5f - 6, 32};
        bool on = ui->settingsState.bgMode == i;
        float hot = hoverAmount(r, ACT_SET_BG_MODE, i);
        box(ctx, r, 9, on ? 0x32d4caff : scaleAlpha(0x10ffffff, hot));
        label(ctx, i ? T(L"Colors") : T(L"Transparent"), r, 13, on ? white : secondary, on, true);
    }
    y += 57;
    for (int i : {4, 0, 5, 6}) {
        if (i == 4 && !ui->settingsState.bgMode)
            continue;
        auto &def = kSliders[i];
        int value = sliderValue(i);
        label(ctx, T(def.name), {x, y, w - 60, 18}, 12.5f, secondary);
        label(ctx, std::to_wstring(value) + L"%", {x + w - 60, y, 60, 18}, 12.5f, lilac, true, false, 0,
              false, true);
        RectF slider{x + 5, y + 20, w - 10, 23};
        ui->settingsSliderRects[i] = slider;
        drawSlider(ctx, slider, float(value - def.lo) / (def.hi - def.lo), i);
        ui->hits.push_back({{x, y + 18, w, 29}, ACT_SET_SLIDER, i});
        y += 56;
    }
    return std::max(y - area.Y, designerH);
}

static void paint(ID2D1DeviceContext *ctx, RectF card) {
    if (ui->width < 100 || ui->height < 100)
        return;
    ui->hits.erase(
        std::remove_if(ui->hits.begin(), ui->hits.end(), [](const Hit &h) { return h.action < 50 || h.action > 52; }),
        ui->hits.end());
    size_t start = ui->hits.size();
    float t = age(), reveal = smooth((t - .86f) / .56f);
    float opacity = leaving ? 1.f - smooth(float(nowSec() - leaving) / .22f) : reveal;
    RectF window{0, 0, ui->width, ui->height};
    if (reveal < 1.f) {
        box(ctx, window, 0, scaleAlpha(0xff100f19, 1.f - reveal));
        glow(ctx, ui->width * .5f, ui->height * .5f, 370, scaleAlpha(0x535e49b1, 1.f - reveal));
    }
    // Soft light behind the first panel recedes when the live color editor opens.
    float light = glide(Ease::Page, 505, page == 0 ? 1.f : 0.f) * opacity;
    if (light > .002f) {
        glow(ctx, ui->width * .38f, ui->height * .18f, ui->height * .72f, scaleAlpha(0x66493796, light));
        glow(ctx, ui->width * .89f, ui->height * .82f, ui->height * .67f, scaleAlpha(0x5848378e, light));
        glow(ctx, ui->width * .84f, ui->height * .14f, ui->height * .48f, scaleAlpha(0x2933a6c9, light));
    }
    float desiredW = page == 1 ? 740.f : 644.f;
    float desiredH = page == 1 ? 664.f : 408.f;
    float w = std::min(ui->width - 32, glide(Ease::Page, 501, desiredW));
    float h = std::min(ui->height - 48, glide(Ease::Page, 502, desiredH));
    float cx =
        glide(Ease::Page, 503, std::clamp(card.X + card.Width * .5f, w * .5f + 16, ui->width - w * .5f - 16));
    float cy = std::clamp(card.Y + card.Height * .5f, h * .5f + 24, ui->height - h * .5f - 24);
    cx = std::clamp(cx, w * .5f + 16, ui->width - w * .5f - 16);
    RectF panel{cx - w * .5f, cy - h * .5f, w, h};
    float pad = w < 540 ? 20.f : 34.f;
    float x = panel.X + pad, right = panel.GetRight() - pad, y = panel.Y, inner = right - x;
    if (opacity > 0) {
        Fade cardFade(ctx, panel, opacity, 18);
        for (int j = 1; j <= 12; j++) {
            float d = 1.6f * j;
            box(ctx, {panel.X - d, panel.Y + 7 - d, panel.Width + 2 * d, panel.Height + 2 * d}, 26 + d,
                0x06000000);
        }
        boxGradV(ctx, panel, 26, 0xfa272537, 0xfd17161f);
        box(ctx, panel, 26, 0, 0x44e7ddff);
        label(ctx, L"GL-browser", {x + 34, y + 19, 145, 30}, 14,
              scaleAlpha(white, smooth((t - 1.25f) / .23f)), true);
        if (page < 3) {
            RectF skip{right - 80, y + 16, 80, 36};
            float hot = hoverAmount(skip, Finish);
            label(ctx, T(L"Skip"), skip, 13, lerpColor(secondary, white, hot), false, false, 0, false, true);
        }
        float step = glide(Ease::Page, 504, float(page));
        for (int i = 0; i < 4; i++) {
            float f = std::max(0.f, 1.f - std::abs(i - step));
            box(ctx, {cx - 57 + i * 30, y + 32, 24, 4}, 2,
                lerpColor(i < step ? 0x72d0c3ff : 0x26ffffff, lilac, f));
        }
        const wchar_t *title[] = {T(L"Where do you like your tabs?"), T(L"Make it yours"),
                                  T(L"Choose a search engine"), T(L"Your favorites")};
        const wchar_t *hint[] = {T(L"Pick a position and watch the window change."),
                                 T(L"Try a palette or drag the points to blend your own colors."),
                                 T(L"GL will use it when you search from the address bar."),
                                 T(L"Uncheck the shortcuts you don't need.")};
        float content = glide(Ease::Page, 510 + page, 1.f, 0.f) * smooth((t - 1.20f) / .32f);
        bool shortPanel = h < 384;
        float top = y + (shortPanel ? 106 : 148), bottom = panel.GetBottom() - (shortPanel ? 66 : 82);
        RectF clip{x - 5, top - 5, inner + 10, bottom - top + 10};
        {
            Fade change(ctx, panel, content, 12);
            label(ctx, title[page], {x, y + (shortPanel ? 51 : 65), inner, 40}, shortPanel ? 22.f : 27.f,
                  white, true);
            if (!shortPanel)
                label(ctx, hint[page], {x, y + 105, inner, 24}, 14, secondary);
            ctx->PushAxisAlignedClip(clip.toD2D(), D2D1_ANTIALIAS_MODE_ALIASED);
            size_t first = ui->hits.size();
            float offset = glide(Ease::Page, 530 + page, scroll);
            RectF area{x, top - offset, inner, bottom - top};
            float used = 156;
            if (page == 0)
                layouts(ctx, area);
            if (page == 1)
                used = appearance(ctx, area, clip);
            if (page == 2)
                engines(ctx, area);
            if (page == 3)
                favorites(ctx, area);
            for (size_t j = first; j < ui->hits.size(); j++)
                ui->hits[j].rect.Intersect(clip);
            ctx->PopAxisAlignedClip();
            limit = std::max(0.f, used - area.Height);
            scroll = std::min(scroll, limit);
            if (limit > 0) {
                float thumb = clip.Height * area.Height / used;
                box(ctx, {right + 10, clip.Y + (clip.Height - thumb) * offset / limit, 3, thumb}, 2,
                    0x70ffffff);
            }
        }
        float fy = panel.GetBottom() - (shortPanel ? 54.f : 68.f);
        if (page) {
            RectF back{x, fy, 92, 42};
            float hot = hoverAmount(back, Back);
            glyph(ctx, L"\uE72B", x + 10, fy + 21, 13, secondary);
            label(ctx, T(L"Back"), {x + 26, fy, 66, 42}, 14, lerpColor(secondary, white, hot), true);
        }
        RectF next{right - 152, fy, 152, 42};
        float hot = hoverAmount(next, Next);
        boxGradV(ctx, next, 14, lerpColor(0xffded5ff, white, hot), lerpColor(0xffbda9fc, 0xffd0c1ff, hot));
        label(ctx, page == 3 ? T(L"Start browsing") : T(L"Continue"), {next.X + 4, fy, 119, 42}, 14, ink,
              true, true);
        glyph(ctx, L"\uE72A", right - 24 + hot * 3, fy + 21, 13, ink);
        if (focus >= int(start) && focus < int(ui->hits.size())) {
            auto r = ui->hits[focus].rect;
            box(ctx, {r.X - 3, r.Y - 3, r.Width + 6, r.Height + 6}, 10, 0, white);
        }
    }
    if (opacity < .65f || t < 1.38f || leaving)
        ui->hits.resize(start);
    float flight = smooth((t - .82f) / .52f);
    if (!leaving || opacity > .01f) {
        float r = 43.f + 4.f * smooth(t / .65f) - 37.f * flight;
        float lx = ui->width * .5f + (x + 11 - ui->width * .5f) * flight,
              ly = ui->height * .5f + (y + 34 - ui->height * .5f) * flight;
        Fade exit(ctx, {lx - 60, ly - 60, 120, 120}, leaving ? opacity : 1.f, 18);
        logo(ctx, lx, ly, r, t);
    }
}
} // namespace welcome
