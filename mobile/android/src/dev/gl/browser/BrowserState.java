package dev.gl.browser;

import android.graphics.Bitmap;
import android.os.Bundle;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.Iterator;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/**
 * Lightweight browser state model kept in sync with GLCore.
 * Stores tiny RGB_565 thumbnails & cached favicons separately from serialized state
 * so persistence stays instant and RAM stays minimal.
 */
public final class BrowserState {
    public static final String START_URL = "gl://home";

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
        public boolean incognito; // never saved, no history, no cookies or site storage
        public boolean pinned;
        public boolean hibernated;
        public int zoomPct = 100;
        public boolean desktopSite;
        public boolean nightShade;
        public long lastActiveMs;

        // UI-only transient caches (never serialized)
        public Bitmap thumbnail;
        public Bitmap favicon;
        public volatile byte[] cover; // JPEG shown while the page opens again
        public Bundle history;        // back and forward list
        public String pageState;      // see PageState
        public int hold;
        public boolean pageIsLight;
        public int pageBgColor = ThemePalette.DARK_BG;
        public boolean pageBottomIsLight;
        public int pageBottomBgColor = ThemePalette.DARK_BG;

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
        public int icon; // 0..8 matching Desktop's 9 Space icons
        public int selected;
        public boolean folded;
        boolean thumbnailsRequested;
        public final List<Tab> tabs = new ArrayList<>();

        public Space(String name, int accent, int icon) {
            this.name = name;
            this.accent = accent;
            this.icon = icon;
        }
    }

    public static final class DownloadItem {
        public long id;
        public long dmId = -1L;
        public String url;
        public String filename;
        public String status;

        public DownloadItem(long id, String url, String filename, String status) {
            this(id, -1L, url, filename, status);
        }

        public DownloadItem(long id, long dmId, String url, String filename, String status) {
            this.id = id;
            this.dmId = dmId;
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
    public volatile boolean blocking = true;
    public volatile int adblockLevel = 2;
    public volatile boolean cosmeticFilter = true;
    public volatile boolean blockRedirects = true;
    public volatile boolean clickToPlay = true;
    public int blockedTotal = 0;
    public boolean nightShadeGlobal = false;
    public boolean javascriptEnabled = true;
    public boolean showHistoryOnNewTab = true;
    public boolean showFavoritesOnNewTab = false;
    public boolean avoidBottomOverlap = true;
    public int sleepingCount = 0;
    public int zoomDefault = 100;
    public final Map<String, Integer> domainZooms = new HashMap<>();
    public final List<String> nightShadeHosts = new ArrayList<>();

    private final Map<String, Bitmap> faviconCache = new HashMap<>();

    public static BrowserState fresh() {
        BrowserState s = new BrowserState();
        Space personal = new Space("Personal", ThemePalette.ACCENT_BLOOD, 0); // Home
        personal.tabs.add(new Tab(s.nextId(), START_URL, "Nueva pestaña"));
        s.spaces.add(personal);
        // Other spaces stay empty until opened; activeTab() adds their start page then.
        s.spaces.add(new Space("Trabajo", ThemePalette.ACCENT_BLUE, 1)); // Briefcase
        s.spaces.add(new Space("Estudio", ThemePalette.ACCENT_PURPLE, 2)); // Code
        s.currentSpace = 0;

        s.favorites.add(new Page("https://blood-lang.org", "Blood"));
        s.favorites.add(new Page("https://es.wikipedia.org/wiki/Interfaz_de_usuario", "Wikipedia"));
        s.favorites.add(new Page("https://github.com", "GitHub"));
        s.favorites.add(new Page("https://youtube.com", "YouTube"));
        s.favorites.add(new Page("https://reddit.com", "Reddit"));
        s.favorites.add(new Page("https://chatgpt.com", "ChatGPT"));
        s.favorites.add(new Page("https://discord.com", "Discord"));
        s.favorites.add(new Page("https://open.spotify.com", "Spotify"));

        s.recomputeSleeping();
        return s;
    }

    /** Everything that survives closing the app. Private tabs are left out. */
    public String toJson() {
        try {
            JSONObject root = new JSONObject();
            JSONArray outSpaces = new JSONArray();
            for (Space sp : spaces) {
                JSONArray outTabs = new JSONArray();
                int selected = 0;
                for (int i = 0; i < sp.tabs.size(); i++) {
                    Tab t = sp.tabs.get(i);
                    if (t.incognito) continue;
                    // A closed private tab hands the selection to the tab before it.
                    if (i <= sp.selected) selected = outTabs.length();
                    outTabs.put(new JSONObject()
                            .put("id", t.id).put("url", t.url).put("title", t.title)
                            .put("scroll", t.scrollY).put("pinned", t.pinned)
                            .put("zoom", t.zoomPct).put("desktop", t.desktopSite)
                            .put("night", t.nightShade).put("active", t.lastActiveMs));
                }
                outSpaces.put(new JSONObject()
                        .put("name", sp.name).put("accent", sp.accent).put("icon", sp.icon)
                        .put("folded", sp.folded).put("selected", selected).put("tabs", outTabs));
            }
            JSONArray outDownloads = new JSONArray();
            for (DownloadItem d : downloads) {
                outDownloads.put(new JSONObject()
                        .put("id", d.id).put("dmId", d.dmId)
                        .put("url", d.url).put("filename", d.filename)
                        .put("status", d.status));
            }
            root.put("spaces", outSpaces).put("current", currentSpace).put("serial", serial)
                    .put("favorites", pagesToJson(favorites))
                    .put("bookmarks", pagesToJson(bookmarks))
                    .put("recent", pagesToJson(recent))
                    .put("downloads", outDownloads)
                    .put("blocking", blocking).put("adblock", adblockLevel)
                    .put("cosmetic", cosmeticFilter).put("redirects", blockRedirects)
                    .put("clickToPlay", clickToPlay)
                    .put("blocked", blockedTotal).put("night", nightShadeGlobal)
                    .put("js", javascriptEnabled).put("zoom", zoomDefault)
                    .put("zooms", new JSONObject(domainZooms))
                    .put("nightHosts", new JSONArray(nightShadeHosts));
            return root.toString();
        } catch (Exception e) {
            return null;
        }
    }

    /** Reads toJson() back. Returns null when there is nothing usable. */
    public static BrowserState fromJson(String json) {
        try {
            JSONObject root = new JSONObject(json);
            JSONArray inSpaces = root.getJSONArray("spaces");
            BrowserState s = new BrowserState();
            long maxId = 0;
            for (int si = 0; si < inSpaces.length(); si++) {
                JSONObject so = inSpaces.getJSONObject(si);
                Space sp = new Space(so.getString("name"), so.getInt("accent"), so.getInt("icon"));
                sp.folded = so.optBoolean("folded");
                JSONArray inTabs = so.getJSONArray("tabs");
                for (int ti = 0; ti < inTabs.length(); ti++) {
                    JSONObject to = inTabs.getJSONObject(ti);
                    String url = to.optString("url", START_URL);
                    if (url.startsWith("data:") || url.startsWith("about:")) url = START_URL;
                    Tab t = new Tab(to.getLong("id"), url, to.optString("title"));
                    t.scrollY = to.optInt("scroll");
                    t.pinned = to.optBoolean("pinned");
                    t.zoomPct = to.optInt("zoom", 100);
                    t.desktopSite = to.optBoolean("desktop");
                    t.nightShade = to.optBoolean("night");
                    t.lastActiveMs = to.optLong("active", t.lastActiveMs);
                    t.hibernated = true;
                    maxId = Math.max(maxId, t.id);
                    sp.tabs.add(t);
                }
                sp.selected = so.optInt("selected");
                s.spaces.add(sp);
            }
            if (s.spaces.isEmpty()) return null;
            s.currentSpace = root.optInt("current");
            s.serial = Math.max(root.optLong("serial", 1), maxId + 1);
            pagesFromJson(root.optJSONArray("favorites"), s.favorites);
            pagesFromJson(root.optJSONArray("bookmarks"), s.bookmarks);
            pagesFromJson(root.optJSONArray("recent"), s.recent);
            JSONArray inDownloads = root.optJSONArray("downloads");
            if (inDownloads != null) {
                for (int i = 0; i < inDownloads.length(); i++) {
                    JSONObject dl = inDownloads.optJSONObject(i);
                    if (dl == null) continue;
                    long id = dl.optLong("id", s.nextId());
                    maxId = Math.max(maxId, id);
                    s.downloads.add(new DownloadItem(id, dl.optLong("dmId", -1L),
                            dl.optString("url"), dl.optString("filename"), dl.optString("status", "En cola")));
                }
                s.serial = Math.max(s.serial, maxId + 1);
            }
            s.blocking = root.optBoolean("blocking", true);
            s.adblockLevel = root.optInt("adblock", 2);
            s.cosmeticFilter = root.optBoolean("cosmetic", true);
            s.blockRedirects = root.optBoolean("redirects", true);
            s.clickToPlay = root.optBoolean("clickToPlay", true);
            s.blockedTotal = root.optInt("blocked");
            s.nightShadeGlobal = root.optBoolean("night");
            s.javascriptEnabled = root.optBoolean("js", true);
            s.zoomDefault = root.optInt("zoom", 100);
            JSONObject zooms = root.optJSONObject("zooms");
            if (zooms != null) {
                for (Iterator<String> it = zooms.keys(); it.hasNext(); ) {
                    String host = it.next();
                    s.domainZooms.put(host, zooms.getInt(host));
                }
            }
            JSONArray hosts = root.optJSONArray("nightHosts");
            if (hosts != null) {
                for (int i = 0; i < hosts.length(); i++) s.nightShadeHosts.add(hosts.getString(i));
            }
            s.activeTab().hibernated = false;
            s.recomputeSleeping();
            return s;
        } catch (Exception e) {
            return null;
        }
    }

    private static JSONArray pagesToJson(List<Page> pages) throws JSONException {
        JSONArray out = new JSONArray();
        for (Page p : pages) out.put(new JSONObject().put("url", p.url).put("title", p.title));
        return out;
    }

    private static void pagesFromJson(JSONArray in, List<Page> out) throws JSONException {
        if (in == null) return;
        for (int i = 0; i < in.length(); i++) {
            JSONObject p = in.getJSONObject(i);
            out.add(new Page(p.getString("url"), p.optString("title")));
        }
    }

    public long nextId() {
        return serial++;
    }

    public Space activeSpace() {
        if (spaces.isEmpty()) {
            Space p = new Space("Personal", ThemePalette.ACCENT_BLOOD, 0);
            p.tabs.add(new Tab(nextId(), START_URL, "Nueva pestaña"));
            spaces.add(p);
            currentSpace = 0;
        }
        currentSpace = Math.max(0, Math.min(currentSpace, spaces.size() - 1));
        return spaces.get(currentSpace);
    }

    public Tab activeTab() {
        Space sp = activeSpace();
        if (sp.tabs.isEmpty()) {
            sp.tabs.add(new Tab(nextId(), START_URL, "Nueva pestaña"));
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
                if (t.id != active.id && !t.hibernated) {
                    t.hibernated = true;
                    newly++;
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
        bookmarks.add(0, new Page(url, title == null || title.isEmpty() ? GLCore.displayHost(url) : title));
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
        recent.add(0, new Page(url, title == null || title.isEmpty() ? GLCore.displayHost(url) : title));
        while (recent.size() > 64) {
            recent.remove(recent.size() - 1);
        }
    }

    public void clearHistory() {
        recent.clear();
    }

    public DownloadItem addDownload(String url, String filename, String status) {
        if (downloads.size() >= 32) {
            downloads.remove(downloads.size() - 1);
        }
        DownloadItem item = new DownloadItem(nextId(), url, filename, status);
        downloads.add(0, item);
        return item;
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
        Tab t = new Tab(nextId(), url == null || url.isEmpty() ? START_URL : url, title == null ? "Nueva pestaña" : title);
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
        // The switcher and stacked previews may still be animating with this bitmap.
        sp.tabs.remove(tabIdx).thumbnail = null;
        if (sp.tabs.isEmpty()) {
            sp.tabs.add(new Tab(nextId(), START_URL, "Nueva pestaña"));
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
        int idx = spaces.size();
        Space sp = new Space(name, palette[idx % palette.length], idx % 9);
        sp.tabs.add(new Tab(nextId(), START_URL, "Nueva pestaña"));
        spaces.add(sp);
        setActiveTab(spaces.size() - 1, 0);
    }

    private static final int[] DESKTOP_ACCENTS = {
            0xFFFFBD72, 0xFF76C8D6, 0xFFB5A0FE,
            0xFFEC96AC, 0xFF96C2FF, 0xFF94D2AC,
            0xFFFAB185, 0xFFDA9ADA, 0xFFBECEE1
    };

    private static int accentToIndex(int argb) {
        for (int i = 0; i < DESKTOP_ACCENTS.length; i++) {
            if (DESKTOP_ACCENTS[i] == argb) return i;
        }
        if (argb == ThemePalette.ACCENT_BLUE) return 1;
        if (argb == ThemePalette.ACCENT_PURPLE) return 2;
        if (argb == 0xFF2DC97E || argb == 0xFF10B981) return 5;
        if (argb == 0xFFF5A623 || argb == 0xFFF59E0B) return 6;
        if (argb == 0xFFE86FA0 || argb == 0xFFEC4899) return 3;
        return 0;
    }

    private static int indexToAccent(int idx) {
        return DESKTOP_ACCENTS[Math.abs(idx) % DESKTOP_ACCENTS.length];
    }

    private static boolean isWebUrl(String url) {
        return url != null && (url.startsWith("http://") || url.startsWith("https://"));
    }

    /** Exports Desktop-compatible SyncBundle JSON v2. */
    public String exportSyncBundleJson() {
        try {
            JSONObject root = new JSONObject();
            root.put("version", 2);
            JSONArray outSpaces = new JSONArray();
            for (Space sp : spaces) {
                JSONObject sObj = new JSONObject();
                sObj.put("name", sp.name);
                sObj.put("accent", accentToIndex(sp.accent));
                sObj.put("icon", Math.max(0, Math.min(8, sp.icon)));
                JSONArray outTabs = new JSONArray();
                int sel = 0;
                for (int ti = 0; ti < sp.tabs.size(); ti++) {
                    Tab t = sp.tabs.get(ti);
                    if (!isWebUrl(t.url) || t.incognito) continue;
                    if (ti == sp.selected) sel = outTabs.length();
                    JSONObject tObj = new JSONObject();
                    tObj.put("id", t.id);
                    JSONObject pObj = new JSONObject();
                    pObj.put("url", t.url);
                    pObj.put("title", t.title == null ? "" : t.title);
                    tObj.put("page", pObj);
                    tObj.put("scroll", Math.max(0, t.scrollY));
                    tObj.put("pinned", t.pinned);
                    tObj.put("folder_id", 0);
                    outTabs.put(tObj);
                }
                sObj.put("tabs", outTabs);
                sObj.put("folders", new JSONArray());
                sObj.put("selected", outTabs.length() == 0 ? 0 : sel);
                sObj.put("folded", sp.folded);
                outSpaces.put(sObj);
            }
            root.put("spaces", outSpaces);

            JSONArray outFavs = new JSONArray();
            for (Page f : favorites) {
                if (!isWebUrl(f.url) || outFavs.length() >= 8) continue;
                JSONObject fo = new JSONObject();
                fo.put("url", f.url);
                fo.put("title", f.title == null ? "" : f.title);
                outFavs.put(fo);
            }
            root.put("favorites", outFavs);

            JSONArray outRec = new JSONArray();
            for (Page r : recent) {
                if (!isWebUrl(r.url) || outRec.length() >= 64) continue;
                JSONObject ro = new JSONObject();
                ro.put("url", r.url);
                ro.put("title", r.title == null ? "" : r.title);
                outRec.put(ro);
            }
            root.put("recent", outRec);

            JSONArray outZooms = new JSONArray();
            for (Map.Entry<String, Integer> e : domainZooms.entrySet()) {
                if (outZooms.length() >= 64) break;
                JSONObject zo = new JSONObject();
                zo.put("host", e.getKey());
                zo.put("pct", Math.max(50, Math.min(200, e.getValue())));
                outZooms.put(zo);
            }
            root.put("zooms", outZooms);

            JSONArray outNs = new JSONArray();
            for (String nh : nightShadeHosts) {
                if (outNs.length() >= 64) break;
                outNs.put(nh);
            }
            root.put("night_shade_hosts", outNs);

            String json = root.toString();
            GLCore.importSyncNative(json);
            return json;
        } catch (Exception e) {
            return null;
        }
    }

    /** Imports Desktop-compatible SyncBundle JSON v1 or v2. Returns true on success. */
    public boolean importSyncBundleJson(String json) {
        if (json == null || json.trim().isEmpty()) return false;
        try {
            JSONObject root = new JSONObject(json);
            int ver = root.optInt("version", 0);
            if (ver != 1 && ver != 2) return false;
            JSONArray inSpaces = root.optJSONArray("spaces");
            if (inSpaces == null || inSpaces.length() == 0) return false;

            List<Space> newSpaces = new ArrayList<>();
            long nextSerial = serial;
            int spaceLimit = Math.min(inSpaces.length(), 9);
            for (int si = 0; si < spaceLimit; si++) {
                JSONObject sObj = inSpaces.optJSONObject(si);
                if (sObj == null) continue;
                String name = sObj.optString("name", "").trim();
                if (name.isEmpty() || name.length() > 80) name = "Espacio " + (si + 1);
                int icon = Math.abs(sObj.optInt("icon", si)) % 9;
                Space sp = new Space(name, indexToAccent(sObj.optInt("accent", si)), icon);
                sp.folded = sObj.optBoolean("folded", false);
                JSONArray inTabs = sObj.optJSONArray("tabs");
                if (inTabs != null) {
                    for (int ti = 0; ti < inTabs.length(); ti++) {
                        JSONObject tObj = inTabs.optJSONObject(ti);
                        if (tObj == null) continue;
                        JSONObject pObj = tObj.optJSONObject("page");
                        String url = pObj != null ? pObj.optString("url", "") : tObj.optString("url", "");
                        if (!isWebUrl(url)) continue;
                        String title = pObj != null ? pObj.optString("title", "") : tObj.optString("title", "");
                        long tid = tObj.optLong("id", 0);
                        if (tid <= 0) tid = nextSerial++;
                        else if (tid >= nextSerial) nextSerial = tid + 1;
                        Tab tab = new Tab(tid, url, title.isEmpty() ? GLCore.displayHost(url) : title);
                        tab.scrollY = Math.max(0, tObj.optInt("scroll", 0));
                        tab.pinned = tObj.optBoolean("pinned", false);
                        tab.hibernated = true;
                        sp.tabs.add(tab);
                    }
                }
                if (sp.tabs.isEmpty()) {
                    sp.tabs.add(new Tab(nextSerial++, START_URL, "Nueva pestaña"));
                    sp.selected = 0;
                } else {
                    int sel = sObj.optInt("selected", 0);
                    sp.selected = Math.max(0, Math.min(sel, sp.tabs.size() - 1));
                }
                newSpaces.add(sp);
            }
            if (newSpaces.isEmpty()) return false;

            List<Page> newFavs = new ArrayList<>();
            JSONArray inFavs = root.optJSONArray("favorites");
            if (inFavs != null) {
                for (int i = 0; i < inFavs.length() && newFavs.size() < 8; i++) {
                    JSONObject fo = inFavs.optJSONObject(i);
                    if (fo == null) continue;
                    String url = fo.optString("url", "");
                    if (isWebUrl(url)) newFavs.add(new Page(url, fo.optString("title", "")));
                }
            }

            List<Page> newRec = new ArrayList<>();
            JSONArray inRec = root.optJSONArray("recent");
            if (inRec != null) {
                for (int i = 0; i < inRec.length() && newRec.size() < 64; i++) {
                    JSONObject ro = inRec.optJSONObject(i);
                    if (ro == null) continue;
                    String url = ro.optString("url", "");
                    if (isWebUrl(url)) newRec.add(new Page(url, ro.optString("title", "")));
                }
            }

            spaces.clear();
            spaces.addAll(newSpaces);
            currentSpace = Math.max(0, Math.min(currentSpace, spaces.size() - 1));
            serial = nextSerial;
            if (!newFavs.isEmpty()) {
                favorites.clear();
                favorites.addAll(newFavs);
            }
            recent.clear();
            recent.addAll(newRec);
            if (ver == 2) {
                domainZooms.clear();
                JSONArray inZooms = root.optJSONArray("zooms");
                if (inZooms != null) {
                    for (int i = 0; i < inZooms.length() && domainZooms.size() < 64; i++) {
                        JSONObject zo = inZooms.optJSONObject(i);
                        if (zo == null) continue;
                        String h = zo.optString("host", "").trim().toLowerCase(Locale.ROOT);
                        if (!h.isEmpty()) domainZooms.put(h, Math.max(50, Math.min(200, zo.optInt("pct", 100))));
                    }
                }
                nightShadeHosts.clear();
                JSONArray inNs = root.optJSONArray("night_shade_hosts");
                if (inNs != null) {
                    for (int i = 0; i < inNs.length() && nightShadeHosts.size() < 64; i++) {
                        String h = inNs.optString(i, "").trim().toLowerCase(Locale.ROOT);
                        if (!h.isEmpty()) nightShadeHosts.add(h);
                    }
                }
            }
            activeTab().hibernated = false;
            recomputeSleeping();
            GLCore.importSyncNative(json);
            return true;
        } catch (Exception e) {
            return false;
        }
    }
}
