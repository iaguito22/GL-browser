package dev.gl.browser;

/** Run with javac against SearchLabel.java, without the Android runtime. */
public final class SearchLabelTest {
    private static void check(String expected, String title, String url, boolean searchesOnly) {
        String actual = SearchLabel.forPage(title, url, searchesOnly);
        if (!expected.equals(actual)) throw new AssertionError("Expected " + expected + ", got " + actual);
    }

    public static void main(String[] args) {
        check("priors", "priors - Buscar con Google", "https://www.google.com/search?q=priors&hl=es", true);
        check("móvil nuevo", "", "https://google.es/search?hl=es&q=m%C3%B3vil+nuevo", true);
        check("C++", "", "https://www.google.co.uk/search?q=C%2B%2B", true);
        check("dos palabras", "dos palabras - Google Search", "https://google.com/search", true);
        check("", "Página", "https://example.com/search?q=hidden", true);
        check("", "Página", "https://google.com.example.org/search?q=hidden", true);
        check("", "", "https://google.com/search?q=%", true);
        check("Página", "Página", "https://www.example.org/", false);
        check("example.org", "", "https://www.example.org/", false);
    }
}
