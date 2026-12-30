package dev.lumen.mobile;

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
 * Exact grouped dark bottom sheet faithfully reproducing user Screenshot 2:
 * - Rounded top capsule sheet (#070709) with smooth scrim fade & spring drag-to-dismiss
 * - Top navigation pill (#1B1B1E): <, >, centered title/query (tappable), ↻
 * - Quick action row (3 equal #1B1B1E pills): Reader Mode, Copy Link, Share
 * - Group 1 (#17171A): Find on Page, Print
 * - Group 2 (#17171A): History, Bookmarks, Downloads
 * - Group 3 (#17171A): Night Shade (toggle), Page Zoom (- 100% +), Desktop Site (toggle),
 *                      Translate, Block Ads and Trackers (live count + green toggle), Site Settings
 * - Group 4 (#17171A): Open in Default Browser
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
    private final LinearLayout sheetPanel;
    private final ScrollView scrollView;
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
    private Listener listener;
    private boolean open;
    private int bottomInsetPx;
    private int topInsetPx;

    public MenuSheetView(Context ctx) {
        super(ctx);
        touchSlop = ViewConfiguration.get(ctx).getScaledTouchSlop();
        setVisibility(GONE);

        // Dim scrim over peeking webpage header (matches Screenshot 2)
        scrim = new View(ctx);
        scrim.setBackgroundColor(0x99000000);
        scrim.setAlpha(0f);
        scrim.setOnClickListener(v -> hide());
        addView(scrim, new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT));

        // Rounded sheet panel
        sheetPanel = new LinearLayout(ctx);
        sheetPanel.setOrientation(LinearLayout.VERTICAL);
        GradientDrawable panelBg = new GradientDrawable();
        panelBg.setColor(ThemePalette.SHEET_BG);
        float topR = ThemePalette.dpf(ctx, 28);
        panelBg.setCornerRadii(new float[]{topR, topR, topR, topR, 0, 0, 0, 0});
        panelBg.setStroke(Math.max(1, ThemePalette.dp(ctx, 0.7f)), 0x18FFFFFF);
        sheetPanel.setBackground(panelBg);
        sheetPanel.setClickable(true);

        LayoutParams panelLp = new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT);
        panelLp.topMargin = ThemePalette.dp(ctx, 74);
        addView(sheetPanel, panelLp);

        // Subtle drag handle inside top edge
        FrameLayout handleWrap = new FrameLayout(ctx);
        View handle = new View(ctx);
        GradientDrawable hBg = new GradientDrawable();
        hBg.setColor(0x38FFFFFF);
        hBg.setCornerRadius(ThemePalette.dpf(ctx, 2));
        handle.setBackground(hBg);
        FrameLayout.LayoutParams hLp = new FrameLayout.LayoutParams(
                ThemePalette.dp(ctx, 36), ThemePalette.dp(ctx, 4), Gravity.CENTER);
        handleWrap.addView(handle, hLp);
        sheetPanel.addView(handleWrap, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, ThemePalette.dp(ctx, 18)));

        scrollView = new ScrollView(ctx);
        scrollView.setVerticalScrollBarEnabled(false);
        scrollView.setOverScrollMode(OVER_SCROLL_NEVER);
        sheetPanel.addView(scrollView, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));

        LinearLayout content = new LinearLayout(ctx);
        content.setOrientation(LinearLayout.VERTICAL);
        int side = ThemePalette.dp(ctx, 14);
        content.setPadding(side, ThemePalette.dp(ctx, 2), side, ThemePalette.dp(ctx, 24));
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

        // 2) Quick action row (3 equal rounded pills): Reader, Copy Link, Share
        LinearLayout quickRow = new LinearLayout(ctx);
        quickRow.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams qRowLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, ThemePalette.dp(ctx, 44));
        qRowLp.bottomMargin = ThemePalette.dp(ctx, 14);
        content.addView(quickRow, qRowLp);

        addQuickPill(ctx, quickRow, Icons.Kind.READER, "Reader Mode", true, () -> {
            hide();
            if (listener != null) listener.onReaderMode();
        });
        addQuickPill(ctx, quickRow, Icons.Kind.LINK, "Copy Link", true, () -> {
            performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
            if (listener != null) listener.onCopyLink();
            hide();
        });
        addQuickPill(ctx, quickRow, Icons.Kind.SHARE, "Share", false, () -> {
            hide();
            if (listener != null) listener.onShare();
        });

        // 3) Group 1: Find on Page, Print
        LinearLayout g1 = makeGroupCard(ctx, content, 14);
        addTextRow(ctx, g1, "Find on Page", () -> {
            hide();
            if (listener != null) listener.onFindOnPage();
        });
        addDivider(ctx, g1);
        addTextRow(ctx, g1, "Print", () -> {
            hide();
            if (listener != null) listener.onPrint();
        });

        // 4) Group 2: History, Bookmarks, Downloads
        LinearLayout g2 = makeGroupCard(ctx, content, 14);
        addTextRow(ctx, g2, "History", () -> {
            hide();
            if (listener != null) listener.onHistory();
        });
        addDivider(ctx, g2);
        addTextRow(ctx, g2, "Bookmarks", () -> {
            hide();
            if (listener != null) listener.onBookmarks();
        });
        addDivider(ctx, g2);
        addTextRow(ctx, g2, "Downloads", () -> {
            hide();
            if (listener != null) listener.onDownloads();
        });

        // 5) Group 3: Night Shade, Page Zoom, Desktop Site, Translate, Block Ads, Site Settings
        LinearLayout g3 = makeGroupCard(ctx, content, 14);

        nightSwitch = new ToggleSwitchView(ctx);
        nightSwitch.setOnToggleListener(on -> {
            if (listener != null) listener.onToggleNightShade(on);
        });
        addRowWithAccessory(ctx, g3, "Night Shade", nightSwitch, () -> nightSwitch.performClick());
        addDivider(ctx, g3);

        // Page Zoom inline stepper:  −   100%   +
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
        addRowWithAccessory(ctx, g3, "Page Zoom", stepper, null);
        addDivider(ctx, g3);

        desktopSwitch = new ToggleSwitchView(ctx);
        desktopSwitch.setOnToggleListener(on -> {
            if (listener != null) listener.onToggleDesktopSite(on);
        });
        addRowWithAccessory(ctx, g3, "Desktop Site", desktopSwitch, () -> desktopSwitch.performClick());
        addDivider(ctx, g3);

        addTextRow(ctx, g3, "Translate", () -> {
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
        blockTitle.setText("Block Ads and Trackers");
        blockTitle.setTextColor(ThemePalette.SHEET_TEXT);
        blockTitle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16f);
        TextView blockSub = new TextView(ctx);
        blockSub.setText("381 rules · 19 path tokens");
        blockSub.setTextColor(ThemePalette.SHEET_TEXT_MUTED);
        blockSub.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f);
        blockLabels.addView(blockTitle);
        blockLabels.addView(blockSub);
        blockRow.addView(blockLabels, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        blockRow.addView(blockAccessory);
        g3.addView(blockRow, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, ThemePalette.dp(ctx, 56)));
        addDivider(ctx, g3);

        addTextRow(ctx, g3, "Site Settings", () -> {
            hide();
            if (listener != null) listener.onSiteSettings();
        });

        // 6) Group 4: Open in Default Browser
        LinearLayout g4 = makeGroupCard(ctx, content, 0);
        addTextRow(ctx, g4, "Open in Default Browser", () -> {
            hide();
            if (listener != null) listener.onOpenExternal();
        });

        // Drag-to-dismiss spring
        sheetSpring = new SpringPhysics.SpringRunner(1f, SpringPhysics.STIFFNESS_SHEET, SpringPhysics.DAMPING_SHEET);
        sheetSpring.setUpdateListener(this::applySheetProgress);
        sheetSpring.setEndListener(() -> {
            if (!open) {
                setVisibility(GONE);
                if (listener != null) listener.onDismissed();
            }
        });

        attachDragToDismiss(handleWrap);
        attachDragToDismiss(navPill);
    }

    @SuppressLint("ClickableViewAccessibility")
    private void attachDragToDismiss(View dragView) {
        final float[] downY = {0f};
        final boolean[] dragging = {false};
        final VelocityTracker[] vt = {null};
        dragView.setOnTouchListener((v, e) -> {
            float panelH = Math.max(1f, sheetPanel.getHeight());
            switch (e.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    downY[0] = e.getRawY();
                    dragging[0] = false;
                    sheetSpring.cancel();
                    if (vt[0] != null) vt[0].recycle();
                    vt[0] = VelocityTracker.obtain();
                    vt[0].addMovement(e);
                    return true;
                case MotionEvent.ACTION_MOVE:
                    if (vt[0] != null) vt[0].addMovement(e);
                    float dy = e.getRawY() - downY[0];
                    if (!dragging[0] && dy > touchSlop) {
                        dragging[0] = true;
                    }
                    if (dragging[0]) {
                        float p = Math.max(0f, Math.min(1f, dy / panelH));
                        applySheetProgress(p);
                    }
                    return true;
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL:
                    if (vt[0] != null) {
                        vt[0].addMovement(e);
                        vt[0].computeCurrentVelocity(1000);
                    }
                    float vy = vt[0] != null ? vt[0].getYVelocity() : 0f;
                    float dyEnd = e.getRawY() - downY[0];
                    if (vt[0] != null) {
                        vt[0].recycle();
                        vt[0] = null;
                    }
                    if (dragging[0] && (dyEnd > panelH * 0.24f || vy > 1200f)) {
                        open = false;
                        sheetSpring.animateTo(1f, Math.max(0f, vy / panelH));
                    } else if (dragging[0]) {
                        open = true;
                        sheetSpring.animateTo(0f, vy / panelH);
                    } else if (e.getActionMasked() == MotionEvent.ACTION_UP && dragView != titleText) {
                        // Let inner children receive clicks normally when not dragging
                    }
                    return dragging[0];
            }
            return false;
        });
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
        this.topInsetPx = topPx;
        this.bottomInsetPx = bottomPx;
        LayoutParams lp = (LayoutParams) sheetPanel.getLayoutParams();
        lp.topMargin = topPx + ThemePalette.dp(getContext(), 42);
        sheetPanel.setLayoutParams(lp);
        scrollView.getChildAt(0).setPadding(
                ThemePalette.dp(getContext(), 14),
                ThemePalette.dp(getContext(), 2),
                ThemePalette.dp(getContext(), 14),
                ThemePalette.dp(getContext(), 20) + bottomPx);
    }

    public boolean isOpen() {
        return open;
    }

    public void show(String titleOrUrl, boolean canBack, boolean canForward,
                     boolean nightShade, int zoomPct, boolean desktopSite,
                     boolean blocking, int blockedCount) {
        titleText.setText(titleOrUrl == null || titleOrUrl.isEmpty() ? "New Tab" : titleOrUrl);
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
        titleText.setText(titleOrUrl == null || titleOrUrl.isEmpty() ? "New Tab" : titleOrUrl);
        backIcon.setTintAlpha(canBack ? 1f : 0.32f);
        fwdIcon.setTintAlpha(canForward ? 1f : 0.32f);
    }

    public void hide() {
        if (!open) return;
        open = false;
        sheetSpring.animateTo(1f);
    }

    private Icons.IconView addNavIcon(Context ctx, LinearLayout parent, Icons.Kind kind, Runnable action) {
        Icons.IconView icon = new Icons.IconView(ctx, kind, ThemePalette.SHEET_TEXT, 1.9f);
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
        FrameLayout pill = new FrameLayout(ctx);
        pill.setBackground(makeRounded(ctx, ThemePalette.SHEET_PILL, 22));
        pill.setContentDescription(desc);
        pill.setClickable(true);
        Icons.IconView icon = new Icons.IconView(ctx, kind, ThemePalette.SHEET_TEXT, 1.75f);
        int sz = ThemePalette.dp(ctx, 22);
        pill.addView(icon, new FrameLayout.LayoutParams(sz, sz, Gravity.CENTER));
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
