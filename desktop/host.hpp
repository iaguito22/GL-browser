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

using namespace Microsoft::WRL;
using namespace Gdiplus;
using std::vector;
using std::wstring;
using U = uint64_t;
using Bytes = const unsigned char *;
extern "C" bool lumen_blocked(Bytes, size_t);

static wstring wide(Bytes b, size_t n) {
    if (!n)
        return {};
    auto p = reinterpret_cast<const char *>(b);
    wstring s(MultiByteToWideChar(CP_UTF8, 0, p, int(n), nullptr, 0), 0);
    MultiByteToWideChar(CP_UTF8, 0, p, int(n), s.data(), int(s.size()));
    return s;
}
static std::string utf8(const wstring &s) {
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
static HBRUSH field;
static HFONT editFont;
static ULONG_PTR token;
static float dpi = 1, width, height, side = 248, offset = 0, limit = 0;
static int space, selected, mode, choice, hover = -1, mx = -1, my = -1;
static bool sidebar = true, blocking = true, folded, paused, loading, canBack, canForward, failed;
static bool glass;
static vector<Page> tabs, favs, spaces, recent;
static vector<Hit> hits;
static std::deque<Event> queue;
static wstring folder, address, errorText;
static U owner, epoch, restoreY, blockedCount;
static ComPtr<ICoreWebView2Environment> env;
static ComPtr<ICoreWebView2Controller> controller;
static ComPtr<ICoreWebView2> web;
static std::unique_ptr<Bitmap> preview, wall;
static bool creating, initializing, pendingBlur, reveal = true;
static U blurToken;
static int px(float n) { return int(std::round(n * dpi)); }
static bool current() { return selected >= 0 && selected < int(tabs.size()); }
static void redraw() { InvalidateRect(win, nullptr, FALSE); }
static void enqueue(Event e) { queue.push_back(std::move(e)); }
static void layout();
static void palette(int kind);
static void suggestions();
static void updateView();
static void targetView();
static void paint(HWND);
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
