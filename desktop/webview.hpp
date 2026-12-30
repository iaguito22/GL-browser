#pragma once
#include "host.hpp"
#include <WebView2EnvironmentOptions.h>

static void metadata() {
    if (!web || !owner)
        return;
    LPWSTR src = nullptr, title = nullptr;
    web->get_Source(&src);
    web->get_DocumentTitle(&title);
    Event e(30, 0, src ? src : L"");
    e.owner = owner;
    e.title = title && *title ? title : clean(e.text);
    CoTaskMemFree(src);
    CoTaskMemFree(title);
    if (allowed(e.text) && e.text.size() < 32768 && (e.text.size() < 10922 || utf8(e.text).size() < 32768)) {
        if (e.title.size() > 480)
            e.title.resize(480);
        if (!queue.empty() && queue.back().code == 30 && queue.back().owner == owner)
            queue.back() = std::move(e);
        else
            enqueue(std::move(e));
    }
}
static vector<wstring> patterns;
extern "C" void lumen_block_rule(Bytes domain, size_t n) {
    patterns.push_back(L"*://*" + wide(domain, n) + L"/*");
}
static void syncMemoryTarget() {
    ComPtr<ICoreWebView2_19> v19;
    if (web && SUCCEEDED(web.As(&v19))) {
        bool low = minimized || paused || !owner;
        v19->put_MemoryUsageTargetLevel(low ? COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_LOW
                                            : COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_NORMAL);
    }
}
static void installFilter() {
    if (!web)
        return;
    // Only matched subresources cross the COM boundary. Recheck exact host in Blood.
    for (const auto &pattern : patterns)
        web->AddWebResourceRequestedFilter(pattern.c_str(), COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
    EventRegistrationToken t;
    web->add_WebResourceRequested(
        Callback<ICoreWebView2WebResourceRequestedEventHandler>([](auto *, auto *a) -> HRESULT {
            if (!blocking || !env)
                return S_OK;
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT type;
            a->get_ResourceContext(&type);
            if (type == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT)
                return S_OK;
            ComPtr<ICoreWebView2WebResourceRequest> req;
            LPWSTR uri = nullptr;
            if (FAILED(a->get_Request(&req)) || FAILED(req->get_Uri(&uri)))
                return S_OK;
            auto host = utf8(domain(uri));
            CoTaskMemFree(uri);
            if (lumen_blocked(reinterpret_cast<Bytes>(host.data()), host.size())) {
                ComPtr<ICoreWebView2WebResourceResponse> empty;
                if (SUCCEEDED(env->CreateWebResourceResponse(nullptr, 204, L"No Content", L"", &empty))) {
                    a->put_Response(empty.Get());
                    ++blockedCount;
                }
            }
            return S_OK;
        }).Get(),
        &t);
}
static void attach() {
    EventRegistrationToken t;
    const auto id = epoch;
    ComPtr<ICoreWebView2Settings> settings;
    web->get_Settings(&settings);
    settings->put_IsStatusBarEnabled(FALSE);
    settings->put_AreHostObjectsAllowed(FALSE);
    settings->put_IsWebMessageEnabled(FALSE);
    ComPtr<ICoreWebView2Controller2> c2;
    if (SUCCEEDED(controller.As(&c2)))
        c2->put_DefaultBackgroundColor({255, 28, 28, 36});
    ComPtr<ICoreWebView2_13> v13;
    ComPtr<ICoreWebView2Profile> profile;
    if (SUCCEEDED(web.As(&v13)) && SUCCEEDED(v13->get_Profile(&profile)))
        profile->put_PreferredColorScheme(COREWEBVIEW2_PREFERRED_COLOR_SCHEME_DARK);
    syncMemoryTarget();
    installFilter();
    controller->add_AcceleratorKeyPressed(
        Callback<ICoreWebView2AcceleratorKeyPressedEventHandler>([id](auto *, auto *a) -> HRESULT {
            COREWEBVIEW2_KEY_EVENT_KIND kind;
            UINT k;
            a->get_KeyEventKind(&kind);
            a->get_VirtualKey(&k);
            if (id == epoch && accelerator(k)) {
                a->put_Handled(TRUE);
                if (kind == COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN)
                    keyEvent(k);
            }
            return S_OK;
        }).Get(),
        &t);
    web->add_NavigationStarting(
        Callback<ICoreWebView2NavigationStartingEventHandler>([id](auto *, auto *a) -> HRESULT {
            LPWSTR uri = nullptr;
            a->get_Uri(&uri);
            if (id != epoch || !uri || !allowed(uri))
                a->put_Cancel(TRUE);
            else {
                loading = true;
                failed = false;
                redraw();
            }
            CoTaskMemFree(uri);
            return S_OK;
        }).Get(),
        &t);
    web->add_HistoryChanged(
        Callback<ICoreWebView2HistoryChangedEventHandler>([id](auto *v, auto *) -> HRESULT {
            if (id != epoch)
                return S_OK;
            BOOL b = FALSE, f = FALSE;
            v->get_CanGoBack(&b);
            v->get_CanGoForward(&f);
            canBack = b;
            canForward = f;
            metadata();
            redraw();
            return S_OK;
        }).Get(),
        &t);
    web->add_DocumentTitleChanged(
        Callback<ICoreWebView2DocumentTitleChangedEventHandler>([id](auto *, auto *) -> HRESULT {
            if (id == epoch)
                metadata();
            return S_OK;
        }).Get(),
        &t);
    web->add_NavigationCompleted(
        Callback<ICoreWebView2NavigationCompletedEventHandler>([id](auto *v, auto *a) -> HRESULT {
            if (id != epoch)
                return S_OK;
            loading = false;
            BOOL ok = FALSE;
            a->get_IsSuccess(&ok);
            if (ok && restoreY) {
                auto script =
                    L"(()=>{let y=" + std::to_wstring(std::min<U>(restoreY, 100000000)) +
                    L",n=0;function "
                    L"restore(){scrollTo(0,y);if(scrollY+1<y&&++n<10)setTimeout(restore,120)}restore()})()";
                v->ExecuteScript(script.c_str(), nullptr);
            }
            restoreY = 0;
            metadata();
            redraw();
            return S_OK;
        }).Get(),
        &t);
    web->add_NewWindowRequested(
        Callback<ICoreWebView2NewWindowRequestedEventHandler>([id](auto *, auto *a) -> HRESULT {
            a->put_Handled(TRUE);
            LPWSTR uri = nullptr;
            BOOL gesture = FALSE;
            a->get_IsUserInitiated(&gesture);
            a->get_Uri(&uri);
            if (id == epoch && gesture && uri && allowed(uri))
                enqueue(Event(10, 0, uri));
            CoTaskMemFree(uri);
            return S_OK;
        }).Get(),
        &t);
    web->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>([id](auto *, auto *a) -> HRESULT {
                               COREWEBVIEW2_PROCESS_FAILED_KIND k;
                               a->get_ProcessFailedKind(&k);
                               if (id == epoch &&
                                   (k == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED ||
                                    k == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED))
                                   report(L"Web process stopped");
                               return S_OK;
                           }).Get(),
                           &t);
}
static void updateView() {
    bool show = controller && !mode && !modalClosing && !failed && owner && !paused && !IsIconic(win);
    if (pendingBlur && mode && !IsIconic(win))
        return;
    if (controller)
        controller->put_IsVisible(show);
    ShowWindow(panel, show ? SW_SHOWNOACTIVATE : SW_HIDE);
    if (show) {
        wall.reset();
        RECT r;
        GetClientRect(panel, &r);
        controller->put_Bounds(r);
    }
}
static void releaseView() {
    ++epoch;
    pendingBlur = false;
    ++blurToken;
    if (controller)
        controller->Close();
    web.Reset();
    controller.Reset();
    canBack = canForward = loading = failed = false;
    preview.reset();
    ShowWindow(panel, SW_HIDE);
}
static void targetView() {
    if (!owner || creating || initializing || controller)
        return;
    if (!env) {
        initializing = true;
        auto options = Make<CoreWebView2EnvironmentOptions>();
        if (options) {
            options->put_AdditionalBrowserArguments(
                L"--disable-background-networking --disable-default-apps --disable-component-update "
                L"--disable-features=Translate,msWebOOUI,msPdfOOUI,CalculateNativeWinOcclusion");
        }
        auto hr = CreateCoreWebView2EnvironmentWithOptions(
            nullptr, (folder + L"\\WebView").c_str(), options.Get(),
            Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
                [](HRESULT hr, ICoreWebView2Environment *e) -> HRESULT {
                    initializing = false;
                    if (FAILED(hr) || !e)
                        report(L"WebView2 runtime unavailable");
                    else if (owner) {
                        env = e;
                        targetView();
                    }
                    return S_OK;
                })
                .Get());
        if (FAILED(hr)) {
            initializing = false;
            report(L"Unable to start WebView2");
        }
        return;
    }
    creating = true;
    auto hr = env->CreateCoreWebView2Controller(
        panel, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                   [](HRESULT hr, ICoreWebView2Controller *c) -> HRESULT {
                       creating = false;
                       if (FAILED(hr) || !c) {
                           report(L"Unable to create WebView2");
                           return S_OK;
                       }
                       if (!owner) {
                           c->Close();
                           env.Reset();
                           return S_OK;
                       }
                       controller = c;
                       controller->get_CoreWebView2(&web);
                       attach();
                       updateView();
                       if (FAILED(web->Navigate(address.c_str())))
                           report(L"Invalid address");
                       if (!mode && !modalClosing)
                           controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
                       return S_OK;
                   })
                   .Get());
    if (FAILED(hr)) {
        creating = false;
        report(L"Unable to open WebView2");
    }
}
extern "C" void lumen_render(U id, Bytes u, size_t n, U y) {
    address = wide(u, n);
    if (owner == id && web && !failed) {
        restoreY = 0;
        web->Navigate(address.c_str());
        return;
    }
    releaseView();
    owner = id;
    restoreY = y;
    if (owner) {
        loading = true;
        targetView();
    } else if (!creating) {
        env.Reset();
        releaseDrawCache();
        trimWorkingSet();
    }
    redraw();
}
static void blurPage() {
    if (!web || !controller || failed)
        return;
    ComPtr<IStream> capture;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &capture)))
        return;
    pendingBlur = true;
    SetTimer(win, TIMER_BLUR, 140, nullptr);
    web->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_JPEG, capture.Get(),
                        Callback<ICoreWebView2CapturePreviewCompletedHandler>([capture, id = ++blurToken](
                                                                                  HRESULT hr) -> HRESULT {
                            if (FAILED(hr) || !mode || id != blurToken)
                                return S_OK;
                            capture->Seek({}, STREAM_SEEK_SET, nullptr);
                            Bitmap image(capture.Get());
                            if (image.GetLastStatus() != Ok)
                                return S_OK;
                            auto thumb = std::make_unique<Bitmap>(48, 32);
                            {
                                Graphics g(thumb.get());
                                g.SetInterpolationMode(InterpolationModeHighQualityBilinear);
                                g.DrawImage(&image, 0, 0, 48, 32);
                            }
                            preview = std::move(thumb);
                            PostMessageW(win, WM_TIMER, TIMER_BLUR, 0);
                            return S_OK;
                        }).Get());
}
