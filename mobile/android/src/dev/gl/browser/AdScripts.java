package dev.gl.browser;

import android.net.Uri;
import android.webkit.WebResourceResponse;
import java.io.ByteArrayInputStream;
import java.nio.charset.StandardCharsets;
import java.util.Collections;

final class AdScripts {
    private AdScripts() {}
    static final String RULES_SUMMARY = "505 reglas y 20 filtros";
    private static final byte[] EMPTY_AUCTION = (
        "(()=>{const w=window,run=f=>{try{typeof f=='function'&&f()}catch(e){console.warn(e)}},"
        + "any=new Proxy(function(){},{get:(_,k)=>k===Symbol.toPrimitive?()=>'':k==='then'?undefined:any,"
        + "set:()=>true,apply:()=>any}),"
        + "lib=own=>new Proxy(own,{get:(o,k)=>k in o?o[k]:any}),"
        + "drain=q=>{const old=Array.isArray(q)?q:[];old.forEach(run);return{push:(...f)=>(f.forEach(run),1),length:0}},"
        + "real=o=>o&&o.__glStub;"
        + "if(!real(w.pbjs)){const old=w.pbjs||{},p={__glStub:1,adUnits:[],addAdUnits(){},removeAdUnit(){},"
        + "getConfig:()=>({}),setConfig(){},getAdserverTargeting:()=>({}),getBidResponses:()=>({}),"
        + "getHighestCpmBids:()=>[],"
        + "requestBids:o=>{const d=o&&o.bidsBackHandler;d&&setTimeout(()=>run(()=>d({},false)));return Promise.resolve({bids:{}})}};"
        + "const q=[old.que,old.cmd];w.pbjs=lib(p);p.que=drain(q[0]);p.cmd=drain(q[1]);}"
        + "if(!real(w.apstag)){w.apstag=lib({__glStub:1,init:(_,c)=>run(c),"
        + "fetchBids:(_,c)=>{setTimeout(()=>run(()=>c&&c([])))},setDisplayBids(){},targetingKeys:()=>[]});}"
        + "if(!real(w.googletag)){const old=w.googletag||{},g={__glStub:1,apiReady:true,pubadsReady:true};"
        + "w.googletag=lib(g);g.cmd=drain(old.cmd);}})()").getBytes(StandardCharsets.UTF_8);

    private static final byte[] PLAY = (
        "<!doctype html><meta name=viewport content='width=device-width'><style>"
        + "body,button{width:100%;height:100%;margin:0;border:0;background:#111;color:white;font-size:36px}"
        + "</style><button aria-label='Play'>&#9654;</button><script>"
        + "document.querySelector('button').onclick=()=>{const u=new URL(location.href);"
        + "u.searchParams.set('gl_play','1');u.searchParams.set('autoplay','1');"
        + "parent.postMessage('gl-play-video','*');setTimeout(()=>location.replace(u.href),1500)}"
        + "</script>").getBytes(StandardCharsets.UTF_8);

    // Reopen the original iframe from the publisher so referrer checks still work.
    static final String PLAY_LISTENER =
        "addEventListener('message',e=>{if(e.data!=='gl-play-video')return;"
        + "for(const f of document.querySelectorAll('iframe[src]')){if(f.contentWindow!==e.source)continue;"
        + "const u=new URL(f.src);if(u.protocol!=='https:'||u.origin!==e.origin||"
        + "!['www.youtube.com','www.youtube-nocookie.com','player.vimeo.com','geo.dailymotion.com','www.dailymotion.com'].includes(u.hostname))return;"
        + "u.searchParams.set('gl_play','1');u.searchParams.set('autoplay','1');f.src=u.href;break;}});";

    private static final String[] TWO_PART_TLDS = {
        "co.uk", "org.uk", "gov.uk", "ac.uk", "com.es", "gob.es", "edu.es",
        "com.br", "com.mx", "com.ar", "com.co", "com.au", "net.au", "co.jp",
    };

    static String registrableDomain(String host) {
        if (host == null) return "";
        String h = host.toLowerCase(java.util.Locale.ROOT);
        while (h.endsWith(".")) h = h.substring(0, h.length() - 1);
        if (h.startsWith("www.")) h = h.substring(4);
        int last = h.lastIndexOf('.');
        if (last <= 0) return h;
        int prev = h.lastIndexOf('.', last - 1);
        if (prev < 0) return h;
        String tail = h.substring(prev + 1);
        for (String t : TWO_PART_TLDS) {
            if (tail.equals(t)) {
                int third = h.lastIndexOf('.', prev - 1);
                return third < 0 ? h : h.substring(third + 1);
            }
        }
        return tail;
    }

    static boolean sameSite(String hostA, String hostB) {
        if (hostA == null || hostA.isEmpty() || hostB == null || hostB.isEmpty()) return true;
        return registrableDomain(hostA).equals(registrableDomain(hostB));
    }

    static boolean player(Uri uri) {
        if (!"https".equals(uri.getScheme())) return false;
        String host = uri.getHost(), path = uri.getPath();
        if (path == null || host == null) return false;
        boolean embed;
        switch (host) {
            case "www.youtube.com":
            case "www.youtube-nocookie.com":
                embed = path.startsWith("/embed/") && !"1".equals(uri.getQueryParameter("enablejsapi"));
                break;
            case "player.vimeo.com": embed = path.startsWith("/video/"); break;
            case "geo.dailymotion.com": embed = path.startsWith("/player/") && path.endsWith(".html"); break;
            case "www.dailymotion.com": embed = path.startsWith("/embed/video/"); break;
            default: return false;
        }
        return embed && !"1".equals(uri.getQueryParameter("gl_play"));
    }

    static WebResourceResponse playerButton() {
        return response("text/html", PLAY);
    }

    static WebResourceResponse blocked(Uri uri) {
        String path = uri.getPath();
        if (path != null && (path.endsWith("/gpt.js") || path.endsWith("/apstag.js")
                || path.endsWith("/pbma.js") || (path.contains("prebid") && path.endsWith(".js")))) {
            return response("application/javascript", EMPTY_AUCTION);
        }
        return response("text/plain", EMPTY);
    }

    private static final byte[] EMPTY = new byte[0];

    private static WebResourceResponse response(String mime, byte[] body) {
        return new WebResourceResponse(mime, "UTF-8", 200, "OK",
                Collections.singletonMap("Cache-Control", "no-store"), new ByteArrayInputStream(body));
    }
}
