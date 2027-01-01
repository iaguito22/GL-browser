#pragma once

// A profile has one UI apartment. Only the serialized Blood model is shared
// between window sessions. WebView2 objects never leave their creating thread.
namespace live {
constexpr UINT changed = WM_APP + 53, openWindow = WM_APP + 54;
static vector<unsigned char> json;
static U revision = 0;
static unsigned requests = 1;
static wstring profileKey;
static HANDLE profileMutex;

static WindowState *other(U tab) {
    if (tab)
        for (auto &w : windows)
            if (w.get() != ui && (tab == w->primary || tab == w->split))
                return w.get();
    return nullptr;
}

static void snapshot(U tab) {
    ComPtr<IStream> stream;
    ui->snapshotTab = tab;
    ui->snapshot.reset();
    ui->snapshotBmp.Reset();
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)))
        return;
    ui->web->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG, stream.Get(),
        routed<ICoreWebView2CapturePreviewCompletedHandler>([tab, stream](HRESULT hr) -> HRESULT {
            if (SUCCEEDED(hr) && ui->snapshotTab == tab &&
                decodeStreamPBGRA(ui->gpu.wicFactory(), stream.Get(), 2048, 2048, false,
                                  ui->snapshot.w, ui->snapshot.h, ui->snapshot.pixels))
                redraw();
            return S_OK;
        }).Get());
}

// Move the same controller into a fresh native child. Its WebView, document,
// media pipeline and event registrations survive both directions of the move.
static void transfer(U tab) {
    if (!tab || ui->owner == tab || keptTab(tab))
        return;
    auto *dest = ui;
    for (auto &source : windows) {
        if (source.get() == dest)
            continue;
        WindowScope scope(source.get());
        if (ui->floater.tab == tab)
            floatStop();
        if (ui->owner == tab && ui->web && !ui->failed) {
            snapshot(tab);
            closeContextMenu();
            if (ui->peekOwner == tab)
                releasePeek();
            leaveView(true);
            ui->owner = 0;
            ui->taken = true;
            redraw();
        }
        auto *k = keptTab(tab);
        if (!k)
            continue;
        auto idx = size_t(k - ui->kept.data());
        HWND pane;
        {
            WindowScope target(dest);
            pane = makePane();
        }
        if (!pane || k->dead || FAILED(k->controller->put_ParentWindow(pane))) {
            if (pane)
                DestroyWindow(pane);
            closeKept(idx);
        } else {
            freePane(k->pane);
            k->pane = pane;
            k->shooting = false;
            k->space = dest->space;
            dest->kept.push_back(std::move(*k));
            ui->kept.erase(ui->kept.begin() + idx);
        }
        forgetTab(tab);
        return;
    }
}
} // namespace live

extern "C" U gl_pending() {
    if (ui->seen == live::revision)
        return 0;
    if (ui->contextOpen && !ui->menuRequest)
        closeContextMenu();
    if (live::other(ui->splitTabId))
        releaseSplitView();
    // A split pane creates its own secondary controller. Never leave a
    // parked copy audible when another window has claimed that tab.
    for (size_t i = ui->kept.size(); i-- > 0;)
        if (live::other(ui->kept[i].tab))
            closeKept(i);
    if (live::other(ui->peekOwner))
        releasePeek();
    dropMemories([](const PageMemory &m) { return live::other(m.tab) != nullptr; });
    return live::json.size();
}

extern "C" void gl_read_shared(unsigned char *out, size_t n) {
    if (n == live::json.size()) {
        memcpy(out, live::json.data(), n);
        ui->seen = live::revision;
    }
}

extern "C" bool gl_share(Bytes json, size_t n) {
    if (!n || n > (64u << 20))
        return false;
    live::json.assign(json, json + n);
    ui->seen = ++live::revision;
    for (auto &w : windows)
        if (w.get() != ui)
            PostMessageW(w->win, live::changed, 0, 0);
    return true;
}

extern "C" U gl_claim(U tab, U split, bool take, bool takeSplit) {
    auto claim = [](U id, bool explicitChoice) -> U {
        if (auto *peer = live::other(id)) {
            if (!explicitChoice)
                return 0;
            if (peer->primary == id)
                peer->primary = 0;
            if (peer->split == id)
                peer->split = 0;
        }
        return id;
    };
    U prevPrimary = ui->primary;
    U prevSplit = ui->split;
    ui->primary = ui->taken && !take && current() && ui->tabs[ui->selected].id == tab ? 0 : claim(tab, take);
    ui->split = ui->primary ? claim(split, takeSplit) : 0;
    ui->taken = tab && !ui->primary;
    if (!ui->taken || ui->snapshotTab != tab) {
        ui->snapshotTab = 0;
        ui->snapshot.reset();
        ui->snapshotBmp.Reset();
    }
    auto releaseToPeer = [](U id) {
        if (!id || id == ui->primary || id == ui->split)
            return;
        auto *from = ui;
        for (auto &w : windows) {
            if (w.get() == from || !w->taken)
                continue;
            WindowScope scope(w.get());
            if (current() && ui->tabs[ui->selected].id == id) {
                enqueue(Event(58, id));
                return;
            }
        }
    };
    releaseToPeer(prevPrimary);
    if (prevSplit != prevPrimary)
        releaseToPeer(prevSplit);
    return (ui->taken ? 1 : 0) | (split && !ui->split ? 2 : 0);
}

// True while another window is actively playing media in this tab, so a newly
// opened window can take the live view over instead of landing on a placeholder.
extern "C" bool gl_playing(U tab) {
    if (!tab)
        return false;
    for (auto &w : windows)
        if (w.get() != ui && w->owner == tab && (w->videoPlaying || w->audioPlaying))
            return true;
    return false;
}
