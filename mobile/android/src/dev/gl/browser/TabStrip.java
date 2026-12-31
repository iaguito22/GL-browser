package dev.gl.browser;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewConfiguration;

import java.util.List;

/** A filmstrip that shares the carousel's fractional position, including during a fling. */
final class TabStrip extends View {
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private final RectF rect = new RectF();
    private final Path mask = new Path();
    private final TabCarousel carousel;
    private final float dp;
    private final int slop;
    private List<BrowserState.Tab> tabs;
    private float page, down, startPage;
    private boolean dragging;

    TabStrip(Context context, TabCarousel carousel) {
        super(context);
        this.carousel = carousel;
        dp = getResources().getDisplayMetrics().density;
        slop = ViewConfiguration.get(context).getScaledTouchSlop();
        // The carousel exposes the same navigation through its TalkBack scroll actions.
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
    }

    void bind(List<BrowserState.Tab> tabs) {
        this.tabs = tabs;
        invalidate();
    }

    void setPage(float page) {
        this.page = page;
        invalidate();
    }

    private float pitch() {
        return Math.min(43 * dp, getWidth() / (float) Math.min(8, Math.max(1, tabs.size())));
    }

    private float first(float step) {
        float mid = getWidth() / 2f;
        float half = (tabs.size() - 1) * step / 2;
        if (half <= mid - step / 2) return mid - half;
        return Math.max(getWidth() - step / 2 - 2 * half, Math.min(step / 2, mid - page * step));
    }

    @Override protected void onDraw(Canvas canvas) {
        if (tabs == null || tabs.isEmpty()) return;
        float step = pitch(), x0 = first(step), y = getHeight() / 2f;
        int from = Math.max(0, (int) (-x0 / step) - 1);
        for (int i = from; i < tabs.size() && x0 + i * step < getWidth() + step; i++) {
            BrowserState.Tab tab = tabs.get(i);
            float focus = Math.max(0, 1 - Math.abs(i - page));
            float x = x0 + i * step;
            float w = Math.min(27 * dp, step * .64f) * (.84f + focus * .16f);
            float h = w * 1.65f;
            rect.set(x - w / 2, y - h / 2, x + w / 2, y + h / 2);
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(0xFF363549);
            canvas.drawRoundRect(rect, 5 * dp, 5 * dp, paint);
            Bitmap thumb = tab.thumbnail;
            if (thumb != null && !thumb.isRecycled()) {
                mask.rewind();
                mask.addRoundRect(rect, 5 * dp, 5 * dp, Path.Direction.CW);
                canvas.save();
                canvas.clipPath(mask);
                paint.setAlpha((int) (152 + 103 * focus));
                canvas.drawBitmap(thumb, null, rect, paint);
                canvas.restore();
            } else {
                paint.setColor(GLCore.badgeColor(GLCore.displayHost(tab.url)));
                canvas.drawCircle(x, y, w * .23f, paint);
            }
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(dp);
            paint.setColor(0x40FFFFFF);
            canvas.drawRoundRect(rect, 5 * dp, 5 * dp, paint);
            if (focus > 0) {
                rect.inset(-3 * dp, -3 * dp);
                paint.setStrokeWidth(1.7f * dp);
                paint.setColor(0xFFE0D9FF);
                paint.setAlpha((int) (255 * focus));
                canvas.drawRoundRect(rect, 8 * dp, 8 * dp, paint);
            }
        }
    }

    @android.annotation.SuppressLint("ClickableViewAccessibility")
    @Override public boolean onTouchEvent(MotionEvent event) {
        if (tabs == null || tabs.isEmpty()) return false;
        float x = event.getX();
        switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                down = x;
                startPage = page;
                dragging = false;
                break;
            case MotionEvent.ACTION_MOVE:
                if (!dragging && Math.abs(x - down) > slop) dragging = true;
                if (dragging) {
                    int old = carousel.index();
                    carousel.seek(startPage + (x - down) / pitch());
                    if (old != carousel.index()) performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
                }
                break;
            case MotionEvent.ACTION_UP:
                if (dragging) carousel.snap(carousel.index());
                else {
                    int target = Math.round((x - first(pitch())) / pitch());
                    if (target == carousel.index()) carousel.openCenter();
                    else carousel.snap(target);
                }
                break;
            case MotionEvent.ACTION_CANCEL:
                carousel.snap(carousel.index());
                break;
        }
        return true;
    }
}
