#pragma once
// Tabs that feel as if they never closed. The page just left stays asleep for a while and comes back untouched.
// Older ones are closed for good, but leave behind what is needed to open them again as they were: a picture to
// show meanwhile, scroll, typed text, the minute of the video and the back/forward list. All of it lives in memory.
#include "drawing.hpp"

constexpr int KEEP_MOST = 3;                      // counting those with unfinished work
constexpr ULONGLONG KEEP_MS = 5 * 60 * 1000;      // how long an ordinary page stays asleep
constexpr ULONGLONG KEEP_BUSY_MS = 30 * 60 * 1000; // the same for one with unfinished work
constexpr ULONGLONG SETTLE_MS = 3000;             // time to finish what it was doing before sleeping
constexpr ULONGLONG COVER_MS = 2500;              // the picture never hides the page for longer
constexpr size_t SHOT_BYTES = 12 << 20;           // shared budget for lossless page snapshots
constexpr size_t HISTORY_MOST = 20;

enum Hold { HOLD_NONE = 0, HOLD_WRITING, HOLD_FILES }; // text being written; files chosen, perhaps uploading

struct KeptView {
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> web;
    HWND pane = nullptr;
    U view = 0, tab = 0; // epoch of its handlers, and the tab it belongs to
    int space = 0, hold = HOLD_NONE;
    ULONGLONG quiet = 0, nextTry = 0; // last time it was left or heard; when to try to sleep
    bool loading = false, suspended = false, playing = false, muted = false, dead = false;
    bool shot = false, shooting = false;
    vector<wstring> back, forward;
    bool audible() const { return playing && !muted; }
};
struct PageMemory {
    U tab = 0;
    int space = 0;
    wstring url, state; // state is a JavaScript literal, see kStateScript
    ComPtr<IStream> shot;
    size_t shotBytes = 0;
    vector<wstring> back, forward;
};
static vector<KeptView> kept;       // oldest first
static vector<PageMemory> memories; // oldest first
static HWND sparePane = nullptr;
static U lastEpoch = 0;
static int ownerSpace = 0;
static vector<wstring> pastBack, pastForward; // history the live page had before it was closed

// What captureState() last read from the live page.
static wstring leftState;
static int leftHold = HOLD_NONE;

// The page being opened again.
static wstring restoreState;
static bool restoring = false, restoreReady = false;
static ULONGLONG restoreSince = 0;
static bool restoreInFlight = false;
static U restoreGeneration = 0;

// Returns [scrollY, hold, state]. Passwords, card numbers and one-time codes are never read.
static constexpr const wchar_t *kStateScript = LR"JS((()=>{
const d=document,r={y:Math.max(0,Math.round(scrollY)),x:Math.round(scrollX),f:[]};let hold=0;
try{
d.querySelectorAll('input,textarea,select').forEach((e,i)=>{
if(e.type=='file'){if(e.files.length)hold=2;return}
if(r.f.length>=60||/^(password|hidden|submit|button|image|reset)$/.test(e.type)||/cc-|one-time|password/.test(e.autocomplete))return;
const c=e.type=='checkbox'||e.type=='radio',v=c?e.checked:e.value;
if(e.tagName=='SELECT'?e.selectedIndex>0:v!==(c?e.defaultChecked:e.defaultValue)&&(c||v.length<20000))r.f.push([i,e.name||e.id,v])});
const a=d.activeElement;
if(!hold&&a&&(a.isContentEditable?a.innerText.trim():/^(TEXTAREA|INPUT)$/.test(a.tagName)&&a.value!==a.defaultValue&&
/^(text|textarea|email|url|tel|number)$/.test(a.type)&&!/search|combobox/.test(a.getAttribute('role')||'')&&!a.closest('[role=search]')))hold=1;
let v=null,s=0;
for(const e of d.querySelectorAll('video')){const b=e.clientWidth*e.clientHeight;if(b>s){s=b;v=e}}
if(v&&v.currentTime>1&&isFinite(v.duration))r.v=[v.currentTime,v.duration,v.paused];
let e=d.elementFromPoint(innerWidth/2,innerHeight/2);
while(e&&e!==d.body&&e!==d.documentElement&&!(e.scrollTop>0))e=e.parentElement;
if(e&&e.scrollTop>0&&e!==d.body&&e!==d.documentElement){const p=[],t=Math.round(e.scrollTop);
for(;e&&e!==d.documentElement;e=e.parentElement)p.unshift(':nth-child('+([...e.parentElement.children].indexOf(e)+1)+')');
r.s=[':root>'+p.join('>'),t]}
}catch(_){}
return[r.y,hold,r]})())JS";

// Runs repeatedly while a page opens again. Returns 1 when it looks like the picture, plus 2 when nothing is left to
// do. Whatever the user touches is theirs from then on.
static constexpr const wchar_t *kRestoreScript = LR"JS((S=>{
const d=document,w=window;let g=w.__glBack;
if(!g){g=w.__glBack={t:Date.now(),user:0};
for(const k of['wheel','mousedown','keydown','touchstart'])addEventListener(k,()=>g.user=1,{capture:true,passive:true,once:true})}
if(d.readyState=='loading')return 0;
const full=d.readyState=='complete',late=Date.now()-g.t;
if(!g.user&&!g.revealed){
 if(S.y && Math.abs(scrollY-S.y)>1)scrollTo({left:S.x||0,top:S.y,behavior:'instant'});
 if(S.s){const e=d.querySelector(S.s[0]);if(e&&Math.abs(e.scrollTop-S.s[1])>1)e.scrollTo({top:S.s[1],behavior:'instant'})}
}
if(S.f&&S.f.length&&!g.f&&full){g.f=1;const l=d.querySelectorAll('input,textarea,select');
for(const[i,n,v]of S.f){const e=l[i];if(!e||(e.name||e.id)!==n||e.type=='password'||e.type=='file')continue;
const p=typeof v=='boolean'?'checked':'value';if(e[p]===v)continue;
Object.getOwnPropertyDescriptor(Object.getPrototypeOf(e),p).set.call(e,v);
for(const k of['input','change'])e.dispatchEvent(new Event(k,{bubbles:true}))}}
if(S.v){const[t,D,stop]=S.v;
for(const v of d.querySelectorAll('video')){
if(!v.__glBack){v.__glBack=1;const go=()=>{if(!g.v&&Math.abs(v.duration-D)<1.5){g.v=1;if(v.currentTime<t)v.currentTime=t}};
for(const k of['loadedmetadata','durationchange','playing'])v.addEventListener(k,go);go()}
if(stop&&!g.user&&!v.paused)v.pause()}}
const inner=S.s&&d.querySelector(S.s[0]);
const there=(!S.y||Math.abs(scrollY-S.y)<=1)&&(!S.s||(inner&&Math.abs(inner.scrollTop-S.s[1])<=1));
const signature=[innerWidth,innerHeight,d.documentElement.scrollHeight,scrollY,inner?.scrollTop].join('/');
if(!g.revealed){
 const ready=there&&(full||late>1000)&&(!d.fonts||d.fonts.status==='loaded')&&(!S.v||[...d.querySelectorAll('video')].every(v=>!v.seeking));
 if(!ready||signature!==g.last){g.stable=0;g.last=signature}
 else if(++g.stable>=2)g.revealed=1;
}
return(g.user||g.revealed?1:0)+(full&&(g.revealed||g.user||late>4000)&&(!S.v||late>8000)?2:0)})(
)JS";

static KeptView *keptBy(U view) {
    for (auto &k : kept)
        if (k.view == view)
            return &k;
    return nullptr;
}
static KeptView *keptTab(U tab) {
    for (auto &k : kept)
        if (k.tab == tab)
            return &k;
    return nullptr;
}
static PageMemory *memoryOf(U tab) {
    for (auto &m : memories)
        if (m.tab == tab)
            return &m;
    return nullptr;
}
template <typename F> static void dropMemories(F which) {
    memories.erase(std::remove_if(memories.begin(), memories.end(), which), memories.end());
}
static void forgetTab(U tab) {
    dropMemories([&](const PageMemory &m) { return m.tab == tab; });
}

struct TabAudio {
    bool playing = false, muted = false;
    explicit operator bool() const { return playing || muted; }
};
static TabAudio tabAudio(int i) {
    if (i < 0 || i >= int(tabs.size()))
        return {};
    if (i == selected)
        return {audioPlaying, audioMuted};
    auto *k = keptTab(tabs[i].id);
    return k ? TabAudio{k->playing, k->muted} : TabAudio{};
}

// Something here would be missed if the window were put to sleep.
static bool pagesBusy() {
    if (audioPlaying && !audioMuted)
        return true;
    return std::any_of(kept.begin(), kept.end(),
                       [](const KeptView &k) { return k.audible() || (k.hold == HOLD_FILES && !k.dead); });
}

static HWND makePane() {
    return CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 0, 0, win, nullptr,
                           GetModuleHandleW(nullptr), nullptr);
}
static void freePane(HWND pane) {
    if (!pane)
        return;
    ShowWindow(pane, SW_HIDE);
    if (sparePane)
        DestroyWindow(pane);
    else
        sparePane = pane;
}

static void closeKept(size_t i) {
    auto k = std::move(kept[i]);
    kept.erase(kept.begin() + ptrdiff_t(i));
    k.controller->Close();
    freePane(k.pane);
}
static void closeAllKept() {
    while (!kept.empty())
        closeKept(kept.size() - 1);
    KillTimer(win, TIMER_KEEP);
}

// Tabs of this space that are gone take everything they left with them.
static void pruneKept() {
    static size_t spaceCount = 0;
    if (spaces.size() < spaceCount) { // spaces were renumbered
        closeAllKept();
        memories.clear();
    }
    spaceCount = spaces.size();
    auto gone = [](U tab, int in) {
        return in == space && std::none_of(tabs.begin(), tabs.end(), [&](const Page &t) { return t.id == tab; });
    };
    for (size_t i = kept.size(); i-- > 0;)
        if (gone(kept[i].tab, kept[i].space))
            closeKept(i);
    dropMemories([&](const PageMemory &m) { return gone(m.tab, m.space); });
}

static void trimMemories() {
    size_t bytes = 0;
    for (size_t i = memories.size(); i-- > 0;) {
        if (memories[i].shotBytes <= SHOT_BYTES - bytes) {
            bytes += memories[i].shotBytes;
        } else {
            memories[i].shot.Reset();
            memories[i].shotBytes = 0;
        }
    }
    if (memories.size() > 40)
        memories.erase(memories.begin());
}

// Takes the picture of a page whose pane may be hidden already; `done` always runs, unless this returns false.
template <typename F> static bool takeShot(ICoreWebView2 *v, ICoreWebView2Controller *c, U tab, F done) {
    ComPtr<IStream> stream;
    if (!v || !memoryOf(tab) || FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)))
        return false;
    c->put_IsVisible(TRUE);
    return SUCCEEDED(v->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG, stream.Get(),
                                       Callback<ICoreWebView2CapturePreviewCompletedHandler>(
                                           [stream, tab, done](HRESULT hr) -> HRESULT {
                                               STATSTG info{};
                                               auto *m = memoryOf(tab);
                                               if (m && SUCCEEDED(hr) && SUCCEEDED(stream->Stat(&info, STATFLAG_NONAME)) &&
                                                   info.cbSize.QuadPart) {
                                                   m->shot = stream;
                                                   m->shotBytes = size_t(info.cbSize.QuadPart);
                                                   trimMemories();
                                               }
                                               done();
                                               return S_OK;
                                           })
                                           .Get()));
}

static void shootKept(KeptView &k) {
    k.shot = true;
    k.shooting = takeShot(k.web.Get(), k.controller.Get(), k.tab, [view = k.view] {
        if (auto *k = keptBy(view)) {
            k->shooting = false;
            k->controller->put_IsVisible(FALSE);
        }
    });
    if (!k.shooting)
        k.controller->put_IsVisible(FALSE);
}

// A sleeping page touches nothing, so Windows can have its memory back until it wakes.
static void trimProcessOf(ICoreWebView2 *v) {
    ComPtr<ICoreWebView2_20> v20;
    ComPtr<ICoreWebView2Environment13> env13;
    UINT32 frame = 0;
    if (!env || FAILED(v->QueryInterface(IID_PPV_ARGS(&v20))) || FAILED(v20->get_FrameId(&frame)) || FAILED(env.As(&env13)))
        return;
    env13->GetProcessExtendedInfos(
        Callback<ICoreWebView2GetProcessExtendedInfosCompletedHandler>(
            [frame](HRESULT hr, ICoreWebView2ProcessExtendedInfoCollection *all) -> HRESULT {
                UINT32 n = 0;
                if (FAILED(hr) || !all)
                    return S_OK;
                all->get_Count(&n);
                for (UINT32 i = 0; i < n; i++) {
                    ComPtr<ICoreWebView2ProcessExtendedInfo> info;
                    ComPtr<ICoreWebView2ProcessInfo> process;
                    ComPtr<ICoreWebView2FrameInfoCollection> frames;
                    ComPtr<ICoreWebView2FrameInfoCollectionIterator> at;
                    BOOL more = FALSE;
                    bool ours = false, others = false; // same-site tabs may share a process
                    if (FAILED(all->GetValueAtIndex(i, &info)) || FAILED(info->get_AssociatedFrameInfos(&frames)) ||
                        FAILED(frames->GetIterator(&at)))
                        continue;
                    while (SUCCEEDED(at->get_HasCurrent(&more)) && more) {
                        ComPtr<ICoreWebView2FrameInfo> f;
                        ComPtr<ICoreWebView2FrameInfo2> f2;
                        COREWEBVIEW2_FRAME_KIND kind{};
                        UINT32 id = 0;
                        if (SUCCEEDED(at->GetCurrent(&f)) && SUCCEEDED(f.As(&f2)) && SUCCEEDED(f2->get_FrameId(&id)) &&
                            SUCCEEDED(f2->get_FrameKind(&kind)) && kind == COREWEBVIEW2_FRAME_KIND_MAIN_FRAME)
                            (id == frame ? ours : others) = true;
                        at->MoveNext(&more);
                    }
                    INT32 pid = 0;
                    if (!ours || others || FAILED(info->get_ProcessInfo(&process)) || FAILED(process->get_ProcessId(&pid)))
                        continue;
                    if (HANDLE h = OpenProcess(PROCESS_SET_QUOTA | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, DWORD(pid))) {
                        SetProcessWorkingSetSize(h, SIZE_T(-1), SIZE_T(-1));
                        CloseHandle(h);
                    }
                }
                return S_OK;
            })
            .Get());
}

static void sleepKept(KeptView &k, ULONGLONG now) {
    k.nextTry = now + 20000;
    k.controller->put_IsVisible(FALSE);
    ComPtr<ICoreWebView2_3> v3;
    if (FAILED(k.web.As(&v3)))
        return;
    v3->TrySuspend(Callback<ICoreWebView2TrySuspendCompletedHandler>([view = k.view](HRESULT hr, BOOL ok) -> HRESULT {
                       if (auto *k = keptBy(view); k && SUCCEEDED(hr) && ok) {
                           k->suspended = true;
                           trimProcessOf(k->web.Get());
                       }
                       return S_OK;
                   }).Get());
}

static void keepTick() {
    const ULONGLONG now = GetTickCount64();
    MEMORYSTATUSEX ram{};
    ram.dwLength = sizeof(ram);
    const bool scarce = GlobalMemoryStatusEx(&ram) && ram.dwMemoryLoad >= 92;
    int plain = 0, all = 0;
    for (size_t i = kept.size(); i-- > 0;) { // newest first, so the oldest are the ones in excess
        auto &k = kept[i];
        if (k.audible() && !k.dead) {
            k.quiet = now;
            continue;
        }
        const ULONGLONG age = now - k.quiet;
        const bool extra = ++all > KEEP_MOST || (!k.hold && ++plain > settingsState.keepTabs);
        if (k.dead || age > (k.hold ? KEEP_BUSY_MS : KEEP_MS) || (!k.hold && scarce) || (extra && !k.shooting)) {
            closeKept(i);
            continue;
        }
        if (k.suspended || k.hold == HOLD_FILES || age < SETTLE_MS || (k.loading && age < 30000) || now < k.nextTry)
            continue;
        if (!k.shot)
            shootKept(k);
        else
            sleepKept(k, now);
    }
    if (kept.empty())
        KillTimer(win, TIMER_KEEP);
}

// Back and forward lists cannot be handed to a new page, so the browser walks the old one itself.
static void readHistory(ICoreWebView2 *v, U tab, const vector<wstring> &back, const vector<wstring> &forward) {
    v->CallDevToolsProtocolMethod(
        L"Page.getNavigationHistory", L"{}",
        Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler>(
            [tab, back, forward](HRESULT hr, LPCWSTR json) -> HRESULT {
                auto *m = memoryOf(tab);
                if (FAILED(hr) || !json || !m)
                    return S_OK;
                std::string j = utf8(json);
                size_t i = 0;
                int at = 0;
                vector<wstring> urls;
                readJsonObject(j, i, [&](const std::string &key) {
                    if (key == "currentIndex" && readJsonInt(j, i, at))
                        return;
                    if (key != "entries")
                        return skipJsonVal(j, i);
                    readJsonArray(j, i, [&] {
                        std::string url;
                        readJsonObject(j, i, [&](const std::string &field) {
                            if (field != "url" || !readJsonStr(j, i, url))
                                skipJsonVal(j, i);
                        });
                        urls.push_back(wide(reinterpret_cast<Bytes>(url.data()), url.size()));
                    });
                });
                m->back = back;
                m->forward = forward;
                for (int n = 0; n < int(urls.size()); n++)
                    if (n != at && allowed(urls[n]))
                        (n < at ? m->back : m->forward).push_back(urls[n]);
                if (m->back.size() > HISTORY_MOST)
                    m->back.erase(m->back.begin(), m->back.end() - HISTORY_MOST);
                if (m->forward.size() > HISTORY_MOST)
                    m->forward.resize(HISTORY_MOST);
                return S_OK;
            })
            .Get());
}

static wstring sourceOf(ICoreWebView2 *v) {
    LPWSTR src = nullptr;
    v->get_Source(&src);
    wstring url = src ? src : L"";
    CoTaskMemFree(src);
    return url;
}

// Writes down how the live page is, as last read by captureState().
static void rememberPage() {
    if (!web || !owner || failed || leftState.empty())
        return;
    PageMemory m;
    if (auto *old = memoryOf(owner))
        m = std::move(*old);
    forgetTab(owner);
    wstring url = sourceOf(web.Get());
    if (m.url != url)
        m = {};
    m.tab = owner;
    m.space = ownerSpace;
    m.url = std::move(url);
    m.state = std::move(leftState);
    leftState.clear();
    memories.push_back(std::move(m));
    trimMemories();
    readHistory(web.Get(), owner, pastBack, pastForward);
}

static void endCover() {
    if (!covering)
        return;
    covering = false;
    coverData.reset();
    updateView();
    restoreFocus();
    gpu.coverBmp.Reset();
    redraw();
}
static void stopRestore() {
    if (restoring)
        KillTimer(win, TIMER_RESTORE);
    ++restoreGeneration;
    restoring = restoreReady = restoreInFlight = false;
    restoreState.clear();
    endCover();
}
static void restoreTick() {
    if (!restoring)
        return stopRestore();
    const ULONGLONG age = GetTickCount64() - restoreSince;
    if (age > (restoreReady ? COVER_MS : 6000)) // the web process itself may still be starting
        endCover();
    if (age > 15000)
        return stopRestore();
    if (!web || !restoreReady || restoreInFlight)
        return;
    restoreInFlight = true;
    auto hr = web->ExecuteScript((kRestoreScript + restoreState + L")").c_str(),
                       Callback<ICoreWebView2ExecuteScriptCompletedHandler>([view = epoch, generation = restoreGeneration](HRESULT hr, LPCWSTR json) -> HRESULT {
                           if (view != epoch || generation != restoreGeneration)
                               return S_OK;
                           restoreInFlight = false;
                           if (!restoring || FAILED(hr) || !json)
                               return S_OK;
                           const int done = _wtoi(json);
                           if (done & 2)
                               stopRestore();
                           else if (done & 1)
                               endCover();
                           return S_OK;
                       }).Get());
    if (FAILED(hr))
        restoreInFlight = false;
}
// Called before the tab is opened from scratch.
static void beginRestore(U tab, const wstring &url, U y) {
    auto *m = memoryOf(tab);
    if (m && m->url != url) {
        forgetTab(tab);
        m = nullptr;
    }
    if (m) {
        pastBack = m->back;
        pastForward = m->forward;
        restoreState = m->state;
        if (m->shot && decodeStreamPBGRA(gpu.wicFactory(), m->shot.Get(), 4096, 4096, false, coverData.w, coverData.h,
                                         coverData.pixels))
            covering = true;
    } else if (y) {
        restoreState = L"{y:" + std::to_wstring(std::min<U>(y, 100000000)) + L"}";
    }
    canBack = !pastBack.empty();
    canForward = !pastForward.empty();
    if (restoreState.empty())
        return;
    restoring = true;
    restoreSince = GetTickCount64();
    SetTimer(win, TIMER_RESTORE, 65, nullptr);
}
