#pragma once
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <shlwapi.h>
#include "gpu_chrome.hpp"
#include <wrl.h>
#include <WebView2.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cwctype>
#include <deque>
#include <memory>
#include <string>
#include <vector>

using namespace Microsoft::WRL;
using std::vector;
using std::wstring;
using U = uint64_t;
using Bytes = const unsigned char *;

struct RectF {
    float X = 0.f, Y = 0.f, Width = 0.f, Height = 0.f;
    RectF() = default;
    RectF(float x, float y, float w, float h) : X(x), Y(y), Width(w), Height(h) {}
    float GetRight() const { return X + Width; }
    float GetBottom() const { return Y + Height; }
    bool Contains(float px, float py) const {
        return px >= X && px < X + Width && py >= Y && py < Y + Height;
    }
    void Intersect(const RectF &o) {
        float l = std::max(X, o.X);
        float t = std::max(Y, o.Y);
        float r = std::min(GetRight(), o.GetRight());
        float b = std::min(GetBottom(), o.GetBottom());
        if (r > l && b > t) {
            X = l;
            Y = t;
            Width = r - l;
            Height = b - t;
        } else {
            X = Y = Width = Height = 0.f;
        }
    }
    D2D1_RECT_F toD2D() const { return D2D1::RectF(X, Y, X + Width, Y + Height); }
};

struct RawImage {
    int w = 0, h = 0;
    vector<uint32_t> pixels;
    bool empty() const { return w <= 0 || h <= 0 || pixels.empty(); }
    void reset() {
        w = h = 0;
        pixels.clear();
    }
};

static GpuChrome gpu;

extern "C" bool gl_blocked_url(Bytes, size_t, U, bool);
extern "C" U gl_cosmetic_css(unsigned char *, size_t);
extern "C" U gl_night_shade_css(unsigned char *, size_t);

constexpr float SIDE_W = 236.f;
constexpr float SIDE_MIN = 8.f;
constexpr float HORIZ_BAR_H = 40.f;
constexpr float SPLIT_GAP = 6.f;
constexpr UINT_PTR TIMER_SAVE = 31;
constexpr UINT_PTR TIMER_SLEEP = 34;
constexpr UINT_PTR TIMER_BLUR = 35;
constexpr UINT_PTR TIMER_ANIM = 36;
constexpr UINT_PTR TIMER_AUTOREVEAL_HIDE = 37;
constexpr UINT_PTR TIMER_FIND_DEBOUNCE = 38;
constexpr UINT_PTR TIMER_SCROLL_GUARD = 98;
constexpr UINT WM_GL_LAN_IMPORT = WM_APP + 42;

constexpr U FLAG_SIDEBAR = 1;
constexpr U FLAG_BLOCKING = 2;
constexpr U FLAG_FOLDED = 4;
constexpr U FLAG_PAUSED = 8;
constexpr U FLAG_REUSE = 16;
constexpr U FLAG_TITLE_UPDATE = 32;
constexpr U FLAG_SPLIT = 64;
constexpr U FLAG_COMPACT = 128;
constexpr U FLAG_REDUCED_MOTION = 256;
constexpr U FLAG_AUTO_REVEAL = 512;

struct Spring {
    float pos = 0.f, vel = 0.f, target = 0.f;
    float stiffness = 380.f, damping = 34.f, eps = 0.003f;
    bool settled() const {
        return std::abs(pos - target) <= eps && std::abs(vel) <= eps * 8.f;
    }
    void snap(float v) {
        pos = target = v;
        vel = 0.f;
    }
    bool step(float dt) {
        if (settled()) {
            pos = target;
            vel = 0.f;
            return false;
        }
        int steps = dt > 0.016f ? 2 : 1;
        float h = dt / float(steps);
        for (int i = 0; i < steps; i++) {
            float acc = stiffness * (target - pos) - damping * vel;
            vel += acc * h;
            pos += vel * h;
        }
        if (settled()) {
            pos = target;
            vel = 0.f;
            return false;
        }
        return true;
    }
};

static wstring wide(Bytes b, size_t n) {
    if (!n)
        return {};
    auto p = reinterpret_cast<const char *>(b);
    int len = MultiByteToWideChar(CP_UTF8, 0, p, int(n), nullptr, 0);
    if (len <= 0)
        return {};
    wstring s(size_t(len), 0);
    MultiByteToWideChar(CP_UTF8, 0, p, int(n), s.data(), len);
    return s;
}
static std::string utf8(const wstring &s) {
    if (s.empty())
        return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0)
        return {};
    std::string b(size_t(len), 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), b.data(), len, nullptr, nullptr);
    return b;
}
static wstring lowerW(wstring s) {
    for (auto &ch : s)
        ch = wchar_t(std::towlower(ch));
    return s;
}
static wstring domain(const wstring &url) {
    wchar_t host[1024] = {};
    DWORD len = 1024;
    if (FAILED(UrlGetPartW(url.c_str(), host, &len, URL_PART_HOSTNAME, 0)))
        return {};
    CharLowerBuffW(host, len);
    return host;
}
static wstring clean(const wstring &url) {
    auto h = domain(url);
    return h.rfind(L"www.", 0) == 0 ? h.substr(4) : h;
}
static bool allowed(const wstring &url) {
    return (url.rfind(L"https://", 0) == 0 || url.rfind(L"http://", 0) == 0) && !domain(url).empty() &&
           url.substr(0, url.find_first_of(L"/?#", 8)).find(L'@') == wstring::npos;
}
static U fnv1a64(const std::string &s) {
    U h = 14695981039346656037ULL;
    for (unsigned char c : s) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    return h;
}
static bool parseU64(const std::string &s, size_t &pos, U &out) {
    while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t'))
        ++pos;
    size_t start = pos;
    U val = 0;
    while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') {
        val = val * 10 + U(s[pos] - '0');
        ++pos;
    }
    if (pos == start)
        return false;
    out = val;
    return true;
}
static void splitComma(const std::string &s, vector<std::string> &out) {
    out.clear();
    size_t start = 0;
    while (start <= s.size()) {
        size_t comma = s.find(',', start);
        if (comma == std::string::npos) {
            out.push_back(s.substr(start));
            break;
        }
        out.push_back(s.substr(start, comma - start));
        start = comma + 1;
    }
}

struct FolderItem {
    U id = 0;
    wstring name;
    bool folded = false;
};
struct Page {
    wstring name, url, host;
    bool pinned = false;
    U id = 0;
    U folderId = 0;
    int accent = 0;
    int icon = 0;
};
struct DomainZoom {
    wstring host;
    int pct = 100;
};
struct SettingsState {
    int glassOpacity = 68;
    bool transparency = true;
    int bgMode = 1; // 0 = Full Transparent, 1 = Colors (1..4 corners)
    vector<DWORD> bgColors; // 0x00RRGGBB, max 4
    int bgBlend = 65; // 0..100 softness
    int bgGrain = 12; // 0..100 subtle frosted film grain
    bool bgPerSpace = true;
    int glassContrast = 50; // 0..100 text/card scrim boost
    int rimOpacity = 0; // 0..100 hairline rim sheen (0 = seamless Zen, zero bright stroke!)
    int cardPadding = 6; // 0..16 px glass frame wrapping around the webpage (6 = Zen default!)
    int overlayBlur = 18; // 0..32 GPU GaussianBlur sigma
    int activeTabStyle = 0; // 0 = Soft Pill, 1 = Minimal Bar, 2 = Accent Glow
    int tabDensity = 1; // 0 = Airy, 1 = Regular, 2 = Compact
    int favLayout = 0; // 0 = Grid, 1 = Compact Strip, 2 = Hidden
    int sidebarWidth = 236;
    bool sidebarAutoReveal = true;
    int cornerRadius = 10;
    int hibernateSecs = 15;
    int adblockLevel = 2;
    bool cosmeticFilter = true;
    int searchEngine = 0;
    bool compactTabs = false;
    bool reducedMotion = false;
    bool compactFloatUrl = false;
    int tabLayout = 0; // 0 = Left Sidebar, 1 = Right Sidebar, 2 = Single-Row Horizontal
    bool showFavoritesNewTab = false;
    vector<wstring> allowlist;
    vector<DomainZoom> zooms;
    vector<wstring> nightShadeHosts;
};
struct Event {
    U code = 0, index = 0, owner = 0, y = UINT64_MAX;
    wstring text, title;
    Event(U c = 0, U i = 0, wstring t = {}) : code(c), index(i), text(std::move(t)) {}
};
struct Hit {
    RectF rect;
    int action, index;
};
struct ContextItem {
    int action = 0;
    int index = 0;
    wstring label;
    wstring extra;
    const wchar_t *icon = nullptr;
    bool danger = false;
};

static HWND win = nullptr, panel = nullptr, edit = nullptr;
static HWND splitPanel = nullptr, peekPanel = nullptr, findEdit = nullptr, splitCloseWin = nullptr;
static HFONT editFont = nullptr, findFont = nullptr;
static float dpi = 1.f, width = 0.f, height = 0.f, side = SIDE_W, offset = 0.f, limit = 0.f;
static float scrollTarget = 0.f, scrollBarAlpha = 0.f, scrollThumbW = 2.5f;
static double scrollLastSec = 0.0;
static int space = 0, selected = -1, mode = 0, choice = 0, hover = -1, mx = -1, my = -1;
static bool sidebar = true, blocking = true, folded = false, paused = false;
static bool loading = false, canBack = false, canForward = false, failed = false;
static bool glass = false, minimized = false;
static vector<Page> tabs, favs, spaces, recent;
static vector<FolderItem> folders;
static vector<Hit> hits;
static std::deque<Event> queue;
static wstring folder, address, errorText;
static U owner = 0, epoch = 0, restoreY = 0, blockedCount = 0;
static bool flagSplit = false, flagCompact = false, flagReducedMotion = false, flagAutoReveal = true;
static SettingsState settingsState;
static U splitTabId = 0, splitEpoch = 0, splitScrollY = 0;
static int splitRatio = 50, closedCount = 0;
static wstring splitUrl;
static bool cosmeticMeta = true;

// Popover / overlay states.
static bool shieldOpen = false;
static bool downloadsOpen = false;
static bool historyOpen = false;
static bool findOpen = false;
static int findMatchCur = 0, findMatchTotal = 0;
static wstring findLastQuery;
static bool peekOpen = false, peekCanBack = false, peekCanFwd = false;
static wstring peekUrl, peekTitle, peekHost;
static U peekEpoch = 0;
static bool contextOpen = false;
static RectF contextRect{};
static vector<ContextItem> contextItems;
static bool audioPlaying = false, audioMuted = false;
static int currentZoomPct = 100;
static wstring historyQuery;
static float historyOffset = 0.f, historyScrollTarget = 0.f, historyScrollBarAlpha = 0.f;
static float historyLimit = 0.f;
static double historyScrollLastSec = 0.0;
static HWND historyEdit = nullptr;
static HFONT historyFont = nullptr;

// Settings UI state.
static int settingsCat = 0;
static int activeSlider = -1;
static RectF settingsRect{};
static RectF settingsSliderRects[12] = {};
static float settingsOffset = 0.f, settingsScrollTarget = 0.f, settingsLimit = 0.f;
static float settingsScrollBarAlpha = 0.f;
static double settingsScrollLastSec = 0.0;

// Appearance Studio interactive Corner Color Picker state.
static int selectedCornerIdx = -1;
static bool draggingPickerSV = false;
static bool draggingPickerHue = false;
static RectF pickerSVRect{};
static RectF pickerHueRect{};
static float pickerH = 220.f, pickerS = 0.45f, pickerV = 0.35f;
static wstring lastBgSignature;
static vector<uint32_t> prevBgPixels;
static vector<uint32_t> targetBgPixels;
static vector<uint32_t> blendBgPixels;
static float bgFade = 1.f;
static bool bgMeshDirty = true;

// Sidebar / top-bar auto-reveal overlay when collapsed.
static bool autoRevealing = false;
static bool autoRevealTimerArmed = false;

// Drag-and-drop tab reordering state.
static bool dragPending = false, draggingTab = false;
static int dragFromIdx = -1;
static int dragStartX = 0, dragStartY = 0;
static int dragDropTo = -1;
static bool dragDropPinned = false;
static U dragDropFolder = 0;
static float dragInsertY = -1.f;
static wstring dragLabel, dragHost;

// Split View divider dragging state.
static bool draggingSplit = false;
static float splitDividerX = 0.f;
static float splitHoverAlpha = 0.f;
static bool splitCloseHover = false;

static ComPtr<ICoreWebView2Environment> env;
static ComPtr<ICoreWebView2Controller> controller, splitController, peekController;
static ComPtr<ICoreWebView2> web, splitWeb, peekWeb;
static RawImage previewData;
static bool previewDirty = false;
static RawImage wallData;
static bool wallDirty = false;
static bool creating = false, creatingSplit = false, creatingPeek = false;
static bool initializing = false, pendingBlur = false, reveal = true;
static U blurToken = 0;
static bool isViewSuspended = false;

// High-refresh QPC animation state (0% idle CPU when settled).
static LARGE_INTEGER qpcFreq{};
static double lastQpcSec = 0.0;
static bool animEnabled = true, animActive = false, modalClosing = false;
static Spring sideSpring{SIDE_W, 0.f, SIDE_W, 420.f, 40.f, 0.35f};
static Spring topBarSpring{0.f, 0.f, 0.f, 460.f, 40.f, 0.25f};
static Spring modalSpring{0.f, 0.f, 0.f, 480.f, 38.f, 0.004f};
static Spring rowSpring{0.f, 0.f, 0.f, 480.f, 38.f, 0.003f};
static Spring tabPillSpring{0.f, 0.f, 0.f, 460.f, 38.f, 0.25f};
static Spring hTabPillX{0.f, 0.f, 0.f, 480.f, 40.f, 0.25f};
static Spring hTabPillW{120.f, 0.f, 120.f, 480.f, 40.f, 0.25f};
static vector<Spring> hTabWidthSprings;
static vector<float> hTabPrevCenters;
static Spring settingsCatSpring{0.f, 0.f, 0.f, 520.f, 42.f, 0.004f};
static bool tabPillValid = false;
static bool hTabPillValid = false;
static int lastTabLayoutMode = 0;
static float spaceBlend = 1.f;
static int prevColorSpace = 0;
static float favHover[8] = {};
static float trafficHover = 0.f;
static float breathPhase = 0.f;
static bool caretOn = true;
static double caretEpoch = 0.0;
static int lastPanelW = -1, lastPanelH = -1;
static int lastSplitW = -1, lastSplitH = -1;
static int lastPeekW = -1, lastPeekH = -1;
static float lastPanelDpi = -1.f;
static int lastWallSpace = -1, lastWallPrev = -1;
static bool lastWallMode = false;
static float lastWallBlend = -1.f;

static double nowSec() {
    if (!qpcFreq.QuadPart)
        QueryPerformanceFrequency(&qpcFreq);
    LARGE_INTEGER c{};
    QueryPerformanceCounter(&c);
    return double(c.QuadPart) / double(qpcFreq.QuadPart);
}
static int px(float n) { return int(std::round(n * dpi)); }
static bool current() { return selected >= 0 && selected < int(tabs.size()); }
static bool effectiveAnim() { return animEnabled && !settingsState.reducedMotion && !flagReducedMotion; }
static bool isHorizontal() { return settingsState.tabLayout == 2; }
static bool isRightSidebar() { return settingsState.tabLayout == 1; }
static bool isSidebarLayout() { return settingsState.tabLayout != 2; }
static float activeSidebarWidth() { return float(std::clamp(settingsState.sidebarWidth, 200, 320)); }
static float sidebarOriginX() { return isRightSidebar() ? std::max(0.f, width - side) : 0.f; }
static float activeCornerRadius() { return float(std::clamp(settingsState.cornerRadius, 0, 20)); }
static float activeCardPadding() { return float(std::clamp(settingsState.cardPadding, 0, 16)); }
static float activeRimAlpha() { return float(std::clamp(settingsState.rimOpacity, 0, 100)) / 100.f; }
static float activeBlurSigma() { return float(std::clamp(settingsState.overlayBlur, 0, 32)); }
static bool isTransparentEnabled() { return glass && settingsState.transparency; }
static double hexCopiedUntilSec = 0.0;

static bool parseHexRGB(const std::string &raw, DWORD &outRgb) {
    size_t s = 0;
    while (s < raw.size() && (raw[s] == ' ' || raw[s] == '\t'))
        ++s;
    size_t e = raw.size();
    while (e > s && (raw[e - 1] == ' ' || raw[e - 1] == '\t'))
        --e;
    if (s < e && raw[s] == '#')
        ++s;
    if (e - s != 6)
        return false;
    DWORD v = 0;
    for (size_t i = s; i < e; i++) {
        char c = raw[i];
        DWORD d = 0;
        if (c >= '0' && c <= '9')
            d = DWORD(c - '0');
        else if (c >= 'a' && c <= 'f')
            d = DWORD(10 + c - 'a');
        else if (c >= 'A' && c <= 'F')
            d = DWORD(10 + c - 'A');
        else
            return false;
        v = (v << 4) | d;
    }
    outRgb = v & 0x00ffffffu;
    return true;
}
static wstring formatHexRGB(DWORD rgb) {
    wchar_t buf[16] = {};
    swprintf_s(buf, L"#%06x", rgb & 0x00ffffffu);
    return buf;
}
static wstring bgColorsCsvW() {
    wstring out;
    for (size_t i = 0; i < settingsState.bgColors.size(); i++) {
        if (i > 0)
            out += L",";
        out += formatHexRGB(settingsState.bgColors[i]);
    }
    return out;
}
static void rgbToHsv(DWORD rgb, float &h, float &s, float &v) {
    float r = float((rgb >> 16) & 0xff) / 255.f;
    float g = float((rgb >> 8) & 0xff) / 255.f;
    float b = float(rgb & 0xff) / 255.f;
    float mxv = std::max({r, g, b});
    float mnv = std::min({r, g, b});
    float d = mxv - mnv;
    v = mxv;
    s = mxv > 0.0001f ? (d / mxv) : 0.f;
    if (d <= 0.0001f) {
        h = 0.f;
    } else if (mxv == r) {
        h = 60.f * fmodf((g - b) / d + 6.f, 6.f);
    } else if (mxv == g) {
        h = 60.f * ((b - r) / d + 2.f);
    } else {
        h = 60.f * ((r - g) / d + 4.f);
    }
}
static DWORD hsvToRgb(float h, float s, float v) {
    h = fmodf(fmodf(h, 360.f) + 360.f, 360.f);
    s = std::clamp(s, 0.f, 1.f);
    v = std::clamp(v, 0.f, 1.f);
    float c = v * s;
    float x = c * (1.f - std::abs(fmodf(h / 60.f, 2.f) - 1.f));
    float m = v - c;
    float r = 0.f, g = 0.f, b = 0.f;
    if (h < 60.f) {
        r = c;
        g = x;
    } else if (h < 120.f) {
        r = x;
        g = c;
    } else if (h < 180.f) {
        g = c;
        b = x;
    } else if (h < 240.f) {
        g = x;
        b = c;
    } else if (h < 300.f) {
        r = x;
        b = c;
    } else {
        r = c;
        b = x;
    }
    DWORD ri = DWORD(std::clamp(int(std::round((r + m) * 255.f)), 0, 255));
    DWORD gi = DWORD(std::clamp(int(std::round((g + m) * 255.f)), 0, 255));
    DWORD bi = DWORD(std::clamp(int(std::round((b + m) * 255.f)), 0, 255));
    return (ri << 16) | (gi << 8) | bi;
}
static const wchar_t *searchEngineName(int e) {
    switch (e) {
    case 1:
        return L"DuckDuckGo";
    case 2:
        return L"Brave";
    case 3:
        return L"Kagi";
    default:
        return L"Google";
    }
}
static wstring normalizeHost(const wstring &rawHost) {
    wstring h = lowerW(rawHost);
    if (h.rfind(L"www.", 0) == 0)
        h = h.substr(4);
    while (!h.empty() && h.back() == L'.')
        h.pop_back();
    return h;
}
static bool hostMatchesPattern(const wstring &h, const wstring &rawPattern) {
    wstring p = normalizeHost(rawPattern);
    return !p.empty() && (h == p || (h.size() > p.size() && h[h.size() - p.size() - 1] == L'.' &&
                                     h.compare(h.size() - p.size(), p.size(), p) == 0));
}
static bool hostInList(const wstring &rawHost, const vector<wstring> &list) {
    if (rawHost.empty() || list.empty())
        return false;
    wstring h = normalizeHost(rawHost);
    return std::any_of(list.begin(), list.end(), [&](const wstring &e) { return hostMatchesPattern(h, e); });
}
static bool isAllowlisted(const wstring &rawHost) { return hostInList(rawHost, settingsState.allowlist); }
static bool currentPageAllowlisted() { return current() && isAllowlisted(tabs[selected].host); }
static bool isNightShadeHost(const wstring &rawHost) { return hostInList(rawHost, settingsState.nightShadeHosts); }
static bool currentPageNightShade() { return current() && isNightShadeHost(tabs[selected].host); }
static int zoomPctForHost(const wstring &rawHost) {
    if (rawHost.empty() || settingsState.zooms.empty())
        return 100;
    wstring h = normalizeHost(rawHost);
    for (const auto &z : settingsState.zooms) {
        if (normalizeHost(z.host) == h)
            return std::clamp(z.pct, 50, 200);
    }
    return 100;
}
static void setLocalZoomPct(const wstring &rawHost, int pct) {
    wstring h = normalizeHost(rawHost);
    if (h.empty())
        return;
    pct = std::clamp(pct, 50, 200);
    auto &zs = settingsState.zooms;
    zs.erase(std::remove_if(zs.begin(), zs.end(), [&](const DomainZoom &z) { return normalizeHost(z.host) == h; }),
             zs.end());
    if (pct != 100 && zs.size() < 64)
        zs.push_back({h, pct});
}
static void toggleLocalNightShade(const wstring &rawHost) {
    wstring h = normalizeHost(rawHost);
    if (h.empty())
        return;
    auto &ns = settingsState.nightShadeHosts;
    auto it = std::find_if(ns.begin(), ns.end(), [&](const wstring &s) { return normalizeHost(s) == h; });
    if (it != ns.end())
        ns.erase(it);
    else if (ns.size() < 64)
        ns.push_back(h);
}
static bool splitActive() {
    return flagSplit && splitTabId != 0 && !splitUrl.empty() && current() && tabs[selected].id != splitTabId;
}
static void redraw() {
    if (win)
        InvalidateRect(win, nullptr, FALSE);
}
static void enqueue(Event e) { queue.push_back(std::move(e)); }
static void trimWorkingSet() {
    SetProcessWorkingSetSize(GetCurrentProcess(), SIZE_T(-1), SIZE_T(-1));
}
static void updateAnimPref() {
    BOOL b = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &b, 0);
    animEnabled = b != FALSE;
}

// Lightweight zero-dep JSON parser for Blood's Settings object (row kind 45).
static void skipWs(const std::string &j, size_t &i) {
    while (i < j.size() && (j[i] == ' ' || j[i] == '\t' || j[i] == '\n' || j[i] == '\r'))
        ++i;
}
static bool readJsonStr(const std::string &j, size_t &i, std::string &out) {
    skipWs(j, i);
    if (i >= j.size() || j[i] != '"')
        return false;
    ++i;
    out.clear();
    while (i < j.size() && j[i] != '"') {
        if (j[i] == '\\' && i + 1 < j.size()) {
            ++i;
            char c = j[i++];
            out.push_back(c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c);
        } else {
            out.push_back(j[i++]);
        }
    }
    if (i < j.size() && j[i] == '"')
        ++i;
    return true;
}
static bool readJsonBool(const std::string &j, size_t &i, bool &out) {
    skipWs(j, i);
    if (j.compare(i, 4, "true") == 0) {
        out = true;
        i += 4;
        return true;
    }
    if (j.compare(i, 5, "false") == 0) {
        out = false;
        i += 5;
        return true;
    }
    return false;
}
static bool readJsonInt(const std::string &j, size_t &i, int &out) {
    skipWs(j, i);
    bool neg = false;
    if (i < j.size() && j[i] == '-') {
        neg = true;
        ++i;
    }
    U v = 0;
    if (!parseU64(j, i, v))
        return false;
    int iv = int(std::min<U>(v, 1000000));
    out = neg ? -iv : iv;
    return true;
}
static void skipJsonVal(const std::string &j, size_t &i) {
    skipWs(j, i);
    if (i >= j.size())
        return;
    if (j[i] == '"') {
        std::string tmp;
        readJsonStr(j, i, tmp);
    } else if (j[i] == '[' || j[i] == '{') {
        char open = j[i++], close = open == '[' ? ']' : '}';
        int depth = 1;
        while (i < j.size() && depth > 0) {
            if (j[i] == '"') {
                std::string tmp;
                readJsonStr(j, i, tmp);
                continue;
            }
            if (j[i] == open)
                ++depth;
            else if (j[i] == close)
                --depth;
            ++i;
        }
    } else {
        while (i < j.size() && j[i] != ',' && j[i] != '}' && j[i] != ']')
            ++i;
    }
}
static void parseSettingsJson(const std::string &j) {
    size_t i = 0;
    skipWs(j, i);
    if (i >= j.size() || j[i] != '{')
        return;
    ++i;
    while (i < j.size()) {
        skipWs(j, i);
        if (i >= j.size() || j[i] == '}')
            break;
        std::string key;
        if (!readJsonStr(j, i, key))
            break;
        skipWs(j, i);
        if (i >= j.size() || j[i] != ':')
            break;
        ++i;
        int iv = 0;
        bool bv = false;
        if (key == "glass_opacity" && readJsonInt(j, i, iv))
            settingsState.glassOpacity = std::clamp(iv, 25, 95);
        else if (key == "transparency" && readJsonBool(j, i, bv))
            settingsState.transparency = bv;
        else if (key == "bg_mode" && readJsonInt(j, i, iv))
            settingsState.bgMode = std::clamp(iv, 0, 1);
        else if (key == "bg_blend" && readJsonInt(j, i, iv))
            settingsState.bgBlend = std::clamp(iv, 0, 100);
        else if (key == "bg_grain" && readJsonInt(j, i, iv))
            settingsState.bgGrain = std::clamp(iv, 0, 100);
        else if (key == "bg_per_space" && readJsonBool(j, i, bv))
            settingsState.bgPerSpace = bv;
        else if (key == "glass_contrast" && readJsonInt(j, i, iv))
            settingsState.glassContrast = std::clamp(iv, 0, 100);
        else if (key == "rim_opacity" && readJsonInt(j, i, iv))
            settingsState.rimOpacity = std::clamp(iv, 0, 100);
        else if (key == "card_padding" && readJsonInt(j, i, iv))
            settingsState.cardPadding = std::clamp(iv, 0, 16);
        else if (key == "overlay_blur" && readJsonInt(j, i, iv))
            settingsState.overlayBlur = std::clamp(iv, 0, 32);
        else if (key == "active_tab_style" && readJsonInt(j, i, iv))
            settingsState.activeTabStyle = std::clamp(iv, 0, 2);
        else if (key == "tab_density" && readJsonInt(j, i, iv))
            settingsState.tabDensity = std::clamp(iv, 0, 2);
        else if (key == "fav_layout" && readJsonInt(j, i, iv))
            settingsState.favLayout = std::clamp(iv, 0, 2);
        else if (key == "bg_colors") {
            skipWs(j, i);
            if (i < j.size() && j[i] == '[') {
                ++i;
                settingsState.bgColors.clear();
                while (i < j.size()) {
                    skipWs(j, i);
                    if (i >= j.size() || j[i] == ']') {
                        if (i < j.size())
                            ++i;
                        break;
                    }
                    std::string item;
                    DWORD rgb = 0;
                    if (readJsonStr(j, i, item) && parseHexRGB(item, rgb) &&
                        settingsState.bgColors.size() < 4)
                        settingsState.bgColors.push_back(rgb);
                    skipWs(j, i);
                    if (i < j.size() && j[i] == ',')
                        ++i;
                }
            } else {
                skipJsonVal(j, i);
            }
        } else if (key == "sidebar_width" && readJsonInt(j, i, iv))
            settingsState.sidebarWidth = std::clamp(iv, 200, 320);
        else if (key == "sidebar_auto_reveal" && readJsonBool(j, i, bv))
            settingsState.sidebarAutoReveal = bv;
        else if (key == "corner_radius" && readJsonInt(j, i, iv))
            settingsState.cornerRadius = std::clamp(iv, 0, 20);
        else if (key == "hibernate_secs" && readJsonInt(j, i, iv))
            settingsState.hibernateSecs = std::clamp(iv, 0, 300);
        else if (key == "adblock_level" && readJsonInt(j, i, iv))
            settingsState.adblockLevel = std::clamp(iv, 0, 2);
        else if (key == "cosmetic_filter" && readJsonBool(j, i, bv))
            settingsState.cosmeticFilter = bv;
        else if (key == "search_engine" && readJsonInt(j, i, iv))
            settingsState.searchEngine = std::clamp(iv, 0, 3);
        else if (key == "compact_tabs" && readJsonBool(j, i, bv))
            settingsState.compactTabs = bv;
        else if (key == "reduced_motion" && readJsonBool(j, i, bv))
            settingsState.reducedMotion = bv;
        else if (key == "compact_float_url" && readJsonBool(j, i, bv))
            settingsState.compactFloatUrl = bv;
        else if (key == "tab_layout" && readJsonInt(j, i, iv))
            settingsState.tabLayout = std::clamp(iv, 0, 2);
        else if (key == "show_favorites_newtab" && readJsonBool(j, i, bv))
            settingsState.showFavoritesNewTab = bv;
        else if (key == "allowlist" || key == "night_shade_hosts") {
            auto &dst = (key == "allowlist") ? settingsState.allowlist : settingsState.nightShadeHosts;
            skipWs(j, i);
            if (i < j.size() && j[i] == '[') {
                ++i;
                dst.clear();
                while (i < j.size()) {
                    skipWs(j, i);
                    if (i >= j.size() || j[i] == ']') {
                        if (i < j.size())
                            ++i;
                        break;
                    }
                    std::string item;
                    if (readJsonStr(j, i, item) && !item.empty())
                        dst.push_back(wide(reinterpret_cast<Bytes>(item.data()), item.size()));
                    skipWs(j, i);
                    if (i < j.size() && j[i] == ',')
                        ++i;
                }
            } else {
                skipJsonVal(j, i);
            }
        } else if (key == "zooms") {
            skipWs(j, i);
            if (i < j.size() && j[i] == '[') {
                ++i;
                settingsState.zooms.clear();
                while (i < j.size()) {
                    skipWs(j, i);
                    if (i >= j.size() || j[i] == ']') {
                        if (i < j.size())
                            ++i;
                        break;
                    }
                    if (j[i] == '{') {
                        ++i;
                        std::string zhost;
                        int zpct = 100;
                        while (i < j.size()) {
                            skipWs(j, i);
                            if (i >= j.size() || j[i] == '}') {
                                if (i < j.size())
                                    ++i;
                                break;
                            }
                            std::string zk;
                            if (!readJsonStr(j, i, zk))
                                break;
                            skipWs(j, i);
                            if (i < j.size() && j[i] == ':')
                                ++i;
                            if (zk == "host")
                                readJsonStr(j, i, zhost);
                            else if (zk == "pct")
                                readJsonInt(j, i, zpct);
                            else
                                skipJsonVal(j, i);
                            skipWs(j, i);
                            if (i < j.size() && j[i] == ',')
                                ++i;
                        }
                        if (!zhost.empty())
                            settingsState.zooms.push_back(
                                {wide(reinterpret_cast<Bytes>(zhost.data()), zhost.size()),
                                 std::clamp(zpct, 50, 200)});
                    } else {
                        skipJsonVal(j, i);
                    }
                    skipWs(j, i);
                    if (i < j.size() && j[i] == ',')
                        ++i;
                }
            } else {
                skipJsonVal(j, i);
            }
        } else {
            skipJsonVal(j, i);
        }
        skipWs(j, i);
        if (i < j.size() && j[i] == ',')
            ++i;
    }
}

static void applyGlass(HWND window);
static void layout();
static void layoutPanelOnly();
static void palette(int kind);
static void suggestions();
static void updateView();
static void targetView();
static void targetSplitView();
static void releaseSplitView();
static void openPeek(const wstring &url, const wstring &title = L"");
static void closePeek();
static void openFind();
static void closeFind();
static void runFind(bool forward = true, bool reset = false);
static void openHistory();
static void closeHistory();
static void applyZoomForActive(int pct = -1);
static void applyNightShade(ICoreWebView2 *v, const wstring &url);
static void copyTextToClipboard(const wstring &text);
static void blurPage();
static void renderChrome();
static void kickAnim();
static void tickAnim();
static void invalidateModalHeader();
static void resetModalShadow();
static void releaseDrawCache();
static void syncMemoryTarget();
static void openContextMenu(float x, float y, vector<ContextItem> items);
static void openSpaceContextMenu(int spaceIdx, float x, float y);
static void closeContextMenu();
static bool closeTopOverlay();
static bool compactFloatPillVisible();
static void updateSplitCloseButton();
static void sendSetting(const wstring &kv);
static bool promptSaveSyncFile(wstring &outPath);
static bool promptOpenSyncFile(wstring &outPath);
static void keyEvent(UINT key) {
    bool shift = GetKeyState(VK_SHIFT) < 0;
    enqueue(Event(40, key + (shift ? 256 : 0)));
}
static bool accelerator(UINT k) {
    if (GetKeyState(VK_CONTROL) >= 0 || GetKeyState(VK_MENU) < 0)
        return false;
    return k == 9 || (k >= 49 && k <= 57) || k == VK_OEM_COMMA || k == VK_OEM_PLUS || k == VK_OEM_MINUS ||
           k == '0' || k == 'Y' || wcschr(L"TLWSRDHFP", wchar_t(k));
}
static void report(const wchar_t *message) {
    failed = true;
    loading = false;
    errorText = message;
    if (panel)
        ShowWindow(panel, SW_HIDE);
    redraw();
}
