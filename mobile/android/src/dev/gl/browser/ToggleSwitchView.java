package dev.gl.browser;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.HapticFeedbackConstants;
import android.view.View;

/**
 * Spring-animated capsule toggle switch with quiet borderless finish.
 */
public final class ToggleSwitchView extends View {
    public interface OnToggleListener {
        void onToggled(boolean checked);
    }

    private final Paint trackPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint thumbPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint shadowPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF trackRect = new RectF();
    private final SpringPhysics.SpringRunner spring;

    private boolean checked;
    private int activeColor = ThemePalette.SHEET_TOGGLE_GREEN;
    private int offColor = ThemePalette.SHEET_TOGGLE_OFF;
    private OnToggleListener listener;

    public ToggleSwitchView(Context ctx) {
        super(ctx);
        spring = new SpringPhysics.SpringRunner(0f, 520f, 36f);
        spring.setUpdateListener(v -> invalidate());
        thumbPaint.setColor(Color.WHITE);
        shadowPaint.setColor(0x30000000);
        setClickable(true);
        setFocusable(true);
        setOnClickListener(v -> {
            setChecked(!checked, true);
            performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
            if (listener != null) {
                listener.onToggled(checked);
            }
        });
    }

    public void setActiveColor(int color) {
        this.activeColor = color;
        invalidate();
    }

    public void setOffColor(int color) {
        this.offColor = color;
        invalidate();
    }

    public void setOnToggleListener(OnToggleListener listener) {
        this.listener = listener;
    }

    public boolean isChecked() {
        return checked;
    }

    public void setChecked(boolean checked, boolean animate) {
        this.checked = checked;
        if (animate) {
            spring.animateTo(checked ? 1f : 0f);
        } else {
            spring.setImmediate(checked ? 1f : 0f);
        }
    }

    @Override
    protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        setMeasuredDimension(ThemePalette.dp(getContext(), 50), ThemePalette.dp(getContext(), 30));
    }

    @Override
    protected void onDraw(Canvas c) {
        float w = getWidth();
        float h = getHeight();
        float t = spring.getValue();
        float clampedT = Math.max(0f, Math.min(1f, t));

        trackRect.set(0f, 0f, w, h);
        trackPaint.setColor(ThemePalette.lerpColor(offColor, activeColor, clampedT));
        c.drawRoundRect(trackRect, h * 0.5f, h * 0.5f, trackPaint);

        float pad = ThemePalette.dpf(getContext(), 2.5f);
        float r = (h - pad * 2f) * 0.5f;
        float minCx = pad + r;
        float maxCx = w - pad - r;
        float cx = minCx + (maxCx - minCx) * t;
        float cy = h * 0.5f;

        c.drawCircle(cx, cy + ThemePalette.dpf(getContext(), 1f), r, shadowPaint);
        c.drawCircle(cx, cy, r, thumbPaint);
    }
}
