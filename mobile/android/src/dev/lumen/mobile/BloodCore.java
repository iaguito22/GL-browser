package dev.lumen.mobile;

import android.net.Uri;
import android.util.Log;

import java.nio.charset.StandardCharsets;
import java.util.Locale;

/**
 * Bridge to the native Blood 0.0.26 engine (liblumen_jni.so -> liblumen_core.so on arm64-v8a,
 * or ABI-identical lumen_core_x86_shim on x86_64 emulator if Blood cannot emit x86_64-android).
 * Falls back cleanly to matching pure-Java logic only if native loading fails in a dev stub build.
 */
public final class BloodCore {
    private static final String TAG = "BloodCore";
    private static boolean loaded = false;
    private static String backendName = "fallback-java";
    private static long handle = 0L;

    public static final int CMD_SET_ADBLOCK_LEVEL = 77;
    public static final int CMD_EXPORT_SYNC = 80;
    public static final int CMD_IMPORT_SYNC = 81;

    // Minimal fallback suffixes used ONLY if native liblumen_jni.so fails to load.
    private static final String[] BLOCKED_SUFFIXES = {
            "doubleclick.net", "googlesyndication.com", "googleadservices.com",
            "google-analytics.com", "googletagmanager.com", "googletagservices.com",
            "adservice.google.com", "adnxs.com", "taboola.com", "outbrain.com",
            "criteo.com", "pubmatic.com", "rubiconproject.com", "openx.net",
            "hotjar.com", "mixpanel.com", "segment.io", "amplitude.com",
            "connect.facebook.net", "analytics.tiktok.com", "ads-twitter.com"
    };

    public static synchronized void ensureLoaded() {
        if (loaded) return;
        try {
            System.loadLibrary("lumen_jni");
            loaded = true;
            handle = nativeCreate();
            String b = nativeBackend();
            backendName = (b != null && !b.isEmpty()) ? b : "Blood native";
            Log.i(TAG, "Loaded native backend: " + backendName + " handle=" + handle);
        } catch (UnsatisfiedLinkError e) {
            loaded = false;
            handle = 0L;
            backendName = "Java mirror (native unavailable)";
            Log.w(TAG, "Native library unavailable, using mirror logic: " + e.getMessage());
        }
    }

    public static boolean isNativeActive() {
        return loaded && handle != 0L;
    }

    public static String backendLabel() {
        return backendName;
    }

    public static String resolveUrl(String input) {
        if (input == null) return BrowserState.START_URL;
        String trimmed = input.trim();
        if (trimmed.isEmpty() || trimmed.equalsIgnoreCase("lumen://home")) {
            return BrowserState.START_URL;
        }
        if (isNativeActive()) {
            try {
                String res = nativeResolveUrl(trimmed);
                if (res != null && !res.isEmpty()) return res;
            } catch (Throwable ignored) {}
        }
        // Smart URL vs search fallback
        String lower = trimmed.toLowerCase(Locale.ROOT);
        if (lower.startsWith("http://") || lower.startsWith("https://") || lower.startsWith("lumen://")) {
            return trimmed;
        }
        if (lower.startsWith("localhost") || lower.startsWith("127.0.0.1") || lower.startsWith("[::1]")) {
            return "http://" + trimmed;
        }
        if (!trimmed.contains(" ") && trimmed.contains(".")) {
            return "https://" + trimmed;
        }
        return "https://www.google.com/search?q=" + Uri.encode(trimmed);
    }

    public static String displayHost(String url) {
        if (url == null || url.isEmpty() || BrowserState.START_URL.equals(url)) {
            return "New Tab";
        }
        if (isNativeActive()) {
            try {
                String h = nativeDisplayHost(url);
                if (h != null && !h.isEmpty()) return h;
            } catch (Throwable ignored) {}
        }
        try {
            Uri uri = Uri.parse(url);
            String host = uri.getHost();
            if (host == null || host.isEmpty()) return url;
            host = host.toLowerCase(Locale.ROOT);
            if (host.startsWith("www.")) host = host.substring(4);
            else if (host.startsWith("m.") && host.length() > 4) host = host.substring(2);
            return host;
        } catch (Exception e) {
            return url;
        }
    }

    public static boolean shouldBlock(String url, boolean mainFrame) {
        if (url == null || url.isEmpty()) return false;
        if (isNativeActive()) {
            try {
                return nativeShouldBlock(handle, url, mainFrame ? 1 : 0) == 1;
            } catch (Throwable ignored) {}
        }
        if (mainFrame) return false;
        try {
            String host = Uri.parse(url).getHost();
            if (host == null) return false;
            host = host.toLowerCase(Locale.ROOT);
            for (String suffix : BLOCKED_SUFFIXES) {
                if (host.equals(suffix) || host.endsWith("." + suffix)) {
                    return true;
                }
            }
        } catch (Exception ignored) {}
        return false;
    }

    public static int nativeBlockedCountOr(int fallback) {
        if (isNativeActive()) {
            try {
                return nativeBlockedCount(handle);
            } catch (Throwable ignored) {}
        }
        return fallback;
    }

    public static String cosmeticCss() {
        if (isNativeActive()) {
            try {
                String css = nativeCosmeticCss();
                if (css != null && !css.isEmpty()) return css;
            } catch (Throwable ignored) {}
        }
        return "ins.adsbygoogle,.adsbygoogle,[id^=\"google_ads_\"],[id^=\"div-gpt-ad\"],"
                + "iframe[src*=\"doubleclick.net\"],iframe[src*=\"googlesyndication.com\"],"
                + ".ad-slot,.ad-banner,.ad-container,.ad-wrapper,.taboola-widget,.outbrain-widget,"
                + "[data-ad-slot],[data-google-query-id]{display:none!important;visibility:hidden!important;"
                + "height:0!important;min-height:0!important;}";
    }

    public static void setAdblockLevel(int level) {
        if (isNativeActive()) {
            try {
                byte[] out = new byte[512];
                nativeDispatch(handle, CMD_SET_ADBLOCK_LEVEL, level, "", out);
            } catch (Throwable ignored) {}
        }
    }

    public static int dispatchRaw(int cmd, long argI64, String arg, byte[] out) {
        if (!isNativeActive()) return -1;
        try {
            return nativeDispatch(handle, cmd, argI64, arg == null ? "" : arg, out);
        } catch (Throwable t) {
            return -1;
        }
    }

    public static boolean importSyncNative(String json) {
        if (!isNativeActive() || json == null || json.isEmpty()) return false;
        byte[] buf = new byte[4096];
        int rc = dispatchRaw(CMD_IMPORT_SYNC, 0, json, buf);
        if (rc > buf.length && rc < 2 * 1024 * 1024) {
            buf = new byte[rc];
            rc = dispatchRaw(CMD_IMPORT_SYNC, 0, json, buf);
        }
        return rc >= 0;
    }

    public static void destroy() {
        if (isNativeActive()) {
            try {
                nativeDestroy(handle);
            } catch (Throwable ignored) {}
            handle = 0L;
        }
    }

    // Badge helper matching core/navigation.blood deterministic brand styling
    public static int badgeColor(String host) {
        if (host == null || host.isEmpty() || host.equals("New Tab")) return 0xFFE8253E;
        String h = host.toLowerCase(Locale.ROOT);
        if (h.contains("blood-lang")) return ThemePalette.ACCENT_CLAUDE_ORANGE;
        if (h.contains("wikipedia")) return 0xFFF4F4F6;
        if (h.contains("github")) return 0xFF24292F;
        if (h.contains("youtube")) return 0xFFFF0000;
        if (h.contains("reddit")) return 0xFFFF4500;
        if (h.contains("chatgpt") || h.contains("openai")) return 0xFF10A37F;
        if (h.contains("discord")) return 0xFF5865F2;
        if (h.contains("spotify")) return 0xFF1DB954;
        if (h.contains("google")) return 0xFF4285F4;
        if (h.equals("127.0.0.1") || h.equals("localhost")) return ThemePalette.ACCENT_BLOOD;
        int[] palette = {
                0xFFD97757, 0xFFE8253E, 0xFF4F8EF7, 0xFF8E63F5,
                0xFF2DC97E, 0xFFF5A623, 0xFF0EA5E9, 0xFFEC4899
        };
        return palette[Math.abs(h.hashCode()) % palette.length];
    }

    public static String badgeGlyph(String host) {
        if (host == null || host.isEmpty() || host.equals("New Tab")) return "L";
        String h = host.toLowerCase(Locale.ROOT);
        if (h.contains("wikipedia")) return "W";
        if (h.contains("spotify")) return "S";
        if (h.startsWith("open.") && h.length() > 5) h = h.substring(5);
        if (h.startsWith("es.") && h.length() > 3) return String.valueOf(Character.toUpperCase(h.charAt(3)));
        if (h.equals("127.0.0.1") || h.equals("localhost")) return "B";
        for (int i = 0; i < h.length(); i++) {
            char ch = h.charAt(i);
            if (Character.isLetterOrDigit(ch)) {
                return String.valueOf(Character.toUpperCase(ch));
            }
        }
        return "L";
    }

    public static boolean badgeUsesSerif(String host) {
        return host != null && host.toLowerCase(Locale.ROOT).contains("wikipedia");
    }

    public static boolean badgeUsesDarkInk(String host) {
        return host != null && host.toLowerCase(Locale.ROOT).contains("wikipedia");
    }

    private static native long nativeCreate();
    private static native void nativeDestroy(long handle);
    private static native String nativeBackend();
    private static native String nativeSaveJson(long handle);
    private static native String nativeResolveUrl(String input);
    private static native String nativeDisplayHost(String url);
    private static native int nativeShouldBlock(long handle, String url, int mainFrame);
    private static native int nativeBlockedCount(long handle);
    private static native String nativeCosmeticCss();
    private static native int nativeDispatch(long handle, int cmd, long argI64, String arg, byte[] out);
    private static native int nativeSpringStep(double pos, double target, double vel, double stiffness, double damping, double dt, double[] out);

    private BloodCore() {}
}
