package dev.gl.browser;

import android.annotation.SuppressLint;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Outline;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.drawable.GradientDrawable;
import android.text.TextUtils;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewConfiguration;
import android.view.ViewOutlineProvider;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

/**
 * Full-screen borderless dark Tab Switcher Deck:
 * - Minimal RAM status chip + Hibernate pill
 * - Space pills with crisp Desktop-aligned vector icons (NO colored dots, NO heavy double borders!)
 * - Compact Pinned Tabs strip
 * - 2-column Today Tabs grid with low-RAM RGB_565 thumbnails, sleep badge, and spring swipe-to-close
 * - Floating bottom bar with `Done` pill and `+` new tab circle
 */
public final class TabSwitcherView extends FrameLayout {
    public interface Listener {
        void onSelectTab(int spaceIdx, int tabIdx);
        void onCloseTab(int spaceIdx, int tabIdx);
        void onNewTab();
        void onSwitchSpace(int spaceIdx);
        void onAddSpace();
        void onHibernateInactive();
        void onTogglePin(int spaceIdx, int tabIdx);
        void onDone();
    }

    private final View scrim;
    private final LinearLayout contentRoot;
    private final TextView statusChipText;
    private final LinearLayout spacesRow;
    private final LinearLayout pinnedStripWrap;
    private final LinearLayout pinnedStrip;
    private final LinearLayout cardsGrid;
    private final LinearLayout bottomBar;

    private final SpringPhysics.SpringRunner deckSpring;
    private final int touchSlop;
    private Listener listener;
    private BrowserState state;
    private boolean open;

    public TabSwitcherView(Context ctx) {
        super(ctx);
        touchSlop = ViewConfiguration.get(ctx).getScaledTouchSlop();
        setVisibility(GONE);

        scrim = new View(ctx);
        scrim.setBackgroundColor(0xF508080B);
        addView(scrim, new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT));

        contentRoot = new LinearLayout(ctx);
        contentRoot.setOrientation(LinearLayout.VERTICAL);
        addView(contentRoot, new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT));

        // Top RAM status chip + Hibernate pill (borderless soft surfaces)
        LinearLayout topBar = new LinearLayout(ctx);
        topBar.setOrientation(LinearLayout.HORIZONTAL);
        topBar.setGravity(Gravity.CENTER_VERTICAL);
        topBar.setPadding(ThemePalette.dp(ctx, 14), ThemePalette.dp(ctx, 12), ThemePalette.dp(ctx, 14), ThemePalette.dp(ctx, 8));

        LinearLayout chip = new LinearLayout(ctx);
        chip.setOrientation(LinearLayout.HORIZONTAL);
        chip.setGravity(Gravity.CENTER_VERTICAL);
        chip.setBackground(makeRounded(ctx, 0xFF151519, 18));
        chip.setPadding(ThemePalette.dp(ctx, 12), ThemePalette.dp(ctx, 7), ThemePalette.dp(ctx, 12), ThemePalette.dp(ctx, 7));

        View dot = new View(ctx);
        GradientDrawable dotBg = new GradientDrawable();
        dotBg.setShape(GradientDrawable.OVAL);
        dotBg.setColor(ThemePalette.SHEET_TOGGLE_GREEN);
        dot.setBackground(dotBg);
        LinearLayout.LayoutParams dLp = new LinearLayout.LayoutParams(ThemePalette.dp(ctx, 6.5f), ThemePalette.dp(ctx, 6.5f));
        dLp.rightMargin = ThemePalette.dp(ctx, 8);
        chip.addView(dot, dLp);

        statusChipText = new TextView(ctx);
        statusChipText.setTextColor(0xFFD6D6DC);
        statusChipText.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        statusChipText.setSingleLine(true);
        statusChipText.setEllipsize(TextUtils.TruncateAt.END);
        chip.addView(statusChipText);
        topBar.addView(chip, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        TextView hibernateBtn = new TextView(ctx);
        hibernateBtn.setText("Hibernate");
        hibernateBtn.setTextColor(ThemePalette.SHEET_TEXT);
        hibernateBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f);
        hibernateBtn.setBackground(makeRounded(ctx, 0xFF1F1F25, 18));
        hibernateBtn.setPadding(ThemePalette.dp(ctx, 14), ThemePalette.dp(ctx, 7), ThemePalette.dp(ctx, 14), ThemePalette.dp(ctx, 7));
        hibernateBtn.setClickable(true);
        SpringPhysics.attachPressScale(hibernateBtn, 0.92f);
        hibernateBtn.setOnClickListener(v -> {
            performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
            if (listener != null) listener.onHibernateInactive();
        });
        LinearLayout.LayoutParams hLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        hLp.leftMargin = ThemePalette.dp(ctx, 8);
        topBar.addView(hibernateBtn, hLp);
        contentRoot.addView(topBar);

        // Spaces horizontal pills (vector icons, borderless)
        HorizontalScrollView spacesScroll = new HorizontalScrollView(ctx);
        spacesScroll.setHorizontalScrollBarEnabled(false);
        spacesRow = new LinearLayout(ctx);
        spacesRow.setOrientation(LinearLayout.HORIZONTAL);
        spacesRow.setPadding(ThemePalette.dp(ctx, 14), ThemePalette.dp(ctx, 6), ThemePalette.dp(ctx, 14), ThemePalette.dp(ctx, 12));
        spacesScroll.addView(spacesRow);
        contentRoot.addView(spacesScroll);

        // Scrollable deck body
        ScrollView bodyScroll = new ScrollView(ctx);
        bodyScroll.setVerticalScrollBarEnabled(false);
        bodyScroll.setOverScrollMode(OVER_SCROLL_NEVER);
        contentRoot.addView(bodyScroll, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));

        LinearLayout body = new LinearLayout(ctx);
        body.setOrientation(LinearLayout.VERTICAL);
        body.setPadding(ThemePalette.dp(ctx, 14), 0, ThemePalette.dp(ctx, 14), ThemePalette.dp(ctx, 96));
        bodyScroll.addView(body);

        // Pinned tabs compact strip
        pinnedStripWrap = new LinearLayout(ctx);
        pinnedStripWrap.setOrientation(LinearLayout.VERTICAL);
        pinnedStripWrap.addView(makeLabel(ctx, "PINNED"));
        HorizontalScrollView pinnedScroll = new HorizontalScrollView(ctx);
        pinnedScroll.setHorizontalScrollBarEnabled(false);
        pinnedStrip = new LinearLayout(ctx);
        pinnedStrip.setOrientation(LinearLayout.HORIZONTAL);
        pinnedStrip.setPadding(0, 0, 0, ThemePalette.dp(ctx, 12));
        pinnedScroll.addView(pinnedStrip);
        pinnedStripWrap.addView(pinnedScroll);
        body.addView(pinnedStripWrap);

        // Today tabs 2-column grid
        body.addView(makeLabel(ctx, "TODAY"));
        cardsGrid = new LinearLayout(ctx);
        cardsGrid.setOrientation(LinearLayout.VERTICAL);
        body.addView(cardsGrid);

        // Floating bottom bar
        bottomBar = new LinearLayout(ctx);
        bottomBar.setOrientation(LinearLayout.HORIZONTAL);
        bottomBar.setGravity(Gravity.CENTER_VERTICAL);
        bottomBar.setPadding(ThemePalette.dp(ctx, 18), ThemePalette.dp(ctx, 10), ThemePalette.dp(ctx, 18), ThemePalette.dp(ctx, 14));

        bottomBar.addView(new View(ctx), new LinearLayout.LayoutParams(ThemePalette.dp(ctx, 48), 1));
        bottomBar.addView(new View(ctx), new LinearLayout.LayoutParams(0, 1, 1f));

        TextView donePill = new TextView(ctx);
        donePill.setText("Done");
        donePill.setTextColor(0xFF0A0A0D);
        donePill.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15.5f);
        donePill.setTypeface(null, android.graphics.Typeface.BOLD);
        donePill.setGravity(Gravity.CENTER);
        donePill.setBackground(makeRounded(ctx, 0xFFF2F2F7, 24));
        donePill.setPadding(ThemePalette.dp(ctx, 28), 0, ThemePalette.dp(ctx, 28), 0);
        donePill.setClickable(true);
        SpringPhysics.attachPressScale(donePill, 0.92f);
        donePill.setOnClickListener(v -> {
            hide();
            if (listener != null) listener.onDone();
        });
        bottomBar.addView(donePill, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, ThemePalette.dp(ctx, 48)));

        bottomBar.addView(new View(ctx), new LinearLayout.LayoutParams(0, 1, 1f));

        FrameLayout plusCircle = new FrameLayout(ctx);
        GradientDrawable pBg = new GradientDrawable();
        pBg.setShape(GradientDrawable.OVAL);
        pBg.setColor(0xFF1F1F25);
        plusCircle.setBackground(pBg);
        plusCircle.setClickable(true);
        Icons.IconView plusIcon = new Icons.IconView(ctx, Icons.Kind.PLUS, 0xFFF2F2F7, 1.7f);
        int iSz = ThemePalette.dp(ctx, 22);
        plusCircle.addView(plusIcon, new FrameLayout.LayoutParams(iSz, iSz, Gravity.CENTER));
        SpringPhysics.attachPressScale(plusCircle, 0.91f);
        plusCircle.setOnClickListener(v -> {
            hide();
            if (listener != null) listener.onNewTab();
        });
        LayoutParams bLp = new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT, Gravity.BOTTOM);
        addView(bottomBar, bLp);
        bottomBar.addView(plusCircle, new LinearLayout.LayoutParams(ThemePalette.dp(ctx, 48), ThemePalette.dp(ctx, 48)));

        deckSpring = new SpringPhysics.SpringRunner(0f, SpringPhysics.STIFFNESS_SNAPPY, 34f);
        deckSpring.setUpdateListener(p -> {
            scrim.setAlpha(Math.max(0f, Math.min(1f, p)));
            contentRoot.setAlpha(Math.max(0f, Math.min(1f, p * 1.15f)));
            float sc = 0.93f + 0.07f * p;
            contentRoot.setScaleX(sc);
            contentRoot.setScaleY(sc);
            bottomBar.setTranslationY((1f - p) * ThemePalette.dpf(ctx, 36));
            bottomBar.setAlpha(Math.max(0f, Math.min(1f, p)));
        });
        deckSpring.setEndListener(() -> {
            if (!open) setVisibility(GONE);
        });
    }

    public void setListener(Listener listener) {
        this.listener = listener;
    }

    public void applyInsets(int topPx, int bottomPx) {
        contentRoot.setPadding(0, topPx, 0, 0);
        bottomBar.setPadding(
                ThemePalette.dp(getContext(), 18),
                ThemePalette.dp(getContext(), 10),
                ThemePalette.dp(getContext(), 18),
                ThemePalette.dp(getContext(), 12) + bottomPx);
    }

    public boolean isOpen() {
        return open;
    }

    public void show(BrowserState state) {
        this.state = state;
        rebuild();
        open = true;
        setVisibility(VISIBLE);
        bringToFront();
        deckSpring.animateTo(1f);
    }

    public void refresh() {
        if (open && state != null) rebuild();
    }

    public void hide() {
        if (!open) return;
        open = false;
        deckSpring.animateTo(0f);
    }

    private void rebuild() {
        if (state == null) return;
        Context ctx = getContext();
        state.recomputeSleeping();
        statusChipText.setText("1 active · " + state.sleepingCount + " sleeping · " + state.blockedTotal + " blocked");

        // Spaces pills with crisp vector icons (NO colored circles, NO double borders)
        spacesRow.removeAllViews();
        for (int i = 0; i < state.spaces.size(); i++) {
            BrowserState.Space sp = state.spaces.get(i);
            boolean active = i == state.currentSpace;
            final int spaceIdx = i;
            LinearLayout pill = new LinearLayout(ctx);
            pill.setOrientation(LinearLayout.HORIZONTAL);
            pill.setGravity(Gravity.CENTER_VERTICAL);
            pill.setBackground(makeRounded(ctx, active ? 0xFFF2F2F7 : 0xFF17171C, 18));
            pill.setPadding(ThemePalette.dp(ctx, 12), ThemePalette.dp(ctx, 7), ThemePalette.dp(ctx, 13), ThemePalette.dp(ctx, 7));
            pill.setClickable(true);
            SpringPhysics.attachPressScale(pill, 0.93f);
            pill.setOnClickListener(v -> {
                if (listener != null) listener.onSwitchSpace(spaceIdx);
                rebuild();
            });

            int iconColor = active ? 0xFF0E0E12 : 0xFFB0B0BA;
            Icons.IconView spaceIcon = new Icons.IconView(ctx, Icons.spaceIconKind(sp.icon), iconColor, 1.55f);
            int iconSz = ThemePalette.dp(ctx, 15);
            LinearLayout.LayoutParams iLp = new LinearLayout.LayoutParams(iconSz, iconSz);
            iLp.rightMargin = ThemePalette.dp(ctx, 6);
            pill.addView(spaceIcon, iLp);

            TextView name = new TextView(ctx);
            name.setText(sp.name);
            name.setTextColor(active ? 0xFF0A0A0D : ThemePalette.SHEET_TEXT);
            name.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13.5f);
            name.setTypeface(null, active ? android.graphics.Typeface.BOLD : android.graphics.Typeface.NORMAL);
            pill.addView(name);

            TextView count = new TextView(ctx);
            count.setText(String.valueOf(sp.tabs.size()));
            count.setTextColor(active ? 0x800A0A0D : 0x7AFFFFFF);
            count.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f);
            LinearLayout.LayoutParams cLp = new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
            cLp.leftMargin = ThemePalette.dp(ctx, 6);
            pill.addView(count, cLp);

            LinearLayout.LayoutParams pLp = new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
            pLp.rightMargin = ThemePalette.dp(ctx, 8);
            spacesRow.addView(pill, pLp);
        }

        if (state.spaces.size() < 9) {
            FrameLayout addSpace = new FrameLayout(ctx);
            addSpace.setBackground(makeRounded(ctx, 0xFF17171C, 18));
            addSpace.setClickable(true);
            Icons.IconView plus = new Icons.IconView(ctx, Icons.Kind.PLUS, ThemePalette.SHEET_TEXT, 1.6f);
            int psz = ThemePalette.dp(ctx, 15);
            addSpace.addView(plus, new LayoutParams(psz, psz, Gravity.CENTER));
            SpringPhysics.attachPressScale(addSpace, 0.90f);
            addSpace.setOnClickListener(v -> {
                if (listener != null) listener.onAddSpace();
                rebuild();
            });
            spacesRow.addView(addSpace, new LinearLayout.LayoutParams(ThemePalette.dp(ctx, 36), ThemePalette.dp(ctx, 34)));
        }

        // Pinned strip (borderless soft chips)
        BrowserState.Space activeSpace = state.activeSpace();
        pinnedStrip.removeAllViews();
        int pinnedCount = 0;
        for (int i = 0; i < activeSpace.tabs.size(); i++) {
            BrowserState.Tab t = activeSpace.tabs.get(i);
            if (!t.pinned) continue;
            pinnedCount++;
            final int ti = i;
            final int si = state.currentSpace;
            LinearLayout chip = new LinearLayout(ctx);
            chip.setOrientation(LinearLayout.HORIZONTAL);
            chip.setGravity(Gravity.CENTER_VERTICAL);
            boolean isSel = (i == activeSpace.selected);
            chip.setBackground(makeRounded(ctx, isSel ? 0xFF282830 : 0xFF16161B, 14));
            chip.setPadding(ThemePalette.dp(ctx, 10), ThemePalette.dp(ctx, 8), ThemePalette.dp(ctx, 12), ThemePalette.dp(ctx, 8));
            chip.setClickable(true);
            SpringPhysics.attachPressScale(chip, 0.93f);
            chip.setOnClickListener(v -> {
                hide();
                if (listener != null) listener.onSelectTab(si, ti);
            });

            FaviconBadgeView fav = new FaviconBadgeView(ctx);
            fav.bind(GLCore.displayHost(t.url), t.favicon);
            LinearLayout.LayoutParams fLp = new LinearLayout.LayoutParams(ThemePalette.dp(ctx, 18), ThemePalette.dp(ctx, 18));
            fLp.rightMargin = ThemePalette.dp(ctx, 8);
            chip.addView(fav, fLp);

            TextView tv = new TextView(ctx);
            tv.setText(t.title.isEmpty() ? GLCore.displayHost(t.url) : t.title);
            tv.setTextColor(ThemePalette.SHEET_TEXT);
            tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f);
            tv.setMaxLines(1);
            tv.setEllipsize(TextUtils.TruncateAt.END);
            chip.addView(tv);

            LinearLayout.LayoutParams cLp = new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
            cLp.rightMargin = ThemePalette.dp(ctx, 8);
            pinnedStrip.addView(chip, cLp);
        }
        pinnedStripWrap.setVisibility(pinnedCount > 0 ? VISIBLE : GONE);

        // 2-column Today cards
        cardsGrid.removeAllViews();
        LinearLayout row = null;
        int col = 0;
        for (int i = 0; i < activeSpace.tabs.size(); i++) {
            BrowserState.Tab t = activeSpace.tabs.get(i);
            if (col % 2 == 0) {
                row = new LinearLayout(ctx);
                row.setOrientation(LinearLayout.HORIZONTAL);
                LinearLayout.LayoutParams rLp = new LinearLayout.LayoutParams(
                        LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
                rLp.bottomMargin = ThemePalette.dp(ctx, 12);
                cardsGrid.addView(row, rLp);
            }
            View card = buildTabCard(ctx, state.currentSpace, i, t, i == activeSpace.selected, activeSpace.accent);
            LinearLayout.LayoutParams cLp = new LinearLayout.LayoutParams(0, ThemePalette.dp(ctx, 212), 1f);
            if (col % 2 == 0) cLp.rightMargin = ThemePalette.dp(ctx, 6);
            else cLp.leftMargin = ThemePalette.dp(ctx, 6);
            row.addView(card, cLp);
            col++;
        }
        if (col % 2 == 1 && row != null) {
            LinearLayout.LayoutParams fLp = new LinearLayout.LayoutParams(0, 1, 1f);
            fLp.leftMargin = ThemePalette.dp(ctx, 6);
            row.addView(new View(ctx), fLp);
        }
    }

    @SuppressLint("ClickableViewAccessibility")
    private View buildTabCard(Context ctx, int spaceIdx, int tabIdx, BrowserState.Tab tab, boolean isActive, int spaceAccent) {
        FrameLayout card = new FrameLayout(ctx);
        float r = ThemePalette.dpf(ctx, 20);
        GradientDrawable cardBg = new GradientDrawable();
        cardBg.setColor(tab.pageIsLight ? 0xFFF4F4F6 : 0xFF141418);
        cardBg.setCornerRadius(r);
        if (isActive) {
            // Subtle single accent highlight for active tab only; inactive cards stay cleanly borderless
            cardBg.setStroke(ThemePalette.dp(ctx, 1.5f), 0xCCF2F2F7);
        }
        card.setBackground(cardBg);
        card.setElevation(ThemePalette.dpf(ctx, isActive ? 6f : 2f));
        card.setClipToOutline(true);
        card.setOutlineProvider(new ViewOutlineProvider() {
            @Override
            public void getOutline(View view, Outline outline) {
                outline.setRoundRect(0, 0, view.getWidth(), view.getHeight(), r);
            }
        });

        if (tab.thumbnail != null && !tab.thumbnail.isRecycled()) {
            ImageView iv = new ImageView(ctx);
            iv.setScaleType(ImageView.ScaleType.CENTER_CROP);
            iv.setImageBitmap(tab.thumbnail);
            card.addView(iv, new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT));
        } else {
            card.addView(new PlaceholderPreview(ctx, tab.url, tab.pageIsLight),
                    new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT));
        }

        // Bottom gradient metadata overlay
        LinearLayout metaBar = new LinearLayout(ctx);
        metaBar.setOrientation(LinearLayout.HORIZONTAL);
        metaBar.setGravity(Gravity.CENTER_VERTICAL);
        GradientDrawable grad = new GradientDrawable(
                GradientDrawable.Orientation.TOP_BOTTOM,
                new int[]{0x00000000, 0xCC0A0A0D, 0xEE0A0A0D});
        metaBar.setBackground(grad);
        metaBar.setPadding(ThemePalette.dp(ctx, 10), ThemePalette.dp(ctx, 26), ThemePalette.dp(ctx, 8), ThemePalette.dp(ctx, 10));

        FaviconBadgeView fav = new FaviconBadgeView(ctx);
        fav.bind(GLCore.displayHost(tab.url), tab.favicon);
        LinearLayout.LayoutParams fLp = new LinearLayout.LayoutParams(ThemePalette.dp(ctx, 18), ThemePalette.dp(ctx, 18));
        fLp.rightMargin = ThemePalette.dp(ctx, 7);
        metaBar.addView(fav, fLp);

        LinearLayout texts = new LinearLayout(ctx);
        texts.setOrientation(LinearLayout.VERTICAL);
        TextView title = new TextView(ctx);
        title.setText(tab.title == null || tab.title.isEmpty() ? GLCore.displayHost(tab.url) : tab.title);
        title.setTextColor(Color.WHITE);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        title.setSingleLine(true);
        title.setEllipsize(TextUtils.TruncateAt.END);
        TextView dom = new TextView(ctx);
        dom.setText(GLCore.displayHost(tab.url));
        dom.setTextColor(0xB8FFFFFF);
        dom.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10.5f);
        dom.setSingleLine(true);
        dom.setEllipsize(TextUtils.TruncateAt.END);
        texts.addView(title);
        texts.addView(dom);
        metaBar.addView(texts, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        card.addView(metaBar, new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT, Gravity.BOTTOM));

        // Top-left hibernated moon badge (borderless soft pill)
        if (tab.hibernated && !isActive) {
            LinearLayout sleepPill = new LinearLayout(ctx);
            sleepPill.setOrientation(LinearLayout.HORIZONTAL);
            sleepPill.setGravity(Gravity.CENTER_VERTICAL);
            sleepPill.setBackground(makeRounded(ctx, 0xCC121216, 12));
            sleepPill.setPadding(ThemePalette.dp(ctx, 6), ThemePalette.dp(ctx, 3), ThemePalette.dp(ctx, 7), ThemePalette.dp(ctx, 3));
            Icons.IconView moon = new Icons.IconView(ctx, Icons.Kind.MOON, 0xFFB8C4FF, 1.5f);
            LinearLayout.LayoutParams mLp = new LinearLayout.LayoutParams(ThemePalette.dp(ctx, 11), ThemePalette.dp(ctx, 11));
            mLp.rightMargin = ThemePalette.dp(ctx, 3);
            sleepPill.addView(moon, mLp);
            TextView zzz = new TextView(ctx);
            zzz.setText("Sleep");
            zzz.setTextColor(0xFFD5DCFF);
            zzz.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);
            sleepPill.addView(zzz);
            LayoutParams sLp = new LayoutParams(LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT, Gravity.TOP | Gravity.START);
            sLp.topMargin = ThemePalette.dp(ctx, 8);
            sLp.leftMargin = ThemePalette.dp(ctx, 8);
            card.addView(sleepPill, sLp);
        }

        // Top-right close button
        FrameLayout closeWrap = new FrameLayout(ctx);
        GradientDrawable cBg = new GradientDrawable();
        cBg.setShape(GradientDrawable.OVAL);
        cBg.setColor(0xB818181C);
        closeWrap.setBackground(cBg);
        Icons.IconView closeIcon = new Icons.IconView(ctx, Icons.Kind.CLOSE, Color.WHITE, 2f);
        closeWrap.addView(closeIcon, new LayoutParams(ThemePalette.dp(ctx, 13), ThemePalette.dp(ctx, 13), Gravity.CENTER));
        closeWrap.setClickable(true);
        closeWrap.setOnClickListener(v -> {
            performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
            if (listener != null) listener.onCloseTab(spaceIdx, tabIdx);
            rebuild();
        });
        LayoutParams xLp = new LayoutParams(ThemePalette.dp(ctx, 24), ThemePalette.dp(ctx, 24), Gravity.TOP | Gravity.END);
        xLp.topMargin = ThemePalette.dp(ctx, 8);
        xLp.rightMargin = ThemePalette.dp(ctx, 8);
        card.addView(closeWrap, xLp);

        // Swipe-to-close with spring settle
        final float[] downX = {0f};
        final float[] downY = {0f};
        final boolean[] swiping = {false};
        final SpringPhysics.SpringRunner swipeSpring = new SpringPhysics.SpringRunner(0f, 420f, 32f);
        swipeSpring.setUpdateListener(tx -> {
            card.setTranslationX(tx);
            float w = Math.max(1f, card.getWidth());
            card.setAlpha(Math.max(0.15f, 1f - Math.abs(tx) / (w * 1.1f)));
            card.setRotation(tx * 0.04f);
        });

        card.setOnTouchListener((v, e) -> {
            switch (e.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    downX[0] = e.getRawX();
                    downY[0] = e.getRawY();
                    swiping[0] = false;
                    swipeSpring.cancel();
                    return true;
                case MotionEvent.ACTION_MOVE: {
                    float dx = e.getRawX() - downX[0];
                    float dy = e.getRawY() - downY[0];
                    if (!swiping[0] && Math.abs(dx) > touchSlop && Math.abs(dx) > Math.abs(dy) * 1.4f) {
                        swiping[0] = true;
                        getParent().requestDisallowInterceptTouchEvent(true);
                    }
                    if (swiping[0]) {
                        swipeSpring.setImmediate(dx);
                    }
                    return swiping[0];
                }
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL: {
                    float dx = e.getRawX() - downX[0];
                    float dy = e.getRawY() - downY[0];
                    if (swiping[0] && e.getActionMasked() == MotionEvent.ACTION_UP && Math.abs(dx) > card.getWidth() * 0.42f) {
                        float dir = dx > 0 ? 1f : -1f;
                        swipeSpring.setEndListener(() -> {
                            if (listener != null) listener.onCloseTab(spaceIdx, tabIdx);
                            rebuild();
                        });
                        swipeSpring.animateTo(dir * card.getWidth() * 1.4f);
                    } else if (swiping[0]) {
                        swipeSpring.setEndListener(null);
                        swipeSpring.animateTo(0f);
                    } else if (e.getActionMasked() == MotionEvent.ACTION_UP && Math.hypot(dx, dy) < touchSlop * 2f) {
                        hide();
                        if (listener != null) listener.onSelectTab(spaceIdx, tabIdx);
                    }
                    return true;
                }
            }
            return false;
        });

        return card;
    }

    private TextView makeLabel(Context ctx, String text) {
        TextView tv = new TextView(ctx);
        tv.setText(text);
        tv.setTextColor(ThemePalette.SHEET_TEXT_MUTED);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f);
        tv.setLetterSpacing(0.08f);
        tv.setPadding(ThemePalette.dp(ctx, 2), ThemePalette.dp(ctx, 6), 0, ThemePalette.dp(ctx, 8));
        return tv;
    }

    private static GradientDrawable makeRounded(Context ctx, int bg, float radiusDp) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(bg);
        d.setCornerRadius(ThemePalette.dpf(ctx, radiusDp));
        return d;
    }

    private static final class PlaceholderPreview extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final boolean light;
        private final String host;

        PlaceholderPreview(Context ctx, String url, boolean light) {
            super(ctx);
            this.light = light;
            this.host = GLCore.displayHost(url);
        }

        @Override
        protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight();
            paint.setColor(light ? 0xFFFBFBFD : 0xFF0E0E12);
            c.drawRect(0, 0, w, h, paint);

            boolean isHome = "New Tab".equals(host);
            if (isHome) {
                // Minimal GL-browser Start Page wireframe (wordmark + search pill + history lines)
                paint.setColor(0xD8F2F2F7);
                paint.setTextAlign(Paint.Align.CENTER);
                paint.setTextSize(Math.min(w, h) * 0.14f);
                paint.setTypeface(android.graphics.Typeface.create(android.graphics.Typeface.SANS_SERIF, android.graphics.Typeface.BOLD));
                c.drawText("GL-browser", w * 0.5f, h * 0.30f, paint);

                paint.setColor(0x18FFFFFF);
                float pr = ThemePalette.dpf(getContext(), 7);
                c.drawRoundRect(new RectF(w * 0.15f, h * 0.38f, w * 0.85f, h * 0.455f), pr, pr, paint);

                float pad = w * 0.15f;
                float r = ThemePalette.dpf(getContext(), 3);
                paint.setColor(0x12FFFFFF);
                for (int i = 0; i < 3; i++) {
                    float y = h * (0.53f + i * 0.085f);
                    c.drawRoundRect(new RectF(pad, y, w - pad * 1.2f, y + h * 0.036f), r, r, paint);
                }
                return;
            }

            paint.setColor(light ? 0x14000000 : 0x16FFFFFF);
            float pad = w * 0.12f;
            float r = ThemePalette.dpf(getContext(), 4);
            c.drawRoundRect(new RectF(pad, h * 0.24f, w * 0.68f, h * 0.30f), r, r, paint);
            paint.setColor(light ? 0x10000000 : 0x12FFFFFF);
            c.drawRoundRect(new RectF(pad, h * 0.35f, w - pad, h * 0.39f), r, r, paint);
            c.drawRoundRect(new RectF(pad, h * 0.42f, w - pad * 1.4f, h * 0.46f), r, r, paint);
            c.drawRoundRect(new RectF(pad, h * 0.52f, w - pad, h * 0.64f), r * 1.5f, r * 1.5f, paint);
        }
    }
}
