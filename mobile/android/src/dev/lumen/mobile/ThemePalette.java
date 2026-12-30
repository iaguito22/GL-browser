package dev.lumen.mobile;

import android.content.Context;
import android.graphics.Color;
import android.util.TypedValue;

/**
 * Shared visual tokens matching the 3 user reference screenshots faithfully:
 * - Screenshot 1: Dark floating frosted glass pill bar over blood-lang.org
 * - Screenshot 2: Grouped dark bottom sheet (#0B0B0D / #1A1A1D / #161619 / #34C759)
 * - Screenshot 3: Adaptive light frosted glass pill bar over es.wikipedia.org
 */
public final class ThemePalette {
    // Dark bottom bar (Screenshot 1)
    public static final int DARK_PILL_BG = 0xE81A1A1D;
    public static final int DARK_PILL_BORDER = 0x1EFFFFFF;
    public static final int DARK_PILL_TEXT = 0xFFEAEAEF;
    public static final int DARK_PILL_ICON = 0xFFB8B8C2;
    public static final int DARK_PLUS_ICON = 0xFFF2F2F7;

    // Light bottom bar (Screenshot 3)
    public static final int LIGHT_PILL_BG = 0xF5FFFFFF;
    public static final int LIGHT_PILL_BORDER = 0x18000000;
    public static final int LIGHT_PILL_TEXT = 0xFF1C1C1E;
    public static final int LIGHT_PILL_ICON = 0xFF3A3A3C;
    public static final int LIGHT_PLUS_ICON = 0xFF1C1C1E;

    // Menu Sheet (Screenshot 2)
    public static final int SHEET_BG = 0xFF070709;
    public static final int SHEET_CARD = 0xFF17171A;
    public static final int SHEET_PILL = 0xFF1B1B1E;
    public static final int SHEET_STEPPER_BG = 0xFF28282C;
    public static final int SHEET_DIVIDER = 0x16FFFFFF;
    public static final int SHEET_TEXT = 0xFFF2F2F7;
    public static final int SHEET_TEXT_MUTED = 0xFF8E8E93;
    public static final int SHEET_TOGGLE_OFF = 0xFF3A3A3E;
    public static final int SHEET_TOGGLE_GREEN = 0xFF34C759;

    // Brand accents
    public static final int ACCENT_BLOOD = 0xFFE8253E;
    public static final int ACCENT_CLAUDE_ORANGE = 0xFFD97757;
    public static final int ACCENT_BLUE = 0xFF4F8EF7;
    public static final int ACCENT_PURPLE = 0xFF8E63F5;

    public static int lerpColor(int a, int b, float t) {
        if (t <= 0f) return a;
        if (t >= 1f) return b;
        int aa = Color.alpha(a);
        int ar = Color.red(a);
        int ag = Color.green(a);
        int ab = Color.blue(a);
        int ba = Color.alpha(b);
        int br = Color.red(b);
        int bg = Color.green(b);
        int bb = Color.blue(b);
        return Color.argb(
                Math.round(aa + (ba - aa) * t),
                Math.round(ar + (br - ar) * t),
                Math.round(ag + (bg - ag) * t),
                Math.round(ab + (bb - ab) * t)
        );
    }

    public static int dp(Context ctx, float value) {
        return Math.round(TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, value, ctx.getResources().getDisplayMetrics()));
    }

    public static float dpf(Context ctx, float value) {
        return TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, value, ctx.getResources().getDisplayMetrics());
    }

    public static double luminance(int color) {
        double r = Color.red(color) / 255.0;
        double g = Color.green(color) / 255.0;
        double b = Color.blue(color) / 255.0;
        r = r <= 0.03928 ? r / 12.92 : Math.pow((r + 0.055) / 1.055, 2.4);
        g = g <= 0.03928 ? g / 12.92 : Math.pow((g + 0.055) / 1.055, 2.4);
        b = b <= 0.03928 ? b / 12.92 : Math.pow((b + 0.055) / 1.055, 2.4);
        return 0.2126 * r + 0.7152 * g + 0.0722 * b;
    }

    public static int parseCssColor(String css, int fallback) {
        if (css == null) return fallback;
        String s = css.trim().toLowerCase();
        if (s.isEmpty() || s.equals("transparent")) return fallback;
        try {
            if (s.startsWith("#")) {
                if (s.length() == 4) {
                    char r = s.charAt(1), g = s.charAt(2), b = s.charAt(3);
                    return Color.parseColor("#" + r + r + g + g + b + b);
                }
                return Color.parseColor(s);
            }
            if (s.startsWith("rgb")) {
                int lp = s.indexOf('(');
                int rp = s.indexOf(')');
                if (lp > 0 && rp > lp) {
                    String[] parts = s.substring(lp + 1, rp).split(",");
                    if (parts.length >= 3) {
                        int r = clampByte(Float.parseFloat(parts[0].trim()));
                        int g = clampByte(Float.parseFloat(parts[1].trim()));
                        int b = clampByte(Float.parseFloat(parts[2].trim()));
                        float a = parts.length >= 4 ? Float.parseFloat(parts[3].trim()) : 1f;
                        if (a < 0.25f) return fallback;
                        return Color.argb(Math.round(Math.max(0f, Math.min(1f, a)) * 255f), r, g, b);
                    }
                }
            }
        } catch (Exception ignored) {}
        return fallback;
    }

    private static int clampByte(float v) {
        return Math.max(0, Math.min(255, Math.round(v)));
    }

    private ThemePalette() {}
}
