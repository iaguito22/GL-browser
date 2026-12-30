#pragma once
#include "host.hpp"
#include <shellapi.h>

namespace downloads {

struct Item {
    uint64_t id = 0;
    wstring filename;
    wstring url;
    wstring path;
    int64_t received = 0;
    int64_t total = -1;
    int state = 0; // 0=in progress, 1=interrupted, 2=completed
    ComPtr<ICoreWebView2DownloadOperation> op;
};

static vector<Item> items;
static uint64_t nextId = 1;
static ULONGLONG lastRedrawTick = 0;

static wstring baseName(const wstring &p) {
    size_t pos = p.find_last_of(L"\\/");
    return pos == wstring::npos ? p : p.substr(pos + 1);
}

static wstring formatBytes(int64_t b) {
    if (b < 0)
        return L"?";
    wchar_t buf[32] = {};
    if (b < 1024)
        swprintf_s(buf, L"%lld B", static_cast<long long>(b));
    else if (b < 1024 * 1024)
        swprintf_s(buf, L"%.1f KB", double(b) / 1024.0);
    else if (b < 1024LL * 1024 * 1024)
        swprintf_s(buf, L"%.1f MB", double(b) / (1024.0 * 1024.0));
    else
        swprintf_s(buf, L"%.2f GB", double(b) / (1024.0 * 1024.0 * 1024.0));
    return buf;
}

static void maybeRedraw(bool force = false) {
    ULONGLONG now = GetTickCount64();
    if (force || now - lastRedrawTick >= 80) {
        lastRedrawTick = now;
        redraw();
    }
}

static int findIndex(uint64_t id) {
    for (int i = 0; i < int(items.size()); i++)
        if (items[i].id == id)
            return i;
    return -1;
}

static float aggregateProgress() {
    int64_t rec = 0, tot = 0;
    int active = 0;
    bool known = true;
    for (const auto &it : items) {
        if (it.state != 0)
            continue;
        ++active;
        if (it.total <= 0)
            known = false;
        else {
            rec += std::max<int64_t>(0, it.received);
            tot += it.total;
        }
    }
    if (!active)
        return -1.f;
    if (!known || tot <= 0)
        return 0.25f;
    return std::clamp(float(double(rec) / double(tot)), 0.02f, 1.f);
}

static void attach(ICoreWebView2 *v) {
    if (!v)
        return;
    ComPtr<ICoreWebView2_4> v4;
    if (FAILED(v->QueryInterface(IID_PPV_ARGS(&v4))) || !v4)
        return;
    EventRegistrationToken tok{};
    v4->add_DownloadStarting(
        Callback<ICoreWebView2DownloadStartingEventHandler>(
            [](ICoreWebView2 *, ICoreWebView2DownloadStartingEventArgs *args) -> HRESULT {
                ComPtr<ICoreWebView2DownloadOperation> op;
                if (FAILED(args->get_DownloadOperation(&op)) || !op)
                    return S_OK;
                // Suppress default Edge download flyout so GL-browser's Downloads Popover is the single UI.
                args->put_Handled(TRUE);

                Item it;
                it.id = nextId++;
                it.op = op;
                LPWSTR s = nullptr;
                if (SUCCEEDED(args->get_ResultFilePath(&s)) && s) {
                    it.path = s;
                    it.filename = baseName(it.path);
                    CoTaskMemFree(s);
                }
                if (SUCCEEDED(op->get_Uri(&s)) && s) {
                    it.url = s;
                    CoTaskMemFree(s);
                }
                if (it.filename.empty()) {
                    size_t q = it.url.find(L'?');
                    wstring cleanUrl = q == wstring::npos ? it.url : it.url.substr(0, q);
                    it.filename = baseName(cleanUrl);
                    if (it.filename.empty())
                        it.filename = L"Download";
                }
                INT64 tot = 0, rec = 0;
                if (SUCCEEDED(op->get_TotalBytesToReceive(&tot)) && tot > 0)
                    it.total = tot;
                if (SUCCEEDED(op->get_BytesReceived(&rec)))
                    it.received = rec;

                uint64_t id = it.id;
                items.insert(items.begin(), std::move(it));
                if (items.size() > 32)
                    items.pop_back();

                EventRegistrationToken bt{}, st{};
                op->add_BytesReceivedChanged(
                    Callback<ICoreWebView2BytesReceivedChangedEventHandler>(
                        [id](ICoreWebView2DownloadOperation *sender, IUnknown *) -> HRESULT {
                            int idx = findIndex(id);
                            if (idx < 0)
                                return S_OK;
                            INT64 r = 0, t = 0;
                            if (SUCCEEDED(sender->get_BytesReceived(&r)))
                                items[idx].received = r;
                            if (SUCCEEDED(sender->get_TotalBytesToReceive(&t)) && t > 0)
                                items[idx].total = t;
                            maybeRedraw(false);
                            return S_OK;
                        })
                        .Get(),
                    &bt);
                op->add_StateChanged(
                    Callback<ICoreWebView2StateChangedEventHandler>(
                        [id](ICoreWebView2DownloadOperation *sender, IUnknown *) -> HRESULT {
                            int idx = findIndex(id);
                            if (idx < 0)
                                return S_OK;
                            COREWEBVIEW2_DOWNLOAD_STATE ds{};
                            if (SUCCEEDED(sender->get_State(&ds))) {
                                items[idx].state = ds == COREWEBVIEW2_DOWNLOAD_STATE_COMPLETED     ? 2
                                                   : ds == COREWEBVIEW2_DOWNLOAD_STATE_INTERRUPTED ? 1
                                                                                                   : 0;
                                if (items[idx].state != 0)
                                    items[idx].op.Reset();
                            }
                            LPWSTR rp = nullptr;
                            if (SUCCEEDED(sender->get_ResultFilePath(&rp)) && rp) {
                                items[idx].path = rp;
                                items[idx].filename = baseName(items[idx].path);
                                CoTaskMemFree(rp);
                            }
                            maybeRedraw(true);
                            return S_OK;
                        })
                        .Get(),
                    &st);
                maybeRedraw(true);
                return S_OK;
            })
            .Get(),
        &tok);
}

static void openFile(int idx) {
    if (idx < 0 || idx >= int(items.size()) || items[idx].path.empty())
        return;
    ShellExecuteW(win, L"open", items[idx].path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

static void showInFolder(int idx) {
    if (idx < 0 || idx >= int(items.size()) || items[idx].path.empty())
        return;
    wstring arg = L"/select,\"" + items[idx].path + L"\"";
    ShellExecuteW(win, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
}

static void cancel(int idx) {
    if (idx < 0 || idx >= int(items.size()))
        return;
    if (items[idx].op) {
        items[idx].op->Cancel();
        items[idx].op.Reset();
    }
    items[idx].state = 1;
    maybeRedraw(true);
}

static void clearFinished() {
    items.erase(std::remove_if(items.begin(), items.end(), [](const Item &it) { return it.state != 0; }),
                items.end());
    maybeRedraw(true);
}

static void releaseAll() {
    items.clear();
}

} // namespace downloads
