package dev.gl.browser;

import android.annotation.SuppressLint;
import android.content.Context;
import android.graphics.drawable.GradientDrawable;
import android.text.TextUtils;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.VelocityTracker;
import android.view.View;
import android.view.ViewConfiguration;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

/**
 * Grouped dark bottom sheet with drag-to-dismiss.
 */
public final class MenuSheetView extends FrameLayout {
    public interface Listener {
        void onBack();
        void onForward();
        void onReloadOrStop();
        void onEditAddress();
        void onReaderMode();
        void onCopyLink();
        void onShare();
        void onFindOnPage();
        void onPrint();
        void onHistory();
        void onBookmarks();
        void onDownloads();
        void onToggleNightShade(boolean enabled);
        void onStepZoom(int delta);
        void onToggleDesktopSite(boolean enabled);
        void onTranslate();
        void onToggleAdBlock(boolean enabled);
        void onSiteSettings();
        void onOpenExternal();
        void onDismissed();
    }

    private final View scrim;
    private final DismissibleSheetLayout sheetPanel;
    private final ScrollView scrollView;
    private final FrameLayout handleWrap;
    private final Icons.IconView backIcon;
    private final Icons.IconView fwdIcon;
    private final TextView titleText;
    private final Icons.IconView reloadIcon;
    private final ToggleSwitchView nightSwitch;
    private final TextView zoomValueText;
    private final ToggleSwitchView desktopSwitch;
    private final TextView blockedCountText;
    private final ToggleSwitchView adBlockSwitch;

    private final SpringPhysics.SpringRunner sheetSpring;
    private final int touchSlop;
    private final float flingDismissVelocityPx;
    private Listener listener;
    private boolean open;

    public MenuSheetView(Context ctx) {
        super(ctx);
        touchSlop = ViewConfiguration.get(ctx).getScaledTouchSlop();
        flingDismissVelocityPx = ThemePalette.dpf(ctx, 650f);
        setVisibility(GONE);

        scrim = new View(ctx);
        scrim.setBackgroundColor(0x94000000);
        scrim.setAlpha(0f);
        scrim.setOnClickListener(v -> hide());
        addView(scrim, new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT));

        // Borderless rounded sheet panel with reliable drag-to-dismiss interception
        sheetPanel = new DismissibleSheetLayout(ctx);
        sheetPanel.setOrientation(LinearLayout.VERTICAL);
        GradientDrawable panelBg = new GradientDrawable();
        panelBg.setColor(ThemePalette.SHEET_BG);
        float topR = ThemePalette.dpf(ctx, 28);
        panelBg.setCornerRadii(new float[]{topR, topR, topR, topR, 0, 0, 0, 0});
        sheetPanel.setBackground(panelBg);
        sheetPanel.setElevation(ThemePalette.dpf(ctx, 18));
        sheetPanel.setClickable(true);

        LayoutParams panelLp = new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT);
        panelLp.topMargin = ThemePalette.dp(ctx, 74);
        addView(sheetPanel, panelLp);

        // Clean drag handle pill with generous invisible 44dp touch zone
        handleWrap = new FrameLayout(ctx);
        View handle = new View(ctx);
        GradientDrawable hBg = new GradientDrawable();
        hBg.setColor(0x36FFFFFF);
        hBg.setCornerRadius(ThemePalette.dpf(ctx, 2.2f));
        handle.setBackground(hBg);
        FrameLayout.LayoutParams hLp = new FrameLayout.LayoutParams(
                ThemePalette.dp(ctx, 38), ThemePalette.dp(ctx, 4.2f), Gravity.CENTER);
        handleWrap.addView(handle, hLp);
        sheetPanel.addView(handleWrap, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, ThemePalette.dp(ctx, 44)));

        scrollView = new ScrollView(ctx);
        scrollView.setVerticalScrollBarEnabled(false);
        scrollView.setOverScrollMode(OVER_SCROLL_NEVER);
        sheetPanel.addView(scrollView, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));

        LinearLayout content = new LinearLayout(ctx);
        content.setOrientation(LinearLayout.VERTICAL);
        int side = ThemePalette.dp(ctx, 14);
        content.setPadding(side, 0, side, ThemePalette.dp(ctx, 24));
        scrollView.addView(content, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT));

        // 1) Top navigation capsule pill: <  >   title/query   ↻
        LinearLayout navPill = new LinearLayout(ctx);
        navPill.setOrientation(LinearLayout.HORIZONTAL);
        navPill.setGravity(Gravity.CENTER_VERTICAL);
        navPill.setBackground(makeRounded(ctx, ThemePalette.SHEET_PILL, 25));
        navPill.setPadding(ThemePalette.dp(ctx, 8), 0, ThemePalette.dp(ctx, 8), 0);
        LinearLayout.LayoutParams navLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, ThemePalette.dp(ctx, 50));
        navLp.bottomMargin = ThemePalette.dp(ctx, 10);
        content.addView(navPill, navLp);

        backIcon = addNavIcon(ctx, navPill, Icons.Kind.BACK, () -> {
            if (listener != null) listener.onBack();
        });
        fwdIcon = addNavIcon(ctx, navPill, Icons.Kind.FORWARD, () -> {
            if (listener != null) listener.onForward();
        });

        titleText = new TextView(ctx);
        titleText.setSingleLine(true);
        titleText.setEllipsize(TextUtils.TruncateAt.END);
        titleText.setGravity(Gravity.CENTER);
        titleText.setTextColor(ThemePalette.SHEET_TEXT);
        titleText.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15.5f);
        titleText.setPadding(ThemePalette.dp(ctx, 8), 0, ThemePalette.dp(ctx, 8), 0);
        titleText.setOnClickListener(v -> {
            hide();
            if (listener != null) listener.onEditAddress();
        });
        navPill.addView(titleText, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.MATCH_PARENT, 1f));

        reloadIcon = addNavIcon(ctx, navPill, Icons.Kind.RELOAD, () -> {
            if (listener != null) listener.onReloadOrStop();
        });

        // 2) Quick action row (3 equal borderless pills): Reader, Copy Link, Share
        LinearLayout quickRow = new LinearLayout(ctx);
        quickRow.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams qRowLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, ThemePalette.dp(ctx, 62));
        qRowLp.bottomMargin = ThemePalette.dp(ctx, 14);
        content.addView(quickRow, qRowLp);

        addQuickPill(ctx, quickRow, Icons.Kind.READER, "Lectura", true, () -> {
            hide();
            if (listener != null) listener.onReaderMode();
        });
        addQuickPill(ctx, quickRow, Icons.Kind.LINK, "Copiar URL", true, () -> {
            performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
            if (listener != null) listener.onCopyLink();
            hide();
        });
        addQuickPill(ctx, quickRow, Icons.Kind.SHARE, "Compartir", false, () -> {
            hide();
            if (listener != null) listener.onShare();
        });

        // 3) Group 1: Find on Page, Print
        LinearLayout g1 = makeGroupCard(ctx, content, 12);
        addTextRow(ctx, g1, "Buscar en la página", () -> {
            hide();
            if (listener != null) listener.onFindOnPage();
        });
        addDivider(ctx, g1);
        addTextRow(ctx, g1, "Imprimir", () -> {
            hide();
            if (listener != null) listener.onPrint();
        });

        // 4) Group 2: History, Bookmarks, Downloads
        LinearLayout g2 = makeGroupCard(ctx, content, 12);
        addTextRow(ctx, g2, "Historial", () -> {
            hide();
            if (listener != null) listener.onHistory();
        });
        addDivider(ctx, g2);
        addTextRow(ctx, g2, "Marcadores", () -> {
            hide();
            if (listener != null) listener.onBookmarks();
        });
        addDivider(ctx, g2);
        addTextRow(ctx, g2, "Descargas", () -> {
            hide();
            if (listener != null) listener.onDownloads();
        });

        // 5) Group 3: Night Shade, Page Zoom, Desktop Site, Translate, Block Ads, Site Settings
        LinearLayout g3 = makeGroupCard(ctx, content, 12);

        nightSwitch = new ToggleSwitchView(ctx);
        nightSwitch.setOnToggleListener(on -> {
            if (listener != null) listener.onToggleNightShade(on);
        });
        addRowWithAccessory(ctx, g3, "Modo nocturno", nightSwitch, () -> nightSwitch.performClick());
        addDivider(ctx, g3);

        LinearLayout stepper = new LinearLayout(ctx);
        stepper.setOrientation(LinearLayout.HORIZONTAL);
        stepper.setGravity(Gravity.CENTER_VERTICAL);
        stepper.setBackground(makeRounded(ctx, ThemePalette.SHEET_STEPPER_BG, 18));
        stepper.setPadding(ThemePalette.dp(ctx, 6), 0, ThemePalette.dp(ctx, 6), 0);
        stepper.setMinimumHeight(ThemePalette.dp(ctx, 36));

        TextView minusBtn = makeStepBtn(ctx, "−");
        minusBtn.setOnClickListener(v -> {
            performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
            if (listener != null) listener.onStepZoom(-10);
        });
        zoomValueText = new TextView(ctx);
        zoomValueText.setText("100%");
        zoomValueText.setTextColor(ThemePalette.SHEET_TEXT);
        zoomValueText.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14.5f);
        zoomValueText.setGravity(Gravity.CENTER);
        zoomValueText.setMinimumWidth(ThemePalette.dp(ctx, 48));

        TextView plusBtn = makeStepBtn(ctx, "+");
        plusBtn.setOnClickListener(v -> {
            performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
            if (listener != null) listener.onStepZoom(10);
        });
        stepper.addView(minusBtn, new LinearLayout.LayoutParams(ThemePalette.dp(ctx, 32), ThemePalette.dp(ctx, 34)));
        stepper.addView(zoomValueText, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT));
        stepper.addView(plusBtn, new LinearLayout.LayoutParams(ThemePalette.dp(ctx, 32), ThemePalette.dp(ctx, 34)));
        addRowWithAccessory(ctx, g3, "Zoom", stepper, null);
        addDivider(ctx, g3);

        desktopSwitch = new ToggleSwitchView(ctx);
        desktopSwitch.setOnToggleListener(on -> {
            if (listener != null) listener.onToggleDesktopSite(on);
        });
        addRowWithAccessory(ctx, g3, "Versión de escritorio", desktopSwitch, () -> desktopSwitch.performClick());
        addDivider(ctx, g3);

        addTextRow(ctx, g3, "Traducir al español", () -> {
            hide();
            if (listener != null) listener.onTranslate();
        });
        addDivider(ctx, g3);

        LinearLayout blockAccessory = new LinearLayout(ctx);
        blockAccessory.setOrientation(LinearLayout.HORIZONTAL);
        blockAccessory.setGravity(Gravity.CENTER_VERTICAL);
        blockedCountText = new TextView(ctx);
        blockedCountText.setText("0");
        blockedCountText.setTextColor(ThemePalette.SHEET_TEXT_MUTED);
        blockedCountText.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15f);
        blockedCountText.setPadding(0, 0, ThemePalette.dp(ctx, 12), 0);
        adBlockSwitch = new ToggleSwitchView(ctx);
        adBlockSwitch.setActiveColor(ThemePalette.SHEET_TOGGLE_GREEN);
        adBlockSwitch.setChecked(true, false);
        adBlockSwitch.setOnToggleListener(on -> {
            if (listener != null) listener.onToggleAdBlock(on);
        });
        blockAccessory.addView(blockedCountText);
        blockAccessory.addView(adBlockSwitch);
        LinearLayout blockRow = new LinearLayout(ctx);
        blockRow.setOrientation(LinearLayout.HORIZONTAL);
        blockRow.setGravity(Gravity.CENTER_VERTICAL);
        blockRow.setPadding(ThemePalette.dp(ctx, 18), ThemePalette.dp(ctx, 6), ThemePalette.dp(ctx, 14), ThemePalette.dp(ctx, 6));
        blockRow.setClickable(true);
        blockRow.setOnClickListener(v -> adBlockSwitch.performClick());
        LinearLayout blockLabels = new LinearLayout(ctx);
        blockLabels.setOrientation(LinearLayout.VERTICAL);
        TextView blockTitle = new TextView(ctx);
        blockTitle.setText("Bloquear anuncios y rastreadores");
        blockTitle.setTextColor(ThemePalette.SHEET_TEXT);
        blockTitle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16f);
        TextView blockSub = new TextView(ctx);
        blockSub.setText(AdScripts.RULES_SUMMARY);
        blockSub.setTextColor(ThemePalette.SHEET_TEXT_MUTED);
        blockSub.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f);
        blockLabels.addView(blockTitle);
        blockLabels.addView(blockSub);
        blockRow.addView(blockLabels, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        blockRow.addView(blockAccessory);
        g3.addView(blockRow, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));
        blockRow.setMinimumHeight(ThemePalette.dp(ctx, 56));
        addDivider(ctx, g3);

        addTextRow(ctx, g3, "Ajustes", () -> {
            hide();
            if (listener != null) listener.onSiteSettings();
        });

        // 6) Group 4: Open in Default Browser
        LinearLayout g4 = makeGroupCard(ctx, content, 0);
        addTextRow(ctx, g4, "Abrir en el navegador predeterminado", () -> {
            hide();
            if (listener != null) listener.onOpenExternal();
        });

        sheetSpring = new SpringPhysics.SpringRunner(1f, SpringPhysics.STIFFNESS_SHEET, SpringPhysics.DAMPING_SHEET);
        sheetSpring.setUpdateListener(this::applySheetProgress);
        sheetSpring.setEndListener(() -> {
            if (!open) {
                setVisibility(GONE);
                if (listener != null) listener.onDismissed();
            }
        });
    }

    /**
     * Owns drag-to-dismiss cleanly across the entire sheet so downward swipes never fight ScrollView.
     */
    private final class DismissibleSheetLayout extends LinearLayout {
        private float startX;
        private float startY;
        private boolean startInHeader;
        private boolean dragging;
        private VelocityTracker vt;

        DismissibleSheetLayout(Context ctx) {
            super(ctx);
        }

        private float headerBottomPx() {
            return Math.max(handleWrap.getBottom(), ThemePalette.dp(getContext(), 44));
        }

        @Override
        public boolean onInterceptTouchEvent(MotionEvent ev) {
            if (!open) return false;
            switch (ev.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    startX = ev.getRawX();
                    startY = ev.getRawY();
                    startInHeader = ev.getY() <= headerBottomPx();
                    dragging = false;
                    recycleVt();
                    vt = VelocityTracker.obtain();
                    vt.addMovement(ev);
                    break;
                case MotionEvent.ACTION_MOVE: {
                    if (vt != null) vt.addMovement(ev);
                    float dx = ev.getRawX() - startX;
                    float dy = ev.getRawY() - startY;
                    boolean canDismissHere = startInHeader || scrollView.getScrollY() <= 0;
                    if (canDismissHere && dy > touchSlop && Math.abs(dy) > Math.abs(dx) * 1.15f) {
                        dragging = true;
                        sheetSpring.cancel();
                        // Re-anchor slightly so translation starts smoothly with zero jump
                        startY = ev.getRawY() - Math.max(0f, sheetPanel.getTranslationY());
                        if (getParent() != null) {
                            getParent().requestDisallowInterceptTouchEvent(true);
                        }
                        return true;
                    }
                    break;
                }
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL:
                    dragging = false;
                    recycleVt();
                    break;
            }
            return false;
        }

        @SuppressLint("ClickableViewAccessibility")
        @Override
        public boolean onTouchEvent(MotionEvent ev) {
            if (!open) return false;
            float panelH = Math.max(1f, getHeight());
            switch (ev.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    startX = ev.getRawX();
                    startY = ev.getRawY();
                    startInHeader = ev.getY() <= headerBottomPx();
                    dragging = false;
                    sheetSpring.cancel();
                    recycleVt();
                    vt = VelocityTracker.obtain();
                    vt.addMovement(ev);
                    return true;
                case MotionEvent.ACTION_MOVE: {
                    if (vt != null) vt.addMovement(ev);
                    float dx = ev.getRawX() - startX;
                    float dy = ev.getRawY() - startY;
                    if (!dragging && (startInHeader || scrollView.getScrollY() <= 0)
                            && dy > touchSlop && Math.abs(dy) > Math.abs(dx) * 1.15f) {
                        dragging = true;
                        startY = ev.getRawY() - Math.max(0f, getTranslationY());
                        dy = ev.getRawY() - startY;
                    }
                    if (dragging) {
                        float ty = Math.max(0f, dy);
                        setTranslationY(ty);
                        float p = Math.max(0f, Math.min(1f, ty / panelH));
                        scrim.setAlpha(1f - p);
                        return true;
                    }
                    return true;
                }
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL: {
                    float velocityY = 0f;
                    if (vt != null) {
                        vt.addMovement(ev);
                        vt.computeCurrentVelocity(1000);
                        velocityY = vt.getYVelocity();
                        recycleVt();
                    }
                    float currentTy = Math.max(0f, getTranslationY());
                    if (dragging) {
                        dragging = false;
                        float startProgress = Math.max(0f, Math.min(1f, currentTy / panelH));
                        sheetSpring.setImmediate(startProgress);
                        if (currentTy > panelH * 0.16f || velocityY > flingDismissVelocityPx) {
                            open = false;
                            sheetSpring.setParams(SpringPhysics.STIFFNESS_DISMISS, SpringPhysics.DAMPING_DISMISS);
                            sheetSpring.animateTo(1f, Math.max(0f, velocityY / panelH));
                        } else {
                            open = true;
                            sheetSpring.setParams(SpringPhysics.STIFFNESS_SHEET, SpringPhysics.DAMPING_SHEET);
                            sheetSpring.animateTo(0f, velocityY / panelH);
                        }
                        return true;
                    }
                    return true;
                }
            }
            return super.onTouchEvent(ev);
        }

        private void recycleVt() {
            if (vt != null) {
                vt.recycle();
                vt = null;
            }
        }
    }

    private void applySheetProgress(float p) {
        float panelH = sheetPanel.getHeight();
        if (panelH <= 0f) {
            panelH = getResources().getDisplayMetrics().heightPixels;
        }
        sheetPanel.setTranslationY(p * panelH);
        scrim.setAlpha(Math.max(0f, Math.min(1f, 1f - p)));
    }

    public void setListener(Listener listener) {
        this.listener = listener;
    }

    public void applyInsets(int topPx, int bottomPx) {
        LayoutParams lp = (LayoutParams) sheetPanel.getLayoutParams();
        lp.topMargin = topPx + ThemePalette.dp(getContext(), 42);
        sheetPanel.setLayoutParams(lp);
        scrollView.getChildAt(0).setPadding(
                ThemePalette.dp(getContext(), 14),
                0,
                ThemePalette.dp(getContext(), 14),
                ThemePalette.dp(getContext(), 20) + bottomPx);
    }

    public boolean isOpen() {
        return open;
    }

    public void show(String titleOrUrl, boolean canBack, boolean canForward,
                     boolean nightShade, int zoomPct, boolean desktopSite,
                     boolean blocking, int blockedCount) {
        titleText.setText(titleOrUrl == null || titleOrUrl.isEmpty() ? "Nueva pestaña" : titleOrUrl);
        backIcon.setTintAlpha(canBack ? 1f : 0.32f);
        fwdIcon.setTintAlpha(canForward ? 1f : 0.32f);
        nightSwitch.setChecked(nightShade, false);
        zoomValueText.setText(zoomPct + "%");
        desktopSwitch.setChecked(desktopSite, false);
        adBlockSwitch.setChecked(blocking, false);
        blockedCountText.setText(String.valueOf(blockedCount));
        scrollView.scrollTo(0, 0);

        open = true;
        setVisibility(VISIBLE);
        bringToFront();
        sheetSpring.setParams(SpringPhysics.STIFFNESS_SHEET, SpringPhysics.DAMPING_SHEET);
        if (sheetPanel.getHeight() == 0) {
            sheetSpring.setImmediate(1f);
            post(() -> {
                if (open) sheetSpring.animateTo(0f);
            });
        } else {
            sheetSpring.animateTo(0f);
        }
    }

    public void updateBlockedCount(int count) {
        blockedCountText.setText(String.valueOf(count));
    }

    public void updateZoom(int zoomPct) {
        zoomValueText.setText(zoomPct + "%");
    }

    public void updateNav(String titleOrUrl, boolean canBack, boolean canForward) {
        titleText.setText(titleOrUrl == null || titleOrUrl.isEmpty() ? "Nueva pestaña" : titleOrUrl);
        backIcon.setTintAlpha(canBack ? 1f : 0.32f);
        fwdIcon.setTintAlpha(canForward ? 1f : 0.32f);
    }

    public void hide() {
        if (!open) return;
        open = false;
        sheetSpring.setParams(SpringPhysics.STIFFNESS_DISMISS, SpringPhysics.DAMPING_DISMISS);
        sheetSpring.animateTo(1f);
    }

    private Icons.IconView addNavIcon(Context ctx, LinearLayout parent, Icons.Kind kind, Runnable action) {
        Icons.IconView icon = new Icons.IconView(ctx, kind, ThemePalette.SHEET_TEXT, 1.9f);
        icon.setContentDescription(kind == Icons.Kind.BACK ? "Atrás"
                : kind == Icons.Kind.FORWARD ? "Adelante" : "Recargar");
        icon.setClickable(true);
        icon.setOnClickListener(v -> {
            performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
            action.run();
        });
        SpringPhysics.attachPressScale(icon, 0.86f);
        int sz = ThemePalette.dp(ctx, 40);
        parent.addView(icon, new LinearLayout.LayoutParams(sz, sz));
        return icon;
    }

    private void addQuickPill(Context ctx, LinearLayout row, Icons.Kind kind, String desc,
                              boolean addRightMargin, Runnable action) {
        LinearLayout pill = new LinearLayout(ctx);
        pill.setOrientation(LinearLayout.VERTICAL);
        pill.setGravity(Gravity.CENTER);
        pill.setBackground(makeRounded(ctx, ThemePalette.SHEET_PILL, 22));
        pill.setContentDescription(desc);
        pill.setClickable(true);
        Icons.IconView icon = new Icons.IconView(ctx, kind, ThemePalette.SHEET_TEXT, 1.75f);
        int sz = ThemePalette.dp(ctx, 22);
        pill.addView(icon, new LinearLayout.LayoutParams(sz, sz));
        TextView label = new TextView(ctx);
        label.setText(desc);
        label.setTextColor(ThemePalette.SHEET_TEXT);
        label.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        label.setGravity(Gravity.CENTER);
        label.setPadding(0, ThemePalette.dp(ctx, 3), 0, 0);
        pill.addView(label);
        SpringPhysics.attachPressScale(pill, 0.94f);
        pill.setOnClickListener(v -> action.run());

        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.MATCH_PARENT, 1f);
        if (addRightMargin) {
            lp.rightMargin = ThemePalette.dp(ctx, 10);
        }
        row.addView(pill, lp);
    }

    private LinearLayout makeGroupCard(Context ctx, LinearLayout parent, int bottomMarginDp) {
        LinearLayout card = new LinearLayout(ctx);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setBackground(makeRounded(ctx, ThemePalette.SHEET_CARD, 20));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lp.bottomMargin = ThemePalette.dp(ctx, bottomMarginDp);
        parent.addView(card, lp);
        return card;
    }

    private void addTextRow(Context ctx, LinearLayout card, String label, Runnable action) {
        TextView tv = new TextView(ctx);
        tv.setText(label);
        tv.setTextColor(ThemePalette.SHEET_TEXT);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16f);
        tv.setGravity(Gravity.CENTER_VERTICAL);
        tv.setPadding(ThemePalette.dp(ctx, 18), 0, ThemePalette.dp(ctx, 18), 0);
        tv.setMinimumHeight(ThemePalette.dp(ctx, 50));
        tv.setClickable(true);
        tv.setOnClickListener(v -> action.run());
        card.addView(tv, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, ThemePalette.dp(ctx, 50)));
    }

    private void addRowWithAccessory(Context ctx, LinearLayout card, String label,
                                     View accessory, Runnable rowAction) {
        LinearLayout row = new LinearLayout(ctx);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(ThemePalette.dp(ctx, 18), 0, ThemePalette.dp(ctx, 14), 0);
        if (rowAction != null) {
            row.setClickable(true);
            row.setOnClickListener(v -> rowAction.run());
        }

        TextView tv = new TextView(ctx);
        tv.setText(label);
        tv.setTextColor(ThemePalette.SHEET_TEXT);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16f);
        row.addView(tv, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        row.addView(accessory);
        card.addView(row, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, ThemePalette.dp(ctx, 52)));
    }

    private void addDivider(Context ctx, LinearLayout card) {
        View d = new View(ctx);
        d.setBackgroundColor(ThemePalette.SHEET_DIVIDER);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, Math.max(1, ThemePalette.dp(ctx, 0.7f)));
        lp.leftMargin = ThemePalette.dp(ctx, 18);
        lp.rightMargin = ThemePalette.dp(ctx, 18);
        card.addView(d, lp);
    }

    private TextView makeStepBtn(Context ctx, String label) {
        TextView tv = new TextView(ctx);
        tv.setText(label);
        tv.setTextColor(ThemePalette.SHEET_TEXT);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18f);
        tv.setGravity(Gravity.CENTER);
        tv.setClickable(true);
        return tv;
    }

    private static GradientDrawable makeRounded(Context ctx, int color, float radiusDp) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(color);
        d.setCornerRadius(ThemePalette.dpf(ctx, radiusDp));
        return d;
    }
}
