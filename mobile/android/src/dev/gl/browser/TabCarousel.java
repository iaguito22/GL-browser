package dev.gl.browser;

import android.animation.ValueAnimator;
import android.content.Context;
import android.view.Gravity;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.VelocityTracker;
import android.view.View;
import android.view.ViewConfiguration;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.animation.PathInterpolator;
import android.widget.FrameLayout;

import static dev.gl.browser.CarouselGesture.Axis;

/** The position is measured in pages, so rotation does not change the selected tab. */
final class TabCarousel extends FrameLayout {
    interface Adapter {
        View card(int index);
        void close(int index);
        void position(float page, int index);
    }

    private final Adapter adapter;
    private final int slop;
    private final float density;
    private boolean armed;
    private final SpringPhysics.SpringRunner slide = new SpringPhysics.SpringRunner(0, 490, 39);
    private final SpringPhysics.SpringRunner lift = new SpringPhysics.SpringRunner(0, 480, 38);
    private final SpringPhysics.SpringRunner gap = new SpringPhysics.SpringRunner(0, 460, 39);
    private int count, center, width, height, stride;
    private int fillingFrom;
    private float departure;
    private float startX, startY, startPage;
    private boolean startedOnCard;
    private Axis axis = Axis.WAIT;
    private VelocityTracker tracker;
    private ValueAnimator dismissal;

    TabCarousel(Context context, Adapter adapter) {
        super(context);
        this.adapter = adapter;
        density = getResources().getDisplayMetrics().density;
        slop = ViewConfiguration.get(context).getScaledTouchSlop();
        slide.setUpdateListener(this::positionCards);
        lift.setUpdateListener(y -> positionCards(slide.getValue()));
        gap.setUpdateListener(g -> positionCards(slide.getValue()));
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_YES);

    }

    int index() { return center; }

    View centeredCard() { return findViewWithTag(center); }

    void openCenter() {
        View card = centeredCard();
        if (card != null && dismissal == null) card.performClick();
    }

    void seek(float page) {
        if (dismissal != null || count == 0) return;
        slide.setImmediate(Math.max(0, Math.min(count - 1, page)));
    }

    void bind(int size, int index) {
        clear();
        count = size;
        center = index;
        slide.setImmediate(index);
        requestLayout();
    }

    void clear() {
        recycleTracker();
        slide.cancel();
        if (dismissal != null) {
            dismissal.removeAllListeners();
            dismissal.cancel();
            dismissal = null;
        }
        count = 0;
        departure = 0;
        armed = false;
        gap.setImmediate(0);
        lift.setImmediate(0);
        removeAllViews();
    }

    @Override protected void onMeasure(int widthSpec, int heightSpec) {
        int w = MeasureSpec.getSize(widthSpec), h = MeasureSpec.getSize(heightSpec);
        width = Math.min(Math.round(w * .735f), dp(460));
        height = Math.max(1, h - dp(h > dp(300) ? 24 : 8));
        // Preserve the sides of tall pages, including controls near the edge.
        height = Math.min(height, Math.round(width * 2.01f) + dp(66));
        stride = width + dp(12);
        for (int i = 0; i < getChildCount(); i++) {
            LayoutParams params = (LayoutParams) getChildAt(i).getLayoutParams();
            params.width = width;
            params.height = height;
        }
        super.onMeasure(widthSpec, heightSpec);
    }

    @Override protected void onLayout(boolean changed, int l, int t, int r, int b) {
        super.onLayout(changed, l, t, r, b);
        positionCards(slide.getValue());
    }

    private int dp(float value) { return Math.round(value * density); }

    // Only the current card and its neighbours need views, even in a very large session.
    private void mount() {
        for (int i = getChildCount() - 1; i >= 0; i--) {
            if (Math.abs((int) getChildAt(i).getTag() - center) > 2) removeViewAt(i);
        }
        for (int i = Math.max(0, center - 2); i <= Math.min(count - 1, center + 2); i++) {
            if (findViewWithTag(i) != null) continue;
            View card = adapter.card(i);
            card.setTag(i);
            addView(card, new LayoutParams(width, height, Gravity.CENTER));
        }
    }

    private void positionCards(float page) {
        if (count == 0) return;
        int next = Math.max(0, Math.min(count - 1, Math.round(page)));
        if (next != center || getChildCount() == 0) {
            if (axis == Axis.PAGE && next != center) performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
            center = next;
            mount();
            setContentDescription("Pestaña " + (center + 1) + " de " + count);
        }
        for (int i = 0; i < getChildCount(); i++) {
            View card = getChildAt(i);
            int index = (int) card.getTag();
            float offset = index - page;
            // Keep the opposite side anchored while one neighbour fills the gap.
            if ((index - center) * fillingFrom >= 0) offset += gap.getValue();
            if ((index - center) * fillingFrom > 0) offset -= departure * fillingFrom;
            float distance = Math.min(1, Math.abs(offset));
            float y = index == center ? lift.getValue() : 0;
            float away = Math.min(1, Math.abs(y) / Math.max(1, height));
            float scale = 1 - distance * distance * .105f - away * .15f;
            float side = Math.max(-1, Math.min(1, offset));
            card.setTranslationX(offset * stride - side * width * .063f);
            card.setTranslationY(y + distance * dp(9));
            card.setRotation(side * 1.05f);
            card.setScaleX(scale);
            card.setScaleY(scale);
            card.setAlpha((1 - distance * .28f) * (1 - away * away));
            // The caption belongs to its page and fades out before reaching the edge.
            ((FrameLayout) card).getChildAt(0).setAlpha(Math.max(0, 1 - distance * 1.65f - away * 2));
            card.setImportantForAccessibility(index == center
                    ? IMPORTANT_FOR_ACCESSIBILITY_YES : IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS);
        }
        adapter.position(Math.max(0, Math.min(count - 1, page)), center);
    }

    void snap(int destination) {
        if (dismissal == null && destination >= 0 && destination < count) {
            // A large jump must not inflate dozens of intermediate cards on the UI thread.
            float delta = destination - slide.getValue();
            if (Math.abs(delta) > 3) seek(destination - Math.signum(delta));
            slide.animateTo(destination, 0);
        }
    }

    @Override public void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo info) {
        super.onInitializeAccessibilityNodeInfo(info);
        info.setScrollable(count > 1);
        if (center > 0) info.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_SCROLL_BACKWARD);
        if (center + 1 < count) info.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_SCROLL_FORWARD);
    }

    @Override public boolean performAccessibilityAction(int action, android.os.Bundle args) {
        if (action == AccessibilityNodeInfo.ACTION_SCROLL_FORWARD && center + 1 < count) snap(center + 1);
        else if (action == AccessibilityNodeInfo.ACTION_SCROLL_BACKWARD && center > 0) snap(center - 1);
        else return super.performAccessibilityAction(action, args);
        return true;
    }

    // Let taps through to the card and its close button. Once a drag starts, keep
    // the axis locked until release and let Android cancel the original click.
    @Override public boolean onInterceptTouchEvent(MotionEvent event) {
        return axis != Axis.WAIT;
    }

    @android.annotation.SuppressLint("ClickableViewAccessibility")
    @Override public boolean onTouchEvent(MotionEvent event) { return true; }

    @Override public boolean dispatchTouchEvent(MotionEvent e) {
        if (count == 0 || dismissal != null || stride == 0) return true;
        int action = e.getActionMasked();
        if (action == MotionEvent.ACTION_DOWN) {
            recycleTracker();
            slide.cancel();
            startPage = slide.getValue();
            startX = e.getX();
            startY = e.getY();
            startedOnCard = Math.abs(startX - getWidth() / 2f) <= width / 2f
                    && Math.abs(startY - getHeight() / 2f) <= height / 2f;
            tracker = VelocityTracker.obtain();
            armed = false;
            axis = Axis.WAIT;
        }
        if (tracker == null) return true;
        tracker.addMovement(e);
        float dx = e.getX() - startX, dy = e.getY() - startY;
        if (e.getPointerCount() > 1 || action == MotionEvent.ACTION_CANCEL) axis = Axis.IGNORE;
        if (action == MotionEvent.ACTION_MOVE) {
            if (axis == Axis.WAIT) axis = CarouselGesture.axis(dx, dy, slop, startedOnCard);
            if (axis == Axis.PAGE) {
                float target = startPage - dx / stride;
                if (target < 0) target *= .18f;
                if (target > count - 1) target = count - 1 + (target - count + 1) * .18f;
                slide.setImmediate(target);
            } else if (axis == Axis.LIFT) {
                lift.setImmediate(Math.min(0, dy + slop));
                boolean ready = CarouselGesture.dismiss(dx, dy, 0, height, density);
                if (ready && !armed) performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
                armed = ready;
            }
        }
        boolean consumed = super.dispatchTouchEvent(e);
        if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) {
            if (tracker == null) return consumed;
            tracker.computeCurrentVelocity(1000);
            float vx = -tracker.getXVelocity() / stride;
            float vy = tracker.getYVelocity();
            if (axis == Axis.PAGE) {
                int target = CarouselGesture.target(startPage, slide.getValue(), vx, count);
                slide.animateTo(target, Math.max(-4, Math.min(4, vx)));
            } else if (axis == Axis.LIFT && CarouselGesture.dismiss(dx, dy, vy, height, density)) {
                dismiss();
            } else {
                if (!slide.isRunning()) snap(center);
                lift.animateTo(0, 0);
            }
            recycleTracker();
        }
        return consumed;
    }

    private void recycleTracker() {
        if (tracker != null) tracker.recycle();
        tracker = null;
        axis = Axis.WAIT;
    }

    void dismiss() {
        if (dismissal != null || count == 0) return;
        if (!armed) performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
        slide.setImmediate(center);
        int removed = center;
        boolean last = removed == count - 1;
        boolean single = count == 1;
        fillingFrom = last ? -1 : 1;
        float start = lift.getValue();
        dismissal = ValueAnimator.ofFloat(0, 1);
        dismissal.setDuration(start == 0 ? 240 : 185);
        dismissal.setInterpolator(new PathInterpolator(.32f, 0, .66f, 1));
        dismissal.addUpdateListener(a -> {
            float p = (float) a.getAnimatedValue();
            departure = .48f * p * p;
            lift.setImmediate(start - (getHeight() + start) * p);
        });
        dismissal.addListener(new android.animation.AnimatorListenerAdapter() {
            @Override public void onAnimationEnd(android.animation.Animator a) {
                dismissal = null;
                adapter.close(removed);
                if (single || count == 0) return;
                fillingFrom = last ? -1 : 1;
                gap.setImmediate(.52f * fillingFrom);
                gap.animateTo(0, -6 * fillingFrom);
            }
        });
        dismissal.start();
    }
}
