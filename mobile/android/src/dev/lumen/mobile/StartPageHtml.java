package dev.lumen.mobile;

import java.util.List;

/**
 * Generates the ultra-minimalist Arc/Blood-styled Start / New Tab HTML page (zero external requests!).
 */
public final class StartPageHtml {
    public static String render(BrowserState state) {
        StringBuilder favs = new StringBuilder();
        List<BrowserState.Page> list = state.favorites;
        for (int i = 0; i < Math.min(8, list.size()); i++) {
            BrowserState.Page p = list.get(i);
            String host = BloodCore.displayHost(p.url);
            String glyph = escape(BloodCore.badgeGlyph(host));
            int color = BloodCore.badgeColor(host);
            String hex = String.format("#%06X", (0xFFFFFF & color));
            String ink = BloodCore.badgeUsesDarkInk(host) ? "#1C1C1E" : "#FFFFFF";
            String font = BloodCore.badgeUsesSerif(host) ? "Georgia,serif" : "system-ui,-apple-system,sans-serif";
            favs.append("<a class='tile' href='").append(escapeAttr(p.url)).append("'>")
                    .append("<div class='badge' style='background:").append(hex)
                    .append(";color:").append(ink)
                    .append(";font-family:").append(font).append("'>").append(glyph).append("</div>")
                    .append("<span>").append(escape(p.title)).append("</span></a>");
        }

        return "<!doctype html><html><head><meta charset='utf-8'>"
                + "<meta name='viewport' content='width=device-width,initial-scale=1'>"
                + "<meta name='theme-color' content='#09090B'>"
                + "<title>Lumen</title>"
                + "<style>"
                + "*{box-sizing:border-box;margin:0;padding:0;-webkit-tap-highlight-color:transparent}"
                + "html,body{height:100%;background:#09090B;color:#F2F2F7;font-family:system-ui,-apple-system,sans-serif}"
                + "body{display:flex;flex-direction:column;justify-content:center;align-items:center;padding:24px 20px 104px}"
                + ".glow{position:fixed;top:-120px;left:50%;transform:translateX(-50%);width:420px;height:420px;"
                + "background:radial-gradient(circle,rgba(232,37,62,0.18) 0%,rgba(232,37,62,0) 68%);pointer-events:none}"
                + ".brand{display:flex;align-items:center;gap:10px;margin-bottom:34px;position:relative}"
                + ".drop{width:26px;height:26px}"
                + ".wordmark{font-size:32px;font-weight:800;letter-spacing:-0.03em}"
                + ".pill-wrap{width:100%;max-width:400px;margin-bottom:28px}"
                + ".search-btn{width:100%;display:flex;align-items:center;gap:12px;padding:15px 18px;"
                + "background:#16161A;border:1px solid rgba(255,255,255,0.10);border-radius:26px;"
                + "color:#8E8E93;font-size:16px;text-decoration:none}"
                + ".grid{width:100%;max-width:400px;display:grid;grid-template-columns:repeat(4,1fr);gap:14px 10px}"
                + ".tile{display:flex;flex-direction:column;align-items:center;gap:8px;text-decoration:none;color:#D8D8E0;"
                + "padding:10px 4px;border-radius:16px;background:rgba(255,255,255,0.03);border:1px solid rgba(255,255,255,0.05)}"
                + ".tile:active{transform:scale(0.94);background:rgba(255,255,255,0.08)}"
                + ".badge{width:46px;height:46px;border-radius:13px;display:flex;align-items:center;justify-content:center;"
                + "font-size:21px;font-weight:700;box-shadow:0 4px 14px rgba(0,0,0,0.35)}"
                + ".tile span{font-size:11.5px;max-width:74px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}"
                + ".meta{margin-top:34px;font-size:11.5px;color:#6E6E78;letter-spacing:0.06em;text-transform:uppercase;"
                + "display:flex;align-items:center;gap:6px}"
                + ".dot{width:6px;height:6px;border-radius:50%;background:#E8253E}"
                + "</style></head><body>"
                + "<div class='glow'></div>"
                + "<div class='brand'>"
                + "<svg class='drop' viewBox='0 0 24 24'><path fill='#E8253E' d='M12 2C12 2 5 10.2 5 15.2C5 19.06 8.13 22 12 22s7-2.94 7-6.8C19 10.2 12 2 12 2z'/></svg>"
                + "<div class='wordmark'>Lumen</div></div>"
                + "<div class='pill-wrap'><a class='search-btn' href='lumen://omnibox'>"
                + "<svg width='18' height='18' viewBox='0 0 24 24' fill='none' stroke='#8E8E93' stroke-width='2' stroke-linecap='round'>"
                + "<circle cx='11' cy='11' r='7'/><line x1='20' y1='20' x2='16.2' y2='16.2'/></svg>"
                + "<span>Search or enter website</span></a></div>"
                + "<div class='grid'>" + favs + "</div>"
                + "<div class='meta'><span class='dot'></span><span>Lumen · Blood</span><span>·</span>"
                + "<span>" + state.blockedTotal + " blocked</span></div>"
                + "</body></html>";
    }

    private static String escape(String s) {
        if (s == null) return "";
        return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;");
    }

    private static String escapeAttr(String s) {
        return escape(s).replace("'", "&#39;").replace("\"", "&quot;");
    }

    private StartPageHtml() {}
}
