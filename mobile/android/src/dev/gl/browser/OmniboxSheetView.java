package dev.gl.browser;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.drawable.GradientDrawable;
import android.text.Editable;
import android.text.TextUtils;
import android.text.TextWatcher;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.util.HashSet;
import java.util.Locale;
import java.util.Set;

/** Compact, keyboard-anchored search and address field. */
public final class OmniboxSheetView extends FrameLayout {
    public interface Listener {
        void onSubmit(String input, boolean newTab, boolean incognito);
        void onSwitchTab(int spaceIdx, int tabIdx);
        void onDismissed();
    }

    private final View scrim;
    private final LinearLayout panel;
    private final EditText input;
    private final Icons.IconView clearBtn;
    private final LinearLayout suggestionsBox;
    private final GradientDrawable panelBg = new GradientDrawable();
    private final GradientDrawable barBg = new GradientDrawable();
    private final GradientDrawable eyesBg = new GradientDrawable();
    private final ScrollView scroll;
    private final EyesView eyes;
    private int fg = ThemePalette.SHEET_TEXT;
    private int muted = ThemePalette.SHEET_TEXT_MUTED;
    private int tint = 0x12FFFFFF;
    private int topInset;
    private int bottomInset;
    private boolean incognito;
    private final SpringPhysics.SpringRunner spring;

    private BrowserState state;
    private Listener listener;
    private boolean open;
    private boolean openInNewTab;
    private final java.util.Map<BrowserState.Page, String> recentSearches = new java.util.HashMap<>();

    public OmniboxSheetView(Context ctx) {
        super(ctx);
        setVisibility(GONE);

        scrim = new View(ctx);
        scrim.setBackgroundColor(0x66000000);
        scrim.setAlpha(0f);
        scrim.setOnClickListener(v -> hide());
        addView(scrim, new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT));

        panel = new LinearLayout(ctx);
        panel.setOrientation(LinearLayout.VERTICAL);
        int side = ThemePalette.dp(ctx, 10);
        panel.setPadding(side, side, side, side);
        panel.setClickable(true);
        float radius = ThemePalette.dpf(ctx, 30);
        panelBg.setCornerRadius(radius);
        panel.setBackground(panelBg);
        LayoutParams panelLp = new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT, Gravity.BOTTOM);
        panelLp.leftMargin = panelLp.rightMargin = ThemePalette.dp(ctx, 8);
        addView(panel, panelLp);

        // Borderless search input capsule
        LinearLayout searchBar = new LinearLayout(ctx);
        searchBar.setOrientation(LinearLayout.HORIZONTAL);
        searchBar.setGravity(Gravity.CENTER_VERTICAL);
        barBg.setCornerRadius(ThemePalette.dpf(ctx, 26));
        searchBar.setBackground(barBg);
        searchBar.setPadding(ThemePalette.dp(ctx, 16), 0, ThemePalette.dp(ctx, 8), 0);
        LinearLayout.LayoutParams sLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, ThemePalette.dp(ctx, 52));
        panel.addView(searchBar, sLp);

        input = new EditText(ctx);
        input.setHint("Buscar…");
        input.setHintTextColor(ThemePalette.SHEET_TEXT_MUTED);
        input.setTextColor(ThemePalette.SHEET_TEXT);
        input.setTextSize(TypedValue.COMPLEX_UNIT_SP, 19f);
        input.setSingleLine(true);
        input.setBackground(null);
        input.setImeOptions(EditorInfo.IME_ACTION_GO);
        input.setSelectAllOnFocus(true);
        input.setOnEditorActionListener((v, actionId, event) -> {
            if (actionId == EditorInfo.IME_ACTION_GO || actionId == EditorInfo.IME_ACTION_SEARCH
                    || (event != null && event.getKeyCode() == KeyEvent.KEYCODE_ENTER)) {
                submit(input.getText().toString());
                return true;
            }
            return false;
        });
        input.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int start, int count, int after) {}
            @Override public void onTextChanged(CharSequence s, int start, int before, int count) {}
            @Override public void afterTextChanged(Editable s) {
                clearBtn.setVisibility(s.length() > 0 ? VISIBLE : GONE);
                rebuildSuggestions(s.toString());
            }
        });
        searchBar.addView(input, new LinearLayout.LayoutParams(0, LayoutParams.WRAP_CONTENT, 1f));

        clearBtn = new Icons.IconView(ctx, Icons.Kind.CLOSE, ThemePalette.SHEET_TEXT_MUTED, 1.8f);
        clearBtn.setVisibility(GONE);
        clearBtn.setContentDescription("Borrar texto");
        clearBtn.setOnClickListener(v -> input.setText(""));
        searchBar.addView(clearBtn, new LinearLayout.LayoutParams(ThemePalette.dp(ctx, 36), ThemePalette.dp(ctx, 36)));

        eyes = new EyesView(ctx);
        eyes.setContentDescription("Búsqueda privada");
        eyesBg.setShape(GradientDrawable.OVAL);
        eyes.setBackground(eyesBg);
        eyes.setOnClickListener(v -> {
            setIncognito(!incognito);
            rebuildSuggestions(input.getText().toString());
        });
        searchBar.addView(eyes, new LinearLayout.LayoutParams(ThemePalette.dp(ctx, 40), ThemePalette.dp(ctx, 40)));

        scroll = new ScrollView(ctx);
        scroll.setVerticalScrollBarEnabled(false);
        panel.addView(scroll, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));

        suggestionsBox = new LinearLayout(ctx);
        suggestionsBox.setOrientation(LinearLayout.VERTICAL);
        suggestionsBox.setPadding(0, ThemePalette.dp(ctx, 4), 0, 0);
        scroll.addView(suggestionsBox);

        spring = new SpringPhysics.SpringRunner(0f, SpringPhysics.STIFFNESS_SNAPPY, 34f);
        spring.setUpdateListener(p -> {
            scrim.setAlpha(p);
            panel.setAlpha(p);
            panel.setTranslationY((1f - p) * panel.getLayoutParams().height * 0.35f);
        });
        spring.setEndListener(() -> {
            if (!open) {
                setVisibility(GONE);
                if (listener != null) listener.onDismissed();
            }
        });
    }

    public void setListener(Listener listener) {
        this.listener = listener;
    }

    public void applyInsets(int topPx, int bottomPx) {
        topInset = topPx;
        bottomInset = bottomPx;
        sizePanel();
    }

    private void sizePanel() {
        int gap = ThemePalette.dp(getContext(), 8);
        int height = getHeight() > 0 ? getHeight() : getResources().getDisplayMetrics().heightPixels;
        int available = height - bottomInset - topInset - 2 * gap;
        int rows = suggestionsBox.getChildCount();
        int desired = ThemePalette.dp(getContext(), 72 + (rows == 0 ? 0 : 4 + Math.min(rows, 5) * 56));
        LayoutParams lp = (LayoutParams) panel.getLayoutParams();
        int target = Math.min(desired, Math.max(ThemePalette.dp(getContext(), 72), available / 2));
        if (lp.height != target || lp.bottomMargin != bottomInset + gap) {
            lp.height = target;
            lp.bottomMargin = bottomInset + gap;
            panel.setLayoutParams(lp);
        }
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldW, int oldH) {
        super.onSizeChanged(w, h, oldW, oldH);
        post(this::sizePanel);
    }

    /** Takes the colour of the bottom bar, which follows the page. */
    private void applyColors() {
        BrowserState.Tab tab = state.activeTab();
        boolean light = tab.pageBottomIsLight;
        int surface = ThemePalette.opaque(ThemePalette.pillSurfaceForPage(tab.pageBottomBgColor, light));
        fg = light ? ThemePalette.LIGHT_PILL_TEXT : ThemePalette.SHEET_TEXT;
        muted = light ? 0xFF6C6C72 : ThemePalette.SHEET_TEXT_MUTED;
        tint = light ? 0x0D000000 : 0x12FFFFFF;
        panelBg.setColor(surface);
        barBg.setColor(tint);
        input.setTextColor(fg);
        input.setHintTextColor(muted);
        clearBtn.setColor(muted);
    }

    private void setIncognito(boolean on) {
        incognito = on;
        eyesBg.setColor(on ? (muted & 0x00FFFFFF) | 0x55000000 : 0);
        eyes.close(on, open && isShown());
        eyes.setSelected(on);
        input.setHint(on ? "Búsqueda privada" : "Buscar…");
    }

    public boolean isOpen() {
        return open;
    }

    public void show(BrowserState state, String initialUrl, boolean newTabMode) {
        this.state = state;
        this.openInNewTab = newTabMode;
        recentSearches.clear();
        for (BrowserState.Page page : state.recent) {
            String words = SearchLabel.forPage(page.title, page.url, true);
            if (!words.isEmpty()) recentSearches.put(page, words);
        }
        open = true;
        setVisibility(VISIBLE);
        bringToFront();

        String prefill = newTabMode || BrowserState.START_URL.equals(initialUrl) ? "" : initialUrl;
        applyColors();
        eyes.setVisibility(newTabMode ? VISIBLE : GONE);
        setIncognito(false);
        input.setText(prefill);
        sizePanel();
        input.selectAll();

        spring.animateTo(1f);
        post(() -> {
            if (!open) return;
            input.requestFocus();
            InputMethodManager imm = (InputMethodManager) getContext().getSystemService(Context.INPUT_METHOD_SERVICE);
            if (imm != null) imm.showSoftInput(input, InputMethodManager.SHOW_IMPLICIT);
        });
    }

    public void hide() {
        if (!open) return;
        open = false;
        InputMethodManager imm = (InputMethodManager) getContext().getSystemService(Context.INPUT_METHOD_SERVICE);
        if (imm != null) imm.hideSoftInputFromWindow(input.getWindowToken(), 0);
        spring.animateTo(0f);
    }

    private void submit(String raw) {
        String trimmed = raw == null ? "" : raw.trim();
        if (trimmed.isEmpty()) return;
        boolean nt = openInNewTab;
        hide();
        if (listener != null) listener.onSubmit(trimmed, nt, nt && incognito);
    }

    private void rebuildSuggestions(String raw) {
        suggestionsBox.removeAllViews();
        if (state == null) return;
        scroll.scrollTo(0, 0);
        String q = raw.trim().toLowerCase(Locale.ROOT);
        Set<String> seen = new HashSet<>();
        if (!q.isEmpty()) addRow(raw.trim(), seen, () -> submit(raw));
        if (!incognito) {
            if (!q.isEmpty()) {
                for (int si = 0; si < state.spaces.size() && seen.size() < 12; si++) {
                    BrowserState.Space space = state.spaces.get(si);
                    for (int ti = 0; ti < space.tabs.size() && seen.size() < 12; ti++) {
                        BrowserState.Tab t = space.tabs.get(ti);
                        if (t.incognito || BrowserState.START_URL.equals(t.url)) continue;
                        final int spaceIndex = si, tabIndex = ti;
                        suggest(SearchLabel.forPage(t.title, t.url), t.url, q, seen, () -> {
                            hide();
                            if (listener != null) listener.onSwitchTab(spaceIndex, tabIndex);
                        });
                    }
                }
            }
            // A blank search shows just past queries. Page titles remain searchable as you type.
            for (BrowserState.Page p : state.recent) {
                if (seen.size() >= 12) break;
                String words = recentSearches.get(p);
                if (words != null) suggest(words, p.url, q, seen, () -> submit(p.url));
                else if (!q.isEmpty()) suggest(p.title, p.url, q, seen, () -> submit(p.url));
            }
            if (!q.isEmpty()) for (BrowserState.Page p : state.bookmarks) {
                if (seen.size() >= 12) break;
                suggest(SearchLabel.forPage(p.title, p.url), p.url, q, seen, () -> submit(p.url));
            }
        }
        sizePanel();
    }

    private void suggest(String label, String url, String query, Set<String> seen, Runnable action) {
        if (label == null || label.isEmpty()) label = GLCore.displayHost(url);
        if (query.isEmpty() || label.toLowerCase(Locale.ROOT).contains(query)
                || url.toLowerCase(Locale.ROOT).contains(query)) addRow(label, seen, action);
    }

    private void addRow(String label, Set<String> seen, Runnable action) {
        if (label.isEmpty() || !seen.add(label.toLowerCase(Locale.ROOT))) return;
        Context ctx = getContext();
        LinearLayout row = new LinearLayout(ctx);
        row.setGravity(Gravity.CENTER_VERTICAL);
        int pad = ThemePalette.dp(ctx, 12);
        row.setPadding(pad, 0, pad, 0);
        row.setBackground(new android.graphics.drawable.RippleDrawable(
                android.content.res.ColorStateList.valueOf(tint), null, barBg.getConstantState().newDrawable()));
        row.setOnClickListener(v -> action.run());
        int icon = ThemePalette.dp(ctx, 24);
        row.addView(new Icons.IconView(ctx, Icons.Kind.SEARCH, muted, 1.8f), icon, icon);
        TextView text = new TextView(ctx);
        text.setPadding(pad, 0, 0, 0);
        text.setText(label);
        text.setTextSize(TypedValue.COMPLEX_UNIT_SP, 19);
        text.setTextColor(fg);
        text.setSingleLine(true);
        text.setEllipsize(TextUtils.TruncateAt.END);
        row.addView(text, new LinearLayout.LayoutParams(0, LayoutParams.WRAP_CONTENT, 1));
        suggestionsBox.addView(row, LayoutParams.MATCH_PARENT, ThemePalette.dp(ctx, 56));
    }

    /** Two eyes that shut while the search is private. */
    private static final class EyesView extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final RectF oval = new RectF();
        private ValueAnimator blink;
        private float shut;

        EyesView(Context ctx) {
            super(ctx);
        }

        void close(boolean closed, boolean animate) {
            if (blink != null) blink.cancel();
            float target = closed ? 1f : 0f;
            if (!animate) {
                shut = target;
                invalidate();
                return;
            }
            blink = ValueAnimator.ofFloat(shut, target);
            blink.setDuration(180);
            blink.addUpdateListener(a -> {
                shut = (float) a.getAnimatedValue();
                invalidate();
            });
            blink.start();
        }

        @Override
        protected void onDraw(Canvas canvas) {
            float dp = getResources().getDisplayMetrics().density;
            float cy = getHeight() / 2f;
            float rx = 5.2f * dp, ry = 7.2f * dp * (1f - shut);
            for (int side = -1; side <= 1; side += 2) {
                float cx = getWidth() / 2f + side * 6f * dp;
                if (ry > 1.4f * dp) {
                    paint.setStyle(Paint.Style.FILL);
                    paint.setColor(0xFFF4F4F6);
                    oval.set(cx - rx, cy - ry, cx + rx, cy + ry);
                    canvas.drawOval(oval, paint);
                    paint.setStyle(Paint.Style.STROKE);
                    paint.setStrokeWidth(dp);
                    paint.setColor(0xFF6E6E76);
                    canvas.drawOval(oval, paint);
                    paint.setStyle(Paint.Style.FILL);
                    paint.setColor(0xFF1C1C1E);
                    canvas.drawCircle(cx - 1.2f * dp, cy, Math.min(2.6f * dp, ry), paint);
                } else {
                    // A shut eyelid, curving down.
                    paint.setStyle(Paint.Style.STROKE);
                    paint.setStrokeWidth(2f * dp);
                    paint.setStrokeCap(Paint.Cap.ROUND);
                    paint.setColor(0xFF8E8E98);
                    oval.set(cx - rx, cy - 4f * dp, cx + rx, cy + 3f * dp);
                    canvas.drawArc(oval, 20f, 140f, false, paint);
                }
            }
        }
    }
}
