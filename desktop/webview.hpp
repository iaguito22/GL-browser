#pragma once
#include "drawing.hpp"
#include "downloads.hpp"
#include "keep.hpp"
#include <WebView2EnvironmentOptions.h>

static wstring fieldText(HWND field) {
    int len = field ? GetWindowTextLengthW(field) : 0;
    wstring text(size_t(std::max(0, len)), L'\0');
    if (len > 0)
        GetWindowTextW(field, text.data(), len + 1);
    return text;
}

static vector<wstring> patterns;
static wstring cachedCosmeticScript;
static bool cosmeticScriptLoaded = false;
static wstring cachedNightShadeScript;
static bool nightShadeScriptLoaded = false;
static bool adoptNextRender = false;
static wstring adoptHost;
static UINT64 lastZoomHostHash = 0;

static void metadata(ICoreWebView2 *v, U tab);
static void syncMemoryTarget();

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
    if (!v || !blocking || settingsState.adblockLevel < 1 || !settingsState.cosmeticFilter)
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

static void stepZoom(int delta) {
    if (!current())
        return;
    int pct = delta ? std::clamp(currentZoomPct + delta, 50, 200) : 100;
    applyZoomForActive(pct);
    enqueue(Event(46, U(pct == 100 ? 0 : pct), tabs[selected].host));
}

static void toggleAudioMute(int tab) {
    auto *k = tab != selected && tab >= 0 && tab < int(tabs.size()) ? keptTab(tabs[tab].id) : nullptr;
    ComPtr<ICoreWebView2_8> v8;
    if (tab != selected && !k)
        return;
    if (auto &v = k ? k->web : web; !v || FAILED(v.As(&v8)))
        return;
    bool &muted = k ? k->muted : audioMuted;
    muted = !muted;
    v8->put_IsMuted(muted);
    if (k && !muted) { // it may have fallen asleep while nobody could hear it
        ComPtr<ICoreWebView2_3> v3;
        if (k->suspended && SUCCEEDED(k->web.As(&v3)))
            v3->Resume();
        k->suspended = false;
        k->quiet = GetTickCount64();
    }
    redraw();
}

static void audioChanged(ICoreWebView2 *v, U view) {
    ComPtr<ICoreWebView2_8> v8;
    auto *k = keptBy(view);
    if ((view != epoch && !k) || FAILED(v->QueryInterface(IID_PPV_ARGS(&v8))))
        return;
    BOOL playing = FALSE, muted = FALSE;
    v8->get_IsDocumentPlayingAudio(&playing);
    v8->get_IsMuted(&muted);
    (k ? k->playing : audioPlaying) = playing != FALSE;
    (k ? k->muted : audioMuted) = muted != FALSE;
    if (!k && minimized)
        syncMemoryTarget();
    redraw();
}

static void attachAudio(ICoreWebView2 *v, U id) {
    ComPtr<ICoreWebView2_8> v8;
    if (!v || FAILED(v->QueryInterface(IID_PPV_ARGS(&v8))) || !v8)
        return;
    audioChanged(v, id);
    EventRegistrationToken t1{}, t2{};
    v8->add_IsDocumentPlayingAudioChanged(
        Callback<ICoreWebView2IsDocumentPlayingAudioChangedEventHandler>(
            [id](ICoreWebView2 *sender, IUnknown *) -> HRESULT {
                audioChanged(sender, id);
                return S_OK;
            })
            .Get(),
        &t1);
    v8->add_IsMutedChanged(
        Callback<ICoreWebView2IsMutedChangedEventHandler>(
            [id](ICoreWebView2 *sender, IUnknown *) -> HRESULT {
                audioChanged(sender, id);
                return S_OK;
            })
            .Get(),
        &t2);
}

static void metadata(ICoreWebView2 *v, U tab) {
    if (!v || !tab)
        return;
    LPWSTR src = nullptr, title = nullptr;
    v->get_Source(&src);
    v->get_DocumentTitle(&title);
    Event e(30, 0, src ? src : L"");
    e.owner = tab;
    // A page opening again has no title yet, but its tab already does.
    const bool named = tab == owner && current() && tabs[selected].url == e.text;
    e.title = title && *title ? title : named ? tabs[selected].name : clean(e.text);
    CoTaskMemFree(src);
    CoTaskMemFree(title);
    if (allowed(e.text) && e.text.size() < 32768 && (e.text.size() < 10922 || utf8(e.text).size() < 32768)) {
        if (e.title.size() > 480)
            e.title.resize(480);
        if (!queue.empty() && queue.back().code == 30 && queue.back().owner == tab)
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
    bool wantLow = (minimized && (!audioPlaying || audioMuted)) || paused || !owner;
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

// GL-browser shortcuts work the same whichever page has the keyboard.
static void attachAccelerators(ICoreWebView2Controller *c, const U *epochPtr) {
    EventRegistrationToken t;
    c->add_AcceleratorKeyPressed(
        Callback<ICoreWebView2AcceleratorKeyPressedEventHandler>([epochPtr, id = *epochPtr](auto *, auto *a) -> HRESULT {
            COREWEBVIEW2_KEY_EVENT_KIND kind;
            UINT k;
            a->get_KeyEventKind(&kind);
            a->get_VirtualKey(&k);
            bool down = kind == COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN || kind == COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN;
            if (id == *epochPtr && down && (k == VK_ESCAPE ? closeTopOverlay() : runAccelerator(k)))
                a->put_Handled(TRUE);
            return S_OK;
        }).Get(),
        &t);
    // Clicking the page dismisses whatever popover is open above it.
    c->add_GotFocus(Callback<ICoreWebView2FocusChangedEventHandler>([](auto *, auto *) -> HRESULT {
                        if (popoverOpen()) {
                            shieldOpen = downloadsOpen = false;
                            closeContextMenu();
                            redraw();
                        }
                        return S_OK;
                    }).Get(),
                    &t);
}

static void syncHistory() {
    BOOL b = FALSE, f = FALSE;
    web->get_CanGoBack(&b);
    web->get_CanGoForward(&f);
    if (b) // a new page follows the restored one, so nothing is ahead any more
        pastForward.clear();
    canBack = b || !pastBack.empty();
    canForward = f || !pastForward.empty();
}

// dir: -1 back, 1 forward.
static void goHistory(int dir) {
    if (!web)
        return;
    BOOL real = FALSE;
    if (dir < 0)
        web->get_CanGoBack(&real);
    auto &from = dir < 0 ? pastBack : pastForward;
    auto &to = dir < 0 ? pastForward : pastBack;
    if (real || from.empty()) {
        dir < 0 ? web->GoBack() : web->GoForward();
        return;
    }
    // Both lists run in reading order, so the nearest page is last in one and first in the other.
    wstring url = dir < 0 ? from.back() : from.front(), here = sourceOf(web.Get());
    from.erase(dir < 0 ? from.end() - 1 : from.begin());
    to.insert(dir < 0 ? to.begin() : to.end(), here);
    web->ExecuteScript((L"location.replace('" + jsEscape(url) + L"')").c_str(), nullptr);
}

static void attachPrimaryHandlers(bool runConfig) {
    EventRegistrationToken t;
    const auto id = epoch;
    if (runConfig)
        configureWebView(web.Get(), controller.Get(), true, true, {255, 28, 28, 36});
    attachAudio(web.Get(), id);
    syncMemoryTarget();
    applyZoomForActive(-1);
    attachAccelerators(controller.Get(), &epoch);
    web->add_NavigationStarting(
        Callback<ICoreWebView2NavigationStartingEventHandler>([id](auto *, auto *a) -> HRESULT {
            LPWSTR uri = nullptr;
            a->get_Uri(&uri);
            auto *k = keptBy(id);
            if ((id != epoch && !k) || !uri || !allowed(uri))
                a->put_Cancel(TRUE);
            else if (k)
                k->loading = true;
            else {
                if (restoreReady) // the page is already going somewhere else
                    stopRestore();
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
    web->add_ContentLoading(Callback<ICoreWebView2ContentLoadingEventHandler>([id](auto *, auto *) -> HRESULT {
                                if (id == epoch && restoring && !restoreReady) {
                                    restoreReady = true;
                                    restoreSince = GetTickCount64();
                                }
                                return S_OK;
                            }).Get(),
                            &t);
    web->add_HistoryChanged(
        Callback<ICoreWebView2HistoryChangedEventHandler>([id](auto *v, auto *) -> HRESULT {
            if (auto *k = keptBy(id))
                metadata(v, k->tab);
            if (id != epoch)
                return S_OK;
            syncHistory();
            metadata(v, owner);
            redraw();
            return S_OK;
        }).Get(),
        &t);
    web->add_DocumentTitleChanged(
        Callback<ICoreWebView2DocumentTitleChangedEventHandler>([id](auto *v, auto *) -> HRESULT {
            if (auto *k = keptBy(id))
                metadata(v, k->tab);
            else if (id == epoch)
                metadata(v, owner);
            return S_OK;
        }).Get(),
        &t);
    web->add_NavigationCompleted(
        Callback<ICoreWebView2NavigationCompletedEventHandler>([id](auto *v, auto *a) -> HRESULT {
            if (auto *k = keptBy(id))
                k->loading = false;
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
            } else if (restoring) {
                stopRestore();
            }
            metadata(v, owner);
            if (findOpen)
                runFind(true, true);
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
            if (k != COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED &&
                k != COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED)
                return S_OK;
            if (auto *asleep = keptBy(id))
                asleep->dead = true;
            else if (id == epoch)
                report(L"Web process stopped");
            return S_OK;
        }).Get(),
        &t);
}

static void releaseSplitView() {
    resetController(splitEpoch, creatingSplit, splitController, splitWeb, splitPanel);
}

static void targetSplitView() {
    if (!splitActive() || !env || !splitPanel || creatingSplit || splitController)
        return;
    for (size_t i = kept.size(); i-- > 0;)
        if (kept[i].tab == splitTabId)
            closeKept(i);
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
                            attachAccelerators(splitController.Get(), &splitEpoch);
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
        // Move the live Glance page into the main panel, so it keeps its state.
        ++peekEpoch;
        creatingPeek = false;
        peekOpen = false;
        peekCanBack = peekCanFwd = false;
        adoptNextRender = true; // gl_render() takes it once the page behind has been put away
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
                           attachAccelerators(peekController.Get(), &peekEpoch);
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

// Native find: Chromium paints readable highlights on any page and keeps the count.
static ComPtr<ICoreWebView2Find> finder;
static void stopFind() {
    if (finder)
        finder->Stop();
    finder.Reset();
    findLastQuery.clear();
    findMatchCur = findMatchTotal = 0;
}
static HRESULT findCountChanged(ICoreWebView2Find *f, IUnknown *) {
    if (f == finder.Get()) {
        INT32 at = 0, total = 0;
        f->get_ActiveMatchIndex(&at);
        f->get_MatchCount(&total);
        findMatchTotal = std::max<INT32>(0, total);
        findMatchCur = findMatchTotal ? std::clamp<INT32>(at, 0, total) : 0;
        redraw();
    }
    return S_OK;
}
static void runFind(bool forward, bool reset) {
    wstring q = fieldText(findEdit);
    ComPtr<ICoreWebView2_28> v28;
    ComPtr<ICoreWebView2Environment15> env15;
    if (q.empty() || !web || FAILED(web.As(&v28)) || FAILED(env.As(&env15))) {
        stopFind();
        redraw();
        return;
    }
    if (!reset && finder && q == findLastQuery) {
        if (forward)
            finder->FindNext();
        else
            finder->FindPrevious();
        return;
    }
    if (finder)
        finder->Stop();
    else if (SUCCEEDED(v28->get_Find(&finder)) && finder) {
        EventRegistrationToken t;
        finder->add_ActiveMatchIndexChanged(
            Callback<ICoreWebView2FindActiveMatchIndexChangedEventHandler>(findCountChanged).Get(), &t);
        finder->add_MatchCountChanged(Callback<ICoreWebView2FindMatchCountChangedEventHandler>(findCountChanged).Get(),
                                      &t);
    }
    ComPtr<ICoreWebView2FindOptions> options;
    if (!finder || FAILED(env15->CreateFindOptions(&options)))
        return;
    findLastQuery = q;
    options->put_FindTerm(q.c_str());
    options->put_ShouldHighlightAllMatches(TRUE);
    options->put_SuppressDefaultFindDialog(TRUE);
    finder->Start(options.Get(), nullptr);
}

static void updateView() {
    // Keep the live page on screen until its blurred stand-in is ready.
    if (pendingCaptures && mode && !IsIconic(win))
        return;
    bool hideForOverlay = mode || modalClosing || settingsTabActive() || failed || !owner || paused || IsIconic(win);
    bool show = controller && !hideForOverlay && !covering;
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
    if (covering && controller && !hideForOverlay)
        controller->put_IsVisible(TRUE); // painting behind its picture
    syncPane(splitController.Get(), splitPanel, splitController && splitActive() && !hideForOverlay);
    syncPane(peekController.Get(), peekPanel, peekController && peekOpen && !mode && !modalClosing && !IsIconic(win));
}

static void dropPreviews() {
    for (auto &d : previewData)
        d.reset();
    previewDirty = true;
    gpu.releasePreview();
}

static void releaseView() {
    epoch = ++lastEpoch;
    stopRestore();
    pastBack.clear();
    pastForward.clear();
    pendingCaptures = 0;
    ++blurToken;
    finder.Reset();
    isViewSuspended = false;
    if (controller)
        controller->Close();
    web.Reset();
    controller.Reset();
    canBack = canForward = loading = failed = false;
    audioPlaying = audioMuted = false;
    lastZoomHostHash = 0;
    dropPreviews();
    if (panel)
        ShowWindow(panel, SW_HIDE);
}

// Puts the live page to sleep, or closes it when nobody can come back to it.
static void leaveView() {
    const bool listed = ownerSpace != space || std::any_of(tabs.begin(), tabs.end(), [](const Page &t) { return t.id == owner; });
    if (!web || !controller || failed || !listed) {
        if (!listed)
            forgetTab(owner);
        releaseView();
        return;
    }
    stopFind();
    const bool described = !leftState.empty();
    rememberPage();
    KeptView k;
    k.controller = std::move(controller);
    k.web = std::move(web);
    k.pane = panel;
    k.view = epoch;
    k.tab = owner;
    k.space = ownerSpace;
    k.hold = described ? leftHold : HOLD_NONE;
    k.quiet = GetTickCount64();
    k.loading = loading;
    k.playing = audioPlaying;
    k.muted = audioMuted;
    k.back = pastBack;
    k.forward = pastForward;
    releaseView(); // the page is no longer in reach, so this only clears what the window knew about it
    panel = sparePane ? std::exchange(sparePane, nullptr) : makePane();
    panelState = {};
    kept.push_back(std::move(k));
    if (described && !loading)
        shootKept(kept.back());
    else
        kept.back().controller->put_IsVisible(FALSE);
    SetTimer(win, TIMER_KEEP, 1500, nullptr);
}

// Brings back a tab that was asleep, exactly as it was left.
static bool wakeView(U tab) {
    auto *found = keptTab(tab);
    if (!found || found->dead)
        return false;
    auto k = std::move(*found);
    kept.erase(kept.begin() + (found - kept.data()));
    freePane(std::exchange(panel, k.pane));
    panelState = {};
    controller = std::move(k.controller);
    web = std::move(k.web);
    epoch = k.view;
    owner = tab;
    ownerSpace = space;
    loading = k.loading;
    failed = false;
    audioPlaying = k.playing;
    audioMuted = k.muted;
    pastBack = std::move(k.back);
    pastForward = std::move(k.forward);
    syncMemoryTarget();
    syncHistory();
    applyZoomForActive(-1);
    applyNightShade(web.Get(), sourceOf(web.Get()));
    layoutPanelOnly();
    updateView();
    controller->NotifyParentWindowPositionChanged();
    metadata(web.Get(), owner);
    if (findOpen)
        runFind(true, true);
    restoreFocus();
    redraw();
    return true;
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
            ComPtr<ICoreWebView2EnvironmentOptions8> opt8;
            if (SUCCEEDED(options.As(&opt8))) // thin bars that float over the page and fade out
                opt8->put_ScrollBarStyle(COREWEBVIEW2_SCROLLBAR_STYLE_FLUENT_OVERLAY);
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
                       if (!owner || controller || settingsTabActive()) { // the user has moved on
                           c->Close();
                           if (!owner)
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
                       attachPrimaryHandlers(true);
                       updateView();
                       if (FAILED(web->Navigate(address.c_str())))
                           report(L"Invalid address");
                       restoreFocus();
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
    if (isSettingsUrl(address)) {
        adoptNextRender = false;
        leaveView();
        owner = id;
        ownerSpace = space;
        loading = false;
        failed = false;
        updateView();
        redraw();
        return;
    }
    if (adoptNextRender && peekController && peekWeb && clean(address) == adoptHost) {
        adoptNextRender = false;
        adoptHost.clear();
        leaveView();
        controller = std::move(peekController);
        web = std::move(peekWeb);
        ShowWindow(peekPanel, SW_HIDE);
        controller->put_ParentWindow(panel);
        ComPtr<ICoreWebView2Controller2> c2;
        if (SUCCEEDED(controller.As(&c2)))
            c2->put_DefaultBackgroundColor({255, 28, 28, 36});
        attachFavicon(web.Get());
        owner = id;
        ownerSpace = space;
        attachPrimaryHandlers(false);
        syncHistory();
        layoutPanelOnly();
        updateView();
        syncSplit();
        metadata(web.Get(), owner);
        restoreFocus();
        redraw();
        return;
    }
    adoptNextRender = false;
    if (owner == id && web && !failed) {
        stopRestore();
        web->Navigate(address.c_str());
        syncSplit();
        return;
    }
    if (id && id != owner) {
        leaveView();
    } else {
        if (!failed)
            rememberPage();
        releaseView();
    }
    if (id && wakeView(id)) {
        syncSplit();
        return;
    }
    owner = id;
    ownerSpace = space;
    if (owner) {
        loading = true;
        beginRestore(id, address, y);
        targetView();
        syncSplit();
    } else if (!creating) {
        closeAllKept();
        releaseSplitView();
        closePeek();
        env.Reset();
        releaseDrawCache();
        gpu.trim();
        trimWorkingSet();
    }
    redraw();
}

static void endBlurCapture() {
    pendingCaptures = 0;
    KillTimer(win, TIMER_BLUR);
    updateView();
    kickAnim(); // the opening animation waits for this
    redraw();
}

static void capturePreview(ICoreWebView2 *v, int slot) {
    ComPtr<IStream> stream;
    if (!v || FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)))
        return;
    auto hr = v->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_JPEG, stream.Get(),
                                Callback<ICoreWebView2CapturePreviewCompletedHandler>(
                                    [stream, slot, id = blurToken](HRESULT hr) -> HRESULT {
                                        if (id != blurToken || !mode)
                                            return S_OK;
                                        auto &d = previewData[slot];
                                        if (SUCCEEDED(hr) && decodeStreamPBGRA(gpu.wicFactory(), stream.Get(), 48, 32,
                                                                               true, d.w, d.h, d.pixels))
                                            previewDirty = true;
                                        if (pendingCaptures && --pendingCaptures == 0)
                                            endBlurCapture();
                                        else
                                            redraw();
                                        return S_OK;
                                    })
                                    .Get());
    if (SUCCEEDED(hr))
        ++pendingCaptures;
}

static void blurPage() {
    if (!web || failed || !IsWindowVisible(panel))
        return;
    ++blurToken;
    pendingCaptures = 0;
    capturePreview(web.Get(), 0);
    if (splitActive())
        capturePreview(splitWeb.Get(), 1);
    if (pendingCaptures)
        SetTimer(win, TIMER_BLUR, 140, nullptr);
}
