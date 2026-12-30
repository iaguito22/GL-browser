#pragma once
#include "favicon_cache.hpp"

constexpr DWORD white = 0xfff6f5fa, muted = 0xffb3b1c0, dim = 0xff8a8899, accent = 0xffc7b9ff;

// Lightweight GDI+ object cache (zero per-call Font/StringFormat churn).
struct CachedFont {
    int familyId;
    int sizeKey;
    bool bold;
    std::unique_ptr<Font> font;
};
static vector<CachedFont> fontCache;
static std::unique_ptr<StringFormat> fmtLeft, fmtCenter, fmtMeasure;
static std::unique_ptr<Bitmap> modalShadowBmp;
static int shadowKeyW = -1, shadowKeyH = -1;

static void resetModalShadow() {
    modalShadowBmp.reset();
    shadowKeyW = shadowKeyH = -1;
}
static void releaseDrawCache() {
    fontCache.clear();
    fmtLeft.reset();
    fmtCenter.reset();
    fmtMeasure.reset();
    resetModalShadow();
}
static Font *cachedFont(int familyId, float sz, bool bold) {
    int key = std::max(4, int(std::round(sz * 4.f)));
    for (auto &entry : fontCache) {
        if (entry.familyId == familyId && entry.sizeKey == key && entry.bold == bold)
            return entry.font.get();
    }
    const wchar_t *name = familyId == 1   ? L"Segoe MDL2 Assets"
                          : familyId == 2 ? L"Georgia"
                          : familyId == 3 ? L"Consolas"
                                          : L"Segoe UI";
    auto f = std::make_unique<Font>(name, float(key) * 0.25f, bold ? FontStyleBold : FontStyleRegular,
                                    UnitPixel);
    auto *raw = f.get();
    if (fontCache.size() < 28)
        fontCache.push_back({familyId, key, bold, std::move(f)});
    else {
        fontCache[0] = {familyId, key, bold, std::move(f)};
        raw = fontCache[0].font.get();
    }
    return raw;
}
static StringFormat *cachedFormat(bool center) {
    if (center) {
        if (!fmtCenter) {
            fmtCenter = std::make_unique<StringFormat>();
            fmtCenter->SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsNoClip);
            fmtCenter->SetTrimming(StringTrimmingEllipsisCharacter);
            fmtCenter->SetLineAlignment(StringAlignmentCenter);
            fmtCenter->SetAlignment(StringAlignmentCenter);
        }
        return fmtCenter.get();
    }
    if (!fmtLeft) {
        fmtLeft = std::make_unique<StringFormat>();
        fmtLeft->SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsNoClip);
        fmtLeft->SetTrimming(StringTrimmingEllipsisCharacter);
        fmtLeft->SetLineAlignment(StringAlignmentCenter);
    }
    return fmtLeft.get();
}
static StringFormat *measureFormat() {
    if (!fmtMeasure) {
        fmtMeasure = std::make_unique<StringFormat>(StringFormat::GenericTypographic());
        fmtMeasure->SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces |
                                   StringFormatFlagsNoClip);
        fmtMeasure->SetLineAlignment(StringAlignmentCenter);
    }
    return fmtMeasure.get();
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
// Scales base translucent colors smoothly with user's Glass Opacity setting (68 = exact reference look!).
static DWORD glassScaled(DWORD c, float extra = 1.f) {
    float k = (float(std::clamp(settingsState.glassOpacity, 25, 95)) / 68.f) * extra;
    return scaleAlpha(c, k);
}
static void rounded(GraphicsPath &p, RectF r, float k) {
    float d = std::min({2.f * k, r.Width, r.Height});
    if (d <= 0.1f) {
        p.AddRectangle(r);
        return;
    }
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
    p.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90);
    p.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90);
    p.CloseFigure();
}
static void box(Graphics &g, RectF r, float radius, DWORD fill, DWORD edge = 0) {
    if (r.Width <= 0.f || r.Height <= 0.f)
        return;
    GraphicsPath p;
    rounded(p, r, radius);
    if (fill & 0xff000000) {
        SolidBrush b(fill);
        g.FillPath(&b, &p);
    }
    if (edge & 0xff000000) {
        Pen pen(edge, 1.f);
        g.DrawPath(&pen, &p);
    }
}
static void topSheen(Graphics &g, RectF r, float radius, DWORD c = 0x1cffffff) {
    if (r.Width <= radius * 1.5f || !(c & 0xff000000))
        return;
    float inset = std::min(radius * 0.72f, r.Width * 0.18f);
    Pen pen(c, 1.f);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    g.DrawLine(&pen, r.X + inset, r.Y + 0.75f, r.GetRight() - inset, r.Y + 0.75f);
}
static void dot(Graphics &g, float x, float y, float radius, DWORD color) {
    SolidBrush b(color);
    g.FillEllipse(&b, x - radius, y - radius, radius * 2.f, radius * 2.f);
}
static void line(Graphics &g, float x, float y, float x2, float y2, DWORD color, float size = 1.f) {
    Pen pen(color, size);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    g.DrawLine(&pen, x, y, x2, y2);
}
static void label(Graphics &g, const wstring &s, RectF r, float sz, DWORD c = white, bool bold = false,
                  bool center = false, int familyId = 0) {
    if (s.empty() || r.Width <= 0.f || !(c & 0xff000000))
        return;
    SolidBrush b(c);
    g.DrawString(s.c_str(), int(s.size()), cachedFont(familyId, sz, bold), r, cachedFormat(center), &b);
}
static void glyph(Graphics &g, const wchar_t *s, float x, float y, float sz = 15.f, DWORD c = white) {
    label(g, s, {x - 15.f, y - 15.f, 30.f, 30.f}, sz, c, false, true, 1);
}

static bool hostIs(const wstring &h, const wchar_t *target) {
    if (h == target)
        return true;
    size_t tl = wcslen(target);
    return h.size() > tl && h[h.size() - tl - 1] == L'.' && h.compare(h.size() - tl, tl, target) == 0;
}

static void brand(Graphics &g, const wstring &h, float x, float y, float size = 20.f) {
    auto state = g.Save();
    g.TranslateTransform(x, y);
    g.ScaleTransform(size / 24.f, size / 24.f);
    if (hostIs(h, L"youtube.com")) {
        box(g, {-12, -8, 24, 16}, 5, 0xffff1236);
        PointF p[] = {{-2.5f, -4}, {4.5f, 0}, {-2.5f, 4}};
        SolidBrush b(white);
        g.FillPolygon(&b, p, 3);
    } else if (hostIs(h, L"github.com")) {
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
    } else if (hostIs(h, L"spotify.com")) {
        dot(g, 0, 0, 11.5f, 0xff1ed760);
        for (int i = 0; i < 3; i++) {
            Pen pen(0xff10241c, 2.4f - i * .3f);
            pen.SetStartCap(LineCapRound);
            pen.SetEndCap(LineCapRound);
            float top = -4 + i * 4.f;
            g.DrawBezier(&pen, -7.f + i, top, -2.f, top - 1.6f, 3.f, top - 1, 7.f - i, top + 1.6f);
        }
    } else if (hostIs(h, L"discord.com")) {
        dot(g, 0, 0, 11.5f, 0xff6469fa);
        box(g, {-7.7f, -4.7f, 15.4f, 10}, 4.6f, white);
        for (int i : {-1, 1}) {
            line(g, i * 3.f, -5.f, i * 6.f, -4.f, white, 1.8f);
            dot(g, i * 3.f, .5f, 1.6f, 0xff6469fa);
            line(g, i * 5.f, 5.f, i * 7.f, 4.f, white, 2.f);
        }
    } else if (hostIs(h, L"reddit.com")) {
        dot(g, 0, 0, 11.5f, 0xffff581a);
        line(g, 0, -4, 2, -8, white, 1.5f);
        line(g, 2, -8, 6, -7, white, 1.3f);
        dot(g, 6, -7, 1.7f, white);
        SolidBrush b(white);
        g.FillEllipse(&b, -8, -4, 16, 11);
        for (int i : {-1, 1}) {
            dot(g, i * 7.f, -1.f, 2.3f, white);
            dot(g, i * 3.f, 1.f, 1.5f, 0xffff581a);
        }
        Pen pen(0xffff581a, 1.1f);
        g.DrawArc(&pen, -3, 2, 6, 3, 15, 150);
    } else if (hostIs(h, L"chatgpt.com")) {
        dot(g, 0, 0, 11.5f, white);
        Pen p(0xff22222c, 1.45f);
        for (int i = 0; i < 6; i++) {
            GraphicsPath path;
            rounded(path, {-5, -8, 9, 12}, 4.5f);
            g.DrawPath(&p, &path);
            g.RotateTransform(60);
        }
    } else if (hostIs(h, L"blood-lang.org")) {
        GraphicsPath drop;
        drop.AddBezier(0.f, -11.5f, 2.f, -7.2f, 8.8f, -1.8f, 8.8f, 3.2f);
        drop.AddArc(-8.8f, -5.6f, 17.6f, 17.6f, 0.f, 180.f);
        drop.AddBezier(-8.8f, 3.2f, -8.8f, -1.8f, -2.f, -7.2f, 0.f, -11.5f);
        drop.CloseFigure();
        LinearGradientBrush fill(PointF(0, -11), PointF(0, 12), Color(0xffff4d6a), Color(0xffbe1236));
        g.FillPath(&fill, &drop);
        Pen sheen(0x55ffb3c1, 1.2f);
        sheen.SetStartCap(LineCapRound);
        sheen.SetEndCap(LineCapRound);
        g.DrawBezier(&sheen, -3.5f, -0.5f, -5.2f, 2.5f, -4.5f, 5.8f, -2.2f, 7.2f);
        dot(g, -2.2f, -2.2f, 1.1f, 0x99ffe0e6);
    } else if (hostIs(h, L"wikipedia.org")) {
        box(g, {-10.5f, -10.5f, 21.f, 21.f}, 5.5f, 0xfff3f2f7, 0x33000000);
        label(g, L"W", {-11.f, -11.f, 22.f, 23.f}, 15.f, 0xff1e1d24, false, true, 2);
    } else {
        DWORD colors[] = {0xff6d65ae, 0xff357e92, 0xff9f5474, 0xff508068, 0xff986a49};
        box(g, {-10, -10, 20, 20}, 6, colors[h.empty() ? 0 : h[0] % 5], 0x22ffffff);
        label(g, h.empty() ? L"•" : wstring(1, wchar_t(towupper(h[0]))), {-11, -12, 22, 23}, 14, white,
              true, true);
    }
    g.Restore(state);
}

static bool isBuiltInBrand(const wstring &h) {
    return hostIs(h, L"youtube.com") || hostIs(h, L"github.com") || hostIs(h, L"spotify.com") ||
           hostIs(h, L"discord.com") || hostIs(h, L"reddit.com") || hostIs(h, L"chatgpt.com") ||
           hostIs(h, L"blood-lang.org") || hostIs(h, L"wikipedia.org");
}

static void drawFaviconOrBrand(Graphics &g, const wstring &h, float x, float y, float size = 20.f) {
    if (!isBuiltInBrand(h)) {
        if (auto *bmp = lookupFavicon(h)) {
            float half = size * 0.5f;
            RectF dst{x - half, y - half, size, size};
            GraphicsPath clip;
            rounded(clip, dst, std::max(3.f, size * 0.22f));
            auto st = g.Save();
            g.SetClip(&clip, CombineModeIntersect);
            g.SetInterpolationMode(InterpolationModeHighQualityBilinear);
            g.DrawImage(bmp, dst, 0.f, 0.f, float(bmp->GetWidth()), float(bmp->GetHeight()), UnitPixel);
            g.Restore(st);
            return;
        }
    }
    brand(g, h, x, y, size);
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
        // 0: Warm smoky plum / amber / cool slate mist (Zen reference photo).
        {{118, 108, 118}, {132, 112, 112}, {104, 88, 86}, {78, 34, 8}, {18, 44, 78},
         {0x9c261d1c, 0x924a3023, 0x9f1c1d23}},
        // 1: Cool slate / midnight indigo / soft mist.
        {{96, 112, 134}, {112, 118, 136}, {84, 92, 108}, {18, 48, 86}, {46, 26, 76},
         {0x9c18212c, 0x92273a50, 0x9f151b24}},
        // 2: Dusk lavender / soft rose / deep plum.
        {{120, 104, 130}, {136, 106, 120}, {96, 82, 106}, {68, 22, 46}, {26, 40, 86},
         {0x9c221b28, 0x92452b3b, 0x9f1a1824}},
        // 3: Rose quartz / dusky coral / velvet plum.
        {{130, 102, 112}, {140, 106, 116}, {98, 78, 88}, {82, 28, 42}, {42, 32, 68},
         {0x9c2a1a22, 0x924c2a36, 0x9f1d1720}},
        // 4: Oceanic azure / twilight steel.
        {{94, 112, 138}, {108, 122, 144}, {78, 94, 116}, {16, 46, 92}, {32, 56, 86},
         {0x9c152030, 0x92223856, 0x9f141a24}},
        // 5: Sage forest / deep pine mist.
        {{98, 118, 110}, {110, 126, 116}, {80, 96, 88}, {22, 64, 46}, {18, 46, 62},
         {0x9c16241f, 0x92233f34, 0x9f141d1b}},
        // 6: Terracotta sunset / burnt sienna mist.
        {{128, 104, 96}, {138, 106, 92}, {102, 78, 72}, {86, 42, 18}, {38, 32, 62},
         {0x9c2a1c17, 0x92503122, 0x9f1e1817}},
        // 7: Orchid dusk / royal violet haze.
        {{118, 98, 128}, {132, 102, 130}, {94, 76, 104}, {64, 24, 68}, {34, 34, 82},
         {0x9c24192a, 0x9243284b, 0x9f1b1622}},
        // 8: Silver fog / graphite minimalism.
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

// 24x18 bilinear atmospheric gradient mesh (~1.7 KB).
static void sky(bool modalActive) {
    constexpr int W = 24, H = 18;
    if (!wall || wall->GetWidth() != W || wall->GetHeight() != H)
        wall = std::make_unique<Bitmap>(W, H, PixelFormat32bppPARGB);
    BitmapData pixels{};
    Rect bounds(0, 0, W, H);
    if (wall->LockBits(&bounds, ImageLockModeWrite, PixelFormat32bppPARGB, &pixels) != Ok)
        return;
    SpacePalette pal = blendedPalette();
    float dimK = modalActive ? 0.86f : 1.0f;
    for (int y = 0; y < H; y++) {
        auto dst = reinterpret_cast<DWORD *>(static_cast<BYTE *>(pixels.Scan0) + pixels.Stride * y);
        float v = float(y) / float(H - 1);
        for (int x = 0; x < W; x++) {
            float u = float(x) / float(W - 1);
            float amber = expf(-((u - 0.34f) * (u - 0.34f) * 4.8f + (v - 0.82f) * (v - 0.82f) * 6.5f));
            float warmRight = expf(-((u - 0.78f) * (u - 0.78f) * 6.0f + (v - 0.86f) * (v - 0.86f) * 7.5f));
            float cool = expf(-((u - 0.72f) * (u - 0.72f) * 4.5f + (v - 0.18f) * (v - 0.18f) * 6.8f));
            float centerHaze = expf(-((u - 0.48f) * (u - 0.48f) * 3.8f + (v - 0.44f) * (v - 0.44f) * 4.5f));
            float vx = (u - 0.5f) * 1.15f, vy = (v - 0.5f) * 1.05f;
            float vig = 1.f - std::min(0.28f, (vx * vx + vy * vy) * 0.42f);
            int rgb[3];
            for (int i = 0; i < 3; i++) {
                float base = v < 0.5f
                                 ? pal.top[i] + (pal.mid[i] - pal.top[i]) * (v * 2.f)
                                 : pal.mid[i] + (pal.bot[i] - pal.mid[i]) * ((v - 0.5f) * 2.f);
                float value = base + pal.amber[i] * (amber + warmRight * 0.45f) + pal.cool[i] * cool +
                              centerHaze * 14.f;
                rgb[i] = std::clamp(int(std::round(value * vig * dimK)), 0, 255);
            }
            dst[x] = 0xff000000 | (rgb[0] << 16) | (rgb[1] << 8) | rgb[2];
        }
    }
    wall->UnlockBits(&pixels);
    lastWallSpace = spaceAccentIndex(space);
    lastWallPrev = spaceAccentIndex(prevColorSpace);
    lastWallMode = modalActive;
    lastWallBlend = spaceBlend;
}

static void backdrop(Graphics &g, RectF r) {
    bool modalActive = mode != 0 || modalSpring.pos > 0.01f;
    float rad = activeCornerRadius();
    GraphicsPath clip;
    rounded(clip, r, rad);
    auto state = g.Save();
    g.SetClip(&clip, CombineModeIntersect);
    int curAcc = spaceAccentIndex(space), prevAcc = spaceAccentIndex(prevColorSpace);
    if (!preview && (!wall || lastWallSpace != curAcc || lastWallPrev != prevAcc ||
                     lastWallMode != modalActive || std::abs(lastWallBlend - spaceBlend) > 0.005f)) {
        sky(modalActive);
    }
    g.SetInterpolationMode(InterpolationModeBilinear);
    auto image = preview ? preview.get() : wall.get();
    ImageAttributes edges;
    edges.SetWrapMode(WrapModeTileFlipXY);
    if (!preview && glass) {
        float cardAlpha = std::clamp(0.36f * (float(settingsState.glassOpacity) / 68.f), 0.14f, 0.78f);
        ColorMatrix cm = {{{1, 0, 0, 0, 0},
                           {0, 1, 0, 0, 0},
                           {0, 0, 1, 0, 0},
                           {0, 0, 0, cardAlpha, 0},
                           {0, 0, 0, 0, 1}}};
        edges.SetColorMatrix(&cm);
    }
    g.DrawImage(image, r, 0.f, 0.f, float(image->GetWidth()), float(image->GetHeight()), UnitPixel, &edges);
    if (modalActive) {
        float k = std::clamp(modalSpring.pos, 0.f, 1.f);
        DWORD tint = scaleAlpha(preview ? 0x620e0d16 : (glass ? 0x1c100e14 : 0x2614121b), k);
        SolidBrush dimmer(tint);
        g.FillRectangle(&dimmer, r);
    }
    g.Restore(state);
    Pen rim(0x20ffffff, 1.f);
    g.DrawPath(&rim, &clip);
}
