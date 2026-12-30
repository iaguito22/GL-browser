#pragma once
#include "host.hpp"
#include <list>
#include <unordered_map>

// Small 32x32 max GDI+ LRU RAM cache (max 48 icons, ~200 KB total!)
// plus persistent disk cache under <LUMEN_HOME>\favicons\.
struct FaviconEntry {
    wstring host;
    std::unique_ptr<Bitmap> bmp;
};

static constexpr size_t FAVICON_CACHE_MAX = 48;
static constexpr int FAVICON_PX = 32;
static std::list<FaviconEntry> favLru;
static std::unordered_map<wstring, std::list<FaviconEntry>::iterator> favIndex;
static std::unordered_map<wstring, bool> favMissing;
static CLSID pngEncoderClsid{};
static bool pngEncoderReady = false;

static bool ensurePngEncoder() {
    if (pngEncoderReady)
        return true;
    UINT num = 0, sz = 0;
    if (GetImageEncodersSize(&num, &sz) != Ok || !sz)
        return false;
    std::vector<BYTE> buf(sz);
    auto *info = reinterpret_cast<ImageCodecInfo *>(buf.data());
    if (GetImageEncoders(num, sz, info) != Ok)
        return false;
    for (UINT i = 0; i < num; i++) {
        if (info[i].MimeType && wcscmp(info[i].MimeType, L"image/png") == 0) {
            pngEncoderClsid = info[i].Clsid;
            pngEncoderReady = true;
            return true;
        }
    }
    return false;
}

static wstring faviconDir() {
    if (folder.empty())
        return {};
    return folder + L"\\favicons";
}

static wstring faviconPathForHost(const wstring &host) {
    auto dir = faviconDir();
    if (dir.empty())
        return {};
    U h = fnv1a64(utf8(lowerW(host)));
    wchar_t hex[32] = {};
    swprintf_s(hex, L"\\%016llx.png", static_cast<unsigned long long>(h));
    return dir + hex;
}

static size_t cachedFaviconCount() { return favLru.size(); }

static void releaseFaviconCache() {
    favLru.clear();
    favIndex.clear();
    favMissing.clear();
}

static void putFaviconInLru(const wstring &key, std::unique_ptr<Bitmap> bmp) {
    if (!bmp)
        return;
    auto it = favIndex.find(key);
    if (it != favIndex.end()) {
        it->second->bmp = std::move(bmp);
        favLru.splice(favLru.begin(), favLru, it->second);
        favMissing.erase(key);
        return;
    }
    if (favLru.size() >= FAVICON_CACHE_MAX) {
        auto last = favLru.end();
        --last;
        favIndex.erase(last->host);
        favLru.pop_back();
    }
    favLru.push_front({key, std::move(bmp)});
    favIndex[key] = favLru.begin();
    favMissing.erase(key);
}

static std::unique_ptr<Bitmap> normalizeFavicon(Bitmap &src) {
    if (src.GetLastStatus() != Ok || src.GetWidth() == 0 || src.GetHeight() == 0)
        return nullptr;
    int sw = int(src.GetWidth()), sh = int(src.GetHeight());
    int tw = std::min(FAVICON_PX, std::max(1, sw));
    int th = std::min(FAVICON_PX, std::max(1, sh));
    auto out = std::make_unique<Bitmap>(tw, th, PixelFormat32bppPARGB);
    Graphics g(out.get());
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.Clear(Color(0));
    g.DrawImage(&src, Rect(0, 0, tw, th), 0, 0, sw, sh, UnitPixel);
    return out;
}

static Bitmap *lookupFavicon(const wstring &rawHost) {
    if (rawHost.empty())
        return nullptr;
    wstring key = lowerW(rawHost);
    auto it = favIndex.find(key);
    if (it != favIndex.end()) {
        favLru.splice(favLru.begin(), favLru, it->second);
        return it->second->bmp.get();
    }
    if (favMissing.find(key) != favMissing.end())
        return nullptr;
    wstring path = faviconPathForHost(key);
    if (!path.empty() && GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
        Bitmap disk(path.c_str());
        auto norm = normalizeFavicon(disk);
        if (norm) {
            auto *raw = norm.get();
            putFaviconInLru(key, std::move(norm));
            return raw;
        }
    }
    favMissing[key] = true;
    return nullptr;
}

static void cacheFaviconStream(const wstring &rawHost, IStream *stream) {
    if (rawHost.empty() || !stream)
        return;
    LARGE_INTEGER zero{};
    stream->Seek(zero, STREAM_SEEK_SET, nullptr);
    Bitmap src(stream);
    auto norm = normalizeFavicon(src);
    if (!norm)
        return;
    wstring key = lowerW(rawHost);
    // Persist tiny PNG copy under <LUMEN_HOME>\favicons\ (best effort).
    auto dir = faviconDir();
    if (!dir.empty() && ensurePngEncoder()) {
        CreateDirectoryW(dir.c_str(), nullptr);
        auto path = faviconPathForHost(key);
        if (!path.empty())
            norm->Save(path.c_str(), &pngEncoderClsid, nullptr);
    }
    putFaviconInLru(key, std::move(norm));
    redraw();
}
