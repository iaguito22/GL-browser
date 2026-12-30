package dev.gl.browser;

import java.util.List;

/**
 * Ultra-minimal Start / New Tab HTML page:
 * - ZERO curated recommendations, ZERO tagline bloat, ZERO heavy boxed tiles, ZERO external requests
 * - Minimal GL-browser wordmark + clean search pill
 * - History-only by default (clean borderless rows: monochrome globe/initial, title, domain)
 * - Customizable via Site Settings (`Show History on New Tab` default true, `Show Favorites on New Tab` default false)
 */
public final class StartPageHtml {
    private static final String GLOBE_SVG =
            "<svg width='15' height='15' viewBox='0 0 24 24' fill='none' stroke='#7E7E8A' "
            + "stroke-width='1.7' stroke-linecap='round' stroke-linejoin='round'>"
            + "<circle cx='12' cy='12' r='9'/>"
            + "<ellipse cx='12' cy='12' rx='4' ry='9'/>"
            + "<line x1='3' y1='12' x2='21' y2='12'/></svg>";

    public static String render(BrowserState state) {
        StringBuilder body = new StringBuilder();

        if (state.showFavoritesOnNewTab && !state.favorites.isEmpty()) {
            body.append("<section class='sec'><div class='sec-title'>FAVORITES</div><div class='favs'>");
            List<BrowserState.Page> favList = state.favorites;
            for (int i = 0; i < Math.min(8, favList.size()); i++) {
                BrowserState.Page p = favList.get(i);
                String host = GLCore.displayHost(p.url);
                String glyph = escape(GLCore.badgeGlyph(host));
                String title = p.title == null || p.title.isEmpty() ? host : p.title;
                body.append("<a class='fav' href='").append(escapeAttr(p.url)).append("'>")
                        .append("<div class='fav-i'>").append(glyph).append("</div>")
                        .append("<span>").append(escape(title)).append("</span></a>");
            }
            body.append("</div></section>");
        }

        if (state.showHistoryOnNewTab) {
            body.append("<section class='sec'><div class='sec-title'>HISTORY</div>");
            List<BrowserState.Page> hist = state.recent;
            if (hist.isEmpty()) {
                body.append("<div class='empty'>No history yet</div>");
            } else {
                body.append("<div class='rows'>");
                int limit = Math.min(24, hist.size());
                for (int i = 0; i < limit; i++) {
                    BrowserState.Page p = hist.get(i);
                    String host = GLCore.displayHost(p.url);
                    String title = (p.title == null || p.title.isEmpty()) ? host : p.title;
                    body.append("<a class='row' href='").append(escapeAttr(p.url)).append("'>")
                            .append("<div class='ico'>").append(GLOBE_SVG).append("</div>")
                            .append("<div class='txt'>")
                            .append("<div class='t'>").append(escape(title)).append("</div>")
                            .append("<div class='d'>").append(escape(host)).append("</div>")
                            .append("</div></a>");
                }
                body.append("</div>");
            }
            body.append("</section>");
        }

        return "<!doctype html><html><head><meta charset='utf-8'>"
                + "<meta name='viewport' content='width=device-width,initial-scale=1'>"
                + "<meta name='theme-color' content='#09090B'>"
                + "<title>GL-browser</title>"
                + "<style>"
                + "*{box-sizing:border-box;margin:0;padding:0;-webkit-tap-highlight-color:transparent}"
                + "html,body{min-height:100%;background:#09090B;color:#F2F2F7;font-family:system-ui,-apple-system,sans-serif}"
                + "body{display:flex;flex-direction:column;align-items:center;padding:72px 20px 120px}"
                + ".logo{width:56px;height:56px;margin-bottom:14px}"
                + ".wordmark{font-size:26px;font-weight:800;letter-spacing:-0.04em;color:#F4F4F8;margin-bottom:26px}"
                + ".pill-wrap{width:100%;max-width:440px;margin-bottom:34px}"
                + ".search-btn{width:100%;display:flex;align-items:center;gap:12px;padding:14px 18px;"
                + "background:#151519;border-radius:26px;color:#8E8E98;font-size:15.5px;text-decoration:none}"
                + ".search-btn:active{background:#1D1D23;transform:scale(0.985)}"
                + ".sec{width:100%;max-width:440px;margin-bottom:26px}"
                + ".sec-title{font-size:11px;font-weight:600;letter-spacing:0.09em;color:#666672;padding:0 6px 10px}"
                + ".empty{padding:18px 6px;color:#666672;font-size:14.5px}"
                + ".rows{display:flex;flex-direction:column}"
                + ".row{display:flex;align-items:center;gap:13px;padding:11px 6px;border-radius:14px;"
                + "text-decoration:none;color:inherit}"
                + ".row:active{background:rgba(255,255,255,0.05)}"
                + ".ico{width:30px;height:30px;border-radius:9px;background:#151519;flex-shrink:0;"
                + "display:flex;align-items:center;justify-content:center}"
                + ".txt{min-width:0;display:flex;flex-direction:column;gap:2px}"
                + ".t{font-size:15px;font-weight:500;color:#ECECF2;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}"
                + ".d{font-size:12.5px;color:#72727E;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}"
                + ".favs{display:grid;grid-template-columns:repeat(4,1fr);gap:10px 6px}"
                + ".fav{display:flex;flex-direction:column;align-items:center;gap:7px;padding:10px 4px;"
                + "border-radius:14px;text-decoration:none;color:#C8C8D2}"
                + ".fav:active{background:rgba(255,255,255,0.05)}"
                + ".fav-i{width:40px;height:40px;border-radius:12px;background:#151519;"
                + "display:flex;align-items:center;justify-content:center;font-size:16px;font-weight:700;color:#ECECF2}"
                + ".fav span{font-size:11.5px;max-width:72px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}"
                + "</style></head><body>"
                + "<svg class='logo' viewBox='17 17 66 66' fill='none' stroke='url(#g)' stroke-width='8' stroke-linecap='round'"
                + " stroke-linejoin='round'><defs><linearGradient id='g' gradientUnits='userSpaceOnUse' x1='21' y1='21' x2='79' y2='79'>"
                + "<stop stop-color='#fff'/><stop offset='1' stop-color='#b5a0fe'/></linearGradient></defs>"
                + "<path d='M70.5 29.5A29 29 0 1 0 79 50H50M50 21A12.2 29 0 0 0 50 79'/></svg>"
                + "<div class='wordmark'>GL-browser</div>"
                + "<div class='pill-wrap'><a class='search-btn' href='gl://omnibox'>"
                + "<svg width='17' height='17' viewBox='0 0 24 24' fill='none' stroke='#7E7E8A' stroke-width='2' stroke-linecap='round'>"
                + "<circle cx='11' cy='11' r='7'/><line x1='20' y1='20' x2='16.2' y2='16.2'/></svg>"
                + "<span>Search or enter URL</span></a></div>"
                + body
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
