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

import java.util.Locale;

/**
 * Ultra-clean borderless floating Omnibox & Command Palette sheet.
 * Live suggestions: open tabs, bookmarks, history, smart URL/Google search, quick actions.
 */
public final class OmniboxSheetView extends FrameLayout {
    public interface Listener {
        void onSubmit(String input, boolean newTab, boolean incognito);
        void onSwitchTab(int spaceIdx, int tabIdx);
        void onQuickAction(String actionId);
    }

    private final View scrim;
    private final LinearLayout panel;
    private final EditText input;
    private final Icons.IconView clearBtn;
    private final LinearLayout suggestionsBox;
    private final GradientDrawable panelBg = new GradientDrawable();
    private final GradientDrawable barBg = new GradientDrawable();
    private final GradientDrawable eyesBg = new GradientDrawable();
    private final Icons.IconView searchIcon;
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
        panel.setPadding(side, side, side, 0);
        panel.setClickable(true);
        float radius = ThemePalette.dpf(ctx, 30);
        panelBg.setCornerRadii(new float[]{radius, radius, radius, radius, 0, 0, 0, 0});
        panel.setBackground(panelBg);
        addView(panel, new LayoutParams(LayoutParams.MATCH_PARENT, 0, Gravity.BOTTOM));

        // Borderless search input capsule
        LinearLayout searchBar = new LinearLayout(ctx);
        searchBar.setOrientation(LinearLayout.HORIZONTAL);
        searchBar.setGravity(Gravity.CENTER_VERTICAL);
        barBg.setCornerRadius(ThemePalette.dpf(ctx, 26));
        searchBar.setBackground(barBg);
        searchBar.setPadding(ThemePalette.dp(ctx, 16), 0, ThemePalette.dp(ctx, 8), 0);
        LinearLayout.LayoutParams sLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, ThemePalette.dp(ctx, 52));
        sLp.bottomMargin = ThemePalette.dp(ctx, 12);
        panel.addView(searchBar, sLp);

        searchIcon = new Icons.IconView(ctx, Icons.Kind.SEARCH, ThemePalette.SHEET_TEXT_MUTED, 1.9f);
        LinearLayout.LayoutParams icLp = new LinearLayout.LayoutParams(ThemePalette.dp(ctx, 20), ThemePalette.dp(ctx, 20));
        icLp.rightMargin = ThemePalette.dp(ctx, 10);
        searchBar.addView(searchIcon, icLp);

        input = new EditText(ctx);
        input.setHint("Search or enter URL");
        input.setHintTextColor(ThemePalette.SHEET_TEXT_MUTED);
        input.setTextColor(ThemePalette.SHEET_TEXT);
        input.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16f);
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
        clearBtn.setClickable(true);
        clearBtn.setOnClickListener(v -> input.setText(""));
        searchBar.addView(clearBtn, new LinearLayout.LayoutParams(ThemePalette.dp(ctx, 36), ThemePalette.dp(ctx, 36)));

        eyes = new EyesView(ctx);
        eyes.setContentDescription("Private search");
        eyesBg.setShape(GradientDrawable.OVAL);
        eyes.setBackground(eyesBg);
        eyes.setOnClickListener(v -> setIncognito(!incognito));
        searchBar.addView(eyes, new LinearLayout.LayoutParams(ThemePalette.dp(ctx, 40), ThemePalette.dp(ctx, 40)));

        ScrollView scroll = new ScrollView(ctx);
        scroll.setVerticalScrollBarEnabled(false);
        panel.addView(scroll, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));

        suggestionsBox = new LinearLayout(ctx);
        suggestionsBox.setOrientation(LinearLayout.VERTICAL);
        suggestionsBox.setPadding(0, 0, 0, ThemePalette.dp(ctx, 32));
        scroll.addView(suggestionsBox);

        spring = new SpringPhysics.SpringRunner(0f, SpringPhysics.STIFFNESS_SNAPPY, 34f);
        spring.setUpdateListener(p -> {
            scrim.setAlpha(p);
            panel.setAlpha(p);
            panel.setTranslationY((1f - p) * panel.getLayoutParams().height * 0.35f);
        });
        spring.setEndListener(() -> {
            if (!open) setVisibility(GONE);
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

    /** Half of what the keyboard leaves free, resting on top of it. */
    private void sizePanel() {
        int free = (getHeight() > 0 ? getHeight() : getResources().getDisplayMetrics().heightPixels) - bottomInset;
        LayoutParams lp = (LayoutParams) panel.getLayoutParams();
        int height = Math.max(ThemePalette.dp(getContext(), 220), Math.min(free / 2, free - topInset));
        if (lp.height != height || lp.bottomMargin != bottomInset) {
            lp.height = height;
            lp.bottomMargin = bottomInset;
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
        searchIcon.setColor(muted);
        clearBtn.setColor(muted);
    }

    private void setIncognito(boolean on) {
        incognito = on;
        eyesBg.setColor(on ? (muted & 0x00FFFFFF) | 0x55000000 : 0);
        eyes.close(on, open && isShown());
        eyes.setSelected(on);
        input.setHint(on ? "Private search" : openInNewTab ? "New tab \u2014 search or URL" : "Search or enter URL");
    }

    public boolean isOpen() {
        return open;
    }

    public void show(BrowserState state, String initialUrl, boolean newTabMode) {
        this.state = state;
        this.openInNewTab = newTabMode;
        open = true;
        setVisibility(VISIBLE);
        bringToFront();

        String prefill = newTabMode || BrowserState.START_URL.equals(initialUrl) ? "" : initialUrl;
        input.setText(prefill);
        applyColors();
        eyes.setVisibility(newTabMode ? VISIBLE : GONE);
        setIncognito(false);
        sizePanel();
        input.selectAll();
        rebuildSuggestions(prefill);

        spring.animateTo(1f);
        post(() -> {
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

    private void rebuildSuggestions(String queryRaw) {
        suggestionsBox.removeAllViews();
        if (state == null) return;
        String q = queryRaw == null ? "" : queryRaw.trim().toLowerCase(Locale.ROOT);

        LinearLayout card = makeCard();
        int rows = 0;

        if (!q.isEmpty()) {
            String resolved = GLCore.resolveUrl(queryRaw);
            boolean looksUrl = !queryRaw.contains(" ") && (queryRaw.contains(".") || q.startsWith("localhost") || q.startsWith("127."));
            addRow(card, looksUrl ? "Go to " + GLCore.displayHost(resolved) : "Search Google for \"" + queryRaw.trim() + "\"",
                    resolved, "GO", () -> submit(queryRaw), rows > 0);
            rows++;
        }

        // Open Tabs matches
        for (int si = 0; si < state.spaces.size() && rows < 10; si++) {
            BrowserState.Space sp = state.spaces.get(si);
            for (int ti = 0; ti < sp.tabs.size() && rows < 10; ti++) {
                BrowserState.Tab t = sp.tabs.get(ti);
                if (BrowserState.START_URL.equals(t.url)) continue;
                String hay = (t.title + " " + t.url).toLowerCase(Locale.ROOT);
                if (!q.isEmpty() && hay.contains(q)) {
                    final int fsi = si, fti = ti;
                    addRow(card, t.title.isEmpty() ? GLCore.displayHost(t.url) : t.title,
                            sp.name + (t.hibernated ? " · Sleeping" : " · Active"),
                            "TAB", () -> {
                                hide();
                                if (listener != null) listener.onSwitchTab(fsi, fti);
                            }, rows > 0);
                    rows++;
                }
            }
        }

        // History first when empty or matching
        for (BrowserState.Page p : state.recent) {
            if (rows >= 12) break;
            if (q.isEmpty() || p.title.toLowerCase(Locale.ROOT).contains(q) || p.url.toLowerCase(Locale.ROOT).contains(q)) {
                addRow(card, p.title, GLCore.displayHost(p.url), "HISTORY", () -> submit(p.url), rows > 0);
                rows++;
            }
        }
        // Bookmarks
        for (BrowserState.Page p : state.bookmarks) {
            if (rows >= 12) break;
            if (!q.isEmpty() && (p.title.toLowerCase(Locale.ROOT).contains(q) || p.url.toLowerCase(Locale.ROOT).contains(q))) {
                addRow(card, p.title, GLCore.displayHost(p.url), "BOOKMARK", () -> submit(p.url), rows > 0);
                rows++;
            }
        }
        if (rows == 0) suggestionsBox.removeView(card);

        // Quick Actions
        String[][] actions = {
                {"hibernate", "Hibernate inactive tabs", state.sleepingCount + " sleeping"},
                {"night_shade", "Toggle Night Shade", "Dark CSS filter"},
                {"desktop", "Toggle Desktop Site", "Wide viewport"},
                {"new_space", "Create New Space", "Organize tabs"}
        };
        int aRows = 0;
        for (String[] a : actions) {
            if (q.isEmpty() || a[1].toLowerCase(Locale.ROOT).contains(q)) aRows++;
        }
        if (aRows > 0) {
            addSectionTitle("QUICK ACTIONS");
            LinearLayout actionsCard = makeCard();
            int idx = 0;
            for (String[] a : actions) {
                if (q.isEmpty() || a[1].toLowerCase(Locale.ROOT).contains(q)) {
                    addRow(actionsCard, a[1], a[2], "CMD", () -> {
                        hide();
                        if (listener != null) listener.onQuickAction(a[0]);
                    }, idx > 0);
                    idx++;
                }
            }
        }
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

    private void addSectionTitle(String title) {
        TextView tv = new TextView(getContext());
        tv.setText(title);
        tv.setTextColor(muted);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f);
        tv.setLetterSpacing(0.08f);
        tv.setPadding(ThemePalette.dp(getContext(), 6), ThemePalette.dp(getContext(), 10), 0, ThemePalette.dp(getContext(), 6));
        suggestionsBox.addView(tv);
    }

    private LinearLayout makeCard() {
        Context ctx = getContext();
        LinearLayout card = new LinearLayout(ctx);
        card.setOrientation(LinearLayout.VERTICAL);
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(tint);
        bg.setCornerRadius(ThemePalette.dpf(ctx, 20));
        card.setBackground(bg);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lp.bottomMargin = ThemePalette.dp(ctx, 8);
        suggestionsBox.addView(card, lp);
        return card;
    }

    private void addRow(LinearLayout card, String title, String subtitle, String tag, Runnable action, boolean dividerAbove) {
        Context ctx = getContext();
        if (dividerAbove) {
            View d = new View(ctx);
            d.setBackgroundColor(tint);
            LinearLayout.LayoutParams dLp = new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT, Math.max(1, ThemePalette.dp(ctx, 0.7f)));
            dLp.leftMargin = ThemePalette.dp(ctx, 16);
            dLp.rightMargin = ThemePalette.dp(ctx, 16);
            card.addView(d, dLp);
        }
        LinearLayout row = new LinearLayout(ctx);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(ThemePalette.dp(ctx, 16), ThemePalette.dp(ctx, 12), ThemePalette.dp(ctx, 14), ThemePalette.dp(ctx, 12));
        row.setClickable(true);
        row.setOnClickListener(v -> action.run());

        FaviconBadgeView badge = new FaviconBadgeView(ctx);
        badge.bind(GLCore.displayHost(subtitle.startsWith("http") ? subtitle : title), null);
        LinearLayout.LayoutParams bLp = new LinearLayout.LayoutParams(ThemePalette.dp(ctx, 26), ThemePalette.dp(ctx, 26));
        bLp.rightMargin = ThemePalette.dp(ctx, 12);
        row.addView(badge, bLp);

        LinearLayout texts = new LinearLayout(ctx);
        texts.setOrientation(LinearLayout.VERTICAL);
        TextView t = new TextView(ctx);
        t.setText(title);
        t.setTextColor(fg);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15f);
        t.setSingleLine(true);
        t.setEllipsize(TextUtils.TruncateAt.END);
        TextView s = new TextView(ctx);
        s.setText(subtitle);
        s.setTextColor(muted);
        s.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f);
        s.setSingleLine(true);
        s.setEllipsize(TextUtils.TruncateAt.MIDDLE);
        texts.addView(t);
        texts.addView(s);
        row.addView(texts, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        TextView pill = new TextView(ctx);
        pill.setText(tag);
        pill.setTextColor(muted);
        pill.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10f);
        pill.setLetterSpacing(0.06f);
        pill.setPadding(ThemePalette.dp(ctx, 7), ThemePalette.dp(ctx, 3), ThemePalette.dp(ctx, 7), ThemePalette.dp(ctx, 3));
        GradientDrawable pBg = new GradientDrawable();
        pBg.setColor(tint);
        pBg.setCornerRadius(ThemePalette.dpf(ctx, 8));
        pill.setBackground(pBg);
        row.addView(pill);

        card.addView(row);
    }
}
