#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <psapi.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <numeric>
#include <string>
#include <vector>

using namespace Gdiplus;

namespace {

constexpr float kLogicalW = 1280.f;
constexpr float kLogicalH = 800.f;
constexpr float kDpi = 1.25f;
constexpr int kPhysW = 1600;
constexpr int kPhysH = 1000;
constexpr float kSideW = 240.f;
constexpr float kCornerRad = 11.f;

constexpr DWORD kWhite = 0xfff6f5fa;
constexpr DWORD kMuted = 0xffb3b1c0;
constexpr DWORD kDim = 0xff8a8899;
constexpr DWORD kAccent = 0xffffbd72;

struct MemSnap {
    double privMiB = 0.0;
    double wsMiB = 0.0;
};

MemSnap getMem() {
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    if (K32GetProcessMemoryInfo(GetCurrentProcess(),
                                reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&pmc), sizeof(pmc))) {
        return {pmc.PrivateUsage / (1024.0 * 1024.0), pmc.WorkingSetSize / (1024.0 * 1024.0)};
    }
    return {};
}

uint64_t filetimeToU64(const FILETIME &ft) {
    return (uint64_t(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

struct Stats {
    double avg = 0, p50 = 0, p95 = 0, minV = 0, maxV = 0;
};

Stats calcStats(std::vector<double> v) {
    Stats s{};
    if (v.empty())
        return s;
    std::sort(v.begin(), v.end());
    s.minV = v.front();
    s.maxV = v.back();
    s.avg = std::accumulate(v.begin(), v.end(), 0.0) / double(v.size());
    s.p50 = v[v.size() / 2];
    size_t idx95 = std::min(v.size() - 1, size_t(std::ceil(double(v.size()) * 0.95)) - 1);
    s.p95 = v[idx95];
    return s;
}

struct CachedFont {
    int familyId;
    int sizeKey;
    bool bold;
    std::unique_ptr<Font> font;
};

struct GdiChrome {
    std::vector<CachedFont> fontCache;
    std::unique_ptr<StringFormat> fmtLeft, fmtCenter;
    std::unique_ptr<Bitmap> wall;
    std::unique_ptr<Bitmap> shadow;

    Font *getFont(int familyId, float sz, bool bold) {
        int key = std::max(4, int(std::round(sz * 4.f)));
        for (auto &e : fontCache) {
            if (e.familyId == familyId && e.sizeKey == key && e.bold == bold)
                return e.font.get();
        }
        const wchar_t *name = familyId == 1 ? L"Segoe MDL2 Assets" : L"Segoe UI";
        auto f = std::make_unique<Font>(name, float(key) * 0.25f,
                                        bold ? FontStyleBold : FontStyleRegular, UnitPixel);
        auto *raw = f.get();
        fontCache.push_back({familyId, key, bold, std::move(f)});
        return raw;
    }

    StringFormat *getFmt(bool center) {
        auto &ptr = center ? fmtCenter : fmtLeft;
        if (!ptr) {
            ptr = std::make_unique<StringFormat>();
            ptr->SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsNoClip);
            ptr->SetTrimming(StringTrimmingEllipsisCharacter);
            ptr->SetLineAlignment(StringAlignmentCenter);
            if (center)
                ptr->SetAlignment(StringAlignmentCenter);
        }
        return ptr.get();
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

    static void box(Graphics &g, RectF r, float rad, DWORD fill, DWORD edge = 0) {
        GraphicsPath p;
        rounded(p, r, rad);
        if (fill & 0xff000000) {
            SolidBrush b(fill);
            g.FillPath(&b, &p);
        }
        if (edge & 0xff000000) {
            Pen pen(edge, 1.f);
            g.DrawPath(&pen, &p);
        }
    }

    static void topSheen(Graphics &g, RectF r, float rad, DWORD c = 0x1cffffff) {
        float inset = std::min(rad * 0.72f, r.Width * 0.18f);
        Pen pen(c, 1.f);
        pen.SetStartCap(LineCapRound);
        pen.SetEndCap(LineCapRound);
        g.DrawLine(&pen, r.X + inset, r.Y + 0.75f, r.GetRight() - inset, r.Y + 0.75f);
    }

    static void dot(Graphics &g, float x, float y, float rad, DWORD c) {
        SolidBrush b(c);
        g.FillEllipse(&b, x - rad, y - rad, rad * 2.f, rad * 2.f);
    }

    void label(Graphics &g, const wchar_t *s, RectF r, float sz, DWORD c, bool bold = false,
               bool center = false, int familyId = 0) {
        SolidBrush b(c);
        g.DrawString(s, int(wcslen(s)), getFont(familyId, sz, bold), r, getFmt(center), &b);
    }

    void glyph(Graphics &g, const wchar_t *s, float x, float y, float sz, DWORD c) {
        label(g, s, {x - 15.f, y - 15.f, 30.f, 30.f}, sz, c, false, true, 1);
    }

    void initResources() {
        // 24x18 atmospheric card wallpaper mesh (exact math from drawing.hpp::sky()).
        constexpr int W = 24, H = 18;
        wall = std::make_unique<Bitmap>(W, H, PixelFormat32bppPARGB);
        BitmapData pixels{};
        Rect bounds(0, 0, W, H);
        wall->LockBits(&bounds, ImageLockModeWrite, PixelFormat32bppPARGB, &pixels);
        const float topC[3] = {118, 108, 118};
        const float midC[3] = {132, 112, 112};
        const float botC[3] = {104, 88, 86};
        const float ambC[3] = {78, 34, 8};
        const float cooC[3] = {18, 44, 78};
        for (int y = 0; y < H; y++) {
            auto dst = reinterpret_cast<DWORD *>(static_cast<BYTE *>(pixels.Scan0) + pixels.Stride * y);
            float v = float(y) / float(H - 1);
            for (int x = 0; x < W; x++) {
                float u = float(x) / float(W - 1);
                float amber = expf(-((u - 0.34f) * (u - 0.34f) * 4.8f + (v - 0.82f) * (v - 0.82f) * 6.5f));
                float warmR = expf(-((u - 0.78f) * (u - 0.78f) * 6.0f + (v - 0.86f) * (v - 0.86f) * 7.5f));
                float cool = expf(-((u - 0.72f) * (u - 0.72f) * 4.5f + (v - 0.18f) * (v - 0.18f) * 6.8f));
                float haze = expf(-((u - 0.48f) * (u - 0.48f) * 3.8f + (v - 0.44f) * (v - 0.44f) * 4.5f));
                float vx = (u - 0.5f) * 1.15f, vy = (v - 0.5f) * 1.05f;
                float vig = 1.f - std::min(0.28f, (vx * vx + vy * vy) * 0.42f);
                DWORD rgb[3];
                for (int i = 0; i < 3; i++) {
                    float base = v < 0.5f ? topC[i] + (midC[i] - topC[i]) * (v * 2.f)
                                          : midC[i] + (botC[i] - midC[i]) * ((v - 0.5f) * 2.f);
                    float val = base + ambC[i] * (amber + warmR * 0.45f) + cooC[i] * cool + haze * 14.f;
                    rgb[i] = DWORD(std::clamp(int(std::round(val * vig)), 0, 255));
                }
                dst[x] = 0xff000000u | (rgb[0] << 16) | (rgb[1] << 8) | rgb[2];
            }
        }
        wall->UnlockBits(&pixels);

        // Cached 1/4-res modal shadow bitmap (exact chrome.hpp::ensureModalShadow).
        constexpr int mw = 680, mh = 478, pad = 28;
        int bw = (mw + pad * 2) / 4, bh = (mh + pad * 2) / 4;
        shadow = std::make_unique<Bitmap>(bw, bh, PixelFormat32bppPARGB);
        Graphics g(shadow.get());
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.Clear(Color(0));
        for (int j = 10; j > 0; j--) {
            float t = float(j) / 10.f;
            float d = t * 22.f;
            DWORD a = DWORD(std::clamp(int(std::round(13.f * (1.f - t * 0.65f) * (1.f - t * 0.35f))), 2, 18));
            RectF sr{(float(pad) - d) * 0.25f, (float(pad) - d * 0.45f + 7.f) * 0.25f,
                     (float(mw) + d * 2.f) * 0.25f, (float(mh) + d * 1.6f) * 0.25f};
            box(g, sr, (13.f + d * 0.72f) * 0.25f, (a << 24));
        }
    }

    std::pair<double, double> paintFrame(HDC dc, int frameIdx) {
        auto t0 = std::chrono::steady_clock::now();
        Bitmap buffer(kPhysW, kPhysH, PixelFormat32bppPARGB);
        {
            Graphics g(&buffer);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
            g.ScaleTransform(kDpi, kDpi);
            g.SetCompositingMode(CompositingModeSourceCopy);
            LinearGradientBrush bg(PointF(0, 0), PointF(0.f, kLogicalH), Color(0xff242430), Color(0xff1a1a22));
            Color colors[] = {Color(0x9c261d1c), Color(0x924a3023), Color(0x9f1c1d23)};
            float stops[] = {0.f, 0.54f, 1.f};
            bg.SetInterpolationColors(colors, stops, 3);
            g.FillRectangle(&bg, 0.f, 0.f, kLogicalW, kLogicalH);
            g.SetCompositingMode(CompositingModeSourceOver);

            // Card backdrop with ColorMatrix alpha (exact drawing.hpp::backdrop).
            RectF card{kSideW, 8.f, kLogicalW - kSideW - 8.f, kLogicalH - 16.f};
            GraphicsPath clip;
            rounded(clip, card, kCornerRad);
            auto st = g.Save();
            g.SetClip(&clip, CombineModeIntersect);
            g.SetInterpolationMode(InterpolationModeBilinear);
            ImageAttributes edges;
            edges.SetWrapMode(WrapModeTileFlipXY);
            ColorMatrix cm = {{{1, 0, 0, 0, 0},
                               {0, 1, 0, 0, 0},
                               {0, 0, 1, 0, 0},
                               {0, 0, 0, 0.36f, 0},
                               {0, 0, 0, 0, 1}}};
            edges.SetColorMatrix(&cm);
            g.DrawImage(wall.get(), card, 0.f, 0.f, float(wall->GetWidth()), float(wall->GetHeight()),
                        UnitPixel, &edges);
            SolidBrush dimmer(0x1c100e14);
            g.FillRectangle(&dimmer, card);
            g.Restore(st);
            Pen rim(0x20ffffff, 1.f);
            g.DrawPath(&rim, &clip);

            // Sidebar controls.
            static const DWORD tCols[3] = {0xffff5f57, 0xffffbd2e, 0xff28c840};
            for (int i = 0; i < 3; i++)
                dot(g, 20.f + 20.f * float(i), 26.f, 5.8f, tCols[i]);
            glyph(g, L"\uE700", 96.f, 26.f, 14.5f, 0xffdedde5);
            glyph(g, L"\uE72B", 140.f, 26.f, 14.5f, 0xffdedde5);
            glyph(g, L"\uE72A", 172.f, 26.f, 14.5f, 0xff706f7f);
            glyph(g, L"\uE72C", 206.f, 26.f, 14.5f, 0xffdedde5);

            RectF bar{10.f, 49.f, kSideW - 20.f, 38.f};
            box(g, bar, 10.f, 0x200c090e, 0x16ffffff);
            topSheen(g, bar, 10.f, 0x0cffffff);
            glyph(g, L"\uE72E", 27.f, 68.f, 13.5f, kMuted);
            label(g, L"github.com", {41.f, 49.f, kSideW - 86.f, 37.f}, 13.f, kWhite);
            glyph(g, L"\uEA18", kSideW - 28.f, 68.f, 13.5f, kAccent);
            dot(g, kSideW - 19.f, 59.f, 3.2f, kAccent);

            // 6 Favorites tiles.
            static const wchar_t *favGlyphs[6] = {L"Y", L"G", L"S", L"D", L"R", L"W"};
            static const DWORD favCols[6] = {0xffff1236, 0xfff6f5fa, 0xff1ed760,
                                             0xff6469fa, 0xffff581a, 0xfff3f2f7};
            float fw = (kSideW - 20.f - 14.f) / 3.f;
            for (int i = 0; i < 6; i++) {
                RectF r{10.f + float(i % 3) * (fw + 7.f), 99.f + float(i / 3) * 59.f, fw, 52.f};
                box(g, r, 11.f, 0x1effffff, 0x12ffffff);
                topSheen(g, r, 11.f, 0x16ffffff);
                dot(g, r.X + fw * 0.5f, r.Y + 26.f, 10.f, favCols[i]);
                label(g, favGlyphs[i], {r.X, r.Y + 15.f, fw, 22.f}, 11.f,
                      (i == 1 || i == 5) ? 0xff1e1d24 : kWhite, true, true);
            }

            // Space header + glowing dot.
            float pulse = 0.5f + 0.5f * sinf(float(frameIdx) * 0.1f);
            float top = 225.f;
            dot(g, 21.f, top + 14.f, 8.f + pulse * 2.f,
                (DWORD(std::round(40 + pulse * 25)) << 24) | 0xffbd72);
            dot(g, 21.f, top + 14.f, 5.2f, kAccent);
            label(g, L"Personal", {34.f, top, kSideW - 92.f, 27.f}, 14.f, 0xfff0eef6, true);
            label(g, L"PINNED", {30.f, 261.f, 100.f, 24.f}, 10.f, kDim, true);
            Pen divPen(0x18ffffff, 1.f);
            g.DrawLine(&divPen, 14.f, 290.f, kSideW - 14.f, 290.f);
            label(g, L"TODAY", {14.f, 297.f, 100.f, 20.f}, 10.f, kDim, true);

            // Gliding active tab pill + 5 tabs.
            float pillY = 320.f + (sinf(float(frameIdx) * 0.08f) * 0.5f + 0.5f) * 41.f;
            box(g, {10.f, pillY, kSideW - 20.f, 37.f}, 10.f, 0x26ffffff, 0x16ffffff);
            topSheen(g, {10.f, pillY, kSideW - 20.f, 37.f}, 10.f, 0x1cffffff);

            static const wchar_t *tabTitles[5] = {L"Lumen Desktop — GPU Chrome", L"GitHub · blood-lang",
                                                  L"Speedometer 3.1", L"Direct2D Reference", L"MDN Web Docs"};
            static const DWORD tabCols[5] = {0xffffbd72, 0xfff6f5fa, 0xff76c8d6, 0xffb5a0fe, 0xff94d2ac};
            for (int i = 0; i < 5; i++) {
                float ty = 320.f + float(i) * 41.f;
                dot(g, 28.f, ty + 18.5f, 7.5f, tabCols[i]);
                label(g, tabTitles[i], {45.f, ty, kSideW - 68.f, 36.f}, 13.5f,
                      i == 0 ? kWhite : 0xffcccad6);
            }

            float addY = 320.f + 5.f * 41.f + 3.f;
            box(g, {10.f, addY, kSideW - 20.f, 39.f}, 10.f, 0x1dffffff, 0x16ffffff);
            topSheen(g, {10.f, addY, kSideW - 20.f, 39.f}, 10.f, 0x18ffffff);
            glyph(g, L"\uE710", 28.f, addY + 19.5f, 13.5f, 0xffdad8e4);
            label(g, L"New Tab", {44.f, addY, kSideW - 72.f, 38.f}, 13.5f, 0xffe4e2ec);

            float fy = kLogicalH - 27.f;
            glyph(g, L"\uE713", 25.f, fy, 14.5f, 0xffdedde5);
            static const DWORD spCols[3] = {0xffffbd72, 0xff76c8d6, 0xffb5a0fe};
            for (int i = 0; i < 3; i++) {
                float sx = kSideW * 0.5f + (float(i) - 1.f) * 28.f;
                if (i == 0) {
                    dot(g, sx, fy, 11.f, 0x33ffbd72);
                    Pen rpen(0x80ffbd72, 1.f);
                    g.DrawEllipse(&rpen, sx - 8.5f, fy - 8.5f, 17.f, 17.f);
                }
                dot(g, sx, fy, i == 0 ? 4.8f : 3.4f, i == 0 ? spCols[i] : (spCols[i] & 0x77ffffff));
            }
            glyph(g, L"\uE710", kSideW - 25.f, fy, 14.5f, 0xffdedde5);

            Pen winRim(0x22ffffff, 1.f);
            g.DrawRectangle(&winRim, 0.5f, 0.5f, kLogicalW - 1.f, kLogicalH - 1.f);

            // Command Bar modal + shadow + 7 text rows.
            constexpr float mw = 680.f, mh = 72.f + 58.f * 7.f;
            RectF m{(kLogicalW - mw) * 0.5f, (kLogicalH - mh) * 0.5f, mw, mh};
            if (shadow) {
                g.DrawImage(shadow.get(), RectF(m.X - 28.f, m.Y - 28.f, mw + 56.f, mh + 56.f), 0.f, 0.f,
                            float(shadow->GetWidth()), float(shadow->GetHeight()), UnitPixel);
            }
            GraphicsPath outline;
            rounded(outline, m, 14.f);
            LinearGradientBrush surface(PointF(0, m.Y), PointF(0, m.GetBottom()), Color(0x96141118),
                                        Color(0x820c0a0f));
            Color tones[]{Color(0x96141118), Color(0x8e100d14), Color(0x820c0a0f)};
            float locs[]{0.f, 60.f / m.Height, 1.f};
            surface.SetInterpolationColors(tones, locs, 3);
            g.FillPath(&surface, &outline);
            topSheen(g, {m.X + 2.f, m.Y + 0.5f, m.Width - 4.f, 1.f}, 12.f, 0x26ffffff);
            Pen border(0x36ffffff, 1.f);
            g.DrawPath(&border, &outline);

            glyph(g, L"\uE721", m.X + 29.f, m.Y + 31.f, 17.5f, kMuted);
            label(g, L"Search with DuckDuckGo or enter address",
                  {m.X + 52.f, m.Y + 14.f, mw - 140.f, 34.f}, 17.5f, 0x8fd9d7e4);
            box(g, {m.GetRight() - 74.f, m.Y + 18.f, 56.f, 25.f}, 6.f, 0x12ffffff, 0x1cffffff);
            label(g, L"Ctrl T", {m.GetRight() - 74.f, m.Y + 17.5f, 56.f, 26.f}, 11.5f, kMuted, false, true);
            Pen mdiv(0x20ffffff, 1.f);
            g.DrawLine(&mdiv, m.X + 14.f, m.Y + 60.f, m.GetRight() - 14.f, m.Y + 60.f);

            int selRow = (frameIdx / 12) % 7;
            float selY = m.Y + 66.f + 58.f * float(selRow);
            box(g, {m.X + 8.f, selY, mw - 16.f, 55.f}, 10.f, 0x1dffffff, 0x12ffffff);
            topSheen(g, {m.X + 8.f, selY, mw - 16.f, 55.f}, 10.f, 0x14ffffff);

            static const wchar_t *rNames[7] = {
                L"Switch to tab  ·  Lumen Desktop",   L"GitHub — blood-lang/blood",
                L"Speedometer 3.1 Benchmark",         L"YouTube — Music & Tech",
                L"Spotify — Focus Playlist",          L"Settings  ·  Appearance, Adblock",
                L"Create new space",
            };
            static const wchar_t *rDetails[7] = {
                L"localhost  ·  Active tab",          L"github.com  ·  Recent",
                L"browserbench.org  ·  Favorite",     L"youtube.com  ·  Favorite",
                L"spotify.com  ·  Favorite",          L"Ctrl + ,  ·  Direct2D Preview",
                L"New workspace",
            };
            for (int i = 0; i < 7; i++) {
                float ry = m.Y + 66.f + 58.f * float(i);
                glyph(g, L"\uE774", m.X + 32.f, ry + 27.5f, 17.f, kAccent);
                label(g, rNames[i], {m.X + 57.f, ry + 4.f, mw - 115.f, 24.f}, 14.5f, kWhite, true);
                label(g, rDetails[i], {m.X + 57.f, ry + 27.f, mw - 110.f, 22.f}, 13.f, kMuted);
                if (i == selRow)
                    glyph(g, L"\uE751", m.GetRight() - 33.f, ry + 28.f, 13.5f, kMuted);
            }
        }
        auto t1 = std::chrono::steady_clock::now();
        BitmapData data{};
        Rect bounds(0, 0, kPhysW, kPhysH);
        if (buffer.LockBits(&bounds, ImageLockModeRead, PixelFormat32bppPARGB, &data) == Ok) {
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = data.Stride / 4;
            info.bmiHeader.biHeight = -kPhysH;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            SetDIBitsToDevice(dc, 0, 0, kPhysW, kPhysH, 0, 0, 0, kPhysH, data.Scan0, &info, DIB_RGB_COLORS);
            buffer.UnlockBits(&data);
        }
        auto t2 = std::chrono::steady_clock::now();
        return {std::chrono::duration<double, std::milli>(t1 - t0).count(),
                std::chrono::duration<double, std::milli>(t2 - t1).count()};
    }
};

LRESULT CALLBACK wndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

} // namespace

int main() {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"LumenGdiProto";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"LumenGdiProto",
                                WS_POPUP | WS_CLIPCHILDREN | WS_VISIBLE, 160, 40, kPhysW, kPhysH, nullptr,
                                nullptr, wc.hInstance, nullptr);
    DWM_SYSTEMBACKDROP_TYPE material = DWMSBT_TRANSIENTWINDOW;
    DwmSetWindowAttribute(hwnd, DWMWA_SYSTEMBACKDROP_TYPE, &material, sizeof(material));
    MARGINS margins = {-1, -1, -1, -1};
    DwmExtendFrameIntoClientArea(hwnd, &margins);

    MemSnap memBefore = getMem();
    ULONG_PTR token = 0;
    GdiplusStartupInput gi;
    GdiplusStartup(&token, &gi, nullptr);

    GdiChrome chrome;
    chrome.initResources();
    HDC dc = GetDC(hwnd);

    // Warm-up 10 frames.
    for (int i = 0; i < 10; i++)
        chrome.paintFrame(dc, i);
    MemSnap memWarm = getMem();

    constexpr int N = 100;
    std::vector<double> drawMs, blitMs, totalMs;
    drawMs.reserve(N);
    blitMs.reserve(N);
    totalMs.reserve(N);

    FILETIME ftC0, ftE0, ftK0, ftU0, ftC1, ftE1, ftK1, ftU1;
    GetProcessTimes(GetCurrentProcess(), &ftC0, &ftE0, &ftK0, &ftU0);
    auto wall0 = std::chrono::steady_clock::now();

    for (int i = 0; i < N; i++) {
        auto [d, b] = chrome.paintFrame(dc, i);
        drawMs.push_back(d);
        blitMs.push_back(b);
        totalMs.push_back(d + b);
    }

    auto wall1 = std::chrono::steady_clock::now();
    GetProcessTimes(GetCurrentProcess(), &ftC1, &ftE1, &ftK1, &ftU1);

    double wallSec = std::chrono::duration<double>(wall1 - wall0).count();
    double cpuSec = double((filetimeToU64(ftK1) - filetimeToU64(ftK0)) +
                           (filetimeToU64(ftU1) - filetimeToU64(ftU0))) /
                    1e7;
    double cpuPctOneCore = wallSec > 0 ? (cpuSec / wallSec) * 100.0 : 0.0;

    MemSnap memAfter = getMem();
    Stats sd = calcStats(drawMs);
    Stats sb = calcStats(blitMs);
    Stats st = calcStats(totalMs);

    printf("=== GDI+ (Current Lumen Pattern) Benchmark ===\n");
    printf("Resolution: %dx%d (%.0fx%.0f @ %.2fx DPI)\n", kPhysW, kPhysH, kLogicalW, kLogicalH, kDpi);
    printf("Mem before GDI+:       priv=%.2f MiB  ws=%.2f MiB\n", memBefore.privMiB, memBefore.wsMiB);
    printf("Mem after warmup:      priv=%.2f MiB  ws=%.2f MiB  (delta priv=+%.2f MiB, ws=+%.2f MiB)\n",
           memWarm.privMiB, memWarm.wsMiB, memWarm.privMiB - memBefore.privMiB, memWarm.wsMiB - memBefore.wsMiB);
    printf("Mem after 100 frames:  priv=%.2f MiB  ws=%.2f MiB\n", memAfter.privMiB, memAfter.wsMiB);
    printf("\n[100 frames FULL paint + SetDIBitsToDevice]\n");
    printf("  Draw + Bitmap alloc: avg=%.3f ms  p50=%.3f ms  p95=%.3f ms  min=%.3f  max=%.3f\n",
           sd.avg, sd.p50, sd.p95, sd.minV, sd.maxV);
    printf("  SetDIBitsToDevice:   avg=%.3f ms  p50=%.3f ms  p95=%.3f ms  min=%.3f  max=%.3f\n",
           sb.avg, sb.p50, sb.p95, sb.minV, sb.maxV);
    printf("  Total frame:         avg=%.3f ms  p50=%.3f ms  p95=%.3f ms  min=%.3f  max=%.3f\n",
           st.avg, st.p50, st.p95, st.minV, st.maxV);
    printf("  Throughput: %.1f FPS  |  CPU: %.1f%% (1-core)\n",
           st.avg > 0 ? 1000.0 / st.avg : 0.0, cpuPctOneCore);

    ReleaseDC(hwnd, dc);
    DestroyWindow(hwnd);
    chrome.fontCache.clear();
    chrome.fmtLeft.reset();
    chrome.fmtCenter.reset();
    chrome.wall.reset();
    chrome.shadow.reset();
    GdiplusShutdown(token);
    return 0;
}
