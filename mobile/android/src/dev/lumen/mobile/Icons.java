package dev.lumen.mobile;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.view.View;

/**
 * Crisp Canvas-drawn vector icons matching Screenshots 1, 2, and 3 with zero PNG/vector-drawable bloat.
 */
public final class Icons {
    public enum Kind {
        BACK, FORWARD, RELOAD, STOP, PLUS, MORE,
        READER, LINK, SHARE, CLOSE, SEARCH, MOON,
        STAR, STAR_FILLED, TRASH, CHEVRON_RIGHT, CHEVRON_UP, CHEVRON_DOWN,
        HIBERNATE, CHECK
    }

    public static View makeView(Context ctx, Kind kind, int sizeDp, int color, float strokeDp) {
        IconView v = new IconView(ctx, kind, color, strokeDp);
        int px = ThemePalette.dp(ctx, sizeDp);
        v.setMinimumWidth(px);
        v.setMinimumHeight(px);
        return v;
    }

    public static final class IconView extends View {
        private final Kind kind;
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path path = new Path();
        private final RectF rect = new RectF();
        private float strokePx;
        private float tintAlpha = 1f;

        public IconView(Context ctx, Kind kind, int color, float strokeDp) {
            super(ctx);
            this.kind = kind;
            this.strokePx = ThemePalette.dpf(ctx, strokeDp);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(strokePx);
            paint.setStrokeCap(Paint.Cap.ROUND);
            paint.setStrokeJoin(Paint.Join.ROUND);
            paint.setColor(color);
            fillPaint.setStyle(Paint.Style.FILL);
            fillPaint.setColor(color);
        }

        public void setColor(int color) {
            paint.setColor(color);
            fillPaint.setColor(color);
            invalidate();
        }

        public void setTintAlpha(float a) {
            tintAlpha = a;
            setAlpha(a);
        }

        @Override
        protected void onDraw(Canvas c) {
            float w = getWidth();
            float h = getHeight();
            float cx = w * 0.5f;
            float cy = h * 0.5f;
            float s = Math.min(w, h) * 0.34f;
            path.reset();

            switch (kind) {
                case BACK:
                    path.moveTo(cx + s * 0.35f, cy - s * 0.72f);
                    path.lineTo(cx - s * 0.38f, cy);
                    path.lineTo(cx + s * 0.35f, cy + s * 0.72f);
                    c.drawPath(path, paint);
                    break;
                case FORWARD:
                    path.moveTo(cx - s * 0.35f, cy - s * 0.72f);
                    path.lineTo(cx + s * 0.38f, cy);
                    path.lineTo(cx - s * 0.35f, cy + s * 0.72f);
                    c.drawPath(path, paint);
                    break;
                case CHEVRON_RIGHT:
                    path.moveTo(cx - s * 0.25f, cy - s * 0.55f);
                    path.lineTo(cx + s * 0.3f, cy);
                    path.lineTo(cx - s * 0.25f, cy + s * 0.55f);
                    c.drawPath(path, paint);
                    break;
                case CHEVRON_UP:
                    path.moveTo(cx - s * 0.6f, cy + s * 0.28f);
                    path.lineTo(cx, cy - s * 0.3f);
                    path.lineTo(cx + s * 0.6f, cy + s * 0.28f);
                    c.drawPath(path, paint);
                    break;
                case CHEVRON_DOWN:
                    path.moveTo(cx - s * 0.6f, cy - s * 0.28f);
                    path.lineTo(cx, cy + s * 0.3f);
                    path.lineTo(cx + s * 0.6f, cy - s * 0.28f);
                    c.drawPath(path, paint);
                    break;
                case RELOAD: {
                    rect.set(cx - s * 0.78f, cy - s * 0.78f, cx + s * 0.78f, cy + s * 0.78f);
                    c.drawArc(rect, -35f, 295f, false, paint);
                    float ax = cx + s * 0.78f * (float) Math.cos(Math.toRadians(-35));
                    float ay = cy + s * 0.78f * (float) Math.sin(Math.toRadians(-35));
                    path.moveTo(ax - s * 0.36f, ay + s * 0.02f);
                    path.lineTo(ax + s * 0.02f, ay + s * 0.08f);
                    path.lineTo(ax - s * 0.04f, ay - s * 0.36f);
                    c.drawPath(path, paint);
                    break;
                }
                case STOP:
                case CLOSE:
                    c.drawLine(cx - s * 0.62f, cy - s * 0.62f, cx + s * 0.62f, cy + s * 0.62f, paint);
                    c.drawLine(cx + s * 0.62f, cy - s * 0.62f, cx - s * 0.62f, cy + s * 0.62f, paint);
                    break;
                case PLUS:
                    c.drawLine(cx - s * 0.85f, cy, cx + s * 0.85f, cy, paint);
                    c.drawLine(cx, cy - s * 0.85f, cx, cy + s * 0.85f, paint);
                    break;
                case MORE: {
                    float r = Math.max(2f, Math.min(w, h) * 0.072f);
                    float gap = Math.min(w, h) * 0.24f;
                    c.drawCircle(cx - gap, cy, r, fillPaint);
                    c.drawCircle(cx, cy, r, fillPaint);
                    c.drawCircle(cx + gap, cy, r, fillPaint);
                    break;
                }
                case READER: {
                    float rw = s * 1.18f;
                    float rh = s * 1.48f;
                    rect.set(cx - rw * 0.55f, cy - rh * 0.55f, cx + rw * 0.55f, cy + rh * 0.55f);
                    c.drawRoundRect(rect, s * 0.22f, s * 0.22f, paint);
                    c.drawLine(cx - rw * 0.28f, cy - rh * 0.18f, cx + rw * 0.28f, cy - rh * 0.18f, paint);
                    c.drawLine(cx - rw * 0.28f, cy + rh * 0.04f, cx + rw * 0.28f, cy + rh * 0.04f, paint);
                    c.drawLine(cx - rw * 0.28f, cy + rh * 0.26f, cx + rw * 0.1f, cy + rh * 0.26f, paint);
                    break;
                }
                case LINK: {
                    c.save();
                    c.rotate(-45f, cx, cy);
                    float lw = s * 0.88f;
                    float lh = s * 0.44f;
                    rect.set(cx - lw, cy - lh, cx + lw * 0.12f, cy + lh);
                    c.drawRoundRect(rect, lh, lh, paint);
                    rect.set(cx - lw * 0.12f, cy - lh, cx + lw, cy + lh);
                    c.drawRoundRect(rect, lh, lh, paint);
                    c.restore();
                    break;
                }
                case SHARE: {
                    float bw = s * 0.72f;
                    float top = cy - s * 0.08f;
                    float bot = cy + s * 0.78f;
                    path.moveTo(cx - bw * 0.45f, top);
                    path.lineTo(cx - bw, top);
                    path.lineTo(cx - bw, bot);
                    path.lineTo(cx + bw, bot);
                    path.lineTo(cx + bw, top);
                    path.lineTo(cx + bw * 0.45f, top);
                    c.drawPath(path, paint);
                    path.reset();
                    c.drawLine(cx, cy + s * 0.26f, cx, cy - s * 0.78f, paint);
                    path.moveTo(cx - s * 0.36f, cy - s * 0.44f);
                    path.lineTo(cx, cy - s * 0.8f);
                    path.lineTo(cx + s * 0.36f, cy - s * 0.44f);
                    c.drawPath(path, paint);
                    break;
                }
                case SEARCH: {
                    float r = s * 0.62f;
                    c.drawCircle(cx - s * 0.12f, cy - s * 0.12f, r, paint);
                    c.drawLine(cx + s * 0.32f, cy + s * 0.32f, cx + s * 0.8f, cy + s * 0.8f, paint);
                    break;
                }
                case MOON:
                case HIBERNATE: {
                    path.addCircle(cx, cy, s * 0.72f, Path.Direction.CW);
                    Path cut = new Path();
                    cut.addCircle(cx + s * 0.34f, cy - s * 0.28f, s * 0.64f, Path.Direction.CW);
                    path.op(cut, Path.Op.DIFFERENCE);
                    c.drawPath(path, fillPaint);
                    break;
                }
                case STAR:
                case STAR_FILLED: {
                    double outer = s * 0.86f;
                    double inner = s * 0.38f;
                    for (int i = 0; i < 10; i++) {
                        double rad = (i % 2 == 0) ? outer : inner;
                        double angle = Math.toRadians(-90 + i * 36);
                        float px = cx + (float) (Math.cos(angle) * rad);
                        float py = cy + (float) (Math.sin(angle) * rad);
                        if (i == 0) path.moveTo(px, py);
                        else path.lineTo(px, py);
                    }
                    path.close();
                    c.drawPath(path, kind == Kind.STAR_FILLED ? fillPaint : paint);
                    break;
                }
                case TRASH: {
                    c.drawLine(cx - s * 0.7f, cy - s * 0.5f, cx + s * 0.7f, cy - s * 0.5f, paint);
                    c.drawLine(cx - s * 0.26f, cy - s * 0.75f, cx + s * 0.26f, cy - s * 0.75f, paint);
                    rect.set(cx - s * 0.5f, cy - s * 0.5f, cx + s * 0.5f, cy + s * 0.78f);
                    c.drawRoundRect(rect, s * 0.14f, s * 0.14f, paint);
                    break;
                }
                case CHECK: {
                    path.moveTo(cx - s * 0.65f, cy + s * 0.05f);
                    path.lineTo(cx - s * 0.18f, cy + s * 0.52f);
                    path.lineTo(cx + s * 0.7f, cy - s * 0.45f);
                    c.drawPath(path, paint);
                    break;
                }
            }
        }
    }

    private Icons() {}
}
