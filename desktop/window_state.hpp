#pragma once
#include <list>
#include <unordered_map>
#include <unordered_set>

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
    vector<int> shape, pendingShape;
};
struct Suggestion {
    int code, index;
    wstring name, detail, host;
    const wchar_t *icon;
    int rank = 0;
};
struct TabLayoutSlot {
    int tabIdx = -1;
    float y = 0.f;
    float h = 37.f;
    bool pinned = false;
    U folderId = 0;
};
struct HTabSlot {
    int tabIdx = -1;
    float x = 0.f;
    float w = 0.f;
};
struct FolderSlot {
    U folderId = 0;
    float y = 0.f;
};
struct FieldView {
    HWND hwnd = nullptr;
    RectF rect{};
    float size = 0.f, scroll = 0.f;
};
struct Control {
    RectF rect;
    int action, index;
    const wchar_t *name; // null when the action alone says what it is
};
enum Hold { HOLD_NONE = 0, HOLD_WRITING, HOLD_FILES }; // text being written; files chosen, perhaps uploading

struct KeptView {
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> web;
    HWND pane = nullptr;
    U view = 0, tab = 0; // epoch of its handlers, and the tab it belongs to
    int space = 0, hold = HOLD_NONE;
    ULONGLONG quiet = 0, nextTry = 0; // last time it was left or heard; when to try to sleep
    bool loading = false, suspended = false, playing = false, muted = false, dead = false;
    bool videoPlaying = false;
    bool shot = false, shooting = false;
    vector<wstring> back, forward;
    bool audible() const { return playing && !muted; }
};
struct FloatState {
    U tab = 0, select = 0; // the floating tab; a tab to show once its space is open
    HWND win = nullptr;
    int corner = 3, size = 0, resizeEdges = 0; // kept for the next video
    float width = 0.f, aspect = 16.f / 9.f; // custom width in DIPs (0 = preset widths[size]); video width/height
    bool out = false, dragging = false, resizing = false; // the view is in its own window
    POINT grab{}, resizeCursor{};
    RECT from{}, resizeStart{};
    ULONGLONG since = 0; // start of the glide to its place
};
struct PageMemory {
    U tab = 0;
    int space = 0;
    wstring url, state; // state is a JavaScript literal, see kStateScript
    ComPtr<IStream> shot;
    size_t shotBytes = 0;
    vector<wstring> back, forward;
};
// 32x32 max WIC + Direct2D LRU RAM cache (max 48 icons, ~200 KB) + disk cache under <GL_HOME>\favicons\.
// Kept in CPU memory so it survives a GPU device reset.
struct FaviconEntry {
    wstring host;
    int w = 0, h = 0;
    vector<uint32_t> pixels;
    ComPtr<ID2D1Bitmap1> bmp;
    uint32_t gpuGen = 0;
};

// One profile, one UI apartment. Every HWND owns independent chrome and page state.
static wstring folder;
static LARGE_INTEGER qpcFreq{};
static ComPtr<ICoreWebView2Environment> env;
static bool runtimeSubpixel = false;
static bool runtimeExtremeRamSaver = false;
static bool runtimeDisableSiteIsolation = false;
struct WindowState {
    // Async completions and UI Automation providers may outlive their HWND.
    struct Lifetime {};
    std::shared_ptr<Lifetime> lifetime = std::make_shared<Lifetime>();
    U primary = 0, split = 0, seen = 0;
    PaneState splitState, peekState;
    FloatState floater;
    bool watching = false;
    size_t spaceCount = 0;
    int dockFocus = -1, lastActive = -1;
    float focusX = -1, lastColumnH = 0;
    bool ungroupPinned = false;
    int downloadNotice = 0;
    double downloadStart = -10.;
    Spring downloadPulse{0.f, 0.f, 0.f, 270.f, 24.f};
    U downloadClicked = 0;
    U menuCapture = 0, snapshotTab = 0;
    ComPtr<ID2D1Bitmap1> menuBackground;
    ULONGLONG lastFieldClick = 0, lastSwipeMs = 0;
    POINT edgeCursor{};
    RawImage snapshot;
    ComPtr<ID2D1Bitmap1> snapshotBmp;
    GpuChrome gpu;
    HWND win = nullptr, panel = nullptr, edit = nullptr;
    HWND splitPanel = nullptr, peekPanel = nullptr, findEdit = nullptr;
    HFONT fieldFont = nullptr;
    float dpi = 1.f, width = 0.f, height = 0.f, side = SIDE_W, offset = 0.f, limit = 0.f;
    float scrollTarget = 0.f, scrollBarAlpha = 0.f, scrollThumbW = 2.5f;
    double scrollLastSec = 0.0;
    int space = 0, selected = -1, mode = 0, choice = 0, hover = -1, mx = -1, my = -1;
    bool sidebar = true, blocking = true, folded = false, paused = false;
    bool loading = false, canBack = false, canForward = false, failed = false;
    bool glass = false, minimized = false;
    vector<Page> tabs, favs, spaces, recent;
    vector<FolderItem> folders;
    vector<Hit> hits;
    std::deque<Event> queue;
    wstring address, errorText;
    U owner = 0, epoch = 0, blockedCount = 0;
    bool flagSplit = false;
    SettingsState settingsState;
    U splitTabId = 0, splitEpoch = 0, splitScrollY = 0;
    int splitRatio = 50, splitLayout = 0, closedCount = 0;
    bool splitSwapped = false;
    wstring splitUrl;

    // Popover / overlay states.
    bool shieldOpen = false;
    bool downloadsOpen = false;
    bool findOpen = false;
    int findMatchCur = 0, findMatchTotal = 0;
    wstring findLastQuery;
    bool peekOpen = false;
    U peekOwner = 0;
    bool draggingPoint = false;
    RectF pointCanvas{};
    int pointOffsetX = 0, pointOffsetY = 0;
    wstring peekUrl;
    U peekEpoch = 0;
    bool contextOpen = false;
    RectF contextRect{};
    vector<ContextItem> contextItems;
    vector<vector<ContextItem>> contextParents;
    int menuFirst = 0, menuFocus = -1, menuRows = 0;
    bool audioPlaying = false, audioMuted = false, videoPlaying = false;
    bool taken = false;
    int currentZoomPct = 100;
    float historyOffset = 0.f, historyScrollTarget = 0.f, historyScrollBarAlpha = 0.f;
    float historyLimit = 0.f;
    double historyScrollLastSec = 0.0;

    // Settings UI state.
    int settingsCat = 0;
    int activeSlider = -1;
    RectF settingsRect{};
    RectF settingsSliderRects[13] = {};
    float settingsOffset = 0.f, settingsScrollTarget = 0.f, settingsLimit = 0.f;
    float settingsScrollBarAlpha = 0.f;
    double settingsScrollLastSec = 0.0;

    // Appearance Studio interactive Corner Color Picker state.
    int selectedCornerIdx = -1;
    bool draggingPickerSV = false;
    bool draggingPickerHue = false;
    RectF pickerSVRect{};
    RectF pickerHueRect{};
    float pickerH = 220.f, pickerS = 0.45f, pickerV = 0.35f;
    MeshKey lastBgKey{};
    bool bgBlending = false;
    vector<uint32_t> prevBgPixels;
    vector<uint32_t> targetBgPixels;
    vector<uint32_t> blendBgPixels;
    float bgFade = 1.f;

    // Sidebar / top-bar auto-reveal overlay when collapsed.
    bool autoRevealing = false;
    bool topEdgeHover = false;
    Spring topEdgeSpring{0.f, 0.f, 0.f, 130.f, 23.f}; // 0..1, slow enough to watch the handle open
    static constexpr float TOP_GRAB = 22.f;                          // DIPs of frame to drag the window by
    bool autoRevealTimerArmed = false;

    // Drag-and-drop tab reordering state.
    bool dragPending = false, draggingTab = false, dragToSplit = false;
    int dragFromIdx = -1;
    U dragTabId = 0;
    float dragGrab = 0.f;
    int dragAction = 0;
    int dragStartX = 0, dragStartY = 0;
    int dragDropTo = -1;
    bool dragDropPinned = false;
    U dragDropFolder = 0;
    float dragInsertAt = -1.f; // DIPs along the tab strip (y in sidebars, x in the top bar)
    wstring dragLabel, dragHost;

    // Sidebar edge resizing state.
    bool draggingSidebar = false;
    float sidebarHoverAlpha = 0.f;

    // Split View divider dragging state.
    bool draggingSplit = false;
    bool splitSnapOpen = false;
    float splitDividerPos = 0.f;
    float splitHoverAlpha = 0.f;


    ComPtr<ICoreWebView2Controller> controller, splitController, peekController;
    ComPtr<ICoreWebView2> web, splitWeb, peekWeb;
    RawImage previewData[2]; // blurred stand-ins for the primary and split pages while a modal is open
    bool previewDirty = false;
    RawImage wallData;
    bool wallDirty = false;
    bool covering = false; // a tab that is opening again shows its picture
    RawImage coverData;
    bool creating = false, creatingSplit = false, creatingPeek = false;
    bool initializing = false, reveal = true;
    int pendingCaptures = 0;
    U blurToken = 0;
    bool isViewSuspended = false;

    // High-refresh QPC animation state (0% idle CPU when settled).

    double lastQpcSec = 0.0;
    bool animEnabled = true, animActive = false, animAgain = false, modalClosing = false;
    Spring sideSpring{SIDE_W, 0.f, SIDE_W, 420.f, 40.f, 0.35f};
    Spring topBarSpring{0.f, 0.f, 0.f, 460.f, 40.f, 0.25f};
    Spring modalSpring{0.f, 0.f, 0.f, 480.f, 38.f, 0.004f};
    Spring rowSpring{0.f, 0.f, 0.f, 480.f, 38.f, 0.003f};
    Spring tabPillSpring{0.f, 0.f, 0.f, 460.f, 38.f, 0.25f};
    Spring popSpring{0.f, 0.f, 0.f, 620.f, 44.f, 0.004f};
    vector<Spring> hTabWidthSprings;
    Spring settingsCatSpring{0.f, 0.f, 0.f, 520.f, 42.f, 0.004f};
    bool tabPillValid = false;
    int lastTabLayoutMode = 0;
    float spaceBlend = 1.f;
    int prevColorSpace = 0;
    float favHover[8] = {};
    float trafficHover = 0.f;
    float breathPhase = 0.f;
    int breathsLeft = 0;
    bool caretOn = true;
    bool systemLoop = false; // Windows is moving or resizing the window
    bool animDirty = false; // a repaint is owed on the next animation frame
    int lastWallSpace = -1, lastWallPrev = -1;
    bool lastWallMode = false;
    float lastWallBlend = -1.f;
    PaneState panelState; // of `panel`, which changes with the tab

    vector<Glide> glides;
    double hexCopiedUntilSec = 0.0, urlCopiedUntilSec = 0.0;
    U copiedTab = 0;
    ComPtr<ICoreWebView2Deferral> menuDeferral;
    ComPtr<ICoreWebView2ContextMenuRequestedEventArgs> menuRequest;
    U renameFolderId = 0;
    int renameSpaceIdx = 0;
    bool hadBlurOverlayLastFrame = false;
    RectF historyRect{};
    RectF dlPopRect{};
    int dlFirst = 0, dlRows = 1;
    RectF shieldPopRect{};
    vector<int> filteredHistoryIndices;
    vector<Suggestion> rows;
    vector<TabLayoutSlot> lastTabSlots;
    vector<HTabSlot> lastHTabSlots;
    vector<FolderSlot> lastFolderSlots;
    float lastRootPinnedY = -1.f;
    RectF modal;
    int modalVisualMode = 10;
    FieldView field;
    bool inRenderChrome = false;
    vector<Control> controls;
    Hit kbFocus{{}, 0, 0}; // action 0 = no visible keyboard focus
    float settingsPaneTop = 0.f, settingsPaneBottom = 0.f;
    int lastTabRowAdded = -1;
    ULONGLONG caretSince = 0;
    bool laidOutSplit = false;
    bool windowActive = false;
    int fieldAnchor = -1; // selection start while dragging inside a text field, -1 = not dragging
    bool startMaximized = false;
    vector<KeptView> kept;       // oldest first
    vector<PageMemory> memories; // oldest first
    HWND sparePane = nullptr;
    int ownerSpace = 0;
    vector<wstring> pastBack, pastForward; // history the live page had before it was closed

    // What captureState() last read from the live page.
    wstring leftState;
    int leftHold = HOLD_NONE;

    // The page being opened again.
    wstring restoreState;
    bool restoring = false, restoreReady = false;
    ULONGLONG restoreSince = 0;
    bool restoreInFlight = false;
    U restoreGeneration = 0;
    bool adoptNextRender = false;
    wstring adoptHost;
    UINT64 lastZoomHostHash = 0;
    ULONGLONG lastAppNavTick = 0;
    ULONGLONG lastRealGestureTick = 0;
    int peekSpace = 0;
    ComPtr<ICoreWebView2Find> finder;
    std::list<FaviconEntry> favLru;
    std::unordered_map<wstring, std::list<FaviconEntry>::iterator> favIndex;
    std::unordered_set<wstring> favMissing;
};
static vector<std::unique_ptr<WindowState>> windows;
static WindowState *ui;
struct WindowScope {
    WindowState *previous;
    explicit WindowScope(WindowState *target) : previous(ui) { ui = target; }
    ~WindowScope() { ui = previous; }
};

static WindowState *windowFor(HWND hwnd) {
    HWND root = GetAncestor(hwnd, GA_ROOT);
    for (auto &w : windows)
        if (w->win == root)
            return w.get();
    return ui; // includes WM_NCCREATE while the HWND is being assigned
}

// Completion callbacks belong to the initiating window. Events on a live
// WebView or controller follow the page, including while it is parked.
template<class Sender>
static WindowState *eventWindow(Sender sender, WindowState *origin) {
    if constexpr (std::is_same_v<Sender, ICoreWebView2 *> ||
                  std::is_same_v<Sender, ICoreWebView2Controller *>) {
        auto matches = [sender](auto &v, auto &c) {
            if constexpr (std::is_same_v<Sender, ICoreWebView2 *>)
                return sender == v.Get();
            else
                return sender == c.Get();
        };
        for (auto &w : windows) {
            if (matches(w->web, w->controller) || matches(w->peekWeb, w->peekController) ||
                matches(w->splitWeb, w->splitController))
                return w.get();
            for (auto &k : w->kept)
                if (matches(k.web, k.controller))
                    return w.get();
        }
        return nullptr;
    }
    return origin;
}

template<class Interface, class Handler>
static auto routed(Handler handler) {
    return Callback<Interface>([handler, origin = ui, alive = std::weak_ptr<WindowState::Lifetime>(ui->lifetime)]
                              (auto sender, auto... args) -> HRESULT {
        auto *target = eventWindow(sender, alive.expired() ? nullptr : origin);
        if (!target)
            return S_OK;
        WindowScope scope(target);
        return handler(sender, args...);
    });
}
