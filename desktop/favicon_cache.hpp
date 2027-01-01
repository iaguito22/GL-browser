#pragma once
#include "host.hpp"
#include <list>
#include <unordered_map>
#include <unordered_set>

static constexpr size_t FAVICON_CACHE_MAX = 48;
static constexpr int FAVICON_PX = 32;

static wstring faviconPath(const wstring &dir, const wstring &key) {
    wchar_t hex[32] = {};
    swprintf_s(hex, L"\\%016llx.png", static_cast<unsigned long long>(fnv1a64(utf8(key))));
    return dir + hex;
}

static void releaseFaviconCache() {
    ui->favLru.clear();
    ui->favIndex.clear();
    ui->favMissing.clear();
}

static void putFaviconInLru(const wstring &key, int w, int h, vector<uint32_t> pixels) {
    if (w <= 0 || h <= 0 || pixels.empty())
        return;
    ui->favMissing.erase(key);
    auto it = ui->favIndex.find(key);
    if (it != ui->favIndex.end()) {
        it->second->w = w;
        it->second->h = h;
        it->second->pixels = std::move(pixels);
        it->second->bmp.Reset();
        it->second->gpuGen = 0;
        ui->favLru.splice(ui->favLru.begin(), ui->favLru, it->second);
        return;
    }
    if (ui->favLru.size() >= FAVICON_CACHE_MAX) {
        ui->favIndex.erase(ui->favLru.back().host);
        ui->favLru.pop_back();
    }
    FaviconEntry entry;
    entry.host = key;
    entry.w = w;
    entry.h = h;
    entry.pixels = std::move(pixels);
    ui->favLru.push_front(std::move(entry));
    ui->favIndex[key] = ui->favLru.begin();
}

static ID2D1Bitmap1 *ensureFaviconBitmap(FaviconEntry &entry) {
    if (entry.bmp && entry.gpuGen == ui->gpu.gpuGen)
        return entry.bmp.Get();
    entry.bmp.Reset();
    auto *b = ui->gpu.uploadBitmap(nullptr, entry.w, entry.h, entry.pixels.data(), entry.bmp);
    if (b)
        entry.gpuGen = ui->gpu.gpuGen;
    return b;
}

static ID2D1Bitmap1 *lookupFavicon(const wstring &rawHost) {
    if (rawHost.empty())
        return nullptr;
    wstring key = lowerW(rawHost);
    if (auto it = ui->favIndex.find(key); it != ui->favIndex.end()) {
        ui->favLru.splice(ui->favLru.begin(), ui->favLru, it->second);
        return ensureFaviconBitmap(*it->second);
    }
    if (ui->favMissing.count(key))
        return nullptr;
    if (!folder.empty()) {
        wstring path = faviconPath(folder + L"\\favicons", key);
        if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
            int w = 0, h = 0;
            vector<uint32_t> px;
            if (decodeFilePBGRA(ui->gpu.wicFactory(), path.c_str(), FAVICON_PX, FAVICON_PX, w, h, px)) {
                putFaviconInLru(key, w, h, std::move(px));
                return ensureFaviconBitmap(*ui->favLru.begin());
            }
        }
    }
    ui->favMissing.insert(std::move(key));
    return nullptr;
}

static void cacheFaviconStream(const wstring &rawHost, IStream *stream) {
    if (rawHost.empty() || !stream)
        return;
    int w = 0, h = 0;
    vector<uint32_t> px;
    if (!decodeStreamPBGRA(ui->gpu.wicFactory(), stream, FAVICON_PX, FAVICON_PX, false, w, h, px))
        return;
    wstring key = lowerW(rawHost);
    if (!folder.empty()) {
        wstring dir = folder + L"\\favicons";
        CreateDirectoryW(dir.c_str(), nullptr);
        savePngPBGRA(ui->gpu.wicFactory(), faviconPath(dir, key).c_str(), w, h, px.data());
    }
    putFaviconInLru(key, w, h, std::move(px));
    redraw();
}
