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

static bool adblockOn() { return ui->blocking && ui->settingsState.adblockLevel > 0; }

static bool sourceAllowlisted(ICoreWebView2 *v) {
    if (ui->settingsState.allowlist.empty())
        return false;
    LPWSTR src = nullptr;
    bool ok = SUCCEEDED(v->get_Source(&src)) && src && isAllowlisted(clean(src));
    CoTaskMemFree(src);
    return ok;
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

static void applyNightShadeOnNav(ICoreWebView2 *v, const wstring &url) {
    if (!v || ui->settingsState.nightShadeHosts.empty())
        return;
    if (isNightShadeHost(clean(url))) {
        const auto &sc = getNightShadeScript();
        if (!sc.empty())
            v->ExecuteScript(sc.c_str(), nullptr);
    }
}

static void applyZoomForActive(int pct) {
    if (pct >= 0) {
        ui->currentZoomPct = std::clamp(pct, 50, 200);
        if (current())
            setLocalZoomPct(ui->tabs[ui->selected].host, ui->currentZoomPct);
    } else if (current()) {
        ui->currentZoomPct = zoomPctForHost(ui->tabs[ui->selected].host);
    } else {
        ui->currentZoomPct = 100;
    }
    if (ui->controller)
        ui->controller->put_ZoomFactor(double(ui->currentZoomPct) / 100.0);
    redraw();
}

static void stepZoom(int delta) {
    if (!current())
        return;
    int pct = delta ? std::clamp(ui->currentZoomPct + delta, 50, 200) : 100;
    applyZoomForActive(pct);
    enqueue(Event(46, U(pct == 100 ? 0 : pct), ui->tabs[ui->selected].host));
}

static void toggleAudioMute(int tab) {
    auto *k = tab != ui->selected && tab >= 0 && tab < int(ui->tabs.size()) ? keptTab(ui->tabs[tab].id) : nullptr;
    ComPtr<ICoreWebView2_8> v8;
    if (tab != ui->selected && !k)
        return;
    if (auto &v = k ? k->web : ui->web; !v || FAILED(v.As(&v8)))
        return;
    bool &muted = k ? k->muted : ui->audioMuted;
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
    if ((view != ui->epoch && !k) || FAILED(v->QueryInterface(IID_PPV_ARGS(&v8))))
        return;
    BOOL playing = FALSE, muted = FALSE;
    v8->get_IsDocumentPlayingAudio(&playing);
    v8->get_IsMuted(&muted);
    (k ? k->playing : ui->audioPlaying) = playing != FALSE;
    (k ? k->muted : ui->audioMuted) = muted != FALSE;
    if (!k && ui->minimized)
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
        routed<ICoreWebView2IsDocumentPlayingAudioChangedEventHandler>(
            [id](ICoreWebView2 *sender, IUnknown *) -> HRESULT {
                audioChanged(sender, id);
                return S_OK;
            })
            .Get(),
        &t1);
    v8->add_IsMutedChanged(
        routed<ICoreWebView2IsMutedChangedEventHandler>(
            [id](ICoreWebView2 *sender, IUnknown *) -> HRESULT {
                audioChanged(sender, id);
                return S_OK;
            })
            .Get(),
        &t2);
}

// A page reports whether any <video> is playing, even when muted or without an audio device.
static const wchar_t *kMediaTrackScript = LR"JS((()=>{if(window.__glMedia)return;window.__glMedia=1;
let last=null;
const check=()=>{let on=false;try{
for(const v of document.querySelectorAll('video'))
if(!v.paused&&!v.ended){on=true;break}}catch(_){}
if(on===last)return;last=on;
if(window.chrome?.webview?.postMessage)window.chrome.webview.postMessage(on?'glmedia|1':'glmedia|0')};
for(const k of['play','playing','pause','ended','emptied','loadedmetadata'])document.addEventListener(k,check,true);
setInterval(check,300);check()})();)JS";

static void mediaMessage(ICoreWebView2 *sender, bool playing) {
    for (auto &w : windows) {
        for (auto &k : w->kept)
            if (k.web.Get() == sender) {
                k.videoPlaying = playing;
                return;
            }
        if (w->web.Get() == sender) {
            w->videoPlaying = playing;
            return;
        }
    }
}

static void attachMedia(ICoreWebView2 *v) {
    if (!v)
        return;
    v->AddScriptToExecuteOnDocumentCreated(kMediaTrackScript, nullptr);
    v->ExecuteScript(kMediaTrackScript, nullptr);
    EventRegistrationToken t;
    v->add_WebMessageReceived(routed<ICoreWebView2WebMessageReceivedEventHandler>(
                                   [](ICoreWebView2 *sender, ICoreWebView2WebMessageReceivedEventArgs *a) -> HRESULT {
                                       LPWSTR text = nullptr;
                                       if (SUCCEEDED(a->TryGetWebMessageAsString(&text)) && text) {
                                           if (wcscmp(text, L"glmedia|1") == 0)
                                               mediaMessage(sender, true);
                                           else if (wcscmp(text, L"glmedia|0") == 0)
                                               mediaMessage(sender, false);
                                       }
                                       CoTaskMemFree(text);
                                       return S_OK;
                                   })
                                   .Get(),
                               &t);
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
    const bool named = tab == ui->owner && current() && ui->tabs[ui->selected].url == e.text;
    e.title = title && *title ? title : named ? ui->tabs[ui->selected].name : clean(e.text);
    CoTaskMemFree(src);
    CoTaskMemFree(title);
    if (allowed(e.text) && e.text.size() < 32768 && (e.text.size() < 10922 || utf8(e.text).size() < 32768)) {
        if (e.title.size() > 480)
            e.title.resize(480);
        if (!ui->queue.empty() && ui->queue.back().code == 30 && ui->queue.back().owner == tab)
            ui->queue.back() = std::move(e);
        else
            enqueue(std::move(e));
    }
}

static void applyLeanSettings(ICoreWebView2 *v) {
    ComPtr<ICoreWebView2Settings> s;
    if (SUCCEEDED(v->get_Settings(&s)) && s) {
        s->put_IsStatusBarEnabled(FALSE);
        s->put_AreHostObjectsAllowed(FALSE);
        s->put_IsWebMessageEnabled(TRUE); // only float_video.js is listened to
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
    if (!ui->web)
        return;
    bool wantLow = (ui->minimized && (!ui->audioPlaying || ui->audioMuted)) || ui->paused || !ui->owner;
    ComPtr<ICoreWebView2_3> v3;
    if (SUCCEEDED(ui->web.As(&v3))) {
        BOOL suspended = FALSE;
        v3->get_IsSuspended(&suspended);
        ui->isViewSuspended = suspended != FALSE;
        if (wantLow) {
            if (!ui->isViewSuspended && !IsWindowVisible(ui->panel)) {
                v3->TrySuspend(routed<ICoreWebView2TrySuspendCompletedHandler>(
                                   [](HRESULT hr, BOOL ok) -> HRESULT {
                                       if (SUCCEEDED(hr) && ok)
                                           ui->isViewSuspended = true;
                                       return S_OK;
                                   })
                                   .Get());
                return;
            }
            if (ui->isViewSuspended)
                return; // Never call put_MemoryUsageTargetLevel while suspended.
        } else if (ui->isViewSuspended) {
            v3->Resume();
            ui->isViewSuspended = false;
            return; // Resume restores NORMAL automatically.
        }
    }
    ComPtr<ICoreWebView2_19> v19;
    if (SUCCEEDED(ui->web.As(&v19)))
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

static bool blockedByRulesFast(const wchar_t *uri, size_t len, int level, bool isDoc) {
    if (level <= 0 || !uri || len < 8)
        return false;
    // Fast-reject non-http(s) URIs (data:, blob:, about:, etc.) before any conversion or FFI.
    auto lc = [](wchar_t c) -> wchar_t { return (c >= L'A' && c <= L'Z') ? wchar_t(c + 32) : c; };
    if (lc(uri[0]) != L'h' || lc(uri[1]) != L't' || lc(uri[2]) != L't' || lc(uri[3]) != L'p')
        return false;
    if (!(uri[4] == L':' && uri[5] == L'/' && uri[6] == L'/') &&
        !(lc(uri[4]) == L's' && uri[5] == L':' && uri[6] == L'/' && uri[7] == L'/'))
        return false;
    if (len <= 1024) {
        unsigned char stackBuf[1024];
        bool ascii = true;
        for (size_t i = 0; i < len; ++i) {
            wchar_t ch = uri[i];
            if (ch >= 128) {
                ascii = false;
                break;
            }
            stackBuf[i] = static_cast<unsigned char>(ch);
        }
        if (ascii)
            return gl_blocked_url(stackBuf, len, U(level), isDoc);
    }
    auto u8 = utf8(wstring(uri, len));
    return gl_blocked_url(reinterpret_cast<Bytes>(u8.data()), u8.size(), U(level), isDoc);
}

static bool blockedByRules(const wstring &url) {
    return blockedByRulesFast(url.c_str(), url.size(), std::clamp(ui->settingsState.adblockLevel, 0, 2), false);
}

static bool blockedRedirectHost(const wstring &url) {
    return blockedByRulesFast(url.c_str(), url.size(), 2, true);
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

static const wchar_t *kGestureTrackScript =
    L"(()=>{if(window.__glG)return;window.__glG=1;let t=0;"
    L"const ping=()=>{const n=Date.now();if(n-t<400)return;t=n;"
    L"if(window.chrome?.webview?.postMessage)window.chrome.webview.postMessage('glgesture');"
    L"else fetch('/__gl_gesture',{keepalive:true}).catch(()=>{});};"
    L"addEventListener('pointerdown',e=>{if(e.isTrusted)ping();},true);"
    L"addEventListener('keydown',e=>{if(e.isTrusted&&(e.key==='Enter'||e.key===' '))ping();},true);})();";

static bool shouldBlockMainRedirect(ICoreWebView2 *sender, const wstring &destUrl, BOOL isRedir) {
    if (!ui->settingsState.blockRedirects || !sender)
        return false;
    ULONGLONG now = GetTickCount64();
    if (now - ui->lastAppNavTick < 2500)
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
    return (now - ui->lastRealGestureTick) > 2500;
}

static void installFilterOn(ICoreWebView2 *v, bool isPrimary) {
    // One catch-all filter when adblock is ON (registering a pattern per domain cost 66 ms per new page and
    // was no faster per request). Dynamically removed when adblock is OFF so clean browsing pays zero IPC.
    struct FilterState {
        int mode = 0; // 0 = none, 1 = fetch-only (redirects without adblock), 2 = all (*)
        wstring gestureId;
        bool gestureWanted = false;
    };
    auto fst = std::make_shared<FilterState>();
    auto setFilterMode = [fst](ICoreWebView2 *view, int wantMode) {
        if (wantMode == fst->mode)
            return;
        ComPtr<ICoreWebView2_22> v22;
        bool has22 = SUCCEEDED(view->QueryInterface(IID_PPV_ARGS(&v22))) && v22;
        if (fst->mode == 2) {
            if (has22)
                v22->RemoveWebResourceRequestedFilterWithRequestSourceKinds(
                    L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL, COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL);
            else
                view->RemoveWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
        } else if (fst->mode == 1) {
            if (has22)
                v22->RemoveWebResourceRequestedFilterWithRequestSourceKinds(
                    L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_FETCH, COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL);
            else
                view->RemoveWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_FETCH);
        }
        fst->mode = wantMode;
        if (wantMode == 2) {
            if (has22)
                v22->AddWebResourceRequestedFilterWithRequestSourceKinds(
                    L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL, COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL);
            else
                view->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
        } else if (wantMode == 1) {
            if (has22)
                v22->AddWebResourceRequestedFilterWithRequestSourceKinds(
                    L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_FETCH, COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL);
            else
                view->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_FETCH);
        }
    };
    auto syncGesture = [fst](ICoreWebView2 *view, bool want) {
        if (want == fst->gestureWanted)
            return;
        fst->gestureWanted = want;
        if (!want) {
            if (!fst->gestureId.empty())
                view->RemoveScriptToExecuteOnDocumentCreated(fst->gestureId.c_str());
            fst->gestureId.clear();
            return;
        }
        ComPtr<ICoreWebView2> keep(view);
        view->AddScriptToExecuteOnDocumentCreated(
            kGestureTrackScript,
            routed<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
                [fst, keep](HRESULT hr, LPCWSTR id) -> HRESULT {
                    if (FAILED(hr) || !id)
                        return S_OK;
                    if (fst->gestureWanted && fst->gestureId.empty())
                        fst->gestureId = id;
                    else
                        keep->RemoveScriptToExecuteOnDocumentCreated(id);
                    return S_OK;
                })
                .Get());
    };
    auto syncAll = [setFilterMode, syncGesture](ICoreWebView2 *view) {
        const int wantMode = adblockOn() ? 2 : (ui->settingsState.blockRedirects ? 1 : 0);
        setFilterMode(view, wantMode);
        syncGesture(view, ui->settingsState.blockRedirects);
    };
    syncAll(v);
    EventRegistrationToken navTok;
    v->add_NavigationStarting(routed<ICoreWebView2NavigationStartingEventHandler>(
                                  [syncAll](ICoreWebView2 *view, auto *) -> HRESULT {
                                      syncAll(view);
                                      return S_OK;
                                  })
                                  .Get(),
                              &navTok);
    auto countBlocked = [isPrimary] {
        ++ui->blockedCount;
        if (isPrimary && ui->shieldOpen)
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
        routed<ICoreWebView2NavigationStartingEventHandler>(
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
                } else if (ui->settingsState.clickToPlay && isPlayerEmbed(url) &&
                           !knows(*unlocked, url)) {
                    remember(*facades, url);
                }
                return S_OK;
            })
            .Get(),
        &t);
    v->add_WebResourceRequested(
        routed<ICoreWebView2WebResourceRequestedEventHandler>([=](auto *sender, auto *a) -> HRESULT {
            if (!env)
                return S_OK;
            const bool blk = adblockOn();
            const bool redir = ui->settingsState.blockRedirects;
            if (!blk && !redir)
                return S_OK;
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT type;
            a->get_ResourceContext(&type);
            const bool isFetch = type == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_FETCH ||
                                 type == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_XML_HTTP_REQUEST;
            if (!blk && !isFetch)
                return S_OK;
            if (blk && !isFetch && type == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT && facades->empty())
                return S_OK; // Ad frames were already refused, and the page itself always loads.
            ComPtr<ICoreWebView2WebResourceRequest> req;
            LPWSTR uri = nullptr;
            if (FAILED(a->get_Request(&req)) || FAILED(req->get_Uri(&uri)) || !uri)
                return S_OK;
            if (isFetch && redir && wcsstr(uri, L"/__gl_gesture") != nullptr) {
                CoTaskMemFree(uri);
                ui->lastRealGestureTick = GetTickCount64();
                ComPtr<ICoreWebView2WebResourceResponse> ok;
                if (SUCCEEDED(env->CreateWebResourceResponse(nullptr, 204, L"No Content", L"", &ok)))
                    a->put_Response(ok.Get());
                return S_OK;
            }
            if (!blk) {
                CoTaskMemFree(uri);
                return S_OK;
            }
            if (type == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT) {
                wstring url(uri);
                CoTaskMemFree(uri);
                if (!knows(*facades, url))
                    return S_OK;
                facades->erase(std::find(facades->begin(), facades->end(), url.substr(0, url.find(L'#'))));
                remember(*pendingPlay, url);
                if (auto reply = replyWith(playerFacade, sizeof(playerFacade) - 1,
                                           L"Content-Type: text/html; charset=utf-8\r\nCache-Control: no-store"))
                    a->put_Response(reply.Get());
                return S_OK;
            }
            if (isFetch && !pendingPlay->empty()) {
                if (const wchar_t *at = wcsstr(uri, L"/gl-play?")) { // the facade's play button
                    wstring player(at + 9);
                    CoTaskMemFree(uri);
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
                    ComPtr<ICoreWebView2WebResourceResponse> reply;
                    env->CreateWebResourceResponse(nullptr, 204, L"No Content", L"", &reply);
                    if (reply)
                        a->put_Response(reply.Get());
                    return S_OK;
                }
            }
            // Cheapest test first: almost every request is allowed without allocating a wstring or std::string.
            const size_t uriLen = wcslen(uri);
            const int level = std::clamp(ui->settingsState.adblockLevel, 0, 2);
            if (!blockedByRulesFast(uri, uriLen, level, false)) {
                CoTaskMemFree(uri);
                return S_OK;
            }
            wstring url(uri, uriLen);
            CoTaskMemFree(uri);
            if (sourceAllowlisted(sender) || isAllowlisted(clean(url)))
                return S_OK;
            ComPtr<ICoreWebView2WebResourceResponse> reply;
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
            routed<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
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
        return adblockOn() && ui->settingsState.cosmeticFilter && !isAllowlisted(clean(url));
    };
    if (adblockOn() && ui->settingsState.cosmeticFilter)
        sync(v, true);
    EventRegistrationToken t;
    v->add_NavigationStarting(routed<ICoreWebView2NavigationStartingEventHandler>(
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
        routed<ICoreWebView2FaviconChangedEventHandler>([](ICoreWebView2 *sender, IUnknown *) -> HRESULT {
            LPWSTR src = nullptr;
            if (FAILED(sender->get_Source(&src)) || !src)
                return S_OK;
            wstring host = clean(src);
            CoTaskMemFree(src);
            ComPtr<ICoreWebView2_15> s15;
            if (host.empty() || isBuiltInBrand(host) || FAILED(sender->QueryInterface(IID_PPV_ARGS(&s15))))
                return S_OK;
            s15->GetFavicon(COREWEBVIEW2_FAVICON_IMAGE_FORMAT_PNG,
                            routed<ICoreWebView2GetFaviconCompletedHandler>(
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

static void showPageToast(ICoreWebView2 *v, const wstring &message) {
    if (!v || message.empty())
        return;
    wstring msg = jsEscape(message);
    wstring script =
        L"(() => {"
        L"  const old = document.getElementById('__gl_page_toast');"
        L"  if (old) old.remove();"
        L"  const el = document.createElement('div');"
        L"  el.id = '__gl_page_toast';"
        L"  el.setAttribute('role', 'status');"
        L"  el.style.cssText = 'position:fixed;bottom:24px;left:50%;z-index:2147483647;"
        L"pointer-events:none;display:inline-flex;align-items:center;gap:8px;"
        L"padding:9px 16px;border-radius:999px;"
        L"background:rgba(24,24,28,0.88);backdrop-filter:blur(14px);-webkit-backdrop-filter:blur(14px);"
        L"border:1px solid rgba(255,255,255,0.14);"
        L"box-shadow:0 8px 28px rgba(0,0,0,0.42);"
        L"color:#f5f5f7;font:500 13px/1 \"Segoe UI Variable\",\"Segoe UI\",system-ui,sans-serif;"
        L"opacity:0;transform:translate(-50%,10px) scale(0.96);"
        L"transition:opacity 180ms cubic-bezier(0.22,1,0.36,1),transform 220ms cubic-bezier(0.22,1,0.36,1);';"
        L"  el.innerHTML = '<svg width=\"14\" height=\"14\" viewBox=\"0 0 16 16\" fill=\"none\" style=\"flex:0 0 auto\">"
        L"<path d=\"M3 8.5L6.5 12L13 4.5\" stroke=\"#b49bff\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/></svg>"
        L"<span></span>';"
        L"  el.querySelector('span').textContent = '" + msg + L"';"
        L"  (document.documentElement || document.body).appendChild(el);"
        L"  requestAnimationFrame(() => requestAnimationFrame(() => {"
        L"    el.style.opacity = '1';"
        L"    el.style.transform = 'translate(-50%,0) scale(1)';"
        L"  }));"
        L"  setTimeout(() => {"
        L"    el.style.opacity = '0';"
        L"    el.style.transform = 'translate(-50%,6px) scale(0.98)';"
        L"    setTimeout(() => el.remove(), 260);"
        L"  }, 1650);"
        L"})();";
    v->ExecuteScript(script.c_str(), nullptr);
}

static void readPageMenu(ICoreWebView2ContextMenuItemCollection *list, vector<ContextItem> &out,
                         const wstring &linkUri = L"") {
    UINT32 count = 0;
    list->get_Count(&count);
    for (UINT32 i = 0; i < count; ++i) {
        ComPtr<ICoreWebView2ContextMenuItem> item;
        COREWEBVIEW2_CONTEXT_MENU_ITEM_KIND kind{};
        BOOL enabled = FALSE, checked = FALSE;
        INT32 command = 0;
        LPWSTR label = nullptr;
        LPWSTR name = nullptr;
        if (FAILED(list->GetValueAtIndex(i, &item)) || FAILED(item->get_Kind(&kind)) ||
            kind == COREWEBVIEW2_CONTEXT_MENU_ITEM_KIND_SEPARATOR ||
            FAILED(item->get_IsEnabled(&enabled)) || !enabled ||
            FAILED(item->get_Label(&label)) || !label)
            continue;
        wstring text(label);
        CoTaskMemFree(label);
        wstring cmdName;
        if (SUCCEEDED(item->get_Name(&name)) && name) {
            cmdName = name;
            CoTaskMemFree(name);
        }
        text.erase(std::remove(text.begin(), text.end(), L'&'), text.end());
        if (kind == COREWEBVIEW2_CONTEXT_MENU_ITEM_KIND_SUBMENU) {
            ComPtr<ICoreWebView2ContextMenuItemCollection> children;
            if (FAILED(item->get_Children(&children)) || !children)
                continue;
            ContextItem sub{ACT_SUBMENU, 0, text, L"", L"\uE76C"};
            sub.children.push_back({ACT_MENU_BACK, 0, T(L"Back"), L"", L"\uE72B"});
            readPageMenu(children.Get(), sub.children, linkUri);
            if (sub.children.size() > 1)
                out.push_back(std::move(sub));
        } else if (!linkUri.empty() && cmdName == L"openLinkInNewWindow") {
            out.push_back({ACT_WEB_NEW_WINDOW, command, text, linkUri, L"\uE8A7"});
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
    v11->add_ContextMenuRequested(routed<ICoreWebView2ContextMenuRequestedEventHandler>(
        [](auto *sender, auto *a) -> HRESULT {
            if (ui->mode || (sender != ui->web.Get() && sender != ui->splitWeb.Get() && sender != ui->peekWeb.Get()))
                return S_OK;
            ComPtr<ICoreWebView2ContextMenuItemCollection> list;
            ComPtr<ICoreWebView2ContextMenuTarget> target;
            if (FAILED(a->get_MenuItems(&list)) || FAILED(a->get_ContextMenuTarget(&target)))
                return S_OK;
            vector<ContextItem> items;
            LPWSTR link = nullptr;
            wstring linkUri;
            if (SUCCEEDED(target->get_LinkUri(&link)) && link && allowed(link)) {
                linkUri = link;
                if (sender == ui->web.Get())
                    items.push_back({ACT_WEB_GLANCE, 0, T(L"Open link in Glance"), linkUri, L"\uE8A7"});
            }
            CoTaskMemFree(link);
            readPageMenu(list.Get(), items, linkUri);
            if (items.empty())
                return S_OK;
            closeContextMenu();
            if (FAILED(a->GetDeferral(&ui->menuDeferral)))
                return S_OK;
            ui->menuRequest = a;
            a->put_Handled(TRUE);
            POINT pt{};
            a->get_Location(&pt);
            MapWindowPoints(sender == ui->web.Get() ? ui->panel : sender == ui->splitWeb.Get() ? ui->splitPanel : ui->peekPanel, ui->win, &pt, 1);
            openContextMenu(pt.x / ui->dpi, pt.y / ui->dpi, std::move(items));
            SetCapture(ui->win);
            return S_OK;
        }).Get(), &t);
}

#include "floating.hpp"

static void applyVideoAds(ICoreWebView2 *v) {
    if (!v)
        return;
    const auto host = clean(sourceOf(v));
    if (host == L"twitch.tv") {
        v->ExecuteScript(adblockOn() && ui->settingsState.twitchAds && !isAllowlisted(host)
                             ? twitchAdsScript : L"window.__glStopTwitchAds?.()", nullptr);
        return;
    }
    if (host != L"youtube.com" && host != L"m.youtube.com")
        return;
    v->ExecuteScript(adblockOn() && ui->settingsState.youtubeAds && !isAllowlisted(host)
                         ? youtubeAdsScript : L"window.__glStopYouTubeAds?.()", nullptr);
}

static void refreshVideoAds() {
    applyVideoAds(ui->web.Get());
    applyVideoAds(ui->splitWeb.Get());
    applyVideoAds(ui->peekWeb.Get());
}

static void applyYouTubeLight(ICoreWebView2 *v) {
    if (!v || clean(sourceOf(v)) != L"youtube.com")
        return;
    if (!ui->settingsState.youtubeLight) {
        v->ExecuteScript(L"window.__glStopYouTubeLight?.()", nullptr);
        return;
    }
    static const wstring script = wstring(youtubeLightScript) + L"('" +
        jsEscape(T(L"Show comments and recommendations")) + L"','" +
        jsEscape(T(L"Hide comments and recommendations")) + L"')";
    v->ExecuteScript(script.c_str(), nullptr);
}

static void refreshYouTubeLight() {
    applyYouTubeLight(ui->web.Get());
    applyYouTubeLight(ui->splitWeb.Get());
    applyYouTubeLight(ui->peekWeb.Get());
}

static void attachEarlyYouTube(ICoreWebView2 *v) {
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
            youtubeScript,
            routed<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
                [st, keep](HRESULT hr, LPCWSTR id) -> HRESULT {
                    if (FAILED(hr) || !id)
                        return S_OK;
                    if (st->wanted && st->id.empty())
                        st->id = id;
                    else
                        keep->RemoveScriptToExecuteOnDocumentCreated(id);
                    return S_OK;
                })
                .Get());
    };
    EventRegistrationToken t;
    v->add_NavigationStarting(routed<ICoreWebView2NavigationStartingEventHandler>(
                                  [sync](ICoreWebView2 *view, auto *a) -> HRESULT {
                                      LPWSTR uri = nullptr;
                                      if (SUCCEEDED(a->get_Uri(&uri)) && uri)
                                          sync(view, clean(uri) == L"youtube.com");
                                      CoTaskMemFree(uri);
                                      return S_OK;
                                  })
                                  .Get(),
                              &t);
}

static void configureWebView(ICoreWebView2 *v, ICoreWebView2Controller *c, bool isPrimary, bool wantFavicon,
                             COREWEBVIEW2_COLOR bg) {
    if (!v || !c)
        return;
    applyLeanSettings(v);
    attachEarlyYouTube(v);
    EventRegistrationToken t;
    v->add_ContentLoading(routed<ICoreWebView2ContentLoadingEventHandler>([](auto *view, auto *) -> HRESULT {
        if (ui->settingsState.youtubeAds || ui->settingsState.twitchAds)
            applyVideoAds(view);
        if (ui->settingsState.youtubeLight)
            applyYouTubeLight(view);
        return S_OK;
    }).Get(), &t);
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

static void attachCosmeticOnComplete(ICoreWebView2 *v, U scrollY = 0) {
    EventRegistrationToken t;
    v->add_NavigationCompleted(
        routed<ICoreWebView2NavigationCompletedEventHandler>([scrollY](auto *s, auto *a) -> HRESULT {
            if (s != ui->splitWeb.Get() && s != ui->peekWeb.Get())
                return S_OK;
            BOOL ok = FALSE;
            a->get_IsSuccess(&ok);
            if (ok) {
                LPWSTR src = nullptr;
                if (SUCCEEDED(s->get_Source(&src)) && src) {
                    applyNightShadeOnNav(s, src);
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
static void attachAccelerators(ICoreWebView2Controller *c) {
    EventRegistrationToken t;
    c->add_AcceleratorKeyPressed(
        routed<ICoreWebView2AcceleratorKeyPressedEventHandler>([](auto *sender, auto *a) -> HRESULT {
            COREWEBVIEW2_KEY_EVENT_KIND kind;
            UINT k;
            a->get_KeyEventKind(&kind);
            a->get_VirtualKey(&k);
            bool down = kind == COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN || kind == COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN;
            const bool visible = sender == ui->controller.Get() || sender == ui->splitController.Get() ||
                                 sender == ui->peekController.Get();
            if (visible && down && (k == VK_ESCAPE ? closeTopOverlay() : runAccelerator(k)))
                a->put_Handled(TRUE);
            return S_OK;
        }).Get(),
        &t);
    // Clicking the page dismisses whatever popover is open above it.
    c->add_GotFocus(routed<ICoreWebView2FocusChangedEventHandler>([](auto *, auto *) -> HRESULT {
                        if (popoverOpen()) {
                            ui->shieldOpen = ui->downloadsOpen = false;
                            closeContextMenu();
                            redraw();
                        }
                        return S_OK;
                    }).Get(),
                    &t);
}

static void syncHistory() {
    BOOL b = FALSE, f = FALSE;
    ui->web->get_CanGoBack(&b);
    ui->web->get_CanGoForward(&f);
    if (b) // a new page follows the restored one, so nothing is ahead any more
        ui->pastForward.clear();
    ui->canBack = b || !ui->pastBack.empty();
    ui->canForward = f || !ui->pastForward.empty();
}

// dir: -1 back, 1 forward.
static void goHistory(int dir) {
    if (!ui->web)
        return;
    BOOL real = FALSE;
    if (dir < 0)
        ui->web->get_CanGoBack(&real);
    auto &from = dir < 0 ? ui->pastBack : ui->pastForward;
    auto &to = dir < 0 ? ui->pastForward : ui->pastBack;
    if (real || from.empty()) {
        ui->lastAppNavTick = GetTickCount64();
        dir < 0 ? ui->web->GoBack() : ui->web->GoForward();
        return;
    }
    // Both lists run in reading order, so the nearest page is last in one and first in the other.
    wstring url = dir < 0 ? from.back() : from.front(), here = sourceOf(ui->web.Get());
    from.erase(dir < 0 ? from.end() - 1 : from.begin());
    to.insert(dir < 0 ? to.begin() : to.end(), here);
    ui->web->ExecuteScript((L"location.replace('" + jsEscape(url) + L"')").c_str(), nullptr);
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
    v->ExecuteScript(ui->settingsState.glanceLinks ? L"window.__glLinks=true" : L"window.__glLinks=false", nullptr);
}
static bool glanceRequest(ICoreWebView2NewWindowRequestedEventArgs *a) {
    ComPtr<ICoreWebView2NewWindowRequestedEventArgs2> a2;
    LPWSTR name = nullptr;
    bool match = SUCCEEDED(a->QueryInterface(IID_PPV_ARGS(&a2))) &&
                 SUCCEEDED(a2->get_Name(&name)) && name && !wcscmp(name, L"gl_read_link");
    CoTaskMemFree(name);
    return match;
}

static void attachPrimaryHandlers(bool runConfig) {
    EventRegistrationToken t;
    const auto id = ui->epoch;
    if (runConfig)
        configureWebView(ui->web.Get(), ui->controller.Get(), true, true, {255, 28, 28, 36});
    attachFloat(ui->web.Get());
    if (!runConfig) {
        floatArm(ui->web.Get());
        ui->web->ExecuteScript(linkScript, nullptr);
        setLinkMode(ui->web.Get());
    }
    attachAudio(ui->web.Get(), id);
    attachMedia(ui->web.Get());
    syncMemoryTarget();
    applyZoomForActive(-1);
    attachAccelerators(ui->controller.Get());
    ui->web->add_NavigationStarting(
        routed<ICoreWebView2NavigationStartingEventHandler>([id](auto *sender, auto *a) -> HRESULT {
            LPWSTR uri = nullptr;
            a->get_Uri(&uri);
            BOOL isRedir = FALSE;
            a->get_IsRedirected(&isRedir);
            auto *k = keptBy(id);
            if ((id != ui->epoch && !k) || !uri || !allowed(uri))
                a->put_Cancel(TRUE);
            else if (id == ui->epoch && shouldBlockMainRedirect(sender, uri, isRedir)) {
                a->put_Cancel(TRUE);
                ++ui->blockedCount;
                if (ui->shieldOpen)
                    redraw();
            } else if (k)
                k->loading = true;
            else {
                if (ui->restoreReady) // the page is already going somewhere else
                    stopRestore();
                ui->loading = true;
                ui->failed = false;
                UINT64 h = fnv1a64(utf8(clean(uri)));
                if (h != ui->lastZoomHostHash) {
                    ui->lastZoomHostHash = h;
                    ui->currentZoomPct = zoomPctForHost(clean(uri));
                    if (ui->controller)
                        ui->controller->put_ZoomFactor(double(ui->currentZoomPct) / 100.0);
                }
                redraw();
            }
            CoTaskMemFree(uri);
            return S_OK;
        }).Get(),
        &t);
    ui->web->add_ContentLoading(routed<ICoreWebView2ContentLoadingEventHandler>([id](auto *v, auto *) -> HRESULT {
                                if (id == ui->epoch) {
                                    v->ExecuteScript(linkScript, nullptr);
                                    if (!ui->settingsState.glanceLinks)
                                        setLinkMode(v);
                                }
                                if (id == ui->epoch && ui->restoring && !ui->restoreReady) {
                                    ui->restoreReady = true;
                                    ui->restoreSince = GetTickCount64();
                                }
                                return S_OK;
                            }).Get(),
                            &t);
    ui->web->add_HistoryChanged(
        routed<ICoreWebView2HistoryChangedEventHandler>([id](auto *v, auto *) -> HRESULT {
            if (auto *k = keptBy(id))
                metadata(v, k->tab);
            if (id != ui->epoch)
                return S_OK;
            syncHistory();
            metadata(v, ui->owner);
            redraw();
            return S_OK;
        }).Get(),
        &t);
    ui->web->add_DocumentTitleChanged(
        routed<ICoreWebView2DocumentTitleChangedEventHandler>([id](auto *v, auto *) -> HRESULT {
            if (auto *k = keptBy(id))
                metadata(v, k->tab);
            else if (id == ui->epoch)
                metadata(v, ui->owner);
            return S_OK;
        }).Get(),
        &t);
    ui->web->add_NavigationCompleted(
        routed<ICoreWebView2NavigationCompletedEventHandler>([id](auto *v, auto *a) -> HRESULT {
            if (auto *k = keptBy(id))
                k->loading = false;
            if (id != ui->epoch)
                return S_OK;
            ui->loading = false;
            BOOL ok = FALSE;
            a->get_IsSuccess(&ok);
            if (ok) {
                LPWSTR src = nullptr;
                if (SUCCEEDED(v->get_Source(&src)) && src) {
                    applyNightShadeOnNav(v, src);
                    int zp = zoomPctForHost(clean(src));
                    if (zp != ui->currentZoomPct) {
                        ui->currentZoomPct = zp;
                        if (ui->controller)
                            ui->controller->put_ZoomFactor(double(zp) / 100.0);
                    }
                    CoTaskMemFree(src);
                }
            } else if (ui->restoring) {
                stopRestore();
            }

            metadata(v, ui->owner);
            if (ui->peekOpen && ui->previewData[0].empty())
                blurPage();
            if (ui->findOpen)
                runFind(true, true);
            redraw();
            return S_OK;
        }).Get(),
        &t);
    ui->web->add_NewWindowRequested(
        routed<ICoreWebView2NewWindowRequestedEventHandler>([id](auto *sender, auto *a) -> HRESULT {
            a->put_Handled(TRUE);
            LPWSTR uri = nullptr;
            BOOL gesture = FALSE;
            a->get_IsUserInitiated(&gesture);
            a->get_Uri(&uri);
            if (id == ui->epoch && gesture && uri && allowed(uri)) {
                if (ui->settingsState.blockRedirects && adblockOn() && !sourceAllowlisted(sender) &&
                    !isAllowlisted(clean(uri)) && blockedRedirectHost(uri)) {
                    ++ui->blockedCount;
                    if (ui->shieldOpen)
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
    ui->web->add_ProcessFailed(
        routed<ICoreWebView2ProcessFailedEventHandler>([id](auto *, auto *a) -> HRESULT {
            COREWEBVIEW2_PROCESS_FAILED_KIND k;
            a->get_ProcessFailedKind(&k);
            if (k != COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED &&
                k != COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED)
                return S_OK;
            if (auto *asleep = keptBy(id))
                asleep->dead = true;
            else if (id == ui->epoch)
                report(L"Web process stopped");
            return S_OK;
        }).Get(),
        &t);
}

static void releaseSplitView() {
    resetController(ui->splitEpoch, ui->creatingSplit, ui->splitController, ui->splitWeb, ui->splitPanel);
}

static void targetSplitView() {
    if (!splitActive() || !env || !ui->splitPanel || ui->creatingSplit || ui->splitController)
        return;
    for (size_t i = ui->kept.size(); i-- > 0;)
        if (ui->kept[i].tab == ui->splitTabId)
            closeKept(i);
    ui->creatingSplit = true;
    U curSplitId = ui->splitTabId, y = ui->splitScrollY;
    wstring target = ui->splitUrl;
    auto hr = env->CreateCoreWebView2Controller(
        ui->splitPanel, routed<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [curSplitId, target, y](HRESULT hr, ICoreWebView2Controller *c) -> HRESULT {
                            ui->creatingSplit = false;
                            if (FAILED(hr) || !c)
                                return S_OK;
                            if (!splitActive() || ui->splitTabId != curSplitId || !ui->owner) {
                                c->Close();
                                return S_OK;
                            }
                            ui->splitController = c;
                            ui->splitController->get_CoreWebView2(&ui->splitWeb);
                            configureWebView(ui->splitWeb.Get(), ui->splitController.Get(), false, true, {255, 28, 28, 36});
                            ++ui->splitEpoch;
                            attachCosmeticOnComplete(ui->splitWeb.Get(), y);
                            attachAccelerators(ui->splitController.Get());
                            updateView();
                            ui->splitWeb->Navigate(target.c_str());
                            return S_OK;
                        })
                        .Get());
    if (FAILED(hr))
        ui->creatingSplit = false;
}

static void dropPreviews();
static void savePeek(const wstring &url) {
    if (!ui->peekOwner)
        return;
    for (auto &tab : ui->tabs)
        if (tab.id == ui->peekOwner) {
            if (tab.glance == url)
                return;
            tab.glance = url;
        }
    enqueue(Event(51, ui->peekOwner, url));
}
static void releasePeek() {
    if (ui->peekOpen && !ui->mode) {
        ++ui->blurToken;
        ui->pendingCaptures = 0;
        KillTimer(ui->win, TIMER_BLUR);
        dropPreviews();
    }
    ui->peekOpen = false;
    ui->peekOwner = 0;
    resetController(ui->peekEpoch, ui->creatingPeek, ui->peekController, ui->peekWeb, ui->peekPanel);
    if (!ui->mode)
        resetModalShadow();
    ui->peekUrl.clear();
}
static void closePeek() {
    savePeek(L"");
    releasePeek();
    updateView();
    restoreFocus();
    redraw();
}

static void expandPeekToTab() {
    wstring u = ui->peekUrl;
    if (u.empty()) {
        closePeek();
        return;
    }
    if (ui->peekController && ui->peekWeb && ui->panel) {
        // Move the live Glance page into the main panel, so it keeps its state.
        ++ui->peekEpoch;
        ui->creatingPeek = false;
        ui->peekOpen = false;
        savePeek(L"");
        ui->peekOwner = 0;
        ui->adoptNextRender = true; // gl_render() takes it once the page behind has been put away
        ui->adoptHost = clean(u);
        ui->peekUrl.clear();

        enqueue(Event(10, 0, u));
        return;
    }
    closePeek();
    enqueue(Event(10, 0, u));
}

static void openPeek(const wstring &url) {
    if (!ui->owner || !allowed(url) || !env || !ui->peekPanel || settingsTabActive())
        return;
    releasePeek();
    ui->peekOpen = true;
    ui->peekOwner = ui->owner;
    ui->peekSpace = ui->space;
    ui->peekUrl = url;
    if (!ui->loading)
        blurPage();
    savePeek(url);
    layoutPanelOnly();
    ui->creatingPeek = true;
    U id = ++ui->peekEpoch;
    auto hr = env->CreateCoreWebView2Controller(
        ui->peekPanel, routed<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                       [id, url](HRESULT hr, ICoreWebView2Controller *c) -> HRESULT {
                           if (id == ui->peekEpoch)
                               ui->creatingPeek = false;
                           if (FAILED(hr) || !c) {
                               if (id == ui->peekEpoch)
                                   closePeek();
                               return S_OK;
                           }
                           if (id != ui->peekEpoch) {
                               c->Close();
                               return S_OK;
                           }
                           ui->peekController = c;
                           ui->peekController->get_CoreWebView2(&ui->peekWeb);
                           configureWebView(ui->peekWeb.Get(), ui->peekController.Get(), false, false, {255, 24, 24, 32});
                           attachCosmeticOnComplete(ui->peekWeb.Get());
                           attachAccelerators(ui->peekController.Get());
                           EventRegistrationToken t;
                           ui->peekWeb->add_HistoryChanged(
                               routed<ICoreWebView2HistoryChangedEventHandler>(
                                   [id](auto *v, auto *) -> HRESULT {
                                       if (id != ui->peekEpoch)
                                           return S_OK;
                                       auto src = sourceOf(v);
                                       if (allowed(src) && src != ui->peekUrl) {
                                           ui->peekUrl = src;
                                           savePeek(src);
                                           redraw();
                                       }
                                       return S_OK;
                                   }).Get(), &t);
                           ui->peekWeb->add_NewWindowRequested(
                               routed<ICoreWebView2NewWindowRequestedEventHandler>(
                                   [id](auto *v, auto *args) -> HRESULT {
                                       if (id != ui->peekEpoch)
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
                           if (ui->peekOpen)
                               restoreFocus();
                           ui->peekWeb->Navigate(url.c_str());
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
    if (ui->adoptNextRender || !ui->owner || !current() || ui->tabs[ui->selected].id != ui->owner)
        return;
    const auto &saved = ui->tabs[ui->selected].glance;
    if (ui->peekOwner == ui->owner && !saved.empty()) {
        ui->peekOpen = true;
        if (!ui->loading)
            blurPage();
        ComPtr<ICoreWebView2_3> v3;
        if (ui->peekWeb && SUCCEEDED(ui->peekWeb.As(&v3)))
            v3->Resume();
        layoutPanelOnly();
        updateView();
    } else if (allowed(saved) && !settingsTabActive())
        openPeek(saved);
}
static void parkPeek(U next) {
    if (ui->adoptNextRender || !ui->peekOwner)
        return;
    bool removed = ui->ownerSpace == ui->space && std::none_of(ui->tabs.begin(), ui->tabs.end(),
        [](const Page &p) { return p.id == ui->peekOwner; });
    if (!next || (removed && ui->peekOwner == ui->owner)) {
        releasePeek();
    } else if (ui->peekOpen && ui->peekOwner != next) {
        ui->peekOpen = false;
        updateView();
        ComPtr<ICoreWebView2_3> v3;
        if (ui->peekWeb && SUCCEEDED(ui->peekWeb.As(&v3)))
            v3->TrySuspend(routed<ICoreWebView2TrySuspendCompletedHandler>(
                [](HRESULT, BOOL) -> HRESULT { return S_OK; }).Get());
    }
}

// Native find: Chromium paints readable highlights on any page and keeps the count.

static void stopFind() {
    if (ui->finder)
        ui->finder->Stop();
    ui->finder.Reset();
    ui->findLastQuery.clear();
    ui->findMatchCur = ui->findMatchTotal = 0;
}
static HRESULT findCountChanged(ICoreWebView2Find *f, IUnknown *) {
    if (f == ui->finder.Get()) {
        INT32 at = 0, total = 0;
        f->get_ActiveMatchIndex(&at);
        f->get_MatchCount(&total);
        ui->findMatchTotal = std::max<INT32>(0, total);
        ui->findMatchCur = ui->findMatchTotal ? std::clamp<INT32>(at, 0, total) : 0;
        redraw();
    }
    return S_OK;
}
static void runFind(bool forward, bool reset) {
    wstring q = fieldText(ui->findEdit);
    ComPtr<ICoreWebView2_28> v28;
    ComPtr<ICoreWebView2Environment15> env15;
    if (q.empty() || !ui->web || FAILED(ui->web.As(&v28)) || FAILED(env.As(&env15))) {
        stopFind();
        redraw();
        return;
    }
    if (!reset && ui->finder && q == ui->findLastQuery) {
        if (forward)
            ui->finder->FindNext();
        else
            ui->finder->FindPrevious();
        return;
    }
    if (ui->finder)
        ui->finder->Stop();
    else if (SUCCEEDED(v28->get_Find(&ui->finder)) && ui->finder) {
        EventRegistrationToken t;
        ui->finder->add_ActiveMatchIndexChanged(
            routed<ICoreWebView2FindActiveMatchIndexChangedEventHandler>(findCountChanged).Get(), &t);
        ui->finder->add_MatchCountChanged(routed<ICoreWebView2FindMatchCountChangedEventHandler>(findCountChanged).Get(),
                                      &t);
    }
    ComPtr<ICoreWebView2FindOptions> options;
    if (!ui->finder || FAILED(env15->CreateFindOptions(&options)))
        return;
    ui->findLastQuery = q;
    options->put_FindTerm(q.c_str());
    options->put_ShouldHighlightAllMatches(TRUE);
    options->put_SuppressDefaultFindDialog(TRUE);
    ui->finder->Start(options.Get(), nullptr);
}

static void updateView() {
    // Keep the live page on screen until its blurred stand-in is ready.
    if (ui->pendingCaptures && ui->mode && !IsIconic(ui->win))
        return;
    bool hideForOverlay = ui->mode || ui->modalClosing || (ui->peekOpen && !ui->previewData[0].empty()) || settingsTabActive() || ui->failed || !ui->owner || ui->paused || IsIconic(ui->win);
    bool show = ui->controller && !hideForOverlay && !ui->covering;
    if (show) {
        ui->wallData.reset();
        ui->gpu.releaseWall();
    }
    auto syncPane = [hideForOverlay](ICoreWebView2Controller *c, HWND h, bool visible) {
        if (c)
            c->put_IsVisible(visible || (c == ui->controller.Get() && ui->covering && !hideForOverlay));
        if (h)
            ShowWindow(h, visible ? SW_SHOWNOACTIVATE : SW_HIDE);
        if (visible && c && h) {
            RECT r{}, cur{};
            GetClientRect(h, &r);
            if (FAILED(c->get_Bounds(&cur)) || !EqualRect(&r, &cur))
                c->put_Bounds(r);
        }
    };
    syncPane(ui->controller.Get(), ui->panel, show);
    if (ui->covering && ui->controller && !hideForOverlay) {
        // Lay out at the final viewport before restoring scroll, not at the
        // controller's initial size followed by a resize on reveal.
        RECT bounds{};
        GetClientRect(ui->panel, &bounds);
        ui->controller->put_Bounds(bounds);
    }
    syncPane(ui->splitController.Get(), ui->splitPanel, ui->splitController && splitActive() && !hideForOverlay);
    syncPane(ui->peekController.Get(), ui->peekPanel, ui->peekController && ui->peekOpen && !ui->mode && !ui->modalClosing && !IsIconic(ui->win));
}

static void dropPreviews() {
    for (auto &d : ui->previewData)
        d.reset();
    ui->previewDirty = true;
    ui->gpu.releasePreview();
}

static void releaseView() {
    ++ui->menuCapture;
    ui->menuBackground.Reset();
    ui->epoch = ++lastEpoch;
    stopRestore();
    ui->pastBack.clear();
    ui->pastForward.clear();
    ui->pendingCaptures = 0;
    ++ui->blurToken;
    if (ui->controller && ui->floater.tab == ui->owner)
        floatDrop(); // the page is closing; a tab only being put away has already handed its view over
    ui->finder.Reset();
    ui->isViewSuspended = false;
    if (ui->controller)
        ui->controller->Close();
    ui->web.Reset();
    ui->controller.Reset();
    ui->canBack = ui->canForward = ui->loading = ui->failed = false;
    ui->audioPlaying = ui->audioMuted = ui->videoPlaying = false;
    ui->lastZoomHostHash = 0;
    dropPreviews();
    if (ui->panel)
        ShowWindow(ui->panel, SW_HIDE);
}

// Puts the live page to sleep, or closes it when nobody can come back to it.
static void leaveView(bool transfer = false) {
    const bool listed = ui->ownerSpace != ui->space || std::any_of(ui->tabs.begin(), ui->tabs.end(), [](const Page &t) { return t.id == ui->owner; });
    if (!ui->web || !ui->controller || ui->failed || !listed) {
        if (!listed)
            forgetTab(ui->owner);
        releaseView();
        return;
    }
    stopFind();
    const bool described = !ui->leftState.empty();
    if (!transfer)
        rememberPage();
    KeptView k;
    k.controller = std::move(ui->controller);
    k.web = std::move(ui->web);
    k.pane = ui->panel;
    k.view = ui->epoch;
    k.tab = ui->owner;
    k.space = ui->ownerSpace;
    k.hold = described ? ui->leftHold : HOLD_NONE;
    k.quiet = GetTickCount64();
    k.loading = ui->loading;
    k.playing = ui->audioPlaying;
    k.muted = ui->audioMuted;
    k.videoPlaying = ui->videoPlaying;
    k.back = ui->pastBack;
    k.forward = ui->pastForward;
    releaseView(); // the page is no longer in reach, so this only clears what the window knew about it
    ui->panel = ui->sparePane ? std::exchange(ui->sparePane, nullptr) : makePane();
    ui->panelState = {};
    ui->kept.push_back(std::move(k));
    if (transfer)
        return;
    if (ui->kept.back().tab == ui->floater.tab)
        floatOut(ui->kept.back());
    else if (described && !ui->loading)
        shootKept(ui->kept.back());
    else
        ui->kept.back().controller->put_IsVisible(FALSE);
    SetTimer(ui->win, TIMER_KEEP, 1500, nullptr);
}

// Brings back a tab that was asleep, exactly as it was left.
static bool wakeView(U tab) {
    auto *found = keptTab(tab);
    if (!found || found->dead)
        return false;
    auto k = std::move(*found);
    ui->kept.erase(ui->kept.begin() + (found - ui->kept.data()));
    freePane(std::exchange(ui->panel, k.pane));
    ui->panelState = {};
    ui->controller = std::move(k.controller);
    ui->web = std::move(k.web);
    ui->epoch = k.view;
    ui->owner = tab;
    ui->ownerSpace = ui->space;
    ui->loading = k.loading;
    ui->failed = false;
    ui->audioPlaying = k.playing;
    ui->audioMuted = k.muted;
    ui->videoPlaying = k.videoPlaying;
    ui->pastBack = std::move(k.back);
    ui->pastForward = std::move(k.forward);
    syncMemoryTarget();
    syncHistory();
    applyZoomForActive(-1);
    setLinkMode(ui->web.Get());
    if (ui->floater.tab == tab)
        floatIn();
    applyYouTubeLight(ui->web.Get());
    applyVideoAds(ui->web.Get());
    applyNightShade(ui->web.Get(), sourceOf(ui->web.Get()));
    layoutPanelOnly();
    updateView();
    ui->controller->NotifyParentWindowPositionChanged();
    metadata(ui->web.Get(), ui->owner);
    if (ui->findOpen)
        runFind(true, true);
    restoreFocus();
    redraw();
    return true;
}

static void targetView() {
    if (!ui->owner || ui->creating || ui->initializing || ui->controller)
        return;
    if (!env) {
        ui->initializing = true;
        auto options = Make<CoreWebView2EnvironmentOptions>();
        if (options) {
            // Keep default V8 pipeline (Sparkplug/Maglev/TurboFan) & HW GPU raster ON.
            wstring args =
                L"--disable-gpu-rasterization --enable-zero-copy --ignore-gpu-blocklist "
                L"--use-angle=d3d11 "
                L"--disable-background-networking --disable-default-apps --disable-component-update "
                L"--disk-cache-size=67108864 --media-cache-size=33554432 "
                L"--disable-features=Translate,msWebOOUI,msPdfOOUI,CalculateNativeWinOcclusion,"
                L"BackForwardCache,SpareRendererForSitePerProcess,MediaRouter,OptimizationHints,"
                L"AutofillServerCommunication,msEdgeShopping,msEdgeSidebar,msEdgeWallet,msEdgeCollections";
            // Avoid RGB fringes on small glyphs without changing page scale or layout.
            if (!runtimeSubpixel)
                args += L" --disable-lcd-text";
            if (runtimeExtremeRamSaver)
                args += L" --js-flags=--optimize-for-size";
            if (runtimeDisableSiteIsolation)
                args += L" --disable-site-isolation-trials";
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
            routed<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
                [](HRESULT hr, ICoreWebView2Environment *e) -> HRESULT {
                    ui->initializing = false;
                    if (FAILED(hr) || !e)
                        report(L"WebView2 runtime unavailable");
                    else if (ui->owner && !settingsTabActive()) {
                        env = e;
                        targetView();
                        targetSplitView();
                    }
                    return S_OK;
                })
                .Get());
        if (FAILED(hr)) {
            ui->initializing = false;
            report(L"Unable to start WebView2");
        }
        return;
    }
    ui->creating = true;
    auto hr = env->CreateCoreWebView2Controller(
        ui->panel, routed<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                   [](HRESULT hr, ICoreWebView2Controller *c) -> HRESULT {
                       ui->creating = false;
                       if (FAILED(hr) || !c) {
                           report(L"Unable to create WebView2");
                           return S_OK;
                       }
                       if (!ui->owner || ui->controller || settingsTabActive()) { // the user has moved on
                           c->Close();
                           if (!ui->owner && windows.size() == 1)
                               env.Reset();
                           return S_OK;
                       }
                       ui->controller = c;
                       {
                           ComPtr<ICoreWebView2Controller2> c2;
                           if (SUCCEEDED(ui->controller.As(&c2))) {
                               COREWEBVIEW2_COLOR darkBg{255, 17, 17, 22};
                               c2->put_DefaultBackgroundColor(darkBg);
                           }
                       }
                       ui->controller->get_CoreWebView2(&ui->web);
                       layoutPanelOnly();
                       attachPrimaryHandlers(true);
                       updateView();
                       syncPeek();
                       ui->lastAppNavTick = GetTickCount64();
                       if (FAILED(ui->web->Navigate(ui->address.c_str())))
                           report(L"Invalid address");
                       restoreFocus();
                       targetSplitView();
                       return S_OK;
                   })
                   .Get());
    if (FAILED(hr)) {
        ui->creating = false;
        report(L"Unable to open WebView2");
    }
}

namespace live { static void transfer(U tab); }

extern "C" void gl_render(U id, Bytes u, size_t n, U y) {
    closeContextMenu();
    if (U wanted = std::exchange(ui->floater.select, 0); wanted && wanted != id)
        floatSelect(wanted);
    parkPeek(id);
    ui->address = wide(u, n);
    auto syncSplit = []() {
        if (splitActive())
            targetSplitView();
        else
            releaseSplitView();
    };
    if (isSettingsUrl(ui->address)) {
        ui->adoptNextRender = false;
        leaveView();
        ui->owner = id;
        ui->ownerSpace = ui->space;
        ui->loading = false;
        ui->failed = false;
        updateView();
        redraw();
        return;
    }
    if (ui->adoptNextRender && ui->peekController && ui->peekWeb && clean(ui->address) == ui->adoptHost) {
        ui->adoptNextRender = false;
        ui->adoptHost.clear();
        leaveView();
        ui->controller = std::move(ui->peekController);
        ui->web = std::move(ui->peekWeb);
        ShowWindow(ui->peekPanel, SW_HIDE);
        ui->controller->put_ParentWindow(ui->panel);
        ComPtr<ICoreWebView2Controller2> c2;
        if (SUCCEEDED(ui->controller.As(&c2)))
            c2->put_DefaultBackgroundColor({255, 28, 28, 36});
        attachFavicon(ui->web.Get());
        ui->owner = id;
        ui->ownerSpace = ui->space;
        attachPrimaryHandlers(false);
        syncHistory();
        layoutPanelOnly();
        updateView();
        syncSplit();
        metadata(ui->web.Get(), ui->owner);
        restoreFocus();
        redraw();
        return;
    }
    ui->adoptNextRender = false;
    if (ui->owner == id && ui->web && !ui->failed) {
        stopRestore();
        ui->lastAppNavTick = GetTickCount64();
        ui->web->Navigate(ui->address.c_str());
        syncSplit();
        return;
    }
    if (id && id != ui->owner) {
        leaveView();
    } else {
        if (!ui->failed)
            rememberPage();
        releaseView();
    }
    live::transfer(id);
    if (id && wakeView(id)) {
        syncPeek();
        restoreFocus();
        syncSplit();
        return;
    }
    ui->owner = id;
    ui->ownerSpace = ui->space;
    if (ui->owner) {
        ui->loading = true;
        beginRestore(id, ui->address, y);
        targetView();
        syncSplit();
    } else if (!ui->creating && !ui->taken) {
        closeAllKept();
        releaseSplitView();
        releasePeek();
        if (windows.size() == 1)
            env.Reset();
        releaseDrawCache();
        ui->gpu.trim();
        trimWorkingSet();
    }
    redraw();
}

static void endBlurCapture() {
    ui->pendingCaptures = 0;
    KillTimer(ui->win, TIMER_BLUR);
    updateView();
    kickAnim(); // the opening animation waits for this
    redraw();
}

static void capturePreview(ICoreWebView2 *v, int slot) {
    ComPtr<IStream> stream;
    if (!v || FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)))
        return;
    auto hr = v->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_JPEG, stream.Get(),
                                routed<ICoreWebView2CapturePreviewCompletedHandler>(
                                    [stream, slot, id = ui->blurToken](HRESULT hr) -> HRESULT {
                                        if (id != ui->blurToken || (!ui->mode && !ui->peekOpen))
                                            return S_OK;
                                        auto &d = ui->previewData[slot];
                                        if (SUCCEEDED(hr) && decodeStreamPBGRA(ui->gpu.wicFactory(), stream.Get(), ui->peekOpen ? 960 : 48, ui->peekOpen ? 640 : 32,
                                                                               true, d.w, d.h, d.pixels))
                                            ui->previewDirty = true;
                                        if (ui->pendingCaptures && --ui->pendingCaptures == 0)
                                            endBlurCapture();
                                        else
                                            redraw();
                                        return S_OK;
                                    })
                                    .Get());
    if (SUCCEEDED(hr))
        ++ui->pendingCaptures;
}

static void blurPage() {
    if (!ui->web || ui->failed || !IsWindowVisible(ui->panel))
        return;
    ++ui->blurToken;
    ui->pendingCaptures = 0;
    capturePreview(ui->web.Get(), 0);
    if (splitActive())
        capturePreview(ui->splitWeb.Get(), 1);
    if (ui->pendingCaptures)
        SetTimer(ui->win, TIMER_BLUR, 140, nullptr);
}
