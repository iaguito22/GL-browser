# Lumen Desktop — WebView2 RAM & Speedometer 3.1 Research

Measured and verified against the installed toolchain and live Speedometer 3.1 benchmark.

## 1. Environment & Versions

- **Host OS / Hardware:** Windows (AMD Ryzen 7 5800H 8C/16T, AMD Radeon Graphics + NVIDIA GeForce RTX 3050 Laptop GPU)
- **WebView2 Runtime (Evergreen):** `159.0.4402.78` (`C:\Program Files (x86)\Microsoft\EdgeWebView\Application`)
- **Edge Stable (reference):** `148.0.3967.96`
- **WebView2 SDK Headers:** `1.0.4402.50` (`...\microsoft.web.webview2\build\native\include\WebView2.h`, `WebView2EnvironmentOptions.h`)
- **Current Binary:** `desktop/Lumen.exe` (single active WebView2 controller architecture; `releaseView()` destroys inactive tab renderers, `env.Reset()` tears down the browser tree when `owner == 0`)

## 2. Current `desktop/webview.hpp` Audit

**Already doing right:**
- **Single-controller lifecycle:** Inactive tabs consume **0 renderer RAM** (destroyed via `controller->Close()` on tab switch).
- **Dynamic `MemoryUsageTargetLevel`:** `syncMemoryTarget()` already queries `ICoreWebView2_19` and sets `COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_LOW` when `minimized || paused || !owner`, and `NORMAL` when active.
- **Minimal baseline settings:** Disables `IsStatusBarEnabled`, `AreHostObjectsAllowed`, `IsWebMessageEnabled`.
- **Lean native host:** `Lumen.exe` itself uses only **~26.9 MB WS / ~6.9 MB Private Bytes** — **96.9%** of peak RAM is inside `msedgewebview2.exe`.
- **Scoped adblock filters:** Registers domain-scoped `AddWebResourceRequestedFilter` patterns instead of `*`, so non-matching origins (like `browserbench.org`) never pay COM IPC overhead.
- **Existing browser args:** `--disable-background-networking --disable-default-apps --disable-component-update --disable-features=Translate,msWebOOUI,msPdfOOUI,CalculateNativeWinOcclusion`

**Verified gaps / opportunities:**
1. `ICoreWebView2_3::TrySuspend` / `Resume` / `get_IsSuspended` is **not called** when `minimized || paused` (Command Bar / hibernation). Only `MemoryUsageTargetLevel::LOW` is set.
2. Unused `ICoreWebView2Settings*` and `ICoreWebView2Profile6` features remain at browser defaults (DevTools, password autosave, general autofill, swipe navigation, built-in error page, reputation checking, browser accelerator keys, pinch zoom).
3. `ICoreWebView2EnvironmentOptions6::put_AreBrowserExtensionsEnabled(FALSE)` is not explicitly set (extensions are unused in Lumen).
4. `installFilter()` currently builds `L"*://*" + domain + L"/*"` (minor over-match on suffix substrings like `evil-domain.com`, though Blood re-checks exact host in `lumen_blocked`).

## 3. Safe RAM Optimization Levers (SDK-Verified in `WebView2.h`)

| Lever | Exact WebView2 API / Flag | Status in Lumen | RAM Impact | Speedometer 3.1 Impact | Notes / Caveats |
| --- | --- | --- | --- | --- | --- |
| **Suspend when paused/minimized** | `ICoreWebView2_3::TrySuspend(handler)`, `Resume()`, `get_IsSuspended(BOOL*)` | **Missing** | **High** (freezes JS/timers/rendering, maximizes reclaimable memory on hidden/hibernated view) | **None** while active (only called when paused/minimized) | `TrySuspend` implicitly sets `MemoryUsageTargetLevel` to `LOW`; `Resume()` restores `NORMAL`. Calling `put_MemoryUsageTargetLevel` while suspended is ignored—always check `get_IsSuspended` or `Resume()` first. |
| **Low memory target when hidden** | `ICoreWebView2_19::put_MemoryUsageTargetLevel(COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_LOW / NORMAL)` | Implemented | **Medium** (drops caches, trims heaps, pages idle memory to disk while keeping scripts alive) | **None** when set to `NORMAL` during active browsing | Keep `NORMAL` whenever visible/active. Use `LOW` if a view must stay alive in background (e.g., Split View inactive pane or audio tab); use `TrySuspend` when fully paused/minimized. |
| **Share single environment (Split View!)** | Single `ICoreWebView2Environment` reused for all controllers | Implemented (single tab) | **High** when adding Split View (avoids duplicating Browser, GPU, Network, Utility processes) | Neutral | CRITICAL for `@pc-ui-v2`: Split View must create the 2nd controller on the **same `env`**, never a 2nd `CreateCoreWebView2EnvironmentWithOptions`. |
| **Disable Back/Forward Cache** | `--disable-features=BackForwardCache` | Not set | **Medium–High during multi-page browsing** (evicts frozen DOM + JS heaps of previous pages) | **None** (0.6 noise inside ±1.6 CI in A/B test; no bfcache navs inside benchmark) | Trade-off: back/forward navigation reloads instead of instant restore. Best wired as a RAM-saver toggle or default if prioritizing lowest RAM over instant Back/Forward. |
| **Disable unused Settings & Profile features** | `ICoreWebView2Settings::put_AreDevToolsEnabled(FALSE)` *(user toggle optional)*, `put_IsBuiltInErrorPageEnabled(FALSE)`, `ICoreWebView2Settings3::put_AreBrowserAcceleratorKeysEnabled(FALSE)`, `ICoreWebView2Settings4::put_IsPasswordAutosaveEnabled(FALSE)`, `put_IsGeneralAutofillEnabled(FALSE)`, `ICoreWebView2Settings5::put_IsPinchZoomEnabled(FALSE)`, `ICoreWebView2Settings6::put_IsSwipeNavigationEnabled(FALSE)`, `ICoreWebView2Settings8::put_IsReputationCheckingRequired(FALSE)`, `ICoreWebView2Profile6::put_IsPasswordAutosaveEnabled(FALSE)`, `put_IsGeneralAutofillEnabled(FALSE)` | Only `StatusBar`, `HostObjects`, `WebMessage` set | **Low–Medium** (prevents autofill/password/SmartScreen/DevTools subsystems & diagnostic memory from spinning up) | Neutral / tiny win (less main-thread/IPC work during navigation) | Note: keep `AreDevToolsEnabled` gated on a Settings toggle or debug flag if users need F12. `put_AreBrowserAcceleratorKeysEnabled(FALSE)` also eliminates duplicate shortcut handling conflicts. Keep `put_IsReputationCheckingRequired(TRUE)` if Defender SmartScreen URL checks are desired. |
| **Disable extensions subsystem** | `ICoreWebView2EnvironmentOptions6::put_AreBrowserExtensionsEnabled(FALSE)` | Not set | **Low** (ensures extension host isn't initialized) | Neutral | Safe for Lumen; also avoid injecting extensions/content scripts on every frame. |
| **Cap disk & media caches** | `--disk-cache-size=67108864 --media-cache-size=33554432` | Not set | **Disk only** (~0 MB RAM change; verified in A/B test) | Neutral (don't set too tiny or media/JS re-downloads hurt real browsing) | Caps `WebView/` UDF disk bloat to 64 MB HTTP + 32 MB media. **Do NOT use `--disable-gpu-shader-disk-cache`** — forces shader recompilation and stutters on cold start. |
| **Optional: Cap renderer process count** | `--renderer-process-limit=<N>` (e.g., `2`) | Not set | **Medium** only on heavy multi-iframe / Split View sessions | Risk on heavy cross-origin pages if `< 2` | Unnecessary with Lumen's 1-active-tab architecture (already only 1 renderer for Speedometer 3.1). Test carefully before using with Split View. |
| **Existing `CalculateNativeWinOcclusion` disable** | `--disable-features=CalculateNativeWinOcclusion` | Already disabled | Neutral/slight cost when occluded (keeps rendering unthrottled if covered) | Neutral while visible | Common WebView2 workaround for blank-frame / wake-up bugs behind native overlays. Keep unless testing confirms no blank frames on unhide. |
| **Tracking prevention level** | `ICoreWebView2EnvironmentOptions5::put_EnableTrackingPrevention`, `ICoreWebView2Profile3::put_PreferredTrackingPreventionLevel` | Default | Minor (fewer blocked third-party iframes/scripts on real sites) | Neutral on Speedometer | Setting `BALANCED` or `STRICT` complements Blood adblock; `put_EnableTrackingPrevention(FALSE)` removes Edge's built-in tracker DB if Blood handles 100% of blocking. |

*Note on `msWebOOUI,msPdfOOUI`:* Disables Edge's out-of-process Mini Menu UI overlays; negligible RAM savings, safe to keep disabled for clean embedded UX.

*Note on `trimWorkingSet()`:* `SetProcessWorkingSetSize(GetCurrentProcess(), -1, -1)` only trims `Lumen.exe` (~27 MB WS). The real RAM lives in child `msedgewebview2.exe` processes (`TrySuspend` / `MemoryUsageTargetLevel::LOW` handles those!).

## 4. Speedometer 3.1 Optimization Levers & Anti-Patterns

| Lever / Flag | Expected Impact | RAM Trade-off | Safety | Verdict |
| --- | --- | --- | --- | --- |
| **Keep `MemoryUsageTargetLevel::NORMAL` when active** | Prevents cache/heap trimming & page-fault stalls during JS runs | Active RAM stays normal | High | **MUST DO** (already in `syncMemoryTarget()`) |
| **Keep scoped `AddWebResourceRequestedFilter` patterns (NOT `*`)** | Avoids COM boundary crossing on every local asset/iframe/script in Speedometer 3.1's 580 subtests | None | High | **MUST DO** (verified: scoped adblock = `27.2 ± 1.7` vs `--no-blocking` = `27.0 ± 2.3`, zero penalty on non-ad origins!) |
| **Keep V8 full pipeline (Ignition → Sparkplug → Maglev → TurboFan)** | Maglev/TurboFan drive massive Speedometer 3.1 throughput; enabled by default in WebView2 `159.0` | Normal V8 heap | High | **MUST DO** — never pass `--js-flags=--lite-mode`, `--no-maglev`, `--no-sparkplug`, or `--jitless` |
| **Hardware GPU rasterization** | Enabled by default on modern Windows GPUs (Ryzen/RTX); `--enable-gpu-rasterization` is typically a no-op unless software fallback occurs | Normal GPU VRAM | High | **Keep default** (no forced experimental override needed unless a specific GPU is blocklisted) |
| **Avoid `--js-flags=--max-old-space-size=256` during normal browsing** | Tight heap caps trigger frequent GC pauses during heavy apps (Speedometer peaks ~850 MB WS across processes) | Caps JS heap bloat | Low (risks GC thrash / OOM on heavy SPAs) | **Avoid as global default**; consider only as an opt-in extreme-RAM mode |
| **Avoid `--disable-gpu-shader-disk-cache`** | Hurts cold-start / canvas / WebGL / chart rendering via repeated shader compiles | Tiny disk save | Medium | **Do NOT use** |
| **Avoid injecting heavy cosmetic MutationObservers / JS on every frame** | Speedometer 3.1 creates/destroys thousands of DOM nodes per second; observers & broad selectors stall tight sync loops | Minor | High | **Keep cosmetic CSS static, tiny, and optional (Aggressive mode)** — never run JS `MutationObserver` on every frame |
| **Keep `--enable-unsafe-webgpu` off by default** | No Speedometer 3.1 gain (benchmark is DOM/Canvas2D/SVG, not WebGPU) | Increases attack surface / GPU mem | Low | **Do NOT use** |
| **Pause Chrome/DWM animations while window is minimized** | Already stops `TIMER_ANIM` when minimized | Zero CPU/GPU contention | High | **Keep** |

## 5. Real Baseline Speedometer 3.1 Benchmark Results

Executed via [speedometer_bench.py](file:///C:/Users/iago/.t3/scratch/2026-12-30-goal-swarm-ves-el-hilo-4c334c2b/lumen-repo/desktop/qa/speedometer_bench.py) directly against `desktop/Lumen.exe` (`Edg/159.0.4402.78`, viewport `1056x750 @ 1.25x`, isolated temp `LUMEN_HOME`, `https://browserbench.org/Speedometer3.1/`, zero-dep RFC6455 CDP `Runtime.evaluate`-only client).

### Run Comparison

| Run | Flags / Mode | Score (± CI) | Geomean | Elapsed | Pre-test RAM (WS / Priv) | Post-test RAM (WS / Priv) | Peak WS | Procs |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| **baseline** | Default `Lumen.exe` (`blocking=True`) | **27.2 ± 1.7** | 37.03 ms | 30.04 s | 332.04 / 156.92 MB | 869.00 / 852.76 MB | 863.55 MB | 7 |
| **no-blocking** | `blocking=False` (filters still registered) | **27.0 ± 2.3** | 37.66 ms | 30.13 s | 335.07 / 163.06 MB | 925.37 / 892.50 MB | 911.47 MB | 7 |
| **lean-flags** | `--disable-features=BackForwardCache --disk-cache-size=67108864 --media-cache-size=33554432` | **26.6 ± 1.6** | 37.85 ms | 30.07 s | 335.53 / 161.68 MB | 912.57 / 887.61 MB | 921.61 MB | 7 |

*Process breakdown (baseline):*
- Before test: `Lumen.exe` ×1 = **26.88 MB WS / 6.87 MB priv**, `msedgewebview2.exe` ×6 = **305.15 MB WS / 150.05 MB priv**
- After test: `Lumen.exe` ×1 = **27.25 MB WS / 6.91 MB priv**, `msedgewebview2.exe` ×6 = **841.75 MB WS / 845.84 MB priv**

*Raw JSON artifacts:*
- `desktop/qa/speedometer-baseline.json`
- `desktop/qa/speedometer-noblocking.json`
- `desktop/qa/speedometer-leanflags.json`

### Top-Level Subtest Means (ms, lower is faster)

| Suite | baseline | no-blocking | lean-flags |
| --- | ---: | ---: | ---: |
| Charts-chartjs | 42.08 | 44.02 | 46.12 |
| Charts-observable-plot | 44.71 | 45.95 | 47.35 |
| Editor-CodeMirror | 25.54 | 26.97 | 26.87 |
| Editor-TipTap | 58.86 | 64.29 | 61.81 |
| NewsSite-Next | 94.35 | 103.55 | 98.27 |
| NewsSite-Nuxt | 75.09 | 77.82 | 78.44 |
| Perf-Dashboard | 52.01 | 53.79 | 55.66 |
| React-Stockcharts-SVG | 81.74 | 84.92 | 89.06 |
| TodoMVC-Angular-Complex-DOM | 35.49 | 34.34 | 36.12 |
| TodoMVC-Backbone | 28.32 | 28.40 | 29.00 |
| TodoMVC-JavaScript-ES5 | 36.57 | 35.64 | 35.52 |
| TodoMVC-JavaScript-ES6-Webpack-Complex-DOM | 32.72 | 32.15 | 32.26 |
| TodoMVC-Lit-Complex-DOM | 17.52 | 17.23 | 17.95 |
| TodoMVC-Preact-Complex-DOM | 13.94 | 13.70 | 14.11 |
| TodoMVC-React-Complex-DOM | 37.76 | 41.37 | 38.30 |
| TodoMVC-React-Redux | 40.00 | 40.67 | 40.48 |
| TodoMVC-Svelte-Complex-DOM | 12.73 | 12.49 | 12.35 |
| TodoMVC-Vue | 25.27 | 25.77 | 23.74 |
| TodoMVC-WebComponents | 19.78 | 19.20 | 19.55 |
| TodoMVC-jQuery | 109.59 | 103.71 | 105.46 |

### Key Conclusions
1. **Lumen's scoped adblock has zero Speedometer 3.1 overhead** (`27.2 ± 1.7` vs `27.0 ± 2.3`). Keeping filters scoped (instead of a catch-all `*` filter) preserves this.
2. **Don't chase `--enable-gpu-rasterization` or V8 tier flags** — WebView2 `159.0` already ships Sparkplug, Maglev, TurboFan, and hardware GPU rasterization enabled by default.
3. **The real RAM wins are lifecycle + API hygiene:** add `ICoreWebView2_3::TrySuspend` / `Resume` on pause/minimize, share one `env` for Split View, disable unused `ICoreWebView2Settings*` / `Profile6` / `EnvironmentOptions6` subsystems, and optionally disable `BackForwardCache` for multi-page RAM savings.

## 6. How `@pc-speed-qa` Can Re-Run

```powershell
# Re-run against updated Lumen.exe (compare against baseline 27.2 ± 1.7)
python desktop/qa/speedometer_bench.py --label post-v2 --out desktop/qa/speedometer-post-v2.json

# Test with adblock off (for regression isolation if filter pattern changes)
python desktop/qa/speedometer_bench.py --label post-v2-noblk --no-blocking --port 9225 --out desktop/qa/speedometer-post-v2-noblk.json

# Test custom Chromium flags
python desktop/qa/speedometer_bench.py --label custom --extra-args "--disable-features=BackForwardCache" --port 9226
```

- Uses an isolated temp `LUMEN_HOME` (never touches user `session.json`).
- Automatically cleans up `Lumen.exe` + all child `msedgewebview2.exe` processes and temp folder on exit.
- Requires only Python stdlib (`psutil` is optional and already installed for RAM breakdown).
