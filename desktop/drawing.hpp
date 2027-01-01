#pragma once
#include "favicon_cache.hpp"

constexpr DWORD white = 0xfff6f5fa, soft = 0xffdddbe6, muted = 0xffc3c1cf, dim = 0xffa8a6b6;

static void resetModalShadow() { ui->gpu.resetModalShadow(); }
static void releaseDrawCache() {
    ui->gpu.formats.clear();
    ui->gpu.resetModalShadow();
}

static DWORD lerpColor(DWORD a, DWORD b, float t) {
    t = std::clamp(t, 0.f, 1.f);
    auto mix = [&](int shift) -> DWORD {
        float ca = float((a >> shift) & 0xff);
        float cb = float((b >> shift) & 0xff);
        return DWORD(std::clamp(int(std::round(ca + (cb - ca) * t)), 0, 255)) << shift;
    };
    return mix(24) | mix(16) | mix(8) | mix(0);
}
static DWORD scaleAlpha(DWORD c, float k) {
    DWORD a = DWORD(std::clamp(int(std::round(float((c >> 24) & 0xff) * k)), 0, 255));
    return (a << 24) | (c & 0x00ffffff);
}
static DWORD premultiplyARGB(DWORD rgb, float alpha) {
    alpha = std::clamp(alpha, 0.f, 1.f);
    DWORD a = DWORD(std::clamp(int(std::round(alpha * 255.f)), 0, 255));
    DWORD r = DWORD(std::clamp(int(std::round(float((rgb >> 16) & 0xff) * alpha)), 0, 255));
    DWORD g = DWORD(std::clamp(int(std::round(float((rgb >> 8) & 0xff) * alpha)), 0, 255));
    DWORD b = DWORD(std::clamp(int(std::round(float(rgb & 0xff) * alpha)), 0, 255));
    return (a << 24) | (r << 16) | (g << 8) | b;
}
// Scales translucent colours with the Opacity setting. 68 leaves them unchanged.
static DWORD glassScaled(DWORD c, float extra = 1.f) {
    float k = (float(std::clamp(ui->settingsState.glassOpacity, 25, 95)) / 68.f) * extra;
    return scaleAlpha(c, k);
}
static void drawCheckerboard(ID2D1DeviceContext *ctx, RectF r, float rad) {
    auto *br = r.Width > 0.f && r.Height > 0.f ? ui->gpu.ensureCheckerBrush() : nullptr;
    if (!br)
        return;
    rad = std::min({rad, r.Width * 0.5f, r.Height * 0.5f});
    br->SetTransform(D2D1::Matrix3x2F::Scale(6.f, 6.f) * D2D1::Matrix3x2F::Translation(r.X, r.Y));
    ctx->FillRoundedRectangle(D2D1::RoundedRect(r.toD2D(), rad, rad), br);
}

static void box(ID2D1DeviceContext *ctx, RectF r, float radius, DWORD fill, DWORD edge = 0) {
    if (r.Width <= 0.f || r.Height <= 0.f || !ui->gpu.solid)
        return;
    float rad = std::min({radius, r.Width * 0.5f, r.Height * 0.5f});
    D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(r.toD2D(), rad, rad);
    if (fill & 0xff000000) {
        ui->gpu.solid->SetColor(colorFromARGB(fill));
        ctx->FillRoundedRectangle(rr, ui->gpu.solid.Get());
    }
    if (edge & 0xff000000) {
        ui->gpu.solid->SetColor(colorFromARGB(edge));
        ctx->DrawRoundedRectangle(rr, ui->gpu.solid.Get(), 1.f);
    }
}
static void boxGradV(ID2D1DeviceContext *ctx, RectF r, float radius, DWORD cTop, DWORD cBot,
                     DWORD cMid = 0, float midPos = 0.5f) {
    if (r.Width <= 0.f || r.Height <= 0.f || !ctx)
        return;
    auto *brush = ui->gpu.verticalGradient(cTop, cMid, cBot, std::clamp(midPos, 0.01f, 0.99f));
    if (!brush)
        return;
    brush->SetStartPoint({r.X, r.Y});
    brush->SetEndPoint({r.X, r.GetBottom()});
    if (radius > 0.1f) {
        float rad = std::min({radius, r.Width * 0.5f, r.Height * 0.5f});
        ctx->FillRoundedRectangle(D2D1::RoundedRect(r.toD2D(), rad, rad), brush);
    } else {
        ctx->FillRectangle(r.toD2D(), brush);
    }
}
static void topSheen(ID2D1DeviceContext *ctx, RectF r, float radius, DWORD c = 0x1cffffff) {
    if (r.Width <= radius * 1.5f || !(c & 0xff000000) || !ui->gpu.solid)
        return;
    float inset = std::min(radius * 0.72f, r.Width * 0.18f);
    ui->gpu.solid->SetColor(colorFromARGB(c));
    ctx->DrawLine(D2D1::Point2F(r.X + inset, r.Y + 0.75f),
                  D2D1::Point2F(r.GetRight() - inset, r.Y + 0.75f), ui->gpu.solid.Get(), 1.f,
                  ui->gpu.roundStroke.Get());
}
// The bitmap may be taller than the modal: its top and bottom halves meet in the middle.
static void drawCachedModalShadow(ID2D1DeviceContext *ctx, RectF m) {
    if (!ui->gpu.shadowBmp)
        return;
    constexpr float pad = 28.f;
    const auto size = ui->gpu.shadowBmp->GetSize();
    const float left = m.X - pad, right = m.GetRight() + pad, half = m.Height * 0.5f + pad, mid = m.Y + m.Height * 0.5f;
    ctx->DrawBitmap(ui->gpu.shadowBmp.Get(), D2D1::RectF(left, m.Y - pad, right, mid), 1.f,
                    D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, D2D1::RectF(0.f, 0.f, size.width, half * 0.25f));
    ctx->DrawBitmap(ui->gpu.shadowBmp.Get(), D2D1::RectF(left, mid, right, m.GetBottom() + pad), 1.f,
                    D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,
                    D2D1::RectF(0.f, size.height - half * 0.25f, size.width, size.height));
}
// Fades, slides and gently grows everything drawn during its lifetime. Costs nothing once `p` reaches 1.
struct Fade {
    ID2D1DeviceContext *ctx;
    bool on;
    D2D1_MATRIX_3X2_F outer{};
    Fade(ID2D1DeviceContext *c, const RectF &r, float p, float dy) : ctx(c), on(p < 0.995f) {
        if (!on)
            return;
        p = std::clamp(p, 0.f, 1.f);
        float rest = (1.f - p) * (1.f - p), k = 1.f - 0.035f * rest;
        ctx->GetTransform(&outer);
        ctx->SetTransform(D2D1::Matrix3x2F::Scale(k, k, {r.X + r.Width * 0.5f, r.Y + r.Height * 0.5f}) *
                          D2D1::Matrix3x2F::Translation(0.f, dy * rest) *
                          *D2D1::Matrix3x2F::ReinterpretBaseType(&outer));
        ctx->PushLayer(D2D1::LayerParameters1(D2D1::RectF(r.X - 32.f, r.Y - 32.f, r.GetRight() + 32.f, r.GetBottom() + 40.f),
                                              nullptr, D2D1_ANTIALIAS_MODE_ALIASED, D2D1::Matrix3x2F::Identity(), p),
                       nullptr);
    }
    ~Fade() {
        if (!on)
            return;
        ctx->PopLayer();
        ctx->SetTransform(outer);
    }
    Fade(const Fade &) = delete;
};
// Keep controls neutral. Workspace colors belong to the backdrop and active states.
static DWORD surface(float depth = .5f, float opacity = 1.f) {
    return scaleAlpha(lerpColor(0xff343436, 0xff262628, depth), opacity);
}
static float paletteBrightness() {
    float brightest = 0.f;
    for (DWORD rgb : ui->settingsState.bgColors) {
        const float luma = .2126f * ((rgb >> 16) & 255) + .7152f * ((rgb >> 8) & 255) + .0722f * (rgb & 255);
        brightest = std::max(brightest, luma);
    }
    return brightest / 255.f;
}
static float overlayOpacity() {
    if (!isTransparentEnabled())
        return 1.f;
    // The workspace already has a contrast scrim. Only add a thin neutral layer.
    const float amount = .01f * ui->settingsState.overlayTransparency;
    const float bright = ui->settingsState.bgMode ? paletteBrightness() : 0.f;
    return 1.f - amount * (.96f - .16f * bright * bright);
}
static DWORD overlayEdge() {
    return scaleAlpha(0xffffffff, .07f + .03f * activeRimAlpha());
}
static void drawFrostedSurface(ID2D1DeviceContext *ctx, RectF r, float rad, int blurSlot,
                               DWORD fallbackBg, DWORD cTop, DWORD cBot,
                               DWORD edgeCol = 0x38ffffff, DWORD sheenCol = 0x24ffffff) {
    if (!ui->gpu.fillBlurredRounded(ctx, blurSlot, r.toD2D(), rad, 1.f, true))
        box(ctx, r, rad, scaleAlpha(fallbackBg, isTransparentEnabled() ? .25f : 1.f));
    boxGradV(ctx, r, rad, cTop, cBot);
    box(ctx, r, rad, 0, edgeCol);
    topSheen(ctx, r, rad, sheenCol);
}
static void drawModalSurface(ID2D1DeviceContext *ctx, const RectF &m, float rad) {
    drawCachedModalShadow(ctx, m);
    // Web content can be pure white behind the blurred dialog.
    const float tint = 1.f - (1.f - overlayOpacity()) * (IsWindowVisible(ui->panel) ? .58f : 1.f);
    drawFrostedSurface(ctx, m, rad, 0, surface(), surface(0.f, tint), surface(.45f, tint),
                       overlayEdge(), 0x08ffffff);
}
static void drawOverlayScrollbar(ID2D1DeviceContext *ctx, float xRight, float top, float bottom,
                                 float off, float lim, float alpha, float thumbW = 2.5f,
                                 bool hovered = false) {
    if (lim <= 0.f || alpha <= 0.01f || bottom <= top + 16.f)
        return;
    float track = bottom - top;
    float len = std::max(24.f, track * track / (lim + track));
    float y = top + (track - len) * std::clamp(off / lim, 0.f, 1.f);
    float w = std::clamp(thumbW, 2.f, 6.f);
    DWORD col = scaleAlpha(hovered ? 0x9cffffff : 0x5cffffff, alpha);
    box(ctx, {xRight - w - 3.f, y, w, len}, w * 0.5f, col);
}

static void dot(ID2D1DeviceContext *ctx, float x, float y, float radius, DWORD color) {
    if (!(color & 0xff000000) || !ui->gpu.solid)
        return;
    ui->gpu.solid->SetColor(colorFromARGB(color));
    ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), radius, radius), ui->gpu.solid.Get());
}
static void ring(ID2D1DeviceContext *ctx, float x, float y, float radius, DWORD color, float stroke = 1.f) {
    if (!(color & 0xff000000) || !ui->gpu.solid)
        return;
    ui->gpu.solid->SetColor(colorFromARGB(color));
    ctx->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), radius, radius), ui->gpu.solid.Get(), stroke);
}
static void line(ID2D1DeviceContext *ctx, float x, float y, float x2, float y2, DWORD color,
                 float size = 1.f) {
    if (!(color & 0xff000000) || !ui->gpu.solid)
        return;
    ui->gpu.solid->SetColor(colorFromARGB(color));
    ctx->DrawLine(D2D1::Point2F(x, y), D2D1::Point2F(x2, y2), ui->gpu.solid.Get(), size, ui->gpu.roundStroke.Get());
}
static void label(ID2D1DeviceContext *ctx, const wstring &s, RectF r, float sz, DWORD c = white,
                  bool bold = false, bool center = false, int familyId = 0, bool wrap = false,
                  bool right = false) {
    if (s.empty() || r.Width <= 0.f || !(c & 0xff000000) || !ui->gpu.solid)
        return;
    auto *fmt = ui->gpu.getFormat(familyId, sz, bold, center, wrap);
    if (!fmt)
        return;
    if (right)
        fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
    ui->gpu.solid->SetColor(colorFromARGB(c));
    ctx->DrawTextW(s.c_str(), UINT32(s.size()), fmt, r.toD2D(), ui->gpu.solid.Get(),
                   D2D1_DRAW_TEXT_OPTIONS_CLIP);
    if (right)
        fmt->SetTextAlignment(center ? DWRITE_TEXT_ALIGNMENT_CENTER : DWRITE_TEXT_ALIGNMENT_LEADING);
}
static void glyph(ID2D1DeviceContext *ctx, const wchar_t *s, float x, float y, float sz = 15.f,
                  DWORD c = white) {
    if (!s || !*s)
        return;
    label(ctx, s, {x - 15.f, y - 15.f, 30.f, 30.f}, sz, c, false, true, 1);
}

static bool hostIs(const wstring &h, const wchar_t *target) {
    if (h == target)
        return true;
    size_t tl = wcslen(target);
    return h.size() > tl && h[h.size() - tl - 1] == L'.' && h.compare(h.size() - tl, tl, target) == 0;
}

static void svgSkip(const char *&p) {
    while (*p == ' ' || *p == ',')
        ++p;
}
static bool svgNum(const char *&p, float &out) {
    char *end = nullptr;
    out = strtof(p, &end);
    const bool ok = end != p;
    p = end;
    return ok;
}
// Arc flags may be glued to the number that follows them.
static bool svgFlag(const char *&p, float &out) {
    svgSkip(p);
    out = float(*p == '1');
    return (*p == '0' || *p == '1') && *p++;
}
// Outline of a 24x24 SVG path centred on the origin. Knows the commands the icons below use.
static ID2D1PathGeometry *svgPath(size_t id, const char *p) {
    return ui->gpu.shape(id, [p](ID2D1GeometrySink *sink) mutable {
        using Point = D2D1_POINT_2F;
        sink->SetFillMode(D2D1_FILL_MODE_WINDING);
        Point at{-12.f, -12.f}, start = at, control = at;
        char cmd = 0, last = 0;
        bool open = false;
        while (true) {
            svgSkip(p);
            if (isalpha(static_cast<unsigned char>(*p)))
                cmd = *p++;
            else if (!*p || !cmd)
                break;
            const bool rel = cmd >= 'a';
            const char c = char(cmd & ~0x20);
            if (c == 'Z') {
                if (open)
                    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                open = false;
                at = start;
                last = c;
                cmd = 0;
                continue;
            }
            const int n = c == 'C' ? 6 : c == 'S' ? 4 : c == 'A' ? 7 : c == 'H' || c == 'V' ? 1 : 2;
            float v[7]{};
            bool ok = true;
            for (int i = 0; ok && i < n; i++) {
                svgSkip(p);
                ok = c == 'A' && (i == 3 || i == 4) ? svgFlag(p, v[i]) : svgNum(p, v[i]);
            }
            if (!ok)
                break;
            const Point base = rel ? at : Point{-12.f, -12.f};
            auto point = [&](int i) { return Point{base.x + v[i], base.y + v[i + 1]}; };
            const Point to = c == 'H'   ? Point{base.x + v[0], at.y}
                             : c == 'V' ? Point{at.x, base.y + v[0]}
                                        : point(n - 2);
            if (c == 'M') {
                if (open)
                    sink->EndFigure(D2D1_FIGURE_END_OPEN);
                sink->BeginFigure(to, D2D1_FIGURE_BEGIN_FILLED);
                open = true;
                start = to;
                cmd = rel ? 'l' : 'L';
            } else if (c == 'C' || c == 'S') {
                const bool smooth = last == 'C' || last == 'S';
                const Point first = c == 'C' ? point(0)
                                    : smooth ? Point{2.f * at.x - control.x, 2.f * at.y - control.y}
                                             : at;
                control = point(n - 4);
                sink->AddBezier({first, control, to});
            } else if (c == 'A') {
                sink->AddArc({to, {v[0], v[1]}, v[2],
                              v[4] > 0.f ? D2D1_SWEEP_DIRECTION_CLOCKWISE : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE,
                              v[3] > 0.f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL});
            } else {
                sink->AddLine(to);
            }
            at = to;
            last = c;
        }
        if (open)
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
    });
}
static void fillPath(ID2D1DeviceContext *ctx, ID2D1Geometry *g, DWORD c) {
    if (!g)
        return;
    ui->gpu.solid->SetColor(colorFromARGB(c));
    ctx->FillGeometry(g, ui->gpu.solid.Get());
}
// Draws in the 24x24 units of an icon centred on (x, y).
struct IconSpace {
    ID2D1DeviceContext *ctx;
    D2D1_MATRIX_3X2_F outer{};
    IconSpace(ID2D1DeviceContext *c, float x, float y, float size) : ctx(c) {
        ctx->GetTransform(&outer);
        ctx->SetTransform(D2D1::Matrix3x2F::Scale(size / 24.f, size / 24.f) * D2D1::Matrix3x2F::Translation(x, y) *
                          *D2D1::Matrix3x2F::ReinterpretBaseType(&outer));
    }
    ~IconSpace() { ctx->SetTransform(outer); }
    IconSpace(const IconSpace &) = delete;
};

static void searchEngineIcon(ID2D1DeviceContext *ctx, int engine, float x, float y, float size = 20.f) {
    if (!ui->gpu.d2dFactory || !ui->gpu.solid)
        return;
    IconSpace icon(ctx, x, y, size);
    if (engine == 0) {
        // Official Google G silhouette masked with the 4 Google brand colors.
        auto *g = svgPath(
            16, "M12.24 10.285V14.4h6.806c-.275 1.765-2.056 5.174-6.806 5.174-4.095 "
                "0-7.439-3.389-7.439-7.574s3.345-7.574 7.439-7.574c2.33 0 3.891.989 4.785 "
                "1.849l3.254-3.138C18.189 1.186 15.479 0 12.24 0c-6.635 0-12 5.365-12 "
                "12s5.365 12 12 12c6.926 0 11.52-4.869 11.52-11.726 0-.788-.085-1.39-.189-1.989H12.24Z");
        if (g) {
            D2D1_LAYER_PARAMETERS1 lp = D2D1::LayerParameters1(D2D1::RectF(-13.f, -13.f, 13.f, 13.f), g);
            ctx->PushLayer(lp, nullptr);
            box(ctx, {-13.f, -13.f, 26.f, 26.f}, 0.f, 0xff4285f4); // Blue base
            box(ctx, {-13.f, -13.f, 26.f, 10.f}, 0.f, 0xffea4335); // Red top
            box(ctx, {-13.f, -6.5f, 9.f, 13.f}, 0.f, 0xfffbbc05);  // Yellow left
            box(ctx, {-13.f, 4.f, 22.f, 9.f}, 0.f, 0xff34a853);    // Green bottom
            box(ctx, {0.f, -2.5f, 13.f, 6.5f}, 0.f, 0xff4285f4);   // Blue crossbar
            ctx->PopLayer();
        }
    } else if (engine == 1) {
        // Official DuckDuckGo mark.
        dot(ctx, 0.f, 0.f, 10.8f, white);
        fillPath(ctx, svgPath(
                 17, "M12 0C5.373 0 0 5.373 0 12s5.373 12 12 12 12-5.373 12-12S18.627 0 12 "
                     "0zm0 23C5.925 23 1 18.074 1 12S5.926 1 12 1s11 4.925 11 11-4.925 11-11 "
                     "11zm10.219-11c0 4.805-3.317 8.833-7.786 "
                     "9.925-.27-.521-.53-1.017-.749-1.438.645.249 1.93.718 "
                     "2.208.615.376-.144.282-3.149-.14-3.245-.338-.075-1.632.837-2.141 "
                     "1.209l.034.156c.078.397.144.993.03 1.247-.001.004-.002.01-.004.013a.218.218 "
                     "0 0 1-.068.088c-.284.188-1.081.284-1.503.188a.516.516 0 0 "
                     "1-.064-.02c-.694.396-2.01 1.109-2.25.971-.329-.188-.377-2.676-.329-3.288.035-.46 "
                     "1.653.286 2.442.679.174-.163.602-.272.98-.31-.57-1.389-.99-2.977-.733-4.105 0 "
                     ".002.002.002.002.002.356.248 2.73 1.05 3.91 1.027 1.18-.024 "
                     "3.114-.743 2.903-1.323-.212-.58-2.135.51-4.142.324-1.486-.138-1.748-.804-1.42-1.29.414-.611 "
                     "1.168.116 2.411-.256 1.245-.371 2.987-1.035 3.632-1.397 "
                     "1.494-.833-.625-1.177-1.125-.947-.474.22-2.123.637-2.889.82.428-1.516-.603-4.149-1.757-5.3-.376-.376-.951-.612-1.603-.736-.25-.344-.654-.671-1.225-.977a5.772 "
                     "5.772 0 0 0-3.595-.584l-.024.004-.034.004.004.002c-.148.028-.237.08-.357.098.148.016.705.276 "
                     "1.057.418-.174.068-.412.108-.596.184a.828.828 0 0 "
                     "0-.204.056c-.173.08-.303.375-.3.515.84-.086 2.082-.026 "
                     "2.991.246-.644.09-1.235.258-1.661.482-.016.008-.03.018-.048.028-.054.02-.106.042-.152.066-1.367.72-1.971 "
                     "2.405-1.611 4.424.323 1.824 1.665 8.088 2.29 11.064-3.973-1.4-6.822-5.186-6.822-9.639C1.781 "
                     "6.356 6.356 1.781 12 1.781S22.219 6.356 22.219 12zM9.095 9.581a.758.758 0 1 0 0 "
                     "1.516.758.758 0 0 0 0-1.516zm.338.702a.196.196 0 1 1 0-.392.196.196 0 0 1 0 "
                     ".392zm4.724-1.043a.65.65 0 1 0 0 1.299.65.65 0 0 0 0-1.3zm.29.601a.168.168 0 1 "
                     "1 0-.336.168.168 0 0 1 0 .336zM9.313 8.146s-.571-.26-1.125.09c-.554.348-.534.704-.534.704s-.294-.656.49-.978c.786-.32 "
                     "1.17.184 1.17.184zm5.236-.052s-.41-.234-.73-.23c-.654.008-.831.296-.831.296s.11-.688.945-.55a.84.84 "
                     "0 0 1 .616.484z"),
             0xffde5833);
    } else if (engine == 2) {
        // Official Brave lion mark.
        dot(ctx, 0.f, -0.8f, 7.2f, white);
        box(ctx, {-3.5f, 3.f, 7.f, 5.f}, 2.f, white);
        fillPath(ctx, svgPath(
                 18, "m15.68 0l2.096 2.38s1.84-.512 2.709.358c.868.87 1.584 1.638 1.584 "
                     "1.638l-.562 1.381l.715 2.047s-2.104 7.98-2.35 8.955c-.486 1.919-.818 "
                     "2.66-2.198 3.633a186 186 0 0 1-4.293 2.916c-.409.256-.92.692-1.38.692s-.97-.436-1.38-.692a186 "
                     "186 0 0 1-4.293-2.916c-1.38-.973-1.712-1.714-2.197-3.633c-.247-.975-2.351-8.955-2.351-8.955l.715-2.047l-.562-1.381s.716-.768 "
                     "1.585-1.638c.868-.87 2.708-.358 2.708-.358L8.321 0h7.36zm-3.679 "
                     "14.936c-.14 0-1.038.317-1.758.69s-1.242.637-1.409.742s-.065.301.087.409s2.194 "
                     "1.69 2.393 1.866c.198.175.489.464.687.464s.49-.29.688-.464s2.24-1.759 "
                     "2.392-1.866s.254-.305.087-.41s-.689-.368-1.41-.741c-.72-.373-1.617-.69-1.757-.69m0-11.278s-.409.001-1.022.206s-1.278.46-1.584.46s-2.581-.434-2.581-.434s-2.695 "
                     "3.262-2.695 3.959s.339.881.68 1.243l2.02 2.149c.192.203.59.511.356 "
                     "1.066c-.235.555-.58 1.26-.196 1.977c.384.716 1.042 1.194 1.464 "
                     "1.115c.421-.08 1.412-.598 1.776-.834c.364-.237 1.518-1.19 "
                     "1.518-1.554s-1.193-1.02-1.413-1.168c-.22-.15-1.226-.725-1.247-.95c-.02-.227-.012-.293.284-.851c.297-.559.831-1.304.742-1.8c-.089-.495-.95-.753-1.565-.986s-1.799-.671-1.947-.74s-.11-.133.339-.175c.448-.043 "
                     "1.719-.212 2.292-.052s1.552.403 1.632.532c.079.13.149.134.067.579s-.5 "
                     "2.581-.541 2.96c-.04.38-.12.63.288.724c.409.094 1.097.256 "
                     "1.333.256s.924-.162 1.333-.256c.408-.093.329-.344.288-.723c-.04-.38-.46-2.516-.541-2.961s-.012-.45.067-.579c.08-.129 "
                     "1.059-.372 1.632-.532s1.845.009 2.292.052c.449.042.487.107.339.175c-.148.069-1.332.508-1.947.74c-.615.233-1.476.49-1.565.986c-.09.496.445 "
                     "1.241.742 1.8s.304.624.284.85s-1.026.802-1.247.95c-.22.15-1.413.804-1.413 "
                     "1.169c0 .364 1.154 1.317 1.518 1.554s1.154.597 1.776.834c.422.078 "
                     "1.08-.399 1.464-1.115c.384-.717.039-1.422-.196-1.977c-.234-.555.164-.863.356-1.066l2.02-2.149c.341-.362.68-.546.68-1.243s-2.695-3.959-2.695-3.959s-2.274.434-2.581.434s-.977-.255-1.584-.46s-1.022-.206-1.022-.206Z"),
             0xfffb542b);
    } else {
        // Official Kagi mark.
        fillPath(ctx, svgPath(
                 19, "M14.4829 18.392h-5.109c-1.3827 0-1.6231-1.5076-1.3827-2.1106.1203-.3015.4208-.7236.6612-1.0251.9618.5427 "
                     "2.1039.8442 3.306.8442 3.847 0 6.9126-3.1357 6.9126-6.9347 "
                     "0-2.0502-.9016-3.8593-2.2843-5.186l.1805-.1808c.3605-.3618.9016-.603 "
                     "1.4426-.5427l.8414.0603V0h-1.4425c-1.683 0-3.0656 1.0251-3.6667 "
                     "2.4724-.6011-.181-1.2622-.3016-1.9234-.3016-3.847 0-6.9126 3.1357-6.9126 "
                     "6.9347 0 1.5076.481 2.9548 1.3225 4.1005-.1203.1206-.3005.2412-.4208.3015l-.1803.181c-1.3826 "
                     "1.3266-2.0436 3.015-1.6832 4.9448.1805 1.025 1.0821 2.1105 1.9838 "
                     "2.7134.601.4222 1.3824.6031 2.1637.6031l5.7706-.2413c.6612 0 1.2623.3015 "
                     "1.6228.9046L16.4065 24l3.5464-1.206-.6011-1.3268c-.9016-1.8692-2.765-3.0752-4.869-3.0752M12.0186 "
                     "5.8493c1.8033 0 3.306 1.5075 3.306 3.3165s-1.5027 3.3166-3.306 "
                     "3.3166-3.306-1.5075-3.306-3.3166c0-1.8693 1.4426-3.3166 3.306-3.3166Z"),
             0xffffb319);
    }
}

static void brand(ID2D1DeviceContext *ctx, const wstring &h, float x, float y, float size = 20.f) {
    if (!ui->gpu.d2dFactory || !ui->gpu.solid)
        return;
    IconSpace icon(ctx, x, y, size);

    if (hostIs(h, L"youtube.com")) {
        box(ctx, {-5.f, -5.f, 10.f, 10.f}, 1.f, white);
        fillPath(ctx, svgPath(
                 10, "M23.498 6.186a3.016 3.016 0 0 0-2.122-2.136C19.505 3.545 12 3.545 12 "
                     "3.545s-7.505 0-9.377.505A3.017 3.017 0 0 0 .502 6.186C0 8.07 0 12 0 12s0 "
                     "3.93.502 5.814a3.016 3.016 0 0 0 2.122 2.136c1.871.505 9.376.505 "
                     "9.376.505s7.505 0 9.377-.505a3.015 3.015 0 0 0 2.122-2.136C24 15.93 24 12 "
                     "24 12s0-3.93-.502-5.814zM9.545 15.568V8.432L15.818 12l-6.273 3.568z"),
             0xffff0000);
    } else if (hostIs(h, L"github.com")) {
        fillPath(ctx, svgPath(
                 11, "M12 0C5.37 0 0 5.37 0 12c0 5.31 3.435 9.795 8.205 "
                     "11.385.6.105.825-.255.825-.57 "
                     "0-.285-.015-1.23-.015-2.235-3.015.555-3.795-.735-4.035-1.41-.135-.345-.72-1.41-1.23-1.695-.42-.225-1.02-.78-.015-.795.945-.015 "
                     "1.62.87 1.845 1.23 1.08 1.815 2.805 1.305 "
                     "3.495.99.105-.78.42-1.305.765-1.605-2.67-.3-5.46-1.335-5.46-5.925 "
                     "0-1.305.465-2.385 1.23-3.225-.12-.3-.54-1.53.12-3.18 0 0 1.005-.315 3.3 "
                     "1.23.96-.27 1.98-.405 3-.405s2.04.135 3 .405c2.295-1.56 3.3-1.23 3.3-1.23.66 "
                     "1.65.24 2.88.12 3.18.765.84 1.23 1.905 1.23 3.225 0 4.605-2.805 5.625-5.475 "
                     "5.925.435.375.81 1.095.81 2.22 0 1.605-.015 2.895-.015 3.3 0 "
                     ".315.225.69.825.57A12.02 12.02 0 0 0 24 12c0-6.63-5.37-12-12-12z"),
             white);
    } else if (hostIs(h, L"spotify.com")) {
        dot(ctx, 0.f, 0.f, 9.8f, 0xff0d1110);
        fillPath(ctx, svgPath(
                 12, "M12 0C5.4 0 0 5.4 0 12s5.4 12 12 12 12-5.4 12-12S18.66 0 12 0zm5.521 "
                     "17.34c-.24.359-.66.48-1.021.24-2.82-1.74-6.36-2.101-10.561-1.141-.418.122-.779-.179-.899-.539-.12-.421.18-.78.54-.9 "
                     "4.56-1.021 8.52-.6 11.64 1.32.42.18.479.659.301 "
                     "1.02zm1.44-3.3c-.301.42-.841.6-1.262.3-3.239-1.98-8.159-2.58-11.939-1.38-.479.12-1.02-.12-1.14-.6-.12-.48.12-1.021.6-1.141C9.6 "
                     "9.9 15 10.561 18.72 12.84c.361.181.54.78.241 1.2zm.12-3.36C15.24 8.4 8.82 "
                     "8.16 5.16 9.301c-.6.179-1.2-.181-1.38-.721-.18-.601.18-1.2.72-1.381 "
                     "4.26-1.26 11.28-1.02 15.721 1.621.539.3.719 1.02.419 1.56-.299.421-1.02.599-1.559.3z"),
             0xff1ed760);
    } else if (hostIs(h, L"discord.com")) {
        dot(ctx, 0.f, 0.f, 12.f, 0xff5865f2);
        D2D1_MATRIX_3X2_F inner{};
        ctx->GetTransform(&inner);
        ctx->SetTransform(D2D1::Matrix3x2F::Scale(0.68f, 0.68f) * inner);
        fillPath(ctx, svgPath(
                 13, "M20.317 4.37a19.791 19.791 0 0 0-4.885-1.515.074.074 0 0 0-.079.037c-.21.375-.444.864-.608 "
                     "1.25a18.27 18.27 0 0 0-5.487 0 12.64 12.64 0 0 0-.617-1.25.077.077 0 0 "
                     "0-.079-.037A19.736 19.736 0 0 0 3.677 4.37a.07.07 0 0 0-.032.027C.533 "
                     "9.046-.32 13.58.099 18.057a.082.082 0 0 0 .031.057 19.9 19.9 0 0 0 5.993 "
                     "3.03.078.078 0 0 0 .084-.028c.462-.63.874-1.295 "
                     "1.226-1.994.021-.041.001-.09-.041-.106a13.107 13.107 0 0 "
                     "1-1.872-.892.077.077 0 0 1-.008-.128 10.2 10.2 0 0 0 .372-.292.074.074 0 0 "
                     "1 .077-.011c3.927 1.793 8.18 1.793 12.061 0a.074.074 0 0 1 "
                     ".078.01c.12.098.246.198.373.292a.077.077 0 0 1-.006.127 12.299 12.299 0 0 "
                     "1-1.873.892.077.077 0 0 0-.041.107c.36.698.772 1.362 1.225 1.993a.076.076 "
                     "0 0 0 .084.028 19.839 19.839 0 0 0 6.002-3.03.077.077 0 0 0 .032-.054c.5-5.177-.838-9.674-3.549-13.66a.061.061 "
                     "0 0 0-.031-.028zM8.02 15.33c-1.183 0-2.157-1.085-2.157-2.419 "
                     "0-1.333.956-2.419 2.157-2.419 1.21 0 2.176 1.096 2.157 2.42 0 1.333-.956 "
                     "2.418-2.157 2.418zm7.975 0c-1.183 0-2.157-1.085-2.157-2.419 "
                     "0-1.333.955-2.419 2.157-2.419 1.21 0 2.176 1.096 2.157 2.42 0 1.333-.946 "
                     "2.418-2.157 2.418z"),
             white);
        ctx->SetTransform(inner);
    } else if (hostIs(h, L"reddit.com")) {
        dot(ctx, 0.f, 0.5f, 9.5f, white);
        fillPath(ctx, svgPath(
                 14, "M12 0C5.373 0 0 5.373 0 12c0 3.314 1.343 6.314 3.515 8.485l-2.286 "
                     "2.286C.775 23.225 1.097 24 1.738 24H12c6.627 0 12-5.373 12-12S18.627 0 12 "
                     "0Zm4.388 3.199a1.999 1.999 0 1 1-1.947 2.46v.002a2.37 2.37 0 0 0-2.032 "
                     "2.341v.007c1.776.067 3.4.567 4.686 1.363a2.802 2.802 0 1 1 2.908 "
                     "4.753c-.088 3.256-3.637 5.876-7.997 5.876c-4.361 "
                     "0-7.91-2.62-7.997-5.876a2.802 2.802 0 1 1 2.908-4.753c1.286-.796 "
                     "2.91-1.296 4.686-1.363v-.007a2.37 2.37 0 0 0-2.032-2.341v-.002a1.999 1.999 "
                     "0 1 1-1.947-2.46a2 2 0 0 1 1.727 1.041a4.32 4.32 0 0 1 "
                     "2.158-.574h.001c.732 0 1.424.18 2.032.502a2 2 0 0 1 1.728-1.041Zm-7.85 "
                     "9.172a1.9 1.9 0 1 0-.001 3.801a1.9 1.9 0 0 0 .001-3.801Zm7.472 0a1.9 1.9 "
                     "0 1 0-.001 3.801a1.9 1.9 0 0 0 .001-3.801Zm-5.32 3.125c.61.61 1.79.67 "
                     "2.36.67s1.75-.06 2.36-.67a.34.34 0 0 0 0-.48a.34.34 0 0 0-.48 "
                     "0c-.42.42-1.26.54-1.88.54s-1.46-.12-1.88-.54a.34.34 0 0 0-.48 0a.34.34 0 "
                     "0 0 0 .48Z"),
             0xffff4500);
    } else if (hostIs(h, L"chatgpt.com")) {
        fillPath(ctx, svgPath(
                 15, "M22.2819 9.8211a5.9847 5.9847 0 0 0-.5157-4.9108 6.0462 6.0462 0 0 "
                     "0-6.5098-2.9A6.0651 6.0651 0 0 0 4.9807 4.1818a5.9847 5.9847 0 0 0-3.9977 "
                     "2.9 6.0462 6.0462 0 0 0 .7427 7.0966 5.98 5.98 0 0 0 .511 4.9107 6.051 "
                     "6.051 0 0 0 6.5146 2.9001A5.9847 5.9847 0 0 0 13.2599 24a6.0557 6.0557 0 "
                     "0 0 5.7718-4.2058 5.9894 5.9894 0 0 0 3.9977-2.9001 6.0557 6.0557 0 0 "
                     "0-.7475-7.0729zm-9.022 12.6081a4.4755 4.4755 0 0 "
                     "1-2.8764-1.0408l.1419-.0804 4.7783-2.7582a.7948.7948 0 0 0 "
                     ".3927-.6813v-6.7369l2.02 1.1686a.071.071 0 0 1 .038.052v5.5826a4.504 "
                     "4.504 0 0 1-4.4945 4.4944zm-9.6607-4.1254a4.4708 4.4708 0 0 "
                     "1-.5346-3.0137l.142.0852 4.783 2.7582a.7712.7712 0 0 0 .7806 "
                     "0l5.8428-3.3685v2.3324a.0804.0804 0 0 1-.0332.0615L9.74 19.9502a4.4992 "
                     "4.4992 0 0 1-6.1408-1.6464zM2.3408 7.8956a4.485 4.485 0 0 1 "
                     "2.3655-1.9728V11.6a.7664.7664 0 0 0 .3879.6765l5.8144 "
                     "3.3543-2.0201 1.1685a.0757.0757 0 0 1-.071 0l-4.8303-2.7865A4.504 4.504 "
                     "0 0 1 2.3408 7.872zm16.5963 3.8558L13.1038 8.364 15.1192 7.2a.0757.0757 "
                     "0 0 1 .071 0l4.8303 2.7913a4.4944 4.4944 0 0 1-.6765 "
                     "8.1042v-5.6772a.79.79 0 0 0-.407-.667zm2.0107-3.0231l-.142-.0852-4.7735-2.7818a.7759.7759 "
                     "0 0 0-.7854 0L9.409 9.2297V6.8974a.0662.0662 0 0 1 .0284-.0615l4.8303-2.7866a4.4992 "
                     "4.4992 0 0 1 6.6802 4.66zM8.3065 12.863l-2.02-1.1638a.0804.0804 0 0 "
                     "1-.038-.0567V6.0742a4.4992 4.4992 0 0 1 7.3757-3.4537l-.142.0805L8.704 "
                     "5.459a.7948.7948 0 0 0-.3927.6813zm1.0976-2.3654l2.602-1.4998 2.6069 "
                     "1.4998v2.9994l-2.5974 1.4997-2.6067-1.4997Z"),
             white);
    } else if (hostIs(h, L"blood-lang.org")) {
        auto *drop = ui->gpu.shape(5, [](auto *k) {
            k->BeginFigure({0.f, -11.5f}, D2D1_FIGURE_BEGIN_FILLED);
            k->AddBezier(D2D1::BezierSegment({2.f, -7.2f}, {8.8f, -1.8f}, {8.8f, 3.2f}));
            k->AddArc(D2D1::ArcSegment({-8.8f, 3.2f}, {8.8f, 8.8f}, 0.f, D2D1_SWEEP_DIRECTION_CLOCKWISE,
                                       D2D1_ARC_SIZE_SMALL));
            k->AddBezier(D2D1::BezierSegment({-8.8f, -1.8f}, {-2.f, -7.2f}, {0.f, -11.5f}));
            k->EndFigure(D2D1_FIGURE_END_CLOSED);
        });
        if (auto *br = drop ? ui->gpu.verticalGradient(0xffff4d6a, 0, 0xffbe1236, 0.5f) : nullptr) {
            br->SetStartPoint({0.f, -11.f});
            br->SetEndPoint({0.f, 12.f});
            ctx->FillGeometry(drop, br);
        }
        auto *shine = ui->gpu.shape(6, [](auto *k) {
            k->BeginFigure({-3.5f, -0.5f}, D2D1_FIGURE_BEGIN_HOLLOW);
            k->AddBezier(D2D1::BezierSegment({-5.2f, 2.5f}, {-4.5f, 5.8f}, {-2.2f, 7.2f}));
            k->EndFigure(D2D1_FIGURE_END_OPEN);
        });
        ui->gpu.solid->SetColor(colorFromARGB(0x55ffb3c1));
        if (shine)
            ctx->DrawGeometry(shine, ui->gpu.solid.Get(), 1.2f, ui->gpu.roundStroke.Get());
        dot(ctx, -2.2f, -2.2f, 1.1f, 0x99ffe0e6);
    } else if (hostIs(h, L"wikipedia.org")) {
        box(ctx, {-10.5f, -10.5f, 21.f, 21.f}, 5.5f, 0xfff3f2f7, 0x33000000);
        label(ctx, L"W", {-11.f, -11.f, 22.f, 23.f}, 15.f, 0xff1e1d24, false, true, 2);
    } else {
        // Globe for sites without an icon.
        bool isLocalOrIp = h.empty() || h == L"localhost" || std::iswdigit(h[0]);
        DWORD strokeCol = isLocalOrIp ? 0xc8cfcdd8 : 0xd8dfdde8;
        ring(ctx, 0.f, 0.f, 7.6f, strokeCol, 1.15f);
        ui->gpu.solid->SetColor(colorFromARGB(strokeCol));
        ctx->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(0.f, 0.f), 3.1f, 7.6f), ui->gpu.solid.Get(), 0.95f);
        line(ctx, -7.2f, -2.2f, 7.2f, -2.2f, scaleAlpha(strokeCol, 0.80f), 0.9f);
        line(ctx, -7.2f, 2.2f, 7.2f, 2.2f, scaleAlpha(strokeCol, 0.80f), 0.9f);
    }
}

static const wchar_t *spaceIconGlyph(int iconIdx) {
    static const wchar_t *icons[9] = {
        L"\uE80F", // Home / Personal
        L"\uE821", // Work / Briefcase
        L"\uE943", // Code
        L"\uE8D6", // Music
        L"\uE734", // Star / Favorites
        L"\uEB51", // Heart
        L"\uE774", // Globe / Research
        L"\uE736", // Book / Reading
        L"\uE7FC", // Play / Game
    };
    return icons[std::clamp(iconIdx, 0, 8)];
}
static int spaceIconIndex(int s) {
    if (s >= 0 && s < int(ui->spaces.size()))
        return std::clamp(ui->spaces[s].icon, 0, 8);
    return 0;
}

static bool isBuiltInBrand(const wstring &h) {
    return hostIs(h, L"youtube.com") || hostIs(h, L"github.com") || hostIs(h, L"spotify.com") ||
           hostIs(h, L"discord.com") || hostIs(h, L"reddit.com") || hostIs(h, L"chatgpt.com") ||
           hostIs(h, L"blood-lang.org") || hostIs(h, L"wikipedia.org");
}

static void drawFaviconOrBrand(ID2D1DeviceContext *ctx, const wstring &h, float x, float y,
                               float size = 20.f) {
    if (!isBuiltInBrand(h)) {
        if (auto *bmp = lookupFavicon(h)) {
            if (auto *br = ui->gpu.getBitmapBrush(ui->gpu.iconBrush, bmp, 1.f)) {
                float half = size * 0.5f;
                D2D1_SIZE_U sz = bmp->GetPixelSize();
                float sx = size / float(std::max<UINT32>(1, sz.width));
                float sy = size / float(std::max<UINT32>(1, sz.height));
                br->SetTransform(D2D1::Matrix3x2F::Scale(sx, sy) *
                                 D2D1::Matrix3x2F::Translation(x - half, y - half));
                float rad = std::max(3.f, size * 0.22f);
                ctx->FillRoundedRectangle(
                    D2D1::RoundedRect(D2D1::RectF(x - half, y - half, x + half, y + half), rad, rad), br);
                return;
            }
        }
    }
    brand(ctx, h, x, y, size);
}

static DWORD spaceAccentColor(int i) {
    static const DWORD colors[] = {0xffb5a0fe, 0xff76c8d6, 0xffffbd72, 0xffec96ac, 0xff96c2ff,
                                   0xff94d2ac, 0xfffab185, 0xffda9ada, 0xffbecee1};
    return colors[std::clamp(i, 0, 8)];
}
static int spaceAccentIndex(int s) {
    if (s >= 0 && s < int(ui->spaces.size()))
        return std::clamp(ui->spaces[s].accent, 0, 8);
    return ((s % 9) + 9) % 9;
}
static DWORD activeAccentColor() {
    return spaceAccentColor(spaceAccentIndex(ui->space));
}

struct SpacePalette {
    float top[3];    // Upper edge mist
    float mid[3];    // Smoky horizon band
    float bot[3];    // Lower grounded shadow
    float amber[3];  // Warm radial bloom (lower-left / center-left)
    float cool[3];   // Cool slate/indigo bloom (upper-right)
    DWORD sideStops[3];
};

static const SpacePalette &paletteForAccent(int acc) {
    static const SpacePalette palettes[9] = {
        {{120, 104, 130}, {136, 106, 120}, {96, 82, 106}, {68, 22, 46}, {26, 40, 86},
         {0x9c221b28, 0x92452b3b, 0x9f1a1824}},
        {{96, 112, 134}, {112, 118, 136}, {84, 92, 108}, {18, 48, 86}, {46, 26, 76},
         {0x9c18212c, 0x92273a50, 0x9f151b24}},
        {{118, 108, 118}, {132, 112, 112}, {104, 88, 86}, {78, 34, 8}, {18, 44, 78},
         {0x9c261d1c, 0x924a3023, 0x9f1c1d23}},
        {{130, 102, 112}, {140, 106, 116}, {98, 78, 88}, {82, 28, 42}, {42, 32, 68},
         {0x9c2a1a22, 0x924c2a36, 0x9f1d1720}},
        {{94, 112, 138}, {108, 122, 144}, {78, 94, 116}, {16, 46, 92}, {32, 56, 86},
         {0x9c152030, 0x92223856, 0x9f141a24}},
        {{98, 118, 110}, {110, 126, 116}, {80, 96, 88}, {22, 64, 46}, {18, 46, 62},
         {0x9c16241f, 0x92233f34, 0x9f141d1b}},
        {{128, 104, 96}, {138, 106, 92}, {102, 78, 72}, {86, 42, 18}, {38, 32, 62},
         {0x9c2a1c17, 0x92503122, 0x9f1e1817}},
        {{118, 98, 128}, {132, 102, 130}, {94, 76, 104}, {64, 24, 68}, {34, 34, 82},
         {0x9c24192a, 0x9243284b, 0x9f1b1622}},
        {{112, 116, 124}, {122, 126, 134}, {90, 94, 102}, {36, 42, 54}, {40, 48, 62},
         {0x9c1d2026, 0x92333842, 0x9f181a1f}},
    };
    return palettes[std::clamp(acc, 0, 8)];
}

static SpacePalette blendedPalette() {
    const auto &a = paletteForAccent(spaceAccentIndex(ui->prevColorSpace));
    const auto &b = paletteForAccent(spaceAccentIndex(ui->space));
    float t = std::clamp(ui->spaceBlend, 0.f, 1.f);
    if (t >= 0.999f)
        return b;
    SpacePalette out{};
    for (int i = 0; i < 3; i++) {
        out.top[i] = a.top[i] + (b.top[i] - a.top[i]) * t;
        out.mid[i] = a.mid[i] + (b.mid[i] - a.mid[i]) * t;
        out.bot[i] = a.bot[i] + (b.bot[i] - a.bot[i]) * t;
        out.amber[i] = a.amber[i] + (b.amber[i] - a.amber[i]) * t;
        out.cool[i] = a.cool[i] + (b.cool[i] - a.cool[i]) * t;
        out.sideStops[i] = lerpColor(a.sideStops[i], b.sideStops[i], t);
    }
    return out;
}

// 24x18 gradient mesh (about 1.7 KB) that the GPU stretches.
static void sky(bool modalActive) {
    constexpr int W = 24, H = 18;
    if (ui->wallData.w != W || ui->wallData.h != H) {
        ui->wallData.w = W;
        ui->wallData.h = H;
        ui->wallData.pixels.resize(size_t(W * H));
    }
    SpacePalette pal = blendedPalette();
    float dimK = modalActive ? 0.86f : 1.0f;
    for (int y = 0; y < H; y++) {
        float v = float(y) / float(H - 1);
        for (int x = 0; x < W; x++) {
            float u = float(x) / float(W - 1);
            float amber = expf(-((u - 0.34f) * (u - 0.34f) * 4.8f + (v - 0.82f) * (v - 0.82f) * 6.5f));
            float warmRight = expf(-((u - 0.78f) * (u - 0.78f) * 6.0f + (v - 0.86f) * (v - 0.86f) * 7.5f));
            float cool = expf(-((u - 0.72f) * (u - 0.72f) * 4.5f + (v - 0.18f) * (v - 0.18f) * 6.8f));
            float centerHaze = expf(-((u - 0.48f) * (u - 0.48f) * 3.8f + (v - 0.44f) * (v - 0.44f) * 4.5f));
            float vx = (u - 0.5f) * 1.15f, vy = (v - 0.5f) * 1.05f;
            float vig = 1.f - std::min(0.28f, (vx * vx + vy * vy) * 0.42f);
            uint32_t rgb[3];
            for (int i = 0; i < 3; i++) {
                float base = v < 0.5f
                                 ? pal.top[i] + (pal.mid[i] - pal.top[i]) * (v * 2.f)
                                 : pal.mid[i] + (pal.bot[i] - pal.mid[i]) * ((v - 0.5f) * 2.f);
                float value = base + pal.amber[i] * (amber + warmRight * 0.45f) + pal.cool[i] * cool +
                              centerHaze * 14.f;
                rgb[i] = uint32_t(std::clamp(int(std::round(value * vig * dimK)), 0, 255));
            }
            ui->wallData.pixels[size_t(y * W + x)] = 0xff000000u | (rgb[0] << 16) | (rgb[1] << 8) | rgb[2];
        }
    }
    ui->wallDirty = true;
    ui->lastWallSpace = spaceAccentIndex(ui->space);
    ui->lastWallPrev = spaceAccentIndex(ui->prevColorSpace);
    ui->lastWallMode = modalActive;
    ui->lastWallBlend = ui->spaceBlend;
}

// Gradient handles use a 0..1000 coordinate space, independent of DPI and layout.
static D2D1_POINT_2F pointAt(size_t n, size_t i) {
    auto &pts = ui->settingsState.bgPoints;
    if (pts.size() == n * 2 && i < n)
        return {pts[2*i] * .001f, pts[2*i+1] * .001f};
    if (n <= 1)
        return {.5f, .5f};
    if (n == 2 && i == 1)
        i = 2;
    return {i == 0 || i == 3 ? 0.f : 1.f, i < 2 ? 0.f : 1.f};
}
static DWORD blendedCornerRGB(float u, float v, const vector<DWORD> &colors, int blendPct) {
    size_t n = colors.size();
    if (n == 0)
        return 0x1e1d26;
    if (n == 1)
        return colors[0] & 0x00ffffffu;
    float bn = std::clamp(float(blendPct) / 100.f, 0.f, 1.f);
    // Low blend = sharper corner contrast; high blend = softer gradient falloff.
    float sharp = 1.15f + (1.f - bn) * 2.4f;
    bool custom = &colors == &ui->settingsState.bgColors && ui->settingsState.bgPoints.size() == 2 * n;
    if (n == 2) {
        // Explicit 2-color semantics requested by user:
        // Color 0 = Top-Left (0,0), Color 1 = Bottom-Right (1,1).
        float d = std::clamp((u + v) * 0.5f, 0.f, 1.f);
        if (custom) {
            auto a = pointAt(n, 0), b = pointAt(n, 1);
            float dx = b.x - a.x, dy = b.y - a.y;
            d = std::clamp(((u-a.x)*dx + (v-a.y)*dy) / std::max(.0001f, dx*dx + dy*dy), 0.f, 1.f);
        }
        float t = d < 0.5f ? 0.5f * powf(d * 2.f, sharp * 0.72f)
                           : 1.f - 0.5f * powf((1.f - d) * 2.f, sharp * 0.72f);
        return lerpColor(colors[0] & 0x00ffffffu, colors[1] & 0x00ffffffu, t) & 0x00ffffffu;
    }
    // 3 colors: TL (0,0), TR (1,0), BR (1,1).
    // 4 colors: TL (0,0), TR (1,0), BR (1,1), BL (0,1).
    static constexpr float ax[4] = {0.f, 1.f, 1.f, 0.f};
    static constexpr float ay[4] = {0.f, 0.f, 1.f, 1.f};
    float power = 1.8f + (1.f - bn) * 2.4f;
    float eps = 0.045f + bn * 0.14f;
    float wSum = 0.f, rSum = 0.f, gSum = 0.f, bSum = 0.f;
    size_t count = std::min<size_t>(n, 4);
    for (size_t i = 0; i < count; i++) {
        auto p = custom ? pointAt(n, i) : D2D1_POINT_2F{ax[i], ay[i]};
        float dx = u - p.x;
        float dy = v - p.y;
        float dist2 = dx * dx + dy * dy;
        float w = 1.f / powf(dist2 + eps, power * 0.5f);
        DWORD c = colors[i];
        rSum += float((c >> 16) & 0xff) * w;
        gSum += float((c >> 8) & 0xff) * w;
        bSum += float(c & 0xff) * w;
        wSum += w;
    }
    if (wSum <= 0.0001f)
        return colors[0] & 0x00ffffffu;
    DWORD r = DWORD(std::clamp(int(std::round(rSum / wSum)), 0, 255));
    DWORD g = DWORD(std::clamp(int(std::round(gSum / wSum)), 0, 255));
    DWORD b = DWORD(std::clamp(int(std::round(bSum / wSum)), 0, 255));
    return (r << 16) | (g << 8) | b;
}

// Sample the same mesh as the window, with a neutral dark base for text contrast.
static void buildCornerMesh(vector<uint32_t> &out, int W, int H, const vector<DWORD> &colors, int blendPct,
                            float alpha) {
    out.resize(size_t(W * H));
    for (int y = 0; y < H; y++) {
        float v = float(y) / float(std::max(1, H - 1));
        for (int x = 0; x < W; x++) {
            float u = float(x) / float(std::max(1, W - 1));
            DWORD rgb = blendedCornerRGB(u, v, colors, blendPct);
            out[size_t(y * W + x)] = premultiplyARGB(rgb, alpha);
        }
    }
}

// Everything that shapes a colour mesh.
static MeshKey meshKey(const vector<DWORD> &colors, int blendPct, float alpha) {
    MeshKey key{DWORD(colors.size()), DWORD(blendPct) << 16 | DWORD(std::lround(alpha * 1000.f))};
    std::copy_n(colors.begin(), std::min<size_t>(4, colors.size()), key.begin() + 2);
    const auto &points = ui->settingsState.bgPoints;
    if (&colors == &ui->settingsState.bgColors && points.size() == colors.size() * 2 && points.size() <= 8) {
        // Zero is a valid coordinate. Reserve it for the default positions.
        for (size_t i = 0; i < points.size(); ++i)
            key[6 + i] = DWORD(points[i] + 1);
    }
    return key;
}
static ID2D1BitmapBrush *meshBrush(const vector<DWORD> &colors, int blendPct, float alpha, const RectF &r) {
    constexpr int MW = 16, MH = 12;
    auto key = meshKey(colors, blendPct, alpha);
    auto it = std::find_if(ui->gpu.meshes.begin(), ui->gpu.meshes.end(), [&](const MeshEntry &e) { return e.key == key; });
    if (it == ui->gpu.meshes.end()) {
        vector<uint32_t> px;
        buildCornerMesh(px, MW, MH, colors, blendPct, alpha);
        ComPtr<ID2D1Bitmap1> bmp;
        MeshEntry e{std::move(key), nullptr};
        ui->gpu.uploadBitmap(nullptr, MW, MH, px.data(), bmp);
        if (!ui->gpu.getBitmapBrush(e.brush, bmp.Get()))
            return nullptr;
        if (ui->gpu.meshes.size() >= 16)
            ui->gpu.meshes.erase(ui->gpu.meshes.begin());
        ui->gpu.meshes.push_back(std::move(e));
        it = ui->gpu.meshes.end() - 1;
    }
    it->brush->SetTransform(D2D1::Matrix3x2F::Scale(r.Width / float(MW), r.Height / float(MH)) *
                            D2D1::Matrix3x2F::Translation(r.X, r.Y));
    return it->brush.Get();
}

static void drawCornerGradientPreview(ID2D1DeviceContext *ctx, RectF r, float rad,
                                      const vector<DWORD> &colors, int blendPct, float alpha,
                                      bool showChecker = false, int grainPct = 0) {
    if (r.Width <= 0.f || r.Height <= 0.f)
        return;
    rad = std::min({rad, r.Width * 0.5f, r.Height * 0.5f});
    const auto shape = D2D1::RoundedRect(r.toD2D(), rad, rad);
    if (showChecker)
        drawCheckerboard(ctx, r, rad);
    if (colors.empty()) // neutral tint for the transparent preview
        box(ctx, r, rad, premultiplyARGB(0x16141d, std::min(alpha, 0.32f)));
    else if (auto *br = meshBrush(colors, blendPct, alpha, r))
        ctx->FillRoundedRectangle(shape, br);
    if (auto *grain = ui->gpu.ensureGrainBrush(float(std::clamp(grainPct, 0, 100)) * 0.0014f))
        ctx->FillRoundedRectangle(shape, grain);
}

static void drawWindowBackdrop(ID2D1DeviceContext *ctx, float w, float h) {
    constexpr int MW = 28, MH = 20;
    bool useTrans = isTransparentEnabled();
    bool fullTrans = (ui->settingsState.bgMode == 0);
    bool useCustomColors = !fullTrans && !ui->settingsState.bgColors.empty();

    // Opacity setting; fully transparent mode is clearer.
    float baseAlpha = 1.f;
    if (useTrans) {
        if (fullTrans) {
            // Never fully clear: light wallpapers would swallow the light text.
            baseAlpha = 0.30f + (float(ui->settingsState.glassOpacity - 25) / 70.f) * 0.32f;
        } else {
            baseAlpha = std::clamp(float(ui->settingsState.glassOpacity) / 100.f * 0.86f, 0.18f, 0.90f);
        }
    }
    // Contrast scrim for bright corners or clear glass.
    float contrastMix = float(std::clamp(ui->settingsState.glassContrast, 0, 100) - 50) / 50.f; // -1..+1
    float scrimAlpha = useTrans ? std::clamp(0.06f + contrastMix * 0.16f, 0.f, 0.32f)
                                : std::clamp(0.02f + contrastMix * 0.10f, 0.f, 0.18f);

    if (fullTrans && !useTrans) {
        // Solid neutral obsidian when transparency is OFF and Full Transparent mode is selected.
        ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_COPY);
        box(ctx, {0.f, 0.f, w, h}, 0.f, 0xff100f16);
        ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
    } else if (fullTrans) {
        // Transparent: only the system Acrylic.
        DWORD c = premultiplyARGB(0x111017, baseAlpha);
        ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_COPY);
        box(ctx, {0.f, 0.f, w, h}, 0.f, c);
        ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
    } else if (useCustomColors) {
        constexpr size_t N = size_t(MW * MH);
        bool upload = !ui->gpu.bgMeshBmp;
        auto key = meshKey(ui->settingsState.bgColors, ui->settingsState.bgBlend, baseAlpha);
        if (key != ui->lastBgKey || ui->targetBgPixels.size() != N) {
            ui->bgFade = ui->targetBgPixels.size() == N && effectiveAnim() && !ui->draggingPoint && IsWindowVisible(ui->win) ? 0.f : 1.f;
            if (ui->bgFade < 1.f) {
                ui->prevBgPixels = ui->blendBgPixels; // what is on screen now
                kickAnim();
            }
            buildCornerMesh(ui->targetBgPixels, MW, MH, ui->settingsState.bgColors, ui->settingsState.bgBlend, baseAlpha);
            ui->lastBgKey = key;
            ui->bgBlending = true;
        }
        if (ui->bgFade < 1.f && ui->prevBgPixels.size() == N) {
            const float ease = ui->bgFade * ui->bgFade * (3.f - 2.f * ui->bgFade);
            for (size_t i = 0; i < N; i++)
                ui->blendBgPixels[i] = lerpColor(ui->prevBgPixels[i], ui->targetBgPixels[i], ease);
            upload = true;
        } else if (ui->bgBlending) {
            ui->bgBlending = false;
            ui->blendBgPixels = ui->targetBgPixels;
            upload = true;
        }
        if (upload)
            ui->gpu.uploadBitmap(ui->gpu.bgMeshBmp.Get(), MW, MH, ui->blendBgPixels.data(), ui->gpu.bgMeshBmp);
        ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_COPY);
        if (auto *br = ui->gpu.getBitmapBrush(ui->gpu.bgMeshBrush, ui->gpu.bgMeshBmp.Get(), 1.f)) {
            br->SetTransform(D2D1::Matrix3x2F::Scale(w / float(MW), h / float(MH)));
            ctx->FillRectangle(D2D1::RectF(0.f, 0.f, w, h), br);
        }
        ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
    } else {
        // Default: vertical gradient from the active Space palette.
        SpacePalette pal = ui->settingsState.bgPerSpace ? blendedPalette() : paletteForAccent(0);
        auto sStop = [&](int idx) -> DWORD {
            DWORD c = pal.sideStops[idx];
            return useTrans ? glassScaled(c) : (0xff000000u | (c & 0x00ffffffu));
        };
        ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_COPY);
        boxGradV(ctx, {0.f, 0.f, w, h}, 0.f, sStop(0), sStop(2), sStop(1), 0.54f);
        ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
    }

    // Bound the brightness behind light toolbar labels for pale custom palettes.
    if (useCustomColors) {
        const float brightest = paletteBrightness() * 255.f;
        const float estimated = brightest * baseAlpha + 65.f * (1.f - baseAlpha);
        if (estimated > 82.f)
            scrimAlpha = std::max(scrimAlpha, (estimated - 82.f) / (estimated - 10.f));
    }
    if (scrimAlpha > 0.004f) {
        box(ctx, {0.f, 0.f, w, h}, 0.f, premultiplyARGB(0x0a090e, scrimAlpha));
    }
    if (ui->settingsState.bgGrain > 0) {
        if (auto *gb = ui->gpu.ensureGrainBrush(float(std::clamp(ui->settingsState.bgGrain, 0, 100)) * 0.0014f)) {
            ctx->FillRectangle(D2D1::RectF(0.f, 0.f, w, h), gb);
        }
    }
}

// Brush fill instead of PushLayer: a layer here costs 4.7 MiB and 1.4 ms at p95.
static void fillBitmap(ID2D1DeviceContext *ctx, const RectF &r, float rad, ID2D1Bitmap1 *bmp, float opacity) {
    auto *br = ui->gpu.getBitmapBrush(ui->gpu.cardBrush, bmp, opacity);
    if (!br)
        return;
    D2D1_SIZE_U sz = bmp->GetPixelSize();
    br->SetTransform(D2D1::Matrix3x2F::Scale(r.Width / float(std::max<UINT32>(1, sz.width)),
                                             r.Height / float(std::max<UINT32>(1, sz.height))) *
                     D2D1::Matrix3x2F::Translation(r.X, r.Y));
    ctx->FillRoundedRectangle(D2D1::RoundedRect(r.toD2D(), rad, rad), br);
}

static void fillBitmapCover(ID2D1DeviceContext *ctx, const RectF &clip, const RectF &anchor, float rad,
                            ID2D1Bitmap1 *bmp, float opacity) {
    if (clip.Width <= 0.f || clip.Height <= 0.f)
        return;
    auto *br = ui->gpu.getBitmapBrush(ui->gpu.cardBrush, bmp, opacity);
    if (!br)
        return;
    D2D1_SIZE_U sz = bmp->GetPixelSize();
    const float scale = std::max(anchor.Width / float(std::max<UINT32>(1, sz.width)),
                                 anchor.Height / float(std::max<UINT32>(1, sz.height)));
    br->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale) *
                     D2D1::Matrix3x2F::Translation(anchor.X, anchor.Y));
    ctx->FillRoundedRectangle(D2D1::RoundedRect(clip.toD2D(), rad, rad), br);
}

static RectF intersectRect(const RectF &a, const RectF &b) {
    float l = std::max(a.X, b.X), t = std::max(a.Y, b.Y);
    float r = std::min(a.GetRight(), b.GetRight()), bt = std::min(a.GetBottom(), b.GetBottom());
    return {l, t, std::max(0.f, r - l), std::max(0.f, bt - t)};
}

// The picture of a page that is opening again, anchored to the full viewport so
// compact-mode hover clips it behind the sidebar instead of narrowing it.
static bool drawCover(ID2D1DeviceContext *ctx, const RectF &bounds, const RectF &anchor, float rad) {
    const auto r = pixelAligned(bounds);
    const auto vp = pixelAligned(anchor);
    if (r.Width <= 0.f || r.Height <= 0.f)
        return false;
    if (!ui->coverData.empty()) {
        ui->gpu.uploadBitmap(ui->gpu.coverBmp.Get(), ui->coverData.w, ui->coverData.h, ui->coverData.pixels.data(), ui->gpu.coverBmp);
        ui->coverData.reset();
        ui->coverData.pixels.shrink_to_fit();
    }
    auto *br = ui->gpu.coverBmp ? ui->gpu.getBitmapBrush(ui->gpu.cardBrush, ui->gpu.coverBmp.Get(), 1.f) : nullptr;
    if (!br)
        return false;
    // At fractional DPI the WebView capture can include an extra column.
    // Clip that rounding difference instead of resampling every glyph.
    const int pixels = int(ui->gpu.coverBmp->GetPixelSize().width);
    const bool native = std::abs(px(vp.Width) - pixels) <= std::ceil(ui->dpi);
    const float scale = native ? 1.f / ui->dpi : vp.Width / float(std::max(1, pixels));
    br->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale) * D2D1::Matrix3x2F::Translation(vp.X, vp.Y));
    ctx->FillRoundedRectangle(D2D1::RoundedRect(r.toD2D(), rad, rad), br);
    return true;
}

static void backdrop(ID2D1DeviceContext *ctx, RectF r, RectF viewport) {
    bool modalActive = ui->mode != 0 || ui->modalSpring.pos > 0.01f;
    float rad = activeCornerRadius();
    D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(r.toD2D(), rad, rad);

    const bool usePreview = !ui->previewData[0].empty();
    ID2D1Bitmap1 *bmp = nullptr;
    float opacity = 1.f;
    bool useTrans = isTransparentEnabled();

    if (usePreview) {
        RectF vpPanes[2] = {viewport, viewport};
        bool both = splitActive() && !ui->previewData[1].empty();
        if (both)
            splitPanes(viewport, vpPanes[0], vpPanes[1]);
        for (int i = 0; i < (both ? 2 : 1); i++) {
            auto &d = ui->previewData[i];
            if (!ui->gpu.previewBmp[i] || ui->previewDirty)
                ui->gpu.uploadBitmap(ui->gpu.previewBmp[i].Get(), d.w, d.h, d.pixels.data(), ui->gpu.previewBmp[i]);
            fillBitmapCover(ctx, intersectRect(vpPanes[i], r), vpPanes[i], rad, ui->gpu.previewBmp[i].Get(), 1.f);
        }
        ui->previewDirty = false;
    } else if (ui->settingsState.bgMode == 0 && useTrans) {
        if (ui->gpu.solid) {
            ui->gpu.solid->SetColor(colorFromARGB(premultiplyARGB(0x100e16, 0.14f)));
            ctx->FillRoundedRectangle(rr, ui->gpu.solid.Get());
        }
    } else if (ui->settingsState.bgMode == 1 && !ui->settingsState.bgColors.empty()) {
        float cardOp = useTrans ? std::clamp(0.24f * (float(ui->settingsState.glassOpacity) / 68.f), 0.10f, 0.56f) : 0.92f;
        drawCornerGradientPreview(ctx, r, rad, ui->settingsState.bgColors, ui->settingsState.bgBlend, cardOp, false,
                                  ui->settingsState.bgGrain);
    } else {
        int curAcc = spaceAccentIndex(ui->space), prevAcc = spaceAccentIndex(ui->prevColorSpace);
        if (ui->wallData.empty() || ui->lastWallSpace != curAcc || ui->lastWallPrev != prevAcc ||
            ui->lastWallMode != modalActive || std::abs(ui->lastWallBlend - ui->spaceBlend) > 0.005f) {
            sky(modalActive);
        }
        if (!ui->gpu.wallBmp || ui->wallDirty) {
            ui->gpu.uploadBitmap(ui->gpu.wallBmp.Get(), ui->wallData.w, ui->wallData.h, ui->wallData.pixels.data(), ui->gpu.wallBmp);
            ui->wallDirty = false;
        }
        bmp = ui->gpu.wallBmp.Get();
        if (useTrans)
            opacity = std::clamp(0.36f * (float(ui->settingsState.glassOpacity) / 68.f), 0.14f, 0.78f);
    }

    if (bmp)
        fillBitmap(ctx, r, rad, bmp, opacity);
    if (modalActive && ui->gpu.solid) {
        float k = std::clamp(ui->modalSpring.pos, 0.f, 1.f);
        DWORD tint = scaleAlpha(usePreview ? 0x300e0d16 : (useTrans ? 0x1c100e14 : 0x2614121b), k);
        ui->gpu.solid->SetColor(colorFromARGB(tint));
        ctx->FillRoundedRectangle(rr, ui->gpu.solid.Get());
    }
    float rimA = activeRimAlpha();
    if (ui->gpu.solid && rimA > 0.01f) {
        ui->gpu.solid->SetColor(colorFromARGB(scaleAlpha(0x38ffffff, rimA)));
        ctx->DrawRoundedRectangle(rr, ui->gpu.solid.Get(), 1.f);
    }
}
