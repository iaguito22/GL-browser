#pragma once
#include "lang.hpp"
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

constexpr const wchar_t *GL_VERSION = L"0.1.0";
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
constexpr UINT_PTR TIMER_CARET = 39;
constexpr UINT_PTR TIMER_REPAINT = 40;
constexpr UINT_PTR TIMER_EDGE = 41;
constexpr UINT_PTR TIMER_STATS = 44;
constexpr UINT_PTR TIMER_KEEP = 42;
constexpr UINT_PTR TIMER_RESTORE = 43;
constexpr UINT_PTR TIMER_SCROLL_GUARD = 98;
constexpr UINT WM_GL_LAN_IMPORT = WM_APP + 42;

constexpr U FLAG_SIDEBAR = 1;
constexpr U FLAG_BLOCKING = 2;
constexpr U FLAG_FOLDED = 4;
constexpr U FLAG_PAUSED = 8;
constexpr U FLAG_REUSE = 16;
constexpr U FLAG_TITLE_UPDATE = 32;
constexpr U FLAG_SPLIT = 64;
constexpr U FLAG_SETUP = 128;

// `mode` values. The others (10, 11, 19, 90, 92, 93) are flavours of the command bar.
constexpr int MODE_ACTIONS = 90;
constexpr int MODE_HISTORY = 94;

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
    wstring favorite = {}, glance = {};
};
struct DomainZoom {
    wstring host;
    int pct = 100;
};
struct SettingsState {
    int glassOpacity = 68;
    bool transparency = true;
    int bgMode = 0; // 0 = Full Transparent, 1 = Colors (1..4 corners)
    vector<DWORD> bgColors; // 0x00RRGGBB, max 4
    vector<int> bgPoints;
    int keepTabs = 1;
    bool glanceLinks = true;
    bool saveSettings = true;
    bool restoreTabs = true;
    bool subpixelText = false;
    int bgBlend = 65; // 0..100 softness
    int bgGrain = 12; // 0..100 subtle frosted film grain
    bool bgPerSpace = true;
    int glassContrast = 50; // 0..100 text/card scrim boost
    int rimOpacity = 0; // 0..100, edge line
    int cardPadding = 6; // 0..16 px of glass around the page
    int overlayBlur = 18; // 0..32 GPU GaussianBlur sigma
    int activeTabStyle = 0; // 0 = Soft Pill, 1 = Minimal Bar, 2 = Accent Glow
    int tabDensity = 1; // 0 = Airy, 1 = Regular, 2 = Compact
    int favLayout = 1; // 0 = Large (2 cols), 1 = Medium (3 cols), 2 = Small (4 cols), 3 = Hidden
    int sidebarWidth = 236;
    bool sidebarAutoReveal = true;
    int cornerRadius = 10;
    int hibernateSecs = 15;
    int adblockLevel = 2;
    bool cosmeticFilter = true;
    bool blockRedirects = true;
    bool clickToPlay = true;
    int searchEngine = 0;
    bool compactTabs = false;
    bool reducedMotion = false;
    bool compactFloatUrl = false;
    bool tabDock = true; // horizontal tabs: centred, opening around the pointer
    int tabLayout = 0; // 0 = Left Sidebar, 1 = Right Sidebar, 2 = Single-Row Horizontal
    vector<wstring> allowlist;
    vector<DomainZoom> zooms;
    vector<wstring> nightShadeHosts;
};
// One row per scalar setting: JSON key, field and accepted range.
struct IntSetting {
    const char *key;
    int SettingsState::*field;
    int lo, hi;
};
struct BoolSetting {
    const char *key;
    bool SettingsState::*field;
};
static constexpr IntSetting kIntSettings[] = {
    {"glass_opacity", &SettingsState::glassOpacity, 25, 95},
    {"keep_tabs", &SettingsState::keepTabs, 0, 3},
    {"bg_mode", &SettingsState::bgMode, 0, 1},
    {"bg_blend", &SettingsState::bgBlend, 0, 100},
    {"bg_grain", &SettingsState::bgGrain, 0, 100},
    {"glass_contrast", &SettingsState::glassContrast, 0, 100},
    {"rim_opacity", &SettingsState::rimOpacity, 0, 100},
    {"card_padding", &SettingsState::cardPadding, 0, 16},
    {"overlay_blur", &SettingsState::overlayBlur, 0, 32},
    {"active_tab_style", &SettingsState::activeTabStyle, 0, 2},
    {"tab_density", &SettingsState::tabDensity, 0, 2},
    {"fav_layout", &SettingsState::favLayout, 0, 3},
    {"sidebar_width", &SettingsState::sidebarWidth, 200, 320},
    {"corner_radius", &SettingsState::cornerRadius, 0, 20},
    {"hibernate_secs", &SettingsState::hibernateSecs, 0, 300},
    {"adblock_level", &SettingsState::adblockLevel, 0, 2},
    {"search_engine", &SettingsState::searchEngine, 0, 3},
    {"tab_layout", &SettingsState::tabLayout, 0, 2},
};
static constexpr BoolSetting kBoolSettings[] = {
    {"transparency", &SettingsState::transparency},
    {"bg_per_space", &SettingsState::bgPerSpace},
    {"sidebar_auto_reveal", &SettingsState::sidebarAutoReveal},
    {"cosmetic_filter", &SettingsState::cosmeticFilter},
    {"block_redirects", &SettingsState::blockRedirects},
    {"click_to_play", &SettingsState::clickToPlay},
    {"compact_tabs", &SettingsState::compactTabs},
    {"reduced_motion", &SettingsState::reducedMotion},
    {"compact_float_url", &SettingsState::compactFloatUrl},
    {"glance_links", &SettingsState::glanceLinks},
    {"save_settings", &SettingsState::saveSettings},
    {"restore_tabs", &SettingsState::restoreTabs},
    {"subpixel_text", &SettingsState::subpixelText},
    {"tab_dock", &SettingsState::tabDock},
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
    vector<ContextItem> children = {};
};

static HWND win = nullptr, panel = nullptr, edit = nullptr;
static HWND splitPanel = nullptr, peekPanel = nullptr, findEdit = nullptr;
static HFONT fieldFont = nullptr;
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
static U owner = 0, epoch = 0, blockedCount = 0;
static bool flagSplit = false;
static SettingsState settingsState;
static U splitTabId = 0, splitEpoch = 0, splitScrollY = 0;
static int splitRatio = 50, closedCount = 0;
static wstring splitUrl;

// Popover / overlay states.
static bool shieldOpen = false;
static bool downloadsOpen = false;
static bool findOpen = false;
static int findMatchCur = 0, findMatchTotal = 0;
static wstring findLastQuery;
static bool peekOpen = false;
static U peekOwner = 0;
static bool draggingPoint = false;
static RectF pointCanvas{};
static int pointOffsetX = 0, pointOffsetY = 0;
static wstring peekUrl;
static U peekEpoch = 0;
static bool contextOpen = false;
static RectF contextRect{};
static vector<ContextItem> contextItems;
static vector<vector<ContextItem>> contextParents;
static int menuFirst = 0, menuFocus = -1, menuRows = 0;
static bool audioPlaying = false, audioMuted = false;
static bool taken = false, runtimeSubpixel = false;
struct Playback {
    U tab, url, ms;
    bool playing, muted;
};
static Playback pendingPlayback{};
static int currentZoomPct = 100;
static float historyOffset = 0.f, historyScrollTarget = 0.f, historyScrollBarAlpha = 0.f;
static float historyLimit = 0.f;
static double historyScrollLastSec = 0.0;

// Settings UI state.
static int settingsCat = 0;
static int activeSlider = -1;
static RectF settingsRect{};
static RectF settingsSliderRects[11] = {};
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
static vector<DWORD> lastBgKey;
static vector<uint32_t> prevBgPixels;
static vector<uint32_t> targetBgPixels;
static vector<uint32_t> blendBgPixels;
static float bgFade = 1.f;

// Sidebar / top-bar auto-reveal overlay when collapsed.
static bool autoRevealing = false;
static bool topEdgeHover = false;
static Spring topEdgeSpring{0.f, 0.f, 0.f, 130.f, 23.f}; // 0..1, slow enough to watch the handle open
constexpr float TOP_GRAB = 22.f;                          // DIPs of frame to drag the window by
static bool autoRevealTimerArmed = false;

// Drag-and-drop tab reordering state.
static bool dragPending = false, draggingTab = false;
static int dragFromIdx = -1;
static U dragTabId = 0;
static float dragGrab = 0.f;
static int dragAction = 0;
static int dragStartX = 0, dragStartY = 0;
static int dragDropTo = -1;
static bool dragDropPinned = false;
static U dragDropFolder = 0;
static float dragInsertAt = -1.f; // DIPs along the tab strip (y in sidebars, x in the top bar)
static wstring dragLabel, dragHost;

// Split View divider dragging state.
static bool draggingSplit = false;
static float splitDividerX = 0.f;
static float splitHoverAlpha = 0.f;

static ComPtr<ICoreWebView2Environment> env;
static ComPtr<ICoreWebView2Controller> controller, splitController, peekController;
static ComPtr<ICoreWebView2> web, splitWeb, peekWeb;
static RawImage previewData[2]; // blurred stand-ins for the primary and split pages while a modal is open
static bool previewDirty = false;
static RawImage wallData;
static bool wallDirty = false;
static bool covering = false; // a tab that is opening again shows its picture
static RawImage coverData;
static bool creating = false, creatingSplit = false, creatingPeek = false;
static bool initializing = false, reveal = true;
static int pendingCaptures = 0;
static U blurToken = 0;
static bool isViewSuspended = false;

// High-refresh QPC animation state (0% idle CPU when settled).
static LARGE_INTEGER qpcFreq{};
static double lastQpcSec = 0.0;
static bool animEnabled = true, animActive = false, animAgain = false, modalClosing = false;
static Spring sideSpring{SIDE_W, 0.f, SIDE_W, 420.f, 40.f, 0.35f};
static Spring topBarSpring{0.f, 0.f, 0.f, 460.f, 40.f, 0.25f};
static Spring modalSpring{0.f, 0.f, 0.f, 480.f, 38.f, 0.004f};
static Spring rowSpring{0.f, 0.f, 0.f, 480.f, 38.f, 0.003f};
static Spring tabPillSpring{0.f, 0.f, 0.f, 460.f, 38.f, 0.25f};
static Spring popSpring{0.f, 0.f, 0.f, 620.f, 44.f, 0.004f};
static vector<Spring> hTabWidthSprings;
static Spring settingsCatSpring{0.f, 0.f, 0.f, 520.f, 42.f, 0.004f};
static bool tabPillValid = false;
static int lastTabLayoutMode = 0;
static float spaceBlend = 1.f;
static int prevColorSpace = 0;
static float favHover[8] = {};
static float trafficHover = 0.f;
static float breathPhase = 0.f;
static int breathsLeft = 0;
static bool caretOn = true;
static bool systemLoop = false; // Windows is moving or resizing the window
static bool animDirty = false; // a repaint is owed on the next animation frame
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
static bool effectiveAnim() { return animEnabled && !settingsState.reducedMotion; }

// Values that ease towards a target, keyed by what they animate. One that is not asked for during a frame is
// forgotten, so whatever appears later starts again at `from`.
enum class Ease : U { Toggle = 1, Segment, Thumb, Group, Page, RowY, RowIn, RowHover, DragShift };
struct Glide {
    U key;
    float pos, target;
    bool used;
};
// Position, rounding and holes of one page window. WebView2 relayouts are expensive, so only changes are applied.
struct PaneState {
    RECT at{};
    vector<int> shape;
};
static PaneState panelState; // of `panel`, which changes with the tab

static vector<Glide> glides;
static float glide(Ease kind, U id, float target, float from) {
    if (!effectiveAnim())
        return target;
    const U key = U(kind) << 56 ^ id;
    for (auto &g : glides)
        if (g.key == key) {
            g.target = target;
            g.used = true;
            return g.pos;
        }
    glides.push_back({key, from, target, true});
    return from;
}
static float glide(Ease kind, U id, float target) { return glide(kind, id, target, target); }
static bool glidesMoving() {
    return std::any_of(glides.begin(), glides.end(), [](const Glide &g) { return g.pos != g.target; });
}
static void stepGlides(float dt) {
    const float k = 1.f - expf(-17.f * dt);
    for (auto &g : glides) {
        g.pos += (g.target - g.pos) * k;
        if (std::abs(g.target - g.pos) < 0.004f)
            g.pos = g.target;
    }
}
static void endGlideFrame() {
    glides.erase(std::remove_if(glides.begin(), glides.end(), [](const Glide &g) { return !g.used; }), glides.end());
    for (auto &g : glides)
        g.used = false;
}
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
static double hexCopiedUntilSec = 0.0, urlCopiedUntilSec = 0.0;
static U copiedTab = 0;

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
static bool popoverOpen() { return shieldOpen || downloadsOpen || contextOpen; }
static bool isSettingsUrl(const wstring &u) { return u == L"gl://settings"; }
static bool settingsTabActive() { return current() && isSettingsUrl(tabs[selected].url); }
// The Settings page is on screen and takes the input.
static bool settingsOpen() { return !mode && !taken && settingsTabActive(); }
static bool chromeShown() { return sidebar || (autoRevealing && settingsState.sidebarAutoReveal); }
// The native EDIT that owns the keyboard, or null when no text field is on screen.
static HWND activeField() {
    if (mode)
        return edit;
    return findOpen ? findEdit : nullptr;
}
static bool compactFloatPillVisible() {
    return isSidebarLayout() && settingsState.compactFloatUrl && !sidebar && !autoRevealing && !mode && !findOpen;
}
// Neither maximised nor snapped, so Windows rounds the corners.
static bool windowFloating() { return !IsZoomed(win) && !IsWindowArranged(win); }
static float cardRadius() { return chromeShown() ? activeCornerRadius() : windowFloating() ? 7.f : 0.f; }
// Page area in DIPs, shared by the native panels and everything painted around them.
static RectF cardRect(bool viewport = false) {
    float pad = activeCardPadding(), top = pad;
    // Transient chrome clips the live child HWND instead of resizing Chromium every frame.
    if (viewport && !sidebar) {
        if (findOpen && !mode)
            top = pad + 40.f;
        else if (!isHorizontal() && settingsState.compactFloatUrl)
            top = pad + 32.f;
        return {pad, top, std::max(1.f, width - 2*pad), std::max(1.f, height - top - pad)};
    }
    if (isHorizontal())
        top = findOpen && !mode ? topBarSpring.pos + 40.f + pad * 0.5f : std::max(pad, topBarSpring.pos);
    else if (findOpen && !mode)
        top = 40.f + pad;
    else if (compactFloatPillVisible())
        top = 32.f + pad;
    else
        top = pad + (std::max(pad, TOP_GRAB) - pad) * topEdgeSpring.pos;
    float left = isHorizontal() || isRightSidebar() ? pad : side;
    float right = isRightSidebar() ? width - side : width - pad;
    return {left, top, std::max(1.f, right - left), std::max(1.f, height - top - pad)};
}
// Splits a page area into the primary and secondary panes.
static void splitPanes(const RectF &card, RectF &a, RectF &b) {
    float avail = std::max(2.f, card.Width - SPLIT_GAP);
    a = b = card;
    a.Width = std::max(1.f, avail * float(std::clamp(splitRatio, 25, 75)) / 100.f);
    b.X = a.GetRight() + SPLIT_GAP;
    b.Width = std::max(1.f, avail - a.Width);
}
static RectF pixelAligned(const RectF &r) {
    return {px(r.X) / dpi, px(r.Y) / dpi, (px(r.GetRight()) - px(r.X)) / dpi, (px(r.GetBottom()) - px(r.Y)) / dpi};
}
static float peekRadius() {
    return px(std::clamp(activeCornerRadius() + 3.f, 10.f, 18.f)) / dpi;
}
// Room at the left of the sheet for two floating controls.
static RectF peekRect() {
    RectF c = cardRect();
    float w = std::max(80.f, std::min({c.Width - 68.f, c.Width * 0.84f, 1180.f}));
    float h = std::max(90.f, c.Height - std::clamp(c.Height * 0.10f, 26.f, 92.f));
    return pixelAligned({c.X + std::max(48.f, (c.Width - w) * 0.5f), c.Y + (c.Height - h) * 0.5f, w, h});
}
static void kickAnim();
// Repaints at the monitor's pace, however fast the mouse reports. WM_PAINT covers the loops pump() does not run.
static void redraw() {
    if (!win)
        return;
    if (systemLoop || minimized || !IsWindowVisible(win)) {
        InvalidateRect(win, nullptr, FALSE);
    } else {
        animDirty = true;
        kickAnim();
    }
}
static void enqueue(Event e) { queue.push_back(std::move(e)); }
static void sendSetting(const wstring &kv) { enqueue(Event(37, 0, kv)); }
static void sendSetting(int SettingsState::*field) {
    for (const auto &e : kIntSettings)
        if (e.field == field)
            sendSetting(wstring(e.key, e.key + strlen(e.key)) + L"=" + std::to_wstring(settingsState.*field));
}
static void setSetting(int SettingsState::*field, int value) {
    for (const auto &e : kIntSettings)
        if (e.field == field)
            settingsState.*field = std::clamp(value, e.lo, e.hi);
    sendSetting(field);
    redraw();
}
static void toggleSetting(bool SettingsState::*field) {
    settingsState.*field = !(settingsState.*field);
    for (const auto &e : kBoolSettings)
        if (e.field == field)
            sendSetting(wstring(e.key, e.key + strlen(e.key)) + (settingsState.*field ? L"=true" : L"=false"));
    redraw();
}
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
// Calls `item` at the start of each array element; skips anything it leaves unread.
template <typename F> static void readJsonArray(const std::string &j, size_t &i, F item) {
    skipWs(j, i);
    if (i >= j.size() || j[i] != '[') {
        skipJsonVal(j, i);
        return;
    }
    ++i;
    while (true) {
        skipWs(j, i);
        if (i >= j.size() || j[i] == ']')
            break;
        size_t before = i;
        if (j[i] != ',')
            item();
        if (i == before)
            ++i;
    }
    ++i;
}
template <typename F> static void readJsonObject(const std::string &j, size_t &i, F field) {
    skipWs(j, i);
    if (i >= j.size() || j[i] != '{')
        return;
    ++i;
    std::string key;
    while (true) {
        skipWs(j, i);
        if (i < j.size() && j[i] == ',')
            ++i;
        if (!readJsonStr(j, i, key))
            break;
        skipWs(j, i);
        if (i >= j.size() || j[i] != ':')
            break;
        ++i;
        field(key);
    }
    if (i < j.size() && j[i] == '}')
        ++i;
}
static void parseSettingsJson(const std::string &j) {
    size_t i = 0;
    auto readHosts = [&](vector<wstring> &dst) {
        dst.clear();
        readJsonArray(j, i, [&] {
            std::string item;
            if (readJsonStr(j, i, item) && !item.empty())
                dst.push_back(wide(reinterpret_cast<Bytes>(item.data()), item.size()));
        });
    };
    readJsonObject(j, i, [&](const std::string &key) {
        for (const auto &e : kIntSettings) {
            int v = 0;
            if (key == e.key && readJsonInt(j, i, v)) {
                settingsState.*e.field = std::clamp(v, e.lo, e.hi);
                return;
            }
        }
        for (const auto &e : kBoolSettings)
            if (key == e.key && readJsonBool(j, i, settingsState.*e.field))
                return;
        if (key == "bg_colors") {
            settingsState.bgColors.clear();
            readJsonArray(j, i, [&] {
                std::string item;
                DWORD rgb = 0;
                if (readJsonStr(j, i, item) && parseHexRGB(item, rgb) && settingsState.bgColors.size() < 4)
                    settingsState.bgColors.push_back(rgb);
            });
        } else if (key == "bg_points") {
            settingsState.bgPoints.clear();
            readJsonArray(j, i, [&] {
                int n;
                if (readJsonInt(j, i, n) && settingsState.bgPoints.size() < 8)
                    settingsState.bgPoints.push_back(std::clamp(n, 0, 1000));
            });
        } else if (key == "allowlist") {
            readHosts(settingsState.allowlist);
        } else if (key == "night_shade_hosts") {
            readHosts(settingsState.nightShadeHosts);
        } else if (key == "zooms") {
            settingsState.zooms.clear();
            readJsonArray(j, i, [&] {
                std::string host;
                int pct = 100;
                readJsonObject(j, i, [&](const std::string &k) {
                    if (!(k == "host" && readJsonStr(j, i, host)) && !(k == "pct" && readJsonInt(j, i, pct)))
                        skipJsonVal(j, i);
                });
                if (!host.empty())
                    settingsState.zooms.push_back(
                        {wide(reinterpret_cast<Bytes>(host.data()), host.size()), std::clamp(pct, 50, 200)});
            });
        } else {
            skipJsonVal(j, i);
        }
    });
}

static void layout();
static void layoutPanelOnly();
static bool runAccelerator(UINT k);
static void palette(int kind);
static void suggestions();
static void updateView();
static void targetView();
static void targetSplitView();
static void releaseSplitView();
static void openPeek(const wstring &url);
static void closePeek();
static void openFind();
static void closeFind();
static void runFind(bool forward = true, bool reset = false);
static void applyZoomForActive(int pct = -1);
static void applyNightShade(ICoreWebView2 *v, const wstring &url);
static bool copyTextToClipboard(const wstring &text);
static void blurPage();
static void restoreFocus();
static void nav(int k);
static void renderChrome();
static void tickAnim();
static void resetModalShadow();
static void releaseDrawCache();
static void syncMemoryTarget();
static void toggleAudioMute(int tab);
static void goHistory(int dir);
constexpr int ACT_WEB_COMMAND = 301, ACT_WEB_GLANCE = 302, ACT_SUBMENU = 303, ACT_MENU_BACK = 304;
static ComPtr<ICoreWebView2Deferral> menuDeferral;
static ComPtr<ICoreWebView2ContextMenuRequestedEventArgs> menuRequest;
static void openContextMenu(float x, float y, vector<ContextItem> items);
static void openSpaceContextMenu(int spaceIdx, float x, float y);
static void closeContextMenu();
static bool closeTopOverlay();
static void keyEvent(UINT key) {
    bool shift = GetKeyState(VK_SHIFT) < 0;
    enqueue(Event(40, key + (shift ? 256 : 0)));
}
static void report(const wchar_t *message) {
    failed = true;
    loading = false;
    errorText = message;
    if (panel)
        ShowWindow(panel, SW_HIDE);
    redraw();
}
