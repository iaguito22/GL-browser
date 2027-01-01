#pragma once
#include "host.hpp"
#include <shellapi.h>

namespace downloads {

struct Item {
    int id = 0;
    wstring filename;
    wstring url;
    wstring path;
    int64_t received = 0;
    int64_t total = -1;
    int state = 0; // 0=in progress, 1=interrupted, 2=completed
    bool resumable = false, cancelled = false;
    const wchar_t *error = nullptr;
    ComPtr<ICoreWebView2DownloadOperation> op;
    FILETIME started{}, lastWrite{};
    ULONGLONG stableSince = 0;
    bool saved = false;
    bool active() const { return state == 0 && !saved; }
    bool finalizing() const { return active() && total >= 0 && received >= total; }
    bool finished() const { return !active() && !resumable; }
};

static vector<Item> items;
static int nextId = 1;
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
        for (auto &w : windows) {
            WindowScope scope(w.get());
            redraw();
        }
    }
}

static int findIndex(int id) {
    for (int i = 0; i < int(items.size()); i++)
        if (items[i].id == id)
            return i;
    return -1;
}

static bool anyActive() {
    for (const auto &it : items)
        if (it.active())
            return true;
    return false;
}

static float aggregateProgress() {
    int64_t rec = 0, tot = 0;
    int active = 0;
    bool known = true;
    for (const auto &it : items) {
        if (!it.active())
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

static void pulse(int id) {
    ui->downloadClicked = id;
    if (effectiveAnim()) {
        ui->downloadPulse.snap(0);
        ui->downloadPulse.vel = 38.f;
        kickAnim();
    }
}

static void refresh(int id, ICoreWebView2DownloadOperation *op, bool stateChanged) {
    int index = findIndex(id);
    if (index < 0)
        return;
    auto &item = items[index];
    INT64 bytes = 0;
    if (SUCCEEDED(op->get_BytesReceived(&bytes)))
        item.received = bytes;
    if (SUCCEEDED(op->get_TotalBytesToReceive(&bytes)))
        item.total = bytes;
    COREWEBVIEW2_DOWNLOAD_STATE state{};
    if (SUCCEEDED(op->get_State(&state)) && (stateChanged || item.state != int(state))) {
        stateChanged = true;
        item.state = int(state);
        if (item.state != 0 || item.received != item.total) {
            item.saved = false;
            item.stableSince = 0;
        }
        BOOL canResume = FALSE;
        COREWEBVIEW2_DOWNLOAD_INTERRUPT_REASON reason{};
        if (state == COREWEBVIEW2_DOWNLOAD_STATE_INTERRUPTED) {
            op->get_InterruptReason(&reason);
            op->get_CanResume(&canResume);
        }
        item.cancelled = reason == COREWEBVIEW2_DOWNLOAD_INTERRUPT_REASON_USER_CANCELED;
        item.resumable = canResume && !item.cancelled;
        LPWSTR path = nullptr;
        if (SUCCEEDED(op->get_ResultFilePath(&path)) && path && *path) {
            item.path = path;
            item.filename = baseName(item.path);
        }
        CoTaskMemFree(path);
        if (item.finished() && !item.saved) {
            item.op.Reset();
        }
        if (!item.active()) {
            for (auto &w : windows) {
                if (w->downloadNotice != id)
                    continue;
                w->downloadNotice = 0;
                for (const auto &other : items)
                    if (other.active()) {
                        w->downloadNotice = other.id;
                        break;
                    }
            }
        }
        if (state == COREWEBVIEW2_DOWNLOAD_STATE_COMPLETED)
            for (auto &w : windows) {
                WindowScope scope(w.get());
                pulse(id);
            }
    }
    maybeRedraw(stateChanged);
}

// WebView2 can keep reporting IN_PROGRESS after the destination is closed.
// Report only the on-disk status. Only COMPLETED permits launching the file.
static bool savedOnDisk(Item &item, ULONGLONG now) {
    if (!item.finalizing() || item.total <= 0 || item.received != item.total || item.path.empty()) {
        item.stableSince = 0;
        return false;
    }
    HANDLE file = CreateFileW(item.path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING,
                              FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    BY_HANDLE_FILE_INFORMATION info{};
    bool valid = file != INVALID_HANDLE_VALUE && GetFileInformationByHandle(file, &info) &&
        !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) &&
        CompareFileTime(&info.ftLastWriteTime, &item.started) >= 0 &&
        ((uint64_t(info.nFileSizeHigh) << 32) | info.nFileSizeLow) == uint64_t(item.total);
    if (file != INVALID_HANDLE_VALUE)
        CloseHandle(file);
    if (!valid) {
        item.stableSince = 0;
        return false;
    }
    if (!item.stableSince || CompareFileTime(&info.ftLastWriteTime, &item.lastWrite)) {
        item.stableSince = now;
        item.lastWrite = info.ftLastWriteTime;
    }
    return now - item.stableSince >= 2500;
}

// Downloads are shared across windows. Keep polling if the initiating window closes.
static void poll() {
    if (!anyActive()) {
        KillTimer(ui->win, TIMER_DOWNLOAD);
        return;
    }
    static ULONGLONG lastPoll = 0;
    const auto now = GetTickCount64();
    if (now - lastPoll < 400)
        return;
    lastPoll = now;
    vector<int> active;
    for (const auto &item : items)
        if (item.active() && item.op)
            active.push_back(item.id);
    for (int id : active) {
        int idx = findIndex(id);
        if (idx < 0 || !items[idx].op)
            continue;
        auto op = items[idx].op;
        refresh(id, op.Get(), false);
        idx = findIndex(id);
        if (idx >= 0 && savedOnDisk(items[idx], now)) {
            items[idx].saved = true;
            refresh(id, op.Get(), true);
        }
    }
}

static void attach(ICoreWebView2 *v) {
    if (!v)
        return;
    ComPtr<ICoreWebView2_4> v4;
    if (FAILED(v->QueryInterface(IID_PPV_ARGS(&v4))) || !v4)
        return;
    EventRegistrationToken tok{};
    v4->add_DownloadStarting(
        routed<ICoreWebView2DownloadStartingEventHandler>(
            [](ICoreWebView2 *, ICoreWebView2DownloadStartingEventArgs *args) -> HRESULT {
                ComPtr<ICoreWebView2DownloadOperation> op;
                if (FAILED(args->get_DownloadOperation(&op)) || !op)
                    return S_OK;
                // Suppress default Edge download flyout so GL-browser's Downloads Popover is the single UI.
                args->put_Handled(TRUE);

                Item it;
                GetSystemTimeAsFileTime(&it.started);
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
                const int id = it.id;
                items.insert(items.begin(), std::move(it));
                // Cap history without ever evicting an active or paused transfer.
                if (items.size() > 32) {
                    auto oldest = std::find_if(items.rbegin(), items.rend(), [](auto &i) { return i.finished(); });
                    if (oldest != items.rend())
                        items.erase(std::prev(oldest.base()));
                }
                EventRegistrationToken bt{}, st{};
                op->add_BytesReceivedChanged(Callback<ICoreWebView2BytesReceivedChangedEventHandler>(
                    [id](auto *sender, IUnknown *) -> HRESULT {
                        refresh(id, sender, false);
                        return S_OK;
                    }).Get(), &bt);
                op->add_StateChanged(Callback<ICoreWebView2StateChangedEventHandler>(
                    [id](auto *sender, IUnknown *) -> HRESULT {
                        refresh(id, sender, true);
                        return S_OK;
                    }).Get(), &st);
                for (auto &w : windows)
                    SetTimer(w->win, TIMER_DOWNLOAD, 500, nullptr);
                ui->downloadNotice = id;
                ui->dlFirst = 0;
                if (effectiveAnim())
                    ui->downloadStart = nowSec();
                pulse(id);
                refresh(id, op.Get(), true);
                return S_OK;
            })
            .Get(),
        &tok);
}

// Hits carry stable IDs. New downloads can arrive before the next paint.
static void open(int id, bool reveal) {
    int idx = findIndex(id);
    if (idx < 0 || (items[idx].state != 2 && !(reveal && items[idx].saved)))
        return;
    const auto path = items[idx].path;
    const wchar_t *error = nullptr;
    if (path.empty() || GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        error = L"File not found";
    } else {
        const auto args = L"/select,\"" + path + L"\"";
        auto result = ShellExecuteW(ui->win, nullptr, reveal ? L"explorer.exe" : path.c_str(),
                                    reveal ? args.c_str() : nullptr, nullptr, SW_SHOWNORMAL);
        if (INT_PTR(result) <= 32)
            error = L"Cannot open file";
    }
    idx = findIndex(id);
    if (idx >= 0)
        items[idx].error = error;
    pulse(id);
    maybeRedraw(true);
}

static void control(int id, bool cancel) {
    int idx = findIndex(id);
    if (idx < 0 || !items[idx].op)
        return;
    auto op = items[idx].op;
    if (cancel)
        op->Cancel();
    else if (items[idx].resumable)
        op->Resume();
    else
        op->Pause();
    pulse(id);
    refresh(id, op.Get(), true);
    if (anyActive()) {
        if (!cancel)
            ui->downloadNotice = id;
        SetTimer(ui->win, TIMER_DOWNLOAD, 500, nullptr);
    }
}

static void clearFinished() {
    items.erase(std::remove_if(items.begin(), items.end(), [](const Item &it) { return it.finished(); }),
                items.end());
    maybeRedraw(true);
}

static void releaseAll() {
    items.clear();
}

} // namespace downloads
