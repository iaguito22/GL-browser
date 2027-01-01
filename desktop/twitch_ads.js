(() => {
    if (window !== top || !/^(?:www\.)?twitch\.tv$/.test(location.hostname) || window.__glStopTwitchAds) return;
    const sheet = new CSSStyleSheet();
    sheet.replaceSync(`
        .stream-display-ad, .stream-display-ad__wrapper, .tw-tower-ad,
        [data-a-target="stream-display-ad"], [data-test-selector="stream-display-ad"],
        [data-a-target="ad-banner"] { display: none !important }
        [data-gl-ad-break] .video-player__ad-overlay,
        [data-gl-ad-break] [data-a-target="video-ad-overlay"],
        [data-gl-ad-break] [data-test-selector="video-ad-overlay"],
        video[data-gl-muted-ad] { visibility: hidden !important }
        [data-gl-ad-break]::after {
            content: "${document.documentElement?.lang?.startsWith('es') ? 'Pausa publicitaria' : 'Ad break'}";
            position: absolute; inset: 0; display: grid; place-items: center;
            color: #ddd; background: #101015; pointer-events: none; z-index: 1;
        }
    `);
    document.adoptedStyleSheets = [...document.adoptedStyleSheets, sheet];
    const markers = ['video-ad-label', 'video-ad-countdown', 'video-ad-overlay', 'ad-countdown']
        .flatMap(key => ['data-a-target', 'data-test-selector'].map(attr => '[' + attr + '="' + key + '"]'))
        .join(',');
    let root, active, muted;
    function restore() {
        if (!active) return;
        active.removeAttribute('data-gl-muted-ad');
        root.removeAttribute('data-gl-ad-break');
        active.muted = muted;
        active = null;
    }
    function check() {
        const player = document.querySelector('.video-player');
        if (root !== player) {
            restore();
            observer.disconnect();
            root = player;
            if (root) observer.observe(root, {childList: true, subtree: true});
        }
        if (!root) return;
        const ad = Array.from(root.querySelectorAll(markers)).some(el => el.getClientRects().length);
        const video = ad && root.querySelector('video');
        if (active && active !== video) restore();
        if (!video) return;
        if (!active) {
            active = video;
            muted = video.muted;
            video.setAttribute('data-gl-muted-ad', '');
            root.setAttribute('data-gl-ad-break', '');
        }
        if (!video.muted) video.muted = true;
    }
    const observer = new MutationObserver(check);
    const timer = setInterval(check, 500);
    window.__glStopTwitchAds = () => {
        clearInterval(timer);
        observer.disconnect();
        restore();
        document.adoptedStyleSheets = document.adoptedStyleSheets.filter(s => s !== sheet);
        delete window.__glStopTwitchAds;
    };
    check();
})();
