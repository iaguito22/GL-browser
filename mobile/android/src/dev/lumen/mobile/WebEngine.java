package dev.lumen.mobile;

import android.annotation.SuppressLint;
import android.app.Activity;
import android.app.DownloadManager;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.net.Uri;
import android.os.Environment;
import android.print.PrintAttributes;
import android.print.PrintDocumentAdapter;
import android.print.PrintManager;
import android.util.Log;
import android.view.View;
import android.webkit.CookieManager;
import android.webkit.URLUtil;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceRequest;
import android.webkit.WebResourceResponse;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.Toast;

import java.io.ByteArrayInputStream;

/**
 * Single-WebView Pool Engine for extreme minimal RAM usage:
 * - Always reuses EXACTLY 1 live WebView instance across all tabs & Spaces
 * - Real ad & tracker interception backed by BloodCore.shouldBlock(...)
 * - Automatic theme-color & body luminance detection for dark/light frosted floating bar
 * - Night Shade CSS filter (preserves images/videos!), Reader Mode extractor, Desktop UA, zoom
 * - Scroll tracking & exact scrollY restoration across tab switch & hibernation
 * - Low-RAM RGB_565 (~240x420) thumbnail capture for Tab Switcher & stacked mini cards
 */
public final class WebEngine {
    public interface Callbacks {
        void onPageChanged(String url, String title);
        void onProgressChanged(int progress);
        void onThemeDetected(boolean isLight);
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

    private static final WebResourceResponse EMPTY_BLOCK = new WebResourceResponse(
            "text/plain", "utf-8", new ByteArrayInputStream(new byte[0]));

    private final Activity activity;
    private final WebView webView;
    private final BrowserState state;
    private final Callbacks callbacks;
    private final String defaultUa;

    private boolean readerActive;
    private int pendingRestoreScrollY = -1;
    private int lastScrollY = 0;
    private boolean pageHibernatedForBackground;
    private String currentUrl = BrowserState.START_URL;
    private String currentTitle = "New Tab";

    @SuppressLint({"SetJavaScriptEnabled", "AddJavascriptInterface"})
    public WebEngine(Activity activity, BrowserState state, Callbacks callbacks) {
        this.activity = activity;
        this.state = state;
        this.callbacks = callbacks;

        webView = new WebView(activity);
        webView.setBackgroundColor(0xFF09090B);
        webView.setOverScrollMode(View.OVER_SCROLL_NEVER);
        webView.setVerticalScrollBarEnabled(false);
        webView.setHorizontalScrollBarEnabled(false);
        webView.setDefaultFocusHighlightEnabled(false);
        if (android.os.Build.VERSION.SDK_INT >= 29) {
            webView.setForceDarkAllowed(false);
        }

        WebSettings ws = webView.getSettings();
        defaultUa = ws.getUserAgentString();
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

        CookieManager.getInstance().setAcceptCookie(true);
        CookieManager.getInstance().setAcceptThirdPartyCookies(webView, false);

        webView.setOnScrollChangeListener((v, scrollX, scrollY, oldScrollX, oldScrollY) -> {
            int dy = scrollY - oldScrollY;
            lastScrollY = scrollY;
            state.activeTab().scrollY = scrollY;
            if (callbacks != null) callbacks.onScrollDelta(scrollY, dy);
        });

        webView.setFindListener((activeOrdinal, numberOfMatches, isDoneCounting) -> {
            if (callbacks != null) callbacks.onFindMatches(activeOrdinal, numberOfMatches);
        });

        webView.setDownloadListener(this::handleDownload);
        webView.setWebViewClient(new LumenClient());
        webView.setWebChromeClient(new LumenChrome());
    }

    public WebView getView() {
        return webView;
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
        readerActive = false;
        pageHibernatedForBackground = false;
        applyTabSettings(tab);
        pendingRestoreScrollY = Math.max(0, tab.scrollY);
        currentUrl = tab.url == null || tab.url.isEmpty() ? BrowserState.START_URL : tab.url;
        currentTitle = tab.title == null ? "" : tab.title;

        if (BrowserState.START_URL.equals(currentUrl)) {
            loadStartPage();
        } else {
            webView.clearFocus();
            webView.loadUrl(currentUrl);
        }
        if (callbacks != null) {
            callbacks.onPageChanged(currentUrl, currentTitle);
        }
    }

    public void loadUrl(String url) {
        String resolved = BloodCore.resolveUrl(url);
        BrowserState.Tab tab = state.activeTab();
        tab.url = resolved;
        tab.hibernated = false;
        tab.scrollY = 0;
        pendingRestoreScrollY = 0;
        readerActive = false;
        currentUrl = resolved;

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
        webView.setBackgroundColor(0xFF09090B);
        String html = StartPageHtml.render(state);
        webView.loadDataWithBaseURL(BrowserState.START_URL, html, "text/html", "UTF-8", BrowserState.START_URL);
        if (callbacks != null) {
            callbacks.onThemeDetected(false);
            callbacks.onPageChanged(currentUrl, currentTitle);
        }
    }

    public void applyTabSettings(BrowserState.Tab tab) {
        WebSettings ws = webView.getSettings();
        ws.setJavaScriptEnabled(state.javascriptEnabled);
        ws.setTextZoom(Math.max(50, Math.min(200, tab.zoomPct)));
        ws.setUserAgentString(tab.desktopSite ? DESKTOP_UA : defaultUa);
        ws.setUseWideViewPort(true);
        ws.setLoadWithOverviewMode(true);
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
        if (callbacks != null) callbacks.onThemeDetected(false);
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
        String jobName = "Lumen - " + (currentTitle.isEmpty() ? BloodCore.displayHost(currentUrl) : currentTitle);
        PrintDocumentAdapter adapter = webView.createPrintDocumentAdapter(jobName);
        pm.print(jobName, adapter, new PrintAttributes.Builder().build());
    }

    public void clearCacheAndCookies() {
        webView.clearCache(true);
        webView.clearHistory();
        CookieManager.getInstance().removeAllCookies(null);
        CookieManager.getInstance().flush();
    }

    /**
     * Captures a compact RGB_565 thumbnail (~240x420) for the active tab.
     * Uses minimal memory (~200 KB per thumbnail vs ~10 MB ARGB_8888 full screen!).
     */
    public Bitmap captureThumbnail() {
        int vw = webView.getWidth();
        int vh = webView.getHeight();
        if (vw <= 0 || vh <= 0) return null;
        try {
            int tw = 240;
            int th = Math.max(320, Math.min(480, Math.round((float) vh * tw / vw)));
            Bitmap bmp = Bitmap.createBitmap(tw, th, Bitmap.Config.RGB_565);
            Canvas c = new Canvas(bmp);
            float sx = (float) tw / vw;
            float sy = (float) th / vh;
            c.scale(sx, sy);
            webView.draw(c);
            return bmp;
        } catch (Throwable t) {
            Log.w(TAG, "Thumbnail capture skipped: " + t.getMessage());
            return null;
        }
    }

    public void hibernateForBackground() {
        BrowserState.Tab tab = state.activeTab();
        tab.scrollY = lastScrollY;
        Bitmap snap = captureThumbnail();
        if (snap != null) {
            if (tab.thumbnail != null && !tab.thumbnail.isRecycled()) tab.thumbnail.recycle();
            tab.thumbnail = snap;
        }
        pageHibernatedForBackground = true;
        webView.stopLoading();
        webView.loadUrl("about:blank");
        webView.clearCache(false);
        webView.onPause();
    }

    public void resumeFromBackground() {
        webView.onResume();
        if (pageHibernatedForBackground) {
            pageHibernatedForBackground = false;
            loadTab(state.activeTab());
        }
    }

    public void onPause() {
        webView.onPause();
    }

    public void onResume() {
        webView.onResume();
    }

    public void destroy() {
        webView.stopLoading();
        webView.destroy();
    }

    private void handleDownload(String url, String ua, String contentDisposition, String mimeType, long contentLength) {
        String filename = URLUtil.guessFileName(url, contentDisposition, mimeType);
        state.addDownload(url, filename, "Queued");
        if (callbacks != null) callbacks.onDownloadStarted(url, filename, "Queued");
        try {
            DownloadManager.Request req = new DownloadManager.Request(Uri.parse(url));
            req.setMimeType(mimeType);
            req.setTitle(filename);
            req.setDescription("Downloading with Lumen");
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

    private void probePageTheme() {
        if (BrowserState.START_URL.equals(currentUrl)) {
            if (callbacks != null) callbacks.onThemeDetected(false);
            return;
        }
        String js = "(function(){"
                + "var m=document.querySelector('meta[name=\"theme-color\"]');"
                + "var tc=m?m.getAttribute('content'):'';"
                + "var bg=getComputedStyle(document.body).backgroundColor||'';"
                + "var hbg=getComputedStyle(document.documentElement).backgroundColor||'';"
                + "return tc+'|'+bg+'|'+hbg;"
                + "})();";
        webView.evaluateJavascript(js, value -> {
            if (value == null || value.equals("null")) return;
            String clean = value.replace("\"", "");
            String[] parts = clean.split("\\|", -1);
            int fallback = 0xFFFFFFFF;
            int chosen = fallback;
            // Prefer body/html background if opaque, else theme-color
            if (parts.length >= 2) {
                int bodyCol = ThemePalette.parseCssColor(parts[1], -1);
                if (bodyCol != -1) chosen = bodyCol;
                else if (parts.length >= 3) {
                    int htmlCol = ThemePalette.parseCssColor(parts[2], -1);
                    if (htmlCol != -1) chosen = htmlCol;
                }
            }
            if (parts.length >= 1 && !parts[0].isEmpty()) {
                int tc = ThemePalette.parseCssColor(parts[0], -1);
                if (tc != -1) chosen = tc;
            }
            boolean isLight = ThemePalette.luminance(chosen) > 0.45;
            if (state.activeTab().nightShade || state.nightShadeGlobal) isLight = false;
            state.activeTab().pageIsLight = isLight;
            webView.setBackgroundColor(isLight ? Color.WHITE : 0xFF09090B);
            if (callbacks != null) callbacks.onThemeDetected(isLight);
        });
    }

    private void injectCosmeticIfAllowed() {
        if (!state.blocking || state.adblockLevel <= 0 || BrowserState.START_URL.equals(currentUrl)) return;
        String css = BloodCore.cosmeticCss();
        int brace = css.indexOf('{');
        if (brace <= 0) return;
        String selectors = css.substring(0, brace).replace("\\", "\\\\").replace("'", "\\'");
        String escaped = css.replace("\\", "\\\\").replace("'", "\\'");
        String js = "(function(){if(document.getElementById('__lumen_cosmetic'))return;"
                + "if(!document.querySelector('" + selectors + "'))return;"
                + "var s=document.createElement('style');s.id='__lumen_cosmetic';"
                + "s.textContent='" + escaped + "';document.head.appendChild(s);})();";
        webView.evaluateJavascript(js, null);
    }

    private void injectNightShade(boolean enable) {
        if (BrowserState.START_URL.equals(currentUrl)) return;
        String js = enable
                ? "(function(){var s=document.getElementById('__lumen_night');"
                  + "if(!s){s=document.createElement('style');s.id='__lumen_night';"
                  + "s.textContent='html{filter:invert(0.92) hue-rotate(180deg)!important;background:#0d0d10!important;}"
                  + "img,video,picture,canvas,svg{filter:invert(1) hue-rotate(180deg)!important;}';"
                  + "document.head.appendChild(s);}})();"
                : "(function(){var s=document.getElementById('__lumen_night');if(s)s.remove();})();";
        webView.evaluateJavascript(js, null);
        probePageTheme();
    }

    private final class LumenClient extends WebViewClient {
        @Override
        public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
            String url = request.getUrl().toString();
            if ("lumen://omnibox".equals(url)) {
                if (callbacks != null) callbacks.onOpenOmnibox();
                return true;
            }
            if ("lumen://home".equals(url)) {
                loadStartPage();
                return true;
            }
            if (url.startsWith("http://") || url.startsWith("https://")) {
                return false;
            }
            return true;
        }

        @Override
        public WebResourceResponse shouldInterceptRequest(WebView view, WebResourceRequest request) {
            if (!state.blocking) return null;
            String url = request.getUrl().toString();
            if (url.startsWith("data:") || url.startsWith("about:") || url.startsWith("lumen://")) {
                return null;
            }
            boolean isMain = request.isForMainFrame();
            if (BloodCore.shouldBlock(url, isMain)) {
                state.blockedTotal++;
                int total = Math.max(state.blockedTotal, BloodCore.nativeBlockedCountOr(state.blockedTotal));
                state.blockedTotal = total;
                activity.runOnUiThread(() -> {
                    if (callbacks != null) callbacks.onBlockedRequest(total);
                });
                return EMPTY_BLOCK;
            }
            return null;
        }

        @Override
        public void onPageStarted(WebView view, String url, Bitmap favicon) {
            if ("about:blank".equals(url)) return;
            currentUrl = url;
            BrowserState.Tab tab = state.activeTab();
            tab.url = url;
            if (callbacks != null) {
                callbacks.onProgressChanged(100);
                callbacks.onPageChanged(url, currentTitle);
            }
            view.clearFocus();
            view.evaluateJavascript("if(document.activeElement&&document.activeElement.tagName!=='INPUT'&&document.activeElement.tagName!=='TEXTAREA')document.activeElement.blur();", null);
        }

        @Override
        public void onPageCommitVisible(WebView view, String url) {
            if ("about:blank".equals(url)) return;
            probePageTheme();
            if (state.activeTab().nightShade || state.nightShadeGlobal) {
                injectNightShade(true);
            }
            if (pendingRestoreScrollY > 0) {
                final int y = pendingRestoreScrollY;
                view.postDelayed(() -> view.scrollTo(0, y), 60);
            }
        }

        @Override
        public void onPageFinished(WebView view, String url) {
            if ("about:blank".equals(url)) return;
            currentUrl = url;
            String t = view.getTitle();
            if (t != null && !t.isEmpty()) currentTitle = t;
            BrowserState.Tab tab = state.activeTab();
            tab.url = url;
            if (!currentTitle.isEmpty()) tab.title = currentTitle;

            state.rememberHistory(url, currentTitle);
            probePageTheme();
            injectCosmeticIfAllowed();
            if (state.activeTab().nightShade || state.nightShadeGlobal) {
                injectNightShade(true);
            }
            if (pendingRestoreScrollY > 0) {
                final int y = pendingRestoreScrollY;
                pendingRestoreScrollY = -1;
                view.postDelayed(() -> view.scrollTo(0, y), 100);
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

    private final class LumenChrome extends WebChromeClient {
        @Override
        public void onProgressChanged(WebView view, int newProgress) {
            if (callbacks != null) callbacks.onProgressChanged(newProgress);
        }

        @Override
        public void onReceivedTitle(WebView view, String title) {
            if (title != null && !title.isEmpty() && !"about:blank".equals(title)) {
                currentTitle = title;
                state.activeTab().title = title;
                if (callbacks != null) callbacks.onPageChanged(currentUrl, currentTitle);
            }
        }

        @Override
        public void onReceivedIcon(WebView view, Bitmap icon) {
            if (icon == null) return;
            String host = BloodCore.displayHost(currentUrl);
            state.putCachedFavicon(host, icon);
            state.activeTab().favicon = icon;
            if (callbacks != null) callbacks.onFavicon(host, icon);
        }
    }
}
