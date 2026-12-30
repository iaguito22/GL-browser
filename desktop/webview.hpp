#pragma once
#include "drawing.hpp"
#include "downloads.hpp"
#include <WebView2EnvironmentOptions.h>

static vector<wstring> patterns;
static wstring cachedCosmeticScript;
static bool cosmeticScriptLoaded = false;
static wstring cachedNightShadeScript;
static bool nightShadeScriptLoaded = false;
static bool adoptNextRender = false;
static wstring adoptHost;
static UINT64 lastZoomHostHash = 0;

extern "C" void gl_block_rule(Bytes dom, size_t n) {
    patterns.push_back(L"*://*" + wide(dom, n) + L"/*");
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
        } else if (c != L'\r') {
            out.push_back(c);
        }
    }
    return out;
}

static const wstring &getCosmeticScript() {
    if (!cosmeticScriptLoaded) {
        cosmeticScriptLoaded = true;
        unsigned char buf[1024] = {};
        U n = gl_cosmetic_css(buf, sizeof(buf));
        if (n > 0 && n <= sizeof(buf)) {
            wstring css = wide(buf, size_t(n));
            size_t brace = css.find(L'{');
            if (brace != wstring::npos && brace > 0) {
                cachedCosmeticScript =
                    L"(()=>{if(document.getElementById('gl-cosmetic')||!document.querySelector('" +
                    jsEscape(css.substr(0, brace)) +
                    L"'))return;const s=document.createElement('style');s.id='gl-cosmetic';s.textContent='" +
                    jsEscape(css) + L"';(document.head||document.documentElement).appendChild(s);})()";
            }
        }
    }
    return cachedCosmeticScript;
}

static void injectCosmeticFromSource(ICoreWebView2 *v) {
    if (!v || !blocking || settingsState.adblockLevel < 1 || !settingsState.cosmeticFilter || !cosmeticMeta)
        return;
    const auto &script = getCosmeticScript();
    if (script.empty())
        return;
    LPWSTR src = nullptr;
    if (SUCCEEDED(v->get_Source(&src)) && src) {
        if (!isAllowlisted(clean(src)))
            v->ExecuteScript(script.c_str(), nullptr);
        CoTaskMemFree(src);
    }
}

static const wstring &getNightShadeScript() {
    if (!nightShadeScriptLoaded) {
        nightShadeScriptLoaded = true;
        unsigned char buf[2048] = {};
        U n = gl_night_shade_css(buf, sizeof(buf));
        if (n > 0 && n <= sizeof(buf)) {
            wstring css = wide(buf, size_t(n));
            cachedNightShadeScript =
                L"(()=>{let s=document.getElementById('gl-night-shade');"
                L"if(!s){s=document.createElement('style');s.id='gl-night-shade';"
                L"s.textContent='" +
                jsEscape(css) +
                L"';(document.head||document.documentElement).appendChild(s);}})()";
        }
    }
    return cachedNightShadeScript;
}

static void applyNightShade(ICoreWebView2 *v, const wstring &url) {
    if (!v)
        return;
    wstring h = clean(url);
    if (isNightShadeHost(h)) {
        const auto &sc = getNightShadeScript();
        if (!sc.empty())
            v->ExecuteScript(sc.c_str(), nullptr);
    } else {
        v->ExecuteScript(L"(()=>{const s=document.getElementById('gl-night-shade');if(s)s.remove();})()",
                         nullptr);
    }
}

static void applyZoomForActive(int pct) {
    if (pct >= 0) {
        currentZoomPct = std::clamp(pct, 50, 200);
        if (current())
            setLocalZoomPct(tabs[selected].host, currentZoomPct);
    } else if (current()) {
        currentZoomPct = zoomPctForHost(tabs[selected].host);
    } else {
        currentZoomPct = 100;
    }
    if (controller)
        controller->put_ZoomFactor(double(currentZoomPct) / 100.0);
    redraw();
}

static void toggleAudioMute() {
    if (!web)
        return;
    ComPtr<ICoreWebView2_8> v8;
    if (SUCCEEDED(web.As(&v8)) && v8) {
        audioMuted = !audioMuted;
        v8->put_IsMuted(audioMuted ? TRUE : FALSE);
        redraw();
    }
}

static void attachAudio(ICoreWebView2 *v, U id) {
    ComPtr<ICoreWebView2_8> v8;
    if (!v || FAILED(v->QueryInterface(IID_PPV_ARGS(&v8))) || !v8)
        return;
    BOOL playing = FALSE, muted = FALSE;
    v8->get_IsDocumentPlayingAudio(&playing);
    v8->get_IsMuted(&muted);
    audioPlaying = playing != FALSE;
    audioMuted = muted != FALSE;
    EventRegistrationToken t1{}, t2{};
    v8->add_IsDocumentPlayingAudioChanged(
        Callback<ICoreWebView2IsDocumentPlayingAudioChangedEventHandler>(
            [id](ICoreWebView2 *sender, IUnknown *) -> HRESULT {
                if (id != epoch)
                    return S_OK;
                ComPtr<ICoreWebView2_8> s8;
                if (SUCCEEDED(sender->QueryInterface(IID_PPV_ARGS(&s8)))) {
                    BOOL p = FALSE;
                    s8->get_IsDocumentPlayingAudio(&p);
                    audioPlaying = p != FALSE;
                    redraw();
                }
                return S_OK;
            })
            .Get(),
        &t1);
    v8->add_IsMutedChanged(
        Callback<ICoreWebView2IsMutedChangedEventHandler>(
            [id](ICoreWebView2 *sender, IUnknown *) -> HRESULT {
                if (id != epoch)
                    return S_OK;
                ComPtr<ICoreWebView2_8> s8;
                if (SUCCEEDED(sender->QueryInterface(IID_PPV_ARGS(&s8)))) {
                    BOOL m = FALSE;
                    s8->get_IsMuted(&m);
                    audioMuted = m != FALSE;
                    redraw();
                }
                return S_OK;
            })
            .Get(),
        &t2);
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

static void applyLeanSettings(ICoreWebView2 *v) {
    ComPtr<ICoreWebView2Settings> s;
    if (SUCCEEDED(v->get_Settings(&s)) && s) {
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
    if (SUCCEEDED(v->QueryInterface(IID_PPV_ARGS(&v13))) && SUCCEEDED(v13->get_Profile(&profile)) && profile) {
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
                return; // Never call put_MemoryUsageTargetLevel while suspended.
        } else if (isViewSuspended) {
            v3->Resume();
            isViewSuspended = false;
            return; // Resume restores NORMAL automatically.
        }
    }
    ComPtr<ICoreWebView2_19> v19;
    if (SUCCEEDED(web.As(&v19)))
        v19->put_MemoryUsageTargetLevel(wantLow ? COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_LOW
                                                : COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_NORMAL);
}

static void installFilterOn(ICoreWebView2 *v, bool isPrimary) {
    // Scoped hot filters only (never catch-all * — preserves Speedometer 3.1).
    for (const auto &pattern : patterns)
        v->AddWebResourceRequestedFilter(pattern.c_str(), COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
    EventRegistrationToken t;
    v->add_WebResourceRequested(
        Callback<ICoreWebView2WebResourceRequestedEventHandler>([isPrimary](auto *sender, auto *a) -> HRESULT {
            if (!blocking || settingsState.adblockLevel == 0 || !env)
                return S_OK;
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT type;
            a->get_ResourceContext(&type);
            if (type == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT)
                return S_OK;
            const bool hasAllow = !settingsState.allowlist.empty();
            if (hasAllow) {
                LPWSTR docUri = nullptr;
                if (SUCCEEDED(sender->get_Source(&docUri)) && docUri) {
                    bool docAllowed = isAllowlisted(clean(docUri));
                    CoTaskMemFree(docUri);
                    if (docAllowed)
                        return S_OK;
                }
            }
            ComPtr<ICoreWebView2WebResourceRequest> req;
            LPWSTR uri = nullptr;
            if (FAILED(a->get_Request(&req)) || FAILED(req->get_Uri(&uri)) || !uri)
                return S_OK;
            wstring wuri(uri);
            CoTaskMemFree(uri);
            if (hasAllow && isAllowlisted(clean(wuri)))
                return S_OK;
            auto u8 = utf8(wuri);
            if (gl_blocked_url(reinterpret_cast<Bytes>(u8.data()), u8.size(),
                               U(std::clamp(settingsState.adblockLevel, 0, 2)), false)) {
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

static void attachFavicon(ICoreWebView2 *v) {
    ComPtr<ICoreWebView2_15> v15;
    if (FAILED(v->QueryInterface(IID_PPV_ARGS(&v15))) || !v15)
        return;
    EventRegistrationToken t;
    v15->add_FaviconChanged(
        Callback<ICoreWebView2FaviconChangedEventHandler>([](ICoreWebView2 *sender, IUnknown *) -> HRESULT {
            LPWSTR src = nullptr;
            if (FAILED(sender->get_Source(&src)) || !src)
                return S_OK;
            wstring host = clean(src);
            CoTaskMemFree(src);
            ComPtr<ICoreWebView2_15> s15;
            if (host.empty() || isBuiltInBrand(host) || FAILED(sender->QueryInterface(IID_PPV_ARGS(&s15))))
                return S_OK;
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

static void configureWebView(ICoreWebView2 *v, ICoreWebView2Controller *c, bool isPrimary, bool wantFavicon,
                             COREWEBVIEW2_COLOR bg) {
    if (!v || !c)
        return;
    applyLeanSettings(v);
    ComPtr<ICoreWebView2Controller2> c2;
    if (SUCCEEDED(c->QueryInterface(IID_PPV_ARGS(&c2))))
        c2->put_DefaultBackgroundColor(bg);
    installFilterOn(v, isPrimary);
    downloads::attach(v);
    if (wantFavicon)
        attachFavicon(v);
}

static void attachCosmeticOnComplete(ICoreWebView2 *v, U *epochPtr, U id, U scrollY = 0) {
    EventRegistrationToken t;
    v->add_NavigationCompleted(
        Callback<ICoreWebView2NavigationCompletedEventHandler>([epochPtr, id, scrollY](auto *s, auto *a) -> HRESULT {
            if (id != *epochPtr)
                return S_OK;
            BOOL ok = FALSE;
            a->get_IsSuccess(&ok);
            if (ok) {
                injectCosmeticFromSource(s);
                LPWSTR src = nullptr;
                if (SUCCEEDED(s->get_Source(&src)) && src) {
                    applyNightShade(s, src);
                    CoTaskMemFree(src);
                }
                if (scrollY) {
                    auto sc = L"scrollTo(0," + std::to_wstring(std::min<U>(scrollY, 100000000)) + L")";
                    s->ExecuteScript(sc.c_str(), nullptr);
                }
            }
            return S_OK;
        }).Get(),
        &t);
}

static void resetController(U &ep, bool &creatingFlag, ComPtr<ICoreWebView2Controller> &c,
                            ComPtr<ICoreWebView2> &w, HWND h) {
    ++ep;
    creatingFlag = false;
    if (c)
        c->Close();
    w.Reset();
    c.Reset();
    if (h)
        ShowWindow(h, SW_HIDE);
}

static void attachPrimaryHandlers(bool runConfig) {
    EventRegistrationToken t;
    const auto id = epoch;
    if (runConfig)
        configureWebView(web.Get(), controller.Get(), true, true, {255, 28, 28, 36});
    attachAudio(web.Get(), id);
    syncMemoryTarget();
    applyZoomForActive(-1);
    controller->add_AcceleratorKeyPressed(
        Callback<ICoreWebView2AcceleratorKeyPressedEventHandler>([id](auto *, auto *a) -> HRESULT {
            COREWEBVIEW2_KEY_EVENT_KIND kind;
            UINT k;
            a->get_KeyEventKind(&kind);
            a->get_VirtualKey(&k);
            if (id != epoch)
                return S_OK;
            bool down = kind == COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN;
            if (k == VK_ESCAPE && (shieldOpen || downloadsOpen || contextOpen || peekOpen || findOpen || historyOpen)) {
                a->put_Handled(TRUE);
                if (down)
                    closeTopOverlay();
            } else if (accelerator(k)) {
                a->put_Handled(TRUE);
                if (down) {
                    if (k == 'F')
                        openFind();
                    else if (k == 'Y')
                        openHistory();
                    else if (k == VK_OEM_COMMA)
                        palette(91);
                    else if (k == 'P' && GetKeyState(VK_SHIFT) < 0)
                        palette(90);
                    else if (k == VK_OEM_PLUS || k == VK_OEM_MINUS || k == '0') {
                        int nextPct = k == '0'           ? 100
                                      : k == VK_OEM_PLUS ? std::min(200, currentZoomPct + 10)
                                                         : std::max(50, currentZoomPct - 10);
                        applyZoomForActive(nextPct);
                        if (current())
                            enqueue(Event(46, U(nextPct == 100 ? 0 : nextPct), tabs[selected].host));
                    } else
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
                UINT64 h = fnv1a64(utf8(clean(uri)));
                if (h != lastZoomHostHash) {
                    lastZoomHostHash = h;
                    currentZoomPct = zoomPctForHost(clean(uri));
                    if (controller)
                        controller->put_ZoomFactor(double(currentZoomPct) / 100.0);
                }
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
                injectCosmeticFromSource(v);
                LPWSTR src = nullptr;
                if (SUCCEEDED(v->get_Source(&src)) && src) {
                    applyNightShade(v, src);
                    int zp = zoomPctForHost(clean(src));
                    currentZoomPct = zp;
                    if (controller)
                        controller->put_ZoomFactor(double(zp) / 100.0);
                    CoTaskMemFree(src);
                }
                if (restoreY) {
                    auto script =
                        L"(()=>{let y=" + std::to_wstring(std::min<U>(restoreY, 100000000)) +
                        L",n=0;function restore(){scrollTo(0,y);if(scrollY+1<y&&++n<10)setTimeout(restore,120)}restore()})()";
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
                if ((GetKeyState(VK_SHIFT) < 0) || (GetKeyState(VK_MENU) < 0))
                    openPeek(uri);
                else
                    enqueue(Event(10, 0, uri));
            }
            CoTaskMemFree(uri);
            return S_OK;
        }).Get(),
        &t);
    web->add_ProcessFailed(
        Callback<ICoreWebView2ProcessFailedEventHandler>([id](auto *, auto *a) -> HRESULT {
            COREWEBVIEW2_PROCESS_FAILED_KIND k;
            a->get_ProcessFailedKind(&k);
            if (id == epoch && (k == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED ||
                                k == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED))
                report(L"Web process stopped");
            return S_OK;
        }).Get(),
        &t);
}

static void attach() { attachPrimaryHandlers(true); }

static void releaseSplitView() {
    resetController(splitEpoch, creatingSplit, splitController, splitWeb, splitPanel);
}

static void targetSplitView() {
    if (!splitActive() || !env || !splitPanel || creatingSplit || splitController)
        return;
    creatingSplit = true;
    U curSplitId = splitTabId, y = splitScrollY;
    wstring target = splitUrl;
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
                            configureWebView(splitWeb.Get(), splitController.Get(), false, true, {255, 28, 28, 36});
                            U id = ++splitEpoch;
                            attachCosmeticOnComplete(splitWeb.Get(), &splitEpoch, id, y);
                            EventRegistrationToken t;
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
    peekCanBack = peekCanFwd = false;
    resetController(peekEpoch, creatingPeek, peekController, peekWeb, peekPanel);
    peekUrl.clear();
    peekTitle.clear();
    peekHost.clear();
    updateView();
    redraw();
}

static void expandPeekToTab() {
    wstring u = peekUrl;
    if (u.empty()) {
        closePeek();
        return;
    }
    if (peekController && peekWeb && panel) {
        // State-preserving swap: reparent live Peek WebView2 directly into primary panel!
        ++peekEpoch;
        creatingPeek = false;
        peekOpen = false;
        peekCanBack = peekCanFwd = false;
        if (controller)
            controller->Close();
        controller = std::move(peekController);
        web = std::move(peekWeb);
        if (peekPanel)
            ShowWindow(peekPanel, SW_HIDE);
        controller->put_ParentWindow(panel);
        ComPtr<ICoreWebView2Controller2> c2;
        if (SUCCEEDED(controller.As(&c2)))
            c2->put_DefaultBackgroundColor({255, 28, 28, 36});
        attachFavicon(web.Get());
        adoptNextRender = true;
        adoptHost = clean(u);
        peekUrl.clear();
        peekTitle.clear();
        peekHost.clear();
        enqueue(Event(10, 0, u));
        return;
    }
    closePeek();
    enqueue(Event(10, 0, u));
}

static void peekNav(int op) {
    if (!peekWeb)
        return;
    if (op == 0)
        peekWeb->GoBack();
    else if (op == 1)
        peekWeb->GoForward();
    else
        peekWeb->Reload();
}

static void openPeek(const wstring &url, const wstring &title) {
    if (!allowed(url) || !env || !peekPanel)
        return;
    closePeek();
    peekOpen = true;
    peekCanBack = peekCanFwd = false;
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
                           configureWebView(peekWeb.Get(), peekController.Get(), false, false, {255, 24, 24, 32});
                           attachCosmeticOnComplete(peekWeb.Get(), &peekEpoch, id);
                           EventRegistrationToken t;
                           peekWeb->add_HistoryChanged(
                               Callback<ICoreWebView2HistoryChangedEventHandler>(
                                   [id](auto *v, auto *) -> HRESULT {
                                       if (id != peekEpoch)
                                           return S_OK;
                                       BOOL b = FALSE, f = FALSE;
                                       v->get_CanGoBack(&b);
                                       v->get_CanGoForward(&f);
                                       peekCanBack = b != FALSE;
                                       peekCanFwd = f != FALSE;
                                       LPWSTR src = nullptr;
                                       if (SUCCEEDED(v->get_Source(&src)) && src) {
                                           peekUrl = src;
                                           peekHost = clean(peekUrl);
                                           CoTaskMemFree(src);
                                       }
                                       redraw();
                                       return S_OK;
                                   })
                                   .Get(),
                               &t);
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
        if (int len = GetWindowTextLengthW(findEdit); len > 0) {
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
    wstring script = L"(()=>{const q='" + jsEscape(q) +
                     L"';const tl=((document.body&&document.body.innerText)||'').toLowerCase();"
                     L"const ql=q.toLowerCase();let total=0,pos=0;"
                     L"while((pos=tl.indexOf(ql,pos))!==-1){total++;pos+=ql.length;}"
                     L"return (window.find(q,false," +
                     (forward ? L"false" : L"true") + L",true,false,false,false)?1:0)+'/'+total;})()";
    web->ExecuteScript(
        script.c_str(),
        Callback<ICoreWebView2ExecuteScriptCompletedHandler>([forward, reset](HRESULT hr, LPCWSTR json) -> HRESULT {
            if (SUCCEEDED(hr) && json) {
                wstring s(json);
                if (s.size() >= 2 && s.front() == L'"' && s.back() == L'"')
                    s = s.substr(1, s.size() - 2);
                if (size_t sl = s.find(L'/'); sl != wstring::npos) {
                    int ok = _wtoi(s.substr(0, sl).c_str());
                    int total = std::max(0, _wtoi(s.substr(sl + 1).c_str()));
                    findMatchTotal = total;
                    if (total == 0)
                        findMatchCur = 0;
                    else if (reset || findMatchCur == 0)
                        findMatchCur = ok ? 1 : 0;
                    else
                        findMatchCur = forward ? (findMatchCur % total) + 1 : ((findMatchCur - 2 + total) % total) + 1;
                    redraw();
                }
            }
            return S_OK;
        }).Get());
}

static void updateView() {
    if (pendingBlur && mode && !IsIconic(win))
        return;
    bool hideForOverlay = mode != 0 || modalClosing || failed || !owner || paused || IsIconic(win) ||
                          historyOpen || (isHorizontal() && (shieldOpen || downloadsOpen || contextOpen));
    bool show = controller && !hideForOverlay;
    if (show) {
        wallData.reset();
        gpu.releaseWall();
    }
    auto syncPane = [](ICoreWebView2Controller *c, HWND h, bool visible) {
        if (c)
            c->put_IsVisible(visible);
        if (h)
            ShowWindow(h, visible ? SW_SHOWNOACTIVATE : SW_HIDE);
        if (visible && c && h) {
            RECT r;
            GetClientRect(h, &r);
            c->put_Bounds(r);
        }
    };
    syncPane(controller.Get(), panel, show);
    syncPane(splitController.Get(), splitPanel, splitController && splitActive() && !hideForOverlay);
    syncPane(peekController.Get(), peekPanel, peekController && peekOpen && !mode && !modalClosing && !IsIconic(win));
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
    audioPlaying = audioMuted = false;
    lastZoomHostHash = 0;
    previewData.reset();
    previewDirty = true;
    gpu.releasePreview();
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
            // Keep default V8 pipeline (Sparkplug/Maglev/TurboFan) & HW GPU raster ON.
            options->put_AdditionalBrowserArguments(
                L"--enable-gpu-rasterization --enable-zero-copy --ignore-gpu-blocklist "
                L"--use-angle=d3d11 --force_high_performance_gpu "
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
                       {
                           ComPtr<ICoreWebView2Controller2> c2;
                           if (SUCCEEDED(controller.As(&c2))) {
                               COREWEBVIEW2_COLOR darkBg{255, 17, 17, 22};
                               c2->put_DefaultBackgroundColor(darkBg);
                           }
                       }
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

extern "C" void gl_render(U id, Bytes u, size_t n, U y) {
    address = wide(u, n);
    auto syncSplit = []() {
        if (splitActive())
            targetSplitView();
        else
            releaseSplitView();
    };
    if (adoptNextRender && controller && web && clean(address) == adoptHost) {
        adoptNextRender = false;
        adoptHost.clear();
        owner = id;
        ++epoch;
        restoreY = 0;
        loading = false;
        failed = false;
        attachPrimaryHandlers(false);
        BOOL b = FALSE, f = FALSE;
        web->get_CanGoBack(&b);
        web->get_CanGoForward(&f);
        canBack = b != FALSE;
        canForward = f != FALSE;
        layoutPanelOnly();
        updateView();
        syncSplit();
        metadata();
        if (!mode && !modalClosing)
            controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        redraw();
        return;
    }
    adoptNextRender = false;
    if (owner == id && web && !failed) {
        restoreY = 0;
        web->Navigate(address.c_str());
        syncSplit();
        return;
    }
    releaseView();
    owner = id;
    restoreY = y;
    if (owner) {
        loading = true;
        targetView();
        syncSplit();
    } else if (!creating) {
        releaseSplitView();
        closePeek();
        env.Reset();
        releaseDrawCache();
        gpu.trim();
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
                            if (FAILED(hr) ||
                                (!mode && !historyOpen &&
                                 !(isHorizontal() && (shieldOpen || downloadsOpen || contextOpen))) ||
                                id != blurToken)
                                return S_OK;
                            int w = 0, h = 0;
                            vector<uint32_t> px;
                            if (!decodeStreamPBGRA(gpu.wicFactory(), capture.Get(), 48, 32, true, w, h, px))
                                return S_OK;
                            previewData.w = w;
                            previewData.h = h;
                            previewData.pixels = std::move(px);
                            previewDirty = true;
                            PostMessageW(win, WM_TIMER, TIMER_BLUR, 0);
                            return S_OK;
                        }).Get());
}
