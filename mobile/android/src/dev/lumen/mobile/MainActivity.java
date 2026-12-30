package dev.lumen.mobile;

import android.app.Activity;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.widget.FrameLayout;
import android.widget.Toast;

/**
 * Lumen Mobile — Minimal-RAM, silky 60/120fps native Android browser powered by Blood 0.0.26 core.
 * Single-WebView architecture with full-bleed edge-to-edge viewport, adaptive dark/light floating
 * bottom bar (Screenshots 1 & 3), exact grouped dark menu sheet (Screenshot 2), Spaces & Tab
 * Switcher Deck with RGB_565 thumbnails & hibernation, and instant Omnibox command palette.
 */
public final class MainActivity extends Activity {
    private static final long BACKGROUND_HIBERNATE_MS = 15_000L;

    private FrameLayout root;
    private View bottomScrim;
    private BrowserState state;
    private WebEngine engine;
    private FloatingBottomBar bottomBar;
    private MenuSheetView menuSheet;
    private TabSwitcherView tabSwitcher;
    private OmniboxSheetView omniboxSheet;
    private ModalListSheetView modalSheet;
    private FindBarView findBar;

    private int topInsetPx;
    private int bottomInsetPx;
    private int scrollAccum;
    private long backgroundedAtMs;
    private boolean currentThemeIsLight;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        BloodCore.ensureLoaded();
        state = BrowserState.fresh();

        setupEdgeToEdge();

        root = new FrameLayout(this);
        root.setBackgroundColor(0xFF09090B);
        setContentView(root);

        // 1. Full-bleed single WebView
        engine = new WebEngine(this, state, new WebCallbacks());
        root.addView(engine.getView(), new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        // 1b. Subtle adaptive bottom edge scrim so scrolled text blends softly beneath floating pills
        bottomScrim = new View(this);
        bottomScrim.setClickable(false);
        bottomScrim.setFocusable(false);
        FrameLayout.LayoutParams scrimLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, ThemePalette.dp(this, 108), Gravity.BOTTOM);
        root.addView(bottomScrim, scrimLp);
        updateBottomScrim(false);

        // 2. Adaptive floating bottom bar (Screenshots 1 & 3)
        bottomBar = new FloatingBottomBar(this);
        bottomBar.setListener(new BarListener());
        FrameLayout.LayoutParams barLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.BOTTOM);
        root.addView(bottomBar, barLp);

        // 3. Find-on-page pill
        findBar = new FindBarView(this);
        findBar.setListener(new FindBarView.Listener() {
            @Override public void onQueryChanged(String query) { engine.findAll(query); }
            @Override public void onNext() { engine.findNext(true); }
            @Override public void onPrev() { engine.findNext(false); }
            @Override public void onClose() { engine.clearFind(); }
        });
        FrameLayout.LayoutParams findLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, ThemePalette.dp(this, 48), Gravity.BOTTOM);
        findLp.leftMargin = ThemePalette.dp(this, 14);
        findLp.rightMargin = ThemePalette.dp(this, 14);
        findLp.bottomMargin = ThemePalette.dp(this, 82);
        root.addView(findBar, findLp);

        // 4. Exact dark grouped Menu Sheet (Screenshot 2)
        menuSheet = new MenuSheetView(this);
        menuSheet.setListener(new MenuListener());
        root.addView(menuSheet, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        // 5. Full-screen Tab Switcher Deck + Spaces + Hibernation
        tabSwitcher = new TabSwitcherView(this);
        tabSwitcher.setListener(new SwitcherListener());
        root.addView(tabSwitcher, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        // 6. Omnibox / Command Palette
        omniboxSheet = new OmniboxSheetView(this);
        omniboxSheet.setListener(new OmniboxListener());
        root.addView(omniboxSheet, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        // 7. Reusable modal list sheet (History, Bookmarks, Downloads, Site Settings)
        modalSheet = new ModalListSheetView(this);
        root.addView(modalSheet, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        // Apply live system bar insets so content bleeds edge-to-edge while pills float cleanly above nav handle
        root.setOnApplyWindowInsetsListener((v, insets) -> {
            int top;
            int bottom;
            if (Build.VERSION.SDK_INT >= 30) {
                android.graphics.Insets sys = insets.getInsets(WindowInsets.Type.systemBars());
                top = sys.top;
                bottom = sys.bottom;
            } else {
                top = getDeprecatedTopInset(insets);
                bottom = getDeprecatedBottomInset(insets);
            }
            topInsetPx = top;
            bottomInsetPx = bottom;

            // Keep WebView cleanly below the status bar (matching Screenshots 1 & 3)
            FrameLayout.LayoutParams wLp = (FrameLayout.LayoutParams) engine.getView().getLayoutParams();
            if (wLp.topMargin != top) {
                wLp.topMargin = top;
                engine.getView().setLayoutParams(wLp);
            }

            // Keep floating bar tucked cleanly just above gesture handle
            FrameLayout.LayoutParams bLp = (FrameLayout.LayoutParams) bottomBar.getLayoutParams();
            bLp.bottomMargin = Math.max(ThemePalette.dp(this, 4), bottom - ThemePalette.dp(this, 4));
            bottomBar.setLayoutParams(bLp);

            FrameLayout.LayoutParams fLp = (FrameLayout.LayoutParams) findBar.getLayoutParams();
            fLp.bottomMargin = bottom + ThemePalette.dp(this, 76);
            findBar.setLayoutParams(fLp);

            menuSheet.applyInsets(top, bottom);
            tabSwitcher.applyInsets(top, bottom);
            omniboxSheet.applyInsets(top, bottom);
            return insets;
        });

        // Handle incoming VIEW intent URL if launched from ADB/link, else load sleek Start Page
        String startUrl = extractIntentUrl(getIntent());
        if (startUrl != null) {
            state.activeTab().url = startUrl;
            state.activeTab().title = BloodCore.displayHost(startUrl);
            engine.loadTab(state.activeTab());
        } else {
            state.activeTab().url = BrowserState.START_URL;
            state.activeTab().title = "New Tab";
            engine.loadStartPage();
        }
        syncChrome();
        applyStatusBarIcons(false);
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        String url = extractIntentUrl(intent);
        if (url != null) {
            openUrlInCurrentOrNewTab(url, false);
        }
    }

    @Override
    protected void onStop() {
        super.onStop();
        backgroundedAtMs = System.currentTimeMillis();
        engine.onPause();
    }

    @Override
    protected void onStart() {
        super.onStart();
        if (backgroundedAtMs > 0L && (System.currentTimeMillis() - backgroundedAtMs) >= BACKGROUND_HIBERNATE_MS) {
            // 15s Blood pool background expiry: reload active tab after clearing live WebView
            engine.hibernateForBackground();
            engine.resumeFromBackground();
        } else {
            engine.onResume();
        }
        backgroundedAtMs = 0L;
    }

    @Override
    protected void onDestroy() {
        if (engine != null) engine.destroy();
        super.onDestroy();
    }

    @Override
    @SuppressWarnings("deprecation")
    public void onBackPressed() {
        if (modalSheet.isOpen()) { modalSheet.hide(); return; }
        if (omniboxSheet.isOpen()) { omniboxSheet.hide(); return; }
        if (tabSwitcher.isOpen()) { tabSwitcher.hide(); return; }
        if (menuSheet.isOpen()) { menuSheet.hide(); return; }
        if (findBar.getVisibility() == View.VISIBLE) { findBar.hide(); engine.clearFind(); return; }
        if (engine.canGoBack()) {
            engine.goBack();
            return;
        }
        super.onBackPressed();
    }

    @SuppressWarnings("deprecation")
    private static int getDeprecatedTopInset(WindowInsets insets) {
        return insets.getSystemWindowInsetTop();
    }

    @SuppressWarnings("deprecation")
    private static int getDeprecatedBottomInset(WindowInsets insets) {
        return insets.getSystemWindowInsetBottom();
    }

    private String extractIntentUrl(Intent intent) {
        if (intent == null) return null;
        if (Intent.ACTION_VIEW.equals(intent.getAction()) && intent.getData() != null) {
            return intent.getData().toString();
        }
        String extra = intent.getStringExtra("url");
        if (extra != null && !extra.trim().isEmpty()) {
            return BloodCore.resolveUrl(extra);
        }
        return null;
    }

    @SuppressWarnings("deprecation")
    private void setupEdgeToEdge() {
        Window w = getWindow();
        w.setStatusBarColor(Color.TRANSPARENT);
        w.setNavigationBarColor(Color.TRANSPARENT);
        if (Build.VERSION.SDK_INT >= 30) {
            w.setDecorFitsSystemWindows(false);
        } else {
            w.getDecorView().setSystemUiVisibility(
                    View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                            | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        }
    }

    private void updateBottomScrim(boolean lightBackground) {
        if (bottomScrim == null) return;
        android.graphics.drawable.GradientDrawable grad = new android.graphics.drawable.GradientDrawable(
                android.graphics.drawable.GradientDrawable.Orientation.TOP_BOTTOM,
                lightBackground
                        ? new int[]{0x00FFFFFF, 0x7AFFFFFF, 0xD4FFFFFF}
                        : new int[]{0x0009090B, 0x7009090B, 0xCC09090B});
        bottomScrim.setBackground(grad);
    }

    @SuppressWarnings("deprecation")
    private void applyStatusBarIcons(boolean lightBackground) {
        currentThemeIsLight = lightBackground;
        if (root != null) {
            root.setBackgroundColor(lightBackground ? Color.WHITE : 0xFF0C0C0C);
        }
        updateBottomScrim(lightBackground);
        Window w = getWindow();
        if (Build.VERSION.SDK_INT >= 30) {
            WindowInsetsController ctrl = w.getInsetsController();
            if (ctrl != null) {
                int mask = WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS
                        | WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS;
                ctrl.setSystemBarsAppearance(lightBackground ? mask : 0, mask);
            }
        } else {
            int flags = w.getDecorView().getSystemUiVisibility();
            if (lightBackground) {
                flags |= View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR | View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR;
            } else {
                flags &= ~(View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR | View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR);
            }
            w.getDecorView().setSystemUiVisibility(flags);
        }
    }

    private void syncChrome() {
        BrowserState.Tab active = state.activeTab();
        Bitmap fav = active.favicon != null ? active.favicon : state.getCachedFavicon(BloodCore.displayHost(active.url));
        bottomBar.setPage(active.url, fav);
        bottomBar.setLightMode(active.pageIsLight, true);

        // Build stacked miniature cards (front = active, back = neighboring tab)
        BrowserState.Space sp = state.activeSpace();
        BrowserState.Tab back = null;
        if (sp.tabs.size() >= 2) {
            int backIdx = (sp.selected + 1) % sp.tabs.size();
            back = sp.tabs.get(backIdx);
        }
        bottomBar.updateStackedCards(
                active.thumbnail,
                active.pageIsLight,
                BloodCore.badgeColor(BloodCore.displayHost(active.url)),
                back != null ? back.thumbnail : null,
                back != null && back.pageIsLight,
                back != null ? BloodCore.badgeColor(BloodCore.displayHost(back.url)) : 0xFF28282D,
                sp.tabs.size());
    }

    private void snapshotCurrentTab() {
        BrowserState.Tab active = state.activeTab();
        Bitmap bmp = engine.captureThumbnail();
        if (bmp != null) {
            if (active.thumbnail != null && !active.thumbnail.isRecycled()) {
                active.thumbnail.recycle();
            }
            active.thumbnail = bmp;
        }
    }

    private void switchToTab(int spaceIdx, int tabIdx) {
        snapshotCurrentTab();
        state.setActiveTab(spaceIdx, tabIdx);
        engine.loadTab(state.activeTab());
        bottomBar.setHidden(false);
        if (bottomScrim != null) bottomScrim.setAlpha(1f);
        scrollAccum = 0;
        syncChrome();
    }

    private void openUrlInCurrentOrNewTab(String rawInput, boolean newTab) {
        String url = BloodCore.resolveUrl(rawInput);
        if (newTab) {
            snapshotCurrentTab();
            state.addTab(url, BloodCore.displayHost(url), true);
            engine.loadTab(state.activeTab());
        } else {
            engine.loadUrl(url);
        }
        bottomBar.setHidden(false);
        if (bottomScrim != null) bottomScrim.setAlpha(1f);
        syncChrome();
    }

    private final class WebCallbacks implements WebEngine.Callbacks {
        @Override
        public void onPageChanged(String url, String title) {
            syncChrome();
            if (menuSheet.isOpen()) {
                String label = (title != null && !title.isEmpty() && !title.equals("New Tab"))
                        ? title : BloodCore.displayHost(url);
                menuSheet.updateNav(label, engine.canGoBack(), engine.canGoForward());
            }
        }

        @Override
        public void onProgressChanged(int progress) {
            bottomBar.setProgress(progress);
            if (progress >= 80 && progress < 100) {
                engine.getView().postDelayed(() -> {
                    if (bottomBar.getCurrentProgress() >= 0.8f) {
                        bottomBar.setProgress(100);
                    }
                }, 900);
            }
            if (progress == 100 && !BrowserState.START_URL.equals(engine.getCurrentUrl())) {
                // Capture tiny RGB_565 preview once loaded so stacked tabs look alive!
                engine.getView().postDelayed(() -> {
                    snapshotCurrentTab();
                    syncChrome();
                }, 260);
            }
        }

        @Override
        public void onThemeDetected(boolean isLight) {
            bottomBar.setLightMode(isLight, true);
            if (!menuSheet.isOpen() && !tabSwitcher.isOpen() && !omniboxSheet.isOpen()) {
                applyStatusBarIcons(isLight);
            }
        }

        @Override
        public void onScrollDelta(int scrollY, int dy) {
            if (scrollY <= 12) {
                scrollAccum = 0;
                bottomBar.setHidden(false);
                if (bottomScrim != null) bottomScrim.animate().alpha(1f).setDuration(140).start();
                return;
            }
            if ((dy > 0 && scrollAccum < 0) || (dy < 0 && scrollAccum > 0)) {
                scrollAccum = 0;
            }
            scrollAccum += dy;
            int hideThreshold = ThemePalette.dp(MainActivity.this, 42);
            int showThreshold = -ThemePalette.dp(MainActivity.this, 18);
            if (scrollAccum > hideThreshold) {
                bottomBar.setHidden(true);
                if (bottomScrim != null) bottomScrim.animate().alpha(0f).setDuration(180).start();
            } else if (scrollAccum < showThreshold) {
                bottomBar.setHidden(false);
                if (bottomScrim != null) bottomScrim.animate().alpha(1f).setDuration(180).start();
            }
        }

        @Override
        public void onBlockedRequest(int totalBlocked) {
            if (menuSheet.isOpen()) menuSheet.updateBlockedCount(totalBlocked);
        }

        @Override
        public void onFavicon(String host, Bitmap icon) {
            syncChrome();
        }

        @Override
        public void onOpenOmnibox() {
            applyStatusBarIcons(false);
            omniboxSheet.show(state, engine.getCurrentUrl(), false);
        }

        @Override
        public void onDownloadStarted(String url, String filename, String status) {}

        @Override
        public void onFindMatches(int activeOrdinal, int total) {
            findBar.setMatches(activeOrdinal, total);
        }
    }

    private final class BarListener implements FloatingBottomBar.Listener {
        @Override
        public void onTabsClicked() {
            snapshotCurrentTab();
            applyStatusBarIcons(false);
            tabSwitcher.show(state);
        }

        @Override
        public void onPillClicked() {
            applyStatusBarIcons(false);
            omniboxSheet.show(state, engine.getCurrentUrl(), false);
        }

        @Override
        public void onMoreClicked() {
            BrowserState.Tab t = state.activeTab();
            String label = (t.title != null && !t.title.isEmpty() && !BrowserState.START_URL.equals(t.url))
                    ? t.title : BloodCore.displayHost(t.url);
            applyStatusBarIcons(false);
            menuSheet.show(label, engine.canGoBack(), engine.canGoForward(),
                    t.nightShade || state.nightShadeGlobal,
                    t.zoomPct, t.desktopSite, state.blocking, state.blockedTotal);
        }

        @Override
        public void onNewTabClicked() {
            applyStatusBarIcons(false);
            omniboxSheet.show(state, "", true);
        }

        @Override
        public void onCycleTab(int delta) {
            BrowserState.Space sp = state.activeSpace();
            if (sp.tabs.size() < 2) return;
            int next = (sp.selected + delta + sp.tabs.size()) % sp.tabs.size();
            switchToTab(state.currentSpace, next);
        }

        @Override
        public void onSwipeUpTabs() {
            onTabsClicked();
        }
    }

    private final class MenuListener implements MenuSheetView.Listener {
        @Override public void onBack() { engine.goBack(); }
        @Override public void onForward() { engine.goForward(); }
        @Override public void onReloadOrStop() { engine.reload(); menuSheet.hide(); }
        @Override public void onEditAddress() { omniboxSheet.show(state, engine.getCurrentUrl(), false); }
        @Override public void onReaderMode() { engine.toggleReaderMode(); }

        @Override
        public void onCopyLink() {
            ClipboardManager cm = (ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE);
            if (cm != null) {
                cm.setPrimaryClip(ClipData.newPlainText("URL", engine.getCurrentUrl()));
                Toast.makeText(MainActivity.this, "Link copied", Toast.LENGTH_SHORT).show();
            }
        }

        @Override
        public void onShare() {
            Intent send = new Intent(Intent.ACTION_SEND);
            send.setType("text/plain");
            send.putExtra(Intent.EXTRA_SUBJECT, engine.getCurrentTitle());
            send.putExtra(Intent.EXTRA_TEXT, engine.getCurrentUrl());
            startActivity(Intent.createChooser(send, "Share link"));
        }

        @Override public void onFindOnPage() { findBar.show(); }
        @Override public void onPrint() { engine.printPage(); }

        @Override
        public void onHistory() {
            modalSheet.showHistory(state.recent,
                    url -> openUrlInCurrentOrNewTab(url, false),
                    () -> {
                        state.clearHistory();
                        Toast.makeText(MainActivity.this, "History cleared", Toast.LENGTH_SHORT).show();
                    });
        }

        @Override
        public void onBookmarks() {
            String url = engine.getCurrentUrl();
            boolean saved = state.isBookmarked(url);
            modalSheet.showBookmarks(state.bookmarks, url, saved,
                    u -> openUrlInCurrentOrNewTab(u, false),
                    () -> {
                        boolean now = state.toggleBookmark(url, engine.getCurrentTitle());
                        Toast.makeText(MainActivity.this, now ? "Bookmark added" : "Bookmark removed", Toast.LENGTH_SHORT).show();
                    });
        }

        @Override
        public void onDownloads() {
            modalSheet.showDownloads(state.downloads, u -> openUrlInCurrentOrNewTab(u, false));
        }

        @Override public void onToggleNightShade(boolean enabled) { engine.setNightShade(enabled); }

        @Override
        public void onStepZoom(int delta) {
            engine.stepZoom(delta);
            menuSheet.updateZoom(state.activeTab().zoomPct);
        }

        @Override public void onToggleDesktopSite(boolean enabled) { engine.setDesktopSite(enabled); }
        @Override public void onTranslate() { engine.translateCurrentPage(); }

        @Override
        public void onToggleAdBlock(boolean enabled) {
            state.blocking = enabled;
            Toast.makeText(MainActivity.this, enabled ? "Ad blocker enabled" : "Ad blocker paused", Toast.LENGTH_SHORT).show();
        }

        @Override
        public void onSiteSettings() {
            modalSheet.showSiteSettings(state, new ModalListSheetView.SiteSettingsCallback() {
                @Override public void onToggleJavaScript(boolean enabled) { engine.setJavaScriptEnabled(enabled); }
                @Override public void onClearData() {
                    engine.clearCacheAndCookies();
                    Toast.makeText(MainActivity.this, "Cache & cookies cleared", Toast.LENGTH_SHORT).show();
                }
                @Override public void onHibernateInactive() {
                    int n = state.hibernateInactive();
                    Toast.makeText(MainActivity.this, n + " tab(s) hibernated", Toast.LENGTH_SHORT).show();
                }
            });
        }

        @Override
        public void onOpenExternal() {
            String url = engine.getCurrentUrl();
            if (BrowserState.START_URL.equals(url)) return;
            try {
                startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(url)));
            } catch (Exception e) {
                Toast.makeText(MainActivity.this, "No external browser found", Toast.LENGTH_SHORT).show();
            }
        }

        @Override
        public void onDismissed() {
            applyStatusBarIcons(state.activeTab().pageIsLight);
        }
    }

    private final class SwitcherListener implements TabSwitcherView.Listener {
        @Override public void onSelectTab(int spaceIdx, int tabIdx) { switchToTab(spaceIdx, tabIdx); applyStatusBarIcons(state.activeTab().pageIsLight); }
        @Override public void onCloseTab(int spaceIdx, int tabIdx) {
            boolean wasActive = (spaceIdx == state.currentSpace && tabIdx == state.activeSpace().selected);
            state.closeTab(spaceIdx, tabIdx);
            if (wasActive) engine.loadTab(state.activeTab());
            syncChrome();
        }
        @Override public void onNewTab() { omniboxSheet.show(state, "", true); }
        @Override public void onSwitchSpace(int spaceIdx) {
            if (spaceIdx == state.currentSpace) return;
            switchToTab(spaceIdx, state.spaces.get(spaceIdx).selected);
        }
        @Override public void onAddSpace() {
            state.addSpace("Space " + (state.spaces.size() + 1));
            engine.loadTab(state.activeTab());
            syncChrome();
        }
        @Override public void onHibernateInactive() {
            int count = state.hibernateInactive();
            Toast.makeText(MainActivity.this, state.sleepingCount + " tab(s) sleeping (" + count + " newly)", Toast.LENGTH_SHORT).show();
            tabSwitcher.refresh();
        }
        @Override public void onTogglePin(int spaceIdx, int tabIdx) {
            BrowserState.Tab t = state.spaces.get(spaceIdx).tabs.get(tabIdx);
            t.pinned = !t.pinned;
            tabSwitcher.refresh();
        }
        @Override public void onDone() { applyStatusBarIcons(state.activeTab().pageIsLight); syncChrome(); }
    }

    private final class OmniboxListener implements OmniboxSheetView.Listener {
        @Override
        public void onSubmit(String input, boolean newTab) {
            openUrlInCurrentOrNewTab(input, newTab);
        }

        @Override
        public void onSwitchTab(int spaceIdx, int tabIdx) {
            switchToTab(spaceIdx, tabIdx);
        }

        @Override
        public void onQuickAction(String actionId) {
            switch (actionId) {
                case "hibernate":
                    int n = state.hibernateInactive();
                    Toast.makeText(MainActivity.this, n + " tab(s) hibernated", Toast.LENGTH_SHORT).show();
                    break;
                case "night_shade":
                    engine.setNightShade(!(state.activeTab().nightShade || state.nightShadeGlobal));
                    break;
                case "desktop":
                    engine.setDesktopSite(!state.activeTab().desktopSite);
                    break;
                case "new_space":
                    state.addSpace("Space " + (state.spaces.size() + 1));
                    engine.loadTab(state.activeTab());
                    syncChrome();
                    break;
            }
        }
    }
}
