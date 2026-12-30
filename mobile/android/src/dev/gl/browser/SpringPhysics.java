package dev.gl.browser;

import android.animation.ValueAnimator;
import android.annotation.SuppressLint;
import android.view.Choreographer;
import android.view.MotionEvent;
import android.view.View;

/**
 * Lightweight 60/120fps damped harmonic spring engine backed by Choreographer.
 * Tuned for silky, weighty, zero-wobble mobile sheets & floating chrome.
 */
public final class SpringPhysics {
    public static final float STIFFNESS_SNAPPY = 460f;
    public static final float DAMPING_SNAPPY = 36f;

    public static final float STIFFNESS_SHEET = 420f;
    public static final float DAMPING_SHEET = 38f;

    public static final float STIFFNESS_DISMISS = 540f;
    public static final float DAMPING_DISMISS = 44f;

    public static final float STIFFNESS_GENTLE = 290f;
    public static final float DAMPING_GENTLE = 30f;

    public interface UpdateListener {
        void onUpdate(float value);
    }

    public interface EndListener {
        void onEnd();
    }

    public static final class SpringRunner implements Choreographer.FrameCallback {
        private float value;
        private float target;
        private float velocity;
        private float stiffness;
        private float damping;
        private boolean running;
        private long lastFrameNanos;
        private UpdateListener updateListener;
        private EndListener endListener;

        public SpringRunner(float initialValue, float stiffness, float damping) {
            this.value = initialValue;
            this.target = initialValue;
            this.stiffness = stiffness;
            this.damping = damping;
        }

        public SpringRunner setUpdateListener(UpdateListener listener) {
            this.updateListener = listener;
            return this;
        }

        public SpringRunner setEndListener(EndListener listener) {
            this.endListener = listener;
            return this;
        }

        public SpringRunner setParams(float stiffness, float damping) {
            this.stiffness = stiffness;
            this.damping = damping;
            return this;
        }

        public float getValue() {
            return value;
        }

        public float getTarget() {
            return target;
        }

        public boolean isRunning() {
            return running;
        }

        public void setImmediate(float v) {
            cancel();
            value = v;
            target = v;
            velocity = 0f;
            if (updateListener != null) {
                updateListener.onUpdate(v);
            }
        }

        public void animateTo(float newTarget) {
            animateTo(newTarget, velocity);
        }

        public void animateTo(float newTarget, float initialVelocity) {
            this.target = newTarget;
            this.velocity = initialVelocity;
            if (Math.abs(value - target) < 0.0005f && Math.abs(velocity) < 0.005f) {
                value = target;
                velocity = 0f;
                if (updateListener != null) {
                    updateListener.onUpdate(value);
                }
                cancel();
                if (endListener != null) {
                    endListener.onEnd();
                }
                return;
            }
            if (!running) {
                running = true;
                lastFrameNanos = 0L;
                Choreographer.getInstance().postFrameCallback(this);
            }
        }

        public void cancel() {
            if (running) {
                running = false;
                Choreographer.getInstance().removeFrameCallback(this);
            }
        }

        @Override
        public void doFrame(long frameTimeNanos) {
            if (!running) {
                return;
            }
            if (lastFrameNanos == 0L) {
                lastFrameNanos = frameTimeNanos;
                Choreographer.getInstance().postFrameCallback(this);
                return;
            }
            float dt = (frameTimeNanos - lastFrameNanos) * 1e-9f;
            lastFrameNanos = frameTimeNanos;
            if (dt <= 0f) {
                dt = 1f / 60f;
            }
            if (dt > 0.032f) {
                dt = 0.032f;
            }
            int steps = dt > 0.012f ? 2 : 1;
            float subDt = dt / steps;
            for (int i = 0; i < steps; i++) {
                float disp = value - target;
                float accel = -stiffness * disp - damping * velocity;
                velocity += accel * subDt;
                value += velocity * subDt;
            }

            if (updateListener != null) {
                updateListener.onUpdate(value);
            }

            float eps = Math.abs(target) > 10f ? 0.2f : 0.0008f;
            float vEps = Math.abs(target) > 10f ? 2.0f : 0.008f;
            if (Math.abs(value - target) <= eps && Math.abs(velocity) <= vEps) {
                value = target;
                velocity = 0f;
                running = false;
                if (updateListener != null) {
                    updateListener.onUpdate(value);
                }
                if (endListener != null) {
                    endListener.onEnd();
                }
                return;
            }
            Choreographer.getInstance().postFrameCallback(this);
        }
    }

    @SuppressLint("ClickableViewAccessibility")
    public static void attachPressScale(View view, float downScale) {
        final SpringRunner runner = new SpringRunner(1f, STIFFNESS_SNAPPY, 30f);
        runner.setUpdateListener(s -> {
            view.setScaleX(s);
            view.setScaleY(s);
        });
        view.setOnTouchListener((v, event) -> {
            int action = event.getActionMasked();
            if (action == MotionEvent.ACTION_DOWN) {
                runner.animateTo(downScale);
            } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) {
                runner.animateTo(1f);
            }
            return false;
        });
    }

    public static ValueAnimator animateFloat(float from, float to, long durationMs, UpdateListener listener) {
        ValueAnimator animator = ValueAnimator.ofFloat(from, to);
        animator.setDuration(durationMs);
        animator.addUpdateListener(a -> listener.onUpdate((Float) a.getAnimatedValue()));
        animator.start();
        return animator;
    }

    private SpringPhysics() {}
}
