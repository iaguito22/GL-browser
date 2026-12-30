package dev.lumen.mobile;

import android.animation.ValueAnimator;
import android.annotation.SuppressLint;
import android.view.Choreographer;
import android.view.MotionEvent;
import android.view.View;

/**
 * Lightweight 60/120fps damped harmonic spring engine backed by Choreographer.
 * Matches Blood core motion.blood constants while running zero-alloc on the UI thread.
 */
public final class SpringPhysics {
    public static final float STIFFNESS_SNAPPY = 420f;
    public static final float DAMPING_SNAPPY = 32f;

    public static final float STIFFNESS_SHEET = 360f;
    public static final float DAMPING_SHEET = 33f;

    public static final float STIFFNESS_GENTLE = 260f;
    public static final float DAMPING_GENTLE = 26f;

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
            // Sub-step twice for unconditional stability on 60Hz/120Hz displays.
            int steps = dt > 0.014f ? 2 : 1;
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

            float eps = Math.abs(target) > 10f ? 0.25f : 0.001f;
            float vEps = Math.abs(target) > 10f ? 2.5f : 0.01f;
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

    /**
     * Attaches a silky tactile press-down scale (0.94x) to any clickable view
     * without interfering with its OnClickListener.
     */
    @SuppressLint("ClickableViewAccessibility")
    public static void attachPressScale(View view, float downScale) {
        final SpringRunner runner = new SpringRunner(1f, STIFFNESS_SNAPPY, 26f);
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
