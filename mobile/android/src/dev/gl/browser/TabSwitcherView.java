package dev.gl.browser;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Path;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.ViewTreeObserver;
import android.view.animation.PathInterpolator;
import android.widget.PopupWindow;
import android.graphics.Color;
import android.graphics.Matrix;
import android.graphics.drawable.GradientDrawable;
import android.text.TextUtils;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.HapticFeedbackConstants;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

/** Horizontal tab carousel or an optional two-column overview. */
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

    private final TabBackdrop scrim;
    private final LinearLayout topBar;
    private final Icons.IconView spaceIcon;
    private final TextView counter;
    private final TabStrip strip;
    private final PreviewMotion motion;
    private final LinearLayout spaceButton;
    private int[] accents;
    private int lastIndex = -1;
    private View pageView;
    private final LinearLayout contentRoot;
    private final TextView heading;
    private final LinearLayout pinnedStripWrap;
    private final LinearLayout pinnedStrip;
    private final LinearLayout cardsGrid;
    private final GridScroll bodyScroll;
    private final TabCarousel carousel;
    private final TextView donePill;
    private final Icons.IconView layoutIcon;
    private boolean grid;
    private int focusIndex;
    private final LinearLayout bottomBar;

    private final SpringPhysics.SpringRunner deckSpring;
    private Listener listener;
    private BrowserState state;
    private boolean open;

    public TabSwitcherView(Context ctx) {
        super(ctx);
        setVisibility(GONE);
        setClickable(true);
        motion = new PreviewMotion(ctx);
        grid = ctx.getSharedPreferences("gl_prefs", Context.MODE_PRIVATE).getBoolean("tabs_grid", false);

        scrim = new TabBackdrop(ctx);
        addView(scrim, new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT));

        contentRoot = new LinearLayout(ctx);
        contentRoot.setOrientation(LinearLayout.VERTICAL);
        addView(contentRoot, new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT));

        topBar = new LinearLayout(ctx);
        topBar.setGravity(Gravity.CENTER_VERTICAL);
        topBar.setPadding(dp(18), dp(6), dp(14), 0);
        contentRoot.addView(topBar);

        spaceButton = new LinearLayout(ctx);
        spaceButton.setGravity(Gravity.CENTER_VERTICAL);
        spaceIcon = new Icons.IconView(ctx, Icons.Kind.SPACE_HOME, 0xFFD8CCFF, 1.85f);
        spaceButton.addView(spaceIcon, dp(25), dp(25));
        heading = new TextView(ctx);
        heading.setTextColor(0xFFF9F7FF);
        heading.setTextSize(TypedValue.COMPLEX_UNIT_SP, 21);
        heading.setSingleLine(true);
        heading.setEllipsize(TextUtils.TruncateAt.END);
        heading.setTypeface(null, android.graphics.Typeface.BOLD);
        heading.setPadding(dp(9), 0, dp(5), 0);
        spaceButton.addView(heading, new LinearLayout.LayoutParams(
                LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT, 1));
        spaceButton.addView(new Icons.IconView(ctx, Icons.Kind.CHEVRON_DOWN, 0xCCF1EDFF, 1.8f), dp(20), dp(20));
        topBar.addView(spaceButton, new LinearLayout.LayoutParams(LayoutParams.WRAP_CONTENT, dp(50)));
        // Constrain the label on small devices without making the whole header clickable.
        topBar.addOnLayoutChangeListener((v,l,t,r,b,ol,ot,or,ob) -> {
            int max = Math.max(dp(48), r - l - dp(218));
            if (heading.getMaxWidth() != max) heading.setMaxWidth(max);
        });
        SpringPhysics.attachPressScale(spaceButton, .96f);
        spaceButton.setOnClickListener(v -> showSpaces());

        counter = new TextView(ctx);
        counter.setGravity(Gravity.END | Gravity.CENTER_VERTICAL);
        counter.setTextSize(14);
        counter.setTextColor(0xFFD0CBDF);
        counter.setPadding(0, 0, dp(12), 0);
        counter.setSingleLine(true);
        topBar.addView(counter, new LinearLayout.LayoutParams(0, dp(48), 1f));

        FrameLayout sleep = new FrameLayout(ctx);
        sleep.setContentDescription("Suspender pestañas inactivas");
        sleep.setTooltipText("Suspender pestañas inactivas");
        sleep.addView(new Icons.IconView(ctx, Icons.Kind.MOON, 0xFFDDD6F6, 1.6f),
                new LayoutParams(dp(29), dp(29), Gravity.CENTER));
        SpringPhysics.attachPressScale(sleep, .88f);
        sleep.setOnClickListener(v -> {
            performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
            if (listener != null) listener.onHibernateInactive();
        });
        topBar.addView(sleep, dp(44), dp(48));

        // Scrollable deck body
        bodyScroll = new GridScroll(ctx);
        bodyScroll.setVerticalScrollBarEnabled(false);
        bodyScroll.setOverScrollMode(OVER_SCROLL_NEVER);
        contentRoot.addView(bodyScroll, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));

        carousel = new TabCarousel(ctx, new TabCarousel.Adapter() {
            @Override public View card(int index) {
                BrowserState.Space space = state.activeSpace();
                return buildTabCard(ctx, state.currentSpace, index, space.tabs.get(index), index == space.selected);
            }

            @Override public void position(float page, int index) {
                updatePosition(page, index);
            }

            @Override public void close(int index) {
                closeCard(state.currentSpace, state.activeSpace().tabs.get(index));
            }
        });
        contentRoot.addView(carousel, new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, 0, 1f));

        // Pinned tabs compact strip
        pinnedStripWrap = new LinearLayout(ctx);
        pinnedStripWrap.setOrientation(LinearLayout.VERTICAL);
        pinnedStripWrap.addView(makeLabel(ctx, "FIJADAS"));
        HorizontalScrollView pinnedScroll = new HorizontalScrollView(ctx);
        pinnedScroll.setHorizontalScrollBarEnabled(false);
        pinnedStrip = new LinearLayout(ctx);
        pinnedStrip.setOrientation(LinearLayout.HORIZONTAL);
        pinnedStrip.setPadding(0, 0, 0, ThemePalette.dp(ctx, 12));
        pinnedScroll.addView(pinnedStrip);
        pinnedStripWrap.addView(pinnedScroll);
        contentRoot.addView(pinnedStripWrap, contentRoot.indexOfChild(bodyScroll));
        pinnedStripWrap.setPadding(ThemePalette.dp(ctx, 14), 0, ThemePalette.dp(ctx, 14), 0);

        cardsGrid = new LinearLayout(ctx);
        cardsGrid.setOrientation(LinearLayout.VERTICAL);
        bodyScroll.addView(cardsGrid, new ScrollView.LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT));

        // A single row for changing layout, scrubbing tabs and creating a tab.
        bottomBar = new LinearLayout(ctx);
        bottomBar.setOrientation(LinearLayout.HORIZONTAL);
        bottomBar.setGravity(Gravity.CENTER_VERTICAL);
        bottomBar.setPadding(dp(18), dp(4), dp(18), dp(12));

        FrameLayout layoutButton = new FrameLayout(ctx);
        layoutButton.setBackground(makeRounded(ctx, 0x18FFFFFF, 24));
        layoutIcon = new Icons.IconView(ctx, Icons.Kind.GRID, ThemePalette.SHEET_TEXT, 1.8f);
        int layoutSize = ThemePalette.dp(ctx, 24);
        layoutButton.addView(layoutIcon, new LayoutParams(layoutSize, layoutSize, Gravity.CENTER));
        SpringPhysics.attachPressScale(layoutButton, .91f);
        layoutButton.setOnClickListener(v -> {
            int index = focusedTab();
            View source = previewAt(index);
            motion.capture(source, state.activeSpace().tabs.get(index).thumbnail);
            grid = !grid;
            ctx.getSharedPreferences("gl_prefs", Context.MODE_PRIVATE).edit().putBoolean("tabs_grid", grid).apply();
            performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
            layoutCards(index);
            View incoming = grid ? bodyScroll : carousel;
            incoming.setAlpha(0f);
            incoming.animate().alpha(1f).setDuration(240).start();
            layoutIcon.setRotation(grid ? -45 : 45);
            layoutIcon.animate().rotation(0).setDuration(240).start();
            motion.toPreview(index);
        });
        int buttonSize = ThemePalette.dp(ctx, 48);
        bottomBar.addView(layoutButton, new LinearLayout.LayoutParams(buttonSize, buttonSize));
        strip = new TabStrip(ctx, carousel);
        LinearLayout.LayoutParams rail = new LinearLayout.LayoutParams(0, dp(60), 1f);
        rail.leftMargin = rail.rightMargin = dp(12);
        bottomBar.addView(strip, rail);

        donePill = new TextView(ctx);
        donePill.setTextColor(0xFFF2F0FF);
        donePill.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15.5f);
        donePill.setTypeface(null, android.graphics.Typeface.BOLD);
        donePill.setGravity(Gravity.CENTER);
        donePill.setBackground(makeRounded(ctx, 0x18FFFFFF, 24));
        donePill.setPadding(ThemePalette.dp(ctx, 28), 0, ThemePalette.dp(ctx, 28), 0);
        donePill.setClickable(true);
        SpringPhysics.attachPressScale(donePill, 0.92f);
        donePill.setOnClickListener(v -> {
            hide();
            if (listener != null) listener.onDone();
        });
        LinearLayout.LayoutParams done = new LinearLayout.LayoutParams(0, dp(48), 1f);
        done.leftMargin = done.rightMargin = dp(24);
        bottomBar.addView(donePill, done);

        FrameLayout plusCircle = new FrameLayout(ctx);
        GradientDrawable pBg = new GradientDrawable();
        pBg.setShape(GradientDrawable.OVAL);
        pBg.setColors(new int[]{0xFFF1E9FF, 0xFFBDA5FF});
        plusCircle.setBackground(pBg);
        plusCircle.setClickable(true);
        Icons.IconView plusIcon = new Icons.IconView(ctx, Icons.Kind.PLUS, 0xFF211637, 2.1f);
        int iSz = ThemePalette.dp(ctx, 26);
        plusCircle.addView(plusIcon, new FrameLayout.LayoutParams(iSz, iSz, Gravity.CENTER));
        SpringPhysics.attachPressScale(plusCircle, 0.91f);
        plusCircle.setOnClickListener(v -> {
            hide();
            if (listener != null) listener.onNewTab();
        });
        plusCircle.setContentDescription("Nueva pestaña");
        contentRoot.addView(bottomBar);
        bottomBar.addView(plusCircle, new LinearLayout.LayoutParams(ThemePalette.dp(ctx, 48), ThemePalette.dp(ctx, 48)));

        addView(motion, new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT));
        deckSpring = new SpringPhysics.SpringRunner(0f, SpringPhysics.STIFFNESS_SNAPPY, 34f);
        deckSpring.setUpdateListener(p -> {
            scrim.setAlpha(Math.max(0f, Math.min(1f, p)));
            contentRoot.setAlpha(Math.max(0f, Math.min(1f, p * 1.15f)));
            topBar.setTranslationY((p - 1f) * dp(28));
            bottomBar.setTranslationY((1f - p) * ThemePalette.dpf(ctx, 36));
            bottomBar.setAlpha(Math.max(0f, Math.min(1f, p)));
        });
        deckSpring.setImmediate(0f);
        deckSpring.setEndListener(() -> {
            if (!open) {
                setVisibility(GONE);
                cardsGrid.removeAllViews();
                carousel.clear();
            }
        });
    }

    @Override public boolean dispatchTouchEvent(MotionEvent event) {
        if (!open) return true;
        if (event.getActionMasked() == MotionEvent.ACTION_DOWN) motion.interrupt();
        return super.dispatchTouchEvent(event);
    }

    public void setListener(Listener listener) {
        this.listener = listener;
    }

    public void applyInsets(int topPx, int bottomPx) {
        contentRoot.setPadding(0, topPx, 0, 0);
        bottomBar.setPadding(
                ThemePalette.dp(getContext(), 18),
                ThemePalette.dp(getContext(), 4),
                ThemePalette.dp(getContext(), 18),
                ThemePalette.dp(getContext(), 12) + bottomPx);
    }

    public boolean isOpen() {
        return open;
    }

    public void show(BrowserState state, View page) {
        pageView = page;
        motion.capture(page, state.activeTab().thumbnail);
        this.state = state;
        focusIndex = state.activeSpace().selected;
        rebuild();
        open = true;
        setVisibility(VISIBLE);
        bringToFront();
        deckSpring.animateTo(1f);
        motion.toPreview(focusIndex);
    }

    public void refresh() {
        if (open && state != null) {
            focusIndex = focusedTab();
            rebuild();
        }
    }

    public void hide() {
        if (!open) return;
        open = false;
        deckSpring.animateTo(0f);
    }

    private int dp(float value) { return ThemePalette.dp(getContext(), value); }

    private String spaceName(BrowserState.Space space) {
        return "Work".equals(space.name) ? "Trabajo" : "Studio".equals(space.name) ? "Estudio" : space.name;
    }

    private void showSpaces() {
        Context ctx = getContext();
        ScrollView scroll = new ScrollView(ctx);
        scroll.setVerticalScrollBarEnabled(false);
        scroll.setPadding(dp(6), dp(6), dp(6), dp(6));
        LinearLayout spacesRow = new LinearLayout(ctx);
        spacesRow.setOrientation(LinearLayout.VERTICAL);
        scroll.addView(spacesRow);
        int rows = Math.min(9, state.spaces.size() + 1);
        PopupWindow popup = new PopupWindow(scroll, Math.min(dp(264), getWidth() - dp(36)),
                Math.min(dp(50 * rows + 12), getHeight() - topBar.getBottom() - dp(42)), true);
        popup.setBackgroundDrawable(makeRounded(ctx, 0xFF242331, 23));
        popup.setElevation(dp(14));
        popup.setOutsideTouchable(true);
        for (int i = 0; i < rows; i++) {
            int index = i;
            BrowserState.Space space = i < state.spaces.size() ? state.spaces.get(i) : null;
            boolean selected = i == state.currentSpace;
            LinearLayout row = new LinearLayout(ctx);
            row.setGravity(Gravity.CENTER_VERTICAL);
            row.setPadding(dp(12), 0, dp(14), 0);
            if (selected) row.setBackground(makeRounded(ctx, 0x22D1BDFF, 17));
            Icons.Kind kind = space == null ? Icons.Kind.PLUS : Icons.spaceIconKind(space.icon);
            row.addView(new Icons.IconView(ctx, kind, 0xFFD8CCFF, 1.7f), dp(22), dp(22));
            TextView label = new TextView(ctx);
            label.setPadding(dp(12), 0, dp(8), 0);
            label.setSingleLine(true);
            label.setEllipsize(TextUtils.TruncateAt.END);
            label.setText(space == null ? "Añadir espacio" : spaceName(space));
            label.setTextSize(16);
            label.setTextColor(0xFFF9F7FF);
            row.addView(label, new LinearLayout.LayoutParams(0, LayoutParams.WRAP_CONTENT, 1f));
            if (space != null) {
                TextView count = new TextView(ctx);
                count.setText(String.valueOf(space.tabs.size()));
                count.setTextColor(0xFFCFC5EE);
                row.addView(count);
            }
            row.setOnClickListener(v -> {
                popup.dismiss();
                if (listener == null || selected) return;
                if (space == null) listener.onAddSpace();
                else listener.onSwitchSpace(index);
                focusIndex = state.activeSpace().selected;
                rebuild();
                View body = grid ? bodyScroll : carousel;
                body.setAlpha(.2f);
                body.setTranslationY(dp(14));
                body.animate().translationY(0).alpha(1).setDuration(230).start();
            });
            spacesRow.addView(row, LayoutParams.MATCH_PARENT, dp(50));
        }
        popup.showAsDropDown(spaceButton, 0, dp(3));
    }

    private void updatePosition(float page, int index) {
        if (accents == null || accents.length == 0) return;
        int left = (int) page;
        int right = Math.min(left + 1, accents.length - 1);
        scrim.update(ThemePalette.lerpColor(accents[left], accents[right], page - left),
                page / Math.max(1, accents.length - 1));
        strip.setPage(page);
        if (lastIndex == index) return;
        lastIndex = index;
        counter.setText(grid ? accents.length + (accents.length == 1 ? " pestaña" : " pestañas")
                : (index + 1) + "  /  " + accents.length);
    }

    private View previewAt(int index) {
        FrameLayout card;
        if (grid) {
            LinearLayout row = (LinearLayout) cardsGrid.getChildAt(index / 2);
            if (row == null) return null;
            card = (FrameLayout) row.getChildAt(index % 2);
        } else {
            card = (FrameLayout) carousel.findViewWithTag(index);
        }
        return card == null ? null : card.getChildAt(1);
    }

    /** Draw the same snapshot between two measured bounds, with no WebView resizes. */
    private final class PreviewMotion extends View {
        private final RectF start = new RectF(), end = new RectF(), frame = new RectF();
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
        private final Path clip = new Path();
        private final int[] location = new int[2];
        private final ValueAnimator animation = ValueAnimator.ofFloat(0, 1);
        private Bitmap bitmap;
        private View hidden;
        private float radius, startRadius;
        private int request;

        PreviewMotion(Context context) {
            super(context);
            setVisibility(INVISIBLE);
            animation.setInterpolator(new PathInterpolator(.22f, .8f, .18f, 1));
            animation.addUpdateListener(a -> {
                float p = (float) a.getAnimatedValue();
                frame.set(start.left + (end.left - start.left) * p, start.top + (end.top - start.top) * p,
                        start.right + (end.right - start.right) * p, start.bottom + (end.bottom - start.bottom) * p);
                radius = startRadius + ((hidden == null ? 0 : dp(grid ? 18 : 26)) - startRadius) * p;
                invalidate();
            });
            animation.addListener(new android.animation.AnimatorListenerAdapter() {
                @Override public void onAnimationEnd(android.animation.Animator a) { finish(); }
            });
        }

        boolean busy() { return bitmap != null; }

        void interrupt() {
            if (animation.isStarted()) animation.cancel();
            else if (busy()) finish();
        }

        private void bounds(View view, RectF result) {
            view.getLocationInWindow(location);
            int x = location[0], y = location[1];
            ((View) TabSwitcherView.this.getParent()).getLocationInWindow(location);
            result.set(x - location[0], y - location[1],
                    x - location[0] + view.getWidth(), y - location[1] + view.getHeight());
        }

        void capture(View from, Bitmap image) {
            animation.cancel();
            finish();
            if (from == null || image == null || image.isRecycled() || !from.isLaidOut()
                    || !ValueAnimator.areAnimatorsEnabled()) return;
            bounds(from, start);
            startRadius = from == pageView ? 0 : dp(grid ? 18 : 26);
            bitmap = image;
        }

        void toPreview(int index) {
            if (bitmap == null) return;
            int id = request;
            getViewTreeObserver().addOnPreDrawListener(new ViewTreeObserver.OnPreDrawListener() {
                @Override public boolean onPreDraw() {
                    getViewTreeObserver().removeOnPreDrawListener(this);
                    if (request != id || bitmap == null) return true;
                    View target = previewAt(index);
                    if (target == null || !open) finish();
                    else {
                        hidden = target;
                        hidden.setAlpha(0);
                        play(target);
                    }
                    return true;
                }
            });
            invalidate();
        }

        void toPage() {
            if (bitmap != null) play(pageView);
        }

        private void play(View to) {
            bounds(to, end);
            frame.set(start);
            radius = startRadius;
            setVisibility(VISIBLE);
            animation.setDuration(to == pageView ? 280 : 355);
            animation.start();
        }

        private void finish() {
            request++;
            if (hidden != null) hidden.setAlpha(1);
            hidden = null;
            bitmap = null;
            setVisibility(INVISIBLE);
        }

        @Override protected void onDraw(Canvas canvas) {
            if (bitmap == null || bitmap.isRecycled()) return;
            float scale = Math.max(frame.width() / bitmap.getWidth(), frame.height() / bitmap.getHeight());
            clip.rewind();
            clip.addRoundRect(frame, radius, radius, Path.Direction.CW);
            canvas.save();
            canvas.clipPath(clip);
            canvas.translate(frame.centerX() - bitmap.getWidth() * scale / 2, frame.top);
            canvas.scale(scale, scale);
            canvas.drawBitmap(bitmap, 0, 0, paint);
            canvas.restore();
        }
    }

    private void rebuild() {
        if (state == null) return;
        Context ctx = getContext();
        state.recomputeSleeping();
        BrowserState.Space current = state.activeSpace();
        heading.setText(spaceName(current));
        spaceIcon.setKind(Icons.spaceIconKind(current.icon));
        spaceButton.setContentDescription("Cambiar espacio · " + heading.getText());
        accents = new int[current.tabs.size()];
        for (int i = 0; i < accents.length; i++) {
            accents[i] = TabBackdrop.accent(current.tabs.get(i));
        }
        lastIndex = -1;
        strip.bind(current.tabs);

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

        layoutCards(focusIndex);
    }

    private int focusedTab() {
        return grid ? bodyScroll.nearest() : carousel.index();
    }

    private void layoutCards(int index) {
        Context ctx = getContext();
        BrowserState.Space space = state.activeSpace();
        focusIndex = Math.max(0, Math.min(index, space.tabs.size() - 1));
        layoutIcon.setKind(grid ? Icons.Kind.DECK : Icons.Kind.GRID);
        ((View) layoutIcon.getParent()).setContentDescription(grid ? "Ver en carrusel" : "Ver en cuadrícula");
        donePill.setText("Listo");
        donePill.setVisibility(grid ? VISIBLE : GONE);
        strip.setVisibility(grid ? GONE : VISIBLE);
        lastIndex = -1;
        updatePosition(focusIndex, focusIndex);
        bodyScroll.setVisibility(grid ? VISIBLE : GONE);
        carousel.setVisibility(grid ? GONE : VISIBLE);
        cardsGrid.removeAllViews();
        if (!grid) {
            carousel.bind(space.tabs.size(), focusIndex);
            return;
        }
        carousel.clear();
        int gap = ThemePalette.dp(ctx, 12);
        int side = ThemePalette.dp(ctx, 14);
        int cardHeight = Math.min(dp(304), Math.max(dp(222), Math.round(getResources().getDisplayMetrics().widthPixels * .69f)));
        cardsGrid.setPadding(side, gap, side, gap);
        bodyScroll.stride = cardHeight + gap;
        for (int i = 0; i < space.tabs.size(); i += 2) {
            LinearLayout row = new LinearLayout(ctx);
            LinearLayout.LayoutParams line = new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, cardHeight);
            if (i > 0) line.topMargin = gap;
            cardsGrid.addView(row, line);
            for (int col = 0; col < 2; col++) {
                int pos = i + col;
                View card = pos < space.tabs.size()
                        ? buildTabCard(ctx, state.currentSpace, pos, space.tabs.get(pos), pos == space.selected)
                        : new View(ctx);
                LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, LayoutParams.MATCH_PARENT, 1);
                if (col > 0) lp.leftMargin = gap;
                row.addView(card, lp);
            }
        }
        bodyScroll.centerAfterLayout = true;
        bodyScroll.requestLayout();
    }

    private final class GridScroll extends ScrollView {
        int stride;
        boolean centerAfterLayout;
        private int gridAnchor;

        GridScroll(Context context) { super(context); }

        @Override protected void onLayout(boolean changed, int l, int t, int r, int b) {
            super.onLayout(changed, l, t, r, b);
            if (centerAfterLayout && stride > 0) {
                centerAfterLayout = false;
                scrollTo(0, Math.max(0, (focusIndex / 2) * stride - (getHeight() - stride) / 2));
                gridAnchor = getScrollY();
            }
        }

        int nearest() {
            if (stride == 0 || Math.abs(getScrollY() - gridAnchor) < stride / 2) return focusIndex;
            int row = (getScrollY() + getHeight() / 2 - cardsGrid.getPaddingTop()) / stride;
            return Math.min(state.activeSpace().tabs.size() - 1, row * 2 + focusIndex % 2);
        }
    }

    private void closeCard(int spaceIdx, BrowserState.Tab tab) {
        if (listener == null || !open || state.currentSpace != spaceIdx) return;
        int index = state.activeSpace().tabs.indexOf(tab);
        if (index < 0) return;
        focusIndex = focusedTab();
        if (index < focusIndex) focusIndex--;
        listener.onCloseTab(spaceIdx, index);
        rebuild();
    }

    private View buildTabCard(Context ctx, int spaceIdx, int tabIdx, BrowserState.Tab tab, boolean isActive) {
        FrameLayout card = new FrameLayout(ctx);
        float radius = grid ? 18 : 26;
        card.setOnClickListener(v -> {
            if (!grid && carousel.index() != tabIdx) {
                carousel.snap(tabIdx);
                return;
            }
            if (!open) return;
            motion.capture(previewAt(tabIdx), tab.thumbnail);
            motion.toPage();
            hide();
            if (listener != null) listener.onSelectTab(spaceIdx, tabIdx);
        });

        String host = GLCore.displayHost(tab.url);
        String address = android.net.Uri.parse(tab.url).getHost();
        boolean numericHost = address != null && android.util.Patterns.IP_ADDRESS.matcher(
                address.replace("[", "").replace("]", "")).matches();
        String label = BrowserState.START_URL.equals(tab.url) ? "Nueva pestaña" : SearchLabel.forPage(tab.title, tab.url);
        if (numericHost && (tab.title.trim().isEmpty() || label.equals(host) || label.equals(tab.url)
                || label.equals(address))) label = "Sin t?tulo";
        int header = dp(grid ? 45 : 66);
        LinearLayout bar = new LinearLayout(ctx);
        bar.setGravity(Gravity.CENTER_VERTICAL);
        bar.setPadding(dp(3), dp(grid ? 0 : 6), 0, 0);
        int favicon = dp(grid ? 19 : 32);
        if (tab.favicon == null && (tab.url.equals(BrowserState.START_URL) || numericHost)) {
            FrameLayout globe = new FrameLayout(ctx);
            globe.setBackground(makeRounded(ctx, ThemePalette.withAlpha(accents[tabIdx], 142), grid ? 6 : 10));
            int size = dp(grid ? 16 : 25);
            globe.addView(new Icons.IconView(ctx, Icons.Kind.SPACE_GLOBE, 0xFFEDEAF7, 1.4f),
                    new LayoutParams(size, size, Gravity.CENTER));
            bar.addView(globe, favicon, favicon);
        } else {
            FaviconBadgeView fav = new FaviconBadgeView(ctx);
            fav.bind(host, tab.favicon);
            bar.addView(fav, favicon, favicon);
        }
        LinearLayout texts = new LinearLayout(ctx);
        texts.setOrientation(LinearLayout.VERTICAL);
        texts.setPadding(ThemePalette.dp(ctx, grid ? 6 : 10), 0, 0, 0);
        TextView title = new TextView(ctx);
        title.setText(label);
        title.setTextColor(0xFFF6F4FF);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, grid ? 12 : 16);
        title.setTypeface(android.graphics.Typeface.create("sans-serif-medium", 0));
        title.setSingleLine(true);
        title.setEllipsize(TextUtils.TruncateAt.END);
        texts.addView(title);
        if (!grid && !numericHost && !host.equals(label)) {
            TextView subtitle = new TextView(ctx);
            subtitle.setText(host);
            subtitle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
            subtitle.setTextColor(0xFFB7B3C9);
            subtitle.setSingleLine(true);
            subtitle.setEllipsize(TextUtils.TruncateAt.END);
            texts.addView(subtitle);
        }
        bar.addView(texts, new LinearLayout.LayoutParams(0, LayoutParams.WRAP_CONTENT, 1f));
        if (tab.hibernated && !isActive && !grid) {
            Icons.IconView moon = new Icons.IconView(ctx, Icons.Kind.MOON, 0xFFC5BAF6, 1.5f);
            moon.setContentDescription("En pausa");
            int size = ThemePalette.dp(ctx, 17);
            bar.addView(moon, size, size);
        }
        FrameLayout close = new FrameLayout(ctx);
        int icon = ThemePalette.dp(ctx, grid ? 18 : 21);
        close.addView(new Icons.IconView(ctx, Icons.Kind.CLOSE, 0xFFEAE7F9, 1.8f),
                new LayoutParams(icon, icon, Gravity.CENTER));
        close.setContentDescription("Cerrar pestaña");
        close.setOnClickListener(v -> {
            if (grid) {
                performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
                closeCard(spaceIdx, tab);
            } else if (carousel.index() == tabIdx) carousel.dismiss();
            else carousel.snap(tabIdx);
        });
        bar.addView(close, ThemePalette.dp(ctx, grid ? 38 : 44), LayoutParams.MATCH_PARENT);
        card.addView(bar, new LayoutParams(LayoutParams.MATCH_PARENT, header, Gravity.BOTTOM));
        FrameLayout surface = new FrameLayout(ctx);
        surface.setBackground(makeRounded(ctx, 0xFF242331, radius));
        GradientDrawable outline = makeRounded(ctx, Color.TRANSPARENT, radius);
        outline.setStroke(dp(grid && isActive ? 2 : 1), grid && isActive ? 0xFFE0D6FF : 0x28FFFFFF);
        surface.setForeground(outline);
        surface.setClipToOutline(true);
        surface.setElevation(dp(grid ? 3 : 8));
        card.setClipChildren(false);
        LayoutParams preview = new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT);
        preview.bottomMargin = header;
        card.addView(surface, preview);
        if (tab.thumbnail != null && !tab.thumbnail.isRecycled()) {
            ImageView iv = new ImageView(ctx);
            iv.setScaleType(ImageView.ScaleType.MATRIX);
            // Keep the top of the page visible even on short or wide cards.
            iv.addOnLayoutChangeListener((v, l, top, right, bottom, ol, ot, or, ob) -> {
                int w = iv.getDrawable().getIntrinsicWidth(), h = iv.getDrawable().getIntrinsicHeight();
                float scale = Math.max(iv.getWidth() / (float) w, iv.getHeight() / (float) h);
                Matrix fit = new Matrix();
                fit.setScale(scale, scale);
                fit.postTranslate((iv.getWidth() - w * scale) / 2f, 0);
                iv.setImageMatrix(fit);
            });
            iv.setImageBitmap(tab.thumbnail);
            surface.addView(iv);
        } else {
            // Restored tabs may have no screenshot until visited. Use the site identity.
            FrameLayout placeholder = new FrameLayout(ctx);
            placeholder.setBackground(new GradientDrawable(GradientDrawable.Orientation.TL_BR,
                    new int[]{0xFF29293A, 0xFF171720}));
            FaviconBadgeView mark = new FaviconBadgeView(ctx);
            mark.bind(host, tab.favicon);
            int size = ThemePalette.dp(ctx, grid ? 42 : 68);
            placeholder.addView(mark, new LayoutParams(size, size, Gravity.CENTER));
            surface.addView(placeholder);
        }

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
}
