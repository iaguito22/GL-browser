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
#include <dwmapi.h>
#include <d3d11_1.h>
#include <dxgi1_4.h>
#include <d2d1_1.h>
#include <dwrite.h>
#include <dcomp.h>
#include <wrl/client.h>
#include <psapi.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numeric>
#include <string>
#include <vector>

using Microsoft::WRL::ComPtr;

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

D2D1_COLOR_F colorFromARGB(DWORD c, float alphaScale = 1.f) {
    float a = float((c >> 24) & 0xff) / 255.f * alphaScale;
    float r = float((c >> 16) & 0xff) / 255.f;
    float g = float((c >> 8) & 0xff) / 255.f;
    float b = float(c & 0xff) / 255.f;
    return D2D1::ColorF(r, g, b, std::clamp(a, 0.f, 1.f));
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

struct FormatKey {
    int familyId;
    int sizeKey;
    bool bold;
    bool center;
    ComPtr<IDWriteTextFormat> fmt;
};

struct D2DChrome {
    HWND hwnd = nullptr;
    HWND childPanel = nullptr;
    bool showChild = false;
    bool showModal = true;
    bool deviceLost = false;
    bool isWarp = false;
    std::string adapterName;
    double dedicatedVramMiB = 0.0;

    ComPtr<ID3D11Device> d3dDevice;
    ComPtr<ID3D11DeviceContext> d3dCtx;
    ComPtr<IDXGIAdapter3> adapter3;
    ComPtr<IDXGIFactory2> dxgiFactory;
    ComPtr<IDXGISwapChain1> swapChain;
    ComPtr<ID3D11Query> eventQuery;

    ComPtr<ID2D1Factory1> d2dFactory;
    ComPtr<ID2D1Device> d2dDevice;
    ComPtr<ID2D1DeviceContext> d2dCtx;
    ComPtr<ID2D1Bitmap1> targetBmp;
    ComPtr<ID2D1SolidColorBrush> solid;
    ComPtr<ID2D1LinearGradientBrush> sideBrush;
    ComPtr<ID2D1LinearGradientBrush> modalBrush;
    ComPtr<ID2D1Bitmap1> wallBmp;
    ComPtr<ID2D1BitmapBrush> wallBrush;
    ComPtr<ID2D1Bitmap1> shadowBmp;
    ComPtr<ID2D1RoundedRectangleGeometry> cardClipGeom;
    bool useBitmapBrush = true;

    ComPtr<IDWriteFactory> dwrite;
    std::vector<FormatKey> formats;

    ComPtr<IDCompositionDevice> dcomp;
    ComPtr<IDCompositionTarget> dcompTarget;
    ComPtr<IDCompositionVisual> dcompVisual;

    int curW = 0, curH = 0;

    double queryVramMiB() const {
        if (!adapter3)
            return 0.0;
        DXGI_QUERY_VIDEO_MEMORY_INFO info{};
        if (SUCCEEDED(adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info)))
            return double(info.CurrentUsage) / (1024.0 * 1024.0);
        return 0.0;
    }

    bool init(HWND w, int physW, int physH) {
        hwnd = w;
        curW = physW;
        curH = physH;

        UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0,
                                      D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
        D3D_FEATURE_LEVEL got{};
        HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels,
                                       ARRAYSIZE(levels), D3D11_SDK_VERSION, &d3dDevice, &got, &d3dCtx);
        if (FAILED(hr)) {
            isWarp = true;
            hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, levels,
                                   ARRAYSIZE(levels), D3D11_SDK_VERSION, &d3dDevice, &got, &d3dCtx);
            if (FAILED(hr))
                return false;
        }
        auto logStep = [&](const char *name) {
            MemSnap m = getMem();
            printf("  [init] %-22s priv=%6.2f MiB  ws=%6.2f MiB\n", name, m.privMiB, m.wsMiB);
        };
        logStep("after D3D11Device");

        // Sync query for honest GPU completion measurement.
        D3D11_QUERY_DESC qd{};
        qd.Query = D3D11_QUERY_EVENT;
        d3dDevice->CreateQuery(&qd, &eventQuery);

        ComPtr<IDXGIDevice> dxgiDevice;
        if (FAILED(d3dDevice.As(&dxgiDevice)))
            return false;

        ComPtr<IDXGIAdapter> adapter;
        if (SUCCEEDED(dxgiDevice->GetAdapter(&adapter))) {
            DXGI_ADAPTER_DESC desc{};
            if (SUCCEEDED(adapter->GetDesc(&desc))) {
                char buf[256] = {};
                WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, buf, sizeof(buf) - 1, nullptr, nullptr);
                adapterName = buf;
                dedicatedVramMiB = double(desc.DedicatedVideoMemory) / (1024.0 * 1024.0);
            }
            adapter.As(&adapter3);
            if (FAILED(adapter->GetParent(IID_PPV_ARGS(&dxgiFactory))))
                return false;
        } else {
            return false;
        }

        D2D1_FACTORY_OPTIONS opts{};
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &opts,
                                     reinterpret_cast<void **>(d2dFactory.GetAddressOf()))))
            return false;
        if (FAILED(d2dFactory->CreateDevice(dxgiDevice.Get(), &d2dDevice)))
            return false;
        if (FAILED(d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &d2dCtx)))
            return false;
        logStep("after D2D1DeviceCtx");
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                       reinterpret_cast<IUnknown **>(dwrite.GetAddressOf()))))
            return false;
        logStep("after DWriteFactory");

        // Swap chain for DirectComposition with true premultiplied per-pixel alpha.
        DXGI_SWAP_CHAIN_DESC1 scd{};
        scd.Width = UINT(physW);
        scd.Height = UINT(physH);
        scd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        scd.Stereo = FALSE;
        scd.SampleDesc.Count = 1;
        scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        scd.BufferCount = 2;
        scd.Scaling = DXGI_SCALING_STRETCH;
        scd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        scd.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
        if (FAILED(dxgiFactory->CreateSwapChainForComposition(d3dDevice.Get(), &scd, nullptr, &swapChain)))
            return false;
        logStep("after SwapChain(2x)");

        // DirectComposition target with topmost=FALSE so child WebView2 HWNDs sit cleanly ABOVE chrome!
        if (FAILED(DCompositionCreateDevice(dxgiDevice.Get(), IID_PPV_ARGS(&dcomp))))
            return false;
        if (FAILED(dcomp->CreateTargetForHwnd(hwnd, FALSE, &dcompTarget)))
            return false;
        if (FAILED(dcomp->CreateVisual(&dcompVisual)))
            return false;
        if (FAILED(dcompVisual->SetContent(swapChain.Get())))
            return false;
        if (FAILED(dcompTarget->SetRoot(dcompVisual.Get())))
            return false;
        if (FAILED(dcomp->Commit()))
            return false;
        logStep("after DComp Commit");

        if (!bindBackBuffer())
            return false;
        if (!createResources())
            return false;
        return true;
    }

    bool bindBackBuffer() {
        ComPtr<IDXGISurface> surface;
        if (FAILED(swapChain->GetBuffer(0, IID_PPV_ARGS(&surface))))
            return false;
        D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            96.f * kDpi, 96.f * kDpi);
        if (FAILED(d2dCtx->CreateBitmapFromDxgiSurface(surface.Get(), &bp, &targetBmp)))
            return false;
        d2dCtx->SetTarget(targetBmp.Get());
        d2dCtx->SetDpi(96.f * kDpi, 96.f * kDpi);
        d2dCtx->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        d2dCtx->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        return true;
    }

    bool resize(int physW, int physH) {
        if (physW <= 0 || physH <= 0 || (physW == curW && physH == curH))
            return true;
        d2dCtx->SetTarget(nullptr);
        targetBmp.Reset();
        HRESULT hr = swapChain->ResizeBuffers(0, UINT(physW), UINT(physH), DXGI_FORMAT_UNKNOWN, 0);
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
            deviceLost = true;
            return false;
        }
        if (FAILED(hr))
            return false;
        curW = physW;
        curH = physH;
        return bindBackBuffer();
    }

    bool createResources() {
        if (FAILED(d2dCtx->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &solid)))
            return false;

        // Sidebar atmospheric gradient stops matching paletteForAccent(0) in drawing.hpp.
        D2D1_GRADIENT_STOP sStops[3] = {
            {0.00f, colorFromARGB(0x9c261d1c)},
            {0.54f, colorFromARGB(0x924a3023)},
            {1.00f, colorFromARGB(0x9f1c1d23)},
        };
        ComPtr<ID2D1GradientStopCollection> ssc;
        if (FAILED(d2dCtx->CreateGradientStopCollection(sStops, 3, &ssc)))
            return false;
        if (FAILED(d2dCtx->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, 0), D2D1::Point2F(0, kLogicalH)),
                ssc.Get(), &sideBrush)))
            return false;

        // Frosted Command Bar gradient matching glassScaled(0x96141118 / 0x8e100d14 / 0x820c0a0f).
        D2D1_GRADIENT_STOP mStops[3] = {
            {0.00f, colorFromARGB(0x96141118)},
            {0.13f, colorFromARGB(0x8e100d14)},
            {1.00f, colorFromARGB(0x820c0a0f)},
        };
        ComPtr<ID2D1GradientStopCollection> msc;
        if (FAILED(d2dCtx->CreateGradientStopCollection(mStops, 3, &msc)))
            return false;
        float mh = 72.f + 58.f * 7.f;
        float my = (kLogicalH - mh) * 0.5f;
        if (FAILED(d2dCtx->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, my), D2D1::Point2F(0, my + mh)),
                msc.Get(), &modalBrush)))
            return false;

        // 24x18 atmospheric card wallpaper mesh (exact math from drawing.hpp::sky()).
        constexpr int W = 24, H = 18;
        uint32_t pixels[W * H];
        const float topC[3] = {118, 108, 118};
        const float midC[3] = {132, 112, 112};
        const float botC[3] = {104, 88, 86};
        const float ambC[3] = {78, 34, 8};
        const float cooC[3] = {18, 44, 78};
        for (int y = 0; y < H; y++) {
            float v = float(y) / float(H - 1);
            for (int x = 0; x < W; x++) {
                float u = float(x) / float(W - 1);
                float amber = expf(-((u - 0.34f) * (u - 0.34f) * 4.8f + (v - 0.82f) * (v - 0.82f) * 6.5f));
                float warmR = expf(-((u - 0.78f) * (u - 0.78f) * 6.0f + (v - 0.86f) * (v - 0.86f) * 7.5f));
                float cool = expf(-((u - 0.72f) * (u - 0.72f) * 4.5f + (v - 0.18f) * (v - 0.18f) * 6.8f));
                float haze = expf(-((u - 0.48f) * (u - 0.48f) * 3.8f + (v - 0.44f) * (v - 0.44f) * 4.5f));
                float vx = (u - 0.5f) * 1.15f, vy = (v - 0.5f) * 1.05f;
                float vig = 1.f - std::min(0.28f, (vx * vx + vy * vy) * 0.42f);
                uint32_t rgb[3];
                for (int i = 0; i < 3; i++) {
                    float base = v < 0.5f ? topC[i] + (midC[i] - topC[i]) * (v * 2.f)
                                          : midC[i] + (botC[i] - midC[i]) * ((v - 0.5f) * 2.f);
                    float val = base + ambC[i] * (amber + warmR * 0.45f) + cooC[i] * cool + haze * 14.f;
                    rgb[i] = uint32_t(std::clamp(int(std::round(val * vig)), 0, 255));
                }
                // Store straight BGRA; drawn with opacity=0.36 for translucent glass card!
                pixels[y * W + x] = 0xff000000u | (rgb[0] << 16) | (rgb[1] << 8) | rgb[2];
            }
        }
        D2D1_BITMAP_PROPERTIES1 wbp = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_NONE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        if (FAILED(d2dCtx->CreateBitmap(D2D1::SizeU(W, H), pixels, W * 4, &wbp, &wallBmp)))
            return false;
        // BitmapBrush avoids PushLayer offscreen full-screen render target allocation!
        D2D1_BITMAP_BRUSH_PROPERTIES bbp =
            D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP,
                                        D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        D2D1_BRUSH_PROPERTIES bp = D2D1::BrushProperties(0.36f);
        if (SUCCEEDED(d2dCtx->CreateBitmapBrush(wallBmp.Get(), &bbp, &bp, &wallBrush))) {
            float sx = (kLogicalW - kSideW - 8.f) / float(W);
            float sy = (kLogicalH - 16.f) / float(H);
            wallBrush->SetTransform(D2D1::Matrix3x2F::Scale(sx, sy) *
                                    D2D1::Matrix3x2F::Translation(kSideW, 8.f));
        }

        // Cached 1/4-res multi-pass rounded shadow bitmap for Command Bar.
        constexpr int mw = 680, mhInt = 478, pad = 28;
        int sw = (mw + pad * 2) / 4, sh = (mhInt + pad * 2) / 4;
        D2D1_BITMAP_PROPERTIES1 sbp = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_TARGET,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        if (SUCCEEDED(d2dCtx->CreateBitmap(D2D1::SizeU(sw, sh), nullptr, 0, &sbp, &shadowBmp))) {
            d2dCtx->SetTarget(shadowBmp.Get());
            d2dCtx->SetDpi(96.f, 96.f);
            d2dCtx->BeginDraw();
            d2dCtx->Clear(D2D1::ColorF(0, 0, 0, 0));
            constexpr int passes = 10;
            for (int j = passes; j > 0; j--) {
                float t = float(j) / float(passes);
                float d = t * 22.f;
                float a = std::clamp(13.f * (1.f - t * 0.65f) * (1.f - t * 0.35f), 2.f, 18.f) / 255.f;
                solid->SetColor(D2D1::ColorF(0, 0, 0, a));
                D2D1_ROUNDED_RECT sr = D2D1::RoundedRect(
                    D2D1::RectF((float(pad) - d) * 0.25f, (float(pad) - d * 0.45f + 7.f) * 0.25f,
                                (float(pad + mw) + d) * 0.25f, (float(pad + mhInt) + d * 1.15f + 7.f) * 0.25f),
                    (13.f + d * 0.72f) * 0.25f, (13.f + d * 0.72f) * 0.25f);
                d2dCtx->FillRoundedRectangle(sr, solid.Get());
            }
            d2dCtx->EndDraw();
            d2dCtx->SetTarget(targetBmp.Get());
            d2dCtx->SetDpi(96.f * kDpi, 96.f * kDpi);
        }

        D2D1_ROUNDED_RECT cardRR = D2D1::RoundedRect(
            D2D1::RectF(kSideW, 8.f, kLogicalW - 8.f, kLogicalH - 8.f), kCornerRad, kCornerRad);
        d2dFactory->CreateRoundedRectangleGeometry(cardRR, &cardClipGeom);
        return true;
    }

    IDWriteTextFormat *getFormat(int familyId, float sz, bool bold, bool center) {
        int key = std::max(4, int(std::round(sz * 4.f)));
        for (auto &e : formats) {
            if (e.familyId == familyId && e.sizeKey == key && e.bold == bold && e.center == center)
                return e.fmt.Get();
        }
        const wchar_t *name = familyId == 1 ? L"Segoe MDL2 Assets" : L"Segoe UI";
        ComPtr<IDWriteTextFormat> f;
        dwrite->CreateTextFormat(name, nullptr,
                                 bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                                 DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                 float(key) * 0.25f, L"", &f);
        f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        f->SetTextAlignment(center ? DWRITE_TEXT_ALIGNMENT_CENTER : DWRITE_TEXT_ALIGNMENT_LEADING);
        DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        ComPtr<IDWriteInlineObject> ellipsis;
        if (SUCCEEDED(dwrite->CreateEllipsisTrimmingSign(f.Get(), &ellipsis)))
            f->SetTrimming(&trim, ellipsis.Get());
        auto *raw = f.Get();
        formats.push_back({familyId, key, bold, center, std::move(f)});
        return raw;
    }

    void fillBox(float x, float y, float w, float h, float rad, DWORD fill, DWORD edge = 0) {
        D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(D2D1::RectF(x, y, x + w, y + h), rad, rad);
        if (fill & 0xff000000) {
            solid->SetColor(colorFromARGB(fill));
            d2dCtx->FillRoundedRectangle(rr, solid.Get());
        }
        if (edge & 0xff000000) {
            solid->SetColor(colorFromARGB(edge));
            d2dCtx->DrawRoundedRectangle(rr, solid.Get(), 1.f);
        }
    }

    void drawTopSheen(float x, float y, float w, float rad, DWORD c = 0x1cffffff) {
        float inset = std::min(rad * 0.72f, w * 0.18f);
        solid->SetColor(colorFromARGB(c));
        d2dCtx->DrawLine(D2D1::Point2F(x + inset, y + 0.75f), D2D1::Point2F(x + w - inset, y + 0.75f),
                         solid.Get(), 1.f);
    }

    void drawDot(float x, float y, float r, DWORD c) {
        solid->SetColor(colorFromARGB(c));
        d2dCtx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), r, r), solid.Get());
    }

    void drawLabel(const wchar_t *s, float x, float y, float w, float h, float sz, DWORD c,
                   bool bold = false, bool center = false, int familyId = 0) {
        solid->SetColor(colorFromARGB(c));
        d2dCtx->DrawTextW(s, UINT32(wcslen(s)), getFormat(familyId, sz, bold, center),
                          D2D1::RectF(x, y, x + w, y + h), solid.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }

    void drawGlyph(const wchar_t *s, float x, float y, float sz, DWORD c) {
        drawLabel(s, x - 15.f, y - 15.f, 30.f, 30.f, sz, c, false, true, 1);
    }

    void drawFrame(int frameIdx) {
        d2dCtx->BeginDraw();
        d2dCtx->SetTransform(D2D1::Matrix3x2F::Identity());
        // True premultiplied transparent clear -> full gradient painted with SourceOver / Copy.
        d2dCtx->Clear(D2D1::ColorF(0, 0, 0, 0));

        // 1. Translucent vertical gradient sidebar + window backdrop (premultiplied alpha!).
        d2dCtx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_COPY);
        d2dCtx->FillRectangle(D2D1::RectF(0, 0, kLogicalW, kLogicalH), sideBrush.Get());
        d2dCtx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);

        // 2. Translucent empty card backdrop (shows desktop wallpaper behind Acrylic!).
        if (!showChild) {
            D2D1_ROUNDED_RECT cardRR = D2D1::RoundedRect(
                D2D1::RectF(kSideW, 8.f, kLogicalW - 8.f, kLogicalH - 8.f), kCornerRad, kCornerRad);
            if (useBitmapBrush && wallBrush) {
                d2dCtx->FillRoundedRectangle(cardRR, wallBrush.Get());
                if (showModal) {
                    solid->SetColor(colorFromARGB(0x1c100e14));
                    d2dCtx->FillRoundedRectangle(cardRR, solid.Get());
                }
            } else if (cardClipGeom) {
                d2dCtx->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), cardClipGeom.Get()), nullptr);
                d2dCtx->DrawBitmap(wallBmp.Get(), D2D1::RectF(kSideW, 8.f, kLogicalW - 8.f, kLogicalH - 8.f),
                                   0.36f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
                if (showModal) {
                    solid->SetColor(colorFromARGB(0x1c100e14));
                    d2dCtx->FillRectangle(D2D1::RectF(kSideW, 8.f, kLogicalW - 8.f, kLogicalH - 8.f),
                                          solid.Get());
                }
                d2dCtx->PopLayer();
            }
            solid->SetColor(colorFromARGB(0x20ffffff));
            d2dCtx->DrawRoundedRectangle(cardRR, solid.Get(), 1.f);
        }

        // 3. Sidebar controls: traffic lights + nav buttons.
        static const DWORD tCols[3] = {0xffff5f57, 0xffffbd2e, 0xff28c840};
        for (int i = 0; i < 3; i++) {
            float x = 20.f + 20.f * float(i);
            drawDot(x, 26.f, 5.8f, tCols[i]);
        }
        drawGlyph(L"\uE700", 96.f, 26.f, 14.5f, 0xffdedde5);
        drawGlyph(L"\uE72B", 140.f, 26.f, 14.5f, 0xffdedde5);
        drawGlyph(L"\uE72A", 172.f, 26.f, 14.5f, 0xff706f7f);
        drawGlyph(L"\uE72C", 206.f, 26.f, 14.5f, 0xffdedde5);

        // URL pill + Shield icon.
        fillBox(10.f, 49.f, kSideW - 20.f, 38.f, 10.f, 0x200c090e, 0x16ffffff);
        drawTopSheen(10.f, 49.f, kSideW - 20.f, 10.f, 0x0cffffff);
        drawGlyph(L"\uE72E", 27.f, 68.f, 13.5f, kMuted);
        drawLabel(L"github.com", 41.f, 49.f, kSideW - 86.f, 37.f, 13.f, kWhite);
        drawGlyph(L"\uEA18", kSideW - 28.f, 68.f, 13.5f, kAccent);
        drawDot(kSideW - 19.f, 59.f, 3.2f, kAccent);

        // 4. 6 glass Favorites tiles (3x2 grid) with top sheen + brand icons!
        static const wchar_t *favGlyphs[6] = {L"Y", L"G", L"S", L"D", L"R", L"W"};
        static const DWORD favCols[6] = {0xffff1236, 0xfff6f5fa, 0xff1ed760,
                                         0xff6469fa, 0xffff581a, 0xfff3f2f7};
        float fw = (kSideW - 20.f - 14.f) / 3.f;
        for (int i = 0; i < 6; i++) {
            float fx = 10.f + float(i % 3) * (fw + 7.f);
            float fy = 99.f + float(i / 3) * 59.f;
            fillBox(fx, fy, fw, 52.f, 11.f, 0x1effffff, 0x12ffffff);
            drawTopSheen(fx, fy, fw, 11.f, 0x16ffffff);
            drawDot(fx + fw * 0.5f, fy + 26.f, 10.f, favCols[i]);
            drawLabel(favGlyphs[i], fx, fy + 15.f, fw, 22.f, 11.f,
                      (i == 1 || i == 5) ? 0xff1e1d24 : kWhite, true, true);
        }

        // 5. Space header with glowing dot + subtle pulse for real animation test!
        float pulse = 0.5f + 0.5f * sinf(float(frameIdx) * 0.1f);
        float top = 225.f;
        drawDot(21.f, top + 14.f, 8.f + pulse * 2.f, (DWORD(std::round(40 + pulse * 25)) << 24) | 0xffbd72);
        drawDot(21.f, top + 14.f, 5.2f, kAccent);
        drawLabel(L"Personal", 34.f, top, kSideW - 92.f, 27.f, 14.f, 0xfff0eef6, true);
        drawLabel(L"PINNED", 30.f, 261.f, 100.f, 24.f, 10.f, kDim, true);
        solid->SetColor(colorFromARGB(0x18ffffff));
        d2dCtx->DrawLine(D2D1::Point2F(14.f, 290.f), D2D1::Point2F(kSideW - 14.f, 290.f), solid.Get(), 1.f);
        drawLabel(L"TODAY", 14.f, 297.f, 100.f, 20.f, 10.f, kDim, true);

        // 6. Gliding active tab pill + 5 tabs!
        float pillY = 320.f + (sinf(float(frameIdx) * 0.08f) * 0.5f + 0.5f) * 41.f;
        fillBox(10.f, pillY, kSideW - 20.f, 37.f, 10.f, 0x26ffffff, 0x16ffffff);
        drawTopSheen(10.f, pillY, kSideW - 20.f, 10.f, 0x1cffffff);

        static const wchar_t *tabTitles[5] = {L"Lumen Desktop — GPU Chrome", L"GitHub · blood-lang",
                                              L"Speedometer 3.1", L"Direct2D Reference", L"MDN Web Docs"};
        static const DWORD tabCols[5] = {0xffffbd72, 0xfff6f5fa, 0xff76c8d6, 0xffb5a0fe, 0xff94d2ac};
        for (int i = 0; i < 5; i++) {
            float ty = 320.f + float(i) * 41.f;
            drawDot(28.f, ty + 18.5f, 7.5f, tabCols[i]);
            drawLabel(tabTitles[i], 45.f, ty, kSideW - 68.f, 36.f, 13.5f, i == 0 ? kWhite : 0xffcccad6);
        }

        // "+ New Tab" pill.
        float addY = 320.f + 5.f * 41.f + 3.f;
        fillBox(10.f, addY, kSideW - 20.f, 39.f, 10.f, 0x1dffffff, 0x16ffffff);
        drawTopSheen(10.f, addY, kSideW - 20.f, 10.f, 0x18ffffff);
        drawGlyph(L"\uE710", 28.f, addY + 19.5f, 13.5f, 0xffdad8e4);
        drawLabel(L"New Tab", 44.f, addY, kSideW - 72.f, 38.f, 13.5f, 0xffe4e2ec);

        // Footer with glowing Space dots.
        float fy = kLogicalH - 27.f;
        drawGlyph(L"\uE713", 25.f, fy, 14.5f, 0xffdedde5);
        static const DWORD spCols[3] = {0xffffbd72, 0xff76c8d6, 0xffb5a0fe};
        for (int i = 0; i < 3; i++) {
            float sx = kSideW * 0.5f + (float(i) - 1.f) * 28.f;
            if (i == 0) {
                drawDot(sx, fy, 11.f, 0x33ffbd72);
                solid->SetColor(colorFromARGB(0x80ffbd72));
                d2dCtx->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(sx, fy), 8.5f, 8.5f), solid.Get(), 1.f);
            }
            drawDot(sx, fy, i == 0 ? 4.8f : 3.4f, i == 0 ? spCols[i] : (spCols[i] & 0x77ffffff));
        }
        drawGlyph(L"\uE710", kSideW - 25.f, fy, 14.5f, 0xffdedde5);

        // Window rim.
        solid->SetColor(colorFromARGB(0x22ffffff));
        d2dCtx->DrawRectangle(D2D1::RectF(0.5f, 0.5f, kLogicalW - 0.5f, kLogicalH - 0.5f), solid.Get(), 1.f);

        // 7. Frosted Command Bar modal with cached shadow + 7 text rows!
        if (showModal) {
            constexpr float mw = 680.f, mh = 72.f + 58.f * 7.f;
            const float mx = (kLogicalW - mw) * 0.5f;
            const float my = (kLogicalH - mh) * 0.5f;
            if (shadowBmp) {
                d2dCtx->DrawBitmap(shadowBmp.Get(),
                                   D2D1::RectF(mx - 28.f, my - 28.f, mx + mw + 28.f, my + mh + 28.f),
                                   1.f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            }
            D2D1_ROUNDED_RECT mrr = D2D1::RoundedRect(D2D1::RectF(mx, my, mx + mw, my + mh), 14.f, 14.f);
            d2dCtx->FillRoundedRectangle(mrr, modalBrush.Get());
            drawTopSheen(mx + 2.f, my + 0.5f, mw - 4.f, 12.f, 0x26ffffff);
            solid->SetColor(colorFromARGB(0x36ffffff));
            d2dCtx->DrawRoundedRectangle(mrr, solid.Get(), 1.f);

            drawGlyph(L"\uE721", mx + 29.f, my + 31.f, 17.5f, kMuted);
            drawLabel(L"Search with DuckDuckGo or enter address", mx + 52.f, my + 14.f, mw - 140.f, 34.f,
                      17.5f, 0x8fd9d7e4);
            fillBox(mx + mw - 74.f, my + 18.f, 56.f, 25.f, 6.f, 0x12ffffff, 0x1cffffff);
            drawLabel(L"Ctrl T", mx + mw - 74.f, my + 17.5f, 56.f, 26.f, 11.5f, kMuted, false, true);
            solid->SetColor(colorFromARGB(0x20ffffff));
            d2dCtx->DrawLine(D2D1::Point2F(mx + 14.f, my + 60.f), D2D1::Point2F(mx + mw - 14.f, my + 60.f),
                             solid.Get(), 1.f);

            int selRow = (frameIdx / 12) % 7;
            float selY = my + 66.f + 58.f * float(selRow);
            fillBox(mx + 8.f, selY, mw - 16.f, 55.f, 10.f, 0x1dffffff, 0x12ffffff);
            drawTopSheen(mx + 8.f, selY, mw - 16.f, 10.f, 0x14ffffff);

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
                float ry = my + 66.f + 58.f * float(i);
                drawGlyph(L"\uE774", mx + 32.f, ry + 27.5f, 17.f, kAccent);
                drawLabel(rNames[i], mx + 57.f, ry + 4.f, mw - 115.f, 24.f, 14.5f, kWhite, true);
                drawLabel(rDetails[i], mx + 57.f, ry + 27.f, mw - 110.f, 22.f, 13.f, kMuted);
                if (i == selRow)
                    drawGlyph(L"\uE751", mx + mw - 33.f, ry + 28.f, 13.5f, kMuted);
            }
        }

        HRESULT hr = d2dCtx->EndDraw();
        if (hr == D2DERR_RECREATE_TARGET)
            deviceLost = true;
    }

    void presentAndCommit(bool vsync) {
        HRESULT hr = swapChain->Present(vsync ? 1 : 0, 0);
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET)
            deviceLost = true;
        dcomp->Commit();
    }

    void flushGpu() {
        if (!eventQuery)
            return;
        d3dCtx->End(eventQuery.Get());
        BOOL done = FALSE;
        while (d3dCtx->GetData(eventQuery.Get(), &done, sizeof(done), 0) == S_FALSE) {
            YieldProcessor();
        }
    }
};

D2DChrome *gChrome = nullptr;
HBRUSH gChildBrush = nullptr;

// Paints opaque 32-bit PARGB (alpha=255) RGB(60,119,127) simulating WebView2's opaque DirectComposition surface!
// NOTE: Plain GDI HBRUSH writes alpha=0 under DwmExtendFrameIntoClientArea({-1,-1,-1,-1}) so DWM blends it.
LRESULT CALLBACK opaqueChildProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc{};
        GetClientRect(h, &rc);
        int cw = rc.right - rc.left;
        int ch = rc.bottom - rc.top;
        if (cw > 0 && ch > 0) {
            static std::vector<DWORD> row;
            if (int(row.size()) < cw)
                row.assign(size_t(cw), 0xff3c777fu); // A=255, R=60, G=119, B=127
            BITMAPINFO bi{};
            bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bi.bmiHeader.biWidth = cw;
            bi.bmiHeader.biHeight = 1;
            bi.bmiHeader.biPlanes = 1;
            bi.bmiHeader.biBitCount = 32;
            for (int y = 0; y < ch; y++) {
                SetDIBitsToDevice(dc, 0, y, cw, 1, 0, 0, 0, 1, row.data(), &bi, DIB_RGB_COLORS);
            }
        }
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

LRESULT CALLBACK wndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_CTLCOLORSTATIC && gChildBrush) {
        return reinterpret_cast<LRESULT>(gChildBrush);
    }
    if (m == WM_SIZE && gChrome) {
        gChrome->resize(LOWORD(l), HIWORD(l));
        return 0;
    }
    if (m == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

void applyGlass(HWND window) {
    DWM_SYSTEMBACKDROP_TYPE material = DWMSBT_TRANSIENTWINDOW;
    DwmSetWindowAttribute(window, DWMWA_SYSTEMBACKDROP_TYPE, &material, sizeof(material));
    MARGINS margins = {-1, -1, -1, -1};
    DwmExtendFrameIntoClientArea(window, &margins);
    DWORD dark = 1, round = 2;
    DwmSetWindowAttribute(window, 20, &dark, sizeof(dark));
    DwmSetWindowAttribute(window, 33, &round, sizeof(round));
}

} // namespace

int main(int argc, char **argv) {
    bool showChildFlag = false;
    bool holdMode = false;
    bool hideModal = false;
    bool forceLayer = false;
    int holdMs = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--child") == 0)
            showChildFlag = true;
        else if (strcmp(argv[i], "--no-modal") == 0)
            hideModal = true;
        else if (strcmp(argv[i], "--push-layer") == 0)
            forceLayer = true;
        else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) {
            holdMode = true;
            holdMs = atoi(argv[++i]);
        }
    }

    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"LumenGpuProto";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    // Exact 1600x1000 physical (1280x800 @ 1.25x DPI).
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"LumenGpuProto",
                                WS_POPUP | WS_CLIPCHILDREN | WS_VISIBLE, 160, 40, kPhysW, kPhysH, nullptr,
                                nullptr, wc.hInstance, nullptr);
    applyGlass(hwnd);

    MemSnap memBefore = getMem();

    D2DChrome chrome;
    gChrome = &chrome;
    chrome.showModal = !hideModal;
    chrome.showChild = showChildFlag;
    chrome.useBitmapBrush = !forceLayer;

    if (!chrome.init(hwnd, kPhysW, kPhysH)) {
        fprintf(stderr, "ERROR: D2DChrome init failed\n");
        return 1;
    }

    // Create child HWND simulating WebView2 `panel` (opaque A=255 surface + rounded SetWindowRgn!).
    WNDCLASSEXW cwc{};
    cwc.cbSize = sizeof(cwc);
    cwc.lpfnWndProc = opaqueChildProc;
    cwc.hInstance = wc.hInstance;
    cwc.lpszClassName = L"LumenProtoChild";
    RegisterClassExW(&cwc);

    int cx = int(kSideW * kDpi);
    int cy = int(8.f * kDpi);
    int cw = kPhysW - cx - int(8.f * kDpi);
    int ch = kPhysH - cy - int(8.f * kDpi);
    chrome.childPanel = CreateWindowExW(0, cwc.lpszClassName, L"", WS_CHILD | WS_CLIPSIBLINGS, cx, cy, cw, ch,
                                        hwnd, nullptr, wc.hInstance, nullptr);
    HRGN rgn = CreateRoundRectRgn(0, 0, cw + 1, ch + 1, int(kCornerRad * 2.f * kDpi),
                                  int(kCornerRad * 2.f * kDpi));
    SetWindowRgn(chrome.childPanel, rgn, TRUE);
    if (showChildFlag)
        ShowWindow(chrome.childPanel, SW_SHOW);

    MemSnap memAfterInit = getMem();
    double vramAfterInit = chrome.queryVramMiB();

    // Warm-up 10 frames.
    for (int i = 0; i < 10; i++) {
        chrome.drawFrame(i);
        chrome.presentAndCommit(false);
    }
    chrome.flushGpu();

    MemSnap memWarm = getMem();

    if (holdMode) {
        // Render one clean frame and pump messages for holdMs so Python ImageGrab can inspect pixels!
        chrome.drawFrame(0);
        chrome.presentAndCommit(false);
        chrome.flushGpu();
        auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(holdMs);
        MSG msg{};
        while (std::chrono::steady_clock::now() < end) {
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT)
                    goto done;
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            Sleep(16);
        }
        goto done;
    }

    // Benchmark 100 full frames (non-vsynced) measuring CPU draw, Present+Commit, and GPU finish.
    {
        constexpr int N = 100;
        std::vector<double> drawMs, presentMs, totalMs;
        drawMs.reserve(N);
        presentMs.reserve(N);
        totalMs.reserve(N);

        FILETIME ftC0, ftE0, ftK0, ftU0, ftC1, ftE1, ftK1, ftU1;
        GetProcessTimes(GetCurrentProcess(), &ftC0, &ftE0, &ftK0, &ftU0);
        auto wall0 = std::chrono::steady_clock::now();

        for (int i = 0; i < N; i++) {
            auto t0 = std::chrono::steady_clock::now();
            chrome.drawFrame(i);
            auto t1 = std::chrono::steady_clock::now();
            chrome.presentAndCommit(false);
            chrome.flushGpu();
            auto t2 = std::chrono::steady_clock::now();

            drawMs.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
            presentMs.push_back(std::chrono::duration<double, std::milli>(t2 - t1).count());
            totalMs.push_back(std::chrono::duration<double, std::milli>(t2 - t0).count());
        }

        auto wall1 = std::chrono::steady_clock::now();
        GetProcessTimes(GetCurrentProcess(), &ftC1, &ftE1, &ftK1, &ftU1);

        double wallSec = std::chrono::duration<double>(wall1 - wall0).count();
        double cpuSec = double((filetimeToU64(ftK1) - filetimeToU64(ftK0)) +
                               (filetimeToU64(ftU1) - filetimeToU64(ftU0))) /
                        1e7;
        double cpuPctOneCore = wallSec > 0 ? (cpuSec / wallSec) * 100.0 : 0.0;

        // Also measure 100 frames pipelined (no forced flushGpu stall — how real 120Hz+ loop runs!).
        std::vector<double> pipeMs;
        pipeMs.reserve(N);
        auto pWall0 = std::chrono::steady_clock::now();
        GetProcessTimes(GetCurrentProcess(), &ftC0, &ftE0, &ftK0, &ftU0);
        for (int i = 0; i < N; i++) {
            auto t0 = std::chrono::steady_clock::now();
            chrome.drawFrame(i);
            chrome.presentAndCommit(false);
            auto t1 = std::chrono::steady_clock::now();
            pipeMs.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
        }
        chrome.flushGpu();
        auto pWall1 = std::chrono::steady_clock::now();
        GetProcessTimes(GetCurrentProcess(), &ftC1, &ftE1, &ftK1, &ftU1);
        double pWallSec = std::chrono::duration<double>(pWall1 - pWall0).count();
        double pCpuSec = double((filetimeToU64(ftK1) - filetimeToU64(ftK0)) +
                                (filetimeToU64(ftU1) - filetimeToU64(ftU0))) /
                         1e7;
        double pCpuPct = pWallSec > 0 ? (pCpuSec / pWallSec) * 100.0 : 0.0;

        // Test live ResizeBuffers (1600x1000 -> 1440x900 -> 1600x1000).
        bool resizeOk = chrome.resize(1440, 900) && chrome.resize(kPhysW, kPhysH);
        chrome.drawFrame(0);
        chrome.presentAndCommit(false);
        chrome.flushGpu();

        MemSnap memAfter = getMem();
        double vramAfter = chrome.queryVramMiB();

        // Also test z-order with child visible!
        ShowWindow(chrome.childPanel, SW_SHOW);
        chrome.showChild = true;
        chrome.drawFrame(0);
        chrome.presentAndCommit(false);
        chrome.flushGpu();

        Stats sd = calcStats(drawMs);
        Stats sp = calcStats(presentMs);
        Stats st = calcStats(totalMs);
        Stats spipe = calcStats(pipeMs);

        printf("=== D2D1 + DirectComposition + DirectWrite Benchmark ===\n");
        printf("Resolution: %dx%d (%.0fx%.0f @ %.2fx DPI)\n", kPhysW, kPhysH, kLogicalW, kLogicalH, kDpi);
        printf("Adapter: %s (WARP=%s, DedicatedVRAM=%.1f MiB)\n", chrome.adapterName.c_str(),
               chrome.isWarp ? "YES" : "NO", chrome.dedicatedVramMiB);
        printf("Mem before D3D11/D2D/DComp: priv=%.2f MiB  ws=%.2f MiB\n", memBefore.privMiB, memBefore.wsMiB);
        printf("Mem after init:             priv=%.2f MiB  ws=%.2f MiB  (delta priv=+%.2f MiB, ws=+%.2f MiB)  vram=%.2f MiB\n",
               memAfterInit.privMiB, memAfterInit.wsMiB, memAfterInit.privMiB - memBefore.privMiB,
               memAfterInit.wsMiB - memBefore.wsMiB, vramAfterInit);
        printf("Mem after warmup:           priv=%.2f MiB  ws=%.2f MiB\n", memWarm.privMiB, memWarm.wsMiB);
        printf("Mem after 200 frames:       priv=%.2f MiB  ws=%.2f MiB  vram=%.2f MiB\n",
               memAfter.privMiB, memAfter.wsMiB, vramAfter);
        printf("\n[100 frames SYNCED w/ flushGpu]\n");
        printf("  Draw (CPU record):  avg=%.3f ms  p50=%.3f ms  p95=%.3f ms  min=%.3f  max=%.3f\n",
               sd.avg, sd.p50, sd.p95, sd.minV, sd.maxV);
        printf("  Present+Commit+GPU: avg=%.3f ms  p50=%.3f ms  p95=%.3f ms  min=%.3f  max=%.3f\n",
               sp.avg, sp.p50, sp.p95, sp.minV, sp.maxV);
        printf("  Total frame:        avg=%.3f ms  p50=%.3f ms  p95=%.3f ms  min=%.3f  max=%.3f\n",
               st.avg, st.p50, st.p95, st.minV, st.maxV);
        printf("  Throughput: %.1f FPS  |  CPU: %.1f%% (1-core)\n",
               st.avg > 0 ? 1000.0 / st.avg : 0.0, cpuPctOneCore);
        printf("\n[100 frames PIPELINED (real 120Hz+ DComp loop)]\n");
        printf("  Frame submit:       avg=%.3f ms  p50=%.3f ms  p95=%.3f ms  min=%.3f  max=%.3f\n",
               spipe.avg, spipe.p50, spipe.p95, spipe.minV, spipe.maxV);
        printf("  Throughput: %.1f FPS  |  CPU: %.1f%% (1-core)\n",
               spipe.avg > 0 ? 1000.0 / spipe.avg : 0.0, pCpuPct);
        printf("\nResizeBuffers test: %s  |  DeviceLost: %s\n", resizeOk ? "PASS" : "FAIL",
               chrome.deviceLost ? "YES" : "NO");
        printf("Child HWND visible: %s\n", IsWindowVisible(chrome.childPanel) ? "YES" : "NO");
        fflush(stdout);
    }

done:
    if (gChildBrush)
        DeleteObject(gChildBrush);
    DestroyWindow(hwnd);
    return 0;
}
