package dev.gl.browser;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapShader;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.view.View;

/**
 * Rounded-square favicon badge:
 * - Real loaded favicon bitmap when available
 * - Otherwise deterministic minimal brand tile
 */
public final class FaviconBadgeView extends View {
    private final Paint bgPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint bmpPaint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private final RectF rect = new RectF();
    private final Matrix shaderMatrix = new Matrix();

    private String boundHost;
    private Bitmap bitmap;
    private BitmapShader shader;
    private String glyph = "G";
    private boolean serif;
    private int bgColor = ThemePalette.ACCENT_CLAUDE_ORANGE;
    private int inkColor = Color.WHITE;
    private float cornerRadiusDp = 5.5f;
    private float lightProgress = 0f;

    public FaviconBadgeView(Context ctx) {
        super(ctx);
        textPaint.setTextAlign(Paint.Align.CENTER);
    }

    public void bind(String host, Bitmap favicon) {
        if (favicon != null && favicon.isRecycled()) favicon = null;
        if (host.equals(boundHost) && bitmap == favicon) return;
        boundHost = host;
        this.glyph = GLCore.badgeGlyph(host);
        this.serif = GLCore.badgeUsesSerif(host);
        this.bgColor = GLCore.badgeColor(host);
        this.inkColor = GLCore.badgeUsesDarkInk(host) ? 0xFF1C1C1E : Color.WHITE;
        this.bitmap = favicon;
        this.shader = (this.bitmap != null)
                ? new BitmapShader(this.bitmap, Shader.TileMode.CLAMP, Shader.TileMode.CLAMP)
                : null;
        textPaint.setTypeface(serif
                ? Typeface.create(Typeface.SERIF, Typeface.BOLD)
                : Typeface.create(Typeface.SANS_SERIF, Typeface.BOLD));
        invalidate();
    }

    public void setLightProgress(float lightProgress) {
        this.lightProgress = lightProgress;
        invalidate();
    }

    @Override
    protected void onDraw(Canvas c) {
        float w = getWidth();
        float h = getHeight();
        float r = ThemePalette.dpf(getContext(), cornerRadiusDp);
        rect.set(0f, 0f, w, h);

        if (bitmap != null && shader != null && !bitmap.isRecycled()) {
            if (serif) {
                bgPaint.setColor(ThemePalette.lerpColor(0xFFFFFFFF, 0xFFF5F5F7, lightProgress));
                c.drawRoundRect(rect, r, r, bgPaint);
            }
            float bw = bitmap.getWidth();
            float bh = bitmap.getHeight();
            float scale = Math.max(w / bw, h / bh);
            float dx = (w - bw * scale) * 0.5f;
            float dy = (h - bh * scale) * 0.5f;
            shaderMatrix.reset();
            shaderMatrix.setScale(scale, scale);
            shaderMatrix.postTranslate(dx, dy);
            shader.setLocalMatrix(shaderMatrix);
            bmpPaint.setShader(shader);
            c.drawRoundRect(rect, r, r, bmpPaint);
            return;
        }

        if (serif && lightProgress > 0.5f) {
            textPaint.setColor(0xFF1C1C1E);
            textPaint.setTextSize(h * 0.84f);
            Paint.FontMetrics fm = textPaint.getFontMetrics();
            float baseline = h * 0.5f - (fm.ascent + fm.descent) * 0.5f;
            c.drawText(glyph, w * 0.5f, baseline, textPaint);
            return;
        }

        bgPaint.setColor(bgColor);
        c.drawRoundRect(rect, r, r, bgPaint);

        textPaint.setColor(inkColor);
        textPaint.setTextSize(h * (serif ? 0.68f : 0.60f));
        Paint.FontMetrics fm = textPaint.getFontMetrics();
        float baseline = h * 0.5f - (fm.ascent + fm.descent) * 0.5f;
        c.drawText(glyph, w * 0.5f, baseline, textPaint);
    }
}
