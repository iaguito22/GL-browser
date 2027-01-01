package dev.gl.browser;

import android.annotation.SuppressLint;
import android.app.Activity;
import android.app.AlertDialog;
import android.app.DownloadManager;
import android.content.ActivityNotFoundException;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Matrix;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.SystemClock;
import android.provider.MediaStore;
import android.util.Base64;
import android.print.PrintAttributes;
import android.print.PrintDocumentAdapter;
import android.print.PrintManager;
import android.util.Log;
import android.view.View;
import android.webkit.CookieManager;
import android.webkit.PermissionRequest;
import android.webkit.WebResourceError;
import android.webkit.RenderProcessGoneDetail;
import android.webkit.URLUtil;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceRequest;
import android.webkit.WebResourceResponse;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.ImageView;
import android.widget.Toast;

import java.util.concurrent.atomic.AtomicInteger;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.net.URISyntaxException;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Shows one page at a time and keeps RAM low without tabs feeling closed:
 * - The page just left stays paused for a few minutes and comes back untouched
 * - Older ones are closed, but open again with a picture meanwhile, their history, scroll, text and video position
 * - Real ad & tracker interception backed by GLCore.shouldBlock(...)
 * - Status bar RGB sampling (meta theme-color -> elementFromPoint top-edge walk -> body -> html)
 * - Night Shade CSS filter (preserves images/videos), Reader Mode extractor, Desktop UA, zoom
 * - Low-RAM RGB_565 (up to 480x1040) thumbnail capture for Tab Switcher & stacked mini cards
 */
public final class WebEngine {
    public interface Callbacks {
        void onPageChanged(String url, String title);
        void onProgressChanged(int progress);
        void onThemeDetected(int bgColorRgb, boolean isLight, int bottomBgColorRgb, boolean bottomIsLight);
        void onScrollDelta(int scrollY, int dy);
        void onBlockedRequest(int totalBlocked);
        void onFavicon(String host, Bitmap icon);
        void onOpenOmnibox();
        void onDownloadStarted(String url, String filename, String status);
        void onFindMatches(int activeOrdinal, int total);
    }

    private static final String TAG = "WebEngine";
    private static final String DESKTOP_UA =
            "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/126.0.0.0 Safari/537.36";

    private final AtomicInteger pendingBlocks = new AtomicInteger();

    private final Runnable flushBlocks = this::flushBlockedCount;

    private void flushBlockedCount() {
        int count = pendingBlocks.getAndSet(0);
        if (count == 0) return;
        state.blockedTotal += count;
        if (callbacks != null) callbacks.onBlockedRequest(state.blockedTotal);
    }

    private void recordBlock() {
        if (pendingBlocks.getAndIncrement() != 0) return;
        host.postDelayed(flushBlocks, 100);
    }

    private final Activity activity;
    private String youtubeScript;
    private PermissionRequest mediaRequest;
    private AlertDialog mediaDialog;
    private final PullRefreshLayout host;
    private WebView webView;
    private final BrowserState state;
    private final Callbacks callbacks;
    private final String defaultUa;

    private int pendingRestoreScrollY = -1;
    private int lastScrollY = 0;
    private long lastAppNavMs = 0;
    private long lastRedirectToastMs = 0;
    private String currentUrl = BrowserState.START_URL;
    private String currentTitle = "Nueva pestaÃ±a";
    private final Runnable scrollThemeProbeRunnable = this::probePageTheme;

    private static final long KEEP_MS = 5 * 60_000L;
    private static final long KEEP_BUSY_MS = 30 * 60_000L;
    private static final long SETTLE_MS = 3_000L;
    private static final int KEEP_MOST = 3;    // asleep at once, counting those with unfinished work
    private static final int COVERS_MOST = 12; // about 60 KB each

    /** A page that left the screen but is still alive. */
    private static final class Kept {
        WebView view;
        BrowserState.Tab tab;
        long leftAt;
        int hold;
        boolean playing, paused, described;
    }

    private final List<Kept> kept = new ArrayList<>(); // oldest first
    private final ArrayDeque<BrowserState.Tab> covered = new ArrayDeque<>();
    private final Runnable keepTick = this::keepTick;
    private final Runnable restoreTick = this::restoreTick;
    private final ExecutorService images = Executors.newSingleThreadExecutor();
    private BrowserState.Tab shown;
    private ImageView cover;
    private String restoring;          // state being put back, or null
    private boolean restoreReady;      // the page itself has arrived
    private long restoreSince;
    private boolean scrollingBack;
    private boolean stopped, reopen;   // the app is not on screen; the page died meanwhile

    @SuppressLint({"SetJavaScriptEnabled", "AddJavascriptInterface"})
    public WebEngine(Activity activity, BrowserState state, Callbacks callbacks) {
        this.activity = activity;
        this.state = state;
        this.callbacks = callbacks;

        host = new PullRefreshLayout(activity, () -> cover == null ? webView : null, this::reload);
        host.setBackgroundColor(ThemePalette.DARK_BG);
        defaultUa = WebSettings.getDefaultUserAgent(activity);
        CookieManager.getInstance().setAcceptCookie(true);
        webView = createWebView();
        host.addView(webView, 0);
    }

    @SuppressLint("SetJavaScriptEnabled")
    private WebView createWebView() {
        WebView webView = new WebView(activity);
        webView.setBackgroundColor(ThemePalette.DARK_BG);
        webView.setOverScrollMode(View.OVER_SCROLL_NEVER);
        webView.setVerticalScrollBarEnabled(false);
        webView.setHorizontalScrollBarEnabled(false);
        webView.setDefaultFocusHighlightEnabled(false);
        if (android.os.Build.VERSION.SDK_INT >= 29) {
            webView.setForceDarkAllowed(false);
        }

        WebSettings ws = webView.getSettings();
        ws.setJavaScriptEnabled(state.javascriptEnabled);
        ws.setDomStorageEnabled(true);
        ws.setDatabaseEnabled(true);
        ws.setLoadWithOverviewMode(true);
        ws.setUseWideViewPort(true);
        ws.setBuiltInZoomControls(false);
        ws.setDisplayZoomControls(false);
        ws.setSupportZoom(true);
        ws.setMediaPlaybackRequiresUserGesture(true);
        ws.setJavaScriptCanOpenWindowsAutomatically(false);
        ws.setMixedContentMode(WebSettings.MIXED_CONTENT_COMPATIBILITY_MODE);
        ws.setCacheMode(WebSettings.LOAD_DEFAULT);

        CookieManager.getInstance().setAcceptThirdPartyCookies(webView, false);

        webView.setOnScrollChangeListener((v, scrollX, scrollY, oldScrollX, oldScrollY) -> {
            if (v != this.webView) return;
            int dy = scrollY - oldScrollY;
            lastScrollY = scrollY;
            state.activeTab().scrollY = scrollY;
            if (callbacks != null && restoring == null && !scrollingBack) callbacks.onScrollDelta(scrollY, dy);
            webView.removeCallbacks(scrollThemeProbeRunnable);
            webView.postDelayed(scrollThemeProbeRunnable, 220);
        });

        webView.setFindListener((activeOrdinal, numberOfMatches, isDoneCounting) -> {
            if (callbacks != null) callbacks.onFindMatches(activeOrdinal, numberOfMatches);
        });

        webView.setDownloadListener(this::handleDownload);
        webView.setWebViewClient(new GLClient());
        webView.setWebChromeClient(new GLChrome(webView));
        return webView;
    }

    public View getView() {
        return host;
    }

    public String getCurrentUrl() {
        return currentUrl;
    }

    public String getCurrentTitle() {
        return currentTitle;
    }

    public boolean canGoBack() {
        return webView.canGoBack();
    }

    public boolean canGoForward() {
        return webView.canGoForward();
    }

    public void goBack() {
        if (webView.canGoBack()) {
            lastAppNavMs = SystemClock.elapsedRealtime();
            webView.goBack();
        }
    }

    public void goForward() {
        if (webView.canGoForward()) {
            lastAppNavMs = SystemClock.elapsedRealtime();
            webView.goForward();
        }
    }

    public void reload() {
        if (BrowserState.START_URL.equals(currentUrl)) {
            loadStartPage();
        } else {
            webView.reload();
        }
    }

    public void loadTab(BrowserState.Tab tab) {
        finishMediaRequest(false);
        host.reset();
        if (shown != null && shown != tab) leave();
        for (Kept k : kept) {
            if (k.tab == tab) {
                wake(k);
                return;
            }
        }
        open(tab);
    }

    private boolean exists(BrowserState.Tab tab) {
        for (BrowserState.Space sp : state.spaces) if (sp.tabs.contains(tab)) return true;
        return false;
    }

    /** Takes the page off the screen. It stays asleep unless nobody can come back to it. */
    private void leave() {
        stopRestore();
        webView.removeCallbacks(scrollThemeProbeRunnable);
        webView.clearMatches();
        BrowserState.Tab tab = shown;
        shown = null;
        // Private pages leave nothing behind, and the start page is cheaper to draw again.
        if (tab.incognito || reopen || BrowserState.START_URL.equals(currentUrl) || !exists(tab)) {
            destroy(webView);
            tab.pageState = null;
            tab.history = null;
            covered.remove(tab);
            tab.cover = null;
        } else {
            Kept k = new Kept();
            k.view = webView;
            k.tab = tab;
            k.leftAt = SystemClock.elapsedRealtime();
            kept.add(k);
            // Off to one side rather than detached: Android stops the sound of pages that are not in a window.
            webView.setTranslationX(host.getWidth() * 2f);
            describe(webView, tab, () -> {
                k.described = true;
                k.hold = tab.hold;
                webViewPlaying(k);
            });
            host.removeCallbacks(keepTick);
            host.postDelayed(keepTick, SETTLE_MS);
        }
        reopen = false;
    }

    /** Writes down how the page is. */
    private void describe(WebView view, BrowserState.Tab tab, Runnable done) {
        Bundle history = new Bundle();
        tab.history = view.saveState(history) != null ? history : null;
        view.evaluateJavascript(PageState.READ, json -> {
            // [scroll,hold,{state}]
            int a = json == null ? -1 : json.indexOf(','), b = a < 0 ? -1 : json.indexOf(',', a + 1);
            if (b > 0 && json.endsWith("]")) {
                tab.hold = json.charAt(a + 1) - '0';
                tab.pageState = json.substring(b + 1, json.length() - 1);
            }
            if (done != null) done.run();
        });
    }

    private void webViewPlaying(Kept k) {
        k.view.evaluateJavascript(PageState.PLAYING, value -> {
            boolean was = k.playing;
            k.playing = "true".equals(value);
            if (was && !k.playing) k.leftAt = SystemClock.elapsedRealtime();
            if (!k.playing && k.view != webView) host.removeView(k.view);
        });
    }

    private void wake(Kept k) {
        kept.remove(k);
        webView = k.view;
        shown = k.tab;
        webView.setTranslationX(0f);
        if (webView.getParent() == null) host.addView(webView, 0);
        webView.onResume();
        applyTabSettings(shown);
        pendingRestoreScrollY = -1;
        lastScrollY = webView.getScrollY();
        currentUrl = shown.url;
        currentTitle = shown.title == null ? "" : shown.title;
        if (callbacks != null) {
            callbacks.onProgressChanged(100);
            callbacks.onPageChanged(currentUrl, currentTitle);
        }
        injectNightShade(shown.nightShade || state.nightShadeGlobal);
    }

    private void open(BrowserState.Tab tab) {
        stopRestore();
        boolean fresh = shown != tab;
        if (fresh && !blank()) { // the last one left with its tab
            webView = createWebView();
            host.addView(webView, 0);
        }
        shown = tab;
        reopen = false;
        applyTabSettings(tab);
        pendingRestoreScrollY = tab.pageState == null ? Math.max(0, tab.scrollY) : -1;
        currentUrl = tab.url == null || tab.url.isEmpty() ? BrowserState.START_URL : tab.url;
        currentTitle = tab.title == null ? "" : tab.title;

        if (BrowserState.START_URL.equals(currentUrl)) {
            loadStartPage();
        } else {
            if (fresh) beginRestore(tab);
            if (!fresh || tab.history == null || webView.restoreState(tab.history) == null) webView.loadUrl(currentUrl);
        }
        if (callbacks != null) {
            callbacks.onPageChanged(currentUrl, currentTitle);
        }
    }

    /** Not the user's scroll, so the bar stays where it is. */
    private void scrollBackTo(WebView view, int y) {
        if (view != webView) return;
        scrollingBack = true;
        view.scrollTo(0, y);
        scrollingBack = false;
    }

    /** The live view has no page of its own yet. */
    private boolean blank() {
        if (webView.getParent() != host) return false;
        for (Kept k : kept) if (k.view == webView) return false;
        return true;
    }

    private void destroy(WebView view) {
        host.removeView(view);
        view.stopLoading();
        view.destroy();
    }

    /** Closes the pages that left the screen; with {@code all} false, only those nobody would miss. */
    public void closeKept(boolean all) {
        for (int i = kept.size() - 1; i >= 0; i--) {
            Kept k = kept.get(i);
            if (all || (!k.playing && k.hold == PageState.HOLD_NONE)) destroy(kept.remove(i).view);
        }
    }

    /** Closes what has been asleep for too long, and at once whatever lost its tab. */
    void keepTick() {
        long now = SystemClock.elapsedRealtime();
        int plain = 0, quiet = 0;
        for (int i = kept.size() - 1; i >= 0; i--) { // newest first, so the oldest are the ones in excess
            Kept k = kept.get(i);
            if (!exists(k.tab)) {
                destroy(kept.remove(i).view);
                continue;
            }
            if (k.playing) {
                webViewPlaying(k);
                continue;
            }
            boolean busy = k.hold != PageState.HOLD_NONE;
            boolean extra = ++quiet > KEEP_MOST || (!busy && ++plain > 1);
            long age = now - k.leftAt;
            if (age > (busy ? KEEP_BUSY_MS : KEEP_MS) || (extra && (k.described || age > SETTLE_MS))) {
                destroy(kept.remove(i).view);
            } else if (!k.paused && age >= SETTLE_MS) {
                k.paused = true;
                k.view.onPause();
            }
        }
        host.removeCallbacks(keepTick);
        if (!kept.isEmpty()) host.postDelayed(keepTick, 5_000L);
    }

    private void beginRestore(BrowserState.Tab tab) {
        if (tab.pageState == null) return;
        restoring = tab.pageState;
        restoreSince = SystemClock.elapsedRealtime();
        Bitmap picture = tab.cover == null ? null : BitmapFactory.decodeByteArray(tab.cover, 0, tab.cover.length);
        if (picture != null) {
            cover = new ImageView(activity);
            cover.setScaleType(ImageView.ScaleType.MATRIX);
            Matrix fit = new Matrix();
            float scale = host.getWidth() / (float) picture.getWidth();
            fit.setScale(scale, scale);
            cover.setImageMatrix(fit);
            cover.setImageBitmap(picture);
            cover.setBackgroundColor(tab.pageBottomBgColor);
            cover.setOnTouchListener((v, e) -> { // whoever touches it wants the page
                endCover();
                return false;
            });
            host.addView(cover);
        }
        host.postDelayed(restoreTick, 100);
    }

    private void restoreTick() {
        if (restoring == null) return;
        long age = SystemClock.elapsedRealtime() - restoreSince;
        if (age > (restoreReady ? 2_500L : 8_000L)) endCover();
        if (age > 15_000L) {
            stopRestore();
            return;
        }
        host.postDelayed(restoreTick, 100);
        if (!restoreReady) return;
        final WebView asked = webView;
        asked.evaluateJavascript(PageState.restore(restoring), value -> {
            if (asked != webView || restoring == null) return;
            if ("2".equals(value) || "3".equals(value)) stopRestore();
            else if ("1".equals(value)) endCover();
        });
    }

    private void stopRestore() {
        host.removeCallbacks(restoreTick);
        restoring = null;
        restoreReady = false;
        endCover();
    }

    private void endCover() {
        if (cover == null) return;
        final ImageView old = cover;
        cover = null;
        old.setOnTouchListener(null);
        old.animate().alpha(0f).setDuration(140).withEndAction(() -> host.removeView(old)).start();
    }

    public void loadUrl(String url) {
        String resolved = GLCore.resolveUrl(url);
        BrowserState.Tab tab = state.activeTab();
        tab.url = resolved;
        tab.hibernated = false;
        tab.scrollY = 0;
        pendingRestoreScrollY = 0;
        currentUrl = resolved;

        stopRestore();
        if (BrowserState.START_URL.equals(resolved)) {
            loadStartPage();
        } else {
            lastAppNavMs = SystemClock.elapsedRealtime();
            webView.clearFocus();
            webView.loadUrl(resolved);
        }
        if (callbacks != null) {
            callbacks.onPageChanged(resolved, tab.title);
        }
    }

    public void loadStartPage() {
        currentUrl = BrowserState.START_URL;
        currentTitle = "Nueva pestaÃ±a";
        BrowserState.Tab tab = state.activeTab();
        tab.pageBgColor = ThemePalette.DARK_BG;
        tab.pageIsLight = false;
        tab.pageBottomBgColor = ThemePalette.DARK_BG;
        tab.pageBottomIsLight = false;
        webView.setBackgroundColor(ThemePalette.DARK_BG);
        String html = StartPageHtml.render(state);
        webView.loadDataWithBaseURL(BrowserState.START_URL, html, "text/html", "UTF-8", BrowserState.START_URL);
        if (callbacks != null) {
            callbacks.onThemeDetected(ThemePalette.DARK_BG, false, ThemePalette.DARK_BG, false);
            callbacks.onPageChanged(currentUrl, currentTitle);
        }
    }

    public void refreshStartPageIfVisible() {
        if (BrowserState.START_URL.equals(currentUrl)) {
            String html = StartPageHtml.render(state);
            webView.loadDataWithBaseURL(BrowserState.START_URL, html, "text/html", "UTF-8", BrowserState.START_URL);
        }
    }

    public void applyTabSettings(BrowserState.Tab tab) {
        WebSettings ws = webView.getSettings();
        ws.setJavaScriptEnabled(state.javascriptEnabled);
        ws.setTextZoom(Math.max(50, Math.min(200, tab.zoomPct)));
        ws.setUserAgentString(tab.desktopSite ? DESKTOP_UA : defaultUa);
        ws.setUseWideViewPort(true);
        ws.setLoadWithOverviewMode(true);
        // A private tab neither sends nor keeps cookies, site storage or cache.
        CookieManager.getInstance().setAcceptCookie(!tab.incognito);
        ws.setDomStorageEnabled(!tab.incognito);
        ws.setCacheMode(tab.incognito ? WebSettings.LOAD_NO_CACHE : WebSettings.LOAD_DEFAULT);
    }

    public void setNightShade(boolean enabled) {
        BrowserState.Tab tab = state.activeTab();
        tab.nightShade = enabled;
        state.nightShadeGlobal = enabled;
        injectNightShade(enabled);
    }

    public void stepZoom(int delta) {
        BrowserState.Tab tab = state.activeTab();
        tab.zoomPct = Math.max(50, Math.min(200, tab.zoomPct + delta));
        webView.getSettings().setTextZoom(tab.zoomPct);
    }

    public void setDesktopSite(boolean enabled) {
        BrowserState.Tab tab = state.activeTab();
        tab.desktopSite = enabled;
        webView.getSettings().setUserAgentString(enabled ? DESKTOP_UA : defaultUa);
        if (!BrowserState.START_URL.equals(currentUrl)) {
            webView.reload();
        }
    }

    public void setJavaScriptEnabled(boolean enabled) {
        state.javascriptEnabled = enabled;
        webView.getSettings().setJavaScriptEnabled(enabled);
        if (!BrowserState.START_URL.equals(currentUrl)) {
            webView.reload();
        }
    }

    /** Extract visible text only. The original WebView stays intact behind the reader. */
    public void showReader() {
        WebView page = webView;
        String url = currentUrl;
        if (BrowserState.START_URL.equals(url) || !state.javascriptEnabled) {
            Toast.makeText(activity, "La lectura no estÃ¡ disponible en esta pÃ¡gina", Toast.LENGTH_SHORT).show();
            return;
        }
        String script = "(()=>{const root=document.querySelector('article,[itemprop=articleBody]')"
                + "||document.querySelector('main,[role=main],.mw-parser-output,#content')||document.body;"
                + "const title=root.querySelector('h1')?.innerText||document.title;"
                + "let lines=[],length=0;for(const e of root.querySelectorAll('p,h2,h3,blockquote,pre,li')){"
                + "if(e.closest('nav,aside,footer,form,[aria-hidden=true]')||!e.getClientRects().length"
                + "||e.parentElement.closest('li,blockquote'))continue;"
                + "let t=e.innerText.trim();if(t){lines.push(t);length+=t.length}if(length>200000)break}"
                + "return length>=120?[title,lines.join('\\n\\n')]:null})()";
        page.evaluateJavascript(script, result -> {
            if (page != webView || !url.equals(currentUrl) || stopped || activity.isFinishing() || activity.isDestroyed()) return;
            try {
                org.json.JSONArray article = new org.json.JSONArray(result == null ? "" : result);
                ReaderDialog.show(activity, article.getString(0), article.getString(1));
            } catch (org.json.JSONException ignored) {
                Toast.makeText(activity, "No se ha encontrado un artÃ­culo para leer", Toast.LENGTH_SHORT).show();
            }
        });
    }

    public void translateCurrentPage() {
        if (BrowserState.START_URL.equals(currentUrl) || currentUrl.contains("translate.google.com")) return;
        String target = "https://translate.google.com/translate?sl=auto&tl=es&u=" + Uri.encode(currentUrl);
        loadUrl(target);
    }

    public void findAll(String query) {
        if (query == null || query.isEmpty()) {
            webView.clearMatches();
        } else {
            webView.findAllAsync(query);
        }
    }

    public void findNext(boolean forward) {
        webView.findNext(forward);
    }

    public void clearFind() {
        webView.clearMatches();
    }

    public void printPage() {
        PrintManager pm = (PrintManager) activity.getSystemService(Context.PRINT_SERVICE);
        if (pm == null) return;
        String jobName = "GL-browser - " + (currentTitle.isEmpty() ? GLCore.displayHost(currentUrl) : currentTitle);
        PrintDocumentAdapter adapter = webView.createPrintDocumentAdapter(jobName);
        pm.print(jobName, adapter, new PrintAttributes.Builder().build());
    }

    public void clearCacheAndCookies() {
        closeKept(true);
        webView.clearCache(true);
        webView.clearHistory();
        CookieManager.getInstance().removeAllCookies(null);
        CookieManager.getInstance().flush();
    }

    private File thumbsDir() {
        return new File(activity.getFilesDir(), "thumbs");
    }

    private void writeThumbBytes(long tabId, byte[] bytes) {
        if (bytes == null || bytes.length == 0) return;
        File dir = thumbsDir();
        if (!dir.exists() && !dir.mkdirs()) return;
        File tmp = new File(dir, tabId + ".jpg.tmp");
        File out = new File(dir, tabId + ".jpg");
        try (FileOutputStream fos = new FileOutputStream(tmp)) {
            fos.write(bytes);
        } catch (Throwable t) {
            //noinspection ResultOfMethodCallIgnored
            tmp.delete();
            return;
        }
        if (!tmp.renameTo(out)) {
            //noinspection ResultOfMethodCallIgnored
            tmp.delete();
        }
    }

    public void deleteThumbnail(long tabId) {
        images.execute(() -> {
            File f = new File(thumbsDir(), tabId + ".jpg");
            //noinspection ResultOfMethodCallIgnored
            f.delete();
        });
    }

    private static void pruneThumbnails(File dir, Set<Long> liveIds) {
        File[] files = dir.listFiles();
        if (files != null) {
            for (File f : files) {
                String name = f.getName();
                if (!name.endsWith(".jpg")) {
                    if (name.endsWith(".tmp")) //noinspection ResultOfMethodCallIgnored
                        f.delete();
                    continue;
                }
                try {
                    long id = Long.parseLong(name.substring(0, name.length() - 4));
                    if (!liveIds.contains(id)) //noinspection ResultOfMethodCallIgnored
                        f.delete();
                } catch (NumberFormatException ignored) {
                    //noinspection ResultOfMethodCallIgnored
                    f.delete();
                }
            }
        }
    }

    private int thumbnailWidth() {
        int count = state.totalTabs();
        return count > 24 ? 240 : count > 8 ? 360 : 480;
    }

    // Only the active space has visible previews. Snapshot mutable state before queuing disk work.
    private boolean prunedThumbnails;

    public void loadSavedThumbnails(Runnable onLoaded) {
        BrowserState.Space space = state.activeSpace();
        if (space.thumbnailsRequested) return;
        space.thumbnailsRequested = true;
        if (!prunedThumbnails) {
            prunedThumbnails = true;
            Set<Long> liveIds = new HashSet<>();
            for (BrowserState.Space sp : state.spaces)
                for (BrowserState.Tab t : sp.tabs)
                    if (!t.incognito) liveIds.add(t.id);
            images.execute(() -> pruneThumbnails(thumbsDir(), liveIds));
        }
        List<BrowserState.Tab> tabs = new ArrayList<>();
        for (BrowserState.Tab t : space.tabs)
            if (!t.incognito && (t.thumbnail == null || t.thumbnail.isRecycled())) tabs.add(t);
        if (tabs.isEmpty()) return;
        int target = thumbnailWidth();
        images.execute(() -> {
            File dir = thumbsDir();
            BitmapFactory.Options opts = new BitmapFactory.Options();
            opts.inPreferredConfig = Bitmap.Config.RGB_565;
            Map<BrowserState.Tab, Bitmap> decoded = new HashMap<>();
            for (BrowserState.Tab t : tabs) {
                File f = new File(dir, t.id + ".jpg");
                if (!f.isFile()) continue;
                try {
                    // Older JPEGs may contain the larger transition cover.
                    opts.inJustDecodeBounds = true;
                    opts.inSampleSize = 1;
                    BitmapFactory.decodeFile(f.getPath(), opts);
                    opts.inJustDecodeBounds = false;
                    while (opts.outWidth / opts.inSampleSize >= 2 * target
                            || opts.outHeight / opts.inSampleSize > 1040)
                        opts.inSampleSize *= 2;
                    Bitmap bmp = BitmapFactory.decodeFile(f.getPath(), opts);
                    if (bmp != null) decoded.put(t, bmp);
                } catch (Throwable ignored) {
                }
            }
            if (decoded.isEmpty()) return;
            host.post(() -> {
                boolean any = false;
                for (Map.Entry<BrowserState.Tab, Bitmap> e : decoded.entrySet()) {
                    BrowserState.Tab t = e.getKey();
                    if (t.thumbnail == null || t.thumbnail.isRecycled()) {
                        t.thumbnail = e.getValue();
                        any = true;
                    } else {
                        e.getValue().recycle();
                    }
                }
                if (any && !images.isShutdown() && space == state.activeSpace()) onLoaded.run();
            });
        });
    }

    /** Picture for the tab switcher. When the tab is being left, a larger one is also kept to open it with. */
    public Bitmap captureThumbnail(boolean leaving) {
        int vw = webView.getWidth();
        int vh = webView.getHeight();
        if (vw <= 0 || vh <= 0 || cover != null) return null;
        BrowserState.Tab tab = shown;
        boolean persist = tab != null && !tab.incognito && !BrowserState.START_URL.equals(currentUrl);
        leaving = leaving && persist;
        try {
            // Limit the cost of large sessions while retaining readable recent previews.
            int tw = Math.min(vw, thumbnailWidth());
            int th = Math.max(1, Math.min(1040, Math.round((float) vh * tw / vw)));
            if (!leaving) {
                Bitmap small = draw(tw, th);
                if (persist) {
                    Bitmap copy = small.copy(Bitmap.Config.RGB_565, false);
                    long tid = tab.id;
                    images.execute(() -> {
                        ByteArrayOutputStream out = new ByteArrayOutputStream(32 * 1024);
                        copy.compress(Bitmap.CompressFormat.JPEG, 78, out);
                        copy.recycle();
                        writeThumbBytes(tid, out.toByteArray());
                    });
                }
                return small;
            }
            Bitmap large = draw(vw / 2, vh / 2);
            Bitmap small = Bitmap.createScaledBitmap(large, tw, th, true);
            // createScaledBitmap can return its input. The compressor owns large.
            if (small == large) small = large.copy(Bitmap.Config.RGB_565, false);
            covered.remove(tab);
            covered.add(tab);
            if (covered.size() > COVERS_MOST) covered.remove().cover = null;
            long tid = tab.id;
            images.execute(() -> {
                ByteArrayOutputStream out = new ByteArrayOutputStream(64 * 1024);
                large.compress(Bitmap.CompressFormat.JPEG, 80, out);
                large.recycle();
                byte[] bytes = out.toByteArray();
                host.post(() -> {
                    if (covered.contains(tab)) tab.cover = bytes;
                });
                writeThumbBytes(tid, bytes);
            });
            return small;
        } catch (Throwable t) {
            Log.w(TAG, "Thumbnail capture skipped: " + t.getMessage());
            return null;
        }
    }

    private Bitmap draw(int w, int h) {
        Bitmap bmp = Bitmap.createBitmap(w, h, Bitmap.Config.RGB_565);
        Canvas c = new Canvas(bmp);
        c.scale(w / (float) webView.getWidth(), h / (float) webView.getHeight());
        c.translate(-webView.getScrollX(), -webView.getScrollY());
        webView.draw(c);
        return bmp;
    }

    /** The app left the screen. The system may close the page while it is away, so note how it is first. */
    public void onStop() {
        stopped = true;
        if (shown != null && restoring == null && !shown.incognito && !BrowserState.START_URL.equals(currentUrl)) {
            describe(webView, shown, null);
        }
        webView.onPause();
        for (Kept k : kept) k.view.onPause();
    }

    public void onStart() {
        stopped = false;
        if (reopen) reopenShown();
        webView.onResume();
        for (Kept k : kept) if (!k.paused) k.view.onResume();
    }

    private void reopenShown() {
        BrowserState.Tab tab = shown;
        shown = null;
        open(tab);
    }

    public void destroy() {
        finishMediaRequest(false);
        host.removeCallbacks(flushBlocks);
        flushBlockedCount();
        host.removeCallbacks(keepTick);
        host.removeCallbacks(restoreTick);
        webView.removeCallbacks(scrollThemeProbeRunnable);
        closeKept(true);
        destroy(webView);
        images.shutdown();
    }

    private static String sanitizeDownloadName(String raw) {
        if (raw == null) return "descarga";
        String clean = raw.replace('\\', '_').replace('/', '_').replaceAll("[\\r\\n\\t\\x00-\\x1f:*?\"<>|]", "_").trim();
        if (clean.isEmpty() || ".".equals(clean) || "..".equals(clean)) return "descarga";
        return clean.length() > 140 ? clean.substring(0, 140) : clean;
    }

    private void handleDownload(String url, String ua, String contentDisposition, String mimeType, long contentLength) {
        if (url == null || url.isEmpty()) return;
        String filename = sanitizeDownloadName(URLUtil.guessFileName(url, contentDisposition, mimeType));
        BrowserState.DownloadItem item = state.addDownload(url, filename, "En cola");
        if (callbacks != null) callbacks.onDownloadStarted(url, filename, "En cola");

        // Handle data: URLs directly (DownloadManager only accepts http/https).
        if (url.startsWith("data:")) {
            saveDataUrl(item, url, filename, mimeType);
            return;
        }
        if (!url.startsWith("http://") && !url.startsWith("https://")) {
            item.status = "No compatible";
            Toast.makeText(activity, "Descarga no compatible: " + filename, Toast.LENGTH_SHORT).show();
            return;
        }
        try {
            DownloadManager.Request req = new DownloadManager.Request(Uri.parse(url));
            if (mimeType != null && !mimeType.isEmpty()) req.setMimeType(mimeType);
            String cookie = CookieManager.getInstance().getCookie(url);
            if (cookie != null && !cookie.isEmpty()) req.addRequestHeader("Cookie", cookie);
            if (ua != null && !ua.isEmpty()) req.addRequestHeader("User-Agent", ua);
            if (currentUrl != null && (currentUrl.startsWith("http://") || currentUrl.startsWith("https://"))) {
                req.addRequestHeader("Referer", currentUrl);
            }
            req.setTitle(filename);
            req.setDescription("Descargando con GL-browser");
            req.setNotificationVisibility(DownloadManager.Request.VISIBILITY_VISIBLE_NOTIFY_COMPLETED);
            if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) {
                req.allowScanningByMediaScanner();
            }
            req.setDestinationInExternalPublicDir(Environment.DIRECTORY_DOWNLOADS, filename);
            DownloadManager dm = (DownloadManager) activity.getSystemService(Context.DOWNLOAD_SERVICE);
            if (dm != null) {
                item.dmId = dm.enqueue(req);
                item.status = "Descargando";
                Toast.makeText(activity, "Descargando " + filename, Toast.LENGTH_SHORT).show();
            } else {
                item.status = "Error";
                Toast.makeText(activity, "No se pudo iniciar la descarga", Toast.LENGTH_SHORT).show();
            }
        } catch (Throwable e) {
            item.status = "Error";
            Log.w(TAG, "Download failed for " + url + ": " + e.getMessage());
            Toast.makeText(activity, "Error al descargar " + filename, Toast.LENGTH_SHORT).show();
        }
    }

    private void saveDataUrl(BrowserState.DownloadItem item, String dataUrl, String filename, String fallbackMime) {
        images.execute(() -> {
            try {
                int comma = dataUrl.indexOf(',');
                if (comma < 0) throw new IllegalArgumentException("Malformed data URL");
                String meta = dataUrl.substring(5, comma);
                String payload = dataUrl.substring(comma + 1);
                boolean isBase64 = meta.contains(";base64");
                byte[] bytes = isBase64
                        ? Base64.decode(payload, Base64.DEFAULT)
                        : Uri.decode(payload).getBytes(java.nio.charset.StandardCharsets.UTF_8);
                String mime = fallbackMime != null && !fallbackMime.isEmpty() ? fallbackMime : "application/octet-stream";
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                    ContentValues values = new ContentValues();
                    values.put(MediaStore.Downloads.DISPLAY_NAME, filename);
                    values.put(MediaStore.Downloads.MIME_TYPE, mime);
                    values.put(MediaStore.Downloads.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS);
                    Uri uri = activity.getContentResolver().insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, values);
                    if (uri == null) throw new IllegalStateException("MediaStore insert returned null");
                    try (java.io.OutputStream out = activity.getContentResolver().openOutputStream(uri)) {
                        if (out == null) throw new IllegalStateException("OutputStream is null");
                        out.write(bytes);
                    }
                } else {
                    File out = new File(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS), filename);
                    try (FileOutputStream fos = new FileOutputStream(out)) {
                        fos.write(bytes);
                    }
                }
                host.post(() -> {
                    item.status = "Completado";
                    Toast.makeText(activity, "Descargado " + filename, Toast.LENGTH_SHORT).show();
                });
            } catch (Throwable t) {
                Log.w(TAG, "data: download failed: " + t.getMessage());
                host.post(() -> {
                    item.status = "Error";
                    Toast.makeText(activity, "Error al guardar " + filename, Toast.LENGTH_SHORT).show();
                });
            }
        });
    }

    public void refreshDownloadStatuses() {
        DownloadManager dm = (DownloadManager) activity.getSystemService(Context.DOWNLOAD_SERVICE);
        if (dm == null) return;
        for (BrowserState.DownloadItem item : state.downloads) {
            if (item.dmId < 0) continue;
            DownloadManager.Query q = new DownloadManager.Query().setFilterById(item.dmId);
            try (Cursor c = dm.query(q)) {
                if (c != null && c.moveToFirst()) {
                    int col = c.getColumnIndex(DownloadManager.COLUMN_STATUS);
                    if (col < 0) continue;
                    int st = c.getInt(col);
                    if (st == DownloadManager.STATUS_SUCCESSFUL) item.status = "Completado";
                    else if (st == DownloadManager.STATUS_FAILED) item.status = "Error";
                    else if (st == DownloadManager.STATUS_PAUSED) item.status = "En pausa";
                    else if (st == DownloadManager.STATUS_RUNNING) item.status = "Descargando";
                    else if (st == DownloadManager.STATUS_PENDING) item.status = "En cola";
                }
            } catch (Throwable ignored) {
            }
        }
    }

    public void openDownload(BrowserState.DownloadItem item) {
        if (item == null) return;
        DownloadManager dm = (DownloadManager) activity.getSystemService(Context.DOWNLOAD_SERVICE);
        if (dm != null && item.dmId >= 0) {
            try {
                Uri fileUri = dm.getUriForDownloadedFile(item.dmId);
                if (fileUri != null) {
                    Intent view = new Intent(Intent.ACTION_VIEW);
                    String mime = dm.getMimeTypeForDownloadedFile(item.dmId);
                    view.setDataAndType(fileUri, mime != null ? mime : "*/*");
                    view.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK);
                    activity.startActivity(view);
                    return;
                }
            } catch (Throwable ignored) {
            }
        }
        try {
            activity.startActivity(new Intent(DownloadManager.ACTION_VIEW_DOWNLOADS));
        } catch (Throwable ignored) {
            Toast.makeText(activity, "No se pudo abrir la descarga", Toast.LENGTH_SHORT).show();
        }
    }

    /**
     * Samples the true top-edge background RGB of the webpage:
     *   1. <meta name="theme-color"> if present & valid
     *   2. document.elementFromPoint(innerWidth / 2, 2) walking up parentElement until opaque (alpha > 0.85)
     *   3. getComputedStyle(document.body).backgroundColor
     *   4. getComputedStyle(document.documentElement).backgroundColor
     */
    public void probeThemeNow() {
        webView.removeCallbacks(scrollThemeProbeRunnable);
        probePageTheme();
    }

    private void probePageTheme() {
        if (BrowserState.START_URL.equals(currentUrl)) {
            BrowserState.Tab tab = state.activeTab();
            tab.pageBgColor = ThemePalette.DARK_BG;
            tab.pageIsLight = false;
            tab.pageBottomBgColor = ThemePalette.DARK_BG;
            tab.pageBottomIsLight = false;
            if (callbacks != null) callbacks.onThemeDetected(ThemePalette.DARK_BG, false, ThemePalette.DARK_BG, false);
            return;
        }
        final BrowserState.Tab probed = state.activeTab();
        final String probedUrl = currentUrl;
        String js = "(function(){"
                + "function isOpaque(c){"
                + "if(!c||c==='transparent'||c==='rgba(0, 0, 0, 0)')return false;"
                + "var m=c.match(/rgba?\\(([^)]+)\\)/);"
                + "if(!m)return true;"
                + "var p=m[1].split(/[\\s,\\/]+/).filter(Boolean);"
                + "if(p.length>=4){var a=parseFloat(p[3]);if(p[3].indexOf('%')>=0)a/=100;return a>0.85;}"
                + "return true;"
                + "}"
                + "function sampleY(y){"
                + "try{"
                + "var el=document.elementFromPoint(Math.max(1,Math.floor(window.innerWidth/2)),y);"
                + "while(el){var bg=getComputedStyle(el).backgroundColor;if(isOpaque(bg)){return bg;}el=el.parentElement;}"
                + "}catch(e){}"
                + "return '';"
                + "}"
                + "var m=document.querySelector('meta[name=\"theme-color\"]');"
                + "var tc=m?(m.getAttribute('content')||'').trim():'';"
                + "var topS=sampleY(2);"
                + "var botS=sampleY(Math.max(2,window.innerHeight-3));"
                + "var bbg=document.body?getComputedStyle(document.body).backgroundColor||'':'';"
                + "var hbg=document.documentElement?getComputedStyle(document.documentElement).backgroundColor||'':'';"
                + "return tc+'|'+topS+'|'+bbg+'|'+hbg+'|'+botS;"
                + "})();";
        webView.evaluateJavascript(js, value -> {
            if (value == null || value.equals("null")) return;
            if (state.activeTab() != probed || !probedUrl.equals(currentUrl)) return; // another page is showing now
            String clean = value;
            if (clean.length() >= 2 && clean.startsWith("\"") && clean.endsWith("\"")) {
                clean = clean.substring(1, clean.length() - 1);
            }
            clean = clean.replace("\\\"", "\"");
            String[] parts = clean.split("\\|", -1);

            int topChosen = -1;
            // 1. Check <meta name="theme-color"> if present & valid
            if (parts.length >= 1 && !parts[0].isEmpty()) {
                topChosen = ThemePalette.parseOpaqueColor(parts[0], 0.85f, -1);
            }
            // 2. Otherwise sampled top-edge elementFromPoint parent walk (alpha > 0.85)
            if (topChosen == -1 && parts.length >= 2 && !parts[1].isEmpty()) {
                topChosen = ThemePalette.parseOpaqueColor(parts[1], 0.85f, -1);
            }
            // 3. Fallback to document.body backgroundColor
            if (topChosen == -1 && parts.length >= 3 && !parts[2].isEmpty()) {
                topChosen = ThemePalette.parseOpaqueColor(parts[2], 0.85f, -1);
            }
            // 4. Fallback to document.documentElement backgroundColor
            if (topChosen == -1 && parts.length >= 4 && !parts[3].isEmpty()) {
                topChosen = ThemePalette.parseOpaqueColor(parts[3], 0.85f, -1);
            }
            // Default to crisp white for web pages without explicit background
            if (topChosen == -1) {
                topChosen = 0xFFFFFFFF;
            }

            int bottomChosen = -1;
            if (parts.length >= 5 && !parts[4].isEmpty()) {
                bottomChosen = ThemePalette.parseOpaqueColor(parts[4], 0.85f, -1);
            }
            if (bottomChosen == -1) {
                bottomChosen = topChosen;
            }

            if (state.activeTab().nightShade || state.nightShadeGlobal) {
                topChosen = 0xFF0D0D10;
                bottomChosen = 0xFF0D0D10;
            }
            boolean topIsLight = ThemePalette.isLightColor(topChosen);
            boolean bottomIsLight = ThemePalette.isLightColor(bottomChosen);
            BrowserState.Tab tab = state.activeTab();
            tab.pageBgColor = topChosen;
            tab.pageIsLight = topIsLight;
            tab.pageBottomBgColor = bottomChosen;
            tab.pageBottomIsLight = bottomIsLight;
            webView.setBackgroundColor(bottomChosen);
            if (callbacks != null) callbacks.onThemeDetected(topChosen, topIsLight, bottomChosen, bottomIsLight);
        });
    }

    private void injectCosmeticIfAllowed() {
        if (!state.blocking || state.adblockLevel <= 0 || BrowserState.START_URL.equals(currentUrl)) return;
        if (!state.cosmeticFilter && !state.clickToPlay) return;
        StringBuilder js = new StringBuilder("(()=>{");
        if (state.cosmeticFilter) {
            String css = GLCore.cosmeticCss();
            js.append("if(!document.getElementById('__gl_cosmetic')){")
                    .append("const s=document.createElement('style');s.id='__gl_cosmetic';")
                    .append("s.textContent=").append(org.json.JSONObject.quote(css)).append(";")
                    .append("(document.head||document.documentElement).appendChild(s);}");
        }
        if (state.clickToPlay) {
            js.append("if(!window.__glPlayListen){window.__glPlayListen=1;")
                    .append(AdScripts.PLAY_LISTENER).append("}");
        }
        js.append("})();");
        webView.evaluateJavascript(js.toString(), null);
    }

    private void injectNightShade(boolean enable) {
        if (BrowserState.START_URL.equals(currentUrl)) return;
        String js = enable
                ? "(function(){var s=document.getElementById('__gl_night');"
                  + "if(!s){s=document.createElement('style');s.id='__gl_night';"
                  + "s.textContent='html{filter:invert(0.92) hue-rotate(180deg)!important;background:#0d0d10!important;}"
                  + "img,video,picture,canvas,svg{filter:invert(1) hue-rotate(180deg)!important;}';"
                  + "document.head.appendChild(s);}})();"
                : "(function(){var s=document.getElementById('__gl_night');if(s)s.remove();})();";
        webView.evaluateJavascript(js, null);
        probePageTheme();
    }

    private void applyVideoPolicy(WebView view, String url) {
        String host = Uri.parse(url).getHost();
        if (host == null || !(host.equals("youtube.com") || host.endsWith(".youtube.com"))) return;
        if (youtubeScript == null) {
            try (java.io.InputStream in = activity.getAssets().open("youtube.js")) {
                ByteArrayOutputStream out = new ByteArrayOutputStream();
                byte[] buf = new byte[4096];
                for (int n; (n = in.read(buf)) != -1;) out.write(buf, 0, n);
                youtubeScript = out.toString("UTF-8");
            } catch (java.io.IOException e) {
                Log.w("GL", "YouTube playback policy unavailable", e);
                return;
            }
        }
        view.evaluateJavascript(youtubeScript, null);
    }

    private final class GLClient extends WebViewClient {
        @Override
        public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
            String url = request.getUrl().toString();
            if ("gl://omnibox".equals(url)) {
                if (callbacks != null) callbacks.onOpenOmnibox();
                return true;
            }
            if ("gl://home".equals(url)) {
                loadStartPage();
                return true;
            }
            if (url.startsWith("http://") || url.startsWith("https://")) {
                if (shouldBlockRedirect(request, url)) {
                    recordBlock();
                    long now = SystemClock.elapsedRealtime();
                    if (now - lastRedirectToastMs > 2500) {
                        lastRedirectToastMs = now;
                        String host = request.getUrl().getHost();
                        Toast.makeText(activity, "RedirecciÃ³n bloqueada" + (host != null ? ": " + host : ""),
                                Toast.LENGTH_SHORT).show();
                    }
                    return true;
                }
                return false;
            }
            if (request.hasGesture()) openExternal(url);
            return true;
        }

        private boolean shouldBlockRedirect(WebResourceRequest request, String url) {
            if (!state.blockRedirects || !request.isForMainFrame()) return false;
            if (currentUrl == null || BrowserState.START_URL.equals(currentUrl)) return false;
            if (SystemClock.elapsedRealtime() - lastAppNavMs < 2500) return false;
            String fromHost = Uri.parse(currentUrl).getHost();
            String toHost = request.getUrl().getHost();
            if (AdScripts.sameSite(fromHost, toHost)) return false;
            if (state.blocking && state.adblockLevel > 0 && GLCore.shouldBlock(url, true)) return true;
            return !request.hasGesture() && !request.isRedirect();
        }

        /** Hands mailto:, tel:, intent: and similar links to the app that owns them. */
        private void openExternal(String url) {
            try {
                Intent intent = Intent.parseUri(url, Intent.URI_INTENT_SCHEME);
                String fallback = intent.getStringExtra("browser_fallback_url");
                String scheme = intent.getScheme();
                if (scheme == null || "file".equals(scheme) || "content".equals(scheme) || "javascript".equals(scheme)) return;
                Intent safe = new Intent(Intent.ACTION_VIEW, intent.getData());
                safe.setPackage(intent.getPackage());
                safe.addCategory(Intent.CATEGORY_BROWSABLE);
                try {
                    activity.startActivity(safe);
                } catch (ActivityNotFoundException e) {
                    if (fallback != null && (fallback.startsWith("https://") || fallback.startsWith("http://"))) loadUrl(fallback);
                    else Toast.makeText(activity, "Ninguna aplicaciÃ³n puede abrir este enlace", Toast.LENGTH_SHORT).show();
                }
            } catch (URISyntaxException | SecurityException e) {
                Log.w(TAG, "External link ignored: " + e.getMessage());
            }
        }

        @Override
        public WebResourceResponse shouldInterceptRequest(WebView view, WebResourceRequest request) {
            if (!state.blocking || state.adblockLevel == 0 || request.isForMainFrame()) return null;
            Uri uri = request.getUrl();
            if (!"https".equals(uri.getScheme()) && !"http".equals(uri.getScheme())) return null;
            if (GLCore.shouldBlock(uri.toString(), false)) {
                recordBlock();
                return AdScripts.blocked(uri);
            }
            if (state.clickToPlay && "GET".equals(request.getMethod()) && AdScripts.player(uri)) {
                return AdScripts.playerButton();
            }
            return null;
        }

        /** All pages share one process. Without this the system would close the whole app along with it. */
        @Override
        public boolean onRenderProcessGone(WebView view, RenderProcessGoneDetail detail) {
            for (int i = kept.size() - 1; i >= 0; i--) if (kept.get(i).view == view) kept.remove(i);
            if (view == webView) {
                stopRestore();
                if (stopped) reopen = true;
                else host.post(WebEngine.this::reopenShown);
                webView = createWebView();
                host.addView(webView, 0);
            }
            host.removeView(view);
            view.destroy();
            return true;
        }

        @Override
        public void onPageStarted(WebView view, String url, Bitmap favicon) {
            if (view != webView || "about:blank".equals(url)) return;
            finishMediaRequest(false);
            if (restoreReady) stopRestore(); // it is already going somewhere else
            currentUrl = url;
            BrowserState.Tab tab = state.activeTab();
            tab.url = url;
            if (callbacks != null) callbacks.onPageChanged(url, currentTitle);
            view.clearFocus();
        }

        @Override
        public void onPageCommitVisible(WebView view, String url) {
            if (view != webView || "about:blank".equals(url)) return;
            applyVideoPolicy(view, url);
            injectCosmeticIfAllowed();
            if (restoring != null && !restoreReady) {
                restoreReady = true;
                restoreSince = SystemClock.elapsedRealtime();
            }
            probePageTheme();
            if (state.activeTab().nightShade || state.nightShadeGlobal) {
                injectNightShade(true);
            }
            if (pendingRestoreScrollY > 0) {
                final int y = pendingRestoreScrollY;
                view.postDelayed(() -> scrollBackTo(view, y), 60);
            }
        }

        @Override
        public void onReceivedError(WebView view, WebResourceRequest request, WebResourceError error) {
            if (view == webView && request.isForMainFrame()) host.finishRefresh();
        }

        @Override
        public void onPageFinished(WebView view, String url) {
            if (view != webView || "about:blank".equals(url)) return;
            host.finishRefresh();
            applyVideoPolicy(view, url);
            currentUrl = url;
            String t = view.getTitle();
            if (t != null && !t.isEmpty()) currentTitle = t;
            BrowserState.Tab tab = state.activeTab();
            tab.url = url;
            if (!currentTitle.isEmpty()) tab.title = currentTitle;

            if (!tab.incognito) state.rememberHistory(url, currentTitle);
            probePageTheme();
            injectCosmeticIfAllowed();
            if (state.activeTab().nightShade || state.nightShadeGlobal) {
                injectNightShade(true);
            }
            if (pendingRestoreScrollY > 0) {
                final int y = pendingRestoreScrollY;
                pendingRestoreScrollY = -1;
                view.postDelayed(() -> scrollBackTo(view, y), 100);
            } else {
                pendingRestoreScrollY = -1;
            }

            if (callbacks != null) {
                callbacks.onProgressChanged(100);
                callbacks.onPageChanged(url, currentTitle);
            }
            view.clearFocus();
            view.evaluateJavascript("if(document.activeElement&&document.activeElement.tagName!=='INPUT'&&document.activeElement.tagName!=='TEXTAREA')document.activeElement.blur();", null);
        }
    }

    private void finishMediaRequest(boolean grant) {
        PermissionRequest request = mediaRequest;
        if (request == null) return;
        mediaRequest = null;
        mediaDialog.dismiss();
        mediaDialog = null;
        if (grant) request.grant(new String[]{PermissionRequest.RESOURCE_PROTECTED_MEDIA_ID});
        else request.deny();
    }

    private final class GLChrome extends WebChromeClient {
        private final WebView page;
        GLChrome(WebView page) { this.page = page; }

        @Override public void onPermissionRequest(PermissionRequest request) {
            Uri origin = request.getOrigin();
            Uri visible = Uri.parse(page.getUrl() == null ? "" : page.getUrl());
            if (page != webView || stopped || activity.isFinishing() || activity.isDestroyed() ||
                    mediaRequest != null || !"https".equals(origin.getScheme()) ||
                    !"https".equals(visible.getScheme()) || !origin.getAuthority().equals(visible.getAuthority()) ||
                    !java.util.Arrays.asList(request.getResources()).contains(PermissionRequest.RESOURCE_PROTECTED_MEDIA_ID)) {
                request.deny();
                return;
            }
            mediaRequest = request;
            mediaDialog = new AlertDialog.Builder(activity)
                    .setTitle("Contenido protegido")
                    .setMessage("Â¿Permitir que " + origin.getAuthority() +
                            " use el identificador de contenido protegido para reproducir audio o vÃ­deo?")
                    .setPositiveButton("Permitir", (d, i) -> finishMediaRequest(true))
                    .setNegativeButton("Denegar", (d, i) -> finishMediaRequest(false))
                    .setOnCancelListener(d -> finishMediaRequest(false)).show();
        }

        @Override public void onPermissionRequestCanceled(PermissionRequest request) {
            if (mediaRequest == request) {
                mediaRequest = null;
                mediaDialog.dismiss();
                mediaDialog = null;
            }
        }

        @Override
        public void onProgressChanged(WebView view, int newProgress) {
            if (view == webView && callbacks != null) callbacks.onProgressChanged(newProgress);
        }

        @Override
        public void onReceivedTitle(WebView view, String title) {
            for (Kept k : kept) { // music moves on to the next song by itself
                if (k.view == view && title != null && !title.isEmpty()) {
                    k.tab.title = title;
                    if (view.getUrl() != null) k.tab.url = view.getUrl();
                }
            }
            if (view == webView && title != null && !title.isEmpty() && !"about:blank".equals(title)) {
                currentTitle = title;
                state.activeTab().title = title;
                if (callbacks != null) callbacks.onPageChanged(currentUrl, currentTitle);
            }
        }

        @Override
        public void onReceivedIcon(WebView view, Bitmap icon) {
            if (icon == null || view != webView) return;
            String host = GLCore.displayHost(currentUrl);
            state.putCachedFavicon(host, icon);
            state.activeTab().favicon = icon;
            if (callbacks != null) callbacks.onFavicon(host, icon);
        }
    }
}
