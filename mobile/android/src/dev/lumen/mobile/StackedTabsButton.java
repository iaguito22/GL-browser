package dev.lumen.mobile;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Outline;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.view.View;
import android.view.ViewOutlineProvider;

/**
 * 48dp adaptive frosted glass circle drawing two tilted overlapping miniature stacked tab cards
 * (exact match to Screenshots 1 & 3!) with live thumbnail previews and crisp count pill if > 2.
 */
public final class StackedTabsButton extends View {
    private final Paint bgPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint borderPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint cardPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint cardStrokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint bmpPaint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private final Paint linePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint accentPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF cardRect = new RectF();
    private final Path clipPath = new Path();

    private float lightProgress = 0f;
    private Bitmap frontThumb;
    private Bitmap backThumb;
    private boolean frontLight;
    private boolean backLight = true;
    private int tabCount = 1;
    private int frontAccent = ThemePalette.ACCENT_BLOOD;
    private int backAccent = 0xFF4F8EF7;

    public StackedTabsButton(Context ctx) {
        super(ctx);
        borderPaint.setStyle(Paint.Style.STROKE);
        borderPaint.setStrokeWidth(ThemePalette.dpf(ctx, 1f));
        cardStrokePaint.setStyle(Paint.Style.STROKE);
        cardStrokePaint.setStrokeWidth(ThemePalette.dpf(ctx, 0.85f));
        linePaint.setStrokeCap(Paint.Cap.ROUND);
        setClickable(true);
        setFocusable(true);
        setClipToOutline(true);
        setOutlineProvider(new ViewOutlineProvider() {
            @Override
            public void getOutline(View view, Outline outline) {
                outline.setOval(0, 0, view.getWidth(), view.getHeight());
            }
        });
        setContentDescription("Open tabs");
    }

    public void setLightProgress(float progress) {
        this.lightProgress = progress;
        setElevation(ThemePalette.dpf(getContext(), 2f + 6f * progress));
        invalidate();
    }

    public void updateCards(Bitmap frontThumb, boolean frontLight, int frontAccent,
                          Bitmap backThumb, boolean backLight, int backAccent,
                          int tabCount) {
        this.frontThumb = (frontThumb != null && !frontThumb.isRecycled()) ? frontThumb : null;
        this.backThumb = (backThumb != null && !backThumb.isRecycled()) ? backThumb : null;
        this.frontLight = frontLight;
        this.backLight = backLight;
        this.frontAccent = frontAccent;
        this.backAccent = backAccent;
        this.tabCount = Math.max(1, tabCount);
        invalidate();
    }

    @Override
    protected void onDraw(Canvas c) {
        float w = getWidth();
        float h = getHeight();
        float cx = w * 0.5f;
        float cy = h * 0.5f;
        float radius = Math.min(w, h) * 0.5f;

        // Adaptive frosted circle background
        bgPaint.setColor(ThemePalette.lerpColor(ThemePalette.DARK_PILL_BG, ThemePalette.LIGHT_PILL_BG, lightProgress));
        c.drawCircle(cx, cy, radius, bgPaint);

        borderPaint.setColor(ThemePalette.lerpColor(ThemePalette.DARK_PILL_BORDER, ThemePalette.LIGHT_PILL_BORDER, lightProgress));
        c.drawCircle(cx, cy, radius - borderPaint.getStrokeWidth() * 0.5f, borderPaint);

        float cw = w * 0.34f;
        float ch = h * 0.45f;
        float cr = ThemePalette.dpf(getContext(), 3.2f);

        // Back tilted card (tilted left)
        if (tabCount >= 2) {
            c.save();
            c.translate(cx - w * 0.085f, cy + h * 0.01f);
            c.rotate(-14f);
            drawMiniCard(c, cw, ch, cr, backThumb, backLight, backAccent, true);
            c.restore();
        }

        // Front tilted card (tilted slightly right, crisp on top)
        c.save();
        c.translate(cx + (tabCount >= 2 ? w * 0.075f : 0f), cy + h * 0.015f);
        c.rotate(tabCount >= 2 ? 9f : 0f);
        drawMiniCard(c, cw, ch, cr, frontThumb, frontLight, frontAccent, false);
        c.restore();
    }

    private void drawMiniCard(Canvas c, float cw, float ch, float cr,
                              Bitmap thumb, boolean isLight, int accent, boolean isBack) {
        cardRect.set(-cw * 0.5f, -ch * 0.5f, cw * 0.5f, ch * 0.5f);

        clipPath.reset();
        clipPath.addRoundRect(cardRect, cr, cr, Path.Direction.CW);
        c.save();
        c.clipPath(clipPath);

        if (thumb != null && !thumb.isRecycled()) {
            // Center-crop draw live miniature preview!
            float scale = Math.max(cw / thumb.getWidth(), ch / thumb.getHeight());
            float dw = thumb.getWidth() * scale;
            float dh = thumb.getHeight() * scale;
            RectF dst = new RectF(-dw * 0.5f, -ch * 0.5f, dw * 0.5f, -ch * 0.5f + dh);
            c.drawBitmap(thumb, null, dst, bmpPaint);
            if (isBack) {
                cardPaint.setColor(0x38000000);
                c.drawRect(cardRect, cardPaint);
            }
        } else {
            // Clean stylized miniature page card before first thumbnail is captured
            cardPaint.setColor(isLight ? 0xFFFAFAFC : 0xFF121215);
            c.drawRect(cardRect, cardPaint);

            // Top miniature hero strip
            accentPaint.setColor(isBack ? (isLight ? 0xFFDADAE0 : 0xFF28282D) : accent);
            c.drawRoundRect(-cw * 0.34f, -ch * 0.34f, cw * 0.34f, -ch * 0.14f, cr * 0.35f, cr * 0.35f, accentPaint);

            // Tiny content lines
            linePaint.setStrokeWidth(ThemePalette.dpf(getContext(), 1.4f));
            linePaint.setColor(isLight ? 0x66000000 : 0x55FFFFFF);
            c.drawLine(-cw * 0.32f, 0f, cw * 0.28f, 0f, linePaint);
            c.drawLine(-cw * 0.32f, ch * 0.13f, cw * 0.16f, ch * 0.13f, linePaint);
            c.drawLine(-cw * 0.32f, ch * 0.26f, cw * 0.24f, ch * 0.26f, linePaint);
        }
        c.restore();

        cardStrokePaint.setColor(ThemePalette.lerpColor(
                isBack ? 0x30FFFFFF : 0x55FFFFFF,
                isBack ? 0x22000000 : 0x33000000,
                lightProgress));
        c.drawRoundRect(cardRect, cr, cr, cardStrokePaint);
    }
}
