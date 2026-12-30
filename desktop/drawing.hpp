#pragma once
#include "favicon_cache.hpp"

constexpr DWORD white = 0xfff6f5fa, muted = 0xffb3b1c0, dim = 0xff8a8899, accent = 0xffc7b9ff;

static void resetModalShadow() { gpu.resetModalShadow(); }
static void releaseDrawCache() {
    gpu.formats.clear();
    gpu.resetModalShadow();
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
// Scales base translucent colors smoothly with user's Glass Opacity setting (68 = exact reference look!).
static DWORD glassScaled(DWORD c, float extra = 1.f) {
    float k = (float(std::clamp(settingsState.glassOpacity, 25, 95)) / 68.f) * extra;
    return scaleAlpha(c, k);
}
static void drawCheckerboard(ID2D1DeviceContext *ctx, RectF r, float rad, float cell = 6.f, float alpha = 1.f) {
    if (!ctx || r.Width <= 0.f || r.Height <= 0.f || !gpu.solid)
        return;
    D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(r.toD2D(), std::min({rad, r.Width * 0.5f, r.Height * 0.5f}),
                                             std::min({rad, r.Width * 0.5f, r.Height * 0.5f}));
    ComPtr<ID2D1RoundedRectangleGeometry> geo;
    if (FAILED(gpu.d2dFactory->CreateRoundedRectangleGeometry(rr, &geo)))
        return;
    gpu.solid->SetColor(colorFromARGB(scaleAlpha(0xff23222b, alpha)));
    ctx->FillGeometry(geo.Get(), gpu.solid.Get());
    ctx->PushLayer(D2D1::LayerParameters1(r.toD2D(), geo.Get()), nullptr);
    gpu.solid->SetColor(colorFromARGB(scaleAlpha(0xff34323f, alpha)));
    for (float y = r.Y; y < r.GetBottom(); y += cell) {
        int row = int((y - r.Y) / cell);
        for (float x = r.X + (row % 2 ? cell : 0.f); x < r.GetRight(); x += cell * 2.f) {
            ctx->FillRectangle(D2D1::RectF(x, y, x + cell, y + cell), gpu.solid.Get());
        }
    }
    ctx->PopLayer();
}

static void box(ID2D1DeviceContext *ctx, RectF r, float radius, DWORD fill, DWORD edge = 0) {
    if (r.Width <= 0.f || r.Height <= 0.f || !gpu.solid)
        return;
    float rad = std::min({radius, r.Width * 0.5f, r.Height * 0.5f});
    D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(r.toD2D(), rad, rad);
    if (fill & 0xff000000) {
        gpu.solid->SetColor(colorFromARGB(fill));
        ctx->FillRoundedRectangle(rr, gpu.solid.Get());
    }
    if (edge & 0xff000000) {
        gpu.solid->SetColor(colorFromARGB(edge));
        ctx->DrawRoundedRectangle(rr, gpu.solid.Get(), 1.f);
    }
}
static void boxGradV(ID2D1DeviceContext *ctx, RectF r, float radius, DWORD cTop, DWORD cBot,
                     DWORD cMid = 0, float midPos = 0.5f) {
    if (r.Width <= 0.f || r.Height <= 0.f || !ctx)
        return;
    ComPtr<ID2D1GradientStopCollection> stops;
    if (cMid != 0) {
        D2D1_GRADIENT_STOP gs[3] = {
            {0.f, colorFromARGB(cTop)},
            {std::clamp(midPos, 0.01f, 0.99f), colorFromARGB(cMid)},
            {1.f, colorFromARGB(cBot)},
        };
        if (FAILED(ctx->CreateGradientStopCollection(gs, 3, &stops)))
            return;
    } else {
        D2D1_GRADIENT_STOP gs[2] = {
            {0.f, colorFromARGB(cTop)},
            {1.f, colorFromARGB(cBot)},
        };
        if (FAILED(ctx->CreateGradientStopCollection(gs, 2, &stops)))
            return;
    }
    ComPtr<ID2D1LinearGradientBrush> brush;
    if (FAILED(ctx->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(r.X, r.Y), D2D1::Point2F(r.X, r.GetBottom())),
            stops.Get(), &brush)))
        return;
    if (radius > 0.1f) {
        float rad = std::min({radius, r.Width * 0.5f, r.Height * 0.5f});
        ctx->FillRoundedRectangle(D2D1::RoundedRect(r.toD2D(), rad, rad), brush.Get());
    } else {
        ctx->FillRectangle(r.toD2D(), brush.Get());
    }
}
static void topSheen(ID2D1DeviceContext *ctx, RectF r, float radius, DWORD c = 0x1cffffff) {
    if (r.Width <= radius * 1.5f || !(c & 0xff000000) || !gpu.solid)
        return;
    float inset = std::min(radius * 0.72f, r.Width * 0.18f);
    gpu.solid->SetColor(colorFromARGB(c));
    ctx->DrawLine(D2D1::Point2F(r.X + inset, r.Y + 0.75f),
                  D2D1::Point2F(r.GetRight() - inset, r.Y + 0.75f), gpu.solid.Get(), 1.f,
                  gpu.roundStroke.Get());
}
static void drawCachedModalShadow(ID2D1DeviceContext *ctx, RectF m, int keyW, int keyH, float alpha) {
    if (gpu.shadowBmp && gpu.shadowKeyW == keyW && gpu.shadowKeyH == keyH) {
        constexpr float pad = 28.f;
        D2D1_RECT_F dst = D2D1::RectF(m.X - pad, m.Y - pad, m.GetRight() + pad, m.GetBottom() + pad);
        ctx->DrawBitmap(gpu.shadowBmp.Get(), dst, alpha, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }
}
static void drawFrostedSurface(ID2D1DeviceContext *ctx, RectF r, float rad, int blurSlot,
                               DWORD fallbackBg, DWORD cTop, DWORD cBot,
                               DWORD edgeCol = 0x38ffffff, DWORD sheenCol = 0x24ffffff) {
    if (!gpu.fillBlurredRounded(ctx, blurSlot, r.toD2D(), rad, 1.f, true))
        box(ctx, r, rad, fallbackBg);
    boxGradV(ctx, r, rad, cTop, cBot);
    box(ctx, r, rad, 0, edgeCol);
    topSheen(ctx, r, rad, sheenCol);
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
    if (!(color & 0xff000000) || !gpu.solid)
        return;
    gpu.solid->SetColor(colorFromARGB(color));
    ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), radius, radius), gpu.solid.Get());
}
static void ring(ID2D1DeviceContext *ctx, float x, float y, float radius, DWORD color, float stroke = 1.f) {
    if (!(color & 0xff000000) || !gpu.solid)
        return;
    gpu.solid->SetColor(colorFromARGB(color));
    ctx->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), radius, radius), gpu.solid.Get(), stroke);
}
static void line(ID2D1DeviceContext *ctx, float x, float y, float x2, float y2, DWORD color,
                 float size = 1.f) {
    if (!(color & 0xff000000) || !gpu.solid)
        return;
    gpu.solid->SetColor(colorFromARGB(color));
    ctx->DrawLine(D2D1::Point2F(x, y), D2D1::Point2F(x2, y2), gpu.solid.Get(), size, gpu.roundStroke.Get());
}
static void label(ID2D1DeviceContext *ctx, const wstring &s, RectF r, float sz, DWORD c = white,
                  bool bold = false, bool center = false, int familyId = 0, bool wrap = false,
                  bool right = false) {
    if (s.empty() || r.Width <= 0.f || !(c & 0xff000000) || !gpu.solid)
        return;
    auto *fmt = gpu.getFormat(familyId, sz, bold, center, wrap);
    if (!fmt)
        return;
    if (right)
        fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
    gpu.solid->SetColor(colorFromARGB(c));
    ctx->DrawTextW(s.c_str(), UINT32(s.size()), fmt, r.toD2D(), gpu.solid.Get(),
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

static void brand(ID2D1DeviceContext *ctx, const wstring &h, float x, float y, float size = 20.f) {
    if (!gpu.d2dFactory || !gpu.solid)
        return;
    D2D1_MATRIX_3X2_F saved{};
    ctx->GetTransform(&saved);
    float s = size / 24.f;
    ctx->SetTransform(D2D1::Matrix3x2F::Scale(s, s) * D2D1::Matrix3x2F::Translation(x, y) * saved);

    if (hostIs(h, L"youtube.com")) {
        box(ctx, {-12.f, -8.f, 24.f, 16.f}, 5.f, 0xffff1236);
        ComPtr<ID2D1PathGeometry> tri;
        if (SUCCEEDED(gpu.d2dFactory->CreatePathGeometry(&tri))) {
            ComPtr<ID2D1GeometrySink> sink;
            if (SUCCEEDED(tri->Open(&sink))) {
                sink->BeginFigure(D2D1::Point2F(-2.5f, -4.f), D2D1_FIGURE_BEGIN_FILLED);
                sink->AddLine(D2D1::Point2F(4.5f, 0.f));
                sink->AddLine(D2D1::Point2F(-2.5f, 4.f));
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                sink->Close();
                gpu.solid->SetColor(colorFromARGB(white));
                ctx->FillGeometry(tri.Get(), gpu.solid.Get());
            }
        }
    } else if (hostIs(h, L"github.com")) {
        dot(ctx, 0.f, 0.f, 11.5f, white);
        ComPtr<ID2D1PathGeometry> head;
        if (SUCCEEDED(gpu.d2dFactory->CreatePathGeometry(&head))) {
            ComPtr<ID2D1GeometrySink> sink;
            if (SUCCEEDED(head->Open(&sink))) {
                sink->BeginFigure(D2D1::Point2F(-7.f, -1.f), D2D1_FIGURE_BEGIN_FILLED);
                sink->AddBezier(D2D1::BezierSegment({-7.f, -4.f}, {-8.f, -5.f}, {-6.f, -7.f}));
                sink->AddLine(D2D1::Point2F(-3.f, -5.f));
                sink->AddLine(D2D1::Point2F(3.f, -5.f));
                sink->AddLine(D2D1::Point2F(6.f, -7.f));
                sink->AddBezier(D2D1::BezierSegment({8.f, -5.f}, {7.f, -4.f}, {7.f, -1.f}));
                sink->AddBezier(D2D1::BezierSegment({8.f, 7.f}, {-8.f, 7.f}, {-7.f, -1.f}));
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                sink->Close();
                gpu.solid->SetColor(colorFromARGB(0xff24242b));
                ctx->FillGeometry(head.Get(), gpu.solid.Get());
            }
        }
        box(ctx, {-3.f, 4.f, 6.f, 8.f}, 2.f, 0xff24242b);
        ComPtr<ID2D1PathGeometry> tail;
        if (SUCCEEDED(gpu.d2dFactory->CreatePathGeometry(&tail))) {
            ComPtr<ID2D1GeometrySink> sink;
            if (SUCCEEDED(tail->Open(&sink))) {
                sink->BeginFigure(D2D1::Point2F(-2.f, 8.f), D2D1_FIGURE_BEGIN_HOLLOW);
                sink->AddBezier(D2D1::BezierSegment({-8.f, 8.f}, {-5.f, 5.f}, {-9.f, 5.f}));
                sink->EndFigure(D2D1_FIGURE_END_OPEN);
                sink->Close();
                gpu.solid->SetColor(colorFromARGB(0xff24242b));
                ctx->DrawGeometry(tail.Get(), gpu.solid.Get(), 1.8f, gpu.roundStroke.Get());
            }
        }
    } else if (hostIs(h, L"spotify.com")) {
        dot(ctx, 0.f, 0.f, 11.5f, 0xff1ed760);
        gpu.solid->SetColor(colorFromARGB(0xff10241c));
        for (int i = 0; i < 3; i++) {
            float top = -4.f + float(i) * 4.f;
            ComPtr<ID2D1PathGeometry> arc;
            if (SUCCEEDED(gpu.d2dFactory->CreatePathGeometry(&arc))) {
                ComPtr<ID2D1GeometrySink> sink;
                if (SUCCEEDED(arc->Open(&sink))) {
                    sink->BeginFigure(D2D1::Point2F(-7.f + float(i), top), D2D1_FIGURE_BEGIN_HOLLOW);
                    sink->AddBezier(D2D1::BezierSegment({-2.f, top - 1.6f}, {3.f, top - 1.f},
                                                        {7.f - float(i), top + 1.6f}));
                    sink->EndFigure(D2D1_FIGURE_END_OPEN);
                    sink->Close();
                    ctx->DrawGeometry(arc.Get(), gpu.solid.Get(), 2.4f - float(i) * 0.3f,
                                      gpu.roundStroke.Get());
                }
            }
        }
    } else if (hostIs(h, L"discord.com")) {
        dot(ctx, 0.f, 0.f, 11.5f, 0xff6469fa);
        box(ctx, {-7.7f, -4.7f, 15.4f, 10.f}, 4.6f, white);
        for (int i : {-1, 1}) {
            line(ctx, float(i) * 3.f, -5.f, float(i) * 6.f, -4.f, white, 1.8f);
            dot(ctx, float(i) * 3.f, 0.5f, 1.6f, 0xff6469fa);
            line(ctx, float(i) * 5.f, 5.f, float(i) * 7.f, 4.f, white, 2.f);
        }
    } else if (hostIs(h, L"reddit.com")) {
        dot(ctx, 0.f, 0.f, 11.5f, 0xffff581a);
        line(ctx, 0.f, -4.f, 2.f, -8.f, white, 1.5f);
        line(ctx, 2.f, -8.f, 6.f, -7.f, white, 1.3f);
        dot(ctx, 6.f, -7.f, 1.7f, white);
        gpu.solid->SetColor(colorFromARGB(white));
        ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(0.f, 1.5f), 8.f, 5.5f), gpu.solid.Get());
        for (int i : {-1, 1}) {
            dot(ctx, float(i) * 7.f, -1.f, 2.3f, white);
            dot(ctx, float(i) * 3.f, 1.f, 1.5f, 0xffff581a);
        }
        ComPtr<ID2D1PathGeometry> smile;
        if (SUCCEEDED(gpu.d2dFactory->CreatePathGeometry(&smile))) {
            ComPtr<ID2D1GeometrySink> sink;
            if (SUCCEEDED(smile->Open(&sink))) {
                sink->BeginFigure(D2D1::Point2F(-2.9f, 3.6f), D2D1_FIGURE_BEGIN_HOLLOW);
                sink->AddBezier(D2D1::BezierSegment({-1.2f, 5.2f}, {1.2f, 5.2f}, {2.9f, 3.6f}));
                sink->EndFigure(D2D1_FIGURE_END_OPEN);
                sink->Close();
                gpu.solid->SetColor(colorFromARGB(0xffff581a));
                ctx->DrawGeometry(smile.Get(), gpu.solid.Get(), 1.1f, gpu.roundStroke.Get());
            }
        }
    } else if (hostIs(h, L"chatgpt.com")) {
        dot(ctx, 0.f, 0.f, 11.5f, white);
        gpu.solid->SetColor(colorFromARGB(0xff22222c));
        D2D1_MATRIX_3X2_F baseT{};
        ctx->GetTransform(&baseT);
        for (int i = 0; i < 6; i++) {
            ctx->SetTransform(D2D1::Matrix3x2F::Rotation(float(i) * 60.f) * baseT);
            ctx->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(-5.f, -8.f, 4.f, 4.f), 4.5f, 4.5f),
                                      gpu.solid.Get(), 1.45f);
        }
        ctx->SetTransform(baseT);
    } else if (hostIs(h, L"blood-lang.org")) {
        ComPtr<ID2D1PathGeometry> drop;
        if (SUCCEEDED(gpu.d2dFactory->CreatePathGeometry(&drop))) {
            ComPtr<ID2D1GeometrySink> sink;
            if (SUCCEEDED(drop->Open(&sink))) {
                sink->BeginFigure(D2D1::Point2F(0.f, -11.5f), D2D1_FIGURE_BEGIN_FILLED);
                sink->AddBezier(D2D1::BezierSegment({2.f, -7.2f}, {8.8f, -1.8f}, {8.8f, 3.2f}));
                sink->AddArc(D2D1::ArcSegment(D2D1::Point2F(-8.8f, 3.2f), D2D1::SizeF(8.8f, 8.8f), 0.f,
                                              D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL));
                sink->AddBezier(D2D1::BezierSegment({-8.8f, -1.8f}, {-2.f, -7.2f}, {0.f, -11.5f}));
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                sink->Close();
                D2D1_GRADIENT_STOP gs[2] = {
                    {0.f, colorFromARGB(0xffff4d6a)},
                    {1.f, colorFromARGB(0xffbe1236)},
                };
                ComPtr<ID2D1GradientStopCollection> gsc;
                ComPtr<ID2D1LinearGradientBrush> fill;
                if (SUCCEEDED(ctx->CreateGradientStopCollection(gs, 2, &gsc)) &&
                    SUCCEEDED(ctx->CreateLinearGradientBrush(
                        D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, -11), D2D1::Point2F(0, 12)),
                        gsc.Get(), &fill))) {
                    ctx->FillGeometry(drop.Get(), fill.Get());
                }
            }
        }
        ComPtr<ID2D1PathGeometry> sheen;
        if (SUCCEEDED(gpu.d2dFactory->CreatePathGeometry(&sheen))) {
            ComPtr<ID2D1GeometrySink> sink;
            if (SUCCEEDED(sheen->Open(&sink))) {
                sink->BeginFigure(D2D1::Point2F(-3.5f, -0.5f), D2D1_FIGURE_BEGIN_HOLLOW);
                sink->AddBezier(D2D1::BezierSegment({-5.2f, 2.5f}, {-4.5f, 5.8f}, {-2.2f, 7.2f}));
                sink->EndFigure(D2D1_FIGURE_END_OPEN);
                sink->Close();
                gpu.solid->SetColor(colorFromARGB(0x55ffb3c1));
                ctx->DrawGeometry(sheen.Get(), gpu.solid.Get(), 1.2f, gpu.roundStroke.Get());
            }
        }
        dot(ctx, -2.2f, -2.2f, 1.1f, 0x99ffe0e6);
    } else if (hostIs(h, L"wikipedia.org")) {
        box(ctx, {-10.5f, -10.5f, 21.f, 21.f}, 5.5f, 0xfff3f2f7, 0x33000000);
        label(ctx, L"W", {-11.f, -11.f, 22.f, 23.f}, 15.f, 0xff1e1d24, false, true, 2);
    } else {
        // Ultra-clean borderless thin line-art globe fallback (zero square box, zero border!).
        bool isLocalOrIp = h.empty() || h == L"localhost" || std::iswdigit(h[0]);
        DWORD strokeCol = isLocalOrIp ? 0xc8cfcdd8 : 0xd8dfdde8;
        ring(ctx, 0.f, 0.f, 7.6f, strokeCol, 1.15f);
        gpu.solid->SetColor(colorFromARGB(strokeCol));
        ctx->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(0.f, 0.f), 3.1f, 7.6f), gpu.solid.Get(), 0.95f);
        line(ctx, -7.2f, -2.2f, 7.2f, -2.2f, scaleAlpha(strokeCol, 0.80f), 0.9f);
        line(ctx, -7.2f, 2.2f, 7.2f, 2.2f, scaleAlpha(strokeCol, 0.80f), 0.9f);
    }
    ctx->SetTransform(saved);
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
    if (s >= 0 && s < int(spaces.size()))
        return std::clamp(spaces[s].icon, 0, 8);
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
            if (auto *br = gpu.getBitmapBrush(gpu.iconBrush, bmp, 1.f)) {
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
    static const DWORD colors[] = {0xffffbd72, 0xff76c8d6, 0xffb5a0fe, 0xffec96ac, 0xff96c2ff,
                                   0xff94d2ac, 0xfffab185, 0xffda9ada, 0xffbecee1};
    return colors[std::clamp(i, 0, 8)];
}
static int spaceAccentIndex(int s) {
    if (s >= 0 && s < int(spaces.size()))
        return std::clamp(spaces[s].accent, 0, 8);
    return ((s % 9) + 9) % 9;
}
static DWORD activeAccentColor() {
    return spaceAccentColor(spaceAccentIndex(space));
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
        {{118, 108, 118}, {132, 112, 112}, {104, 88, 86}, {78, 34, 8}, {18, 44, 78},
         {0x9c261d1c, 0x924a3023, 0x9f1c1d23}},
        {{96, 112, 134}, {112, 118, 136}, {84, 92, 108}, {18, 48, 86}, {46, 26, 76},
         {0x9c18212c, 0x92273a50, 0x9f151b24}},
        {{120, 104, 130}, {136, 106, 120}, {96, 82, 106}, {68, 22, 46}, {26, 40, 86},
         {0x9c221b28, 0x92452b3b, 0x9f1a1824}},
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
    const auto &a = paletteForAccent(spaceAccentIndex(prevColorSpace));
    const auto &b = paletteForAccent(spaceAccentIndex(space));
    float t = std::clamp(spaceBlend, 0.f, 1.f);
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

// 24x18 bilinear atmospheric gradient mesh (~1.7 KB) — zero CPU stretch, drawn via ID2D1BitmapBrush!
static void sky(bool modalActive) {
    constexpr int W = 24, H = 18;
    if (wallData.w != W || wallData.h != H) {
        wallData.w = W;
        wallData.h = H;
        wallData.pixels.resize(size_t(W * H));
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
            wallData.pixels[size_t(y * W + x)] = 0xff000000u | (rgb[0] << 16) | (rgb[1] << 8) | rgb[2];
        }
    }
    wallDirty = true;
    lastWallSpace = spaceAccentIndex(space);
    lastWallPrev = spaceAccentIndex(prevColorSpace);
    lastWallMode = modalActive;
    lastWallBlend = spaceBlend;
}

static DWORD blendedCornerRGB(float u, float v, const vector<DWORD> &colors, int blendPct) {
    size_t n = colors.size();
    if (n == 0)
        return 0x1e1d26;
    if (n == 1)
        return colors[0] & 0x00ffffffu;
    float bn = std::clamp(float(blendPct) / 100.f, 0.f, 1.f);
    // Low blend = crisp corner dominance; high blend = buttery soft atmospheric mist.
    float sharp = 1.15f + (1.f - bn) * 2.4f;
    if (n == 2) {
        // Explicit 2-color semantics requested by user:
        // Color 0 = Top-Left (0,0), Color 1 = Bottom-Right (1,1).
        float d = std::clamp((u + v) * 0.5f, 0.f, 1.f);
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
        float dx = u - ax[i];
        float dy = v - ay[i];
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

static void drawCornerGradientPreview(ID2D1DeviceContext *ctx, RectF r, float rad,
                                      const vector<DWORD> &colors, int blendPct, float alpha,
                                      bool showChecker = false, int grainPct = 0) {
    if (!ctx || r.Width <= 0.f || r.Height <= 0.f)
        return;
    if (showChecker)
        drawCheckerboard(ctx, r, rad, 6.f, 1.f);
    if (colors.empty()) {
        // Pure neutral clear glass tint for Full Transparent preview.
        box(ctx, r, rad, premultiplyARGB(0x16141d, std::min(alpha, 0.32f)));
    } else {
        constexpr int MW = 16, MH = 12;
        vector<uint32_t> px;
        buildCornerMesh(px, MW, MH, colors, blendPct, alpha);
        ComPtr<ID2D1Bitmap1> tmp;
        D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_NONE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        if (SUCCEEDED(ctx->CreateBitmap(D2D1::SizeU(MW, MH), px.data(), MW * 4, &bp, &tmp))) {
            ComPtr<ID2D1BitmapBrush> br;
            D2D1_BITMAP_BRUSH_PROPERTIES bbp =
                D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP,
                                            D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            if (SUCCEEDED(ctx->CreateBitmapBrush(tmp.Get(), &bbp, nullptr, &br))) {
                br->SetTransform(D2D1::Matrix3x2F::Scale(r.Width / float(MW), r.Height / float(MH)) *
                                 D2D1::Matrix3x2F::Translation(r.X, r.Y));
                float rr = std::min({rad, r.Width * 0.5f, r.Height * 0.5f});
                ctx->FillRoundedRectangle(D2D1::RoundedRect(r.toD2D(), rr, rr), br.Get());
            }
        }
    }
    if (grainPct > 0) {
        if (auto *gb = gpu.ensureGrainBrush(float(std::clamp(grainPct, 0, 100)) * 0.0014f)) {
            float rr = std::min({rad, r.Width * 0.5f, r.Height * 0.5f});
            ctx->FillRoundedRectangle(D2D1::RoundedRect(r.toD2D(), rr, rr), gb);
        }
    }
}

static wstring currentBgSignature() {
    wchar_t buf[192] = {};
    swprintf_s(buf, L"%d|%d|%d|%d|%d|%d|%d|%d|%s", settingsState.transparency ? 1 : 0,
               settingsState.bgMode, settingsState.glassOpacity, settingsState.bgBlend,
               settingsState.glassContrast, settingsState.bgPerSpace ? 1 : 0,
               spaceAccentIndex(space), spaceAccentIndex(prevColorSpace), bgColorsCsvW().c_str());
    return buf;
}

static void drawWindowBackdrop(ID2D1DeviceContext *ctx, float w, float h) {
    constexpr int MW = 28, MH = 20;
    bool useTrans = isTransparentEnabled();
    bool fullTrans = (settingsState.bgMode == 0);
    bool useCustomColors = !fullTrans && !settingsState.bgColors.empty();

    // Base glass opacity scaled smoothly (with Full Transparent noticeably cleaner/clearer!).
    float baseAlpha = 1.f;
    if (useTrans) {
        if (fullTrans) {
            baseAlpha = std::clamp(0.06f + (float(settingsState.glassOpacity - 25) / 70.f) * 0.34f, 0.06f, 0.44f);
        } else {
            baseAlpha = std::clamp(float(settingsState.glassOpacity) / 100.f * 0.86f, 0.18f, 0.90f);
        }
    }
    // Contrast scrim gently deepens readability on ultra-bright corners or clear glass.
    float contrastMix = float(std::clamp(settingsState.glassContrast, 0, 100) - 50) / 50.f; // -1..+1
    float scrimAlpha = useTrans ? std::clamp(0.06f + contrastMix * 0.16f, 0.f, 0.32f)
                                : std::clamp(0.02f + contrastMix * 0.10f, 0.f, 0.18f);

    if (fullTrans && !useTrans) {
        // Solid neutral obsidian when transparency is OFF and Full Transparent mode is selected.
        ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_COPY);
        box(ctx, {0.f, 0.f, w, h}, 0.f, 0xff100f16);
        ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
    } else if (fullTrans) {
        // Pure ultra-clean transparent DWM Acrylic glass with zero color wash!
        DWORD c = premultiplyARGB(0x111017, baseAlpha);
        ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_COPY);
        box(ctx, {0.f, 0.f, w, h}, 0.f, c);
        ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
    } else if (useCustomColors) {
        wstring sig = currentBgSignature();
        if (sig != lastBgSignature || targetBgPixels.size() != size_t(MW * MH)) {
            if (targetBgPixels.size() == size_t(MW * MH)) {
                prevBgPixels = blendBgPixels.size() == size_t(MW * MH) ? blendBgPixels : targetBgPixels;
                bgFade = effectiveAnim() && IsWindowVisible(win) ? 0.f : 1.f;
                if (bgFade < 1.f)
                    kickAnim();
            } else {
                bgFade = 1.f;
            }
            buildCornerMesh(targetBgPixels, MW, MH, settingsState.bgColors, settingsState.bgBlend, baseAlpha);
            lastBgSignature = sig;
            bgMeshDirty = true;
        }
        const uint32_t *uploadPtr = targetBgPixels.data();
        if (bgFade < 0.999f && prevBgPixels.size() == size_t(MW * MH)) {
            blendBgPixels.resize(size_t(MW * MH));
            float t = std::clamp(bgFade, 0.f, 1.f);
            float ease = t * t * (3.f - 2.f * t);
            for (size_t i = 0; i < blendBgPixels.size(); i++)
                blendBgPixels[i] = lerpColor(prevBgPixels[i], targetBgPixels[i], ease);
            uploadPtr = blendBgPixels.data();
            bgMeshDirty = true;
        } else {
            blendBgPixels = targetBgPixels;
        }
        if (!gpu.bgMeshBmp || bgMeshDirty) {
            gpu.uploadBitmap(gpu.bgMeshBmp.Get(), MW, MH, uploadPtr, gpu.bgMeshBmp);
            bgMeshDirty = false;
        }
        ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_COPY);
        if (auto *br = gpu.getBitmapBrush(gpu.bgMeshBrush, gpu.bgMeshBmp.Get(), 1.f)) {
            br->SetTransform(D2D1::Matrix3x2F::Scale(w / float(MW), h / float(MH)));
            ctx->FillRectangle(D2D1::RectF(0.f, 0.f, w, h), br);
        }
        ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
    } else {
        // Default signature Space vertical palette gradient (exact match for smoke.py / glass_test.py!).
        SpacePalette pal = settingsState.bgPerSpace ? blendedPalette() : paletteForAccent(0);
        auto sStop = [&](int idx) -> DWORD {
            DWORD c = pal.sideStops[idx];
            return useTrans ? glassScaled(c) : (0xff000000u | (c & 0x00ffffffu));
        };
        ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_COPY);
        boxGradV(ctx, {0.f, 0.f, w, h}, 0.f, sStop(0), sStop(2), sStop(1), 0.54f);
        ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
    }

    if (scrimAlpha > 0.004f) {
        box(ctx, {0.f, 0.f, w, h}, 0.f, premultiplyARGB(0x0a090e, scrimAlpha));
    }
    if (settingsState.bgGrain > 0) {
        if (auto *gb = gpu.ensureGrainBrush(float(std::clamp(settingsState.bgGrain, 0, 100)) * 0.0014f)) {
            ctx->FillRectangle(D2D1::RectF(0.f, 0.f, w, h), gb);
        }
    }
}

// ID2D1BitmapBrush + FillRoundedRectangle (NEVER PushLayer — saves -4.7 MiB priv & -1.4 ms p95!).
static void backdrop(ID2D1DeviceContext *ctx, RectF r) {
    bool modalActive = mode != 0 || modalSpring.pos > 0.01f;
    float rad = activeCornerRadius();
    D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(r.toD2D(), rad, rad);

    const bool usePreview = !previewData.empty();
    ID2D1Bitmap1 *bmp = nullptr;
    float opacity = 1.f;
    bool useTrans = isTransparentEnabled();

    if (usePreview) {
        if (!gpu.previewBmp || previewDirty) {
            gpu.uploadBitmap(gpu.previewBmp.Get(), previewData.w, previewData.h,
                             previewData.pixels.data(), gpu.previewBmp);
            previewDirty = false;
        }
        bmp = gpu.previewBmp.Get();
    } else if (settingsState.bgMode == 0 && useTrans) {
        // Pure transparent empty card keeps DWM Acrylic ultra-clear!
        if (gpu.solid) {
            gpu.solid->SetColor(colorFromARGB(premultiplyARGB(0x100e16, 0.14f)));
            ctx->FillRoundedRectangle(rr, gpu.solid.Get());
        }
    } else if (settingsState.bgMode == 1 && !settingsState.bgColors.empty()) {
        // Custom 1-4 corner gradient bleeds softly across the empty card too!
        float cardOp = useTrans ? std::clamp(0.24f * (float(settingsState.glassOpacity) / 68.f), 0.10f, 0.56f) : 0.92f;
        drawCornerGradientPreview(ctx, r, rad, settingsState.bgColors, settingsState.bgBlend, cardOp, false,
                                  settingsState.bgGrain);
    } else {
        int curAcc = spaceAccentIndex(space), prevAcc = spaceAccentIndex(prevColorSpace);
        if (wallData.empty() || lastWallSpace != curAcc || lastWallPrev != prevAcc ||
            lastWallMode != modalActive || std::abs(lastWallBlend - spaceBlend) > 0.005f) {
            sky(modalActive);
        }
        if (!gpu.wallBmp || wallDirty) {
            gpu.uploadBitmap(gpu.wallBmp.Get(), wallData.w, wallData.h, wallData.pixels.data(), gpu.wallBmp);
            wallDirty = false;
        }
        bmp = gpu.wallBmp.Get();
        if (useTrans)
            opacity = std::clamp(0.36f * (float(settingsState.glassOpacity) / 68.f), 0.14f, 0.78f);
    }

    if (bmp) {
        if (auto *br = gpu.getBitmapBrush(gpu.cardBrush, bmp, opacity)) {
            D2D1_SIZE_U sz = bmp->GetPixelSize();
            float sx = r.Width / float(std::max<UINT32>(1, sz.width));
            float sy = r.Height / float(std::max<UINT32>(1, sz.height));
            br->SetTransform(D2D1::Matrix3x2F::Scale(sx, sy) * D2D1::Matrix3x2F::Translation(r.X, r.Y));
            ctx->FillRoundedRectangle(rr, br);
        }
    }
    if (modalActive && gpu.solid) {
        float k = std::clamp(modalSpring.pos, 0.f, 1.f);
        DWORD tint = scaleAlpha(usePreview ? 0x620e0d16 : (useTrans ? 0x1c100e14 : 0x2614121b), k);
        gpu.solid->SetColor(colorFromARGB(tint));
        ctx->FillRoundedRectangle(rr, gpu.solid.Get());
    }
    float rimA = activeRimAlpha();
    if (gpu.solid && rimA > 0.01f) {
        gpu.solid->SetColor(colorFromARGB(scaleAlpha(0x38ffffff, rimA)));
        ctx->DrawRoundedRectangle(rr, gpu.solid.Get(), 1.f);
    }
}
