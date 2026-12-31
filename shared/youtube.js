// One explicit play per video, including YouTube's same-document navigation.
// Embedded players are left to GL's click-to-play control.
(() => {
    if (window !== top || !/(^|\.)youtube\.com$/i.test(location.hostname) || window.__glResumeVideo) return;
    const key = () => location.pathname + ':' + (new URLSearchParams(location.search).get('v') || '');
    let allowed = '', gesture = 0;
    const permit = () => { allowed = key(); gesture = 0; };
    const reset = () => { allowed = ''; gesture = 0; };
    window.__glResumeVideo = permit;
    const isPlayer = e => e.composedPath().some(n => n.matches?.(
        'video,.ytp-play-button,.ytp-large-play-button,.html5-video-container,.player-control-play-pause-icon,.ytwPlayerControlsMiddleControlsPlayPauseButton'));
    for (const type of ['pointerdown', 'click', 'keydown']) {
        addEventListener(type, e => {
            if (!e.isTrusted || e.target.closest?.('input,textarea,[contenteditable=true]')) return;
            if (type === 'keydown' ? [' ', 'k', 'K', 'MediaPlayPause', 'MediaPlay'].includes(e.key) : isPlayer(e)) {
                gesture = performance.now() + 1500;
            }
        }, true);
    }
    const guard = v => {
        if (!(v instanceof HTMLVideoElement)) return;
        if (gesture > performance.now()) permit();
        if (allowed !== key() || v.closest('ytd-video-preview,ytd-moving-thumbnail-renderer')) {
            v.autoplay = false;
            if (!v.paused) v.pause();
        }
    };
    for (const type of ['play', 'playing', 'loadedmetadata'])
        addEventListener(type, e => guard(e.target), true);
    addEventListener('ended', e => { if (e.target instanceof HTMLVideoElement) reset(); }, true);
    addEventListener('yt-navigate-start', reset, true);
    const check = () => {
        document.querySelectorAll('video').forEach(guard);
        document.querySelector('.ytp-autonav-toggle-button[aria-checked="true"]')?.click();
    };
    for (const type of ['yt-navigate-finish', 'yt-player-updated', 'DOMContentLoaded'])
        addEventListener(type, check, true);
    check();
})();
