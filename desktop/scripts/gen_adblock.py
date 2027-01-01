#!/usr/bin/env python3
"""Generate desktop/adblock.blood with a curated, zero-false-positive
standard + aggressive ad/tracker/telemetry/replay/fingerprinting database
and an L1-cache-resident packed 64-bit reverse-suffix FNV-1a hash table.

Usage:
    python scripts/gen_adblock.py
"""
from pathlib import Path
import re
import json

OUT_PATH = Path(__file__).resolve().parent.parent / "adblock.blood"

FNV_OFFSET = 14695981039346656037
FNV_PRIME = 1099511628211
MASK64 = (1 << 64) - 1
HASH_SLOTS = 1024
HASH_MASK = HASH_SLOTS - 1
IDX_MASK = 1023
TAG_MASK = MASK64 ^ IDX_MASK

# Strict false-positive guard: never allow any primary site or shared CDN into the table.
PROTECTED_DOMAINS = {
    "google.com", "www.google.com", "accounts.google.com", "fonts.googleapis.com",
    "fonts.gstatic.com", "gstatic.com", "googleapis.com", "googleusercontent.com",
    "youtube.com", "www.youtube.com", "youtu.be", "i.ytimg.com", "ytimg.com",
    "github.com", "api.github.com", "raw.githubusercontent.com", "githubusercontent.com",
    "github.io", "gitlab.com", "bitbucket.org",
    "wikipedia.org", "en.wikipedia.org", "es.wikipedia.org", "wikimedia.org",
    "reddit.com", "www.reddit.com", "redd.it", "redditmedia.com",
    "discord.com", "discordapp.com", "cdn.discordapp.com",
    "spotify.com", "open.spotify.com", "scdn.co",
    "chatgpt.com", "openai.com", "anthropic.com", "claude.ai",
    "microsoft.com", "windows.com", "live.com", "office.com", "outlook.com",
    "apple.com", "icloud.com", "mzstatic.com",
    "amazon.com", "aws.amazon.com", "amazonaws.com", "cloudfront.net",
    "facebook.com", "www.facebook.com", "instagram.com", "whatsapp.com", "meta.com",
    "twitter.com", "x.com", "twimg.com", "t.co",
    "linkedin.com", "tiktok.com", "pinterest.com", "snapchat.com",
    "cloudflare.com", "cdnjs.cloudflare.com", "jsdelivr.net", "cdn.jsdelivr.net",
    "unpkg.com", "esm.sh", "fastly.net", "akamaized.net", "akamaihd.net",
    "mozilla.org", "firefox.com", "blood-lang.org", "example.com", "example.org",
    "browserbench.org", "localhost", "127.0.0.1", "stripe.com", "js.stripe.com",
    "paypal.com", "recaptcha.net", "hcaptcha.com",
}

# Tier 1 — Standard (high-confidence ad networks, SSP/DSP, programmatic exchanges,
# cross-site ad pixels & core tracking domains; minimal site breakage).
STANDARD_DOMAINS = [
    # Publisher ad servers and programmatic bidding, including Spanish-language media.
    "ad-delivery.net", "adkernel.com", "admanmedia.com", "admedo.com",
    "adnxs.net", "adpone.com", "adsafeprotected.com", "adscale.de", "ayads.co",
    "bidsxchange.com", "bidtheatre.com", "cdn-adtech.com", "mfadsrvr.com",
    "native-adserver.com", "sharethrough.com", "yieldlab.net", "minutemedia-prebid.com",
    "adzonestatic.com", "positive-ads.com", "publinker.com", "revenuemakerdata.com",
    "cdnpublicidad.milenio.com", "pub.tappx.com", "publyads.jstag.space",
    "triggy-banners.web.app", "ssp.emol.com", "sspnm.emol.com", "bannersweb.s3.amazonaws.com",
    "pbstck.com", "onetag-sys.com", "imasdk.googleapis.com", "adtcdn.unidadeditorial.es",
    "sensic.net",
    # User-sync, identity and bidding hosts seen loading inside third-party frames.
    "bttrack.com", "gammaplatform.com", "adgrx.com", "yellowblue.io", "de17a.com",
    "dmxleo.com", "dnacdn.net", "adition.com", "adtrafficquality.google",
    "amx1.net", "mediagotechnology.com", "ctnsnet.com", "bidr.io", "pbs.yahoo.com",
    "smaato.net", "semasio.net", "ssp.wp.pl", "1rx.io", "rtbscale.com", "blismedia.com",
    "simpli.fi", "omnitagjs.com", "loopme.me", "vungle.com", "applovin.com",
    "unityads.unity3d.com", "confiant-integrations.net",
    # Popunder, ad-redirect and affiliate click-hijack networks
    "popads.net", "popcash.net", "propellerads.com", "onclkds.com", "onclickalgo.com",
    "exoclick.com", "juicyads.com", "trafficjunky.net", "clickadu.com", "hilltopads.net",
    "adsterra.com", "highperformanceformat.com", "adcash.com", "acscdn.com", "monetag.com",
    "alwingulla.com", "s.click.aliexpress.com", "click.aliexpress.com",
    "linksynergy.com", "ojrq.net", "dpbolvw.net", "tkqlhce.com", "kqzyfj.com",
    # Google Ads & core ad stack
    "doubleclick.net",
    "googlesyndication.com",
    "google-analytics.com",
    "googletagmanager.com",
    "googletagservices.com",
    "googleadservices.com",
    "adservice.google.com",
    "adsensecustomsearchads.com",
    "2mdn.net",
    "ggpht-ads.com",
    "pagead2.googlesyndication.com",
    "tpc.googlesyndication.com",
    "admob.com",
    "doubleclickbygoogle.com",
    "adservice.google.es",
    "adservice.google.co.uk",
    "adservice.google.de",
    "adservice.google.fr",
    "adservice.google.it",
    "ogads-pa.clients6.google.com",
    "analytics.google.com",
    "edge.ads.twitch.tv",
    "ads.twitch.tv",
    "ak-ads-ns.prisasd.com",
    "htlbid.com",
    "tradedoubler.com",
    "img.tradedoubler.com",
    # Amazon Ads & Telemetry
    "amazon-adsystem.com",
    "aax.amazon-adsystem.com",
    "aan.amazon.com",
    "advertising.amazon.com",
    "fls-na.amazon.com",
    "fls-eu.amazon.com",
    "fls-eu.amazon.es",
    "fls-eu.amazon.co.uk",
    "fls-eu.amazon.de",
    "fls-eu.amazon.fr",
    "fls-eu.amazon.it",
    "fls-fe.amazon.com",
    "unagi.amazon.com",
    "unagi.amazon.es",
    "unagi.amazon.co.uk",
    "unagi.amazon.de",
    "unagi.amazon.fr",
    "unagi.amazon.it",
    "unagi-eu.amazon.com",
    "unagi-na.amazon.com",
    "unagi-fe.amazon.com",
    # Microsoft / Bing Ads
    "bat.bing.com",
    "ads.microsoft.com",
    "adnxs.com",
    "adnxs-simple.com",
    "ib.adnxs.com",
    "secure.adnxs.com",
    "c.bing.com",
    # Meta / Social Ads
    "connect.facebook.net",
    "pixel.facebook.com",
    "an.facebook.com",
    "ads-twitter.com",
    "ads-api.twitter.com",
    "ads.twitter.com",
    "ads.x.com",
    "static.ads-twitter.com",
    "analytics.twitter.com",
    "ads.linkedin.com",
    "snap.licdn.com",
    "px.ads.linkedin.com",
    "ads.pinterest.com",
    "ct.pinterest.com",
    "log.pinterest.com",
    "ads.tiktok.com",
    "analytics.tiktok.com",
    "business-api.tiktok.com",
    "tr.snapchat.com",
    "sc-static.net",
    "ads.reddit.com",
    "events.redditmedia.com",
    "alb.reddit.com",
    "ads.yahoo.com",
    "analytics.yahoo.com",
    "gemini.yahoo.com",
    "adtech.de",
    "adtechus.com",
    # Major SSPs / DSPs / Exchanges / Ad Networks
    "criteo.com",
    "criteo.net",
    "pubmatic.com",
    "rubiconproject.com",
    "openx.net",
    "adsrvr.org",
    "taboola.com",
    "outbrain.com",
    "mgid.com",
    "revcontent.com",
    "zergnet.com",
    "nativo.com",
    "sharethrough.com",
    "triplelift.com",
    "3lift.com",
    "33across.com",
    "360yield.com",
    "casalemedia.com",
    "indexww.com",
    "lijit.com",
    "sovrn.com",
    "media.net",
    "contextual.media.net",
    "bidswitch.net",
    "smartadserver.com",
    "yieldmo.com",
    "kargo.com",
    "teads.tv",
    "spotxchange.com",
    "spotx.tv",
    "springserve.com",
    "freewheel.tv",
    "fwmrm.net",
    "innovid.com",
    "flashtalking.com",
    "serving-sys.com",
    "sizmek.com",
    "celtra.com",
    "jivox.com",
    "tremorhub.com",
    "unrulymedia.com",
    "gumgum.com",
    "seedtag.com",
    "richaudience.com",
    "smartclip.net",
    "adform.net",
    "adform.com",
    "adroll.com",
    "rlcdn.com",
    "liveramp.com",
    "pippio.com",
    "bluekai.com",
    "bkrtx.com",
    "krxd.net",
    "exelator.com",
    "lotame.com",
    "crwdcntrl.net",
    "demdex.net",
    "omtrdc.net",
    "2o7.net",
    "everesttech.net",
    "agkn.com",
    "dotomi.com",
    "turn.com",
    "mathtag.com",
    "mediamath.com",
    "quantserve.com",
    "quantcount.com",
    "scorecardresearch.com",
    "sb.scorecardresearch.com",
    "imrworldwide.com",
    "nielsen.com",
    "comscore.com",
    "moatads.com",
    "doubleverify.com",
    "adsafeprotected.com",
    "iasds01.com",
    "meetrics.net",
    "yieldmanager.com",
    "advertising.com",
    "atdmt.com",
    "afy11.net",
    "tribalfusion.com",
    "exponential.com",
    "conversantmedia.com",
    "valueclickmedia.com",
    "fastclick.net",
    "buysellads.com",
    "bsa.ai",
    "carbonads.com",
    "carbonads.net",
    "srv.carbonads.net",
    "ethicalads.io",
    "media.ethicalads.io",
    "infolinks.com",
    "chitika.net",
    "bidvertiser.com",
    "adblade.com",
    "adzerk.net",
    "kevel.co",
    "ezoic.net",
    "ezojs.com",
    "mediavine.com",
    "adthrive.com",
    "raptive.com",
    "freestar.com",
    "playwire.com",
    "venatusmedia.com",
    "snigelweb.com",
    "nitropay.com",
    "publift.com",
    "monumetric.com",
    "shemedia.com",
    "primis.tech",
    "connatix.com",
    "aniview.com",
    "anyclip.com",
    "vidazoo.com",
    "ex.co",
    "eyeota.net",
    "tapad.com",
    "drawbridge.com",
    "zeotap.com",
    "uidapi.com",
    "id5-sync.com",
    "sharedid.org",
    "pubcid.org",
    "intentiq.com",
    "liveintent.com",
    "liadm.com",
    "btloader.com",
    "blockthrough.com",
    "admiral.com",
    "getadmiral.com",
    "chartbeat.com",
    "chartbeat.net",
    "parsely.com",
    "permutive.com",
    "pianotier.io",
    "tinypass.com",
    "cxense.com",
    "eqads.com",
    "contextweb.com",
    "sonobi.com",
    "undertone.com",
    "rhythmone.com",
    "appnexus.com",
    "yieldlab.net",
    "improvedigital.com",
    "smilewanted.com",
    "onetag-sys.com",
    "admixer.net",
    "ssp.yahoo.com",
    "ads.yieldmo.com",
    "adhigh.net",
    "yandex.ru",
    "an.yandex.ru",
    "mc.yandex.ru",
    "adfox.ru",
    "doubleclick.com",
]

# Tier 2 — Aggressive (analytics beacons, telemetry, session replay, fingerprinting,
# crash/error collectors, marketing pixels, social widgets, popunder/push ad nets).
AGGRESSIVE_DOMAINS = [
    "permutive.app", "marfeel.com",
    "trafico.prensaiberica.es", "id5-sync.com", "eu-3-id5-sync.com", "eu-4-id5-sync.com",
    # Analytics & Product Telemetry
    "segment.io",
    "segment.com",
    "cdn.segment.com",
    "api.segment.io",
    "mixpanel.com",
    "cdn.mxpnl.com",
    "api.mixpanel.com",
    "amplitude.com",
    "api.amplitude.com",
    "cdn.amplitude.com",
    "heapanalytics.com",
    "cdn.heapanalytics.com",
    "posthog.com",
    "app.posthog.com",
    "us.i.posthog.com",
    "eu.i.posthog.com",
    "plausible.io",
    "usefathom.com",
    "simpleanalyticscdn.com",
    "counter.dev",
    "statcounter.com",
    "histats.com",
    "clicky.com",
    "static.getclicky.com",
    "woopra.com",
    "kissmetrics.com",
    "kmindex.com",
    "chartio.com",
    "pendo.io",
    "cdn.pendo.io",
    "intercom.io",
    "widget.intercom.io",
    "drift.com",
    "js.driftt.com",
    "hubspot.com",
    "hs-scripts.com",
    "hs-analytics.net",
    "hsadspixel.net",
    "hsforms.net",
    "hscollectedforms.net",
    "marketo.net",
    "munchkin.marketo.net",
    "mktoresp.com",
    "pardot.com",
    "pi.pardot.com",
    "salesforce-scrt.com",
    "evidon.com",
    "branch.io",
    "app.link",
    "appsflyer.com",
    "onelink.me",
    "adjust.com",
    "kochava.com",
    "singular.net",
    "tenjin.com",
    "tune.com",
    "mobileapptracking.com",
    "leanplum.com",
    "braze.com",
    "sdk.iad-01.braze.com",
    "iterable.com",
    "klaviyo.com",
    "static.klaviyo.com",
    "attentivemobile.com",
    "cdn.attn.tv",
    "sailthru.com",
    "emarsys.net",
    "tealiumiq.com",
    "tiqcdn.com",
    "ensighten.com",
    "commandersact.com",
    "tagcommander.com",
    "adobedtm.com",
    "assets.adobedtm.com",
    "metrics.adobe.com",
    "sc.omtrdc.net",
    "newrelic.com",
    "nr-data.net",
    "js-agent.newrelic.com",
    "bam.nr-data.net",
    "datadoghq-browser-agent.com",
    "browser-intake-datadoghq.com",
    "dynatrace.com",
    "appdynamics.com",
    "eum-appdynamics.com",
    "elastic-apm.com",
    "splunkcloud.com",
    "rum.us-east-1.amazonaws.com",
    # Session Replay & Heatmaps
    "hotjar.com",
    "hotjar.io",
    "static.hotjar.com",
    "clarity.ms",
    "www.clarity.ms",
    "fullstory.com",
    "rs.fullstory.com",
    "logrocket.com",
    "logrocket.io",
    "cdn.logrocket.io",
    "mouseflow.com",
    "cdn.mouseflow.com",
    "crazyegg.com",
    "script.crazyegg.com",
    "luckyorange.com",
    "luckyorange.net",
    "smartlook.com",
    "rec.smartlook.com",
    "inspectlet.com",
    "cdn.inspectlet.com",
    "sessioncam.com",
    "decibelinsight.net",
    "quantummetric.com",
    "contentsquare.net",
    "clicktale.net",
    "glassboxdigital.io",
    "heap.io",
    "vwo.com",
    "dev.visualwebsiteoptimizer.com",
    "optimizely.com",
    "cdn.optimizely.com",
    "abtasty.com",
    "kameleoon.io",
    "launchdarkly.com",
    "events.launchdarkly.com",
    # Error / Crash / Client Telemetry
    "sentry.io",
    "ingest.sentry.io",
    "browser.sentry-cdn.com",
    "bugsnag.com",
    "notify.bugsnag.com",
    "rollbar.com",
    "trackjs.com",
    "raygun.com",
    "raygun.io",
    "airbrake.io",
    "honeybadger.io",
    "loggly.com",
    "sumologic.com",
    "coralproject.net",
    "browser.events.data.microsoft.com",
    "vortex.data.microsoft.com",
    "telemetry.microsoft.com",
    "self.events.data.microsoft.com",
    "telemetry.mozilla.org",
    "incoming.telemetry.mozilla.org",
    "o11y.sentry.io",
    "securemetrics.apple.com",
    "metrics.apple.com",
    "metrics.icloud.com",
    "collector.github.com",
    "mybbc-analytics.files.bbci.co.uk",
    "spade.twitch.tv",
    "telemetry.stripe.com",
    "telemetry.dropbox.com",
    "geolocation.onetrust.com",
    "onetrust.com",
    "cookielaw.org",
    "didomi.io",
    "privacy-center.org",
    "privacy-mgmt.com",
    "cmp.prisa.com",
    "usercentrics.eu",
    "consentmanager.net",
    "ketchcdn.com",
    "sourcepoint.com",
    "sp-prod.net",
    "impactradius-event.com",
    "impactcdn.com",
    "brandmetrics.com",
    "hadronid.net",
    "navdmp.com",
    "rfihub.com",
    "mountain.com",
    # Fingerprinting & Bot/Device Profiling
    "fpjs.io",
    "fpcdn.io",
    "fingerprintjs.com",
    "api.fpjs.io",
    "openfpcdn.io",
    "iovation.com",
    "mpsnare.iesnare.com",
    "iesnare.com",
    "online-metrix.net",
    "threatmetrix.com",
    "sift.com",
    "siftscience.com",
    "riskified.com",
    "forter.com",
    "maxmind.com",
    "deviceatlas.com",
    "ipinfo.io",
    "ip-api.com",
    "geoip-db.com",
    "trustev.com",
    "perimeterx.net",
    "px-cdn.net",
    "px-cloud.net",
    "arkoselabs.com",
    "datadome.co",
    "api-js.datadome.co",
    "kasada.io",
    # Social Widgets & Share Trackers
    "addthis.com",
    "s7.addthis.com",
    "sharethis.com",
    "platform-api.sharethis.com",
    "addtoany.com",
    "static.addtoany.com",
    "disqus.com",
    "disquscdn.com",
    "gravatar-track.com",
    "sumome.com",
    "sumo.com",
    "fundingchoicesmessages.google.com",
    "mrf.io",
    "events.newsroom.bi",
    "pixelcounter.marca.com",
    "optinmonster.com",
    "a.omappapi.com",
    "privy.com",
    "justuno.com",
    "sleeknote.com",
    "hellobar.com",
    "exitbee.com",
    "bounceexchange.com",
    "bouncex.net",
    "wknd.ai",
    "wunderkind.co",
    "pushwoosh.com",
    "onesignal.com",
    "cdn.onesignal.com",
    "izooto.com",
    "subscribers.com",
    "webpushr.com",
    # Popunder, Push, Redirect, Click-Fraud & Aggressive Ad Nets
    "popads.net",
    "popcash.net",
    "propellerads.com",
    "propellerclick.com",
    "adsterra.com",
    "highperformanceformat.com",
    "profitabledisplaynetwork.com",
    "exoclick.com",
    "realsrv.com",
    "syndication.exoclick.com",
    "juicyads.com",
    "trafficjunky.net",
    "trafficjunky.com",
    "trafficfactory.biz",
    "hilltopads.net",
    "clickadu.com",
    "evadav.com",
    "richads.com",
    "mgid-track.com",
    "adcash.com",
    "popmyads.com",
    "zeroredirect1.com",
    "clkmon.com",
    "admaven.com",
    "dable.io",
    "yllix.com",
    "a-ads.com",
    "coinzilla.com",
    "bitmedia.io",
    "mellowads.com",
    "clicksor.com",
    "revenuehits.com",
    "monetag.com",
    "galaksion.com",
    "pushground.com",
    "rollerads.com",
    "clickaine.com",
    "adnium.com",
    "trafficstars.com",
    "plugrush.com",
    "eroadvertising.com",
    "exosrv.com",
    "traffichaus.com",
    "shorte.st",
    "adf.ly",
    "ouo.io",
    "linkvertise.com",
]

# Exclude genuine first-party destinations / auth / payment / API services to avoid site breakage.
REAL_EXCLUDE = {
    # Bot checks: without them the visitor gets a captcha instead of the page.
    "datadome.co", "perimeterx.net", "px-cdn.net", "px-cloud.net", "px-client.net",
    "yandex.ru", "nielsen.com", "comscore.com", "hubspot.com", "intercom.io",
    "drift.com", "pardot.com", "branch.io", "app.link", "klaviyo.com", "braze.com",
    "iterable.com", "launchdarkly.com", "maxmind.com", "ipinfo.io", "chartio.com",
    "sumo.com", "arkoselabs.com", "sift.com", "riskified.com", "forter.com",
    "plausible.io", "usefathom.com", "disqus.com", "disquscdn.com", "ip-api.com",
    "geoip-db.com", "newrelic.com", "dynatrace.com", "appdynamics.com",
    "elastic-apm.com", "splunkcloud.com", "onesignal.com", "admiral.com",
}

# Path tokens checked ONLY in Aggressive mode on subresources (!is_doc).
PATH_TOKENS = [
    "/ads/",
    "/adserver/",
    "/adsystem/",
    "/adservice/",
    "/pagead/",
    "/doubleclick",
    "/googlesyndication",
    "/analytics.js",
    "/gtag/js",
    "/gtm.js",
    "/fbevents.js",
    "/pixel.",
    "/tracking.js",
    "/tracker.js",
    "/telemetry",
    "/__utm.gif",
    "/prebid",
    "/pbma.js",
    "/popunder",
    "/syndication.js",
]

COSMETIC_CSS = (
    "ins.adsbygoogle,.adsbygoogle,[id^=\"google_ads_\"],[id^=\"div-gpt-ad\"],"
    "iframe[src*=\"doubleclick.net\"],iframe[src*=\"googlesyndication.com\"],"
    ".ad-slot,.ad-banner,.ad-container,.ad-wrapper,.taboola-widget,.outbrain-widget,"
    "[data-ad-slot],[data-google-query-id]"
    "{display:none!important;visibility:hidden!important;height:0!important;min-height:0!important;}"
    # Dailymotion hides its frame until the player answers, which would hide our play button too.
    "iframe.dailymotion-player{opacity:1!important;position:relative;z-index:1;}"
)

DOMAIN_RE = re.compile(r"^[a-z0-9-]+(\.[a-z0-9-]+)+$")


def clean_list(items, seen):
    out = []
    # Sort shortest-first (by label count, then length) so parent domains always win over subdomains.
    normalized = []
    for raw in items:
        d = raw.strip().lower().strip(".")
        if not d or d in PROTECTED_DOMAINS or d in REAL_EXCLUDE:
            continue
        assert DOMAIN_RE.match(d), f"Invalid domain: {d!r}"
        assert d[-1].isalpha(), f"Domain must end in ASCII letter: {d!r}"
        normalized.append(d)
    normalized.sort(key=lambda x: (x.count("."), len(x), x))
    for d in normalized:
        if d in seen:
            continue
        # Skip redundant subdomains if parent domain is already included.
        parts = d.split(".")
        if any(".".join(parts[i:]) in seen for i in range(1, len(parts) - 1)):
            continue
        seen.add(d)
        out.append(d)
    return out


def rev_fnv1a64(domain: str) -> int:
    h = FNV_OFFSET
    for b in reversed(domain.encode("ascii")):
        h = ((h ^ b) * FNV_PRIME) & MASK64
    return h


def build_hash_table(domains):
    assert len(domains) < IDX_MASK, f"Too many domains ({len(domains)}) for {HASH_SLOTS} slots"
    table = [0] * HASH_SLOTS
    max_probe = 0
    total_probe = 0
    for idx, d in enumerate(domains):
        h = rev_fnv1a64(d)
        tag = h & TAG_MASK
        pos = h & HASH_MASK
        entry = tag | (idx + 1)
        assert entry != 0
        probes = 1
        while table[pos] != 0:
            pos = (pos + 1) & HASH_MASK
            probes += 1
        table[pos] = entry
        max_probe = max(max_probe, probes)
        total_probe += probes
    avg_probe = total_probe / len(domains)
    return table, avg_probe, max_probe


def fmt_str_array(items, indent="    ", per_line=3):
    lines = []
    for i in range(0, len(items), per_line):
        chunk = ", ".join(f'"{s.replace(chr(34), chr(92) + chr(34))}"' for s in items[i:i + per_line])
        lines.append(f"{indent}{chunk},")
    return "\n".join(lines)


def fmt_u64_array(items, indent="    ", per_line=4):
    lines = []
    for i in range(0, len(items), per_line):
        chunk = ", ".join(f"{x}" for x in items[i:i + per_line])
        lines.append(f"{indent}{chunk},")
    return "\n".join(lines)


def build_path_dispatch(tokens):
    groups = {}
    for tok in tokens:
        assert tok.startswith("/") and len(tok) >= 5, f"Token must start with '/' and len>=5: {tok!r}"
        key = ord(tok[1].lower())
        groups.setdefault(key, []).append(tok)
    arms = []
    for key in sorted(groups.keys()):
        checks = " ||\n                       ".join(
            f'starts_with_lower(bytes, i, to, "{tok}")' for tok in groups[key]
        )
        arms.append(f"                {key} => {{\n                    if {checks} {{ return true }}\n                }},")
    return "\n".join(arms)


def write_mobile(content, standard_count, domains, table):
    # Share the generated tables while retaining the platform-specific matchers.
    mobile = OUT_PATH.parents[1] / "mobile"
    core = mobile / "core/adblock.blood"
    marker = "@inline(always)"
    prefix = content.split(marker, 1)[0].replace("namespace gl", "namespace gl_mobile")
    prefix = re.sub(r"pub const ADBLOCK_AGG_COUNT:.*\n", "", prefix)
    suffix = core.read_text("utf-8").split(marker, 1)[1]
    # Keep the mobile URL parser but share the generated dispatch and CSS.
    start, end = "priv fn check_path_tokens", "priv fn split_url_fast"
    suffix = (suffix[:suffix.index(start)] + content[content.index(start):content.index(end)]
              + suffix[suffix.index(end):suffix.index("// Minimal, layout-safe")]
              + content[content.index("// Minimal, layout-safe"):])
    core.write_text(prefix + marker + suffix, encoding="utf-8", newline="\n")

    scripts = mobile / "android/src/dev/gl/browser/AdScripts.java"
    summary = f"{len(domains)} reglas y {len(PATH_TOKENS)} filtros"
    source = re.sub(r'RULES_SUMMARY = "[^"]*"', f'RULES_SUMMARY = "{summary}"', scripts.read_text("utf-8"))
    scripts.write_text(source, encoding="utf-8", newline="\n")

    header = mobile / "jni/adblock_tables.h"
    text = header.read_text("utf-8").split("\n", 1)[1]
    text = "/* Domain tables generated by desktop/scripts/gen_adblock.py. */\n" + text
    for name, count in (("STD", standard_count), ("TOTAL", len(domains)), ("PATH", len(PATH_TOKENS))):
        text = re.sub(rf"(#define ADBLOCK_{name}_COUNT +)\d+", rf"\g<1>{count}", text)
    text = (text[:text.index("static const char ADBLOCK_COSMETIC_CSS")] +
            "static const char ADBLOCK_COSMETIC_CSS[] =\n    " + json.dumps(COSMETIC_CSS) + ";\n\n" +
            text[text.index("static const uint64_t ADBLOCK_HASH_TABLE"):])
    start = text.index("static const uint64_t ADBLOCK_HASH_TABLE")
    end = text.index("static const char *const ADBLOCK_PATH_TOKENS")
    slots = re.sub(r"\d+", r"\g<0>ULL", fmt_u64_array(table))
    text = (text[:start] +
            f"static const uint64_t ADBLOCK_HASH_TABLE[{len(table)}] = {{\n{slots}\n}};\n\n"
            f"static const char *const ADBLOCK_DOMAINS[{len(domains)}] = {{\n{fmt_str_array(domains)}\n}};\n\n"
            f"static const char *const ADBLOCK_PATH_TOKENS[{len(PATH_TOKENS)}] = {{\n"
            f"{fmt_str_array(PATH_TOKENS, per_line=4)}\n}};\n\n" + text[text.index("#endif", end):])
    header.write_text(text, encoding="utf-8", newline="\n")


def main():
    seen = set()
    std_domains = clean_list(STANDARD_DOMAINS, seen)
    agg_domains = clean_list(AGGRESSIVE_DOMAINS, seen)
    all_domains = std_domains + agg_domains
    all_set = set(all_domains)
    for d in all_domains:
        parts = d.split(".")
        for i in range(1, len(parts) - 1):
            parent = ".".join(parts[i:])
            assert parent not in all_set, f"Conflict: {d} vs parent {parent}"

    table, avg_probe, max_probe = build_hash_table(all_domains)
    path_dispatch_arms = build_path_dispatch(PATH_TOKENS)
    load = len(all_domains) / HASH_SLOTS
    cosmetic_escaped = COSMETIC_CSS.replace("\\", "\\\\").replace('"', '\\"')

    content = f"""// Generated by scripts/gen_adblock.py — do not edit tables by hand.
// Architecture inspired by Brave adblock-rust / uBlock Origin fast-reject pipelines:
//   - Single-pass reverse-suffix 64-bit FNV-1a probe into a packed 1024-slot ({HASH_SLOTS * 8} B)
//     open-addressed table (load {load:.2f}, avg probe {avg_probe:.2f}, max probe {max_probe}).
//   - Exact ASCII case-insensitive verification against ADBLOCK_DOMAINS => 0% false positives.
//   - Tiered Standard ({len(std_domains)} domains) + Aggressive (+{len(agg_domains)} domains & {len(PATH_TOKENS)} path tokens)
//     = {len(all_domains)} curated real ad/tracker/analytics/telemetry/replay/fingerprinting domains.
//   - Zero heap allocations and zero buffer copies on hot checks.
namespace gl

pub const ADBLOCK_LEVEL_OFF: u64 = 0
pub const ADBLOCK_LEVEL_STANDARD: u64 = 1
pub const ADBLOCK_LEVEL_AGGRESSIVE: u64 = 2

pub const ADBLOCK_STD_COUNT: u64 = {len(std_domains)}
pub const ADBLOCK_AGG_COUNT: u64 = {len(agg_domains)}
pub const ADBLOCK_TOTAL_COUNT: u64 = {len(all_domains)}

const FNV_OFFSET: u64 = {FNV_OFFSET}
const FNV_PRIME: u64 = {FNV_PRIME}
const HASH_SLOTS: u64 = {HASH_SLOTS}
const HASH_MASK: u64 = {HASH_MASK}
const IDX_MASK: u64 = {IDX_MASK}
const TAG_MASK: u64 = {TAG_MASK}

// Packed table entries: (rev_fnv1a64(domain) & TAG_MASK) | (rule_index + 1).
// Empty slot is 0.
const ADBLOCK_HASH_TABLE: [u64; {HASH_SLOTS}] = [
{fmt_u64_array(table, per_line=4)}
]

// Indices 0..ADBLOCK_STD_COUNT are Standard; ADBLOCK_STD_COUNT..ADBLOCK_TOTAL_COUNT are Aggressive.
pub const ADBLOCK_DOMAINS: [str; {len(all_domains)}] = [
{fmt_str_array(all_domains, per_line=3)}
]

// Checked only in Aggressive mode on subresources (!is_doc).
pub const ADBLOCK_PATH_TOKENS: [str; {len(PATH_TOKENS)}] = [
{fmt_str_array(PATH_TOKENS, per_line=4)}
]

@inline(always)
priv fn ascii_lc(b: u8) -> u8 {{
    if b >= 65 && b <= 90 {{ b + 32 }} else {{ b }}
}}

@inline(always)
priv fn eq_lower_slice(hay: [u8], start: u64, end: u64, needle: str) -> bool {{
    let nb: [u8] = needle
    let nlen = nb.len()
    if end - start != nlen {{ return false }}
    for i in 0..nlen {{
        if ascii_lc(hay[start + i]) != nb[i] {{ return false }}
    }}
    true
}}

@overflow(wrap)
priv fn probe_suffix(bytes: [u8], start: u64, end: u64, h: u64, level: u64) -> bool {{
    let tag = h & TAG_MASK
    let pos = h & HASH_MASK
    for _ in 0..HASH_SLOTS {{
        let slot = ADBLOCK_HASH_TABLE[pos]
        if slot == 0 {{ return false }}
        if (slot & TAG_MASK) == tag {{
            let idx = (slot & IDX_MASK) - 1
            if idx < ADBLOCK_TOTAL_COUNT {{
                if eq_lower_slice(bytes, start, end, ADBLOCK_DOMAINS[idx]) {{
                    return level >= ADBLOCK_LEVEL_AGGRESSIVE || idx < ADBLOCK_STD_COUNT
                }}
            }}
        }}
        pos = (pos + 1) & HASH_MASK
    }}
    false
}}

@overflow(wrap)
priv fn check_host_slice(bytes: [u8], hs: u64, he: u64, level: u64) -> bool {{
    let end = he
    while end > hs && bytes[end - 1] == 46 {{ end -= 1 }}
    if end <= hs || end - hs < 4 {{ return false }}
    let last = ascii_lc(bytes[end - 1])
    if last < 97 || last > 122 {{ return false }}

    let h = FNV_OFFSET
    let dots: u64 = 0
    let i = end
    while i > hs {{
        i -= 1
        let b = bytes[i]
        if b == 46 {{
            dots += 1
            if dots >= 2 {{
                if probe_suffix(bytes, i + 1, end, h, level) {{ return true }}
            }}
        }}
        h = (h ^ ascii_lc(b).to_u64()) * FNV_PRIME
    }}
    if dots >= 1 {{
        return probe_suffix(bytes, hs, end, h, level)
    }}
    false
}}

@inline(always)
priv fn slice_matches_allow(bytes: [u8], hs: u64, he: u64, domain: str) -> bool {{
    let db: [u8] = domain
    let dlen = db.len()
    while dlen > 0 && db[dlen - 1] == 46 {{ dlen -= 1 }}
    let dstart: u64 = 0
    while dstart < dlen && db[dstart] == 46 {{ dstart += 1 }}
    let eff = dlen - dstart
    if eff == 0 || he < hs + eff {{ return false }}
    let start = he - eff
    if start > hs && bytes[start - 1] != 46 {{ return false }}
    for i in 0..eff {{
        if ascii_lc(bytes[start + i]) != ascii_lc(db[dstart + i]) {{ return false }}
    }}
    true
}}

priv fn is_slice_allowlisted(bytes: [u8], hs: u64, he: u64, allowlist: [str]) -> bool {{
    if allowlist.is_empty() {{ return false }}
    let end = he
    while end > hs && bytes[end - 1] == 46 {{ end -= 1 }}
    if end <= hs {{ return false }}
    for d in allowlist {{
        if slice_matches_allow(bytes, hs, end, d) {{ return true }}
    }}
    false
}}

priv fn adblock_is_allowlisted(host: str, allowlist: [str]) -> bool {{
    let bytes: [u8] = host
    is_slice_allowlisted(bytes, 0, bytes.len(), allowlist)
}}

@inline(always)
priv fn starts_with_lower(hay: [u8], at: u64, to: u64, needle: str) -> bool {{
    let nb: [u8] = needle
    let nlen = nb.len()
    if to <= at || to - at < nlen {{ return false }}
    for j in 0..nlen {{
        if ascii_lc(hay[at + j]) != nb[j] {{ return false }}
    }}
    true
}}

// Single-pass slash-anchored dispatch over ADBLOCK_PATH_TOKENS (zero extra scans
// on clean URLs; every token begins with '/' followed by a small first-byte set).
priv fn check_path_tokens(bytes: [u8], from: u64, to: u64) -> bool {{
    if to <= from || to - from < 5 {{ return false }}
    let i = from
    let stop = to - 4
    while i < stop {{
        if bytes[i] == 47 {{
            let next = ascii_lc(bytes[i + 1])
            match next {{
{path_dispatch_arms}
                _ => {{}},
            }}
        }}
        i += 1
    }}
    false
}}

priv fn split_url_fast(url: str, mut h_start: u64, mut h_end: u64, mut p_start: u64, mut p_end: u64) -> bool {{
    let b: [u8] = url
    let n = b.len()
    if n < 8 {{ return false }}
    // Find "://"
    let scheme_end: u64 = 0
    for i in 0..n {{
        if b[i] == 58 {{
            if i + 2 < n && b[i + 1] == 47 && b[i + 2] == 47 {{
                scheme_end = i
                break
            }}
            return false
        }}
    }}
    if scheme_end == 0 {{ return false }}
    // Allow http/https only (case-insensitive).
    let is_http = scheme_end == 4 &&
        ascii_lc(b[0]) == 104 && ascii_lc(b[1]) == 116 &&
        ascii_lc(b[2]) == 116 && ascii_lc(b[3]) == 112
    let is_https = scheme_end == 5 &&
        ascii_lc(b[0]) == 104 && ascii_lc(b[1]) == 116 &&
        ascii_lc(b[2]) == 116 && ascii_lc(b[3]) == 112 && ascii_lc(b[4]) == 115
    if !is_http && !is_https {{ return false }}

    let auth_start = scheme_end + 3
    let auth_end = n
    let at_pos = n
    for i in auth_start..n {{
        let c = b[i]
        if c == 47 || c == 63 || c == 35 {{
            auth_end = i
            break
        }}
        if c == 64 {{ at_pos = i }}
    }}
    let hs = if at_pos < auth_end {{ at_pos + 1 }} else {{ auth_start }}
    let he = auth_end
    // Strip optional :port (skip IPv6 literals [..]).
    if hs < he && b[hs] != 91 {{
        for i in hs..he {{
            if b[i] == 58 {{ he = i; break }}
        }}
    }}
    if he <= hs {{ return false }}
    let pe = n
    for i in auth_end..n {{
        if b[i] == 35 {{ pe = i; break }}
    }}
    h_start = hs
    h_end = he
    p_start = auth_end
    p_end = pe
    true
}}

@budget(max_heap_allocs: 0, max_buffer_copies: 0)
pub fn adblock_check_host(host: str, level: u64) -> bool {{
    if level == ADBLOCK_LEVEL_OFF {{ return false }}
    let bytes: [u8] = host
    check_host_slice(bytes, 0, bytes.len(), level)
}}

priv fn adblock_check_host_allow(host: str, level: u64, allowlist: [str]) -> bool {{
    if level == ADBLOCK_LEVEL_OFF {{ return false }}
    let bytes: [u8] = host
    let n = bytes.len()
    if is_slice_allowlisted(bytes, 0, n, allowlist) {{ return false }}
    check_host_slice(bytes, 0, n, level)
}}

@budget(max_heap_allocs: 0, max_buffer_copies: 0)
pub fn adblock_check_url(url: str, level: u64, is_doc: bool) -> bool {{
    if level == ADBLOCK_LEVEL_OFF {{ return false }}
    let hs: u64 = 0
    let he: u64 = 0
    let ps: u64 = 0
    let pe: u64 = 0
    if !split_url_fast(url, mut hs, mut he, mut ps, mut pe) {{ return false }}
    let b: [u8] = url
    if check_host_slice(b, hs, he, level) {{ return true }}
    if level >= ADBLOCK_LEVEL_AGGRESSIVE && !is_doc {{
        return check_path_tokens(b, ps, pe)
    }}
    false
}}

priv fn adblock_check_url_allow(url: str, level: u64, is_doc: bool, allowlist: [str]) -> bool {{
    if level == ADBLOCK_LEVEL_OFF {{ return false }}
    let hs: u64 = 0
    let he: u64 = 0
    let ps: u64 = 0
    let pe: u64 = 0
    if !split_url_fast(url, mut hs, mut he, mut ps, mut pe) {{ return false }}
    let b: [u8] = url
    if is_slice_allowlisted(b, hs, he, allowlist) {{ return false }}
    if check_host_slice(b, hs, he, level) {{ return true }}
    if level >= ADBLOCK_LEVEL_AGGRESSIVE && !is_doc {{
        return check_path_tokens(b, ps, pe)
    }}
    false
}}

// Minimal, layout-safe cosmetic CSS (no :has() or universal selectors) so
// Speedometer 3.1 style/layout recalc overhead stays effectively zero.
pub fn cosmetic_css() -> str {{
    "{cosmetic_escaped}"
}}
"""
    write_mobile(content, len(std_domains), all_domains, table)
    OUT_PATH.write_text(content, encoding="utf-8", newline="\n")
    print(f"Wrote {OUT_PATH}")
    print(f"  Standard domains : {len(std_domains)}")
    print(f"  Aggressive extra : {len(agg_domains)}")
    print(f"  Total domains    : {len(all_domains)}")
    print(f"  Path tokens      : {len(PATH_TOKENS)}")
    print(f"  Hash table       : {HASH_SLOTS} slots ({HASH_SLOTS * 8} B), load={load:.3f}, avg_probe={avg_probe:.2f}, max_probe={max_probe}")
    print(f"  Cosmetic CSS len : {len(COSMETIC_CSS)} bytes")


if __name__ == "__main__":
    main()
