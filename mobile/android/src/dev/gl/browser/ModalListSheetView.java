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
 * Modal bottom sheet for History, Bookmarks, Downloads, and Settings.
 */
public final class ModalListSheetView extends FrameLayout {
    public interface OnUrlClick {
        void onOpen(String url);
    }

    public interface SiteSettingsCallback {
        void onSetAdblockLevel(int level);
        void onToggleCosmeticFilter(boolean enabled);
        void onToggleBlockRedirects(boolean enabled);
        void onToggleClickToPlay(boolean enabled);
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
        titleView.setText("Historial");
        actionBtn.setVisibility(items.isEmpty() ? GONE : VISIBLE);
        actionBtn.setText("Borrar");
        onHeaderAction = () -> {
            onClear.run();
            showHistory(items, onOpen, onClear);
        };
        listContainer.removeAllViews();
        if (items.isEmpty()) {
            addEmpty("Aún no hay historial.");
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
        titleView.setText("Marcadores");
        boolean canToggle = currentUrl != null && !currentUrl.isEmpty() && !BrowserState.START_URL.equals(currentUrl);
        actionBtn.setVisibility(canToggle ? VISIBLE : GONE);
        actionBtn.setText(isCurrentSaved ? "Quitar" : "+ Añadir");
        onHeaderAction = () -> {
            onToggleCurrent.run();
            hide();
        };
        listContainer.removeAllViews();
        if (items.isEmpty()) {
            addEmpty("Aún no hay marcadores.");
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

    public interface OnDownloadClick {
        void onOpen(BrowserState.DownloadItem item);
    }

    public void showDownloads(List<BrowserState.DownloadItem> items, OnDownloadClick onOpen) {
        titleView.setText("Descargas");
        actionBtn.setVisibility(GONE);
        onHeaderAction = null;
        listContainer.removeAllViews();
        if (items.isEmpty()) {
            addEmpty("Aún no hay descargas.");
        } else {
            LinearLayout card = makeCard();
            for (int i = 0; i < items.size(); i++) {
                BrowserState.DownloadItem d = items.get(i);
                addPageRow(card, d.filename, d.status + " · " + GLCore.displayHost(d.url), () -> {
                    hide();
                    onOpen.onOpen(d);
                });
                if (i < items.size() - 1) addDivider(card);
            }
        }
        reveal();
    }

    public void showSiteSettings(BrowserState state, SiteSettingsCallback cb) {
        titleView.setText("Ajustes");
        actionBtn.setVisibility(GONE);
        onHeaderAction = null;
        listContainer.removeAllViews();

        Context ctx = getContext();

        // New Tab Page customization card (History-first by default!)
        addSectionHeader("NUEVA PESTAÑA");
        LinearLayout ntpCard = makeCard();
        ToggleSwitchView histToggle = new ToggleSwitchView(ctx);
        histToggle.setChecked(state.showHistoryOnNewTab, false);
        histToggle.setOnToggleListener(cb::onToggleShowHistoryOnNewTab);
        addSwitchRow(ntpCard, "Mostrar historial", histToggle);
        addDivider(ntpCard);

        ToggleSwitchView favToggle = new ToggleSwitchView(ctx);
        favToggle.setChecked(state.showFavoritesOnNewTab, false);
        favToggle.setOnToggleListener(cb::onToggleShowFavoritesOnNewTab);
        addSwitchRow(ntpCard, "Mostrar favoritos", favToggle);

        addSectionHeader("NAVEGACIÓN");
        LinearLayout navigation = makeCard();

        ToggleSwitchView bottomClearToggle = new ToggleSwitchView(ctx);
        bottomClearToggle.setChecked(state.avoidBottomOverlap, false);
        bottomClearToggle.setOnToggleListener(cb::onToggleAvoidBottomOverlap);
        addSwitchRow(navigation, "Controles web sobre la barra", bottomClearToggle);

        addSectionHeader("PRIVACIDAD Y RENDIMIENTO");
        LinearLayout card = makeCard();
        int curTier = state.blocking ? Math.max(1, Math.min(2, state.adblockLevel)) : 0;
        addSegmentedRow(card, "Bloqueo de anuncios", new String[]{"Desactivado", "Normal", "Estricto"},
                curTier, cb::onSetAdblockLevel);
        addDivider(card);

        ToggleSwitchView cosToggle = new ToggleSwitchView(ctx);
        cosToggle.setChecked(state.cosmeticFilter, false);
        cosToggle.setOnToggleListener(cb::onToggleCosmeticFilter);
        addSwitchRow(card, "Ocultar huecos de anuncios", cosToggle);
        addDivider(card);

        ToggleSwitchView redirToggle = new ToggleSwitchView(ctx);
        redirToggle.setChecked(state.blockRedirects, false);
        redirToggle.setOnToggleListener(cb::onToggleBlockRedirects);
        addSwitchRow(card, "Bloquear redirecciones", redirToggle);
        addDivider(card);

        ToggleSwitchView ctpToggle = new ToggleSwitchView(ctx);
        ctpToggle.setChecked(state.clickToPlay, false);
        ctpToggle.setOnToggleListener(cb::onToggleClickToPlay);
        addSwitchRow(card, "Vídeos bajo demanda", ctpToggle);
        addDivider(card);

        ToggleSwitchView jsToggle = new ToggleSwitchView(ctx);
        jsToggle.setChecked(state.javascriptEnabled, false);
        jsToggle.setOnToggleListener(cb::onToggleJavaScript);
        addSwitchRow(card, "JavaScript", jsToggle);
        addDivider(card);

        addActionRow(card, "Suspender pestañas inactivas", state.sleepingCount + " en pausa", () -> {
            cb.onHibernateInactive();
            hide();
        });
        addDivider(card);

        addActionRow(card, "Borrar caché y cookies", "", () -> {
            cb.onClearData();
            hide();
        });

        LinearLayout infoCard = makeCard();
        addInfoRow(infoCard, "Motor", GLCore.backendLabel());
        addDivider(infoCard);
        addInfoRow(infoCard, "Páginas", "Una activa");
        addDivider(infoCard);
        addInfoRow(infoCard, "Bloqueo", AdScripts.RULES_SUMMARY);
        addDivider(infoCard);
        addInfoRow(infoCard, "Bloqueos", String.valueOf(state.blockedTotal));

        // Desktop <-> Mobile SyncBundle JSON v2
        addSectionHeader("SINCRONIZACIÓN");
        LinearLayout syncCard = makeCard();
        addActionRow(syncCard, "Exportar datos", "gl-sync.json", () -> {
            cb.onExportSync();
            hide();
        });
        addDivider(syncCard);
        addActionRow(syncCard, "Importar datos", "Reemplaza espacios", () -> {
            cb.onImportSync();
            hide();
        });
        addDivider(syncCard);

        LinearLayout lanRow = new LinearLayout(ctx);
        lanRow.setOrientation(LinearLayout.VERTICAL);
        lanRow.setPadding(ThemePalette.dp(ctx, 18), ThemePalette.dp(ctx, 12), ThemePalette.dp(ctx, 18), ThemePalette.dp(ctx, 14));
        TextView lanLabel = new TextView(ctx);
        lanLabel.setText("Dirección del PC en la red local");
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
        pullBtn.setText("Importar");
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

    private void addSegmentedRow(LinearLayout card, String label, String[] options, int selected,
                                 java.util.function.IntConsumer onSelect) {
        Context ctx = getContext();
        LinearLayout box = new LinearLayout(ctx);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(ThemePalette.dp(ctx, 18), ThemePalette.dp(ctx, 12), ThemePalette.dp(ctx, 18), ThemePalette.dp(ctx, 14));
        TextView tv = new TextView(ctx);
        tv.setText(label);
        tv.setTextColor(ThemePalette.SHEET_TEXT);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15.5f);
        box.addView(tv);

        LinearLayout bar = new LinearLayout(ctx);
        bar.setOrientation(LinearLayout.HORIZONTAL);
        GradientDrawable barBg = new GradientDrawable();
        barBg.setColor(ThemePalette.SHEET_PILL);
        barBg.setCornerRadius(ThemePalette.dpf(ctx, 12));
        bar.setBackground(barBg);
        int pad = ThemePalette.dp(ctx, 3);
        bar.setPadding(pad, pad, pad, pad);
        LinearLayout.LayoutParams bLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        bLp.topMargin = ThemePalette.dp(ctx, 8);

        TextView[] btns = new TextView[options.length];
        Runnable[] styleAll = new Runnable[1];
        int[] cur = new int[]{selected};
        styleAll[0] = () -> {
            for (int i = 0; i < btns.length; i++) {
                boolean on = i == cur[0];
                GradientDrawable bg = new GradientDrawable();
                bg.setColor(on ? ThemePalette.ACCENT_BLOOD : 0x00000000);
                bg.setCornerRadius(ThemePalette.dpf(ctx, 9));
                btns[i].setBackground(bg);
                btns[i].setTextColor(on ? 0xFFFFFFFF : ThemePalette.SHEET_TEXT_MUTED);
                btns[i].setTypeface(null, on ? android.graphics.Typeface.BOLD : android.graphics.Typeface.NORMAL);
            }
        };
        for (int i = 0; i < options.length; i++) {
            final int idx = i;
            TextView b = new TextView(ctx);
            b.setText(options[i]);
            b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f);
            b.setGravity(Gravity.CENTER);
            b.setPadding(ThemePalette.dp(ctx, 6), ThemePalette.dp(ctx, 8), ThemePalette.dp(ctx, 6), ThemePalette.dp(ctx, 8));
            b.setClickable(true);
            b.setOnClickListener(v -> {
                cur[0] = idx;
                styleAll[0].run();
                onSelect.accept(idx);
            });
            btns[i] = b;
            bar.addView(b, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        }
        styleAll[0].run();
        box.addView(bar, bLp);
        card.addView(box);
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
