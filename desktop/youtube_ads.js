(() => {
    if (window !== top || !/^(?:www\.|m\.)?youtube\.com$/.test(location.hostname) || window.__glStopYouTubeAds) return;
    const sheet = new CSSStyleSheet();
    sheet.replaceSync(`
        ytd-ad-slot-renderer, ytd-promoted-sparkles-web-renderer, ytd-display-ad-renderer,
        ytd-in-feed-ad-layout-renderer, ytd-rich-item-renderer:has(ytd-ad-slot-renderer),
        ytm-promoted-sparkles-web-renderer, ytm-ad-slot-renderer, #masthead-ad,
        ytd-companion-slot-renderer, ytd-action-companion-ad-renderer,
        ytd-engagement-panel-section-list-renderer[target-id="engagement-panel-ads"],
        #player-ads, .ytp-ad-overlay-container { display: none !important }
        /* Keep the player laid out so its skip button remains actionable. */
        #movie_player.ad-showing { opacity: 0 !important; pointer-events: none !important }
    `);
    document.adoptedStyleSheets = [...document.adoptedStyleSheets, sheet];
    let active, rate, muted;
    function restore() {
        if (!active) return;
        if (active.playbackRate === 16) active.playbackRate = rate;
        if (active.muted) active.muted = muted;
        active = null;
    }
    let observed;
    const observer = new MutationObserver(check);
    function check() {
        const root = document.getElementById('movie_player');
        if (root !== observed) {
            observer.disconnect();
            observed = root;
            if (root) observer.observe(root, {attributes: true, attributeFilter: ['class']});
        }
        const player = document.querySelector('#movie_player.ad-showing');
        const video = player?.querySelector('video.html5-main-video');
        if (video !== active) restore();
        if (!player) return;
        if (!video) return;
        if (!active) {
            active = video;
            rate = video.playbackRate;
            muted = video.muted;
        }
        // Consecutive ads can reset the same video element without leaving ad-showing.
        if (!video.muted) video.muted = true;
        if (video.playbackRate !== 16) video.playbackRate = 16;
        // Never seek when the main video's identity or duration is uncertain.
        const details = window.ytInitialPlayerResponse?.videoDetails;
        if (details && details.videoId === new URLSearchParams(location.search).get('v') &&
            !details.isLiveContent && Number(details.lengthSeconds) > 0 &&
            video.readyState >= 2 && Number.isFinite(video.duration) &&
            Math.abs(video.duration - Number(details.lengthSeconds)) > 2 &&
            !video.seeking && video.duration - video.currentTime > 0.5 &&
            video.seekable.length && video.seekable.end(video.seekable.length - 1) >= video.duration - 0.1) {
            video.currentTime = video.duration - 0.1;
        }
        const skip = player.querySelector('.ytp-skip-ad-button, .ytp-ad-skip-button, .ytp-ad-skip-button-modern');
        if (skip && !skip.disabled && skip.getClientRects().length) {
            skip.click();
            return;
        }
    }
    const events = ['play', 'playing', 'loadedmetadata', 'yt-navigate-finish'];
    for (const event of events) document.addEventListener(event, check, true);
    const timer = setInterval(check, 250);
    window.__glStopYouTubeAds = () => {
        clearInterval(timer);
        observer.disconnect();
        for (const event of events) document.removeEventListener(event, check, true);
        restore();
        document.adoptedStyleSheets = document.adoptedStyleSheets.filter(s => s !== sheet);
        delete window.__glStopYouTubeAds;
    };
    check();
})();
