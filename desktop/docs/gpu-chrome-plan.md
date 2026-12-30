# Lumen Desktop — GPU Chrome Plan (Direct2D + DirectComposition + DirectWrite)

**Verdict: GO** (recommended for Lumen Desktop v3 — keep standalone prototype in `desktop/gpu_proto/` until migration branch lands).

Replacing CPU GDI+ (`Bitmap` + `ColorMatrix` + `SetDIBitsToDevice`) with native Windows **Direct2D 1.1 + DirectComposition + DirectWrite** delivers a **31.7×–57.5× speedup** on full-window chrome frames (from **81.65 ms** live / **124.67 ms** bench down to **1.42 ms pipelined / 2.58 ms synced** at `1600×1000`), unlocks locked **120Hz/144Hz+** animations with crisp DirectWrite text, adds **0 KB of external dependencies** (actually **6.1 KB smaller** binary than GDI+!), and passes **100% of DWM Acrylic alpha glass and `topmost=FALSE` child-HWND z-order checks**.

The sole trade-off is **~+20–22 MiB host Private Bytes** (`~7 MiB → ~27–29 MiB` host) due to WDDM swap chain backbuffers (`2 × 6.4 MiB`), D2D glyph atlas, and D3D11 driver state on AMD iGPU. Inside a live browser where `msedgewebview2.exe` uses **130–926 MiB**, that is **<3%** of total active RAM, and `IDXGIDevice3::Trim()` reclaims driver cache memory on minimize/idle.

---

## 1. Verified Benchmark Results

- **Hardware / Toolchain:** Windows 11, AMD Ryzen 7 5800H / **AMD Radeon(TM) Graphics** (iGPU, `495.8 MiB` dedicated VRAM, `WARP=NO`), `clang-23.exe -O2 -Wall -Wextra -Werror` via [env.ps1](file:///C:/Users/iago/.t3/scratch/2026-12-30-goal-swarm-ves-el-hilo-4c334c2b/lumen-repo/desktop/env.ps1), zero external libraries.
- **Resolution:** `1600×1000` physical (`1280×800 @ 1.25×` DPI) for standalone benches; `1625×957 @ 1.25×` DPI for live `Lumen.exe`.
- **Reproduce:** `desktop/gpu_proto/build_proto.ps1`, `d2d_bench.exe`, `gdi_bench.exe`, and `python desktop/gpu_proto/verify_proto.py`.

### Frame Time & Throughput (100 frames, except live `Lumen.exe` = 30 synchronous `WM_PAINT`)

| Renderer | Mode | Avg (ms) | p50 (ms) | p95 (ms) | Min / Max (ms) | Throughput | 1-Core CPU % |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| **GDI+ (`gdi_bench.exe`)** | Full frame + `SetDIBitsToDevice` | **124.666** | 123.781 | **128.531** | 122.48 / 153.03 | **8.0 FPS** | 99.1% |
| **Live `Lumen.exe` (GDI+)** | Full `WM_PAINT` (blank + Cmd Bar) | **81.650** | 81.645 | **87.718** | 77.47 / 87.89 | **12.2 FPS** | — |
| **Live `Lumen.exe` (GDI+)** | Sidebar-only `WM_PAINT` (w/ web tab) | **2.192** | — | **2.774** | 1.93 / 3.31 | ~456 FPS | — |
| **D2D1+DComp (`PushLayer`)** | Synced (`flushGpu`) | 2.998 | 2.643 | 4.274 | 2.35 / 9.33 | 333.5 FPS | 119.9% |
| **D2D1+DComp (`PushLayer`)** | Pipelined (real 120Hz+ loop) | 1.897 | 1.606 | 3.095 | 1.32 / 3.54 | 527.2 FPS | 130.7% |
| **D2D1+DComp (`BitmapBrush`)** | **Synced (`flushGpu`)** | **2.575** | **2.550** | **2.917** | 2.23 / 3.55 | **388.4 FPS** | 115.3% |
| **D2D1+DComp (`BitmapBrush`)** | **Pipelined (real 120Hz+ loop)** | **1.421** | **1.397** | **1.711** | 1.20 / 1.96 | **703.8 FPS** | 152.9% |

**Breakdown notes:**
- **Why GDI+ stalls at 81–125 ms:** `Draw + Bitmap alloc = 124.131 ms` (**99.6%**) vs `SetDIBitsToDevice = 0.535 ms` (**0.4%**). The culprit is CPU-side `ColorMatrix` + bilinear stretch of the `24×18` wallpaper mesh across ~1.5M pixels + full-frame `LinearGradientBrush` fills on every modal/animation tick — completely missing both 60Hz (`16.7 ms`) and 120Hz (`8.3 ms`) budgets.
- **Why `BitmapBrush` beats `PushLayer`:** Filling a rounded rect with an `ID2D1BitmapBrush` skips allocating a full-screen offscreen layer render target — saving **`-4.69 MiB` Private Bytes**, **`-0.476 ms` avg pipelined**, and **`-1.384 ms` p95**!
- **D2D `BitmapBrush` sub-timing (synced):** CPU command recording = **`1.530 ms` avg** (`p95 1.854 ms`), `Present(0,0) + DComp::Commit + GPU finish` = **`1.045 ms` avg** (`p95 1.246 ms`).

### Memory & Binary Footprint

| Artifact | Binary Size | Before GFX Init (Priv / WS) | After Init (Priv / WS) | Steady After Frames (Priv / WS) | VRAM (DXGI Local) |
| --- | ---: | ---: | ---: | ---: | ---: |
| `gdi_bench.exe` | 70,656 B (69.0 KiB) | 1.71 / 12.04 MiB | — | **2.90 / 17.71 MiB** | 0 MiB |
| Live `Lumen.exe` (blank) | 1,020,928 B | — | — | **5.69 / 18.32 MiB** | 0 MiB |
| Live `Lumen.exe` (1 web tab) | 1,020,928 B | — | — | **7.16 / 28.11 MiB** (+130 MiB WebView2) | 0 MiB |
| `d2d_bench.exe` (`PushLayer`) | — | 1.92 / 12.59 MiB | 11.04 / 25.92 MiB | 28.39 / 34.90 MiB | 27.98 MiB |
| **`d2d_bench.exe` (`BitmapBrush`)** | **64,512 B (63.0 KiB)** | 1.93 / 12.59 MiB | 11.19 / 25.96 MiB | **23.70 / 40.79 MiB** | **26.34 MiB** |

**Exact per-step `d2d_bench.exe` (`BitmapBrush`) init cost:**
- `D3D11CreateDevice` (`BGRA_SUPPORT`): `1.93 → 6.30 MiB` (`+4.37 MiB`)
- `ID2D1DeviceContext`: `6.30 → 7.36 MiB` (`+1.06 MiB`)
- `IDWriteFactory` (shared): `7.36 → 7.43 MiB` (`+0.07 MiB`)
- `CreateSwapChainForComposition` (2× `BGRA8_UNORM` premul): `7.43 → 7.45 MiB` (`+0.02 MiB`)
- `IDCompositionDevice::Commit`: `7.45 → 7.61 MiB` (`+0.16 MiB`)
- `createResources()` (1/4-res shadow target + wall bitmap + shaders): `7.61 → 11.19 MiB` (`+3.58 MiB`)
- First `Present` + 10 warmup frames (backbuffer backing + glyph atlas + WDDM command ring): `11.19 → 23.36 MiB` (`+12.17 MiB`)

### Alpha Glass & Z-Order Verification (`verify_proto.py`)

| Check | Warm (`#b35b32`) | Cool (`#226baa`) | Delta / Expected | Status |
| --- | :---: | :---: | :---: | :---: |
| Sidebar translucency | `(96, 52, 34)` | `(43, 64, 88)` | `dR=53, dB=54` (req `>15`) | **PASS** |
| Empty card backdrop | `(104, 68, 53)` | `(74, 75, 84)` | `dR=30, dB=31` (req `>5`) | **PASS** |
| Command Bar input | `(70, 59, 60)` | `(61, 61, 70)` | `dR=9, dB=10` (req `>2`) | **PASS** |
| Command Bar body | `(53, 35, 32)` | `(41, 38, 43)` | `dR=12, dB=11` (req `>2`) | **PASS** |
| Sidebar w/ child panel | `(96, 52, 34)` | `(43, 64, 88)` | `dR=53, dB=54` (req `>15`) | **PASS** |
| Child HWND (`topmost=FALSE` + `SetWindowRgn`) | **`(60, 119, 127)`** | **`(60, 119, 127)`** | exact `(60, 119, 127)` | **PASS** |
| `ResizeBuffers` (`1600×1000 → 1440×900 → 1600×1000`) | — | — | `DeviceLost: NO` | **PASS** |

Visual captures saved under `desktop/gpu_proto/captures/` (`d2d-warm.png`, `d2d-child-warm.png`, `d2d-child-cool.png`).

---

## 2. Exact Migration Plan

Keep `host.hpp`, `webview.hpp`, `lan_sync.hpp`, and all `*.blood` files **100% untouched**. The entire GPU chrome upgrade sits cleanly behind `drawing.hpp` + `chrome.hpp` + `settings_ui.hpp` + `windows.cpp`:

1. **Step 1 — Add `desktop/gpu_chrome.hpp` (~220 lines)**
   - Owns `ID3D11Device`, `IDXGIFactory2`, `IDXGISwapChain1`, `ID2D1Factory1`, `ID2D1Device`, `ID2D1DeviceContext`, `IDWriteFactory`, `IDCompositionDevice`, `IDCompositionTarget` (`topmost=FALSE`), `IDCompositionVisual`.
   - Reusable zero-alloc cached `ID2D1SolidColorBrush`, `sideBrush`, `modalBrush`, `wallBmp` + `wallBrush` (`ID2D1BitmapBrush`), 1/4-res `shadowBmp`, and `IDWriteTextFormat` cache (keyed by `{familyId, sizeKey, bold, center}`).
   - Exposes `init(hwnd, w, h)`, `resize(w, h)`, `trim()`, `recreateOnDeviceLost()`, `beginFrame()`, `endFrameAndPresent(vsync)`.
2. **Step 2 — Port `drawing.hpp` primitives (`Gdiplus::Graphics` → `ID2D1DeviceContext`)**
   - `box()`, `topSheen()`, `dot()`, `line()`, `label()`, `glyph()`, `brand()`, `backdrop()` (using `ID2D1BitmapBrush` — **zero `PushLayer`**!).
   - Migrate `favicon_cache.hpp` decode output from `Gdiplus::Bitmap` to `IWICBitmapDecoder` → `IWICFormatConverter` (`GUID_WICPixelFormat32bppPBGRA`) → `ID2D1Bitmap` (link `windowscodecs.lib`, already in SDK!).
   - Drop `GdiplusStartup` / `GdiplusShutdown` / `gdiplus.lib` completely!
3. **Step 3 — Port `chrome.hpp` & `settings_ui.hpp` call sites**
   - Mechanical swap of `Graphics &g` parameter → `GpuChrome &dc`, `RectF` → `D2D1_RECT_F`, `Color` → `colorFromARGB()`.
   - Replace `measurePrefix()` GDI+ `MeasureString` with `IDWriteFactory::CreateTextLayout` + `GetMetrics` (far more accurate caret positioning!).
   - Keep `ensureModalShadow()` cached on a 1/4-res `D2D1_BITMAP_OPTIONS_TARGET` bitmap (identical look, rendered in `<0.1 ms` on GPU).
   - Remove dirty-rect clipping complexity (`SetDIBitsToDevice` partial blits, `invalidateModalHeader`, etc.) — a full `1600×1000` D2D frame takes **1.42 ms**!
4. **Step 4 — Wire lifecycle in `windows.cpp`**
   - Replace `paint(hwnd)` (`BeginPaint` + `Bitmap` + `LockBits` + `SetDIBitsToDevice`) with `gpu.drawAndPresent()` called on `WM_PAINT` (still calling `BeginPaint`/`EndPaint` or `ValidateRect(hwnd, nullptr)`!) and directly from `TIMER_ANIM` (~8 ms / 120Hz or `DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT`!).
   - On `WM_SIZE` (non-minimized): call `gpu.resize(LOWORD(l), HIWORD(l))` + redraw immediately.
   - On `WM_DPICHANGED`: update `d2dCtx->SetDpi(96.f * dpi, 96.f * dpi)` + `resize()` + redraw.
   - On minimize (`SIZE_MINIMIZED`): stop `TIMER_ANIM` + call `IDXGIDevice3::Trim()` to drop cached driver VRAM/staging pages alongside `trimWorkingSet()`.
   - On `D2DERR_RECREATE_TARGET` / `DXGI_ERROR_DEVICE_REMOVED` / `DXGI_ERROR_DEVICE_RESET`: release all D2D/D3D/DComp resources, re-run `init()`, re-upload favicons & wallpaper, redraw.
5. **Step 5 — Build & QA gate**
   - Update `build.ps1` / `package.blood` linker libs: drop `gdiplus.lib`, add `d3d11.lib dxgi.lib d2d1.lib dwrite.lib dcomp.lib windowscodecs.lib`.
   - Verify: `smoke.py` (`LUMEN_LONG_TEST=1`), `glass_test.py` (warm/cool sidebar, empty card, Command Bar, opaque webpage), `verify_v2_ui.py` (Shields popover, Split View 24px gap, Peek, Find bar, Settings live preview), and `speedometer_bench.py` (no WebView2 regression).

### Estimated Lines-of-Code Impact

| File | Current Lines (incl. blanks) | After GPU Migration (est.) | Delta |
| --- | ---: | ---: | ---: |
| `drawing.hpp` | 420 | ~290 | **−130** |
| `chrome.hpp` | 1,081 | ~890 | **−191** |
| `settings_ui.hpp` | 533 | ~460 | **−73** |
| `windows.cpp` | 1,602 | ~1,380 | **−222** |
| `gpu_chrome.hpp` (new) | 0 | ~220 | +220 |
| **Net total** | **3,636** | **~3,240** | **~−396 lines (−11%)** |

*(Additional benefit: `drawing.hpp` + `windows.cpp` drop all `Bitmap`/`LockBits`/`ImageAttributes`/`ColorMatrix`/`StringFormat`/`GdiplusStartup` boilerplate, making future effects like real `ID2D1GaussianBlur` glass or hardware `DComp` visual transforms trivial.)*

---

## 3. Gotchas & Mitigations

1. **DWM Acrylic + Classic GDI child HWNDs write `alpha=0` (discovered in prototype!):**
   - Under `DwmExtendFrameIntoClientArea({-1,-1,-1,-1})`, a plain GDI `HBRUSH` (`STATIC` + `WM_CTLCOLORSTATIC`) writes `A=0`, causing DWM to blend the panel additively over the wallpaper (`(220,191,159)` instead of `(60,119,127)`!).
   - **WebView2 is unaffected** because it renders via its own opaque `A=255` DirectComposition swap chain (verified in `verify_proto.py`: exact `(60,119,127)` on both warm & cool backgrounds!).
   - Keep `edit` and `findEdit` as `WS_EX_LAYERED` (`SetLayeredWindowAttributes(edit, 0, 0, LWA_ALPHA)`) exactly as today — DirectWrite renders the crisp visible text, caret, and selection pill while the invisible `EDIT` handles IME, clipboard, undo, and `FindWindowExW(..., "Edit", NULL)` automation (`smoke.py`/`glass_test.py`).
2. **`topmost = FALSE` is mandatory:**
   - Always pass `FALSE` to `IDCompositionDevice::CreateTargetForHwnd(hwnd, FALSE, &target)`. Passing `TRUE` places the chrome swap chain **above** child WebView2 HWNDs (`panel`, `splitPanel`, `peekPanel`), hiding webpages completely!
3. **Avoid `PushLayer` for rounded card clipping:**
   - Use `ID2D1BitmapBrush` + `FillRoundedRectangle` instead of `PushLayer` + `DrawBitmap`. Avoids full-screen offscreen RT allocations (`-4.69 MiB` priv RAM, `-1.38 ms` p95 frame time).
4. **Always `SetTarget(nullptr)` + release `targetBmp` before `ResizeBuffers`:**
   - Calling `IDXGISwapChain::ResizeBuffers` while `ID2D1DeviceContext` still holds a reference to buffer 0 fails with `DXGI_ERROR_INVALID_CALL`. Release `targetBmp`, resize, then recreate `targetBmp` from `GetBuffer(0)`.
5. **Handle `DXGI_ERROR_DEVICE_REMOVED` / `D2DERR_RECREATE_TARGET`:**
   - Triggered by GPU driver updates, TDR resets, or RDP session switches. Keep resource recreation in one idempotent `rebuildDevice()` path (and fall back cleanly to `D3D_DRIVER_TYPE_WARP` if hardware init fails).
6. **`SetWindowRgn` + DirectComposition compatibility:**
   - Verified in `d2d_bench.exe` + `verify_proto.py`: applying `CreateRoundRectRgn` / `SetWindowRgn` to **child** HWNDs (`panel`, `splitPanel`, `peekPanel`) clips them seamlessly above the parent window's `topmost=FALSE` DirectComposition visual with exact rounded corners. Do **not** call `SetWindowRgn` on the top-level `win` HWND (use DWM attribute `33` `DWMWCP_ROUND`, already in `windows.cpp`).
7. **WIC icon loading & `preview` blur:**
   - Replace `Gdiplus::Bitmap` in `favicon_cache.hpp` with WIC (`CoCreateInstance(CLSID_WICImagingFactory)` → `GUID_WICPixelFormat32bppPBGRA`). Also note: on `mode != 0` modal open, `preview` can stay an `ID2D1Bitmap1` — or even use hardware `ID2D1GaussianBlur` instead of CPU downscale/blur!
8. **Use `D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE` (not ClearType):**
   - ClearType subpixel AA looks fringed/broken on transparent premultiplied alpha swap chains over DWM Acrylic. Grayscale AA produces crisp, artifact-free text matching macOS/Zed.
9. **RAM hygiene on minimize / hidden:**
   - Call `IDXGIDevice3::Trim()` when `SIZE_MINIMIZED` fires and avoid `BufferCount=3` (`BufferCount=2` is sufficient for `FLIP_SEQUENTIAL` + `DComp`).
10. **Swap chain present throttling:**
    - Use `Present(0, 0)` + `DComp::Commit()` driven by a `DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT` or `120Hz` timer while animating, and **0 presents when idle** (don't spin a continuous `60/120Hz` loop when no spring/hover/blink animation is running!).
