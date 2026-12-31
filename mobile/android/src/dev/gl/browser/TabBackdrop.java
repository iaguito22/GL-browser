package dev.gl.browser;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RadialGradient;
import android.graphics.Shader;
import android.view.View;

/** Two soft pools of light that follow the current site's hue without blurring the WebView. */
final class TabBackdrop extends View {
    private final Paint glow = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint base = new Paint(Paint.ANTI_ALIAS_FLAG);
    private int tint;
    private float offset;

    TabBackdrop(Context context) {
        super(context);
        setBackgroundColor(0xFF0C0D13);
    }

    /** Sample the cached software thumbnail only when the switcher is built. */
    static int accent(BrowserState.Tab tab) {
        int fallback = GLCore.badgeColor(GLCore.displayHost(tab.url));
        Bitmap bitmap = tab.thumbnail;
        int red = 0, green = 0, blue = 0, weight = 0;
        if (bitmap != null && !bitmap.isRecycled()) {
            for (int y = 1; y < 16; y += 2) {
                for (int x = 1; x < 12; x += 2) {
                    int color = bitmap.getPixel(bitmap.getWidth() * x / 12, bitmap.getHeight() * y / 16);
                    int r = Color.red(color), g = Color.green(color), b = Color.blue(color);
                    int chroma = Math.max(r, Math.max(g, b)) - Math.min(r, Math.min(g, b));
                    if (chroma < 32) continue;
                    red += r * chroma;
                    green += g * chroma;
                    blue += b * chroma;
                    weight += chroma;
                }
            }
        }
        if (weight < 140) return ThemePalette.lerpColor(0xFF6655AB, fallback, .26f);
        int color = Color.rgb(red / weight, green / weight, blue / weight);
        return ThemePalette.lerpColor(0xFF645AAD, color, .68f);
    }

    void update(int color, float offset) {
        this.offset = offset;
        if (color != tint) {
            tint = color;
            glow.setShader(new RadialGradient(0, 0, 1, ThemePalette.withAlpha(color, 116),
                    ThemePalette.withAlpha(color, 0), Shader.TileMode.CLAMP));
        }
        invalidate();
    }

    @Override protected void onSizeChanged(int w, int h, int oldW, int oldH) {
        if (w == 0 || h == 0) return;
        base.setShader(new RadialGradient(w * .86f, h * .7f, Math.max(w, h) * .63f,
                0x603D3972, 0x003D3972, Shader.TileMode.CLAMP));
    }

    @Override protected void onDraw(Canvas canvas) {
        canvas.drawPaint(base);
        canvas.save();
        canvas.translate(getWidth() * (.15f + .2f * offset), getHeight() * .34f);
        canvas.scale(getWidth() * 1.12f, getHeight() * .63f);
        canvas.drawCircle(0, 0, 1, glow);
        canvas.restore();
    }
}
