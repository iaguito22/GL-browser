package dev.gl.browser;

import android.annotation.SuppressLint;
import android.app.Activity;
import android.app.DownloadManager;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Matrix;
import android.net.Uri;
import android.os.Bundle;
import android.os.Environment;
import android.os.SystemClock;
import android.print.PrintAttributes;
import android.print.PrintDocumentAdapter;
import android.print.PrintManager;
import android.util.Log;
import android.view.View;
import android.webkit.CookieManager;
import android.webkit.RenderProcessGoneDetail;
import android.webkit.URLUtil;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceRequest;
import android.webkit.WebResourceResponse;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.Toast;

import java.util.concurrent.atomic.AtomicInteger;
import java.io.ByteArrayOutputStream;
import java.net.URISyntaxException;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.function.Consumer;

/**
 * Shows one page at a time and keeps RAM low without tabs feeling closed:
 * - The page just left stays paused for a few minutes and comes back untouched
 * - Older ones are closed, but open again with a picture meanwhile, their history, scroll, text and video position
 * - Real ad & tracker interception backed by GLCore.shouldBlock(...)
 * - True seamless status bar RGB sampling (meta theme-color -> elementFromPoint top-edge walk -> body -> html)
 * - Night Shade CSS filter (preserves images/videos), Reader Mode extractor, Desktop UA, zoom
 * - Low-RAM RGB_565 (~240x420) thumbnail capture for Tab Switcher & stacked mini cards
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
    private final FrameLayout host;
    private WebView webView;
    private final BrowserState state;
    private final Callbacks callbacks;
    private final String defaultUa;

    private boolean readerActive;
    private int pendingRestoreScrollY = -1;
    private int lastScrollY = 0;
    private String currentUrl = BrowserState.START_URL;
    private String currentTitle = "New Tab";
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
        boolean reader, playing, paused, described;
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

        host = new FrameLayout(activity);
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
        webView.setWebChromeClient(new GLChrome());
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
        if (webView.canGoBack()) webView.goBack();
    }

    public void goForward() {
        if (webView.canGoForward()) webView.goForward();
    }

    public void reload() {
        if (BrowserState.START_URL.equals(currentUrl)) {
            loadStartPage();
        } else {
            webView.reload();
        }
    }

    public void loadTab(BrowserState.Tab tab) {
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
            tab.cover = null;
        } else {
            Kept k = new Kept();
            k.view = webView;
            k.tab = tab;
            k.reader = readerActive;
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

    /** Writes down how the page is. Reader mode replaced the page, so there is nothing to note then. */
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
        readerActive = k.reader;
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
        readerActive = false;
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
        readerActive = false;
        currentUrl = resolved;

        stopRestore();
        if (BrowserState.START_URL.equals(resolved)) {
            loadStartPage();
        } else {
            webView.clearFocus();
            webView.loadUrl(resolved);
        }
        if (callbacks != null) {
            callbacks.onPageChanged(resolved, tab.title);
        }
    }

    public void loadStartPage() {
        currentUrl = BrowserState.START_URL;
        currentTitle = "New Tab";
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

    public void toggleReaderMode() {
        if (BrowserState.START_URL.equals(currentUrl)) return;
        if (readerActive) {
            readerActive = false;
            webView.reload();
            return;
        }
        readerActive = true;
        String js = "(function(){"
                + "var t=document.title||'Article';"
                + "var art=document.querySelector('article,main,#content,.mw-parser-output')||document.body;"
                + "var clone=art.cloneNode(true);"
                + "clone.querySelectorAll('script,style,nav,aside,footer,header,form,iframe').forEach(function(e){e.remove();});"
                + "document.head.innerHTML='<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><style>"
                + "body{background:#111114;color:#ECECF0;font-family:Georgia,serif;font-size:18px;line-height:1.68;padding:28px 20px 110px;max-width:680px;margin:0 auto;}"
                + "h1,h2,h3{font-family:system-ui,-apple-system,sans-serif;color:#FFFFFF;line-height:1.25;margin:22px 0 12px;}"
                + "a{color:#FF6B81;}img{max-width:100%;height:auto;border-radius:10px;}</style>';"
                + "document.body.innerHTML='<h1>'+t+'</h1>'+clone.innerHTML;"
                + "window.scrollTo(0,0);"
                + "})();";
        webView.evaluateJavascript(js, null);
        state.activeTab().pageBgColor = 0xFF111114;
        state.activeTab().pageIsLight = false;
        state.activeTab().pageBottomBgColor = 0xFF111114;
        state.activeTab().pageBottomIsLight = false;
        if (callbacks != null) callbacks.onThemeDetected(0xFF111114, false, 0xFF111114, false);
    }

    public void translateCurrentPage() {
        if (BrowserState.START_URL.equals(currentUrl) || currentUrl.contains("translate.google.com")) return;
        String target = "https://translate.google.com/translate?sl=auto&tl=en&u=" + Uri.encode(currentUrl);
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

    /** Picture for the tab switcher. When the tab is being left, a larger one is also kept to open it with. */
    public Bitmap captureThumbnail(boolean leaving) {
        int vw = webView.getWidth();
        int vh = webView.getHeight();
        if (vw <= 0 || vh <= 0 || cover != null) return null;
        BrowserState.Tab tab = shown;
        leaving = leaving && tab != null && !tab.incognito && !BrowserState.START_URL.equals(currentUrl);
        try {
            int tw = 240;
            int th = Math.max(320, Math.min(480, Math.round((float) vh * tw / vw)));
            if (!leaving) return draw(tw, th);
            Bitmap large = draw(vw / 2, vh / 2);
            Bitmap small = Bitmap.createScaledBitmap(large, tw, th, true);
            covered.remove(tab);
            covered.add(tab);
            if (covered.size() > COVERS_MOST) covered.remove().cover = null;
            images.execute(() -> {
                ByteArrayOutputStream out = new ByteArrayOutputStream(64 * 1024);
                large.compress(Bitmap.CompressFormat.JPEG, 80, out);
                large.recycle();
                tab.cover = out.toByteArray();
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
        host.removeCallbacks(flushBlocks);
        flushBlockedCount();
        host.removeCallbacks(keepTick);
        host.removeCallbacks(restoreTick);
        webView.removeCallbacks(scrollThemeProbeRunnable);
        closeKept(true);
        destroy(webView);
        images.shutdown();
    }

    private void handleDownload(String url, String ua, String contentDisposition, String mimeType, long contentLength) {
        String filename = URLUtil.guessFileName(url, contentDisposition, mimeType);
        state.addDownload(url, filename, "Queued");
        if (callbacks != null) callbacks.onDownloadStarted(url, filename, "Queued");
        try {
            DownloadManager.Request req = new DownloadManager.Request(Uri.parse(url));
            req.setMimeType(mimeType);
            req.setTitle(filename);
            req.setDescription("Downloading with GL-browser");
            req.setNotificationVisibility(DownloadManager.Request.VISIBILITY_VISIBLE_NOTIFY_COMPLETED);
            req.setDestinationInExternalPublicDir(Environment.DIRECTORY_DOWNLOADS, filename);
            DownloadManager dm = (DownloadManager) activity.getSystemService(Context.DOWNLOAD_SERVICE);
            if (dm != null) {
                dm.enqueue(req);
                Toast.makeText(activity, "Downloading " + filename, Toast.LENGTH_SHORT).show();
            }
        } catch (Exception e) {
            Toast.makeText(activity, "Saved download link: " + filename, Toast.LENGTH_SHORT).show();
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

    /**
     * The bottom bar floats over the page. Fixed and sticky controls that would sit under it are moved
     * up by the covered fraction of the view. Reports true for an app-like page that cannot scroll and
     * has other controls there, which only a shorter view can uncover. Called after every scroll, so it
     * leaves controls that are already in place alone: moving them again would replay their transitions.
     */
    public void liftBottomControls(float covered, Consumer<Boolean> needsSpace) {
        if (BrowserState.START_URL.equals(currentUrl)) return;
        String js = "(function(f){var W=innerWidth,H=innerHeight,N=Math.round(H*f),"
                + "old=[].slice.call(document.querySelectorAll('[data-gl-lift]'));"
                + "if(N>0&&N===window.__glLift&&old.length&&old.every(function(e){"
                + "return e.getClientRects().length&&e.style.transform.indexOf('translateY(-'+N+'px)')===0;}))return false;"
                + "window.__glLift=N;"
                + "old.forEach(function(e){"
                + "e.style.transform=e.getAttribute('data-gl-lift');e.removeAttribute('data-gl-lift');});"
                + "if(N<=0)return false;var lift=[],loose=false;"
                + "[0.08,0.3,0.5,0.7,0.92].forEach(function(x){[4,N/2,N-4].forEach(function(y){"
                + "var t=document.elementFromPoint(W*x,H-y),e=t;"
                + "while(e&&e!==document.body&&e!==document.documentElement){"
                + "var p=getComputedStyle(e).position;if(p==='fixed'||p==='sticky'){"
                + "if(e.getBoundingClientRect().height<H/2){if(lift.indexOf(e)<0)lift.push(e);return;}break;}"
                + "e=e.parentElement;}"
                + "if(t&&t.closest('a,button,input,textarea,select,[role=button],[contenteditable]'))loose=true;});});"
                + "lift.forEach(function(e){if(lift.some(function(o){return o!==e&&o.contains(e);}))return;"
                + "var c=getComputedStyle(e).transform;e.setAttribute('data-gl-lift',e.style.transform);"
                + "e.style.transform='translateY(-'+N+'px)'+(c==='none'?'':' '+c);});"
                + "var r=document.scrollingElement||document.documentElement;"
                + "return loose&&r.scrollHeight<=H+2;})(" + covered + ");";
        webView.evaluateJavascript(js, value -> needsSpace.accept("true".equals(value)));
    }

    private void injectCosmeticIfAllowed() {
        if (!state.blocking || state.adblockLevel <= 0 || BrowserState.START_URL.equals(currentUrl)) return;
        String css = GLCore.cosmeticCss();
        String js = "(()=>{if(document.getElementById('__gl_cosmetic'))return;"
                + "const s=document.createElement('style');s.id='__gl_cosmetic';"
                + "s.textContent=" + org.json.JSONObject.quote(css) + ";"
                + "(document.head||document.documentElement).appendChild(s);"
                + (state.adblockLevel == 2 ? AdScripts.PLAY_LISTENER : "") + "})();";
        webView.evaluateJavascript(js, null);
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
                return false;
            }
            if (request.hasGesture()) openExternal(url);
            return true;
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
                    else Toast.makeText(activity, "No app can open this link", Toast.LENGTH_SHORT).show();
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
            if (state.adblockLevel == 2 && "GET".equals(request.getMethod()) && AdScripts.player(uri)) {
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
        public void onPageFinished(WebView view, String url) {
            if (view != webView || "about:blank".equals(url)) return;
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

    private final class GLChrome extends WebChromeClient {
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
