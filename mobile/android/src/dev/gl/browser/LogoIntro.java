package dev.gl.browser;

import android.animation.ValueAnimator;
import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PathMeasure;
import android.graphics.RadialGradient;
import android.graphics.Shader;
import android.view.View;
import android.widget.FrameLayout;

/** First frame sits over the already loading start page. Touch events pass through. */
final class LogoIntro extends View {
    private final Paint ink = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint halo = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final PathMeasure globe = new PathMeasure();
    private final PathMeasure meridian = new PathMeasure();
    private final Path trace = new Path();
    private final ValueAnimator clock = ValueAnimator.ofFloat(0f, 1f);
    private float time;

    static void show(FrameLayout root) {
        LogoIntro intro = new LogoIntro(root);
        root.addView(intro, new FrameLayout.LayoutParams(-1, -1));
        intro.postOnAnimation(intro::start);
    }

    private LogoIntro(FrameLayout root) {
        super(root.getContext());
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
        setBackgroundColor(0xff100f19);
        // Same 100-unit coordinates as ic_launcher_foreground.
        Path path = new Path();
        path.addArc(21, 21, 79, 79, -45, -315);
        path.lineTo(50, 50);
        globe.setPath(path, false);
        path = new Path();
        path.addArc(37.8f, 21, 62.2f, 79, -90, -180);
        meridian.setPath(path, false);
        ink.setStrokeCap(Paint.Cap.ROUND);
        ink.setStrokeJoin(Paint.Join.ROUND);
        ink.setStyle(Paint.Style.STROKE);
        ink.setStrokeWidth(8);
        ink.setShader(new LinearGradient(21, 21, 79, 79, 0xffffffff, 0xffb5a0fe, Shader.TileMode.CLAMP));
        halo.setShader(new RadialGradient(50, 50, 155, 0x455e49b1, 0x005e49b1, Shader.TileMode.CLAMP));
    }

    private void start() {
        if (!isAttachedToWindow()) return;
        clock.setDuration(1200);
        clock.setInterpolator(null);
        clock.addUpdateListener(a -> {
            time = a.getAnimatedFraction();
            setAlpha(1f - smooth((time - .74f) / .26f));
            invalidate();
            if (time >= 1 && getParent() instanceof FrameLayout)
                ((FrameLayout) getParent()).removeView(this);
        });
        clock.start();
    }

    @Override protected void onDetachedFromWindow() {
        clock.cancel();
        super.onDetachedFromWindow();
    }

    private static float smooth(float x) {
        x = Math.max(0, Math.min(1, x));
        return x * x * (3 - 2 * x);
    }

    @Override protected void onDraw(Canvas canvas) {
        float size = Math.min(getResources().getDisplayMetrics().density * 124,
                Math.min(getWidth(), getHeight()) * .34f);
        float scale = size * (.89f + .11f * smooth(time / .63f) + .08f * smooth((time - .75f) * 4)) / 100;
        canvas.translate(getWidth() * .5f, getHeight() * .5f);
        canvas.scale(scale, scale);
        canvas.translate(-50, -50);
        canvas.drawCircle(50, 50, 155, halo);
        trace.rewind();
        globe.getSegment(0, globe.getLength() * smooth(time / .58f), trace, true);
        meridian.getSegment(0, meridian.getLength() * smooth((time - .21f) / .41f), trace, true);
        canvas.drawPath(trace, ink);
    }
}
