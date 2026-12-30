#pragma once
#include "host.hpp"
#include <list>
#include <unordered_map>
#include <unordered_set>

// 32x32 max WIC + Direct2D LRU RAM cache (max 48 icons, ~200 KB) + disk cache under <LUMEN_HOME>\favicons\.
// CPU PBGRA pixel buffer survives D2DERR_RECREATE_TARGET device resets automatically!
struct FaviconEntry {
    wstring host;
    int w = 0, h = 0;
    vector<uint32_t> pixels;
    ComPtr<ID2D1Bitmap1> bmp;
    uint32_t gpuGen = 0;
};

static constexpr size_t FAVICON_CACHE_MAX = 48;
static constexpr int FAVICON_PX = 32;
static std::list<FaviconEntry> favLru;
static std::unordered_map<wstring, std::list<FaviconEntry>::iterator> favIndex;
static std::unordered_set<wstring> favMissing;

static wstring faviconPath(const wstring &dir, const wstring &key) {
    wchar_t hex[32] = {};
    swprintf_s(hex, L"\\%016llx.png", static_cast<unsigned long long>(fnv1a64(utf8(key))));
    return dir + hex;
}

static size_t cachedFaviconCount() { return favLru.size(); }

static void releaseFaviconCache() {
    favLru.clear();
    favIndex.clear();
    favMissing.clear();
}

static void putFaviconInLru(const wstring &key, int w, int h, vector<uint32_t> pixels) {
    if (w <= 0 || h <= 0 || pixels.empty())
        return;
    favMissing.erase(key);
    auto it = favIndex.find(key);
    if (it != favIndex.end()) {
        it->second->w = w;
        it->second->h = h;
        it->second->pixels = std::move(pixels);
        it->second->bmp.Reset();
        it->second->gpuGen = 0;
        favLru.splice(favLru.begin(), favLru, it->second);
        return;
    }
    if (favLru.size() >= FAVICON_CACHE_MAX) {
        favIndex.erase(favLru.back().host);
        favLru.pop_back();
    }
    FaviconEntry entry;
    entry.host = key;
    entry.w = w;
    entry.h = h;
    entry.pixels = std::move(pixels);
    favLru.push_front(std::move(entry));
    favIndex[key] = favLru.begin();
}

static ID2D1Bitmap1 *ensureFaviconBitmap(FaviconEntry &entry) {
    if (entry.bmp && entry.gpuGen == gpu.gpuGen)
        return entry.bmp.Get();
    entry.bmp.Reset();
    auto *b = gpu.uploadBitmap(nullptr, entry.w, entry.h, entry.pixels.data(), entry.bmp);
    if (b)
        entry.gpuGen = gpu.gpuGen;
    return b;
}

static ID2D1Bitmap1 *lookupFavicon(const wstring &rawHost) {
    if (rawHost.empty())
        return nullptr;
    wstring key = lowerW(rawHost);
    if (auto it = favIndex.find(key); it != favIndex.end()) {
        favLru.splice(favLru.begin(), favLru, it->second);
        return ensureFaviconBitmap(*it->second);
    }
    if (favMissing.count(key))
        return nullptr;
    if (!folder.empty()) {
        wstring path = faviconPath(folder + L"\\favicons", key);
        if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
            int w = 0, h = 0;
            vector<uint32_t> px;
            if (decodeFilePBGRA(gpu.wicFactory(), path.c_str(), FAVICON_PX, FAVICON_PX, w, h, px)) {
                putFaviconInLru(key, w, h, std::move(px));
                return ensureFaviconBitmap(*favLru.begin());
            }
        }
    }
    favMissing.insert(std::move(key));
    return nullptr;
}

static void cacheFaviconStream(const wstring &rawHost, IStream *stream) {
    if (rawHost.empty() || !stream)
        return;
    int w = 0, h = 0;
    vector<uint32_t> px;
    if (!decodeStreamPBGRA(gpu.wicFactory(), stream, FAVICON_PX, FAVICON_PX, false, w, h, px))
        return;
    wstring key = lowerW(rawHost);
    if (!folder.empty()) {
        wstring dir = folder + L"\\favicons";
        CreateDirectoryW(dir.c_str(), nullptr);
        savePngPBGRA(gpu.wicFactory(), faviconPath(dir, key).c_str(), w, h, px.data());
    }
    putFaviconInLru(key, w, h, std::move(px));
    redraw();
}
