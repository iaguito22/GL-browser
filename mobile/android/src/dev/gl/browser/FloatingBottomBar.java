package dev.gl.browser;

import android.annotation.SuppressLint;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Outline;
import android.graphics.Paint;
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
import android.widget.LinearLayout;
import android.widget.TextView;

/**
 * Ultra-clean borderless adaptive floating bottom bar:
 * [ (StackedTabs 48dp) ]   [ [Favicon] domain.org   (...) ]   [ (+) 48dp ]
 *
 * Smoothly crossfades its surface tint to harmonize with the EXACT sampled webpage background RGB.
 */
public final class FloatingBottomBar extends LinearLayout {
    public interface Listener {
        void onTabsClicked();
        void onPillClicked();
        void onMoreClicked();
        void onNewTabClicked();
        void onCycleTab(int delta);
        void onSwipeUpTabs();
        default void onHideProgress(float hiddenFraction) {}
    }

    private final StackedTabsButton tabsBtn;
    private final FrameLayout pillContainer;
    private final LinearLayout pillContent;
    private final FaviconBadgeView faviconView;
    private final TextView domainText;
    private final Icons.IconView moreBtn;
    private final FrameLayout plusCircle;
    private final Icons.IconView plusIcon;
    private final ProgressStripView progressStrip;

    private final GradientDrawable pillBg = new GradientDrawable();
    private final GradientDrawable plusBg = new GradientDrawable();

    private final SpringPhysics.SpringRunner themeSpring;
    private final SpringPhysics.SpringRunner hideSpring;
    private final SpringPhysics.SpringRunner scrubSpring;

    private Listener listener;
    private boolean isHidden;
    private final int touchSlop;
    private float lastProgress = 0f;

    private int fromSurface = ThemePalette.DARK_PILL_BG;
    private int toSurface = ThemePalette.DARK_PILL_BG;
    private int curSurface = ThemePalette.DARK_PILL_BG;
    private float fromLight = 0f;
    private float toLight = 0f;
    private float curLight = 0f;

    @SuppressLint("ClickableViewAccessibility")
    public FloatingBottomBar(Context ctx) {
        super(ctx);
        setOrientation(HORIZONTAL);
        setGravity(Gravity.CENTER_VERTICAL);
        setClipChildren(false);
        setClipToPadding(false);

        int padH = ThemePalette.dp(ctx, 14);
        int padTop = ThemePalette.dp(ctx, 6);
        int padBottom = ThemePalette.dp(ctx, 6);
        setPadding(padH, padTop, padH, padBottom);

        touchSlop = ViewConfiguration.get(ctx).getScaledTouchSlop();
        int circleSize = ThemePalette.dp(ctx, 48);
        int gap = ThemePalette.dp(ctx, 10);

        // Left: borderless stacked miniature tab cards circle
        tabsBtn = new StackedTabsButton(ctx);
        LayoutParams tabsLp = new LayoutParams(circleSize, circleSize);
        tabsLp.rightMargin = gap;
        addView(tabsBtn, tabsLp);
        SpringPhysics.attachPressScale(tabsBtn, 0.91f);
        tabsBtn.setOnClickListener(v -> {
            if (listener != null) listener.onTabsClicked();
        });

        // Center: borderless adaptive capsule pill
        pillContainer = new FrameLayout(ctx);
        pillBg.setCornerRadius(ThemePalette.dpf(ctx, 24));
        pillContainer.setBackground(pillBg);
        pillContainer.setClipToOutline(true);
        pillContainer.setOutlineProvider(new ViewOutlineProvider() {
            @Override
            public void getOutline(View view, Outline outline) {
                outline.setRoundRect(0, 0, view.getWidth(), view.getHeight(), ThemePalette.dpf(ctx, 24));
            }
        });
        LayoutParams pillLp = new LayoutParams(0, circleSize, 1f);
        pillLp.rightMargin = gap;
        addView(pillContainer, pillLp);

        pillContent = new LinearLayout(ctx);
        pillContent.setOrientation(HORIZONTAL);
        pillContent.setGravity(Gravity.CENTER_VERTICAL);
        pillContent.setPadding(ThemePalette.dp(ctx, 14), 0, ThemePalette.dp(ctx, 8), 0);
        pillContainer.addView(pillContent, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        faviconView = new FaviconBadgeView(ctx);
        LinearLayout.LayoutParams favLp = new LinearLayout.LayoutParams(
                ThemePalette.dp(ctx, 20), ThemePalette.dp(ctx, 20));
        favLp.rightMargin = ThemePalette.dp(ctx, 9);
        pillContent.addView(faviconView, favLp);

        domainText = new TextView(ctx);
        domainText.setSingleLine(true);
        domainText.setEllipsize(TextUtils.TruncateAt.END);
        domainText.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15f);
        domainText.setLetterSpacing(-0.01f);
        domainText.setText("New Tab");
        LinearLayout.LayoutParams domLp = new LinearLayout.LayoutParams(
                0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
        domLp.rightMargin = ThemePalette.dp(ctx, 4);
        pillContent.addView(domainText, domLp);

        moreBtn = new Icons.IconView(ctx, Icons.Kind.MORE, ThemePalette.DARK_PILL_ICON, 1.8f);
        moreBtn.setContentDescription("Menu");
        int moreSize = ThemePalette.dp(ctx, 36);
        pillContent.addView(moreBtn, new LinearLayout.LayoutParams(moreSize, moreSize));
        SpringPhysics.attachPressScale(moreBtn, 0.88f);
        moreBtn.setOnClickListener(v -> {
            performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
            if (listener != null) listener.onMoreClicked();
        });

        // Subtle loading progress hairline along pill bottom edge
        progressStrip = new ProgressStripView(ctx);
        FrameLayout.LayoutParams progLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, ThemePalette.dp(ctx, 2), Gravity.BOTTOM);
        pillContainer.addView(progressStrip, progLp);

        attachPillGestures();

        // Right: borderless '+' circle
        plusCircle = new FrameLayout(ctx);
        plusBg.setShape(GradientDrawable.OVAL);
        plusCircle.setBackground(plusBg);
        plusCircle.setClipToOutline(true);
        plusCircle.setOutlineProvider(new ViewOutlineProvider() {
            @Override
            public void getOutline(View view, Outline outline) {
                outline.setOval(0, 0, view.getWidth(), view.getHeight());
            }
        });
        plusCircle.setClickable(true);
        plusCircle.setFocusable(true);
        plusCircle.setContentDescription("New tab");

        plusIcon = new Icons.IconView(ctx, Icons.Kind.PLUS, ThemePalette.DARK_PLUS_ICON, 1.65f);
        int iconPx = ThemePalette.dp(ctx, 22);
        plusCircle.addView(plusIcon, new FrameLayout.LayoutParams(iconPx, iconPx, Gravity.CENTER));
        addView(plusCircle, new LayoutParams(circleSize, circleSize));
        SpringPhysics.attachPressScale(plusCircle, 0.91f);
        plusCircle.setOnClickListener(v -> {
            performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
            if (listener != null) listener.onNewTabClicked();
        });

        themeSpring = new SpringPhysics.SpringRunner(1f, SpringPhysics.STIFFNESS_GENTLE, SpringPhysics.DAMPING_GENTLE);
        themeSpring.setUpdateListener(this::applyThemeBlend);

        hideSpring = new SpringPhysics.SpringRunner(0f, SpringPhysics.STIFFNESS_SNAPPY, SpringPhysics.DAMPING_SNAPPY);
        hideSpring.setUpdateListener(v -> {
            float clamped = Math.max(0f, Math.min(1f, v));
            float travel = ThemePalette.dpf(ctx, 96);
            setTranslationY(travel * v);
            setAlpha(Math.max(0f, Math.min(1f, 1f - v * 0.85f)));
            setScaleX(1f - v * 0.04f);
            setScaleY(1f - v * 0.04f);
            if (listener != null) listener.onHideProgress(clamped);
        });

        scrubSpring = new SpringPhysics.SpringRunner(0f, SpringPhysics.STIFFNESS_SNAPPY, 30f);
        scrubSpring.setUpdateListener(x -> {
            pillContent.setTranslationX(x);
            pillContainer.setTranslationX(x * 0.22f);
        });

        applyThemeBlend(1f);
    }

    @SuppressLint("ClickableViewAccessibility")
    private void attachPillGestures() {
        final float[] downX = {0f};
        final float[] downY = {0f};
        final boolean[] draggingH = {false};
        final boolean[] draggingV = {false};
        final boolean[] swiped = {false};
        final SpringPhysics.SpringRunner pressScale = new SpringPhysics.SpringRunner(1f, 460f, 32f);
        pressScale.setUpdateListener(s -> {
            pillContainer.setScaleX(s);
            pillContainer.setScaleY(s);
        });

        pillContainer.setOnTouchListener((v, e) -> {
            switch (e.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    downX[0] = e.getRawX();
                    downY[0] = e.getRawY();
                    draggingH[0] = false;
                    draggingV[0] = false;
                    swiped[0] = false;
                    scrubSpring.cancel();
                    pressScale.animateTo(0.97f);
                    return true;
                case MotionEvent.ACTION_MOVE: {
                    float dx = e.getRawX() - downX[0];
                    float dy = e.getRawY() - downY[0];
                    if (!draggingH[0] && !draggingV[0]) {
                        if (Math.abs(dx) > touchSlop && Math.abs(dx) > Math.abs(dy) * 1.2f) {
                            draggingH[0] = true;
                            pressScale.animateTo(1f);
                        } else if (dy < -touchSlop && Math.abs(dy) > Math.abs(dx) * 1.2f) {
                            draggingV[0] = true;
                            pressScale.animateTo(1f);
                        }
                    }
                    if (draggingH[0]) {
                        float damped = Math.max(-ThemePalette.dpf(getContext(), 72),
                                Math.min(ThemePalette.dpf(getContext(), 72), dx * 0.55f));
                        pillContent.setTranslationX(damped);
                        pillContainer.setTranslationX(damped * 0.22f);
                    } else if (draggingV[0]) {
                        float up = Math.max(-ThemePalette.dpf(getContext(), 42), dy * 0.55f);
                        pillContainer.setTranslationY(up);
                        if (dy < -ThemePalette.dpf(getContext(), 54) && !swiped[0]) {
                            swiped[0] = true;
                            performHapticFeedback(HapticFeedbackConstants.LONG_PRESS);
                            if (listener != null) listener.onSwipeUpTabs();
                        }
                    }
                    return true;
                }
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL: {
                    float dx = e.getRawX() - downX[0];
                    float dy = e.getRawY() - downY[0];
                    pressScale.animateTo(1f);
                    if (draggingH[0]) {
                        float threshold = ThemePalette.dpf(getContext(), 52);
                        if (e.getActionMasked() == MotionEvent.ACTION_UP && Math.abs(dx) > threshold) {
                            performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
                            float kick = dx < 0 ? -ThemePalette.dpf(getContext(), 28) : ThemePalette.dpf(getContext(), 28);
                            scrubSpring.setImmediate(kick);
                            scrubSpring.animateTo(0f);
                            if (listener != null) listener.onCycleTab(dx < 0 ? 1 : -1);
                        } else {
                            scrubSpring.setImmediate(pillContent.getTranslationX());
                            scrubSpring.animateTo(0f);
                        }
                    } else if (draggingV[0]) {
                        pillContainer.animate().translationY(0f).setDuration(180).start();
                    } else if (e.getActionMasked() == MotionEvent.ACTION_UP && Math.hypot(dx, dy) < touchSlop * 2f) {
                        if (listener != null) listener.onPillClicked();
                    }
                    return true;
                }
            }
            return false;
        });
    }

    public void setListener(Listener listener) {
        this.listener = listener;
    }

    public void setPageBackground(int pageRgb, boolean isLight, boolean animate) {
        int targetSurface = ThemePalette.pillSurfaceForPage(pageRgb, isLight);
        float targetLight = isLight ? 1f : 0f;
        if (targetSurface == toSurface && Math.abs(targetLight - toLight) < 0.01f) {
            return;
        }
        fromSurface = curSurface;
        toSurface = targetSurface;
        fromLight = curLight;
        toLight = targetLight;
        if (animate) {
            themeSpring.setImmediate(0f);
            themeSpring.animateTo(1f);
        } else {
            themeSpring.setImmediate(1f);
        }
    }

    private void applyThemeBlend(float t) {
        float c = Math.max(0f, Math.min(1f, t));
        curSurface = ThemePalette.lerpColor(fromSurface, toSurface, c);
        curLight = fromLight + (toLight - fromLight) * c;

        int text = ThemePalette.lerpColor(ThemePalette.DARK_PILL_TEXT, ThemePalette.LIGHT_PILL_TEXT, curLight);
        int icon = ThemePalette.lerpColor(ThemePalette.DARK_PILL_ICON, ThemePalette.LIGHT_PILL_ICON, curLight);
        int plusColor = ThemePalette.lerpColor(ThemePalette.DARK_PLUS_ICON, ThemePalette.LIGHT_PLUS_ICON, curLight);

        // Borderless quiet soft elevation instead of boxy strokes
        pillBg.setColor(curSurface);
        plusBg.setColor(curSurface);

        float elev = ThemePalette.dpf(getContext(), 5f + 5f * curLight);
        pillContainer.setElevation(elev);
        plusCircle.setElevation(elev);

        domainText.setTextColor(text);
        moreBtn.setColor(icon);
        plusIcon.setColor(plusColor);
        faviconView.setLightProgress(curLight);
        tabsBtn.setSurface(curSurface, curLight);
        progressStrip.setLightProgress(curLight);
    }

    public void setHidden(boolean hidden) {
        if (this.isHidden == hidden) return;
        this.isHidden = hidden;
        hideSpring.animateTo(hidden ? 1f : 0f);
    }

    public boolean isBarHidden() {
        return isHidden;
    }

    public int getDesiredHeightPx() {
        int h = getHeight();
        return h > 0 ? h : ThemePalette.dp(getContext(), 60);
    }

    public void setPage(String url, Bitmap favicon, boolean incognito) {
        String host = GLCore.displayHost(url);
        domainText.setText(incognito ? "\u25E1\u25E1  " + host : host);
        faviconView.bind(host, favicon);
    }

    public void setProgress(int progress) {
        float p = progress >= 95 || progress <= 0 ? 0f : (progress / 100f);
        lastProgress = p;
        progressStrip.setProgress(p);
    }

    public void updateStackedCards(Bitmap frontThumb, boolean frontLight, int frontAccent,
                                   Bitmap backThumb, boolean backLight, int backAccent,
                                   int tabCount) {
        tabsBtn.updateCards(frontThumb, frontLight, frontAccent, backThumb, backLight, backAccent, tabCount);
    }

    public float getCurrentProgress() {
        return lastProgress;
    }

    private static final class ProgressStripView extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private float progress;

        ProgressStripView(Context ctx) {
            super(ctx);
            paint.setColor(ThemePalette.ACCENT_BLOOD);
        }

        void setProgress(float p) {
            this.progress = p;
            setAlpha(p > 0f ? 0.9f : 0f);
            invalidate();
        }

        void setLightProgress(float p) {
            paint.setColor(ThemePalette.lerpColor(ThemePalette.ACCENT_BLOOD, 0xFF1C1C1E, p * 0.2f));
            invalidate();
        }

        @Override
        protected void onDraw(Canvas c) {
            if (progress <= 0f) return;
            c.drawRect(0f, 0f, getWidth() * progress, getHeight(), paint);
        }
    }
}
