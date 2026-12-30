package dev.gl.browser;

import android.content.Context;
import android.graphics.Color;
import android.util.TypedValue;

import java.util.Locale;

/**
 * Ultra-clean borderless visual tokens for GL-browser Mobile v0.0.5.
 * Relies on quiet soft surface elevation & spacing rather than boxy strokes.
 */
public final class ThemePalette {
    // Dark baseline surfaces
    public static final int DARK_BG = 0xFF09090B;
    public static final int DARK_PILL_BG = 0xEB1A1A1E;
    public static final int DARK_PILL_TEXT = 0xFFF0F0F5;
    public static final int DARK_PILL_ICON = 0xFFC2C2CC;
    public static final int DARK_PLUS_ICON = 0xFFF5F5FA;

    // Light baseline surfaces
    public static final int LIGHT_PILL_BG = 0xF2FFFFFF;
    public static final int LIGHT_PILL_TEXT = 0xFF1C1C1E;
    public static final int LIGHT_PILL_ICON = 0xFF3A3A3C;
    public static final int LIGHT_PLUS_ICON = 0xFF1C1C1E;

    // Sheets (borderless quiet elevation)
    public static final int SHEET_BG = 0xFF0A0A0D;
    public static final int SHEET_CARD = 0xFF151519;
    public static final int SHEET_PILL = 0xFF1A1A1F;
    public static final int SHEET_STEPPER_BG = 0xFF25252B;
    public static final int SHEET_DIVIDER = 0x0FFFFFFF;
    public static final int SHEET_TEXT = 0xFFF2F2F7;
    public static final int SHEET_TEXT_MUTED = 0xFF8E8E98;
    public static final int SHEET_TOGGLE_OFF = 0xFF36363C;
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

    public static int withAlpha(int color, int alpha) {
        return Color.argb(
                Math.max(0, Math.min(255, alpha)),
                Color.red(color),
                Color.green(color),
                Color.blue(color)
        );
    }

    public static int opaque(int color) {
        return 0xFF000000 | (color & 0x00FFFFFF);
    }

    public static int dp(Context ctx, float value) {
        return Math.round(TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, value, ctx.getResources().getDisplayMetrics()));
    }

    public static float dpf(Context ctx, float value) {
        return TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, value, ctx.getResources().getDisplayMetrics());
    }

    /**
     * Exact perceptual luminance on 0..255 scale: 0.2126R + 0.7152G + 0.0722B.
     * Returns true when status bar / chrome icons should be dark ink (> 140).
     */
    public static boolean isLightColor(int color) {
        double lum = 0.2126 * Color.red(color)
                + 0.7152 * Color.green(color)
                + 0.0722 * Color.blue(color);
        return lum > 140.0;
    }

    /**
     * Computes a harmonious translucent pill surface tint matched to the sampled webpage RGB.
     * Gently shifts luminance away from the page so the floating capsule reads cleanly with zero harsh border.
     */
    public static int pillSurfaceForPage(int pageRgb, boolean isLight) {
        int base = opaque(pageRgb);
        int lifted = isLight
                ? lerpColor(base, Color.WHITE, 0.42f)
                : lerpColor(base, 0xFF2C2C32, 0.28f);
        return withAlpha(lifted, isLight ? 0xEC : 0xE6);
    }

    /**
     * Parses a CSS color string (`#RGB`, `#RRGGBB`, `#RRGGBBAA`, `rgb(...)`, `rgba(...)`,
     * including modern space/slash syntax) requiring alpha > minAlpha.
     * Returns an opaque ARGB int (0xFFRRGGBB) or fallback if invalid/transparent.
     */
    public static int parseOpaqueColor(String css, float minAlpha, int fallback) {
        if (css == null) return fallback;
        String s = css.trim().toLowerCase(Locale.ROOT);
        if (s.isEmpty() || s.equals("transparent") || s.equals("none") || s.equals("inherit") || s.equals("initial")) {
            return fallback;
        }
        try {
            if (s.startsWith("#")) {
                String hex = s.substring(1);
                if (hex.length() == 3) {
                    int r = Integer.parseInt("" + hex.charAt(0) + hex.charAt(0), 16);
                    int g = Integer.parseInt("" + hex.charAt(1) + hex.charAt(1), 16);
                    int b = Integer.parseInt("" + hex.charAt(2) + hex.charAt(2), 16);
                    return Color.rgb(r, g, b);
                }
                if (hex.length() == 4) {
                    int a = Integer.parseInt("" + hex.charAt(3) + hex.charAt(3), 16);
                    if ((a / 255f) <= minAlpha) return fallback;
                    int r = Integer.parseInt("" + hex.charAt(0) + hex.charAt(0), 16);
                    int g = Integer.parseInt("" + hex.charAt(1) + hex.charAt(1), 16);
                    int b = Integer.parseInt("" + hex.charAt(2) + hex.charAt(2), 16);
                    return Color.rgb(r, g, b);
                }
                if (hex.length() == 6) {
                    return opaque(Color.parseColor(s));
                }
                if (hex.length() == 8) {
                    int r = Integer.parseInt(hex.substring(0, 2), 16);
                    int g = Integer.parseInt(hex.substring(2, 4), 16);
                    int b = Integer.parseInt(hex.substring(4, 6), 16);
                    int a = Integer.parseInt(hex.substring(6, 8), 16);
                    if ((a / 255f) <= minAlpha) return fallback;
                    return Color.rgb(r, g, b);
                }
                return fallback;
            }
            if (s.startsWith("rgb")) {
                int lp = s.indexOf('(');
                int rp = s.indexOf(')');
                if (lp > 0 && rp > lp) {
                    String inner = s.substring(lp + 1, rp).trim();
                    String[] parts = inner.split("[\\s,/]+");
                    if (parts.length >= 3) {
                        int r = parseChannel(parts[0]);
                        int g = parseChannel(parts[1]);
                        int b = parseChannel(parts[2]);
                        float a = 1f;
                        if (parts.length >= 4) {
                            String ap = parts[3].trim();
                            a = ap.endsWith("%")
                                    ? Float.parseFloat(ap.substring(0, ap.length() - 1)) / 100f
                                    : Float.parseFloat(ap);
                        }
                        if (a <= minAlpha) return fallback;
                        return Color.rgb(r, g, b);
                    }
                }
            }
            // Support basic CSS named colors used in meta theme-color
            switch (s) {
                case "white": return 0xFFFFFFFF;
                case "black": return 0xFF000000;
                case "gray":
                case "grey": return 0xFF808080;
                case "lightgray":
                case "lightgrey": return 0xFFD3D3D3;
                case "darkgray":
                case "darkgrey": return 0xFFA9A9A9;
                case "red": return 0xFFFF0000;
                case "blue": return 0xFF0000FF;
                case "green": return 0xFF008000;
                default: return opaque(Color.parseColor(s));
            }
        } catch (Exception ignored) {}
        return fallback;
    }

    private static int parseChannel(String raw) {
        String p = raw.trim();
        float v = p.endsWith("%")
                ? Float.parseFloat(p.substring(0, p.length() - 1)) * 2.55f
                : Float.parseFloat(p);
        return Math.max(0, Math.min(255, Math.round(v)));
    }

    private ThemePalette() {}
}
