package dev.lumen.mobile;

import android.graphics.Bitmap;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * Lightweight browser state model kept in sync with BloodCore JSON.
 * Stores tiny RGB_565 thumbnails & cached favicons separately from Blood serialized state
 * so persistence stays instant and RAM stays tiny.
 */
public final class BrowserState {
    public static final String START_URL = "lumen://home";

    public static final class Page {
        public String url;
        public String title;

        public Page(String url, String title) {
            this.url = url == null ? START_URL : url;
            this.title = title == null ? "" : title;
        }
    }

    public static final class Tab {
        public long id;
        public String url;
        public String title;
        public int scrollY;
        public boolean pinned;
        public boolean hibernated;
        public int zoomPct = 100;
        public boolean desktopSite;
        public boolean nightShade;
        public long lastActiveMs;

        // UI-only transient caches (never serialized)
        public Bitmap thumbnail;
        public Bitmap favicon;
        public boolean pageIsLight;

        public Tab(long id, String url, String title) {
            this.id = id;
            this.url = url;
            this.title = title;
            this.lastActiveMs = System.currentTimeMillis();
        }
    }

    public static final class Space {
        public String name;
        public int accent;
        public int selected;
        public boolean folded;
        public final List<Tab> tabs = new ArrayList<>();

        public Space(String name, int accent) {
            this.name = name;
            this.accent = accent;
        }
    }

    public static final class DownloadItem {
        public long id;
        public String url;
        public String filename;
        public String status;

        public DownloadItem(long id, String url, String filename, String status) {
            this.id = id;
            this.url = url;
            this.filename = filename;
            this.status = status;
        }
    }

    public final List<Space> spaces = new ArrayList<>();
    public int currentSpace;
    public long serial = 1;
    public final List<Page> favorites = new ArrayList<>();
    public final List<Page> bookmarks = new ArrayList<>();
    public final List<Page> recent = new ArrayList<>();
    public final List<DownloadItem> downloads = new ArrayList<>();
    public boolean blocking = true;
    public int blockedTotal = 0;
    public boolean nightShadeGlobal = false;
    public boolean javascriptEnabled = true;
    public int sleepingCount = 0;
    public int zoomDefault = 100;

    private final Map<String, Bitmap> faviconCache = new HashMap<>();

    public static BrowserState fresh() {
        BrowserState s = new BrowserState();
        Space personal = new Space("Personal", ThemePalette.ACCENT_BLOOD);
        personal.tabs.add(new Tab(s.nextId(), "https://blood-lang.org", "Blood"));
        Tab wiki = new Tab(s.nextId(), "https://es.wikipedia.org/wiki/Interfaz_de_usuario", "Interfaz de usuario - Wikipedia");
        wiki.hibernated = true;
        wiki.pageIsLight = true;
        personal.tabs.add(wiki);
        Tab home = new Tab(s.nextId(), START_URL, "New Tab");
        home.hibernated = true;
        personal.tabs.add(home);

        Space work = new Space("Work", ThemePalette.ACCENT_BLUE);
        Tab gh = new Tab(s.nextId(), "https://github.com/anomalyco/blood", "anomalyco/blood");
        gh.pinned = true;
        gh.hibernated = true;
        work.tabs.add(gh);
        Tab docs = new Tab(s.nextId(), "https://blood-lang.org/docs", "Blood Docs");
        docs.hibernated = true;
        work.tabs.add(docs);

        Space studio = new Space("Studio", ThemePalette.ACCENT_PURPLE);
        Tab sp = new Tab(s.nextId(), START_URL, "Studio Home");
        sp.hibernated = true;
        studio.tabs.add(sp);

        s.spaces.add(personal);
        s.spaces.add(work);
        s.spaces.add(studio);
        s.currentSpace = 0;

        s.favorites.add(new Page("https://blood-lang.org", "Blood"));
        s.favorites.add(new Page("https://es.wikipedia.org/wiki/Interfaz_de_usuario", "Wikipedia"));
        s.favorites.add(new Page("https://github.com", "GitHub"));
        s.favorites.add(new Page("https://youtube.com", "YouTube"));
        s.favorites.add(new Page("https://reddit.com", "Reddit"));
        s.favorites.add(new Page("https://chatgpt.com", "ChatGPT"));
        s.favorites.add(new Page("https://discord.com", "Discord"));
        s.favorites.add(new Page("https://open.spotify.com", "Spotify"));

        s.bookmarks.add(new Page("https://blood-lang.org", "Blood Language"));
        s.bookmarks.add(new Page("https://es.wikipedia.org/wiki/Interfaz_de_usuario", "Interfaz de usuario"));
        s.bookmarks.add(new Page("https://github.com/anomalyco/blood", "Blood on GitHub"));

        s.recomputeSleeping();
        return s;
    }

    public long nextId() {
        return serial++;
    }

    public Space activeSpace() {
        if (spaces.isEmpty()) {
            Space p = new Space("Personal", ThemePalette.ACCENT_BLOOD);
            p.tabs.add(new Tab(nextId(), START_URL, "New Tab"));
            spaces.add(p);
            currentSpace = 0;
        }
        currentSpace = Math.max(0, Math.min(currentSpace, spaces.size() - 1));
        return spaces.get(currentSpace);
    }

    public Tab activeTab() {
        Space sp = activeSpace();
        if (sp.tabs.isEmpty()) {
            sp.tabs.add(new Tab(nextId(), START_URL, "New Tab"));
            sp.selected = 0;
        }
        sp.selected = Math.max(0, Math.min(sp.selected, sp.tabs.size() - 1));
        return sp.tabs.get(sp.selected);
    }

    public int totalTabs() {
        int count = 0;
        for (Space sp : spaces) {
            count += sp.tabs.size();
        }
        return count;
    }

    public int recomputeSleeping() {
        int s = 0;
        Tab active = activeTab();
        for (Space sp : spaces) {
            for (Tab t : sp.tabs) {
                if (t.id != active.id && t.hibernated) {
                    s++;
                }
            }
        }
        sleepingCount = s;
        return s;
    }

    public int hibernateInactive() {
        Tab active = activeTab();
        int newly = 0;
        for (Space sp : spaces) {
            for (Tab t : sp.tabs) {
                if (t.id != active.id) {
                    if (!t.hibernated) {
                        t.hibernated = true;
                        newly++;
                    }
                }
            }
        }
        recomputeSleeping();
        return newly;
    }

    public boolean isBookmarked(String url) {
        if (url == null || url.isEmpty() || START_URL.equals(url)) return false;
        for (Page p : bookmarks) {
            if (url.equals(p.url)) return true;
        }
        return false;
    }

    public boolean toggleBookmark(String url, String title) {
        if (url == null || url.isEmpty() || START_URL.equals(url)) return false;
        for (int i = 0; i < bookmarks.size(); i++) {
            if (url.equals(bookmarks.get(i).url)) {
                bookmarks.remove(i);
                return false;
            }
        }
        if (bookmarks.size() >= 64) {
            bookmarks.remove(bookmarks.size() - 1);
        }
        bookmarks.add(0, new Page(url, title == null || title.isEmpty() ? BloodCore.displayHost(url) : title));
        return true;
    }

    public void rememberHistory(String url, String title) {
        if (url == null || url.isEmpty() || START_URL.equals(url) || url.startsWith("data:") || url.startsWith("about:")) {
            return;
        }
        for (int i = recent.size() - 1; i >= 0; i--) {
            if (url.equals(recent.get(i).url)) {
                recent.remove(i);
            }
        }
        recent.add(0, new Page(url, title == null || title.isEmpty() ? BloodCore.displayHost(url) : title));
        while (recent.size() > 64) {
            recent.remove(recent.size() - 1);
        }
    }

    public void clearHistory() {
        recent.clear();
    }

    public void addDownload(String url, String filename, String status) {
        if (downloads.size() >= 32) {
            downloads.remove(downloads.size() - 1);
        }
        downloads.add(0, new DownloadItem(nextId(), url, filename, status));
    }

    public Bitmap getCachedFavicon(String host) {
        if (host == null) return null;
        return faviconCache.get(host);
    }

    public void putCachedFavicon(String host, Bitmap bmp) {
        if (host == null || bmp == null) return;
        if (faviconCache.size() > 48) {
            faviconCache.clear();
        }
        faviconCache.put(host, bmp);
    }

    public void setActiveTab(int spaceIdx, int tabIdx) {
        Tab prev = activeTab();
        prev.hibernated = true;
        prev.lastActiveMs = System.currentTimeMillis();

        currentSpace = Math.max(0, Math.min(spaceIdx, spaces.size() - 1));
        Space sp = activeSpace();
        sp.selected = Math.max(0, Math.min(tabIdx, sp.tabs.size() - 1));
        Tab next = activeTab();
        next.hibernated = false;
        next.lastActiveMs = System.currentTimeMillis();
        recomputeSleeping();
    }

    public Tab addTab(String url, String title, boolean select) {
        Space sp = activeSpace();
        Tab t = new Tab(nextId(), url == null || url.isEmpty() ? START_URL : url, title == null ? "New Tab" : title);
        sp.tabs.add(t);
        if (select) {
            Tab prev = sp.tabs.get(sp.selected);
            if (prev.id != t.id) prev.hibernated = true;
            sp.selected = sp.tabs.size() - 1;
            t.hibernated = false;
        } else {
            t.hibernated = true;
        }
        recomputeSleeping();
        return t;
    }

    public void closeTab(int spaceIdx, int tabIdx) {
        if (spaceIdx < 0 || spaceIdx >= spaces.size()) return;
        Space sp = spaces.get(spaceIdx);
        if (tabIdx < 0 || tabIdx >= sp.tabs.size()) return;
        Tab removed = sp.tabs.remove(tabIdx);
        if (removed.thumbnail != null && !removed.thumbnail.isRecycled()) {
            removed.thumbnail.recycle();
        }
        if (sp.tabs.isEmpty()) {
            sp.tabs.add(new Tab(nextId(), START_URL, "New Tab"));
            sp.selected = 0;
        } else if (tabIdx < sp.selected || sp.selected >= sp.tabs.size()) {
            sp.selected = Math.max(0, Math.min(sp.selected - 1, sp.tabs.size() - 1));
        }
        activeTab().hibernated = false;
        recomputeSleeping();
    }

    public void addSpace(String name) {
        if (spaces.size() >= 9) return;
        int[] palette = {
                ThemePalette.ACCENT_BLOOD,
                ThemePalette.ACCENT_BLUE,
                ThemePalette.ACCENT_PURPLE,
                0xFF2DC97E,
                0xFFF5A623,
                0xFFE86FA0
        };
        Space sp = new Space(name, palette[spaces.size() % palette.length]);
        sp.tabs.add(new Tab(nextId(), START_URL, "New Tab"));
        spaces.add(sp);
        setActiveTab(spaces.size() - 1, 0);
    }

    public String getThumbnailDomain(Tab t) {
        return BloodCore.displayHost(t.url);
    }
}
