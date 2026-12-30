#pragma once
#include "host.hpp"

constexpr DWORD white = 0xfff6f5fa, muted = 0xffaaa9b7, dim = 0xff858493, accent = 0xffc7b9ff;
static void rounded(GraphicsPath &p, RectF r, float k) {
    float d = std::min({2 * k, r.Width, r.Height});
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
    p.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90);
    p.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90);
    p.CloseFigure();
}
static void box(Graphics &g, RectF r, float radius, DWORD fill, DWORD edge = 0) {
    GraphicsPath p;
    rounded(p, r, radius);
    SolidBrush b(fill);
    g.FillPath(&b, &p);
    if (edge) {
        Pen pen(edge, 1);
        g.DrawPath(&pen, &p);
    }
}
static void dot(Graphics &g, float x, float y, float radius, DWORD color) {
    SolidBrush b(color);
    g.FillEllipse(&b, x - radius, y - radius, radius * 2, radius * 2);
}
static void line(Graphics &g, float x, float y, float x2, float y2, DWORD color, float size = 1) {
    Pen pen(color, size);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    g.DrawLine(&pen, x, y, x2, y2);
}
static void label(Graphics &g, const wstring &s, RectF r, float sz, DWORD c = white, bool bold = false,
                  bool center = false, const wchar_t *font = L"Segoe UI") {
    if (s.empty() || r.Width <= 0)
        return;
    Font f(font, sz, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
    SolidBrush b(c);
    StringFormat fmt;
    fmt.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsNoClip);
    fmt.SetTrimming(StringTrimmingEllipsisCharacter);
    fmt.SetLineAlignment(StringAlignmentCenter);
    if (center)
        fmt.SetAlignment(StringAlignmentCenter);
    g.DrawString(s.c_str(), int(s.size()), &f, r, &fmt, &b);
}
static void glyph(Graphics &g, const wchar_t *s, float x, float y, float sz = 15, DWORD c = white) {
    label(g, s, {x - 15, y - 15, 30, 30}, sz, c, false, true, L"Segoe MDL2 Assets");
}
static void brand(Graphics &g, const wstring &h, float x, float y, float size = 20) {
    auto state = g.Save();
    g.TranslateTransform(x, y);
    g.ScaleTransform(size / 24, size / 24);
    if (h == L"youtube.com") {
        box(g, {-12, -8, 24, 16}, 5, 0xffff1236);
        PointF p[] = {{-2.5f, -4}, {4.5f, 0}, {-2.5f, 4}};
        SolidBrush b(white);
        g.FillPolygon(&b, p, 3);
    } else if (h == L"github.com") {
        dot(g, 0, 0, 11.5f, white);
        SolidBrush b(0xff24242b);
        GraphicsPath p;
        p.AddBezier(-7.f, -1.f, -7.f, -4.f, -8.f, -5.f, -6.f, -7.f);
        p.AddLine(-6.f, -7.f, -3.f, -5.f);
        p.AddLine(3.f, -5.f, 6.f, -7.f);
        p.AddBezier(6.f, -7.f, 8.f, -5.f, 7.f, -4.f, 7.f, -1.f);
        p.AddBezier(7.f, -1.f, 8.f, 7.f, -8.f, 7.f, -7.f, -1.f);
        g.FillPath(&b, &p);
        box(g, {-3, 4, 6, 8}, 2, 0xff24242b);
        Pen pen(0xff24242b, 1.8f);
        g.DrawBezier(&pen, -2, 8, -8, 8, -5, 5, -9, 5);
    } else if (h == L"open.spotify.com") {
        dot(g, 0, 0, 11.5f, 0xff1ed760);
        for (int i = 0; i < 3; i++) {
            Pen pen(0xff10241c, 2.4f - i * .3f);
            pen.SetStartCap(LineCapRound);
            pen.SetEndCap(LineCapRound);
            float top = -4 + i * 4.f;
            g.DrawBezier(&pen, -7.f + i, top, -2.f, top - 1.6f, 3.f, top - 1, 7.f - i, top + 1.6f);
        }
    } else if (h == L"discord.com") {
        dot(g, 0, 0, 11.5f, 0xff6469fa);
        box(g, {-7.7f, -4.7f, 15.4f, 10}, 4.6f, white);
        for (int i : {-1, 1}) {
            line(g, i * 3, -5, i * 6, -4, white, 1.8f);
            dot(g, i * 3, .5f, 1.6f, 0xff6469fa);
            line(g, i * 5, 5, i * 7, 4, white, 2);
        }
    } else if (h == L"reddit.com") {
        dot(g, 0, 0, 11.5f, 0xffff581a);
        line(g, 0, -4, 2, -8, white, 1.5f);
        line(g, 2, -8, 6, -7, white, 1.3f);
        dot(g, 6, -7, 1.7f, white);
        SolidBrush b(white);
        g.FillEllipse(&b, -8, -4, 16, 11);
        for (int i : {-1, 1}) {
            dot(g, i * 7, -1, 2.3f, white);
            dot(g, i * 3, 1, 1.5f, 0xffff581a);
        }
        Pen pen(0xffff581a, 1.1f);
        g.DrawArc(&pen, -3, 2, 6, 3, 15, 150);
    } else if (h == L"chatgpt.com") {
        dot(g, 0, 0, 11.5f, white);
        Pen p(0xff22222c, 1.45f);
        for (int i = 0; i < 6; i++) {
            GraphicsPath path;
            rounded(path, {-5, -8, 9, 12}, 4.5f);
            g.DrawPath(&p, &path);
            g.RotateTransform(60);
        }
    } else {
        DWORD colors[] = {0xff6d65ae, 0xff357e92, 0xff9f5474, 0xff508068, 0xff986a49};
        box(g, {-10, -10, 20, 20}, 6, colors[h.empty() ? 0 : h[0] % 5]);
        label(g, h.empty() ? L"•" : wstring(1, wchar_t(towupper(h[0]))), {-11, -12, 22, 23}, 14, white, true,
              true);
    }
    g.Restore(state);
}

// In the palette, sample only the broad color fields. Bilinear enlargement
// gives the same frosted surface without blurring a full window on each key.
static void sky() {
    int w = mode ? 24 : 660, h = mode ? 18 : 480;
    wall = std::make_unique<Bitmap>(w, h, PixelFormat32bppPARGB);
    BitmapData pixels;
    Rect bounds(0, 0, w, h);
    wall->LockBits(&bounds, ImageLockModeWrite, PixelFormat32bppPARGB, &pixels);
    const int palette[][3] = {{39, 37, 67}, {96, 92, 139}, {218, 142, 146}, {255, 186, 133}, {63, 52, 84}};
    unsigned seed = 39;
    for (int y = 0; y < h; y++) {
        auto dst = reinterpret_cast<DWORD *>(static_cast<BYTE *>(pixels.Scan0) + pixels.Stride * y);
        float v = float(y) / h, t = v * 4;
        int j = int(t);
        for (int x = 0; x < w; x++) {
            float u = float(x) / w;
            float dx = (u - .61f) * 1.375f, dy = v - .57f;
            float d = sqrtf(dx * dx + dy * dy), glow = expf(-d * 4.5f);
            seed = 1664525 * seed + 1013904223;
            float grain = (int(seed >> 24) - 128) * .028f;
            int rgb[3];
            for (int i = 0; i < 3; i++) {
                float value = palette[j][i] + (t - j) * (palette[j + 1][i] - palette[j][i]) +
                              glow * (i == 0   ? 107
                                      : i == 1 ? 70
                                               : 18) -
                              28.f * std::abs(u - .55f) + grain;
                rgb[i] = std::clamp(int(value), 0, 255);
            }
            if (space % 3 == 1)
                std::swap(rgb[0], rgb[2]);
            if (space % 3 == 2)
                std::swap(rgb[1], rgb[2]);
            if (mode) {
                float glow = expf(-((u - .39f) * (u - .39f) * 6 + (v - .75f) * (v - .75f) * 9));
                float cool = expf(-((u - .7f) * (u - .7f) * 6 + (v - .17f) * (v - .17f) * 10));
                const float stone[] = {151, 132, 124};
                const float skyLight[] = {13, 37, 77};
                const float amber[] = {43, -5, -24};
                for (int i = 0; i < 3; i++)
                    rgb[i] = int(.15f * rgb[i] + .85f * stone[i] + skyLight[i] * cool + amber[i] * glow);
            }
            dst[x] = 0xff000000 | (rgb[0] << 16) | (rgb[1] << 8) | rgb[2];
        }
    }
    wall->UnlockBits(&pixels);
    if (mode)
        return;
    Graphics g(wall.get());
    g.ScaleTransform(.6f, .6f);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    for (int i = 0; i < 90; i++) {
        seed = 1664525 * seed + 1013904223;
        dot(g, float(seed % 1100), float((seed >> 12) % 320), .45f + float(i % 4) * .17f, 0x88ffffff);
    }
    for (int i = 15; i > 0; i--)
        dot(g, 671, 456, 46 + float(i * i) * .45f, 0x06ffecd4);
    dot(g, 671, 456, 46, 0xffffefd3);
    for (int k = 0; k < 6; k++) {
        vector<PointF> pts{{0, 800}};
        for (int x = 0; x <= 1100; x += 2) {
            float q = x / 1100.f;
            float h = 499 + 54 * k - std::abs(q - .6f) * 158 + 36 * sinf(q * 7 + k * 1.6f) +
                      20 * sinf(q * 15 + k * 7.f) + 6 * cosf(q * 36 + k) + 2 * sinf(q * 99) +
                      1.2f * cosf(q * 171 + k);
            pts.emplace_back(float(x), h);
        }
        pts.emplace_back(1100, 800);
        DWORD colors[] = {0x76955575, 0x986d4a6b, 0xb5473858, 0xda312b47, 0xee24213a, 0xff181727};
        SolidBrush b(colors[k]);
        g.FillPolygon(&b, pts.data(), int(pts.size()));
    }
}
static void backdrop(Graphics &g, RectF r) {
    GraphicsPath clip;
    rounded(clip, r, 11);
    auto state = g.Save();
    g.SetClip(&clip, CombineModeIntersect);
    if (!preview && (!wall || (wall->GetWidth() == 24) != bool(mode)))
        sky();
    g.SetInterpolationMode(InterpolationModeBilinear);
    auto image = preview ? preview.get() : wall.get();
    ImageAttributes edges;
    edges.SetWrapMode(WrapModeTileFlipXY);
    g.DrawImage(image, r, 0.f, 0.f, float(image->GetWidth()), float(image->GetHeight()), UnitPixel, &edges);
    if (mode) {
        SolidBrush dimmer(preview ? 0x800e0d19 : 0x49171724);
        g.FillRectangle(&dimmer, r);
    }
    g.Restore(state);
}
