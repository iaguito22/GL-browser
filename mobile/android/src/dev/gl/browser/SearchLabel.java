package dev.gl.browser;

import java.net.URI;
import java.net.URLDecoder;
import java.util.Locale;
import java.util.regex.Pattern;

/** Show the original query even if the search engine localized the page title. */
final class SearchLabel {
    private static final Pattern GOOGLE = Pattern.compile("google\\.(com|[a-z]{2}|(?:com|co)\\.[a-z]{2})");

    private SearchLabel() {}

    static String forPage(String title, String url) {
        return forPage(title, url, false);
    }

    static String forPage(String title, String url, boolean searchesOnly) {
        String label = title == null ? "" : title.trim();
        try {
            URI uri = URI.create(url);
            String host = uri.getHost() == null ? "" : uri.getHost().toLowerCase(Locale.ROOT);
            if (host.startsWith("www.")) host = host.substring(4);
            String query = uri.getRawQuery();
            boolean google = GOOGLE.matcher(host).matches();
            if (query != null && ((google || host.equals("bing.com")) && "/search".equals(uri.getPath())
                    || host.equals("duckduckgo.com"))) {
                for (String part : query.split("&")) {
                    if (!part.startsWith("q=")) continue;
                    String words = URLDecoder.decode(part.substring(2), "UTF-8").trim();
                    if (!words.isEmpty()) return words;
                }
            }
            if (google) {
                for (String suffix : new String[]{" - Buscar con Google", " - Google Search"}) {
                    if (label.endsWith(suffix)) return label.substring(0, label.length() - suffix.length()).trim();
                }
            }
            if (!searchesOnly && (label.isEmpty() || label.equals(url)) && !host.isEmpty()) return host;
        } catch (IllegalArgumentException | java.io.UnsupportedEncodingException ignored) {
            // Imported history can contain incomplete or malformed URLs.
        }
        if (searchesOnly) return "";
        return label.isEmpty() ? url : label;
    }
}
