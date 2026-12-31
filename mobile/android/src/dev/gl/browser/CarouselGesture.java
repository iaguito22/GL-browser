package dev.gl.browser;

/** Distances and velocities are in view pixels, except for the density-scaled thresholds. */
final class CarouselGesture {
    enum Axis { WAIT, PAGE, LIFT, IGNORE }

    static Axis axis(float dx, float dy, int slop, boolean onCard) {
        float x = Math.abs(dx), y = Math.abs(dy);
        if (Math.max(x, y) <= slop) return Axis.WAIT;
        if (x > y * 1.12f) return Axis.PAGE;
        if (onCard && -dy > x * 1.55f) return Axis.LIFT;
        return Axis.IGNORE;
    }

    static boolean dismiss(float dx, float dy, float vy, int height, float density) {
        float up = -dy;
        if (up < Math.abs(dx) * 1.35f || vy > 500 * density) return false;
        return up > Math.max(56 * density, height * .26f)
                || (up > 44 * density && vy < -1050 * density);
    }

    static int target(float start, float position, float velocity, int count) {
        int page = Math.round(start);
        float travel = position - start;
        if (Math.abs(velocity) > .85f && Math.abs(travel) > .035f && velocity * travel > 0) {
            // A short flick always advances once, even on a high velocity release.
            page += (velocity > 0 ? 1 : -1) * Math.max(1, Math.round(Math.abs(travel)));
        } else if (Math.abs(travel) > .26f) {
            page += (travel > 0 ? 1 : -1) * Math.max(1, Math.round(Math.abs(travel)));
        } else {
            page = Math.round(position);
        }
        return Math.max(0, Math.min(count - 1, page));
    }
}
