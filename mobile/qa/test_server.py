#!/usr/bin/env python3
"""Lightweight local HTTP test server for GL-browser MOBILE QA verification.

Routes:
  /          Index page with links to all QA fixtures
  /dark      Blood-themed dark landing page (#0C0C0C, #E8253E) + blocked tracker embeds
  /light     Wikipedia-style light article page (#FFFFFF) for adaptive frosted bar QA
  /scroll    Tall scrollable page with pixel markers + live window.scrollY readout
  /download  Attachment download test (gl-test.txt)
  /health    JSON healthcheck
"""

from __future__ import annotations

import argparse
import json
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse

TRACKER_URLS = [
    "https://doubleclick.net/pixel.gif",
    "https://ad.doubleclick.net/ddm/trackimp/test",
    "https://pagead2.googlesyndication.com/pagead/js/adsbygoogle.js",
    "https://www.google-analytics.com/analytics.js",
    "https://www.googletagmanager.com/gtag/js?id=G-TEST1234",
    "https://static.hotjar.com/c/hotjar-12345.js",
    "https://connect.facebook.net/en_US/fbevents.js",
    "https://static.ads-twitter.com/uwt.js",
    "https://sb.scorecardresearch.com/beacon.js",
    "https://cdn.taboola.com/libtrc/test/loader.js",
    "https://widgets.outbrain.com/outbrain.js",
    "https://analytics.tiktok.com/i18n/pixel/events.js",
    "https://cdn.amplitude.com/libs/amplitude-8.0.0.js",
    "https://cdn.mxpnl.com/libs/mixpanel-2-latest.min.js",
    "https://cdn.segment.com/analytics.js/v1/test/analytics.min.js",
    "https://bat.bing.com/bat.js",
    "https://pixel.quantserve.com/pixel.js",
    "https://c.amazon-adsystem.com/aax2/apstag.js",
    "https://js-agent.newrelic.com/nr-loader-spa.min.js",
    "https://browser.sentry-cdn.com/7.0.0/bundle.min.js",
    "https://static.criteo.net/js/ld/ld.js",
    "https://ads.pubmatic.com/AdServer/js/pwt/test.js",
    "https://securepubads.g.doubleclick.net/tag/js/gpt.js",
    "https://stats.wp.com/e-202652.js",
    "https://trc.taboola.com/test/log/3/unip",
    "https://pixel.advertising.com/ups/1/sync",
    "https://match.adsrvr.org/track/cmf/generic",
]

INDEX_HTML = """<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <meta name="theme-color" content="#0C0C0C">
  <title>GL-browser MOBILE QA Suite</title>
  <style>
    * { box-sizing: border-box; }
    body {
      margin: 0; padding: 32px 20px 120px;
      background: #0C0C0C; color: #F5F5F7;
      font-family: ui-monospace, SFMono-Regular, Menlo, monospace;
    }
    h1 { color: #E8253E; font-size: 28px; margin: 0 0 8px; }
    p { color: #A1A1AA; font-size: 14px; line-height: 1.5; }
    a.card {
      display: block; text-decoration: none; color: inherit;
      background: #161619; border: 1px solid #FFFFFF18;
      border-radius: 16px; padding: 16px 18px; margin: 14px 0;
    }
    a.card strong { color: #FFFFFF; font-size: 16px; display: block; margin-bottom: 4px; }
    a.card span { color: #A1A1AA; font-size: 13px; }
  </style>
</head>
<body>
  <h1>GL-browser QA</h1>
  <p>Local test fixtures for dark/light chrome adaptation, ad-blocking, scrolling, hibernation, and downloads.</p>
  <a class="card" href="/dark"><strong>/dark</strong><span>Blood-themed dark landing page + 27 embedded ad/tracker requests</span></a>
  <a class="card" href="/light"><strong>/light</strong><span>Wikipedia-style light article with diagram SVG for adaptive frosted bar</span></a>
  <a class="card" href="/scroll"><strong>/scroll</strong><span>Long ruler page with live window.scrollY readout</span></a>
  <a class="card" href="/fixed-nav"><strong>/fixed-nav</strong><span>Web app with fixed 5-tab bottom navigation bar</span></a>
  <a class="card" href="/sticky-modal"><strong>/sticky-modal</strong><span>GitHub-style modal with sticky bottom footer buttons</span></a>
  <a class="card" href="/scroll-footer"><strong>/scroll-footer</strong><span>Tall page with distinct top/bottom colors + final button</span></a>
  <a class="card" href="/download"><strong>/download</strong><span>Downloads gl-test.txt attachment</span></a>
</body>
</html>
"""

def build_dark_html() -> str:
    tracker_imgs = "\n".join(
        f'    <img class="tracker" src="{url}" alt="" width="1" height="1" '
        f'onerror="window.__blocked=(window.__blocked||0)+1;window.__updateBlocked();">'
        for url in TRACKER_URLS
    )
    return f"""<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <meta name="theme-color" content="#0C0C0C">
  <title>Blood — a stupidly fast language</title>
  <style>
    :root {{
      --bg: #0C0C0C;
      --surface: #141416;
      --border: #FFFFFF14;
      --red: #E8253E;
      --red-bright: #F4314A;
      --fg: #ECECEC;
      --muted: #8E8E93;
    }}
    * {{ box-sizing: border-box; }}
    html, body {{
      margin: 0; padding: 0;
      background: radial-gradient(circle at 50% 0%, #1F0B0E 0%, var(--bg) 38%);
      background-color: #0C0C0C;
      color: var(--fg);
      font-family: ui-monospace, SFMono-Regular, Menlo, Consolas, monospace;
      -webkit-font-smoothing: antialiased;
    }}
    .wrap {{ max-width: 680px; margin: 0 auto; padding: 28px 18px 132px; }}
    .hero {{
      display: flex; align-items: center; gap: 14px;
      margin: 8px 0 22px;
    }}
    .hero svg {{ width: 58px; height: 74px; flex: 0 0 auto; }}
    .wordmark {{
      font-family: Impact, 'Arial Narrow', 'Roboto Condensed', sans-serif;
      font-weight: 900;
      font-size: 64px;
      line-height: 0.9;
      letter-spacing: -1px;
      color: var(--red);
      transform: scaleY(1.12);
      transform-origin: left center;
    }}
    .hero-meta {{
      margin-left: auto; align-self: flex-start;
      color: var(--muted); font-size: 12px; padding-top: 8px;
      display: flex; align-items: center; gap: 10px;
    }}
    .lead {{
      font-size: 16.5px; line-height: 1.72; color: #E5E5E7; margin: 0 0 18px;
    }}
    .chip {{
      display: inline-block;
      background: var(--red);
      color: #160406;
      font-weight: 800;
      font-size: 14.5px;
      letter-spacing: 0.4px;
      padding: 1px 7px 2px;
      margin: 0 1px;
      border-radius: 2px;
      text-transform: uppercase;
    }}
    .warn {{
      font-size: 15px; line-height: 1.6; color: var(--muted); margin: 0 0 26px;
    }}
    .warn b {{ color: var(--red); font-weight: 600; }}
    .tabs {{
      display: flex; gap: 22px;
      border-bottom: 1px solid var(--border);
      margin-bottom: 18px;
    }}
    .tab {{
      font-size: 13px; letter-spacing: 1.1px; text-transform: uppercase;
      padding: 8px 0 10px; color: var(--muted); border-bottom: 2px solid transparent;
    }}
    .tab.active {{ color: #FFFFFF; border-bottom-color: var(--red); }}
    .card {{
      background: #121214; border: 1px solid var(--border);
      padding: 18px 16px; border-radius: 4px; margin-bottom: 16px;
      position: relative;
    }}
    .card .copy {{
      position: absolute; top: 14px; right: 16px;
      font-size: 13px; color: var(--muted);
    }}
    .card .cmd {{ font-size: 15.5px; line-height: 1.65; color: #F2F2F7; margin: 0; }}
    .card .url {{ color: var(--red-bright); }}
    .star-row {{
      display: flex; align-items: center; gap: 16px; margin-bottom: 42px;
    }}
    .star-btn {{
      flex: 1; display: flex; align-items: center; justify-content: space-between;
      background: #141416; border: 1px solid var(--border);
      padding: 13px 16px; border-radius: 4px; font-size: 15px;
    }}
    .star-btn .left {{ display: flex; align-items: center; gap: 10px; color: #F5F5F7; }}
    .star-btn .count {{ color: var(--muted); }}
    .discord {{ color: var(--red); font-size: 15px; white-space: nowrap; text-decoration: none; }}
    h2 {{
      font-size: 20px; letter-spacing: 1.5px; text-transform: uppercase;
      color: #FFFFFF; margin: 36px 0 12px;
    }}
    .bench {{ font-size: 16px; line-height: 1.7; color: var(--muted); }}
    .stat-grid {{
      display: grid; grid-template-columns: 1fr 1fr; gap: 12px; margin-top: 22px;
    }}
    .stat {{
      background: #141416; border: 1px solid var(--border);
      padding: 14px; border-radius: 6px;
    }}
    .stat strong {{ display: block; font-size: 22px; color: var(--red); margin-bottom: 4px; }}
    .stat span {{ font-size: 12px; color: var(--muted); }}
    pre.code {{
      background: #101012; border: 1px solid var(--border);
      padding: 14px; border-radius: 6px; overflow-x: auto;
      font-size: 12.5px; line-height: 1.55; color: #D4D4D8;
    }}
    .kw {{ color: var(--red-bright); font-weight: 700; }}
    .tracker-box {{
      margin-top: 26px; padding: 12px 14px;
      background: #141416; border: 1px dashed #E8253E55;
      border-radius: 6px; font-size: 12px; color: #A1A1AA;
    }}
    .tracker-box img.tracker {{ display: none; }}
    footer {{ margin-top: 56px; color: #52525B; font-size: 12px; text-align: center; }}
  </style>
</head>
<body>
  <div class="wrap">
    <div class="hero">
      <svg viewBox="0 0 64 80" fill="none" xmlns="http://www.w3.org/2000/svg">
        <path d="M32 3C32 3 6 34 6 51C6 65.91 17.64 77 32 77C46.36 77 58 65.91 58 51C58 34 32 3 32 3Z" fill="#E8253E"/>
      </svg>
      <div class="wordmark">BLOOD</div>
      <div class="hero-meta"><span>changelog</span><span>|</span><span>&#128266;</span></div>
    </div>

    <p class="lead">
      a <span class="chip">STUPIDLY FAST</span> language for building anything.<br>
      <span class="chip">MEMORY-SAFE</span> with <span class="chip">TYPED EFFECTS</span> and
      <span class="chip">BUILT-IN VERIFICATION</span>.<br>
      no garbage collector. includes a <span class="chip">NATIVE UI</span> library.
    </p>

    <p class="warn">
      <b>early pre-alpha.</b> cryptography and TLS are unaudited. do not use them in production.
    </p>

    <div class="tabs">
      <div class="tab active">AGENT</div>
      <div class="tab">TERMINAL</div>
    </div>

    <div class="card">
      <span class="copy">copy</span>
      <p class="cmd">
        Set up Blood from<br>
        &nbsp;&nbsp;<span class="url">https://github.com/anomalyco/blood</span> and read its skill.
      </p>
    </div>

    <div class="star-row">
      <div class="star-btn">
        <span class="left">&#11088; Star on GitHub</span>
        <span class="count">23,423</span>
      </div>
      <a class="discord" href="#discord">Discord &#8599;</a>
    </div>

    <h2>REALLY FAST</h2>
    <p class="bench">
      <span class="chip">2.37&times;</span> faster than ripgrep at a regex search through a 50 MB log.
    </p>

    <div class="stat-grid">
      <div class="stat"><strong>0 GC</strong><span>Deterministic generational arenas</span></div>
      <div class="stat"><strong>1 WebView</strong><span>Aggressive single-view mobile pool</span></div>
      <div class="stat"><strong>120 Hz</strong><span>Damped harmonic spring motion</span></div>
      <div class="stat"><strong id="blocked-count">0</strong><span>Tracker embeds blocked on load</span></div>
    </div>

    <h2>TYPED EFFECTS</h2>
    <pre class="code"><span class="kw">effect</span> Shield {{
  <span class="kw">op</span> should_block(host: &amp;str) -&gt; bool
}}

<span class="kw">fn</span> reconcile(target: u64) -&gt; i32 {{
  <span class="kw">perform</span> Shield.should_block("doubleclick.net")
}}</pre>

    <h2>WHY GL-browser MOBILE</h2>
    <p class="warn">
      Adaptive floating chrome slides cleanly out of your way while reading, switches effortlessly between dark glass and light frosted pills, and hibernates inactive tabs to stay lean on mobile RAM.
    </p>

    <div class="tracker-box" id="tracker-box">
      Ad/tracker QA probe: <span id="probe-status">firing {len(TRACKER_URLS)} blocked requests...</span>
{tracker_imgs}
    </div>

    <div style="height: 760px; display:flex; align-items:flex-end; justify-content:center; color:#52525B; font-size:13px;">
      End of Blood QA fixture page
    </div>
    <footer>gl-mobile &middot; dark fixture &middot; theme-color #0C0C0C</footer>
  </div>

  <script>
    window.__blocked = 0;
    window.__updateBlocked = function() {{
      var el = document.getElementById('blocked-count');
      var st = document.getElementById('probe-status');
      if (el) el.textContent = String(window.__blocked);
      if (st) st.textContent = window.__blocked + ' / {len(TRACKER_URLS)} tracker requests blocked or unreachable';
    }};
    var urls = {json.dumps(TRACKER_URLS)};
    urls.forEach(function(u) {{
      try {{ fetch(u, {{ mode: 'no-cors' }}).catch(function(){{}}); }} catch (e) {{}}
    }});
  </script>
</body>
</html>
"""


LIGHT_HTML = """<!doctype html>
<html lang="es">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <meta name="theme-color" content="#FFFFFF">
  <title>Interfaz de usuario - Wikipedia, la enciclopedia libre</title>
  <style>
    * { box-sizing: border-box; }
    html, body {
      margin: 0; padding: 0;
      background: #FFFFFF; color: #202122;
      font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, Arial, sans-serif;
    }
    .topbar {
      display: flex; align-items: center; gap: 16px;
      padding: 12px 16px;
      background: #EAECF0;
      border-bottom: 1px solid #DADDE3;
      color: #54595D;
    }
    .topbar .brand {
      font-family: Georgia, 'Linux Libertine', 'Times New Roman', serif;
      font-size: 20px; letter-spacing: 1px; color: #202122;
    }
    .topbar .spacer { flex: 1; }
    .article {
      max-width: 720px; margin: 0 auto;
      padding: 20px 18px 136px;
    }
    h1.title {
      font-family: Georgia, 'Linux Libertine', 'Times New Roman', serif;
      font-weight: 400; font-size: 30px; line-height: 1.2;
      margin: 4px 0 6px; color: #000000;
    }
    .subtitle {
      font-size: 14px; color: #54595D; margin: 0 0 18px; line-height: 1.4;
    }
    .toolbar {
      display: flex; align-items: center; justify-content: space-between;
      padding: 10px 0 12px;
      border-top: 1px solid #EAECF0;
      border-bottom: 1px solid #EAECF0;
      margin-bottom: 18px;
      color: #54595D; font-size: 19px;
    }
    .toolbar .right { display: flex; gap: 22px; }
    .toolbar .bookmark { position: relative; color: #202122; }
    .toolbar .bookmark::after {
      content: ""; width: 10px; height: 10px; border-radius: 50%;
      background: #3366CC; display: block; position: absolute;
      left: 50%; bottom: -9px; transform: translateX(-50%);
    }
    p.prose {
      font-size: 16px; line-height: 1.66; margin: 0 0 18px; color: #202122;
    }
    p.prose a { color: #3366CC; text-decoration: none; }
    figure.diagram {
      margin: 18px 0 22px; padding: 14px 10px;
      background: #FFFFFF;
    }
    figure.diagram figcaption {
      font-size: 13.5px; line-height: 1.5; color: #202122; margin-top: 12px;
    }
    figure.diagram figcaption a { color: #3366CC; text-decoration: none; }
    h2.section {
      font-family: Georgia, 'Linux Libertine', 'Times New Roman', serif;
      font-weight: 400; font-size: 24px; line-height: 1.3;
      margin: 28px 0 12px; padding: 10px 0 6px;
      border-bottom: 1px solid #EAECF0;
      color: #000000;
    }
    h2.section::before {
      content: "⌄  "; color: #54595D; font-family: sans-serif; font-size: 18px;
    }
    ul { padding-left: 20px; line-height: 1.65; color: #202122; }
    li { margin-bottom: 8px; }
    .note-box {
      margin-top: 22px; padding: 14px 16px;
      background: #F8F9FA; border: 1px solid #EAECF0; border-left: 4px solid #3366CC;
      font-size: 14px; line-height: 1.55; color: #404244;
    }
  </style>
</head>
<body>
  <header class="topbar">
    <span>&#9776;</span>
    <span class="brand">WIKIPEDIA</span>
    <span class="spacer"></span>
    <span>&#128269;</span>
  </header>

  <main class="article">
    <h1 class="title">Interfaz de usuario</h1>
    <p class="subtitle">medio con que el usuario puede comunicarse con una máquina</p>

    <div class="toolbar">
      <span>文<sub>A</sub></span>
      <div class="right">
        <span>&#8681;</span>
        <span class="bookmark">&#128278;</span>
        <span>&#9998;</span>
        <span>&#8618;</span>
      </div>
    </div>

    <p class="prose">
      La <b>interfaz de usuario</b>, o <b>IU</b> (del inglés <i>User Interface</i>, <b><i>UI</i></b>), es el medio que permite la comunicación entre un usuario y una máquina, equipo, computadora o dispositivo, y comprende todos los puntos de contacto entre el usuario y el equipo.
    </p>

    <figure class="diagram">
      <svg viewBox="0 0 600 130" width="100%" xmlns="http://www.w3.org/2000/svg" role="img" aria-label="CLI to GUI to NUI">
        <polygon points="10,18 148,18 188,65 148,112 10,112" fill="#DCE4F0"/>
        <circle cx="52" cy="65" r="34" fill="#4C7DBE"/>
        <text x="52" y="72" text-anchor="middle" fill="#FFFFFF" font-family="Arial,sans-serif" font-size="22" font-weight="500">CLI</text>
        <text x="95" y="59" fill="#202122" font-family="Arial,sans-serif" font-size="11.5" font-weight="700">&#8226; Codificada</text>
        <text x="95" y="75" fill="#202122" font-family="Arial,sans-serif" font-size="11.5" font-weight="700">&#8226; Estricta</text>

        <polygon points="198,18 338,18 378,65 338,112 198,112" fill="#DCE4F0"/>
        <circle cx="240" cy="65" r="34" fill="#4C7DBE"/>
        <text x="240" y="72" text-anchor="middle" fill="#FFFFFF" font-family="Arial,sans-serif" font-size="22" font-weight="500">GUI</text>
        <text x="283" y="59" fill="#202122" font-family="Arial,sans-serif" font-size="11.5" font-weight="700">&#8226; Metafórica</text>
        <text x="283" y="75" fill="#202122" font-family="Arial,sans-serif" font-size="11.5" font-weight="700">&#8226; Exploratoria</text>

        <polygon points="388,18 528,18 568,65 528,112 388,112" fill="#DCE4F0"/>
        <circle cx="430" cy="65" r="34" fill="#4C7DBE"/>
        <text x="430" y="72" text-anchor="middle" fill="#FFFFFF" font-family="Arial,sans-serif" font-size="22" font-weight="500">NUI</text>
        <text x="473" y="59" fill="#202122" font-family="Arial,sans-serif" font-size="11.5" font-weight="700">&#8226; Directa</text>
        <text x="473" y="75" fill="#202122" font-family="Arial,sans-serif" font-size="11.5" font-weight="700">&#8226; Intuitiva</text>
      </svg>
      <figcaption>
        Evolución de las interfaces de usuario. CLI (<i>Command line interface</i>): <a href="#cli">Interfaz de línea de comandos</a>. GUI (<i>Graphical user interface</i>): <a href="#gui">Interfaz gráfica de usuario</a>. NUI (<i>Natural user interface</i>): <a href="#nui">Interfaz natural de usuario</a>.
      </figcaption>
    </figure>

    <p class="prose">
      Normalmente suelen ser fáciles de entender y fáciles de accionar, aunque en el ámbito de la informática es preferible referirse a que suelen ser "usables", "amigables e intuitivos" porque es compleja.
    </p>

    <h2 class="section">Definición</h2>
    <p class="prose">
      Una interfaz moderna adapta su cromo visual al contenido del documento, respetando el contraste del texto, los iconos del sistema y las áreas seguras de la pantalla para mantener una lectura despejada y cómoda en dispositivos móviles.
    </p>

    <h2 class="section">Funciones principales</h2>
    <ul>
      <li><b>Puesta en marcha y apagado:</b> control inmediato de la sesión y hibernación agresiva de pestañas en segundo plano.</li>
      <li><b>Manipulación de archivos y directorios:</b> descargas integradas y acceso rápido al historial y marcadores.</li>
      <li><b>Herramientas de desarrollo:</b> inspección clara de zoom, modo lectura, modo escritorio y bloqueo de rastreadores.</li>
      <li><b>Adaptación cromática:</b> barra inferior flotante translúcida que cambia automáticamente entre vidrio oscuro y claro.</li>
    </ul>

    <div class="note-box">
      <b>Nota de QA:</b> Esta página usa <code>meta theme-color="#FFFFFF"</code> y fondo blanco puro para verificar el cambio automático de la barra flotante y los iconos oscuros de la barra de estado.
    </div>

    <div style="height: 820px; display:flex; align-items:flex-end; justify-content:center; color:#72777D; font-size:13px;">
      Fin del artículo de prueba de GL-browser MOBILE
    </div>
  </main>
</body>
</html>
"""


def build_scroll_html() -> str:
    markers = []
    for y in range(0, 3501, 500):
        hue = (y // 500) * 35
        markers.append(
            f'<div class="marker" style="top:{y}px; border-color:hsl({hue},70%,55%);">'
            f'<strong>{y}px</strong><span>Scroll marker y = {y}px</span></div>'
        )
    markers_html = "\n".join(markers)
    return f"""<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <meta name="theme-color" content="#10141C">
  <title>Scroll &amp; Hibernation QA</title>
  <style>
    * {{ box-sizing: border-box; }}
    html, body {{
      margin: 0; padding: 0;
      background: #10141C; color: #F5F5F7;
      font-family: ui-monospace, SFMono-Regular, Menlo, monospace;
    }}
    .hud {{
      position: fixed; top: 44px; right: 14px; z-index: 99;
      background: #1B1B1EE6; border: 1px solid #FFFFFF2A;
      border-radius: 14px; padding: 10px 14px;
      font-size: 13px; line-height: 1.4;
      box-shadow: 0 6px 20px rgba(0,0,0,0.45);
    }}
    .hud strong {{ color: #34C759; font-size: 16px; }}
    .stage {{
      position: relative; height: 3900px; width: 100%;
      background: repeating-linear-gradient(
        to bottom,
        #10141C 0px, #10141C 99px,
        #1C2433 99px, #1C2433 100px
      );
    }}
    .marker {{
      position: absolute; left: 16px; right: 16px;
      border-top: 3px solid #E8253E;
      background: #161B26E0;
      padding: 16px 18px;
      border-radius: 0 0 12px 12px;
      display: flex; justify-content: space-between; align-items: center;
    }}
    .marker strong {{ font-size: 24px; color: #FFFFFF; }}
    .marker span {{ font-size: 12px; color: #94A3B8; }}
  </style>
</head>
<body>
  <div class="hud">
    <div>scrollY: <strong id="sy">0</strong> px</div>
    <div>maxY: <span id="my">0</span> px</div>
    <div id="dir">dir: idle</div>
  </div>
  <div class="stage">
    {markers_html}
  </div>
  <script>
    var lastY = window.scrollY || 0;
    function update() {{
      var y = Math.round(window.scrollY || document.documentElement.scrollTop || 0);
      var maxY = Math.max(0, document.documentElement.scrollHeight - window.innerHeight);
      document.getElementById('sy').textContent = String(y);
      document.getElementById('my').textContent = String(maxY);
      var dir = y > lastY ? 'down' : (y < lastY ? 'up' : 'idle');
      document.getElementById('dir').textContent = 'dir: ' + dir;
      document.title = 'Scroll ' + y + 'px';
      lastY = y;
    }}
    window.addEventListener('scroll', update, {{ passive: true }});
    window.addEventListener('resize', update);
    update();
  </script>
</body>
</html>
"""


FIXED_NAV_HTML = """<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <meta name="theme-color" content="#111115">
  <title>Fixed Bottom Nav QA</title>
  <style>
    * { box-sizing: border-box; }
    html, body {
      margin: 0; padding: 0;
      background: #111115; color: #ECECF2;
      font-family: system-ui, -apple-system, sans-serif;
    }
    main { padding: 24px 18px 96px; }
    .chart {
      height: 1180px; border-radius: 16px; padding: 20px;
      background: linear-gradient(180deg, #17181E 0%, #111216 100%);
      border: 1px solid #FFFFFF14;
      display: flex; flex-direction: column; justify-content: space-between;
    }
    .bottom-nav {
      position: fixed; left: 0; right: 0; bottom: 0;
      height: 58px;
      background: #141418;
      border-top: 1px solid #FFFFFF18;
      display: flex; align-items: center; justify-content: space-around;
      z-index: 999;
    }
    .bottom-nav button {
      background: none; border: none; color: #A1A1AA;
      font-size: 11px; display: flex; flex-direction: column; align-items: center; gap: 3px;
      padding: 6px 10px;
    }
    .bottom-nav button.active { color: #FFFFFF; font-weight: 700; }
    .bottom-nav .dot { width: 18px; height: 18px; border-radius: 5px; border: 2px solid currentColor; }
    #tapped { margin-top: 12px; color: #34C759; font-weight: 600; }
  </style>
</head>
<body>
  <main>
    <div class="chart">
      <div>
        <h1 style="margin:0 0 8px;font-size:22px;">Benchmarks Overview</h1>
        <p style="color:#8E8E98;margin:0;">Verifies a fixed 5-tab bottom bar clears BOTH GL-browser's pill AND Android's gesture handle.</p>
        <div id="tapped">Active tab: Data</div>
      </div>
      <div style="color:#60A5FA;font-size:14px;text-align:right;">Gemini 4 Neon &middot; bottom edge</div>
    </div>
  </main>
  <nav class="bottom-nav" id="bnav">
    <button class="active" onclick="pick('Data', this)"><span class="dot"></span>Data</button>
    <button onclick="pick('Models', this)"><span class="dot"></span>Models</button>
    <button onclick="pick('Benchmarks', this)"><span class="dot"></span>Benchmarks</button>
    <button onclick="pick('Explore', this)"><span class="dot"></span>Explore</button>
    <button onclick="pick('Search', this)"><span class="dot"></span>Search</button>
  </nav>
  <script>
    function pick(name, btn) {
      document.querySelectorAll('#bnav button').forEach(b => b.classList.remove('active'));
      btn.classList.add('active');
      document.getElementById('tapped').textContent = 'Active tab: ' + name;
    }
  </script>
</body>
</html>
"""

STICKY_MODAL_HTML = """<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <meta name="theme-color" content="#0D1117">
  <title>Sticky Modal Footer QA</title>
  <style>
    * { box-sizing: border-box; }
    html, body {
      margin: 0; padding: 0; height: 100%;
      background: #0D1117; color: #E6EDF3;
      font-family: system-ui, -apple-system, sans-serif;
    }
    .modal {
      height: 100%; display: flex; flex-direction: column;
      background: #0D1117;
    }
    .hdr {
      padding: 16px 18px; border-bottom: 1px solid #30363D;
      font-weight: 700; font-size: 16px;
    }
    .body {
      flex: 1; overflow-y: auto; padding: 18px;
    }
    .field {
      width: 100%; padding: 10px 12px; border-radius: 8px;
      border: 1px solid #30363D; background: #161B22; color: #E6EDF3;
      margin-bottom: 16px; font-size: 15px;
    }
    .ftr {
      position: sticky; bottom: 0;
      display: flex; align-items: center; justify-content: flex-end; gap: 10px;
      padding: 12px 16px;
      background: #161B22; border-top: 1px solid #30363D;
    }
    .chk { margin-right: auto; font-size: 14px; color: #8B949E; display: flex; align-items: center; gap: 6px; }
    .btn {
      padding: 8px 16px; border-radius: 8px; font-size: 14px; font-weight: 600;
      border: 1px solid #30363D; background: #21262D; color: #E6EDF3;
    }
    .btn-primary { background: #238636; border-color: #2EA043; color: #FFFFFF; }
    #status { color: #3FB950; font-weight: 600; margin-top: 12px; }
  </style>
</head>
<body>
  <div class="modal" role="dialog" aria-modal="true">
    <div class="hdr">Create new issue</div>
    <div class="body">
      <input class="field" placeholder="Add a title" />
      <textarea class="field" rows="6" placeholder="Add your description..."></textarea>
      <p style="color:#8B949E;font-size:14px;">GitHub-style modal footer MUST remain 100% uncovered and tappable above GL-browser's floating bar.</p>
      <div id="status">Status: waiting</div>
    </div>
    <div class="ftr">
      <label class="chk"><input type="checkbox" id="more"> Create more</label>
      <button class="btn" onclick="document.getElementById('status').textContent='Status: CANCELLED'">Cancel</button>
      <button class="btn btn-primary" onclick="document.getElementById('status').textContent='Status: CREATED'">Create</button>
    </div>
  </div>
</body>
</html>
"""

SCROLL_FOOTER_HTML = """<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <title>Split Edge RGB &amp; Footer QA</title>
  <style>
    * { box-sizing: border-box; }
    html, body {
      margin: 0; padding: 0;
      background: #FFFFFF; color: #18181B;
      font-family: system-ui, -apple-system, sans-serif;
    }
    header { padding: 28px 20px; background: #FFFFFF; border-bottom: 1px solid #E4E4E7; }
    main { padding: 24px 20px; min-height: 1500px; display: flex; flex-direction: column; justify-content: space-between; }
    footer {
      background: #18181B; color: #FFFFFF; padding: 22px 20px;
      display: flex; align-items: center; justify-content: space-between;
    }
    .cta { background: #E8253E; color: #FFFFFF; border: none; border-radius: 10px; padding: 10px 18px; font-weight: 700; }
  </style>
</head>
<body>
  <header><h1 style="margin:0;font-size:24px;">Light Top Header</h1></header>
  <main>
    <p style="color:#52525B;line-height:1.6;">Scroll down to verify the dark bottom footer button is never covered, and the top status bar stays white while the bottom nav bar turns dark when scrolled to the footer.</p>
    <p style="color:#71717A;">Mid-page marker...</p>
  </main>
  <footer>
    <span>Final Footer Action</span>
    <button class="cta" onclick="this.textContent='CLICKED'">Finish</button>
  </footer>
</body>
</html>
"""


class QaHandler(BaseHTTPRequestHandler):
    def log_message(self, fmt: str, *args) -> None:
        print(f"[test_server] {self.address_string()} - {fmt % args}", flush=True)

    def _send(self, code: int, body: bytes, content_type: str, extra_headers: dict[str, str] | None = None) -> None:
        self.send_response(code)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        if extra_headers:
            for k, v in extra_headers.items():
                self.send_header(k, v)
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self) -> None:
        parsed = urlparse(self.path)
        path = parsed.path

        if path == "/" or path == "/index.html":
            self._send(200, INDEX_HTML.encode("utf-8"), "text/html; charset=utf-8")
        elif path == "/dark":
            self._send(200, build_dark_html().encode("utf-8"), "text/html; charset=utf-8")
        elif path == "/light":
            self._send(200, LIGHT_HTML.encode("utf-8"), "text/html; charset=utf-8")
        elif path == "/scroll":
            self._send(200, build_scroll_html().encode("utf-8"), "text/html; charset=utf-8")
        elif path == "/fixed-nav":
            self._send(200, FIXED_NAV_HTML.encode("utf-8"), "text/html; charset=utf-8")
        elif path == "/sticky-modal":
            self._send(200, STICKY_MODAL_HTML.encode("utf-8"), "text/html; charset=utf-8")
        elif path == "/scroll-footer":
            self._send(200, SCROLL_FOOTER_HTML.encode("utf-8"), "text/html; charset=utf-8")
        elif path == "/download":
            payload = (
                "GL-browser MOBILE QA download fixture\n"
                "File: gl-test.txt\n"
                "Status: OK\n"
            ).encode("utf-8")
            self._send(
                200,
                payload,
                "text/plain; charset=utf-8",
                {"Content-Disposition": 'attachment; filename="gl-test.txt"'},
            )
        elif path == "/health":
            data = json.dumps({"ok": True, "trackers": len(TRACKER_URLS)}).encode("utf-8")
            self._send(200, data, "application/json; charset=utf-8")
        elif path == "/favicon.ico":
            self.send_response(204)
            self.end_headers()
        else:
            self._send(404, b"Not found\n", "text/plain; charset=utf-8")


def main() -> None:
    parser = argparse.ArgumentParser(description="GL-browser MOBILE QA HTTP test server")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=18080)
    args = parser.parse_args()

    server = ThreadingHTTPServer((args.host, args.port), QaHandler)
    print(f"[test_server] listening on http://{args.host}:{args.port}", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("[test_server] shutting down", flush=True)
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
