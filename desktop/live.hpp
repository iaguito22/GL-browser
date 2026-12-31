#pragma once

// A profile has one volatile session shared by its windows. Each process owns its
// STA and controllers. Serialize Blood model updates, never the idle message loop.
namespace live {
constexpr UINT changed = WM_APP + 53;
constexpr size_t capacity = 64u << 20;
struct Window {
    HWND hwnd;
    DWORD pid;
    U primary, split;
    Playback incoming;
};
struct Model {
    U revision, size;
    bool subpixel, configured;
    Window windows[64];
    unsigned char json[capacity];
};
static HANDLE mapping, mutex;
static Model *model;
static Window *self;
static U seen;
static bool locked;
static void lock() {
    if (!locked) {
        DWORD result = WaitForSingleObject(mutex, INFINITE);
        if (result != WAIT_OBJECT_0 && result != WAIT_ABANDONED)
            ExitProcess(3);
        locked = true;
    }
    for (auto &slot : model->windows) {
        DWORD pid = 0;
        if (slot.hwnd && (!GetWindowThreadProcessId(slot.hwnd, &pid) || pid != slot.pid))
            slot = {};
    }
}
static void unlock() {
    if (locked)
        ReleaseMutex(mutex);
    locked = false;
}
static bool open(HANDLE file) {
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(file, &info))
        return false;
    auto key = L"Local\\GL.browser.1." + std::to_wstring(info.dwVolumeSerialNumber) + L"." +
               std::to_wstring((U(info.nFileIndexHigh) << 32) | info.nFileIndexLow);
    mutex = CreateMutexW(nullptr, FALSE, (key + L".lock").c_str());
    mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE | SEC_RESERVE, 0,
                                 sizeof(Model), key.c_str());
    if (!mutex || !mapping)
        return false;
    model = static_cast<Model *>(MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, sizeof(Model)));
    if (!model || !VirtualAlloc(model, offsetof(Model, json), MEM_COMMIT, PAGE_READWRITE))
        return false;
    lock();
    for (auto &slot : model->windows) {
        if (!slot.hwnd) {
            self = &slot;
            slot.hwnd = win;
            slot.pid = GetCurrentProcessId();
            return true;
        }
    }
    unlock();
    return false;
}
static Window *other(U tab) {
    if (tab)
        for (auto &slot : model->windows)
            if (&slot != self && slot.hwnd && (tab == slot.primary || tab == slot.split))
                return &slot;
    return nullptr;
}
static void notify() {
    for (auto &slot : model->windows)
        if (&slot != self && slot.hwnd)
            PostMessageW(slot.hwnd, changed, 0, 0);
}
static void close() {
    *self = {};
    notify();
    unlock();
    UnmapViewOfFile(model);
    CloseHandle(mapping);
    CloseHandle(mutex);
}
static void sendPosition(Window &to, ICoreWebView2 *view, U tab, bool muted);
static void receivePosition() {
    const auto p = std::exchange(self->incoming, Playback{});
    if (p.tab && p.tab == owner && p.url == fnv1a64(utf8(address))) {
        pendingPlayback = p;
        if (web && !loading)
            applyPlayback(web.Get());
    }
}
static void releaseForeignViews() {
    if (auto *peer = other(owner); peer && web) {
        sendPosition(*peer, web.Get(), owner, audioMuted);
        releaseView();
        forgetTab(owner);
        owner = 0;
    }
    if (auto *peer = other(splitTabId); peer && splitWeb) {
        sendPosition(*peer, splitWeb.Get(), splitTabId, false);
        releaseSplitView();
    }
    for (size_t i = kept.size(); i-- > 0;) {
        if (auto *peer = other(kept[i].tab)) {
            sendPosition(*peer, kept[i].web.Get(), kept[i].tab, kept[i].muted);
            forgetTab(kept[i].tab);
            closeKept(i);
        }
    }
    dropMemories([](const PageMemory &m) { return other(m.tab) != nullptr; });
    if (other(peekOwner))
        releasePeek();
}
} // namespace live

extern "C" U gl_pending() {
    using namespace live;
    receivePosition();
    if (seen != model->revision) {
        releaseForeignViews();
        if (contextOpen && !menuRequest)
            closeContextMenu(); // indices in an open menu belong to the previous model
    }
    return seen != model->revision && model->size <= capacity ? model->size : 0;
}
extern "C" void gl_read_shared(unsigned char *out, size_t n) {
    using namespace live;
    if (n == model->size && n <= capacity) {
        memcpy(out, model->json, n);
        seen = model->revision;
    }
}
extern "C" bool gl_share(Bytes json, size_t n) {
    using namespace live;
    if (!n || n > capacity || !VirtualAlloc(model->json, n, MEM_COMMIT, PAGE_READWRITE))
        return false;
    memcpy(model->json, json, n);
    model->size = n;
    seen = ++model->revision;
    notify();
    return true;
}

// Only explicit tab selection can take a page from a different window.
// Title changes, restore, closing a neighbour and remote updates cannot.
extern "C" U gl_claim(U tab, U split, bool take, bool takeSplit) {
    using namespace live;
    auto claim = [](U id, bool explicitChoice) -> U {
        if (auto *peer = other(id)) {
            if (!explicitChoice)
                return 0;
            if (peer->primary == id)
                peer->primary = 0;
            if (peer->split == id)
                peer->split = 0;
        }
        return id;
    };
    self->primary = taken && !take && current() && tabs[selected].id == tab ? 0 : claim(tab, take);
    self->split = self->primary ? claim(split, takeSplit) : 0;
    taken = tab && !self->primary;
    return (taken ? 1 : 0) | (split && !self->split ? 2 : 0);
}
