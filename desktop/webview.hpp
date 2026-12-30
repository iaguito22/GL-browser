#pragma once
#include "drawing.hpp"
#include <WebView2EnvironmentOptions.h>

static vector<wstring> patterns;
static wstring cachedCosmeticCss;
static bool cosmeticCssLoaded = false;

extern "C" void lumen_block_rule(Bytes dom, size_t n) {
    patterns.push_back(L"*://*" + wide(dom, n) + L"/*");
}

static const wstring &getCosmeticCss() {
    if (!cosmeticCssLoaded) {
        cosmeticCssLoaded = true;
        unsigned char buf[1024] = {};
        U n = lumen_cosmetic_css(buf, sizeof(buf));
        if (n > 0 && n <= sizeof(buf)) {
            cachedCosmeticCss = wide(buf, size_t(n));
        }
    }
    return cachedCosmeticCss;
}

static wstring jsEscape(const wstring &s) {
    wstring out;
    out.reserve(s.size() + 16);
    for (wchar_t c : s) {
        if (c == L'\\' || c == L'\'' || c == L'"') {
            out.push_back(L'\\');
            out.push_back(c);
        } else if (c == L'\n') {
            out += L"\\n";
        } else if (c == L'\r') {
            continue;
        } else {
            out.push_back(c);
        }
    }
    return out;
}

static void injectCosmeticIfAllowed(ICoreWebView2 *v, const wstring &pageHost) {
    if (!v || !blocking || settingsState.adblockLevel < 1 || !settingsState.cosmeticFilter || !cosmeticMeta)
        return;
    if (isAllowlisted(pageHost))
        return;
    const auto &css = getCosmeticCss();
    if (css.empty())
        return;
    size_t brace = css.find(L'{');
    if (brace == wstring::npos || brace == 0)
        return;
    wstring sel = jsEscape(css.substr(0, brace));
    wstring script = L"(()=>{if(document.getElementById('lumen-cosmetic'))return;"
                     L"if(!document.querySelector('" +
                     sel +
                     L"'))return;"
                     L"const s=document.createElement('style');s.id='lumen-cosmetic';"
                     L"s.textContent='" +
                     jsEscape(css) + L"';(document.head||document.documentElement).appendChild(s);})()";
    v->ExecuteScript(script.c_str(), nullptr);
}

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

static void applyLeanSettings(ICoreWebView2 *targetWeb) {
    if (!targetWeb)
        return;
    ComPtr<ICoreWebView2Settings> s;
    if (SUCCEEDED(targetWeb->get_Settings(&s)) && s) {
        s->put_IsStatusBarEnabled(FALSE);
        s->put_AreHostObjectsAllowed(FALSE);
        s->put_IsWebMessageEnabled(FALSE);
        s->put_IsBuiltInErrorPageEnabled(FALSE);
        s->put_AreDevToolsEnabled(FALSE);
        ComPtr<ICoreWebView2Settings3> s3;
        if (SUCCEEDED(s.As(&s3)))
            s3->put_AreBrowserAcceleratorKeysEnabled(FALSE);
        ComPtr<ICoreWebView2Settings4> s4;
        if (SUCCEEDED(s.As(&s4))) {
            s4->put_IsPasswordAutosaveEnabled(FALSE);
            s4->put_IsGeneralAutofillEnabled(FALSE);
        }
        ComPtr<ICoreWebView2Settings5> s5;
        if (SUCCEEDED(s.As(&s5)))
            s5->put_IsPinchZoomEnabled(FALSE);
        ComPtr<ICoreWebView2Settings6> s6;
        if (SUCCEEDED(s.As(&s6)))
            s6->put_IsSwipeNavigationEnabled(FALSE);
    }
    ComPtr<ICoreWebView2_13> v13;
    ComPtr<ICoreWebView2Profile> profile;
    if (SUCCEEDED(targetWeb->QueryInterface(IID_PPV_ARGS(&v13))) && SUCCEEDED(v13->get_Profile(&profile)) &&
        profile) {
        profile->put_PreferredColorScheme(COREWEBVIEW2_PREFERRED_COLOR_SCHEME_DARK);
        ComPtr<ICoreWebView2Profile6> p6;
        if (SUCCEEDED(profile.As(&p6))) {
            p6->put_IsPasswordAutosaveEnabled(FALSE);
            p6->put_IsGeneralAutofillEnabled(FALSE);
        }
    }
}

static void syncMemoryTarget() {
    if (!web)
        return;
    bool wantLow = minimized || paused || !owner;
    ComPtr<ICoreWebView2_3> v3;
    if (SUCCEEDED(web.As(&v3))) {
        BOOL suspended = FALSE;
        v3->get_IsSuspended(&suspended);
        isViewSuspended = suspended != FALSE;
        if (wantLow) {
            if (!isViewSuspended && !IsWindowVisible(panel)) {
                v3->TrySuspend(Callback<ICoreWebView2TrySuspendCompletedHandler>(
                                   [](HRESULT hr, BOOL ok) -> HRESULT {
                                       if (SUCCEEDED(hr) && ok)
                                           isViewSuspended = true;
                                       return S_OK;
                                   })
                                   .Get());
                return;
            }
            if (isViewSuspended)
                return; // Never call put_MemoryUsageTargetLevel while suspended!
        } else if (isViewSuspended) {
            v3->Resume();
            isViewSuspended = false;
            return; // Resume restores NORMAL automatically.
        }
    }
    ComPtr<ICoreWebView2_19> v19;
    if (SUCCEEDED(web.As(&v19))) {
        v19->put_MemoryUsageTargetLevel(wantLow ? COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_LOW
                                                : COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_NORMAL);
    }
}

static void installFilterOn(ICoreWebView2 *targetWeb, bool isPrimary) {
    if (!targetWeb)
        return;
    // Scoped hot filters ONLY (never catch-all * — preserves Speedometer 3.1!).
    for (const auto &pattern : patterns)
        targetWeb->AddWebResourceRequestedFilter(pattern.c_str(), COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
    EventRegistrationToken t;
    targetWeb->add_WebResourceRequested(
        Callback<ICoreWebView2WebResourceRequestedEventHandler>([isPrimary](auto *sender, auto *a) -> HRESULT {
            if (!blocking || settingsState.adblockLevel == 0 || !env)
                return S_OK;
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT type;
            a->get_ResourceContext(&type);
            bool isDoc = (type == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT);
            if (isDoc)
                return S_OK;
            // Respect per-site allowlist for current document!
            LPWSTR docUri = nullptr;
            if (SUCCEEDED(sender->get_Source(&docUri)) && docUri) {
                bool docAllowed = isAllowlisted(clean(docUri));
                CoTaskMemFree(docUri);
                if (docAllowed)
                    return S_OK;
            }
            ComPtr<ICoreWebView2WebResourceRequest> req;
            LPWSTR uri = nullptr;
            if (FAILED(a->get_Request(&req)) || FAILED(req->get_Uri(&uri)) || !uri)
                return S_OK;
            wstring wuri(uri);
            CoTaskMemFree(uri);
            wstring reqHost = clean(wuri);
            if (isAllowlisted(reqHost))
                return S_OK;
            auto u8 = utf8(wuri);
            bool hitBlock = lumen_blocked_url(reinterpret_cast<Bytes>(u8.data()), u8.size(),
                                              U(std::clamp(settingsState.adblockLevel, 0, 2)), isDoc);
            if (!hitBlock) {
                auto hostU8 = utf8(domain(wuri));
                if (settingsState.adblockLevel >= 2 &&
                    lumen_blocked(reinterpret_cast<Bytes>(hostU8.data()), hostU8.size()))
                    hitBlock = true;
            }
            if (hitBlock) {
                ComPtr<ICoreWebView2WebResourceResponse> empty;
                if (SUCCEEDED(env->CreateWebResourceResponse(nullptr, 204, L"No Content", L"", &empty))) {
                    a->put_Response(empty.Get());
                    ++blockedCount;
                    if (isPrimary && shieldOpen)
                        redraw();
                }
            }
            return S_OK;
        }).Get(),
        &t);
}

static void attachFavicon(ICoreWebView2 *targetWeb, bool isPrimary) {
    ComPtr<ICoreWebView2_15> v15;
    if (!targetWeb || FAILED(targetWeb->QueryInterface(IID_PPV_ARGS(&v15))) || !v15)
        return;
    EventRegistrationToken t;
    v15->add_FaviconChanged(
        Callback<ICoreWebView2FaviconChangedEventHandler>([isPrimary](ICoreWebView2 *sender, IUnknown *) -> HRESULT {
            LPWSTR src = nullptr;
            if (FAILED(sender->get_Source(&src)) || !src)
                return S_OK;
            wstring host = clean(src);
            CoTaskMemFree(src);
            if (host.empty() || isBuiltInBrand(host))
                return S_OK;
            ComPtr<ICoreWebView2_15> s15;
            if (FAILED(sender->QueryInterface(IID_PPV_ARGS(&s15))))
                return S_OK;
            (void)isPrimary;
            s15->GetFavicon(COREWEBVIEW2_FAVICON_IMAGE_FORMAT_PNG,
                            Callback<ICoreWebView2GetFaviconCompletedHandler>(
                                [host](HRESULT hr, IStream *stream) -> HRESULT {
                                    if (SUCCEEDED(hr) && stream)
                                        cacheFaviconStream(host, stream);
                                    return S_OK;
                                })
                                .Get());
            return S_OK;
        }).Get(),
        &t);
}

static void attach() {
    EventRegistrationToken t;
    const auto id = epoch;
    applyLeanSettings(web.Get());
    ComPtr<ICoreWebView2Controller2> c2;
    if (SUCCEEDED(controller.As(&c2)))
        c2->put_DefaultBackgroundColor({255, 28, 28, 36});
    syncMemoryTarget();
    installFilterOn(web.Get(), true);
    attachFavicon(web.Get(), true);
    controller->add_AcceleratorKeyPressed(
        Callback<ICoreWebView2AcceleratorKeyPressedEventHandler>([id](auto *, auto *a) -> HRESULT {
            COREWEBVIEW2_KEY_EVENT_KIND kind;
            UINT k;
            a->get_KeyEventKind(&kind);
            a->get_VirtualKey(&k);
            if (id == epoch && k == VK_ESCAPE && (shieldOpen || contextOpen || peekOpen || findOpen)) {
                a->put_Handled(TRUE);
                if (kind == COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN) {
                    if (contextOpen)
                        closeContextMenu();
                    else if (shieldOpen) {
                        shieldOpen = false;
                        redraw();
                    } else if (findOpen)
                        closeFind();
                    else if (peekOpen)
                        closePeek();
                }
            } else if (id == epoch && accelerator(k)) {
                a->put_Handled(TRUE);
                if (kind == COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN) {
                    if (k == 'F')
                        openFind();
                    else if (k == VK_OEM_COMMA)
                        palette(91);
                    else if (k == 'P' && GetKeyState(VK_SHIFT) < 0)
                        palette(90);
                    else
                        keyEvent(k);
                }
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
            if (ok) {
                LPWSTR src = nullptr;
                if (SUCCEEDED(v->get_Source(&src)) && src) {
                    injectCosmeticIfAllowed(v, clean(src));
                    CoTaskMemFree(src);
                }
                if (restoreY) {
                    auto script =
                        L"(()=>{let y=" + std::to_wstring(std::min<U>(restoreY, 100000000)) +
                        L",n=0;function "
                        L"restore(){scrollTo(0,y);if(scrollY+1<y&&++n<10)setTimeout(restore,120)}restore()})()";
                    v->ExecuteScript(script.c_str(), nullptr);
                }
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
            if (id == epoch && gesture && uri && allowed(uri)) {
                bool wantPeek = (GetKeyState(VK_SHIFT) < 0) || (GetKeyState(VK_MENU) < 0);
                if (wantPeek)
                    openPeek(uri);
                else
                    enqueue(Event(10, 0, uri));
            }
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

static void releaseSplitView() {
    ++splitEpoch;
    creatingSplit = false;
    if (splitController)
        splitController->Close();
    splitWeb.Reset();
    splitController.Reset();
    if (splitPanel)
        ShowWindow(splitPanel, SW_HIDE);
}

static void targetSplitView() {
    if (!splitActive() || !env || !splitPanel || creatingSplit || splitController)
        return;
    creatingSplit = true;
    U curSplitId = splitTabId;
    wstring target = splitUrl;
    U y = splitScrollY;
    auto hr = env->CreateCoreWebView2Controller(
        splitPanel, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [curSplitId, target, y](HRESULT hr, ICoreWebView2Controller *c) -> HRESULT {
                            creatingSplit = false;
                            if (FAILED(hr) || !c)
                                return S_OK;
                            if (!splitActive() || splitTabId != curSplitId || !owner) {
                                c->Close();
                                return S_OK;
                            }
                            splitController = c;
                            splitController->get_CoreWebView2(&splitWeb);
                            applyLeanSettings(splitWeb.Get());
                            ComPtr<ICoreWebView2Controller2> c2;
                            if (SUCCEEDED(splitController.As(&c2)))
                                c2->put_DefaultBackgroundColor({255, 28, 28, 36});
                            installFilterOn(splitWeb.Get(), false);
                            attachFavicon(splitWeb.Get(), false);
                            EventRegistrationToken t;
                            U id = ++splitEpoch;
                            splitWeb->add_NavigationCompleted(
                                Callback<ICoreWebView2NavigationCompletedEventHandler>(
                                    [id, y](auto *v, auto *a) -> HRESULT {
                                        if (id != splitEpoch)
                                            return S_OK;
                                        BOOL ok = FALSE;
                                        a->get_IsSuccess(&ok);
                                        if (ok) {
                                            LPWSTR src = nullptr;
                                            if (SUCCEEDED(v->get_Source(&src)) && src) {
                                                injectCosmeticIfAllowed(v, clean(src));
                                                CoTaskMemFree(src);
                                            }
                                            if (y) {
                                                auto sc = L"scrollTo(0," +
                                                          std::to_wstring(std::min<U>(y, 100000000)) + L")";
                                                v->ExecuteScript(sc.c_str(), nullptr);
                                            }
                                        }
                                        return S_OK;
                                    })
                                    .Get(),
                                &t);
                            splitController->add_AcceleratorKeyPressed(
                                Callback<ICoreWebView2AcceleratorKeyPressedEventHandler>(
                                    [id](auto *, auto *a) -> HRESULT {
                                        COREWEBVIEW2_KEY_EVENT_KIND kind;
                                        UINT k;
                                        a->get_KeyEventKind(&kind);
                                        a->get_VirtualKey(&k);
                                        if (id == splitEpoch && accelerator(k)) {
                                            a->put_Handled(TRUE);
                                            if (kind == COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN)
                                                keyEvent(k);
                                        }
                                        return S_OK;
                                    })
                                    .Get(),
                                &t);
                            updateView();
                            splitWeb->Navigate(target.c_str());
                            return S_OK;
                        })
                        .Get());
    if (FAILED(hr))
        creatingSplit = false;
}

static void closePeek() {
    if (!peekOpen && !peekController)
        return;
    peekOpen = false;
    ++peekEpoch;
    creatingPeek = false;
    if (peekController)
        peekController->Close();
    peekWeb.Reset();
    peekController.Reset();
    if (peekPanel)
        ShowWindow(peekPanel, SW_HIDE);
    peekUrl.clear();
    peekTitle.clear();
    peekHost.clear();
    updateView();
    redraw();
}

static void openPeek(const wstring &url, const wstring &title) {
    if (!allowed(url) || !env || !peekPanel)
        return;
    closePeek();
    peekOpen = true;
    peekUrl = url;
    peekHost = clean(url);
    peekTitle = title.empty() ? peekHost : title;
    layoutPanelOnly();
    creatingPeek = true;
    U id = ++peekEpoch;
    auto hr = env->CreateCoreWebView2Controller(
        peekPanel, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                       [id, url](HRESULT hr, ICoreWebView2Controller *c) -> HRESULT {
                           creatingPeek = false;
                           if (FAILED(hr) || !c)
                               return S_OK;
                           if (!peekOpen || id != peekEpoch) {
                               c->Close();
                               return S_OK;
                           }
                           peekController = c;
                           peekController->get_CoreWebView2(&peekWeb);
                           applyLeanSettings(peekWeb.Get());
                           ComPtr<ICoreWebView2Controller2> c2;
                           if (SUCCEEDED(peekController.As(&c2)))
                               c2->put_DefaultBackgroundColor({255, 24, 24, 32});
                           installFilterOn(peekWeb.Get(), false);
                           EventRegistrationToken t;
                           peekWeb->add_DocumentTitleChanged(
                               Callback<ICoreWebView2DocumentTitleChangedEventHandler>(
                                   [id](auto *v, auto *) -> HRESULT {
                                       if (id != peekEpoch)
                                           return S_OK;
                                       LPWSTR tt = nullptr;
                                       if (SUCCEEDED(v->get_DocumentTitle(&tt)) && tt && *tt) {
                                           peekTitle = tt;
                                           redraw();
                                       }
                                       CoTaskMemFree(tt);
                                       return S_OK;
                                   })
                                   .Get(),
                               &t);
                           peekWeb->add_NavigationCompleted(
                               Callback<ICoreWebView2NavigationCompletedEventHandler>(
                                   [id](auto *v, auto *a) -> HRESULT {
                                       if (id != peekEpoch)
                                           return S_OK;
                                       BOOL ok = FALSE;
                                       a->get_IsSuccess(&ok);
                                       if (ok) {
                                           LPWSTR src = nullptr;
                                           if (SUCCEEDED(v->get_Source(&src)) && src) {
                                               injectCosmeticIfAllowed(v, clean(src));
                                               CoTaskMemFree(src);
                                           }
                                       }
                                       return S_OK;
                                   })
                                   .Get(),
                               &t);
                           updateView();
                           peekWeb->Navigate(url.c_str());
                           return S_OK;
                       })
                       .Get());
    if (FAILED(hr))
        creatingPeek = false;
    redraw();
}

static void runFind(bool forward, bool reset) {
    if (!web)
        return;
    wstring q;
    if (findEdit) {
        int len = GetWindowTextLengthW(findEdit);
        if (len > 0) {
            q.resize(size_t(len));
            GetWindowTextW(findEdit, q.data(), len + 1);
        }
    }
    if (q.empty()) {
        findMatchCur = findMatchTotal = 0;
        findLastQuery.clear();
        web->ExecuteScript(L"window.getSelection&&window.getSelection().removeAllRanges()", nullptr);
        redraw();
        return;
    }
    if (reset || q != findLastQuery) {
        findLastQuery = q;
        findMatchCur = 0;
    }
    wstring esc = jsEscape(q);
    wstring dir = forward ? L"false" : L"true";
    wstring script = L"(()=>{"
                     L"const q='" +
                     esc +
                     L"';if(!q)return '0/0';"
                     L"const text=(document.body&&document.body.innerText)||'';"
                     L"const ql=q.toLowerCase(),tl=text.toLowerCase();"
                     L"let total=0,pos=0;while((pos=tl.indexOf(ql,pos))!==-1){total++;pos+=ql.length;}"
                     L"const ok=window.find(q,false," +
                     dir +
                     L",true,false,false,false);"
                     L"return (ok?1:0)+'/'+total;"
                     L"})()";
    web->ExecuteScript(
        script.c_str(),
        Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
            [forward, reset](HRESULT hr, LPCWSTR json) -> HRESULT {
                if (SUCCEEDED(hr) && json) {
                    wstring s(json);
                    if (!s.empty() && s.front() == L'"')
                        s.erase(0, 1);
                    if (!s.empty() && s.back() == L'"')
                        s.pop_back();
                    size_t sl = s.find(L'/');
                    if (sl != wstring::npos) {
                        int ok = _wtoi(s.substr(0, sl).c_str());
                        int total = _wtoi(s.substr(sl + 1).c_str());
                        findMatchTotal = std::max(0, total);
                        if (total <= 0)
                            findMatchCur = 0;
                        else if (reset || findMatchCur == 0)
                            findMatchCur = ok ? 1 : 0;
                        else if (forward)
                            findMatchCur = (findMatchCur % total) + 1;
                        else
                            findMatchCur = ((findMatchCur - 2 + total) % total) + 1;
                        redraw();
                    }
                }
                return S_OK;
            })
            .Get());
}

static void updateView() {
    bool hideForOverlay = mode != 0 || modalClosing || failed || !owner || paused || IsIconic(win);
    bool show = controller && !hideForOverlay;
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
    bool showSplit = splitController && splitActive() && !hideForOverlay;
    if (splitController)
        splitController->put_IsVisible(showSplit);
    if (splitPanel)
        ShowWindow(splitPanel, showSplit ? SW_SHOWNOACTIVATE : SW_HIDE);
    if (showSplit && splitPanel) {
        RECT r;
        GetClientRect(splitPanel, &r);
        splitController->put_Bounds(r);
    }
    bool showPeek = peekController && peekOpen && !mode && !modalClosing && !IsIconic(win);
    if (peekController)
        peekController->put_IsVisible(showPeek);
    if (peekPanel)
        ShowWindow(peekPanel, showPeek ? SW_SHOWNOACTIVATE : SW_HIDE);
    if (showPeek && peekPanel) {
        RECT r;
        GetClientRect(peekPanel, &r);
        peekController->put_Bounds(r);
    }
    // Note: WebView2 is an HWND child; if shieldOpen / findOpen / contextOpen is true,
    // we temporarily tuck the overlapping HWND corner? Actually, keeping popovers over
    // the sidebar (shieldOpen) avoids covering WebView2 at all!
}

static void releaseView() {
    ++epoch;
    pendingBlur = false;
    ++blurToken;
    isViewSuspended = false;
    if (controller)
        controller->Close();
    web.Reset();
    controller.Reset();
    canBack = canForward = loading = failed = false;
    preview.reset();
    if (panel)
        ShowWindow(panel, SW_HIDE);
}

static void targetView() {
    if (!owner || creating || initializing || controller)
        return;
    if (!env) {
        initializing = true;
        auto options = Make<CoreWebView2EnvironmentOptions>();
        if (options) {
            // Keep default V8 pipeline (Sparkplug/Maglev/TurboFan) & HW GPU raster ON!
            // Never pass --js-flags=--lite-mode, --disable-gpu-shader-disk-cache, or --enable-unsafe-webgpu.
            options->put_AdditionalBrowserArguments(
                L"--enable-gpu-rasterization --enable-zero-copy --ignore-gpu-blocklist "
                L"--disable-background-networking --disable-default-apps --disable-component-update "
                L"--disable-features=Translate,msWebOOUI,msPdfOOUI,CalculateNativeWinOcclusion");
            ComPtr<ICoreWebView2EnvironmentOptions6> opt6;
            if (SUCCEEDED(options.As(&opt6)))
                opt6->put_AreBrowserExtensionsEnabled(FALSE);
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
                        targetSplitView();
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
                       targetSplitView();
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
        if (splitActive())
            targetSplitView();
        else
            releaseSplitView();
        return;
    }
    releaseView();
    owner = id;
    restoreY = y;
    if (owner) {
        loading = true;
        targetView();
        if (splitActive())
            targetSplitView();
        else
            releaseSplitView();
    } else if (!creating) {
        releaseSplitView();
        closePeek();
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
