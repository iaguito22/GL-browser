#pragma once
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <shlwapi.h>
#include <gdiplus.h>
#include <wrl.h>
#include <WebView2.h>
#include <algorithm>
#include <deque>
#include <vector>
#include <string>
#include <memory>
#include <cmath>
#include <cstdint>

using namespace Microsoft::WRL;
using namespace Gdiplus;
using std::vector;
using std::wstring;
using U = uint64_t;
using Bytes = const unsigned char *;
extern "C" bool lumen_blocked(Bytes, size_t);

constexpr float SIDE_W = 236.f;
constexpr float SIDE_MIN = 8.f;
constexpr UINT_PTR TIMER_SAVE = 31;
constexpr UINT_PTR TIMER_SLEEP = 34;
constexpr UINT_PTR TIMER_BLUR = 35;
constexpr UINT_PTR TIMER_ANIM = 36;
constexpr UINT_PTR TIMER_SCROLL_GUARD = 98;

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
    wstring s(MultiByteToWideChar(CP_UTF8, 0, p, int(n), nullptr, 0), 0);
    MultiByteToWideChar(CP_UTF8, 0, p, int(n), s.data(), int(s.size()));
    return s;
}
static std::string utf8(const wstring &s) {
    if (s.empty())
        return {};
    std::string b(WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr), 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), b.data(), int(b.size()), nullptr, nullptr);
    return b;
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

struct Page {
    wstring name, url, host;
    bool pinned = false;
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

static HWND win, panel, edit;
static HFONT editFont;
static ULONG_PTR token;
static float dpi = 1.f, width = 0.f, height = 0.f, side = SIDE_W, offset = 0.f, limit = 0.f;
static int space = 0, selected = -1, mode = 0, choice = 0, hover = -1, mx = -1, my = -1;
static bool sidebar = true, blocking = true, folded = false, paused = false;
static bool loading = false, canBack = false, canForward = false, failed = false;
static bool glass = false, minimized = false;
static vector<Page> tabs, favs, spaces, recent;
static vector<Hit> hits;
static std::deque<Event> queue;
static wstring folder, address, errorText;
static U owner = 0, epoch = 0, restoreY = 0, blockedCount = 0;
static ComPtr<ICoreWebView2Environment> env;
static ComPtr<ICoreWebView2Controller> controller;
static ComPtr<ICoreWebView2> web;
static std::unique_ptr<Bitmap> preview, wall;
static bool creating = false, initializing = false, pendingBlur = false, reveal = true;
static U blurToken = 0;

// High-refresh QPC animation state (0% idle CPU when settled).
static LARGE_INTEGER qpcFreq{};
static double lastQpcSec = 0.0;
static bool animEnabled = true, animActive = false, modalClosing = false;
static Spring sideSpring{SIDE_W, 0.f, SIDE_W, 420.f, 40.f, 0.35f};
static Spring modalSpring{0.f, 0.f, 0.f, 480.f, 38.f, 0.004f};
static Spring rowSpring{0.f, 0.f, 0.f, 480.f, 38.f, 0.003f};
static Spring tabPillSpring{0.f, 0.f, 0.f, 460.f, 38.f, 0.25f};
static bool tabPillValid = false;
static float spaceBlend = 1.f;
static int prevColorSpace = 0;
static float favHover[8] = {};
static float trafficHover = 0.f;
static float breathPhase = 0.f;
static bool caretOn = true;
static double caretEpoch = 0.0;
static int lastPanelW = -1, lastPanelH = -1;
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
static void redraw() { InvalidateRect(win, nullptr, FALSE); }
static void enqueue(Event e) { queue.push_back(std::move(e)); }
static void trimWorkingSet() {
    SetProcessWorkingSetSize(GetCurrentProcess(), SIZE_T(-1), SIZE_T(-1));
}
static void updateAnimPref() {
    BOOL b = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &b, 0);
    animEnabled = b != FALSE;
}
static void layout();
static void layoutPanelOnly();
static void palette(int kind);
static void suggestions();
static void updateView();
static void targetView();
static void blurPage();
static void paint(HWND);
static void kickAnim();
static void tickAnim();
static void invalidateModalHeader();
static void resetModalShadow();
static void releaseDrawCache();
static void syncMemoryTarget();
static void keyEvent(UINT key) {
    bool shift = GetKeyState(VK_SHIFT) < 0;
    enqueue(Event(40, key + (shift ? 256 : 0)));
}
static bool accelerator(UINT k) {
    return GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0 &&
           (k == 9 || (k >= 49 && k <= 57) || wcschr(L"TLWSRDH", wchar_t(k)));
}
static void report(const wchar_t *message) {
    failed = true;
    loading = false;
    errorText = message;
    ShowWindow(panel, SW_HIDE);
    redraw();
}
