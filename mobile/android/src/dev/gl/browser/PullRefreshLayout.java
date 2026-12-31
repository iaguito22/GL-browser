package dev.gl.browser;

import android.animation.ObjectAnimator;
import android.animation.ValueAnimator;
import android.content.Context;
import android.os.SystemClock;
import android.view.animation.DecelerateInterpolator;
import android.view.animation.LinearInterpolator;
import android.view.animation.OvershootInterpolator;
import android.graphics.drawable.GradientDrawable;
import android.view.Gravity;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.ViewConfiguration;
import android.webkit.WebView;
import android.widget.FrameLayout;

import java.util.function.Supplier;

/** Observe the WebView's drag without taking away pinch zoom or horizontal swipes. */
final class PullRefreshLayout extends FrameLayout {
    private final Icons.IconView arrow;
    private final int slop, threshold;
    private final Runnable refresh;
    private final Supplier<WebView> currentPage;
    private float startX, startY;
    private boolean tracking, pulling, armed, checking;
    private int gesture;
    private ObjectAnimator spin;
    private long started;
    private final Runnable dismiss = this::reset;

    PullRefreshLayout(Context ctx, Supplier<WebView> currentPage, Runnable refresh) {
        super(ctx);
        this.refresh = refresh;
        this.currentPage = currentPage;
        slop = ViewConfiguration.get(ctx).getScaledTouchSlop();
        threshold = ThemePalette.dp(ctx, 88);
        arrow = new Icons.IconView(ctx, Icons.Kind.RELOAD, 0xFFE0D6FF, 2f);
        GradientDrawable bg = new GradientDrawable();
        bg.setShape(GradientDrawable.OVAL);
        bg.setColor(0xFF242429);
        arrow.setBackground(bg);
        arrow.setElevation(ThemePalette.dp(ctx, 5));
        arrow.setVisibility(INVISIBLE);
        int size = ThemePalette.dp(ctx, 38);
        addView(arrow, new LayoutParams(size, size, Gravity.TOP | Gravity.CENTER_HORIZONTAL));
    }

    private void checkTarget(WebView page) {
        if (!page.getSettings().getJavaScriptEnabled()) return;
        // A map, iframe or nested scroller may still have room above the finger.
        checking = true;
        int id = gesture;
        float x = startX / getWidth(), y = startY / getHeight();
        page.evaluateJavascript("(()=>{let e=document.elementFromPoint(innerWidth*" + x + ",innerHeight*" + y + ");"
                + "for(;e&&e!==document.scrollingElement;e=e.parentElement){"
                + "if(e.matches('iframe,video,canvas,textarea,input,[contenteditable=true]'))return false;"
                + "let s=getComputedStyle(e);if(s.touchAction==='none'||"
                + "(/auto|scroll/.test(s.overflowY)&&(e.scrollTop>0||s.overscrollBehaviorY!=='auto')))return false}"
                + "return true})()", result -> {
            if (id != gesture) return;
            checking = false;
            if ("false".equals(result)) tracking = false;
        });
    }

    @Override public boolean dispatchTouchEvent(MotionEvent event) {
        if (spin != null) return super.dispatchTouchEvent(event);
        int action = event.getActionMasked();
        if (action == MotionEvent.ACTION_DOWN) {
            reset();
            if (currentPage.get() != null && !currentPage.get().canScrollVertically(-1)) {
                startX = event.getX();
                startY = event.getY();
                tracking = true;
            }
        } else if (tracking) {
            float dx = event.getX() - startX, dy = event.getY() - startY;
            if (event.getPointerCount() > 1 || action == MotionEvent.ACTION_CANCEL
                    || currentPage.get() == null || currentPage.get().canScrollVertically(-1)) {
                reset();
            } else if (action == MotionEvent.ACTION_MOVE) {
                if (!pulling && Math.max(Math.abs(dx), Math.abs(dy)) > slop) {
                    if (dy < Math.abs(dx) * 1.4f) {
                        reset();
                    } else {
                        pulling = true;
                        checkTarget(currentPage.get());
                    }
                }
                if (pulling && !checking) {
                    float p = Math.max(0f, (dy - slop) / threshold);
                    if (p >= 1 && !armed) performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
                    armed = p >= 1;
                    arrow.animate().cancel();
                    arrow.setVisibility(VISIBLE);
                    arrow.setAlpha(Math.min(1, p * 1.6f));
                    float progress = Math.min(1f, p);
                    float stretch = .32f * (1f - (float)Math.exp(-Math.max(0, p - 1f) * 1.8f));
                    float scale = .68f + .32f * progress + .14f * stretch;
                    arrow.setScaleX(scale);
                    arrow.setScaleY(scale);
                    arrow.setTranslationY(-arrow.getHeight() + threshold * .68f * (progress + stretch));
                    arrow.setRotation(270f * progress + 110f * stretch);
                    arrow.setContentDescription(armed ? "Suelta para recargar" : "Desliza para recargar");
                }
            } else if (action == MotionEvent.ACTION_UP) {
                boolean reload = armed && dy >= threshold + slop;
                if (reload) {
                    MotionEvent cancel = MotionEvent.obtain(event);
                    cancel.setAction(MotionEvent.ACTION_CANCEL);
                    super.dispatchTouchEvent(cancel);
                    cancel.recycle();
                    startRefresh();
                    refresh.run();
                    return true;
                }
                reset();
            }
        }
        return super.dispatchTouchEvent(event);
    }

    private void startRefresh() {
        gesture++;
        tracking = pulling = checking = armed = false;
        started = SystemClock.uptimeMillis();
        arrow.setContentDescription("Recargando");
        arrow.animate().translationY(threshold * .16f).scaleX(1f).scaleY(1f)
                .setInterpolator(new OvershootInterpolator(.9f)).setDuration(240).start();
        spin = ObjectAnimator.ofFloat(arrow, ROTATION, arrow.getRotation(), arrow.getRotation() + 360f);
        spin.setInterpolator(new LinearInterpolator());
        spin.setDuration(760);
        spin.setRepeatCount(ValueAnimator.INFINITE);
        if (ValueAnimator.areAnimatorsEnabled()) spin.start();
        postDelayed(dismiss, 15000);
    }

    void finishRefresh() {
        if (spin == null) return;
        removeCallbacks(dismiss);
        postDelayed(dismiss, Math.max(0, 360 - (SystemClock.uptimeMillis() - started)));
    }

    @Override protected void onDetachedFromWindow() {
        reset();
        arrow.animate().cancel();
        arrow.setVisibility(INVISIBLE);
        super.onDetachedFromWindow();
    }

    void reset() {
        removeCallbacks(dismiss);
        if (spin != null) {
            spin.cancel();
            spin = null;
        }
        gesture++;
        tracking = pulling = checking = armed = false;
        if (arrow.getVisibility() == VISIBLE) {
            arrow.animate().cancel();
            arrow.animate().translationY(-arrow.getHeight()).alpha(0).scaleX(.72f).scaleY(.72f)
                    .setInterpolator(new DecelerateInterpolator()).setDuration(210)
                    .withEndAction(() -> arrow.setVisibility(INVISIBLE)).start();
        }
    }
}
