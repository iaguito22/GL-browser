package dev.gl.browser;

import android.content.Context;
import android.graphics.drawable.GradientDrawable;
import android.text.InputType;
import android.text.TextUtils;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.util.List;

/**
 * Ultra-clean borderless dark modal sheet used for History, Bookmarks, Downloads,
 * and Site Settings (including New Tab Page customization toggles).
 */
public final class ModalListSheetView extends FrameLayout {
    public interface OnUrlClick {
        void onOpen(String url);
    }

    public interface SiteSettingsCallback {
        void onToggleJavaScript(boolean enabled);
        void onToggleShowHistoryOnNewTab(boolean enabled);
        void onToggleShowFavoritesOnNewTab(boolean enabled);
        void onToggleAvoidBottomOverlap(boolean enabled);
        void onClearData();
        void onHibernateInactive();
        void onExportSync();
        void onImportSync();
        void onPullLanSync(String url);
    }

    private final View scrim;
    private final LinearLayout panel;
    private final TextView titleView;
    private final TextView actionBtn;
    private final LinearLayout listContainer;
    private final SpringPhysics.SpringRunner spring;
    private boolean open;
    private Runnable onHeaderAction;

    public ModalListSheetView(Context ctx) {
        super(ctx);
        setVisibility(GONE);

        scrim = new View(ctx);
        scrim.setBackgroundColor(0x98000000);
        scrim.setAlpha(0f);
        scrim.setOnClickListener(v -> hide());
        addView(scrim, new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT));

        panel = new LinearLayout(ctx);
        panel.setOrientation(LinearLayout.VERTICAL);
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(ThemePalette.SHEET_BG);
        float r = ThemePalette.dpf(ctx, 28);
        bg.setCornerRadii(new float[]{r, r, r, r, 0, 0, 0, 0});
        panel.setBackground(bg);
        panel.setElevation(ThemePalette.dpf(ctx, 18));
        panel.setClickable(true);
        LayoutParams pLp = new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT);
        pLp.topMargin = ThemePalette.dp(ctx, 110);
        addView(panel, pLp);

        LinearLayout header = new LinearLayout(ctx);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);
        header.setPadding(ThemePalette.dp(ctx, 20), ThemePalette.dp(ctx, 18), ThemePalette.dp(ctx, 16), ThemePalette.dp(ctx, 12));

        titleView = new TextView(ctx);
        titleView.setTextColor(ThemePalette.SHEET_TEXT);
        titleView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20f);
        titleView.setTypeface(null, android.graphics.Typeface.BOLD);
        header.addView(titleView, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        actionBtn = new TextView(ctx);
        actionBtn.setTextColor(ThemePalette.ACCENT_BLOOD);
        actionBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15f);
        actionBtn.setPadding(ThemePalette.dp(ctx, 10), ThemePalette.dp(ctx, 6), ThemePalette.dp(ctx, 10), ThemePalette.dp(ctx, 6));
        actionBtn.setClickable(true);
        actionBtn.setOnClickListener(v -> {
            if (onHeaderAction != null) onHeaderAction.run();
        });
        header.addView(actionBtn);

        Icons.IconView close = new Icons.IconView(ctx, Icons.Kind.CLOSE, ThemePalette.SHEET_TEXT_MUTED, 1.9f);
        int sz = ThemePalette.dp(ctx, 34);
        close.setClickable(true);
        close.setOnClickListener(v -> hide());
        header.addView(close, new LinearLayout.LayoutParams(sz, sz));
        panel.addView(header);

        ScrollView scroll = new ScrollView(ctx);
        scroll.setVerticalScrollBarEnabled(false);
        panel.addView(scroll, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));

        listContainer = new LinearLayout(ctx);
        listContainer.setOrientation(LinearLayout.VERTICAL);
        listContainer.setPadding(ThemePalette.dp(ctx, 14), 0, ThemePalette.dp(ctx, 14), ThemePalette.dp(ctx, 32));
        scroll.addView(listContainer);

        spring = new SpringPhysics.SpringRunner(1f, SpringPhysics.STIFFNESS_SHEET, SpringPhysics.DAMPING_SHEET);
        spring.setUpdateListener(p -> {
            float h = Math.max(panel.getHeight(), getResources().getDisplayMetrics().heightPixels);
            panel.setTranslationY(p * h);
            scrim.setAlpha(Math.max(0f, Math.min(1f, 1f - p)));
        });
        spring.setEndListener(() -> {
            if (!open) setVisibility(GONE);
        });
    }

    public boolean isOpen() {
        return open;
    }

    public void showHistory(List<BrowserState.Page> items, OnUrlClick onOpen, Runnable onClear) {
        titleView.setText("History");
        actionBtn.setVisibility(items.isEmpty() ? GONE : VISIBLE);
        actionBtn.setText("Clear");
        onHeaderAction = () -> {
            onClear.run();
            showHistory(items, onOpen, onClear);
        };
        listContainer.removeAllViews();
        if (items.isEmpty()) {
            addEmpty("No browsing history yet.");
        } else {
            LinearLayout card = makeCard();
            for (int i = 0; i < items.size(); i++) {
                BrowserState.Page p = items.get(i);
                addPageRow(card, p.title, p.url, () -> {
                    hide();
                    onOpen.onOpen(p.url);
                });
                if (i < items.size() - 1) addDivider(card);
            }
        }
        reveal();
    }

    public void showBookmarks(List<BrowserState.Page> items, String currentUrl, boolean isCurrentSaved,
                              OnUrlClick onOpen, Runnable onToggleCurrent) {
        titleView.setText("Bookmarks");
        boolean canToggle = currentUrl != null && !currentUrl.isEmpty() && !BrowserState.START_URL.equals(currentUrl);
        actionBtn.setVisibility(canToggle ? VISIBLE : GONE);
        actionBtn.setText(isCurrentSaved ? "Remove" : "+ Add");
        onHeaderAction = () -> {
            onToggleCurrent.run();
            hide();
        };
        listContainer.removeAllViews();
        if (items.isEmpty()) {
            addEmpty("No bookmarks saved.");
        } else {
            LinearLayout card = makeCard();
            for (int i = 0; i < items.size(); i++) {
                BrowserState.Page p = items.get(i);
                addPageRow(card, p.title, p.url, () -> {
                    hide();
                    onOpen.onOpen(p.url);
                });
                if (i < items.size() - 1) addDivider(card);
            }
        }
        reveal();
    }

    public void showDownloads(List<BrowserState.DownloadItem> items, OnUrlClick onOpen) {
        titleView.setText("Downloads");
        actionBtn.setVisibility(GONE);
        onHeaderAction = null;
        listContainer.removeAllViews();
        if (items.isEmpty()) {
            addEmpty("No downloads yet.");
        } else {
            LinearLayout card = makeCard();
            for (int i = 0; i < items.size(); i++) {
                BrowserState.DownloadItem d = items.get(i);
                addPageRow(card, d.filename, d.status + " · " + GLCore.displayHost(d.url), () -> {
                    hide();
                    onOpen.onOpen(d.url);
                });
                if (i < items.size() - 1) addDivider(card);
            }
        }
        reveal();
    }

    public void showSiteSettings(BrowserState state, SiteSettingsCallback cb) {
        titleView.setText("Site Settings");
        actionBtn.setVisibility(GONE);
        onHeaderAction = null;
        listContainer.removeAllViews();

        Context ctx = getContext();

        // New Tab Page customization card (History-first by default!)
        addSectionHeader("NEW TAB PAGE");
        LinearLayout ntpCard = makeCard();
        ToggleSwitchView histToggle = new ToggleSwitchView(ctx);
        histToggle.setChecked(state.showHistoryOnNewTab, false);
        histToggle.setOnToggleListener(cb::onToggleShowHistoryOnNewTab);
        addSwitchRow(ntpCard, "Show History on New Tab", histToggle);
        addDivider(ntpCard);

        ToggleSwitchView favToggle = new ToggleSwitchView(ctx);
        favToggle.setChecked(state.showFavoritesOnNewTab, false);
        favToggle.setOnToggleListener(cb::onToggleShowFavoritesOnNewTab);
        addSwitchRow(ntpCard, "Show Favorites on New Tab", favToggle);
        addDivider(ntpCard);

        ToggleSwitchView bottomClearToggle = new ToggleSwitchView(ctx);
        bottomClearToggle.setChecked(state.avoidBottomOverlap, false);
        bottomClearToggle.setOnToggleListener(cb::onToggleAvoidBottomOverlap);
        addSwitchRow(ntpCard, "Keep Page Controls Above Bar", bottomClearToggle);

        addSectionHeader("PRIVACY & RUNTIME");
        LinearLayout card = makeCard();
        ToggleSwitchView jsToggle = new ToggleSwitchView(ctx);
        jsToggle.setChecked(state.javascriptEnabled, false);
        jsToggle.setOnToggleListener(cb::onToggleJavaScript);
        addSwitchRow(card, "JavaScript", jsToggle);
        addDivider(card);

        addActionRow(card, "Hibernate Inactive Tabs", state.sleepingCount + " sleeping", () -> {
            cb.onHibernateInactive();
            hide();
        });
        addDivider(card);

        addActionRow(card, "Clear Cache & Cookies", "Free RAM", () -> {
            cb.onClearData();
            hide();
        });

        LinearLayout infoCard = makeCard();
        addInfoRow(infoCard, "Core Engine", GLCore.backendLabel());
        addDivider(infoCard);
        addInfoRow(infoCard, "WebView Pool", "Single live instance (15s sleep)");
        addDivider(infoCard);
        addInfoRow(infoCard, "Adblock Rules", "381 rules + 19 path tokens");
        addDivider(infoCard);
        addInfoRow(infoCard, "Blocked Trackers", String.valueOf(state.blockedTotal));

        // Desktop <-> Mobile SyncBundle JSON v2
        addSectionHeader("SYNC");
        LinearLayout syncCard = makeCard();
        addActionRow(syncCard, "Export Sync JSON", "gl-sync.json", () -> {
            cb.onExportSync();
            hide();
        });
        addDivider(syncCard);
        addActionRow(syncCard, "Import Sync JSON", "Replace spaces", () -> {
            cb.onImportSync();
            hide();
        });
        addDivider(syncCard);

        LinearLayout lanRow = new LinearLayout(ctx);
        lanRow.setOrientation(LinearLayout.VERTICAL);
        lanRow.setPadding(ThemePalette.dp(ctx, 18), ThemePalette.dp(ctx, 12), ThemePalette.dp(ctx, 18), ThemePalette.dp(ctx, 14));
        TextView lanLabel = new TextView(ctx);
        lanLabel.setText("PC LAN Sync URL");
        lanLabel.setTextColor(ThemePalette.SHEET_TEXT);
        lanLabel.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15f);
        lanRow.addView(lanLabel);

        LinearLayout lanBar = new LinearLayout(ctx);
        lanBar.setOrientation(LinearLayout.HORIZONTAL);
        lanBar.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout.LayoutParams lbLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lbLp.topMargin = ThemePalette.dp(ctx, 8);
        EditText urlInput = new EditText(ctx);
        urlInput.setHint("http://192.168.1.x:47821/sync?token=...");
        urlInput.setHintTextColor(0x66FFFFFF);
        urlInput.setTextColor(ThemePalette.SHEET_TEXT);
        urlInput.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13.5f);
        urlInput.setSingleLine(true);
        urlInput.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
        GradientDrawable inBg = new GradientDrawable();
        inBg.setColor(ThemePalette.SHEET_PILL);
        inBg.setCornerRadius(ThemePalette.dpf(ctx, 12));
        urlInput.setBackground(inBg);
        urlInput.setPadding(ThemePalette.dp(ctx, 12), ThemePalette.dp(ctx, 9), ThemePalette.dp(ctx, 12), ThemePalette.dp(ctx, 9));
        lanBar.addView(urlInput, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        TextView pullBtn = new TextView(ctx);
        pullBtn.setText("Pull");
        pullBtn.setTextColor(0xFFFFFFFF);
        pullBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13.5f);
        pullBtn.setTypeface(null, android.graphics.Typeface.BOLD);
        pullBtn.setGravity(Gravity.CENTER);
        GradientDrawable pbBg = new GradientDrawable();
        pbBg.setColor(ThemePalette.ACCENT_BLOOD);
        pbBg.setCornerRadius(ThemePalette.dpf(ctx, 12));
        pullBtn.setBackground(pbBg);
        pullBtn.setPadding(ThemePalette.dp(ctx, 16), ThemePalette.dp(ctx, 9), ThemePalette.dp(ctx, 16), ThemePalette.dp(ctx, 9));
        pullBtn.setClickable(true);
        pullBtn.setOnClickListener(v -> {
            String u = urlInput.getText().toString().trim();
            if (!u.isEmpty()) {
                cb.onPullLanSync(u);
                hide();
            }
        });
        LinearLayout.LayoutParams pLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        pLp.leftMargin = ThemePalette.dp(ctx, 8);
        lanBar.addView(pullBtn, pLp);

        lanRow.addView(lanBar, lbLp);
        syncCard.addView(lanRow);

        reveal();
    }

    private void reveal() {
        open = true;
        setVisibility(VISIBLE);
        bringToFront();
        spring.setParams(SpringPhysics.STIFFNESS_SHEET, SpringPhysics.DAMPING_SHEET);
        if (panel.getHeight() == 0) {
            spring.setImmediate(1f);
            post(() -> { if (open) spring.animateTo(0f); });
        } else {
            spring.animateTo(0f);
        }
    }

    public void hide() {
        if (!open) return;
        open = false;
        spring.setParams(SpringPhysics.STIFFNESS_DISMISS, SpringPhysics.DAMPING_DISMISS);
        spring.animateTo(1f);
    }

    private void addSectionHeader(String label) {
        TextView tv = new TextView(getContext());
        tv.setText(label);
        tv.setTextColor(ThemePalette.SHEET_TEXT_MUTED);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f);
        tv.setLetterSpacing(0.08f);
        tv.setPadding(ThemePalette.dp(getContext(), 8), ThemePalette.dp(getContext(), 4), 0, ThemePalette.dp(getContext(), 8));
        listContainer.addView(tv);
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
        lp.bottomMargin = ThemePalette.dp(ctx, 14);
        listContainer.addView(card, lp);
        return card;
    }

    private void addEmpty(String text) {
        TextView tv = new TextView(getContext());
        tv.setText(text);
        tv.setTextColor(ThemePalette.SHEET_TEXT_MUTED);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15f);
        tv.setGravity(Gravity.CENTER);
        tv.setPadding(0, ThemePalette.dp(getContext(), 48), 0, ThemePalette.dp(getContext(), 48));
        listContainer.addView(tv);
    }

    private void addPageRow(LinearLayout card, String title, String subtitle, Runnable action) {
        Context ctx = getContext();
        LinearLayout row = new LinearLayout(ctx);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(ThemePalette.dp(ctx, 16), ThemePalette.dp(ctx, 12), ThemePalette.dp(ctx, 16), ThemePalette.dp(ctx, 12));
        row.setClickable(true);
        row.setOnClickListener(v -> action.run());

        FaviconBadgeView badge = new FaviconBadgeView(ctx);
        badge.bind(GLCore.displayHost(subtitle), null);
        LinearLayout.LayoutParams bLp = new LinearLayout.LayoutParams(ThemePalette.dp(ctx, 28), ThemePalette.dp(ctx, 28));
        bLp.rightMargin = ThemePalette.dp(ctx, 12);
        row.addView(badge, bLp);

        LinearLayout texts = new LinearLayout(ctx);
        texts.setOrientation(LinearLayout.VERTICAL);
        TextView t = new TextView(ctx);
        t.setText(title == null || title.isEmpty() ? GLCore.displayHost(subtitle) : title);
        t.setTextColor(ThemePalette.SHEET_TEXT);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15.5f);
        t.setSingleLine(true);
        t.setEllipsize(TextUtils.TruncateAt.END);

        TextView s = new TextView(ctx);
        s.setText(subtitle);
        s.setTextColor(ThemePalette.SHEET_TEXT_MUTED);
        s.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        s.setSingleLine(true);
        s.setEllipsize(TextUtils.TruncateAt.MIDDLE);
        texts.addView(t);
        texts.addView(s);
        row.addView(texts, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        card.addView(row);
    }

    private void addSwitchRow(LinearLayout card, String label, ToggleSwitchView sw) {
        Context ctx = getContext();
        LinearLayout row = new LinearLayout(ctx);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(ThemePalette.dp(ctx, 18), 0, ThemePalette.dp(ctx, 14), 0);
        row.setClickable(true);
        row.setOnClickListener(v -> sw.performClick());
        TextView tv = new TextView(ctx);
        tv.setText(label);
        tv.setTextColor(ThemePalette.SHEET_TEXT);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15.5f);
        row.addView(tv, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        row.addView(sw);
        card.addView(row, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, ThemePalette.dp(ctx, 54)));
    }

    private void addActionRow(LinearLayout card, String label, String badge, Runnable action) {
        Context ctx = getContext();
        LinearLayout row = new LinearLayout(ctx);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(ThemePalette.dp(ctx, 18), 0, ThemePalette.dp(ctx, 18), 0);
        row.setClickable(true);
        row.setOnClickListener(v -> action.run());

        TextView tv = new TextView(ctx);
        tv.setText(label);
        tv.setTextColor(ThemePalette.SHEET_TEXT);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15.5f);
        row.addView(tv, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        TextView bv = new TextView(ctx);
        bv.setText(badge);
        bv.setTextColor(ThemePalette.SHEET_TEXT_MUTED);
        bv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13.5f);
        row.addView(bv);
        card.addView(row, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, ThemePalette.dp(ctx, 52)));
    }

    private void addInfoRow(LinearLayout card, String label, String val) {
        Context ctx = getContext();
        LinearLayout row = new LinearLayout(ctx);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(ThemePalette.dp(ctx, 18), 0, ThemePalette.dp(ctx, 18), 0);
        TextView tv = new TextView(ctx);
        tv.setText(label);
        tv.setTextColor(ThemePalette.SHEET_TEXT);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15f);
        row.addView(tv, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        TextView vv = new TextView(ctx);
        vv.setText(val);
        vv.setTextColor(ThemePalette.SHEET_TEXT_MUTED);
        vv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f);
        vv.setSingleLine(true);
        vv.setEllipsize(TextUtils.TruncateAt.END);
        row.addView(vv);
        card.addView(row, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, ThemePalette.dp(ctx, 48)));
    }

    private void addDivider(LinearLayout card) {
        Context ctx = getContext();
        View d = new View(ctx);
        d.setBackgroundColor(ThemePalette.SHEET_DIVIDER);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, Math.max(1, ThemePalette.dp(ctx, 0.7f)));
        lp.leftMargin = ThemePalette.dp(ctx, 18);
        lp.rightMargin = ThemePalette.dp(ctx, 18);
        card.addView(d, lp);
    }
}
