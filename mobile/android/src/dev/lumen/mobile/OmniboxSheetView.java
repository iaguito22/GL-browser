package dev.lumen.mobile;

import android.content.Context;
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
 * Arc/Lumen floating Omnibox & Command Palette sheet.
 * Live suggestions: open tabs, favorites, bookmarks, history, smart URL/Google search, quick actions.
 */
public final class OmniboxSheetView extends FrameLayout {
    public interface Listener {
        void onSubmit(String input, boolean newTab);
        void onSwitchTab(int spaceIdx, int tabIdx);
        void onQuickAction(String actionId);
    }

    private final View scrim;
    private final LinearLayout panel;
    private final EditText input;
    private final Icons.IconView clearBtn;
    private final LinearLayout suggestionsBox;
    private final SpringPhysics.SpringRunner spring;

    private BrowserState state;
    private Listener listener;
    private boolean open;
    private boolean openInNewTab;

    public OmniboxSheetView(Context ctx) {
        super(ctx);
        setVisibility(GONE);

        scrim = new View(ctx);
        scrim.setBackgroundColor(0xEE08080A);
        scrim.setAlpha(0f);
        scrim.setOnClickListener(v -> hide());
        addView(scrim, new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT));

        panel = new LinearLayout(ctx);
        panel.setOrientation(LinearLayout.VERTICAL);
        int side = ThemePalette.dp(ctx, 14);
        panel.setPadding(side, ThemePalette.dp(ctx, 52), side, ThemePalette.dp(ctx, 16));
        addView(panel, new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT));

        // Search input capsule
        LinearLayout searchBar = new LinearLayout(ctx);
        searchBar.setOrientation(LinearLayout.HORIZONTAL);
        searchBar.setGravity(Gravity.CENTER_VERTICAL);
        GradientDrawable barBg = new GradientDrawable();
        barBg.setColor(0xFF1A1A1E);
        barBg.setCornerRadius(ThemePalette.dpf(ctx, 26));
        barBg.setStroke(Math.max(1, ThemePalette.dp(ctx, 1)), 0x26FFFFFF);
        searchBar.setBackground(barBg);
        searchBar.setPadding(ThemePalette.dp(ctx, 16), 0, ThemePalette.dp(ctx, 8), 0);
        LinearLayout.LayoutParams sLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, ThemePalette.dp(ctx, 52));
        sLp.bottomMargin = ThemePalette.dp(ctx, 14);
        panel.addView(searchBar, sLp);

        Icons.IconView searchIcon = new Icons.IconView(ctx, Icons.Kind.SEARCH, ThemePalette.SHEET_TEXT_MUTED, 1.9f);
        LinearLayout.LayoutParams icLp = new LinearLayout.LayoutParams(ThemePalette.dp(ctx, 20), ThemePalette.dp(ctx, 20));
        icLp.rightMargin = ThemePalette.dp(ctx, 10);
        searchBar.addView(searchIcon, icLp);

        input = new EditText(ctx);
        input.setHint("Search or enter website");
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

        ScrollView scroll = new ScrollView(ctx);
        scroll.setVerticalScrollBarEnabled(false);
        panel.addView(scroll, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));

        suggestionsBox = new LinearLayout(ctx);
        suggestionsBox.setOrientation(LinearLayout.VERTICAL);
        suggestionsBox.setPadding(0, 0, 0, ThemePalette.dp(ctx, 32));
        scroll.addView(suggestionsBox);

        spring = new SpringPhysics.SpringRunner(0f, SpringPhysics.STIFFNESS_SNAPPY, 32f);
        spring.setUpdateListener(p -> {
            scrim.setAlpha(p);
            panel.setAlpha(p);
            panel.setTranslationY((1f - p) * ThemePalette.dpf(ctx, 26));
        });
        spring.setEndListener(() -> {
            if (!open) setVisibility(GONE);
        });
    }

    public void setListener(Listener listener) {
        this.listener = listener;
    }

    public void applyInsets(int topPx, int bottomPx) {
        panel.setPadding(
                ThemePalette.dp(getContext(), 14),
                topPx + ThemePalette.dp(getContext(), 16),
                ThemePalette.dp(getContext(), 14),
                bottomPx + ThemePalette.dp(getContext(), 12));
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
        input.setHint(newTabMode ? "New tab — search or URL" : "Search or enter website");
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
        if (listener != null) listener.onSubmit(trimmed, nt);
    }

    private void rebuildSuggestions(String queryRaw) {
        suggestionsBox.removeAllViews();
        if (state == null) return;
        String q = queryRaw == null ? "" : queryRaw.trim().toLowerCase(Locale.ROOT);

        LinearLayout card = makeCard();
        int rows = 0;

        if (!q.isEmpty()) {
            String resolved = BloodCore.resolveUrl(queryRaw);
            boolean looksUrl = !queryRaw.contains(" ") && (queryRaw.contains(".") || q.startsWith("localhost") || q.startsWith("127."));
            addRow(card, looksUrl ? "Go to " + BloodCore.displayHost(resolved) : "Search Google for \"" + queryRaw.trim() + "\"",
                    resolved, "GO", () -> submit(queryRaw), rows > 0);
            rows++;
        } else {
            // Quick Favorites strip
            addSectionTitle("FAVORITES");
            suggestionsBox.removeView(card);
            addFavoritesGrid();
            card = makeCard();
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
                    addRow(card, t.title.isEmpty() ? BloodCore.displayHost(t.url) : t.title,
                            sp.name + (t.hibernated ? " · Sleeping" : " · Active"),
                            "TAB", () -> {
                                hide();
                                if (listener != null) listener.onSwitchTab(fsi, fti);
                            }, rows > 0);
                    rows++;
                }
            }
        }

        // Bookmarks & history
        for (BrowserState.Page p : state.bookmarks) {
            if (rows >= 10) break;
            if (q.isEmpty() || p.title.toLowerCase(Locale.ROOT).contains(q) || p.url.toLowerCase(Locale.ROOT).contains(q)) {
                addRow(card, p.title, BloodCore.displayHost(p.url), "BOOKMARK", () -> submit(p.url), rows > 0);
                rows++;
            }
        }
        for (BrowserState.Page p : state.recent) {
            if (rows >= 12) break;
            if (q.isEmpty() || p.title.toLowerCase(Locale.ROOT).contains(q) || p.url.toLowerCase(Locale.ROOT).contains(q)) {
                addRow(card, p.title, BloodCore.displayHost(p.url), "HISTORY", () -> submit(p.url), rows > 0);
                rows++;
            }
        }

        // Quick Actions (Command Palette feel) — only render header if at least one action matches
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
        if (rows == 0) suggestionsBox.removeView(card);
    }

    private void addFavoritesGrid() {
        Context ctx = getContext();
        int cols = 4;
        LinearLayout row = null;
        for (int i = 0; i < Math.min(8, state.favorites.size()); i++) {
            if (i % cols == 0) {
                row = new LinearLayout(ctx);
                row.setOrientation(LinearLayout.HORIZONTAL);
                LinearLayout.LayoutParams rLp = new LinearLayout.LayoutParams(
                        LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
                rLp.bottomMargin = ThemePalette.dp(ctx, 10);
                suggestionsBox.addView(row, rLp);
            }
            BrowserState.Page fav = state.favorites.get(i);
            LinearLayout tile = new LinearLayout(ctx);
            tile.setOrientation(LinearLayout.VERTICAL);
            tile.setGravity(Gravity.CENTER_HORIZONTAL);
            tile.setPadding(ThemePalette.dp(ctx, 4), ThemePalette.dp(ctx, 10), ThemePalette.dp(ctx, 4), ThemePalette.dp(ctx, 10));
            GradientDrawable bg = new GradientDrawable();
            bg.setColor(ThemePalette.SHEET_CARD);
            bg.setCornerRadius(ThemePalette.dpf(ctx, 16));
            tile.setBackground(bg);
            tile.setClickable(true);
            SpringPhysics.attachPressScale(tile, 0.93f);
            tile.setOnClickListener(v -> submit(fav.url));

            FaviconBadgeView badge = new FaviconBadgeView(ctx);
            badge.bind(BloodCore.displayHost(fav.url), null);
            tile.addView(badge, new LinearLayout.LayoutParams(ThemePalette.dp(ctx, 32), ThemePalette.dp(ctx, 32)));

            TextView label = new TextView(ctx);
            label.setText(fav.title);
            label.setTextColor(ThemePalette.SHEET_TEXT);
            label.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.5f);
            label.setSingleLine(true);
            label.setEllipsize(TextUtils.TruncateAt.END);
            label.setGravity(Gravity.CENTER);
            LinearLayout.LayoutParams lLp = new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
            lLp.topMargin = ThemePalette.dp(ctx, 6);
            tile.addView(label, lLp);

            LinearLayout.LayoutParams tLp = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
            if ((i % cols) < cols - 1) tLp.rightMargin = ThemePalette.dp(ctx, 8);
            row.addView(tile, tLp);
        }
    }

    private void addSectionTitle(String title) {
        TextView tv = new TextView(getContext());
        tv.setText(title);
        tv.setTextColor(ThemePalette.SHEET_TEXT_MUTED);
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
        bg.setColor(ThemePalette.SHEET_CARD);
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
            d.setBackgroundColor(ThemePalette.SHEET_DIVIDER);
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
        badge.bind(BloodCore.displayHost(subtitle.startsWith("http") ? subtitle : title), null);
        LinearLayout.LayoutParams bLp = new LinearLayout.LayoutParams(ThemePalette.dp(ctx, 26), ThemePalette.dp(ctx, 26));
        bLp.rightMargin = ThemePalette.dp(ctx, 12);
        row.addView(badge, bLp);

        LinearLayout texts = new LinearLayout(ctx);
        texts.setOrientation(LinearLayout.VERTICAL);
        TextView t = new TextView(ctx);
        t.setText(title);
        t.setTextColor(ThemePalette.SHEET_TEXT);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15f);
        t.setSingleLine(true);
        t.setEllipsize(TextUtils.TruncateAt.END);
        TextView s = new TextView(ctx);
        s.setText(subtitle);
        s.setTextColor(ThemePalette.SHEET_TEXT_MUTED);
        s.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f);
        s.setSingleLine(true);
        s.setEllipsize(TextUtils.TruncateAt.MIDDLE);
        texts.addView(t);
        texts.addView(s);
        row.addView(texts, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        TextView pill = new TextView(ctx);
        pill.setText(tag);
        pill.setTextColor(ThemePalette.SHEET_TEXT_MUTED);
        pill.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10f);
        pill.setLetterSpacing(0.06f);
        pill.setPadding(ThemePalette.dp(ctx, 7), ThemePalette.dp(ctx, 3), ThemePalette.dp(ctx, 7), ThemePalette.dp(ctx, 3));
        GradientDrawable pBg = new GradientDrawable();
        pBg.setColor(0xFF242429);
        pBg.setCornerRadius(ThemePalette.dpf(ctx, 8));
        pill.setBackground(pBg);
        row.addView(pill);

        card.addView(row);
    }
}
