#pragma once
#include <d3d11_1.h>
#include <dxgi1_4.h>
#include <array>
#include <d2d1_1.h>
#include <d2d1effects.h>
#include <dwrite.h>
#include <dcomp.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

using Microsoft::WRL::ComPtr;

static inline D2D1_COLOR_F colorFromARGB(DWORD c, float alphaScale = 1.f) {
    float a = float((c >> 24) & 0xff) / 255.f * alphaScale;
    float r = float((c >> 16) & 0xff) / 255.f;
    float g = float((c >> 8) & 0xff) / 255.f;
    float b = float(c & 0xff) / 255.f;
    return D2D1::ColorF(r, g, b, std::clamp(a, 0.f, 1.f));
}

// CLSID_D2D1GaussianBlur, written here to avoid linking dxguid.
static constexpr GUID kClsidD2D1GaussianBlur = {
    0x1feb6d69, 0x2fe6, 0x4ac9, {0x8c, 0x58, 0x1d, 0x7f, 0x93, 0xe7, 0xa6, 0xa5}};

struct BlurSlot {
    ComPtr<ID2D1Bitmap1> outBmp;
    ComPtr<ID2D1BitmapBrush> brush;
    int w = 0, h = 0;
    float dipW = 0.f, dipH = 0.f; // area it covers, which may be taller than what is filled with it
    void reset() {
        brush.Reset();
        outBmp.Reset();
        w = h = 0;
    }
};

struct FormatCacheEntry {
    int familyId = 0;
    int sizeKey = 0;
    bool bold = false;
    bool center = false;
    bool wrap = false;
    ComPtr<IDWriteTextFormat> fmt;
};

struct GradientEntry {
    std::array<DWORD, 4> key{};
    ComPtr<ID2D1LinearGradientBrush> brush;
};

// A colour mesh ready to paint, keyed by everything that shapes it.
using MeshKey = std::array<DWORD, 14>; // count, blend/alpha, four colours and eight coordinates
struct MeshEntry {
    MeshKey key;
    ComPtr<ID2D1BitmapBrush> brush;
};

struct GpuChrome {
    static constexpr UINT kSwapFlags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    HANDLE frameReady = nullptr; // signalled once per displayed frame; paces animations to the monitor
    bool frameCredit = false;    // a signal was consumed but nothing has been presented since
    HWND hwnd = nullptr;
    int curW = 0, curH = 0;
    float curDpi = 1.f;
    bool deviceLost = false;
    bool isWarp = false;
    bool initialized = false;
    uint32_t gpuGen = 1;

    ComPtr<ID3D11Device> d3dDevice;
    ComPtr<ID3D11DeviceContext> d3dCtx;
    ComPtr<IDXGIFactory2> dxgiFactory;
    ComPtr<IDXGISwapChain1> swapChain;

    ComPtr<ID2D1Factory1> d2dFactory;
    ComPtr<ID2D1Device> d2dDevice;
    ComPtr<ID2D1DeviceContext> d2dCtx;
    ComPtr<ID2D1Bitmap1> targetBmp;

    ComPtr<ID2D1SolidColorBrush> solid;
    ComPtr<ID2D1StrokeStyle> roundStroke;
    ComPtr<ID2D1BitmapBrush> cardBrush;
    ComPtr<ID2D1BitmapBrush> iconBrush;

    ComPtr<ID2D1Bitmap1> wallBmp;
    ComPtr<ID2D1Bitmap1> bgMeshBmp;
    ComPtr<ID2D1BitmapBrush> bgMeshBrush;
    ComPtr<ID2D1Bitmap1> grainBmp;
    ComPtr<ID2D1BitmapBrush> grainBrush;
    ComPtr<ID2D1BitmapBrush> checkerBrush;
    ComPtr<ID2D1Bitmap1> previewBmp[2];
    ComPtr<ID2D1Bitmap1> coverBmp; // picture of the page being opened again
    ComPtr<ID2D1Bitmap1> shadowBmp;
    int shadowKeyW = -1, shadowKeyH = -1;

    // Blur resources, allocated only while an overlay is open.
    ComPtr<ID2D1Effect> blurEffect;
    ComPtr<ID3D11Texture2D> blurSrcTex;
    ComPtr<ID2D1Bitmap1> blurSrcBmp;
    int blurSrcW = 0, blurSrcH = 0;
    BlurSlot blurSlots[3];

    ComPtr<IDWriteFactory> dwrite;
    std::vector<FormatCacheEntry> formats;
    std::vector<GradientEntry> gradients;
    std::vector<MeshEntry> meshes;
    std::array<ComPtr<ID2D1PathGeometry>, 24> shapes; // device-independent icon outlines

    ComPtr<IDCompositionDevice> dcomp;
    ComPtr<IDCompositionTarget> dcompTarget;
    ComPtr<IDCompositionVisual> dcompVisual;

    ComPtr<IWICImagingFactory> wic;

    IWICImagingFactory *wicFactory() {
        if (!wic) {
            CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
        }
        return wic.Get();
    }

    void releaseBlurResources() {
        if (blurEffect)
            blurEffect->SetInput(0, nullptr);
        for (auto &s : blurSlots)
            s.reset();
        blurSrcBmp.Reset();
        blurSrcTex.Reset();
        blurSrcW = blurSrcH = 0;
        blurEffect.Reset();
        if (d3dCtx)
            d3dCtx->Flush();
    }

    bool ensureBlurSource() {
        if (!d3dDevice || !d3dCtx || !d2dCtx || !swapChain || curW <= 0 || curH <= 0)
            return false;
        if (!blurEffect) {
            if (FAILED(d2dCtx->CreateEffect(kClsidD2D1GaussianBlur, &blurEffect)))
                return false;
            blurEffect->SetValue(D2D1_GAUSSIANBLUR_PROP_OPTIMIZATION, D2D1_GAUSSIANBLUR_OPTIMIZATION_BALANCED);
            blurEffect->SetValue(D2D1_GAUSSIANBLUR_PROP_BORDER_MODE, D2D1_BORDER_MODE_HARD);
        }
        if (!blurSrcTex || blurSrcW != curW || blurSrcH != curH) {
            blurSrcBmp.Reset();
            blurSrcTex.Reset();
            D3D11_TEXTURE2D_DESC td{};
            td.Width = UINT(curW);
            td.Height = UINT(curH);
            td.MipLevels = 1;
            td.ArraySize = 1;
            td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            td.SampleDesc.Count = 1;
            td.Usage = D3D11_USAGE_DEFAULT;
            td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            if (FAILED(d3dDevice->CreateTexture2D(&td, nullptr, &blurSrcTex)))
                return false;
            ComPtr<IDXGISurface> surf;
            if (FAILED(blurSrcTex.As(&surf)))
                return false;
            D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
                D2D1_BITMAP_OPTIONS_NONE,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
                96.f, 96.f);
            if (FAILED(d2dCtx->CreateBitmapFromDxgiSurface(surf.Get(), &bp, &blurSrcBmp)))
                return false;
            blurSrcW = curW;
            blurSrcH = curH;
        }
        ComPtr<ID3D11Texture2D> backTex;
        if (FAILED(swapChain->GetBuffer(0, IID_PPV_ARGS(&backTex))))
            return false;
        d3dCtx->CopyResource(blurSrcTex.Get(), backTex.Get());
        return true;
    }

    // Must be called OUTSIDE BeginDraw() right after ensureBlurSource().
    bool bakeBlurSlot(int slotIdx, float xDip, float yDip, float wDip, float hDip, float sigma) {
        if (slotIdx < 0 || slotIdx >= 3 || !d2dCtx || !blurEffect || !blurSrcBmp || !targetBmp)
            return false;
        int pw = std::max(4, int(std::ceil(wDip * curDpi)));
        int ph = std::max(4, int(std::ceil(hDip * curDpi)));
        // Half resolution costs a quarter of the fill.
        int bw = std::max(4, (pw + 1) / 2);
        int bh = std::max(4, (ph + 1) / 2);
        auto &slot = blurSlots[slotIdx];
        if (!slot.outBmp || slot.w != bw || slot.h != bh) {
            slot.reset();
            D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
                D2D1_BITMAP_OPTIONS_TARGET,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
            if (FAILED(d2dCtx->CreateBitmap(D2D1::SizeU(UINT32(bw), UINT32(bh)), nullptr, 0, &bp,
                                            &slot.outBmp)))
                return false;
            slot.w = bw;
            slot.h = bh;
        }
        slot.dipW = wDip;
        slot.dipH = hDip;
        blurEffect->SetInput(0, blurSrcBmp.Get());
        blurEffect->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, sigma * curDpi);
        d2dCtx->SetTarget(slot.outBmp.Get());
        d2dCtx->SetDpi(96.f, 96.f);
        d2dCtx->SetTransform(D2D1::Matrix3x2F::Scale(0.5f, 0.5f));
        d2dCtx->BeginDraw();
        d2dCtx->Clear(D2D1::ColorF(0, 0, 0, 0));
        d2dCtx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
        // Effects read the copied swap chain in physical pixels. Keep the
        // sampled rectangle aligned with its menu at fractional display scales.
        D2D1_RECT_F srcRect = D2D1::RectF(xDip * curDpi, yDip * curDpi,
                                           (xDip + wDip) * curDpi, (yDip + hDip) * curDpi);
        d2dCtx->DrawImage(blurEffect.Get(), D2D1::Point2F(0.f, 0.f), srcRect,
                          D2D1_INTERPOLATION_MODE_LINEAR, D2D1_COMPOSITE_MODE_SOURCE_OVER);
        HRESULT hr = d2dCtx->EndDraw();
        d2dCtx->SetTarget(targetBmp.Get());
        d2dCtx->SetDpi(96.f * curDpi, 96.f * curDpi);
        d2dCtx->SetTransform(D2D1::Matrix3x2F::Identity());
        return SUCCEEDED(hr);
    }

    bool fillBlurredRounded(ID2D1DeviceContext *ctx, int slotIdx, D2D1_RECT_F dst, float rad,
                            float opacity = 1.f, bool replacePixels = false) {
        if (slotIdx < 0 || slotIdx >= 3 || !ctx)
            return false;
        auto &slot = blurSlots[slotIdx];
        if (!slot.outBmp)
            return false;
        auto *br = getBitmapBrush(slot.brush, slot.outBmp.Get(), opacity);
        if (!br)
            return false;
        float w = dst.right - dst.left, h = dst.bottom - dst.top;
        if (w <= 0.f || h <= 0.f)
            return false;
        float sx = slot.dipW / float(std::max(1, slot.w));
        float sy = slot.dipH / float(std::max(1, slot.h));
        br->SetTransform(D2D1::Matrix3x2F::Scale(sx, sy) *
                         D2D1::Matrix3x2F::Translation(dst.left, dst.top));
        float r = std::min({rad, w * 0.5f, h * 0.5f});
        if (replacePixels)
            ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_COPY);
        ctx->FillRoundedRectangle(D2D1::RoundedRect(dst, r, r), br);
        if (replacePixels)
            ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
        return true;
    }

    // Ends pass 1, captures backdrop & bakes blurs, then re-opens pass 2 without clearing.
    bool beginOverlayPass() {
        if (!d2dCtx || !targetBmp)
            return false;
        HRESULT hr = d2dCtx->EndDraw();
        if (hr == D2DERR_RECREATE_TARGET) {
            deviceLost = true;
            return false;
        }
        return ensureBlurSource();
    }

    void resumeFrame() {
        if (!d2dCtx || !targetBmp)
            return;
        d2dCtx->SetTarget(targetBmp.Get());
        d2dCtx->SetDpi(96.f * curDpi, 96.f * curDpi);
        d2dCtx->BeginDraw();
        d2dCtx->SetTransform(D2D1::Matrix3x2F::Identity());
        d2dCtx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
    }

    void releaseDeviceObjects() {
        releaseBlurResources();
        if (d2dCtx)
            d2dCtx->SetTarget(nullptr);
        shadowBmp.Reset();
        shadowKeyW = shadowKeyH = -1;
        coverBmp.Reset();
        for (auto &b : previewBmp)
            b.Reset();
        gradients.clear();
        meshes.clear();
        checkerBrush.Reset();
        grainBrush.Reset();
        grainBmp.Reset();
        bgMeshBrush.Reset();
        bgMeshBmp.Reset();
        wallBmp.Reset();
        iconBrush.Reset();
        cardBrush.Reset();
        roundStroke.Reset();
        solid.Reset();
        targetBmp.Reset();
        d2dCtx.Reset();
        d2dDevice.Reset();
        dcompVisual.Reset();
        dcompTarget.Reset();
        dcomp.Reset();
        if (frameReady)
            CloseHandle(frameReady);
        frameReady = nullptr;
        swapChain.Reset();
        dxgiFactory.Reset();
        d3dCtx.Reset();
        d3dDevice.Reset();
        initialized = false;
    }

    void shutdown() {
        releaseDeviceObjects();
        formats.clear();
        for (auto &g : shapes)
            g.Reset();
        dwrite.Reset();
        d2dFactory.Reset();
        wic.Reset();
    }

    bool init(HWND w, int physW, int physH, float dpiScale) {
        hwnd = w;
        curW = std::max(1, physW);
        curH = std::max(1, physH);
        curDpi = std::max(0.5f, dpiScale);
        deviceLost = false;

        UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0,
                                      D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
        D3D_FEATURE_LEVEL got{};
        isWarp = false;
        HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels,
                                       ARRAYSIZE(levels), D3D11_SDK_VERSION, &d3dDevice, &got, &d3dCtx);
        if (FAILED(hr)) {
            isWarp = true;
            hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, levels,
                                   ARRAYSIZE(levels), D3D11_SDK_VERSION, &d3dDevice, &got, &d3dCtx);
            if (FAILED(hr))
                return false;
        }

        ComPtr<IDXGIDevice> dxgiDevice;
        if (FAILED(d3dDevice.As(&dxgiDevice)))
            return false;

        ComPtr<IDXGIAdapter> adapter;
        if (FAILED(dxgiDevice->GetAdapter(&adapter)) ||
            FAILED(adapter->GetParent(IID_PPV_ARGS(&dxgiFactory))))
            return false;

        if (!d2dFactory) {
            D2D1_FACTORY_OPTIONS opts{};
            if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &opts,
                                         reinterpret_cast<void **>(d2dFactory.GetAddressOf()))))
                return false;
        }
        if (FAILED(d2dFactory->CreateDevice(dxgiDevice.Get(), &d2dDevice)))
            return false;
        if (FAILED(d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &d2dCtx)))
            return false;

        if (!dwrite) {
            if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                           reinterpret_cast<IUnknown **>(dwrite.GetAddressOf()))))
                return false;
        }

        // Premultiplied BGRA8 flip-sequential swap chain (BufferCount=2 for lean VRAM/RAM).
        DXGI_SWAP_CHAIN_DESC1 scd{};
        scd.Width = UINT(curW);
        scd.Height = UINT(curH);
        scd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        scd.Stereo = FALSE;
        scd.SampleDesc.Count = 1;
        scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        scd.BufferCount = 2;
        scd.Scaling = DXGI_SCALING_STRETCH;
        scd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        scd.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
        scd.Flags = kSwapFlags;
        if (FAILED(dxgiFactory->CreateSwapChainForComposition(d3dDevice.Get(), &scd, nullptr, &swapChain)))
            return false;

        ComPtr<IDXGISwapChain2> sc2;
        if (SUCCEEDED(swapChain.As(&sc2)) && SUCCEEDED(sc2->SetMaximumFrameLatency(1)))
            frameReady = sc2->GetFrameLatencyWaitableObject();

        // topmost=FALSE keeps the WebView2 child windows above the interface.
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

        if (!bindBackBuffer())
            return false;
        if (FAILED(d2dCtx->CreateSolidColorBrush(D2D1::ColorF(1.f, 1.f, 1.f, 1.f), &solid)))
            return false;

        D2D1_STROKE_STYLE_PROPERTIES ssp = D2D1::StrokeStyleProperties(
            D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND);
        d2dFactory->CreateStrokeStyle(&ssp, nullptr, 0, &roundStroke);

        initialized = true;
        return true;
    }

    bool bindBackBuffer() {
        if (!swapChain || !d2dCtx)
            return false;
        ComPtr<IDXGISurface> surface;
        if (FAILED(swapChain->GetBuffer(0, IID_PPV_ARGS(&surface))))
            return false;
        D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            96.f * curDpi, 96.f * curDpi);
        if (FAILED(d2dCtx->CreateBitmapFromDxgiSurface(surface.Get(), &bp, &targetBmp)))
            return false;
        d2dCtx->SetTarget(targetBmp.Get());
        d2dCtx->SetDpi(96.f * curDpi, 96.f * curDpi);
        d2dCtx->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        // ClearType needs an opaque background.
        d2dCtx->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        return true;
    }

    bool resize(int physW, int physH) {
        if (!initialized || physW <= 0 || physH <= 0)
            return false;
        if (physW == curW && physH == curH)
            return true;
        // ResizeBuffers fails while the back buffer is still referenced.
        releaseBlurResources();
        d2dCtx->SetTarget(nullptr);
        targetBmp.Reset();
        HRESULT hr = swapChain->ResizeBuffers(0, UINT(physW), UINT(physH), DXGI_FORMAT_UNKNOWN, kSwapFlags);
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

    void setDpi(float newDpi) {
        curDpi = std::max(0.5f, newDpi);
        if (d2dCtx)
            d2dCtx->SetDpi(96.f * curDpi, 96.f * curDpi);
    }

    void trim() {
        if (!d3dDevice)
            return;
        ComPtr<IDXGIDevice3> d3;
        if (SUCCEEDED(d3dDevice.As(&d3)) && d3)
            d3->Trim();
    }

    bool rebuildDevice() {
        if (!hwnd)
            return false;
        RECT rc{};
        GetClientRect(hwnd, &rc);
        int w = std::max(1, int(rc.right - rc.left));
        int h = std::max(1, int(rc.bottom - rc.top));
        releaseDeviceObjects();
        ++gpuGen;
        return init(hwnd, w, h, curDpi);
    }

    void resetModalShadow() {
        shadowBmp.Reset();
        shadowKeyW = shadowKeyH = -1;
    }

    void releaseWall() {
        wallBmp.Reset();
        bgMeshBrush.Reset();
        bgMeshBmp.Reset();
        cardBrush.Reset();
    }

    ID2D1BitmapBrush *ensureGrainBrush(float opacity) {
        if (!d2dCtx || opacity <= 0.001f)
            return nullptr;
        if (!grainBmp) {
            constexpr int G = 96;
            std::vector<uint32_t> px(size_t(G * G));
            uint32_t seed = 0x9e3779b9u;
            for (int i = 0; i < G * G; i++) {
                seed ^= seed << 13;
                seed ^= seed >> 17;
                seed ^= seed << 5;
                uint32_t v = (seed >> 24) & 0xffu;
                // Subtle monochrome frosted film noise (premultiplied white/black shimmer).
                uint32_t a = v > 128 ? (v - 128) : (128 - v);
                uint32_t lum = v > 128 ? a : 0u;
                px[size_t(i)] = (a << 24) | (lum << 16) | (lum << 8) | lum;
            }
            D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
                D2D1_BITMAP_OPTIONS_NONE,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
            if (FAILED(d2dCtx->CreateBitmap(D2D1::SizeU(G, G), px.data(), G * 4, &bp, &grainBmp)))
                return nullptr;
        }
        if (!grainBrush) {
            D2D1_BITMAP_BRUSH_PROPERTIES bbp =
                D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_WRAP, D2D1_EXTEND_MODE_WRAP,
                                            D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
            D2D1_BRUSH_PROPERTIES bp = D2D1::BrushProperties(opacity);
            if (FAILED(d2dCtx->CreateBitmapBrush(grainBmp.Get(), &bbp, &bp, &grainBrush)))
                return nullptr;
        } else {
            grainBrush->SetOpacity(opacity);
        }
        return grainBrush.Get();
    }

    ID2D1BitmapBrush *ensureCheckerBrush() {
        if (!checkerBrush) {
            constexpr uint32_t cells[4] = {0xff34323f, 0xff23222b, 0xff23222b, 0xff34323f};
            ComPtr<ID2D1Bitmap1> bmp;
            uploadBitmap(nullptr, 2, 2, cells, bmp);
            if (auto *br = getBitmapBrush(checkerBrush, bmp.Get())) {
                br->SetExtendModeX(D2D1_EXTEND_MODE_WRAP);
                br->SetExtendModeY(D2D1_EXTEND_MODE_WRAP);
                br->SetInterpolationMode(D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
            }
        }
        return checkerBrush.Get();
    }

    void releasePreview() {
        for (auto &b : previewBmp)
            b.Reset();
        cardBrush.Reset();
    }

    // Vertical gradient brushes are keyed by colour and re-aimed per use, so idle frames allocate nothing.
    ID2D1LinearGradientBrush *verticalGradient(DWORD top, DWORD mid, DWORD bot, float midPos) {
        std::array<DWORD, 4> key{top, mid, bot, DWORD(midPos * 1000.f)};
        for (auto &g : gradients)
            if (g.key == key)
                return g.brush.Get();
        D2D1_GRADIENT_STOP gs[3] = {{0.f, colorFromARGB(top)}, {midPos, colorFromARGB(mid)}, {1.f, colorFromARGB(bot)}};
        if (!mid)
            gs[1] = gs[2];
        ComPtr<ID2D1GradientStopCollection> stops;
        GradientEntry e{key, nullptr};
        if (FAILED(d2dCtx->CreateGradientStopCollection(gs, mid ? 3 : 2, &stops)) ||
            FAILED(d2dCtx->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0, 0}, {0, 1}), stops.Get(),
                                                     &e.brush)))
            return nullptr;
        if (gradients.size() >= 8)
            gradients.erase(gradients.begin());
        gradients.push_back(std::move(e));
        return gradients.back().brush.Get();
    }

    // Builds an icon outline once; `draw` receives the open sink.
    template <typename F> ID2D1PathGeometry *shape(size_t id, F draw) {
        auto &slot = shapes[id];
        ComPtr<ID2D1GeometrySink> sink;
        if (!slot && SUCCEEDED(d2dFactory->CreatePathGeometry(&slot)) && SUCCEEDED(slot->Open(&sink))) {
            draw(sink.Get());
            sink->Close();
        }
        return slot.Get();
    }

    ID2D1Bitmap1 *uploadBitmap(ID2D1Bitmap1 *existing, int w, int h, const uint32_t *pixels,
                               ComPtr<ID2D1Bitmap1> &slot) {
        if (!d2dCtx || w <= 0 || h <= 0 || !pixels)
            return nullptr;
        if (existing) {
            D2D1_SIZE_U sz = existing->GetPixelSize();
            if (int(sz.width) == w && int(sz.height) == h) {
                D2D1_RECT_U r = D2D1::RectU(0, 0, UINT32(w), UINT32(h));
                if (SUCCEEDED(existing->CopyFromMemory(&r, pixels, UINT32(w * 4))))
                    return existing;
            }
        }
        slot.Reset();
        D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_NONE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        if (FAILED(d2dCtx->CreateBitmap(D2D1::SizeU(UINT32(w), UINT32(h)), pixels, UINT32(w * 4), &bp,
                                        &slot)))
            return nullptr;
        return slot.Get();
    }

    ID2D1BitmapBrush *getBitmapBrush(ComPtr<ID2D1BitmapBrush> &slot, ID2D1Bitmap1 *bmp, float opacity = 1.f) {
        if (!d2dCtx || !bmp)
            return nullptr;
        if (!slot) {
            D2D1_BITMAP_BRUSH_PROPERTIES bbp =
                D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP,
                                            D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            D2D1_BRUSH_PROPERTIES bp = D2D1::BrushProperties(opacity);
            if (FAILED(d2dCtx->CreateBitmapBrush(bmp, &bbp, &bp, &slot)))
                return nullptr;
        } else {
            slot->SetBitmap(bmp);
            slot->SetOpacity(opacity);
        }
        return slot.Get();
    }

    IDWriteTextFormat *getFormat(int familyId, float sz, bool bold, bool center, bool wrap = false) {
        if (!dwrite)
            return nullptr;
        int key = std::max(4, int(std::round(sz * 4.f)));
        for (auto &e : formats) {
            if (e.familyId == familyId && e.sizeKey == key && e.bold == bold && e.center == center &&
                e.wrap == wrap)
                return e.fmt.Get();
        }
        const wchar_t *name = familyId == 1   ? L"Segoe MDL2 Assets"
                              : familyId == 2 ? L"Georgia"
                              : familyId == 3 ? L"Consolas"
                                              : L"Segoe UI";
        ComPtr<IDWriteTextFormat> f;
        DWRITE_FONT_WEIGHT weight = bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL;
        if (FAILED(dwrite->CreateTextFormat(name, nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                            DWRITE_FONT_STRETCH_NORMAL, float(key) * 0.25f, L"", &f)))
            return nullptr;
        f->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
        f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        f->SetTextAlignment(center ? DWRITE_TEXT_ALIGNMENT_CENTER : DWRITE_TEXT_ALIGNMENT_LEADING);
        if (!wrap) {
            DWRITE_TRIMMING trimCfg{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
            ComPtr<IDWriteInlineObject> ellipsis;
            if (SUCCEEDED(dwrite->CreateEllipsisTrimmingSign(f.Get(), &ellipsis)))
                f->SetTrimming(&trimCfg, ellipsis.Get());
        }
        auto *raw = f.Get();
        if (formats.size() >= 48)
            formats.erase(formats.begin());
        formats.push_back({familyId, key, bold, center, wrap, std::move(f)});
        return raw;
    }

    ID2D1Bitmap1 *ensureModalShadow(int w, int h) {
        if (!d2dCtx || !targetBmp || !solid || w <= 0 || h <= 0)
            return nullptr;
        if (shadowBmp && shadowKeyW == w && shadowKeyH == h)
            return shadowBmp.Get();
        shadowBmp.Reset();
        shadowKeyW = w;
        shadowKeyH = h;
        constexpr int pad = 28;
        int bw = std::max(4, (w + pad * 2) / 4);
        int bh = std::max(4, (h + pad * 2) / 4);
        D2D1_BITMAP_PROPERTIES1 sbp = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_TARGET,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        if (FAILED(d2dCtx->CreateBitmap(D2D1::SizeU(UINT32(bw), UINT32(bh)), nullptr, 0, &sbp, &shadowBmp)))
            return nullptr;
        // Must not run between BeginDraw and EndDraw.
        d2dCtx->SetTarget(shadowBmp.Get());
        d2dCtx->SetDpi(96.f, 96.f);
        d2dCtx->SetTransform(D2D1::Matrix3x2F::Identity());
        d2dCtx->BeginDraw();
        d2dCtx->Clear(D2D1::ColorF(0, 0, 0, 0));
        constexpr int passes = 10;
        for (int j = passes; j > 0; j--) {
            float t = float(j) / float(passes);
            float d = t * 22.f;
            float a = std::clamp(13.f * (1.f - t * 0.65f) * (1.f - t * 0.35f), 2.f, 18.f) / 255.f;
            solid->SetColor(D2D1::ColorF(0, 0, 0, a));
            float l = (float(pad) - d) * 0.25f;
            float tp = (float(pad) - d * 0.45f + 7.f) * 0.25f;
            float r = (float(pad + w) + d) * 0.25f;
            float bt = (float(pad + h) + d * 1.15f + 7.f) * 0.25f;
            float rad = (13.f + d * 0.72f) * 0.25f;
            d2dCtx->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(l, tp, r, bt), rad, rad), solid.Get());
        }
        d2dCtx->EndDraw();
        d2dCtx->SetTarget(targetBmp.Get());
        d2dCtx->SetDpi(96.f * curDpi, 96.f * curDpi);
        return shadowBmp.Get();
    }

    bool beginFrame() {
        if (!initialized || deviceLost) {
            if (!rebuildDevice())
                return false;
        }
        if (!targetBmp || !d2dCtx || !solid)
            return false;
        d2dCtx->BeginDraw();
        d2dCtx->SetTransform(D2D1::Matrix3x2F::Identity());
        d2dCtx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
        d2dCtx->Clear(D2D1::ColorF(0.f, 0.f, 0.f, 0.f));
        return true;
    }

    bool endFrameAndPresent() {
        HRESULT hr = d2dCtx->EndDraw();
        if (hr == D2DERR_RECREATE_TARGET) {
            deviceLost = true;
            return false;
        }
        // A paced frame waits for the next refresh. Present(0) would hand the slot back at once and
        // animations would run at several hundred frames per second.
        hr = swapChain->Present(frameCredit ? 1 : 0, 0);
        frameCredit = false;
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
            deviceLost = true;
            return false;
        }
        return true;
    }
};

// Shared WIC decoder core: scales & converts frame 0 of an IWICBitmapDecoder to premultiplied BGRA.
static inline bool decodeFramePBGRA(IWICImagingFactory *wic, IWICBitmapDecoder *decoder, int maxW, int maxH,
                                    bool forceExact, int &outW, int &outH,
                                    std::vector<uint32_t> &outPixels) {
    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, &frame)))
        return false;
    UINT sw = 0, sh = 0;
    if (FAILED(frame->GetSize(&sw, &sh)) || !sw || !sh)
        return false;
    UINT tw = forceExact ? UINT(maxW) : std::min<UINT>(UINT(maxW), std::max<UINT>(1, sw));
    UINT th = forceExact ? UINT(maxH) : std::min<UINT>(UINT(maxH), std::max<UINT>(1, sh));

    ComPtr<IWICBitmapSource> src = frame;
    if (tw != sw || th != sh) {
        ComPtr<IWICBitmapScaler> scaler;
        if (FAILED(wic->CreateBitmapScaler(&scaler)) ||
            FAILED(scaler->Initialize(frame.Get(), tw, th, WICBitmapInterpolationModeHighQualityCubic)))
            return false;
        src = scaler;
    }
    ComPtr<IWICFormatConverter> conv;
    if (FAILED(wic->CreateFormatConverter(&conv)) ||
        FAILED(conv->Initialize(src.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr,
                                0.0, WICBitmapPaletteTypeCustom)))
        return false;
    outW = int(tw);
    outH = int(th);
    outPixels.resize(size_t(tw) * size_t(th));
    return SUCCEEDED(conv->CopyPixels(nullptr, tw * 4, UINT(outPixels.size() * 4),
                                      reinterpret_cast<BYTE *>(outPixels.data())));
}

// Decodes an IStream image into premultiplied BGRA pixels scaled to max (maxW, maxH).
static inline bool decodeStreamPBGRA(IWICImagingFactory *wic, IStream *stream, int maxW, int maxH,
                                     bool forceExact, int &outW, int &outH,
                                     std::vector<uint32_t> &outPixels) {
    if (!wic || !stream)
        return false;
    LARGE_INTEGER zero{};
    stream->Seek(zero, STREAM_SEEK_SET, nullptr);
    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(wic->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnDemand, &decoder)))
        return false;
    return decodeFramePBGRA(wic, decoder.Get(), maxW, maxH, forceExact, outW, outH, outPixels);
}

// Loads an image file from disk into premultiplied BGRA pixels.
static inline bool decodeFilePBGRA(IWICImagingFactory *wic, const wchar_t *path, int maxW, int maxH,
                                   int &outW, int &outH, std::vector<uint32_t> &outPixels) {
    if (!wic || !path)
        return false;
    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(wic->CreateDecoderFromFilename(path, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad,
                                              &decoder)))
        return false;
    return decodeFramePBGRA(wic, decoder.Get(), maxW, maxH, false, outW, outH, outPixels);
}

// PNG encoder for the favicon cache on disk.
static inline bool savePngPBGRA(IWICImagingFactory *wic, const wchar_t *path, int w, int h,
                                const uint32_t *pixels) {
    if (!wic || !path || w <= 0 || h <= 0 || !pixels)
        return false;
    ComPtr<IWICStream> stream;
    if (FAILED(wic->CreateStream(&stream)) || FAILED(stream->InitializeFromFilename(path, GENERIC_WRITE)))
        return false;
    ComPtr<IWICBitmapEncoder> enc;
    if (FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) ||
        FAILED(enc->Initialize(stream.Get(), WICBitmapEncoderNoCache)))
        return false;
    ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(enc->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr)))
        return false;
    if (FAILED(frame->SetSize(UINT(w), UINT(h))))
        return false;
    WICPixelFormatGUID pf = GUID_WICPixelFormat32bppPBGRA;
    if (FAILED(frame->SetPixelFormat(&pf)))
        return false;
    if (FAILED(frame->WritePixels(UINT(h), UINT(w * 4), UINT(w * h * 4),
                                  reinterpret_cast<BYTE *>(const_cast<uint32_t *>(pixels)))))
        return false;
    if (FAILED(frame->Commit()))
        return false;
    return SUCCEEDED(enc->Commit());
}
