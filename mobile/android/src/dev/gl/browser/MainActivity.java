package dev.gl.browser;

import android.app.Activity;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.res.Configuration;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.SystemClock;
import android.util.AtomicFile;
import android.view.Gravity;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.Toast;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;

/**
 * Main activity for GL-browser Mobile backed by the native Blood core.
 */
public final class MainActivity extends Activity {
    private static final int REQ_EXPORT_SYNC = 1001;
    private static final int REQ_IMPORT_SYNC = 1002;
    private static final String PREFS_NAME = "gl_prefs";
    private static final String KEY_NTP_HISTORY = "ntp_show_history";
    private static final String KEY_NTP_FAVORITES = "ntp_show_favorites";
    private static final String KEY_AVOID_BOTTOM_OVERLAP = "avoid_bottom_overlap";

    private FrameLayout root;
    private View statusBarFill;
    private View navBarFill;
    private View bottomScrim;
    private GradientDrawable scrimGradient;
    private int scrimRgb;
    private BrowserState state;
    private WebEngine engine;
    private FloatingBottomBar bottomBar;
    private MenuSheetView menuSheet;
    private TabSwitcherView tabSwitcher;
    private OmniboxSheetView omniboxSheet;
    private ModalListSheetView modalSheet;
    private FindBarView findBar;

    private int scrollAccum;
    private int sysTopInset;
    private int sysBottomInset;
    private int imeBottomInset;
    private long ignoreScrollUntilMs;
    private boolean barHiddenForIme;
    private final Runnable expandWebViewRunnable = () -> applyWebViewBottomLayout(true);

    // Smooth status-bar & nav-bar RGB crossfade state (independent top & bottom edges)
    private SpringPhysics.SpringRunner chromeColorSpring;
    private int fromTopChromeRgb = ThemePalette.DARK_BG;
    private int toTopChromeRgb = ThemePalette.DARK_BG;
    private int curTopChromeRgb = ThemePalette.DARK_BG;
    private int fromBottomChromeRgb = ThemePalette.DARK_BG;
    private int toBottomChromeRgb = ThemePalette.DARK_BG;
    private int curBottomChromeRgb = ThemePalette.DARK_BG;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        boolean firstRun = savedInstanceState == null && !stateFile().getBaseFile().exists();
        GLCore.ensureLoaded();
        state = loadState();
        GLCore.setAdblockLevel(state.blocking ? state.adblockLevel : 0);

        SharedPreferences prefs = getSharedPreferences(PREFS_NAME, MODE_PRIVATE);
        state.showHistoryOnNewTab = prefs.getBoolean(KEY_NTP_HISTORY, true);
        state.showFavoritesOnNewTab = prefs.getBoolean(KEY_NTP_FAVORITES, false);
        state.avoidBottomOverlap = prefs.getBoolean(KEY_AVOID_BOTTOM_OVERLAP, true);

        setupEdgeToEdge();

        root = new FrameLayout(this);
        root.setClipChildren(false); // the bar's shadows reach below its own bounds, over the page
        root.setBackgroundColor(ThemePalette.DARK_BG);
        setContentView(root);

        // 1. Full-bleed single WebView
        engine = new WebEngine(this, state, new WebCallbacks());
        root.addView(engine.getView(), new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        // 1a. Dedicated top inset backing view for exact seamless webpage RGB continuity
        statusBarFill = new View(this);
        statusBarFill.setBackgroundColor(ThemePalette.DARK_BG);
        statusBarFill.setClickable(false);
        statusBarFill.setFocusable(false);
        root.addView(statusBarFill, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, 0, Gravity.TOP));

        // 1a'. Dedicated bottom inset backing view behind Android gesture handle & docked bottom bar
        navBarFill = new View(this);
        navBarFill.setBackgroundColor(ThemePalette.DARK_BG);
        navBarFill.setClickable(false);
        navBarFill.setFocusable(false);
        root.addView(navBarFill, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, 0, Gravity.BOTTOM));

        // 1b. Subtle adaptive bottom edge scrim (only used in optional Floating Overlay mode)
        bottomScrim = new View(this);
        bottomScrim.setClickable(false);
        bottomScrim.setFocusable(false);
        FrameLayout.LayoutParams scrimLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, ThemePalette.dp(this, 108), Gravity.BOTTOM);
        root.addView(bottomScrim, scrimLp);
        updateBottomScrim(ThemePalette.DARK_BG);

        // 2. Borderless adaptive floating bottom bar
        bottomBar = new FloatingBottomBar(this);
        bottomBar.setListener(new BarListener());
        FrameLayout.LayoutParams barLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.BOTTOM);
        root.addView(bottomBar, barLp);
        bottomBar.addOnLayoutChangeListener((v, left, top, right, bottom, oldLeft, oldTop, oldRight, oldBottom) -> {
            if ((bottom - top) != (oldBottom - oldTop)) {
                applyWebViewBottomLayout(false);
            }
        });

        // Smooth crossfade spring driving top & bottom seamless system chrome
        chromeColorSpring = new SpringPhysics.SpringRunner(1f, SpringPhysics.STIFFNESS_GENTLE, SpringPhysics.DAMPING_GENTLE);
        chromeColorSpring.setUpdateListener(t -> {
            float c = Math.max(0f, Math.min(1f, t));
            curTopChromeRgb = ThemePalette.lerpColor(fromTopChromeRgb, toTopChromeRgb, c);
            curBottomChromeRgb = ThemePalette.lerpColor(fromBottomChromeRgb, toBottomChromeRgb, c);
            applyChromeRgbImmediate(curTopChromeRgb, curBottomChromeRgb);
        });

        root.setOnApplyWindowInsetsListener((v, insets) -> {
            int top;
            int bottom;
            int imeBottom = 0;
            if (Build.VERSION.SDK_INT >= 30) {
                android.graphics.Insets sys = insets.getInsets(WindowInsets.Type.systemBars());
                android.graphics.Insets ime = insets.getInsets(WindowInsets.Type.ime());
                top = sys.top;
                bottom = sys.bottom;
                imeBottom = ime.bottom;
            } else {
                top = getDeprecatedTopInset(insets);
                bottom = getDeprecatedBottomInset(insets);
            }

            sysTopInset = top;
            sysBottomInset = bottom;
            imeBottomInset = imeBottom;

            // Size top inset backing view cleanly behind status bar icons
            FrameLayout.LayoutParams sLp = (FrameLayout.LayoutParams) statusBarFill.getLayoutParams();
            if (sLp.height != top) {
                sLp.height = top;
                statusBarFill.setLayoutParams(sLp);
            }

            // Keep WebView cleanly below status bar so sampled top-edge RGB flows seamlessly upward
            FrameLayout.LayoutParams wLp = (FrameLayout.LayoutParams) engine.getView().getLayoutParams();
            if (wLp.topMargin != top) {
                wLp.topMargin = top;
                engine.getView().setLayoutParams(wLp);
            }

            // Float bottom bar cleanly above gesture handle
            FrameLayout.LayoutParams bLp = (FrameLayout.LayoutParams) bottomBar.getLayoutParams();
            int targetBarBottomMargin = getBarBottomMarginPx();
            if (bLp.bottomMargin != targetBarBottomMargin) {
                bLp.bottomMargin = targetBarBottomMargin;
                bottomBar.setLayoutParams(bLp);
            }

            boolean keyboardOpen = pageKeyboardOpen();
            if (keyboardOpen) {
                if (!barHiddenForIme && !bottomBar.isBarHidden()) {
                    barHiddenForIme = true;
                    bottomBar.setHidden(true);
                }
            } else if (barHiddenForIme) {
                barHiddenForIme = false;
                bottomBar.setHidden(false);
            }

            applyWebViewBottomLayout(false);

            if (menuSheet != null) menuSheet.applyInsets(top, bottom);
            if (tabSwitcher != null) tabSwitcher.applyInsets(top, bottom);
            if (omniboxSheet != null) omniboxSheet.applyInsets(top, Math.max(bottom, imeBottom));
            return insets;
        });

        // A recreated or recents-relaunched activity redelivers the old link; the tab for it was saved.
        boolean replayed = savedInstanceState != null
                || (getIntent().getFlags() & Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY) != 0;
        String startUrl = replayed ? null : extractIntentUrl(getIntent());
        if (startUrl != null) {
            BrowserState.Tab tab = state.activeTab();
            if (!BrowserState.START_URL.equals(tab.url)) tab = state.addTab(null, null, true);
            tab.url = startUrl;
            tab.title = GLCore.displayHost(startUrl);
        }
        engine.loadTab(state.activeTab());
        syncChrome();
        restoreThumbnails();
        crossfadeSystemChrome(ThemePalette.DARK_BG, false);
        if (firstRun && !prefs.getBoolean("intro_seen", false)) {
            prefs.edit().putBoolean("intro_seen", true).apply();
            if (startUrl == null && android.animation.ValueAnimator.areAnimatorsEnabled()) {
                LogoIntro.show(root);
            }
        }
    }

    private boolean pageKeyboardOpen() {
        return imeBottomInset > ThemePalette.dp(this, 120) && !omniboxSheetOpen() && !modalSheetOpen();
    }

    private boolean menuSheetOpen() {
        return menuSheet != null && menuSheet.isOpen();
    }

    private MenuSheetView menuSheet() {
        if (menuSheet != null) return menuSheet;
        menuSheet = new MenuSheetView(this);
        menuSheet.setListener(new MenuListener());
        root.addView(menuSheet);
        menuSheet.applyInsets(sysTopInset, sysBottomInset);
        return menuSheet;
    }

    private boolean tabSwitcherOpen() {
        return tabSwitcher != null && tabSwitcher.isOpen();
    }

    private TabSwitcherView tabSwitcher() {
        if (tabSwitcher != null) return tabSwitcher;
        tabSwitcher = new TabSwitcherView(this);
        tabSwitcher.setListener(new SwitcherListener());
        root.addView(tabSwitcher);
        tabSwitcher.applyInsets(sysTopInset, sysBottomInset);
        return tabSwitcher;
    }

    private boolean omniboxSheetOpen() {
        return omniboxSheet != null && omniboxSheet.isOpen();
    }

    private OmniboxSheetView omniboxSheet() {
        if (omniboxSheet != null) return omniboxSheet;
        omniboxSheet = new OmniboxSheetView(this);
        omniboxSheet.setListener(new OmniboxListener());
        root.addView(omniboxSheet);
        omniboxSheet.applyInsets(sysTopInset, Math.max(sysBottomInset, imeBottomInset));
        return omniboxSheet;
    }

    private boolean modalSheetOpen() {
        return modalSheet != null && modalSheet.isOpen();
    }

    private ModalListSheetView modalSheet() {
        if (modalSheet != null) return modalSheet;
        modalSheet = new ModalListSheetView(this);
        root.addView(modalSheet);
        return modalSheet;
    }

    private FindBarView findBar() {
        if (findBar != null) return findBar;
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
        findLp.bottomMargin = getBarClearancePx() + ThemePalette.dp(this, 10);
        root.addView(findBar, findLp);
        return findBar;
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        String url = extractIntentUrl(intent);
        if (url != null) {
            openUrlInCurrentOrNewTab(url, false);
        }
    }

    private AtomicFile stateFile() {
        return new AtomicFile(new File(getFilesDir(), "state.json"));
    }

    private BrowserState loadState() {
        try {
            BrowserState saved = BrowserState.fromJson(new String(stateFile().readFully(), StandardCharsets.UTF_8));
            if (saved != null) return saved;
        } catch (IOException ignored) {
            // First run.
        }
        return BrowserState.fresh();
    }

    private void saveState() {
        String json = state.toJson();
        if (json == null) return;
        AtomicFile file = stateFile();
        FileOutputStream out = null;
        try {
            out = file.startWrite();
            out.write(json.getBytes(StandardCharsets.UTF_8));
            file.finishWrite(out);
        } catch (IOException e) {
            if (out != null) file.failWrite(out);
        }
    }

    // onPause is the last callback guaranteed before the app is swiped away or killed.
    @Override
    protected void onPause() {
        super.onPause();
        if (!tabSwitcherOpen()) snapshotCurrentTab(false);
        saveState();
    }

    @Override
    protected void onStop() {
        super.onStop();
        engine.onStop();
    }

    @Override
    protected void onStart() {
        super.onStart();
        engine.onStart();
    }

    @Override
    public void onTrimMemory(int level) {
        super.onTrimMemory(level);
        if (level != TRIM_MEMORY_UI_HIDDEN && level >= TRIM_MEMORY_RUNNING_LOW) engine.closeKept(level >= TRIM_MEMORY_BACKGROUND);
    }

    private void launchExportSync() {
        Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("application/json");
        intent.putExtra(Intent.EXTRA_TITLE, "gl-sync.json");
        try {
            startActivityForResult(intent, REQ_EXPORT_SYNC);
        } catch (Exception e) {
            String json = state.exportSyncBundleJson();
            if (json == null) {
                Toast.makeText(this, "No se pudo exportar", Toast.LENGTH_SHORT).show();
                return;
            }
            try (FileOutputStream fos = new FileOutputStream(new File(getFilesDir(), "gl-sync.json"))) {
                fos.write(json.getBytes(StandardCharsets.UTF_8));
                Toast.makeText(this, "gl-sync.json guardado en la aplicaciÃƒÂ³n", Toast.LENGTH_SHORT).show();
            } catch (Exception io) {
                Toast.makeText(this, "Error al exportar Ã‚Â· " + io.getMessage(), Toast.LENGTH_SHORT).show();
            }
        }
    }

    private void launchImportSync() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        try {
            startActivityForResult(intent, REQ_IMPORT_SYNC);
        } catch (Exception e) {
            File f = new File(getFilesDir(), "gl-sync.json");
            if (!f.exists()) {
                Toast.makeText(this, "No se ha encontrado gl-sync.json", Toast.LENGTH_SHORT).show();
                return;
            }
            try (FileInputStream fis = new FileInputStream(f)) {
                applyImportedSync(readAllUtf8(fis));
            } catch (Exception io) {
                Toast.makeText(this, "Error al importar Ã‚Â· " + io.getMessage(), Toast.LENGTH_SHORT).show();
            }
        }
    }

    private void pullLanSync(String rawUrl) {
        String urlStr = rawUrl.trim();
        if (!urlStr.startsWith("http://") && !urlStr.startsWith("https://")) {
            urlStr = "http://" + urlStr;
        }
        final String target = urlStr;
        Toast.makeText(this, "Importando datosÃ¢â‚¬Â¦", Toast.LENGTH_SHORT).show();
        new Thread(() -> {
            HttpURLConnection conn = null;
            try {
                conn = (HttpURLConnection) new URL(target).openConnection();
                conn.setRequestMethod("GET");
                conn.setConnectTimeout(5000);
                conn.setReadTimeout(5000);
                int code = conn.getResponseCode();
                if (code != 200) {
                    runOnUiThread(() -> Toast.makeText(MainActivity.this, "SincronizaciÃƒÂ³n local Ã‚Â· HTTP " + code, Toast.LENGTH_SHORT).show());
                    return;
                }
                String json = readAllUtf8(conn.getInputStream());
                runOnUiThread(() -> applyImportedSync(json));
            } catch (Exception e) {
                runOnUiThread(() -> Toast.makeText(MainActivity.this, "Error de sincronizaciÃƒÂ³n Ã‚Â· " + e.getMessage(), Toast.LENGTH_SHORT).show());
            } finally {
                if (conn != null) conn.disconnect();
            }
        }, "gl-lan-sync").start();
    }

    private void applyImportedSync(String json) {
        if (state.importSyncBundleJson(json)) {
            engine.loadTab(state.activeTab());
            syncChrome();
            Toast.makeText(this, "SincronizaciÃƒÂ³n completada Ã‚Â· " + state.spaces.size() + " espacios y " + state.totalTabs() + " pestaÃƒÂ±as", Toast.LENGTH_SHORT).show();
        } else {
            Toast.makeText(this, "Archivo de sincronizaciÃƒÂ³n no vÃƒÂ¡lido (versiÃƒÂ³n 1 o 2)", Toast.LENGTH_SHORT).show();
        }
    }

    private static String readAllUtf8(InputStream in) throws Exception {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        byte[] buf = new byte[4096];
        int n;
        while ((n = in.read(buf)) >= 0) {
            if (out.size() + n > 4 * 1024 * 1024) break;
            out.write(buf, 0, n);
        }
        return out.toString("UTF-8");
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (resultCode != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        if (requestCode == REQ_EXPORT_SYNC) {
            String json = state.exportSyncBundleJson();
            if (json == null) {
                Toast.makeText(this, "No se pudo exportar", Toast.LENGTH_SHORT).show();
                return;
            }
            try (OutputStream os = getContentResolver().openOutputStream(uri)) {
                if (os != null) os.write(json.getBytes(StandardCharsets.UTF_8));
                Toast.makeText(this, "Datos exportados", Toast.LENGTH_SHORT).show();
            } catch (Exception e) {
                Toast.makeText(this, "Error al exportar Ã‚Â· " + e.getMessage(), Toast.LENGTH_SHORT).show();
            }
        } else if (requestCode == REQ_IMPORT_SYNC) {
            try (InputStream is = getContentResolver().openInputStream(uri)) {
                if (is != null) applyImportedSync(readAllUtf8(is));
            } catch (Exception e) {
                Toast.makeText(this, "Error al importar Ã‚Â· " + e.getMessage(), Toast.LENGTH_SHORT).show();
            }
        }
    }

    @Override
    protected void onDestroy() {
        if (root != null) root.removeCallbacks(expandWebViewRunnable);
        if (engine != null) engine.destroy();
        super.onDestroy();
    }

    @Override
    @SuppressWarnings("deprecation")
    public void onBackPressed() {
        if (modalSheetOpen()) { modalSheet.hide(); return; }
        if (omniboxSheetOpen()) { omniboxSheet.hide(); return; }
        if (tabSwitcherOpen()) {
            tabSwitcher.hide();
            crossfadeSystemChrome(state.activeTab().pageBgColor, state.activeTab().pageBottomBgColor, true);
            return;
        }
        if (menuSheetOpen()) { menuSheet.hide(); return; }
        if (findBar != null && findBar.getVisibility() == View.VISIBLE) { findBar.hide(); engine.clearFind(); return; }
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
            return GLCore.resolveUrl(extra);
        }
        return null;
    }

    /** A short screen cannot spare the status bar: it is hidden in landscape, a swipe brings it back. */
    @SuppressWarnings("deprecation")
    private void fitStatusBar() {
        boolean landscape = getResources().getConfiguration().orientation
                == Configuration.ORIENTATION_LANDSCAPE;
        if (Build.VERSION.SDK_INT >= 30) {
            WindowInsetsController ctrl = getWindow().getInsetsController();
            if (ctrl == null) return;
            ctrl.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            if (landscape) ctrl.hide(WindowInsets.Type.statusBars());
            else ctrl.show(WindowInsets.Type.statusBars());
        } else if (landscape) {
            getWindow().addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
        } else {
            getWindow().clearFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
        }
    }

    @Override
    public void onConfigurationChanged(Configuration config) {
        super.onConfigurationChanged(config);
        fitStatusBar();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) fitStatusBar();
    }

    @SuppressWarnings("deprecation")
    private void setupEdgeToEdge() {
        Window w = getWindow();
        w.setStatusBarColor(ThemePalette.DARK_BG);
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

    private int getBarBottomMarginPx() {
        return Math.max(ThemePalette.dp(this, 2), sysBottomInset - ThemePalette.dp(this, 6));
    }

    private int getBarClearancePx() {
        return getBarBottomMarginPx() + bottomBar.getDesiredHeightPx();
    }

    // Reserve the visible bar in the actual viewport. This also covers nested frames,
    // pages with JavaScript off and controls inserted after load, without modifying CSS.
    private boolean reserveBarSpace() {
        return state.avoidBottomOverlap && !bottomBar.isBarHidden();
    }

    private void applyWebViewBottomLayout(boolean isDeferredExpand) {
        if (root == null || engine == null || bottomBar == null || navBarFill == null) return;
        if (!isDeferredExpand) {
            root.removeCallbacks(expandWebViewRunnable);
        }

        boolean keyboardOpen = pageKeyboardOpen();
        int targetWebBottom;
        int targetNavFillHeight;

        if (keyboardOpen) {
            targetWebBottom = imeBottomInset;
            targetNavFillHeight = sysBottomInset;
        } else {
            targetWebBottom = reserveBarSpace() ? getBarClearancePx() : sysBottomInset;
            targetNavFillHeight = targetWebBottom;
        }

        FrameLayout.LayoutParams wLp = (FrameLayout.LayoutParams) engine.getView().getLayoutParams();
        if (wLp.bottomMargin != targetWebBottom) {
            wLp.bottomMargin = targetWebBottom;
            engine.getView().setLayoutParams(wLp);
            ignoreScrollUntilMs = SystemClock.uptimeMillis() + 360L;
        }

        FrameLayout.LayoutParams nLp = (FrameLayout.LayoutParams) navBarFill.getLayoutParams();
        if (nLp.height != targetNavFillHeight) {
            nLp.height = targetNavFillHeight;
            navBarFill.setLayoutParams(nLp);
        }

        if (findBar != null) {
            FrameLayout.LayoutParams fLp = (FrameLayout.LayoutParams) findBar.getLayoutParams();
            int targetFindBottom = keyboardOpen
                    ? imeBottomInset + ThemePalette.dp(this, 12)
                    : getBarClearancePx() + ThemePalette.dp(this, 10);
            if (fLp.bottomMargin != targetFindBottom) {
                fLp.bottomMargin = targetFindBottom;
                findBar.setLayoutParams(fLp);
            }
        }

        if (bottomScrim != null) {
            float targetScrimAlpha = (state.avoidBottomOverlap || bottomBar.isBarHidden() || keyboardOpen) ? 0f : 1f;
            bottomScrim.animate().cancel();
            bottomScrim.setAlpha(targetScrimAlpha);
        }
    }

    private void updateBottomScrim(int pageRgb) {
        if (bottomScrim == null) return;
        int opaque = ThemePalette.opaque(pageRgb);
        if (state.avoidBottomOverlap || scrimRgb == opaque) return;
        scrimRgb = opaque;
        if (scrimGradient == null) {
            scrimGradient = new GradientDrawable();
            scrimGradient.setOrientation(GradientDrawable.Orientation.TOP_BOTTOM);
            bottomScrim.setBackground(scrimGradient);
        }
        scrimGradient.setColors(new int[] {
                ThemePalette.withAlpha(opaque, 0x00),
                ThemePalette.withAlpha(opaque, 0x7A),
                ThemePalette.withAlpha(opaque, 0xD6)
        });
    }

    @SuppressWarnings("deprecation")
    private void applyChromeRgbImmediate(int topRgb, int bottomRgb) {
        int topOpaque = ThemePalette.opaque(topRgb);
        int bottomOpaque = ThemePalette.opaque(bottomRgb);
        boolean lightStatusIcons = ThemePalette.isLightColor(topOpaque);
        boolean lightNavIcons = ThemePalette.isLightColor(bottomOpaque);

        if (statusBarFill != null) {
            statusBarFill.setBackgroundColor(topOpaque);
        }
        if (navBarFill != null) {
            navBarFill.setBackgroundColor(bottomOpaque);
        }
        if (root != null) {
            root.setBackgroundColor(bottomOpaque);
        }
        updateBottomScrim(bottomOpaque);

        Window w = getWindow();
        w.setStatusBarColor(topOpaque);
        if (Build.VERSION.SDK_INT >= 30) {
            WindowInsetsController ctrl = w.getInsetsController();
            if (ctrl != null) {
                int status = WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS;
                int nav = WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS;
                ctrl.setSystemBarsAppearance((lightStatusIcons ? status : 0) | (lightNavIcons ? nav : 0), status | nav);
            }
        } else {
            int flags = w.getDecorView().getSystemUiVisibility();
            if (lightStatusIcons) flags |= View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR;
            else flags &= ~View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR;
            if (lightNavIcons) flags |= View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR;
            else flags &= ~View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR;
            w.getDecorView().setSystemUiVisibility(flags);
        }
    }

    private void crossfadeSystemChrome(int targetRgb, boolean animate) {
        crossfadeSystemChrome(targetRgb, targetRgb, animate);
    }

    private void crossfadeSystemChrome(int targetTopRgb, int targetBottomRgb, boolean animate) {
        int topOpaque = ThemePalette.opaque(targetTopRgb);
        int bottomOpaque = ThemePalette.opaque(targetBottomRgb);
        if (topOpaque == toTopChromeRgb && bottomOpaque == toBottomChromeRgb && !chromeColorSpring.isRunning()) {
            applyChromeRgbImmediate(topOpaque, bottomOpaque);
            return;
        }
        fromTopChromeRgb = curTopChromeRgb;
        toTopChromeRgb = topOpaque;
        fromBottomChromeRgb = curBottomChromeRgb;
        toBottomChromeRgb = bottomOpaque;
        if (animate) {
            chromeColorSpring.setImmediate(0f);
            chromeColorSpring.animateTo(1f);
        } else {
            chromeColorSpring.setImmediate(1f);
        }
    }

    private void restoreThumbnails() {
        engine.loadSavedThumbnails(() -> {
            syncChrome();
            if (tabSwitcherOpen()) tabSwitcher.refresh();
        });
    }

    private void syncChrome() {
        BrowserState.Tab active = state.activeTab();
        String host = GLCore.displayHost(active.url);
        Bitmap fav = active.favicon != null ? active.favicon : state.getCachedFavicon(host);
        bottomBar.setPage(host, fav, active.incognito);
        bottomBar.setPageBackground(active.pageBottomBgColor, active.pageBottomIsLight, true);

        BrowserState.Space sp = state.activeSpace();
        BrowserState.Tab back = null;
        if (sp.tabs.size() >= 2) {
            int backIdx = (sp.selected + 1) % sp.tabs.size();
            back = sp.tabs.get(backIdx);
        }
        bottomBar.updateStackedCards(
                active.thumbnail,
                active.pageIsLight,
                GLCore.badgeColor(host),
                back != null ? back.thumbnail : null,
                back != null && back.pageIsLight,
                back != null ? GLCore.badgeColor(GLCore.displayHost(back.url)) : 0xFF28282D,
                sp.tabs.size());
    }

    private void snapshotCurrentTab(boolean leaving) {
        BrowserState.Tab active = state.activeTab();
        Bitmap bmp = engine.captureThumbnail(leaving);
        if (bmp != null) {
            // A card can still be drawing the old bitmap while the switcher fades out.
            active.thumbnail = bmp;
        }
    }

    private void switchToTab(int spaceIdx, int tabIdx) {
        if (spaceIdx == state.currentSpace && tabIdx == state.activeSpace().selected) {
            syncChrome();
            return;
        }
        snapshotCurrentTab(true);
        boolean changedSpace = spaceIdx != state.currentSpace;
        state.setActiveTab(spaceIdx, tabIdx);
        if (changedSpace) restoreThumbnails();
        engine.loadTab(state.activeTab());
        bottomBar.setHidden(false);
        applyWebViewBottomLayout(false);
        scrollAccum = 0;
        syncChrome();
        crossfadeSystemChrome(state.activeTab().pageBgColor, state.activeTab().pageBottomBgColor, true);
    }

    private void openUrlInCurrentOrNewTab(String rawInput, boolean newTab) {
        openUrlInCurrentOrNewTab(rawInput, newTab, false);
    }

    private void openUrlInCurrentOrNewTab(String rawInput, boolean newTab, boolean incognito) {
        String url = GLCore.resolveUrl(rawInput);
        if (newTab) {
            snapshotCurrentTab(true);
            state.addTab(url, GLCore.displayHost(url), true).incognito = incognito;
            engine.loadTab(state.activeTab());
        } else {
            engine.loadUrl(url);
        }
        bottomBar.setHidden(false);
        applyWebViewBottomLayout(false);
        syncChrome();
    }

    private int hibernateInactive() {
        engine.closeKept(true);
        return state.hibernateInactive();
    }

    private void saveNtpPrefs() {
        getSharedPreferences(PREFS_NAME, MODE_PRIVATE).edit()
                .putBoolean(KEY_NTP_HISTORY, state.showHistoryOnNewTab)
                .putBoolean(KEY_NTP_FAVORITES, state.showFavoritesOnNewTab)
                .putBoolean(KEY_AVOID_BOTTOM_OVERLAP, state.avoidBottomOverlap)
                .apply();
        engine.refreshStartPageIfVisible();
    }

    private void setBottomBarHiddenWithLayout(boolean hidden) {
        if (bottomBar.isBarHidden() == hidden) {
            return;
        }
        bottomBar.setHidden(hidden);
        scrollAccum = 0;
        if (hidden) {
            if (bottomScrim != null) bottomScrim.animate().alpha(0f).setDuration(180).start();
            root.removeCallbacks(expandWebViewRunnable);
            root.postDelayed(expandWebViewRunnable, 200);
        } else {
            root.removeCallbacks(expandWebViewRunnable);
            applyWebViewBottomLayout(false);
            engine.probeThemeNow();
        }
    }

    private final class WebCallbacks implements WebEngine.Callbacks {
        @Override
        public void onPageChanged(String url, String title) {
            syncChrome();
            if (menuSheetOpen()) {
                String label = (title != null && !title.isEmpty() && !title.equals("Nueva pestaÃƒÂ±a"))
                        ? title : GLCore.displayHost(url);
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
                engine.getView().postDelayed(() -> {
                    snapshotCurrentTab(false);
                    syncChrome();
                }, 260);
            }
        }

        @Override
        public void onThemeDetected(int bgColorRgb, boolean isLight, int bottomBgColorRgb, boolean bottomIsLight) {
            bottomBar.setPageBackground(bottomBgColorRgb, bottomIsLight, true);
            if (!menuSheetOpen() && !tabSwitcherOpen() && !omniboxSheetOpen() && !modalSheetOpen()) {
                crossfadeSystemChrome(bgColorRgb, bottomBgColorRgb, true);
            }
        }

        @Override
        public void onScrollDelta(int scrollY, int dy) {
            if (barHiddenForIme || imeBottomInset > ThemePalette.dp(MainActivity.this, 120)) return;
            if (scrollY <= 12) {
                scrollAccum = 0;
                setBottomBarHiddenWithLayout(false);
                return;
            }
            if (SystemClock.uptimeMillis() < ignoreScrollUntilMs) return;
            if ((dy > 0 && scrollAccum < 0) || (dy < 0 && scrollAccum > 0)) {
                scrollAccum = 0;
            }
            scrollAccum += dy;
            int hideThreshold = ThemePalette.dp(MainActivity.this, 42);
            int showThreshold = -ThemePalette.dp(MainActivity.this, 18);
            if (scrollAccum > hideThreshold) {
                setBottomBarHiddenWithLayout(true);
            } else if (scrollAccum < showThreshold) {
                setBottomBarHiddenWithLayout(false);
            }
        }

        @Override
        public void onBlockedRequest(int totalBlocked) {
            if (menuSheetOpen()) menuSheet.updateBlockedCount(totalBlocked);
        }

        @Override
        public void onFavicon(String host, Bitmap icon) {
            syncChrome();
        }

        @Override
        public void onOpenOmnibox() {
            crossfadeSystemChrome(ThemePalette.SHEET_BG, true);
            omniboxSheet().show(state, engine.getCurrentUrl(), false);
        }

        @Override
        public void onDownloadStarted(String url, String filename, String status) {}

        @Override
        public void onFindMatches(int activeOrdinal, int total) {
            if (findBar != null) findBar.setMatches(activeOrdinal, total);
        }
    }

    private final class BarListener implements FloatingBottomBar.Listener {
        @Override
        public void onTabsClicked() {
            snapshotCurrentTab(false);
            crossfadeSystemChrome(ThemePalette.SHEET_BG, true);
            tabSwitcher().show(state, engine.getView());
        }

        @Override
        public void onPillClicked() {
            crossfadeSystemChrome(ThemePalette.SHEET_BG, true);
            omniboxSheet().show(state, engine.getCurrentUrl(), false);
        }

        @Override
        public void onMoreClicked() {
            BrowserState.Tab t = state.activeTab();
            String label = (t.title != null && !t.title.isEmpty() && !BrowserState.START_URL.equals(t.url))
                    ? t.title : GLCore.displayHost(t.url);
            crossfadeSystemChrome(ThemePalette.SHEET_BG, true);
            menuSheet().show(label, engine.canGoBack(), engine.canGoForward(),
                    t.nightShade || state.nightShadeGlobal,
                    t.zoomPct, t.desktopSite, state.blocking, state.blockedTotal);
        }

        @Override
        public void onNewTabClicked() {
            crossfadeSystemChrome(ThemePalette.SHEET_BG, true);
            omniboxSheet().show(state, "", true);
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
        @Override public void onEditAddress() { omniboxSheet().show(state, engine.getCurrentUrl(), false); }
        @Override public void onReaderMode() { engine.showReader(); }

        @Override
        public void onCopyLink() {
            ClipboardManager cm = (ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE);
            if (cm != null) {
                cm.setPrimaryClip(ClipData.newPlainText("URL", engine.getCurrentUrl()));
                Toast.makeText(MainActivity.this, "Enlace copiado", Toast.LENGTH_SHORT).show();
            }
        }

        @Override
        public void onShare() {
            Intent send = new Intent(Intent.ACTION_SEND);
            send.setType("text/plain");
            send.putExtra(Intent.EXTRA_SUBJECT, engine.getCurrentTitle());
            send.putExtra(Intent.EXTRA_TEXT, engine.getCurrentUrl());
            startActivity(Intent.createChooser(send, "Compartir enlace"));
        }

        @Override public void onFindOnPage() { findBar().show(); }
        @Override public void onPrint() { engine.printPage(); }

        @Override
        public void onHistory() {
            modalSheet().showHistory(state.recent,
                    url -> openUrlInCurrentOrNewTab(url, false),
                    () -> {
                        state.clearHistory();
                        engine.refreshStartPageIfVisible();
                        Toast.makeText(MainActivity.this, "Historial borrado", Toast.LENGTH_SHORT).show();
                    });
        }

        @Override
        public void onBookmarks() {
            String url = engine.getCurrentUrl();
            boolean saved = state.isBookmarked(url);
            modalSheet().showBookmarks(state.bookmarks, url, saved,
                    u -> openUrlInCurrentOrNewTab(u, false),
                    () -> {
                        boolean now = state.toggleBookmark(url, engine.getCurrentTitle());
                        Toast.makeText(MainActivity.this, now ? "Marcador aÃƒÂ±adido" : "Marcador eliminado", Toast.LENGTH_SHORT).show();
                    });
        }

        @Override
        public void onDownloads() {
            engine.refreshDownloadStatuses();
            modalSheet().showDownloads(state.downloads, item -> engine.openDownload(item));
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
            GLCore.setAdblockLevel(enabled ? state.adblockLevel : 0);
            Toast.makeText(MainActivity.this, enabled ? "Bloqueo de anuncios activado" : "Bloqueo de anuncios en pausa", Toast.LENGTH_SHORT).show();
        }

        @Override
        public void onSiteSettings() {
            modalSheet().showSiteSettings(state, new ModalListSheetView.SiteSettingsCallback() {
                @Override public void onSetAdblockLevel(int level) {
                    state.adblockLevel = Math.max(0, Math.min(2, level));
                    state.blocking = state.adblockLevel > 0;
                    GLCore.setAdblockLevel(state.blocking ? state.adblockLevel : 0);
                }
                @Override public void onToggleCosmeticFilter(boolean enabled) { state.cosmeticFilter = enabled; }
                @Override public void onToggleBlockRedirects(boolean enabled) { state.blockRedirects = enabled; }
                @Override public void onToggleClickToPlay(boolean enabled) { state.clickToPlay = enabled; }
                @Override public void onToggleJavaScript(boolean enabled) { engine.setJavaScriptEnabled(enabled); }
                @Override public void onToggleShowHistoryOnNewTab(boolean enabled) {
                    state.showHistoryOnNewTab = enabled;
                    saveNtpPrefs();
                }
                @Override public void onToggleShowFavoritesOnNewTab(boolean enabled) {
                    state.showFavoritesOnNewTab = enabled;
                    saveNtpPrefs();
                }
                @Override public void onToggleAvoidBottomOverlap(boolean enabled) {
                    state.avoidBottomOverlap = enabled;
                    if (!enabled) updateBottomScrim(curBottomChromeRgb);
                    saveNtpPrefs();
                    applyWebViewBottomLayout(false);
                }
                @Override public void onClearData() {
                    engine.clearCacheAndCookies();
                    Toast.makeText(MainActivity.this, "CachÃƒÂ© y cookies borradas", Toast.LENGTH_SHORT).show();
                }
                @Override public void onHibernateInactive() {
                    int n = hibernateInactive();
                    Toast.makeText(MainActivity.this, n + " pestaÃƒÂ±as en pausa", Toast.LENGTH_SHORT).show();
                }
                @Override public void onExportSync() { launchExportSync(); }
                @Override public void onImportSync() { launchImportSync(); }
                @Override public void onPullLanSync(String url) { pullLanSync(url); }
            });
        }

        @Override
        public void onOpenExternal() {
            String url = engine.getCurrentUrl();
            if (BrowserState.START_URL.equals(url)) return;
            try {
                startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(url)));
            } catch (Exception e) {
                Toast.makeText(MainActivity.this, "No se encontrÃƒÂ³ otro navegador", Toast.LENGTH_SHORT).show();
            }
        }

        @Override
        public void onDismissed() {
            crossfadeSystemChrome(state.activeTab().pageBgColor, state.activeTab().pageBottomBgColor, true);
        }
    }

    private final class SwitcherListener implements TabSwitcherView.Listener {
        @Override public void onSelectTab(int spaceIdx, int tabIdx) {
            switchToTab(spaceIdx, tabIdx);
            crossfadeSystemChrome(state.activeTab().pageBgColor, state.activeTab().pageBottomBgColor, true);
        }
        @Override public void onCloseTab(int spaceIdx, int tabIdx) {
            boolean wasActive = (spaceIdx == state.currentSpace && tabIdx == state.activeSpace().selected);
            java.util.List<BrowserState.Tab> spTabs = state.spaces.get(spaceIdx).tabs;
            long closedId = tabIdx >= 0 && tabIdx < spTabs.size() ? spTabs.get(tabIdx).id : -1L;
            state.closeTab(spaceIdx, tabIdx);
            if (closedId >= 0) engine.deleteThumbnail(closedId);
            if (wasActive) engine.loadTab(state.activeTab());
            engine.keepTick();
            syncChrome();
        }
        @Override public void onNewTab() { omniboxSheet().show(state, "", true); }
        @Override public void onSwitchSpace(int spaceIdx) {
            if (spaceIdx == state.currentSpace) return;
            switchToTab(spaceIdx, state.spaces.get(spaceIdx).selected);
        }
        @Override public void onAddSpace() {
            state.addSpace("Espacio " + (state.spaces.size() + 1));
            engine.loadTab(state.activeTab());
            syncChrome();
        }
        @Override public void onHibernateInactive() {
            hibernateInactive();
            Toast.makeText(MainActivity.this, "PestaÃƒÂ±as en pausa Ã‚Â· " + state.sleepingCount, Toast.LENGTH_SHORT).show();
            tabSwitcher.refresh();
        }
        @Override public void onTogglePin(int spaceIdx, int tabIdx) {
            BrowserState.Tab t = state.spaces.get(spaceIdx).tabs.get(tabIdx);
            t.pinned = !t.pinned;
            tabSwitcher.refresh();
        }
        @Override public void onDone() {
            crossfadeSystemChrome(state.activeTab().pageBgColor, state.activeTab().pageBottomBgColor, true);
            syncChrome();
        }
    }

    private final class OmniboxListener implements OmniboxSheetView.Listener {
        @Override public void onDismissed() {
            if (!menuSheetOpen() && !tabSwitcherOpen() && !modalSheetOpen()) {
                crossfadeSystemChrome(state.activeTab().pageBgColor, state.activeTab().pageBottomBgColor, true);
            }
        }

        @Override
        public void onSubmit(String input, boolean newTab, boolean incognito) {
            openUrlInCurrentOrNewTab(input, newTab, incognito);
        }

        @Override
        public void onSwitchTab(int spaceIdx, int tabIdx) {
            switchToTab(spaceIdx, tabIdx);
        }
    }
}
