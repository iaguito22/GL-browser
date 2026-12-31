#pragma once
#include "drawing.hpp"
#include "downloads.hpp"
#include "keep.hpp"
#include "youtube.generated.hpp"
#include <WebView2EnvironmentOptions.h>

static wstring fieldText(HWND field) {
    int len = field ? GetWindowTextLengthW(field) : 0;
    wstring text(size_t(std::max(0, len)), L'\0');
    if (len > 0)
        GetWindowTextW(field, text.data(), len + 1);
    return text;
}

static wstring cachedCosmeticScript;
static bool cosmeticScriptLoaded = false;
static wstring cachedNightShadeScript;
static bool nightShadeScriptLoaded = false;
static bool adoptNextRender = false;
static wstring adoptHost;
static UINT64 lastZoomHostHash = 0;

static void metadata(ICoreWebView2 *v, U tab);
static void syncMemoryTarget();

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
            if (!css.empty()) {
                // A page whose CSP refuses inline styles gets a constructed sheet instead.
                cachedCosmeticScript =
                    L"(()=>{const d=document,put=()=>{if(d.getElementById('gl-cosmetic'))return;"
                    L"const c='" +
                    jsEscape(css) +
                    L"',s=d.createElement('style');s.id='gl-cosmetic';s.textContent=c;"
                    L"(d.head||d.documentElement).appendChild(s);"
                    L"if(!s.sheet){const x=new CSSStyleSheet();x.replaceSync(c);"
                    L"d.adoptedStyleSheets=[...d.adoptedStyleSheets,x];}};"
                    L"if(d.documentElement)put();else new MutationObserver((_,o)=>{"
                    L"if(d.documentElement){o.disconnect();put();}}).observe(d,{childList:true});})()";
            }
        }
    }
    return cachedCosmeticScript;
}

static bool adblockOn() { return blocking && settingsState.adblockLevel > 0; }

static bool sourceAllowlisted(ICoreWebView2 *v) {
    if (settingsState.allowlist.empty())
        return false;
    LPWSTR src = nullptr;
    bool ok = SUCCEEDED(v->get_Source(&src)) && src && isAllowlisted(clean(src));
    CoTaskMemFree(src);
    return ok;
}

static void injectCosmeticFromSource(ICoreWebView2 *v) {
    if (!v)
        return;
    if (adblockOn() && settingsState.cosmeticFilter && !sourceAllowlisted(v)) {
        const auto &script = getCosmeticScript();
        if (!script.empty())
            v->ExecuteScript(script.c_str(), nullptr);
    } else {
        v->ExecuteScript(L"(()=>{const s=document.getElementById('gl-cosmetic');if(s)s.remove();})()", nullptr);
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

// Embedded players start decoding video on their own: hundreds of MB before anyone presses play.
static bool isPlayerEmbed(const wstring &url) {
    const wstring host = clean(url);
    auto under = [&](std::wstring_view d) {
        return host == d || (host.size() > d.size() && host[host.size() - d.size() - 1] == L'.' &&
                             host.compare(host.size() - d.size(), d.size(), d) == 0);
    };
    auto has = [&](const wchar_t *part) { return url.find(part) != wstring::npos; };
    if (under(L"dailymotion.com"))
        return has(L"/player/") || has(L"/player.html") || has(L"/embed/");
    // A page that drives the player through its API draws its own controls, so leave that one alone.
    if (under(L"youtube.com") || under(L"youtube-nocookie.com"))
        return has(L"/embed/") && !has(L"enablejsapi=1");
    if (host == L"player.vimeo.com")
        return has(L"/video/") && !has(L"background=1") && !has(L"api=1");
    return false;
}

// Poster and play button served in place of the player. One click loads the real one.
static constexpr char playerFacade[] =
    "<!doctype html><meta charset=utf-8><style>"
    "html,body,button{margin:0;width:100%;height:100%;overflow:hidden}"
    "button{border:0;padding:0;cursor:pointer;background:#111116 center/cover no-repeat;display:grid;"
    "place-items:center}"
    "i{width:64px;height:64px;border-radius:50%;background:#111116;display:grid;place-items:center}"
    "i:after{content:'';margin-left:5px;border:solid transparent;border-width:12px 0 12px 20px;"
    "border-left-color:#fff}button:hover i,button:focus-visible i{background:#000}"
    "</style><button aria-label=Play><i></i></button><script>"
    "const u=new URL(location),b=document.querySelector('button'),h=u.hostname,"
    "id=(u.searchParams.get('video')||u.pathname.split('/').pop()).replace(/[^\\w-]/g,'');"
    "if(id)b.style.backgroundImage=h.includes('dailymotion')?"
    "`url(https://www.dailymotion.com/thumbnail/video/${id})`:"
    "h.includes('youtube')?`url(https://i.ytimg.com/vi/${id}/hqdefault.jpg)`:'';"
    // The page itself reopens the frame, so the player sees the referrer it checks before agreeing to play.
    // Frames the page cannot reach (nested ones) reload on their own instead.
    "b.onclick=()=>fetch('/gl-play?'+encodeURIComponent(location.href)).finally(()=>"
    "setTimeout(()=>location.reload(),1500))"
    "</script>";

// Pages often call the ad libraries without checking they loaded, and break (Marca never creates its video).
// These answer every call and do nothing, so bid callbacks still run and the page carries on.
static constexpr char adLibraryStub[] =
    "(()=>{const w=window,run=f=>{try{typeof f=='function'&&f()}catch(e){console.warn(e)}},"
    "any=new Proxy(function(){},{get:(_,k)=>k===Symbol.toPrimitive?()=>'':k==='then'?undefined:any,"
    "set:()=>true,apply:()=>any}),"
    "lib=own=>new Proxy(own,{get:(o,k)=>k in o?o[k]:any}),"
    "drain=q=>{const old=Array.isArray(q)?q:[];old.forEach(run);return{push:(...f)=>(f.forEach(run),1),length:0}},"
    "real=o=>o&&o.__glStub;"
    "if(!real(w.pbjs)){const old=w.pbjs||{},p={__glStub:1,adUnits:[],addAdUnits(){},removeAdUnit(){},"
    "getConfig:()=>({}),setConfig(){},getAdserverTargeting:()=>({}),getBidResponses:()=>({}),"
    "getHighestCpmBids:()=>[],"
    "requestBids:o=>{const d=o&&o.bidsBackHandler;d&&setTimeout(()=>run(()=>d({},false)));return Promise.resolve({bids:{}})}};"
    "const q=[old.que,old.cmd];w.pbjs=lib(p);p.que=drain(q[0]);p.cmd=drain(q[1]);}"
    "if(!real(w.apstag)){w.apstag=lib({__glStub:1,init:(_,c)=>run(c),"
    "fetchBids:(_,c)=>{setTimeout(()=>run(()=>c&&c([])))},setDisplayBids(){},targetingKeys:()=>[]});}"
    "if(!real(w.googletag)){const old=w.googletag||{},g={__glStub:1,apiReady:true,pubadsReady:true};"
    "w.googletag=lib(g);g.cmd=drain(old.cmd);}})()";

static bool isAdLibrary(const wstring &url) {
    const wstring path = url.substr(0, url.find_first_of(L"?#"));
    for (const wchar_t *name : {L"/gpt.js", L"/apstag.js", L"/pbma.js", L"prebid"})
        if (path.find(name) != wstring::npos)
            return true;
    return false;
}

static ComPtr<ICoreWebView2WebResourceResponse> replyWith(const char *text, size_t n, LPCWSTR headers) {
    ComPtr<IStream> body;
    ComPtr<ICoreWebView2WebResourceResponse> reply;
    body.Attach(SHCreateMemStream(reinterpret_cast<const BYTE *>(text), UINT(n)));
    if (body)
        env->CreateWebResourceResponse(body.Get(), 200, L"OK", headers, &reply);
    return reply;
}

static bool blockedByRules(const wstring &url) {
    auto u8 = utf8(url);
    return gl_blocked_url(reinterpret_cast<Bytes>(u8.data()), u8.size(),
                          U(std::clamp(settingsState.adblockLevel, 0, 2)), false);
}

static bool blockedRedirectHost(const wstring &url) {
    auto u8 = utf8(url);
    return gl_blocked_url(reinterpret_cast<Bytes>(u8.data()), u8.size(), 2, true);
}

static wstring registrableDomain(wstring h) {
    for (auto &c : h)
        c = towlower(c);
    while (!h.empty() && h.back() == L'.')
        h.pop_back();
    if (h.rfind(L"www.", 0) == 0)
        h.erase(0, 4);
    size_t last = h.rfind(L'.');
    if (last == wstring::npos)
        return h;
    size_t prev = h.rfind(L'.', last - 1);
    if (prev == wstring::npos)
        return h;
    wstring tail = h.substr(prev + 1);
    static const wchar_t *kTwoPartTlds[] = {
        L"co.uk", L"org.uk", L"gov.uk", L"ac.uk", L"com.es", L"gob.es", L"edu.es",
        L"com.br", L"com.mx", L"com.ar", L"com.co", L"com.au", L"net.au", L"co.jp",
    };
    for (const wchar_t *t : kTwoPartTlds) {
        if (tail == t) {
            size_t third = h.rfind(L'.', prev - 1);
            return third == wstring::npos ? h : h.substr(third + 1);
        }
    }
    return tail;
}

static bool sameSiteHost(const wstring &a, const wstring &b) {
    if (a.empty() || b.empty())
        return true;
    return registrableDomain(a) == registrableDomain(b);
}

static ULONGLONG lastAppNavTick = 0;
static ULONGLONG lastRealGestureTick = 0;

static const wchar_t *kGestureTrackScript =
    L"(()=>{if(window.__glG)return;window.__glG=1;let t=0;"
    L"const ping=()=>{const n=Date.now();if(n-t<400)return;t=n;fetch('/__gl_gesture',{keepalive:true}).catch(()=>{});};"
    L"addEventListener('pointerdown',e=>{if(e.isTrusted)ping();},true);"
    L"addEventListener('keydown',e=>{if(e.isTrusted&&(e.key==='Enter'||e.key===' '))ping();},true);})();";

static bool shouldBlockMainRedirect(ICoreWebView2 *sender, const wstring &destUrl, BOOL isRedir) {
    if (!settingsState.blockRedirects || !sender)
        return false;
    ULONGLONG now = GetTickCount64();
    if (now - lastAppNavTick < 2500)
        return false;
    if (sourceAllowlisted(sender))
        return false;
    wstring fromUrl = sourceOf(sender);
    if (fromUrl.rfind(L"http://", 0) != 0 && fromUrl.rfind(L"https://", 0) != 0)
        return false;
    wstring fromHost = clean(fromUrl), toHost = clean(destUrl);
    if (sameSiteHost(fromHost, toHost))
        return false;
    if (adblockOn() && !isAllowlisted(toHost) && blockedRedirectHost(destUrl))
        return true;
    if (isRedir)
        return false;
    return (now - lastRealGestureTick) > 2500;
}

static void installFilterOn(ICoreWebView2 *v, bool isPrimary) {
    // One catch-all filter, matched by our own hash table: registering a pattern per domain cost 66 ms for
    // every new page and was no faster per request. Asking for every source kind is what makes requests from
    // cross-site iframes and workers reach us at all; the plain filter only ever sees the main document's.
    ComPtr<ICoreWebView2_22> v22;
    if (SUCCEEDED(v->QueryInterface(IID_PPV_ARGS(&v22))) && v22)
        v22->AddWebResourceRequestedFilterWithRequestSourceKinds(
            L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL, COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL);
    else
        v->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
    auto countBlocked = [isPrimary] {
        ++blockedCount;
        if (isPrimary && shieldOpen)
            redraw();
    };
    // Players waiting for their facade. Requests do not say which frame they are for, so remember it here.
    // `unlocked` holds the ones the user pressed play on, for as long as this page view lives.
    auto facades = std::make_shared<vector<wstring>>(), unlocked = std::make_shared<vector<wstring>>();
    auto pendingPlay = std::make_shared<vector<wstring>>();
    auto remember = [](vector<wstring> &list, const wstring &url) {
        if (list.size() >= 32)
            list.erase(list.begin());
        list.push_back(url.substr(0, url.find(L'#')));
    };
    auto knows = [](const vector<wstring> &list, const wstring &url) {
        return std::find(list.begin(), list.end(), url.substr(0, url.find(L'#'))) != list.end();
    };
    EventRegistrationToken t;
    // Refusing the navigation itself means the ad frame never gets a renderer process of its own.
    v->add_FrameNavigationStarting(
        Callback<ICoreWebView2NavigationStartingEventHandler>(
            [=](ICoreWebView2 *sender, ICoreWebView2NavigationStartingEventArgs *a) -> HRESULT {
                LPWSTR uri = nullptr;
                if (!adblockOn() || FAILED(a->get_Uri(&uri)) || !uri)
                    return S_OK;
                wstring url(uri);
                CoTaskMemFree(uri);
                if (sourceAllowlisted(sender) || isAllowlisted(clean(url)))
                    return S_OK;
                if (blockedByRules(url)) {
                    a->put_Cancel(TRUE);
                    countBlocked();
                } else if (settingsState.clickToPlay && isPlayerEmbed(url) &&
                           !knows(*unlocked, url)) {
                    remember(*facades, url);
                }
                return S_OK;
            })
            .Get(),
        &t);
    v->AddScriptToExecuteOnDocumentCreated(kGestureTrackScript, nullptr);
    v->add_WebResourceRequested(
        Callback<ICoreWebView2WebResourceRequestedEventHandler>([=](auto *sender, auto *a) -> HRESULT {
            if (!env)
                return S_OK;
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT type;
            a->get_ResourceContext(&type);
            if ((type == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_FETCH ||
                 type == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_XML_HTTP_REQUEST) &&
                settingsState.blockRedirects) {
                ComPtr<ICoreWebView2WebResourceRequest> greq;
                LPWSTR guri = nullptr;
                if (SUCCEEDED(a->get_Request(&greq)) && SUCCEEDED(greq->get_Uri(&guri)) && guri) {
                    bool isPing = wcsstr(guri, L"/__gl_gesture") != nullptr;
                    CoTaskMemFree(guri);
                    if (isPing) {
                        lastRealGestureTick = GetTickCount64();
                        ComPtr<ICoreWebView2WebResourceResponse> ok;
                        if (SUCCEEDED(env->CreateWebResourceResponse(nullptr, 204, L"No Content", L"", &ok)))
                            a->put_Response(ok.Get());
                        return S_OK;
                    }
                }
            }
            if (!adblockOn())
                return S_OK;
            if (type == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT && facades->empty())
                return S_OK; // Ad frames were already refused, and the page itself always loads.
            ComPtr<ICoreWebView2WebResourceRequest> req;
            LPWSTR uri = nullptr;
            if (FAILED(a->get_Request(&req)) || FAILED(req->get_Uri(&uri)) || !uri)
                return S_OK;
            wstring url(uri);
            CoTaskMemFree(uri);
            ComPtr<ICoreWebView2WebResourceResponse> reply;
            if (type == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT) {
                if (!knows(*facades, url))
                    return S_OK;
                facades->erase(std::find(facades->begin(), facades->end(), url.substr(0, url.find(L'#'))));
                remember(*pendingPlay, url);
                reply = replyWith(playerFacade, sizeof(playerFacade) - 1,
                                  L"Content-Type: text/html; charset=utf-8\r\nCache-Control: no-store");
                if (reply)
                    a->put_Response(reply.Get());
                return S_OK;
            }
            if (type == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_FETCH || type == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_XML_HTTP_REQUEST) {
                if (auto at = url.find(L"/gl-play?"); at != wstring::npos) { // the facade's play button
                    wstring player = url.substr(at + 9);
                    DWORD n = DWORD(player.size() + 1);
                    if (SUCCEEDED(UrlUnescapeW(player.data(), nullptr, &n, URL_UNESCAPE_INPLACE))) {
                        player.resize(wcslen(player.c_str()));
                        if (!knows(*pendingPlay, player))
                            return S_OK;
                        player.resize(std::min(player.size(), player.find(L'#')));
                        pendingPlay->erase(std::find(pendingPlay->begin(), pendingPlay->end(), player));
                        wstring target = player;
                        if (player.find(L"dailymotion.com/") == wstring::npos)
                            target += player.find(L'?') == wstring::npos ? L"?autoplay=1" : L"&autoplay=1";
                        remember(*unlocked, player);
                        remember(*unlocked, target);
                        sender->ExecuteScript((L"for(const f of document.querySelectorAll('iframe'))if(f.src==='" +
                                               jsEscape(player) + L"')f.src='" + jsEscape(target) + L"'")
                                                  .c_str(),
                                              nullptr);
                    }
                    env->CreateWebResourceResponse(nullptr, 204, L"No Content", L"", &reply);
                    if (reply)
                        a->put_Response(reply.Get());
                    return S_OK;
                }
            }
            // Cheapest test first: almost every request is allowed by it.
            if (!blockedByRules(url) || sourceAllowlisted(sender) || isAllowlisted(clean(url)))
                return S_OK;
            if (type == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_SCRIPT && isAdLibrary(url))
                reply = replyWith(adLibraryStub, sizeof(adLibraryStub) - 1,
                                  L"Content-Type: text/javascript\r\nAccess-Control-Allow-Origin: *");
            else
                env->CreateWebResourceResponse(nullptr, 204, L"No Content", L"", &reply);
            if (reply) {
                a->put_Response(reply.Get());
                countBlocked();
            }
            return S_OK;
        }).Get(),
        &t);
}

// Hides ad slots before the first paint. Checked on every navigation, so changing the
// setting or the allowlist never leaves a page with the previous choice.
static void attachEarlyCosmetic(ICoreWebView2 *v) {
    struct State {
        wstring id;
        bool wanted = false;
    };
    auto st = std::make_shared<State>();
    auto sync = [st](ICoreWebView2 *view, bool want) {
        if (want == st->wanted)
            return;
        st->wanted = want;
        if (!want) {
            if (!st->id.empty())
                view->RemoveScriptToExecuteOnDocumentCreated(st->id.c_str());
            st->id.clear();
            return;
        }
        ComPtr<ICoreWebView2> keep(view);
        view->AddScriptToExecuteOnDocumentCreated(
            getCosmeticScript().c_str(),
            Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
                [st, keep](HRESULT hr, LPCWSTR id) -> HRESULT {
                    if (FAILED(hr) || !id)
                        return S_OK;
                    if (st->wanted && st->id.empty())
                        st->id = id;
                    else // turned off again before it was ready
                        keep->RemoveScriptToExecuteOnDocumentCreated(id);
                    return S_OK;
                })
                .Get());
    };
    auto wantFor = [](const wstring &url) {
        return adblockOn() && settingsState.cosmeticFilter && !isAllowlisted(clean(url));
    };
    if (adblockOn() && settingsState.cosmeticFilter)
        sync(v, true);
    EventRegistrationToken t;
    v->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
                                  [sync, wantFor](ICoreWebView2 *view, auto *a) -> HRESULT {
                                      LPWSTR uri = nullptr;
                                      if (SUCCEEDED(a->get_Uri(&uri)) && uri)
                                          sync(view, wantFor(uri));
                                      CoTaskMemFree(uri);
                                      return S_OK;
                                  })
                                  .Get(),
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

static void readPageMenu(ICoreWebView2ContextMenuItemCollection *list, vector<ContextItem> &out) {
    UINT32 count = 0;
    list->get_Count(&count);
    for (UINT32 i = 0; i < count; ++i) {
        ComPtr<ICoreWebView2ContextMenuItem> item;
        COREWEBVIEW2_CONTEXT_MENU_ITEM_KIND kind{};
        BOOL enabled = FALSE, checked = FALSE;
        INT32 command = 0;
        LPWSTR label = nullptr;
        if (FAILED(list->GetValueAtIndex(i, &item)) || FAILED(item->get_Kind(&kind)) ||
            kind == COREWEBVIEW2_CONTEXT_MENU_ITEM_KIND_SEPARATOR ||
            FAILED(item->get_IsEnabled(&enabled)) || !enabled ||
            FAILED(item->get_Label(&label)) || !label)
            continue;
        wstring text(label);
        CoTaskMemFree(label);
        text.erase(std::remove(text.begin(), text.end(), L'&'), text.end());
        if (kind == COREWEBVIEW2_CONTEXT_MENU_ITEM_KIND_SUBMENU) {
            ComPtr<ICoreWebView2ContextMenuItemCollection> children;
            if (FAILED(item->get_Children(&children)) || !children)
                continue;
            ContextItem sub{ACT_SUBMENU, 0, text, L"", L"\uE76C"};
            sub.children.push_back({ACT_MENU_BACK, 0, T(L"Back"), L"", L"\uE72B"});
            readPageMenu(children.Get(), sub.children);
            if (sub.children.size() > 1)
                out.push_back(std::move(sub));
        } else if (SUCCEEDED(item->get_CommandId(&command))) {
            item->get_IsChecked(&checked);
            out.push_back({ACT_WEB_COMMAND, command, text, L"", checked ? L"\uE73E" : nullptr});
        }
    }
}

static void attachPageMenu(ICoreWebView2 *v) {
    ComPtr<ICoreWebView2_11> v11;
    if (FAILED(v->QueryInterface(IID_PPV_ARGS(&v11))))
        return;
    EventRegistrationToken t;
    v11->add_ContextMenuRequested(Callback<ICoreWebView2ContextMenuRequestedEventHandler>(
        [](auto *sender, auto *a) -> HRESULT {
            if (mode || (sender != web.Get() && sender != splitWeb.Get() && sender != peekWeb.Get()))
                return S_OK;
            ComPtr<ICoreWebView2ContextMenuItemCollection> list;
            ComPtr<ICoreWebView2ContextMenuTarget> target;
            if (FAILED(a->get_MenuItems(&list)) || FAILED(a->get_ContextMenuTarget(&target)))
                return S_OK;
            vector<ContextItem> items;
            LPWSTR link = nullptr;
            if (sender == web.Get() && SUCCEEDED(target->get_LinkUri(&link)) && link && allowed(link))
                items.push_back({ACT_WEB_GLANCE, 0, T(L"Open link in Glance"), link, L"\uE8A7"});
            CoTaskMemFree(link);
            readPageMenu(list.Get(), items);
            if (items.empty())
                return S_OK;
            closeContextMenu();
            if (FAILED(a->GetDeferral(&menuDeferral)))
                return S_OK;
            menuRequest = a;
            a->put_Handled(TRUE);
            POINT pt{};
            a->get_Location(&pt);
            MapWindowPoints(sender == web.Get() ? panel : sender == splitWeb.Get() ? splitPanel : peekPanel, win, &pt, 1);
            openContextMenu(pt.x / dpi, pt.y / dpi, std::move(items));
            SetCapture(win);
            return S_OK;
        }).Get(), &t);
}

static void configureWebView(ICoreWebView2 *v, ICoreWebView2Controller *c, bool isPrimary, bool wantFavicon,
                             COREWEBVIEW2_COLOR bg) {
    if (!v || !c)
        return;
    applyLeanSettings(v);
    v->AddScriptToExecuteOnDocumentCreated(youtubeScript, nullptr);
    attachPageMenu(v);
    ComPtr<ICoreWebView2Controller2> c2;
    if (SUCCEEDED(c->QueryInterface(IID_PPV_ARGS(&c2))))
        c2->put_DefaultBackgroundColor(bg);
    installFilterOn(v, isPrimary);
    attachEarlyCosmetic(v);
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
        lastAppNavTick = GetTickCount64();
        dir < 0 ? web->GoBack() : web->GoForward();
        return;
    }
    // Both lists run in reading order, so the nearest page is last in one and first in the other.
    wstring url = dir < 0 ? from.back() : from.front(), here = sourceOf(web.Get());
    from.erase(dir < 0 ? from.end() - 1 : from.begin());
    to.insert(dir < 0 ? to.begin() : to.end(), here);
    web->ExecuteScript((L"location.replace('" + jsEscape(url) + L"')").c_str(), nullptr);
}

// Only real anchor activations enter Glance. Forms, downloads, fragment jumps,
// scripted navigation and Ctrl/middle-click retain their normal browser behavior.
static constexpr auto linkScript = LR"JS((()=>{
if(window!==top || window.__glAnchorInstalled)return;
window.__glAnchorInstalled=true;
const openLink=window.open.bind(window);
addEventListener('click',e=>{
 if(!e.isTrusted||e.defaultPrevented||e.button!==0||e.ctrlKey||e.metaKey||e.altKey||
    (!e.shiftKey&&window.__glLinks===false))return;
 const a=e.composedPath().find(n=>n instanceof HTMLAnchorElement&&n.hasAttribute('href'));
 if(!a||a.hasAttribute('download')||a.isContentEditable||a.getAttribute('role')==='button'||
    !/^https?:$/.test(a.protocol)||a.username||a.password||!a.href||
    (a.origin===location.origin&&a.pathname===location.pathname&&a.search===location.search))return;
 // Keep site navigation and changes to the current view in the parent tab.
 if(!e.shiftKey){
   // Search results, video cards and ordinary in-site links navigate normally.
   if(a.origin===location.origin || /(^|\.)(youtube\.com|youtu\.be|google\.(?:[a-z]{2,3}|com?\.[a-z]{2}))$/i.test(location.hostname))return;
   if(a.closest('nav,[role="navigation"],[role="menu"],[role="menubar"],[role="tablist"],[role="tab"],[role="menuitem"],[role="toolbar"],[aria-haspopup],[aria-expanded]')||
      a.relList.contains('next')||a.relList.contains('prev'))return;
   if(a.closest('[role="banner"],[role="contentinfo"],body > header,body > footer'))return;
 }
 e.preventDefault();e.stopImmediatePropagation();
 openLink(a.href,'gl_read_link');
},true);
})())JS";
static void setLinkMode(ICoreWebView2 *v) {
    v->ExecuteScript(settingsState.glanceLinks ? L"window.__glLinks=true" : L"window.__glLinks=false", nullptr);
}
static bool glanceRequest(ICoreWebView2NewWindowRequestedEventArgs *a) {
    ComPtr<ICoreWebView2NewWindowRequestedEventArgs2> a2;
    LPWSTR name = nullptr;
    bool match = SUCCEEDED(a->QueryInterface(IID_PPV_ARGS(&a2))) &&
                 SUCCEEDED(a2->get_Name(&name)) && name && !wcscmp(name, L"gl_read_link");
    CoTaskMemFree(name);
    return match;
}

// A handoff carries numeric playback state only. It never shares page scripts or form fields.
static void applyPlayback(ICoreWebView2 *v) {
    auto p = std::exchange(pendingPlayback, Playback{});
    if (!p.tab || p.tab != owner || p.url != fnv1a64(utf8(sourceOf(v))))
        return;
    ComPtr<ICoreWebView2_8> audio;
    if (SUCCEEDED(v->QueryInterface(IID_PPV_ARGS(&audio))))
        audio->put_IsMuted(p.muted);
    auto script = LR"JS((([ms,play])=>{
let tries=0,stop=false;
const cancel=e=>{if(e.isTrusted)stop=true};
for(const k of ['pointerdown','keydown'])addEventListener(k,cancel,true);
const tick=()=>{
 const v=document.querySelector('video.html5-main-video')||document.querySelector('video');
 if(!stop && (!v||!v.readyState) && ++tries<80){setTimeout(tick,125);return}
 for(const k of ['pointerdown','keydown'])removeEventListener(k,cancel,true);
 if(stop||!v)return;
 if(isFinite(v.duration)&&ms/1000<v.duration)v.currentTime=ms/1000;
 if(play){window.__glResumeVideo?.(v);v.play().catch(()=>{})}else v.pause();
};tick();
})([)JS" + std::to_wstring(p.ms) + (p.playing ? L",true])" : L",false])");
    v->ExecuteScript(script.c_str(), nullptr);
}

static void attachPrimaryHandlers(bool runConfig) {
    EventRegistrationToken t;
    const auto id = epoch;
    if (runConfig)
        configureWebView(web.Get(), controller.Get(), true, true, {255, 28, 28, 36});
    web->AddScriptToExecuteOnDocumentCreated(linkScript, nullptr);
    if (!runConfig) {
        web->ExecuteScript(linkScript, nullptr);
        setLinkMode(web.Get());
    }
    attachAudio(web.Get(), id);
    syncMemoryTarget();
    applyZoomForActive(-1);
    attachAccelerators(controller.Get(), &epoch);
    web->add_NavigationStarting(
        Callback<ICoreWebView2NavigationStartingEventHandler>([id](auto *sender, auto *a) -> HRESULT {
            LPWSTR uri = nullptr;
            a->get_Uri(&uri);
            BOOL isRedir = FALSE;
            a->get_IsRedirected(&isRedir);
            auto *k = keptBy(id);
            if ((id != epoch && !k) || !uri || !allowed(uri))
                a->put_Cancel(TRUE);
            else if (id == epoch && shouldBlockMainRedirect(sender, uri, isRedir)) {
                a->put_Cancel(TRUE);
                ++blockedCount;
                if (shieldOpen)
                    redraw();
            } else if (k)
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
    web->add_ContentLoading(Callback<ICoreWebView2ContentLoadingEventHandler>([id](auto *v, auto *) -> HRESULT {
                                if (id == epoch)
                                    setLinkMode(v);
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
            applyPlayback(v);
            metadata(v, owner);
            if (peekOpen && previewData[0].empty())
                blurPage();
            if (findOpen)
                runFind(true, true);
            redraw();
            return S_OK;
        }).Get(),
        &t);
    web->add_NewWindowRequested(
        Callback<ICoreWebView2NewWindowRequestedEventHandler>([id](auto *sender, auto *a) -> HRESULT {
            a->put_Handled(TRUE);
            LPWSTR uri = nullptr;
            BOOL gesture = FALSE;
            a->get_IsUserInitiated(&gesture);
            a->get_Uri(&uri);
            if (id == epoch && gesture && uri && allowed(uri)) {
                if (settingsState.blockRedirects && adblockOn() && !sourceAllowlisted(sender) &&
                    !isAllowlisted(clean(uri)) && blockedRedirectHost(uri)) {
                    ++blockedCount;
                    if (shieldOpen)
                        redraw();
                } else if (glanceRequest(a) || (GetKeyState(VK_SHIFT) < 0) || (GetKeyState(VK_MENU) < 0))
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

static int peekSpace = 0;
static void dropPreviews();
static void savePeek(const wstring &url) {
    if (!peekOwner)
        return;
    for (auto &tab : tabs)
        if (tab.id == peekOwner) {
            if (tab.glance == url)
                return;
            tab.glance = url;
        }
    enqueue(Event(51, peekOwner, url));
}
static void releasePeek() {
    if (peekOpen && !mode) {
        ++blurToken;
        pendingCaptures = 0;
        KillTimer(win, TIMER_BLUR);
        dropPreviews();
    }
    peekOpen = false;
    peekOwner = 0;
    resetController(peekEpoch, creatingPeek, peekController, peekWeb, peekPanel);
    if (!mode)
        resetModalShadow();
    peekUrl.clear();
}
static void closePeek() {
    savePeek(L"");
    releasePeek();
    updateView();
    restoreFocus();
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
        savePeek(L"");
        peekOwner = 0;
        adoptNextRender = true; // gl_render() takes it once the page behind has been put away
        adoptHost = clean(u);
        peekUrl.clear();

        enqueue(Event(10, 0, u));
        return;
    }
    closePeek();
    enqueue(Event(10, 0, u));
}

static void openPeek(const wstring &url) {
    if (!owner || !allowed(url) || !env || !peekPanel || settingsTabActive())
        return;
    releasePeek();
    peekOpen = true;
    peekOwner = owner;
    peekSpace = space;
    peekUrl = url;
    if (!loading)
        blurPage();
    savePeek(url);
    layoutPanelOnly();
    creatingPeek = true;
    U id = ++peekEpoch;
    auto hr = env->CreateCoreWebView2Controller(
        peekPanel, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                       [id, url](HRESULT hr, ICoreWebView2Controller *c) -> HRESULT {
                           if (id == peekEpoch)
                               creatingPeek = false;
                           if (FAILED(hr) || !c) {
                               if (id == peekEpoch)
                                   closePeek();
                               return S_OK;
                           }
                           if (id != peekEpoch) {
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
                                       auto src = sourceOf(v);
                                       if (allowed(src) && src != peekUrl) {
                                           peekUrl = src;
                                           savePeek(src);
                                           redraw();
                                       }
                                       return S_OK;
                                   }).Get(), &t);
                           peekWeb->add_NewWindowRequested(
                               Callback<ICoreWebView2NewWindowRequestedEventHandler>(
                                   [id](auto *v, auto *args) -> HRESULT {
                                       if (id != peekEpoch)
                                           return S_OK;
                                       args->put_Handled(TRUE);
                                       BOOL gesture = FALSE;
                                       LPWSTR link = nullptr;
                                       args->get_IsUserInitiated(&gesture);
                                       args->get_Uri(&link);
                                       if (gesture && link && allowed(link) && !shouldBlockMainRedirect(v, link, FALSE))
                                           v->Navigate(link);
                                       CoTaskMemFree(link);
                                       return S_OK;
                                   }).Get(), &t);
                           layoutPanelOnly();
                           updateView();
                           if (peekOpen)
                               restoreFocus();
                           peekWeb->Navigate(url.c_str());
                           return S_OK;
                       })
                       .Get());
    if (FAILED(hr))
        closePeek();
    redraw();
}

// Keep the last reading position live while visiting another tab. Only one
// extra view is retained. Other tabs can rebuild their sheet from the session.
static void syncPeek() {
    if (adoptNextRender || !owner || !current() || tabs[selected].id != owner)
        return;
    const auto &saved = tabs[selected].glance;
    if (peekOwner == owner && !saved.empty()) {
        peekOpen = true;
        if (!loading)
            blurPage();
        ComPtr<ICoreWebView2_3> v3;
        if (peekWeb && SUCCEEDED(peekWeb.As(&v3)))
            v3->Resume();
        layoutPanelOnly();
        updateView();
    } else if (allowed(saved) && !settingsTabActive())
        openPeek(saved);
}
static void parkPeek(U next) {
    if (adoptNextRender || !peekOwner)
        return;
    bool removed = ownerSpace == space && std::none_of(tabs.begin(), tabs.end(),
        [](const Page &p) { return p.id == peekOwner; });
    if (!next || (removed && peekOwner == owner)) {
        releasePeek();
    } else if (peekOpen && peekOwner != next) {
        peekOpen = false;
        updateView();
        ComPtr<ICoreWebView2_3> v3;
        if (peekWeb && SUCCEEDED(peekWeb.As(&v3)))
            v3->TrySuspend(Callback<ICoreWebView2TrySuspendCompletedHandler>(
                [](HRESULT, BOOL) -> HRESULT { return S_OK; }).Get());
    }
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
    bool hideForOverlay = mode || modalClosing || (peekOpen && !previewData[0].empty()) || settingsTabActive() || failed || !owner || paused || IsIconic(win);
    bool show = controller && !hideForOverlay && !covering;
    if (show) {
        wallData.reset();
        gpu.releaseWall();
    }
    auto syncPane = [hideForOverlay](ICoreWebView2Controller *c, HWND h, bool visible) {
        if (c)
            c->put_IsVisible(visible || (c == controller.Get() && covering && !hideForOverlay));
        if (h)
            ShowWindow(h, visible ? SW_SHOWNOACTIVATE : SW_HIDE);
        if (visible && c && h) {
            RECT r;
            GetClientRect(h, &r);
            c->put_Bounds(r);
        }
    };
    syncPane(controller.Get(), panel, show);
    if (covering && controller && !hideForOverlay) {
        // Lay out at the final viewport before restoring scroll, not at the
        // controller's initial size followed by a resize on reveal.
        RECT bounds{};
        GetClientRect(panel, &bounds);
        controller->put_Bounds(bounds);
    }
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
    setLinkMode(web.Get());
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
            wstring args =
                L"--enable-gpu-rasterization --enable-zero-copy --ignore-gpu-blocklist "
                L"--use-angle=d3d11 --force_high_performance_gpu "
                L"--disable-background-networking --disable-default-apps "
                L"--disable-features=Translate,msWebOOUI,msPdfOOUI,CalculateNativeWinOcclusion";
            // Avoid RGB fringes on small glyphs without changing page scale or layout.
            if (!runtimeSubpixel)
                args += L" --disable-lcd-text";
            options->put_AdditionalBrowserArguments(args.c_str());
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
                    else if (owner && !settingsTabActive()) {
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
                       layoutPanelOnly();
                       attachPrimaryHandlers(true);
                       updateView();
                       syncPeek();
                       lastAppNavTick = GetTickCount64();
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
    closeContextMenu();
    parkPeek(id);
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
        lastAppNavTick = GetTickCount64();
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
        syncPeek();
        restoreFocus();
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
    } else if (!creating && !taken) {
        closeAllKept();
        releaseSplitView();
        releasePeek();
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
                                        if (id != blurToken || (!mode && !peekOpen))
                                            return S_OK;
                                        auto &d = previewData[slot];
                                        if (SUCCEEDED(hr) && decodeStreamPBGRA(gpu.wicFactory(), stream.Get(), peekOpen ? 960 : 48, peekOpen ? 640 : 32,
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
