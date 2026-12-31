package dev.gl.browser;

import android.content.Context;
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
        int size = ThemePalette.dp(ctx, 42);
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
                    arrow.setTranslationY(-arrow.getHeight() + threshold * .68f * Math.min(1.35f, p));
                    arrow.setRotation(270 * Math.min(1, p));
                    arrow.setContentDescription(armed ? "Suelta para recargar" : "Desliza para recargar");
                }
            } else if (action == MotionEvent.ACTION_UP) {
                boolean reload = armed && dy >= threshold + slop;
                if (reload) {
                    MotionEvent cancel = MotionEvent.obtain(event);
                    cancel.setAction(MotionEvent.ACTION_CANCEL);
                    super.dispatchTouchEvent(cancel);
                    cancel.recycle();
                    refresh.run();
                }
                reset();
                if (reload) return true;
            }
        }
        return super.dispatchTouchEvent(event);
    }

    void reset() {
        gesture++;
        tracking = pulling = checking = armed = false;
        if (arrow.getVisibility() == VISIBLE) {
            arrow.animate().translationY(-arrow.getHeight()).alpha(0).setDuration(180)
                    .withEndAction(() -> arrow.setVisibility(INVISIBLE)).start();
        }
    }
}
