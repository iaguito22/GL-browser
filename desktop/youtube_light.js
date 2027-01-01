// Called by the Windows host for the top-level YouTube document, including SPA entry pages.
((showLabel, hideLabel) => {
    if (window !== top || !/^(www\.)?youtube\.com$/.test(location.hostname) || window.__glStopYouTubeLight) return;

    const button = document.createElement('button');
    button.id = 'gl-youtube-light';
    button.type = 'button';
    const sheet = new CSSStyleSheet();
    sheet.replaceSync(`
        #gl-youtube-light {
            position: relative; display: block; max-width: 100%; margin-top: 12px; padding: 9px 16px;
            border: 0; border-radius: 20px; cursor: pointer; font: 500 14px/20px Roboto, sans-serif;
            color: #0656ab; background: #e5f1ff;
        }
        html[dark] #gl-youtube-light { color: #9dcaff; background: #21354b }
        #gl-youtube-light:hover { filter: brightness(1.1) }
        html[data-gl-yt-light] ytd-watch-flexy :is(#comments, #related) { display: none !important }
        /* Collapse only an empty column. Leave it measurable so a new panel can bring it back. */
        html[data-gl-yt-light] ytd-watch-flexy #secondary:has(> [data-gl-empty]) {
            position: absolute !important; height: 0 !important; overflow: hidden;
        }
    `);
    document.adoptedStyleSheets.push(sheet);
    let column;
    const observer = new ResizeObserver(entries => {
        for (const {target, contentRect} of entries)
            target.toggleAttribute('data-gl-empty', contentRect.height === 0);
    });
    function expand(open) {
        document.documentElement.toggleAttribute('data-gl-yt-light', !open);
        button.textContent = open ? hideLabel : showLabel;
        button.setAttribute('aria-expanded', String(open));
    }
    button.onclick = () => expand(button.getAttribute('aria-expanded') !== 'true');

    let current;
    function update() {
        if (!document.documentElement) return;
        const video = location.pathname === '/watch' && new URLSearchParams(location.search).get('v');
        const next = video && document.querySelector('ytd-watch-flexy #secondary-inner');
        if (column !== next) {
            observer.disconnect();
            if (column) column.removeAttribute('data-gl-empty');
            column = next;
            if (column) observer.observe(column);
        }
        if (video !== current) {
            current = video;
            expand(!video);
        }
        if (!video) {
            button.remove();
            return;
        }
        // Keep the playlist, chat and player controls in their original positions.
        const below = document.querySelector('ytd-watch-flexy #below');
        if (below && below.previousElementSibling !== button) below.before(button);
    }
    const events = ['DOMContentLoaded', 'yt-navigate-finish', 'yt-page-data-updated', 'pageshow'];
    for (const event of events) addEventListener(event, update, true);
    window.__glStopYouTubeLight = () => {
        for (const event of events) removeEventListener(event, update, true);
        observer.disconnect();
        if (column) column.removeAttribute('data-gl-empty');
        document.documentElement?.removeAttribute('data-gl-yt-light');
        document.adoptedStyleSheets = document.adoptedStyleSheets.filter(s => s !== sheet);
        button.remove();
        delete window.__glStopYouTubeLight;
    };
    update();
})
