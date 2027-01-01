// Local checks for injected scripts. Run with node media_test.js.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const youtube = fs.readFileSync(path.join(__dirname, '../shared/youtube.js'), 'utf8');
const light = fs.readFileSync(path.join(__dirname, 'youtube_light.js'), 'utf8');
const links = fs.readFileSync(path.join(__dirname, 'webview.hpp'), 'utf8')
    .split('auto linkScript = LR"JS(')[1].split(')JS"')[0];

function page(url) {
    const handlers = {};
    class Video {
        paused = false;
        autoplay = true;
        preview = false;
        pause() { this.paused = true; }
        closest() { return this.preview; }
        matches() { return true; }
    }
    const video = new Video();
    const context = {
        HTMLVideoElement: Video, HTMLAnchorElement: URL, URLSearchParams, performance,
        location: new URL(url),
        document: {querySelectorAll: () => [video], querySelector: () => null},
        addEventListener(name, fn) { (handlers[name] ??= []).push(fn); },
        removeEventListener(name, fn) { handlers[name] = handlers[name].filter(f => f !== fn); },
        open(target) { context.opened = target; },
    };
    context.top = context.window = context;
    function fire(name, params = {}) {
        for (const fn of handlers[name] ?? [])
            fn({target: video, composedPath: () => [video], ...params});
    }
    vm.runInNewContext(youtube, context);
    vm.runInNewContext(links, context);
    function link(target, shiftKey = false) {
        const a = Object.assign(new URL(target), {
            hasAttribute: name => name === 'href', getAttribute: () => null,
            closest: () => null, relList: {contains: () => false},
        });
        context.opened = null;
        fire('click', {composedPath: () => [a], isTrusted:true, button:0, shiftKey,
            preventDefault() {}, stopImmediatePropagation() {}});
        return context.opened;
    }
    return {video, fire, link, context};
}

const external = 'https://other.example/path';
for (const host of ['www.google.es', 'www.google.com', 'google.co.uk', 'www.youtube.com', 'm.youtube.com']) {
    const p = page('https://' + host + '/');
    assert.equal(p.link(external), null);
    assert.equal(p.link(external, true), external);
}
const ordinary = page('https://one.example/');
assert.equal(ordinary.video.paused, false);
assert.equal(ordinary.link('https://one.example/path'), null);
assert.equal(ordinary.link(external), external);

const {video, fire, context} = page('https://www.youtube.com/watch?v=one');
assert.ok(video.paused && !video.autoplay);
function play() {
    video.paused = false;
    fire('play');
    return !video.paused;
}
assert.ok(!play());
fire('pointerdown', {isTrusted:true});
assert.ok(play());
fire('yt-navigate-start');
context.location.search = '?v=two';
assert.ok(!play());
fire('keydown', {isTrusted:true, key:'k'});
assert.ok(play());
fire('ended');
assert.ok(!play());
context.__glResumeVideo(video);
assert.ok(play());
video.preview = true;
assert.ok(!play());
console.log('ok  YouTube autoplay, manual play, previews, navigation, handoff and Glance');

// YouTube reuses the same watch document when selecting another playlist entry.
function enable(p) {
    vm.runInNewContext(light, p.context)('Show', 'Hide');
}
enable(ordinary);
assert.equal(ordinary.context.__glStopYouTubeLight, undefined);
const watch = page('https://www.youtube.com/');
const doc = watch.context.document;
const below = {before(b) { this.previousElementSibling = b; }};
let hidden = false;
doc.documentElement = {
    toggleAttribute(_, on) { hidden = on; },
    removeAttribute() { hidden = false; },
};
doc.adoptedStyleSheets = [];
doc.createElement = () => ({
    setAttribute(k, v) { this[k] = v; },
    getAttribute(k) { return this[k]; },
    remove() { below.previousElementSibling = null; },
});
doc.querySelector = s => s.endsWith('#below') ? below : null;
watch.context.CSSStyleSheet = class { replaceSync() {} };
watch.context.ResizeObserver = class { disconnect() {} };
enable(watch);
assert.ok(!hidden && !below.previousElementSibling);
function navigate(path) {
    watch.context.location = new URL(path, 'https://www.youtube.com');
    watch.fire('yt-navigate-finish');
}
navigate('/watch?v=one&list=test');
const toggle = below.previousElementSibling;
assert.ok(hidden && toggle.textContent === 'Show');
toggle.onclick();
watch.fire('yt-page-data-updated');
enable(watch);
assert.equal(doc.adoptedStyleSheets.length, 1);
assert.ok(!hidden && toggle.textContent === 'Hide');
navigate('/watch?v=two&list=test');
assert.ok(hidden && toggle['aria-expanded'] === 'false');
navigate('/results?search_query=test');
assert.ok(!hidden && !below.previousElementSibling);
navigate('/watch?v=three');
watch.context.__glStopYouTubeLight();
watch.fire('yt-navigate-finish');
assert.ok(!hidden && !below.previousElementSibling && !doc.adoptedStyleSheets.length);
console.log('ok  YouTube light mode, per-video reveal and cleanup');

{
    const ads = fs.readFileSync(path.join(__dirname, 'youtube_ads.js'), 'utf8');
    const media = {muted: false, playbackRate: 1.5};
    let showing = false, skip, tick, clicks = 0;
    const player = {querySelector: selector => selector.startsWith('video') ? media : skip};
    let onChange;
    const listeners = new Map();
    const doc = {adoptedStyleSheets: [], querySelector: () => showing ? player : null,
        getElementById: () => player,
        addEventListener: (key, fn) => listeners.set(key, fn),
        removeEventListener: key => listeners.delete(key)};
    const win = {};
    const sandbox = {window: win, top: win, URLSearchParams, location: new URL('https://www.youtube.com/'),
        MutationObserver: class {
            constructor(fn) { this.fn = fn; }
            observe() { onChange = this.fn; }
            disconnect() { onChange = null; }
        },
        document: doc, CSSStyleSheet: class { replaceSync() {} },
        setInterval(fn) { tick = fn; return 1; }, clearInterval() { tick = null; }};
    vm.runInNewContext(ads, sandbox);
    vm.runInNewContext(ads, sandbox);
    assert.equal(doc.adoptedStyleSheets.length, 1);
    assert.equal(media.playbackRate, 1.5);
    showing = true;
    onChange();
    assert.equal(media.playbackRate, 16);
    assert.equal(media.muted, true);
    media.playbackRate = 1;
    media.muted = false;
    listeners.get("playing")();
    assert.deepEqual(media, {muted: true, playbackRate: 16});
    skip = {getClientRects: () => [1], click() { clicks++; }};
    tick();
    assert.equal(clicks, 1);
    showing = false;
    tick();
    assert.deepEqual(media, {muted: false, playbackRate: 1.5});
    showing = true;
    skip = null;
    tick();
    sandbox.location.search = '?v=main';
    win.ytInitialPlayerResponse = {videoDetails: {videoId: 'main', lengthSeconds: '240'}};
    Object.assign(media, {readyState: 4, duration: 240.2, currentTime: 3,
        seekable: {length: 1, end: () => media.duration}});
    tick();
    assert.equal(media.currentTime, 3);
    media.duration = 20;
    sandbox.location.search = '?v=other';
    tick();
    assert.equal(media.currentTime, 3);
    sandbox.location.search = '?v=main';
    tick();
    assert.equal(media.currentTime, 19.9);
    win.__glStopYouTubeAds();
    assert.equal(media.muted, false);
    assert.equal(media.playbackRate, 1.5);
    assert.equal(doc.adoptedStyleSheets.length, 0);
    assert.equal(tick, null);
    assert.equal(onChange, null);
    assert.equal(listeners.size, 0);
    console.log('ok  YouTube ads, skip, playback restoration and cleanup');
}

{
    const code = fs.readFileSync(path.join(__dirname, 'twitch_ads.js'), 'utf8');
    const win = {};
    let changed, tick, ad = false;
    const element = () => ({
        setAttribute(name) { this[name] = true; },
        removeAttribute(name) { delete this[name]; }
    });
    let video = {...element(), muted: false};
    const player = {...element(), querySelector: () => video,
        querySelectorAll: () => [{getClientRects: () => ad ? [1] : []}]};
    const doc = {adoptedStyleSheets: [], querySelector: () => player};
    const sandbox = {window: win, top: win, location: new URL('https://example.org'),
        document: doc, CSSStyleSheet: class { replaceSync() {} },
        MutationObserver: class {
            constructor(fn) { this.fn = fn; }
            observe() { changed = this.fn; }
            disconnect() { changed = null; }
        },
        setInterval(fn) { tick = fn; return 1; }, clearInterval() { tick = null; }};
    vm.runInNewContext(code, sandbox);
    assert.equal(doc.adoptedStyleSheets.length, 0);
    sandbox.location = new URL('https://www.twitch.tv/channel');
    vm.runInNewContext(code, sandbox);
    vm.runInNewContext(code, sandbox);
    assert.equal(doc.adoptedStyleSheets.length, 1);
    assert.equal(video.muted, false);
    ad = true;
    changed();
    assert.ok(video.muted && video['data-gl-muted-ad']);
    const first = video;
    video = {...element(), muted: true};
    tick();
    assert.equal(first.muted, false);
    ad = false;
    changed();
    assert.ok(video.muted && !player['data-gl-ad-break']);
    video.muted = false;
    ad = true;
    changed();
    win.__glStopTwitchAds();
    assert.ok(!video.muted && !tick && !changed && !doc.adoptedStyleSheets.length);
    console.log('ok  Twitch domain isolation, ad breaks, video replacement and cleanup');
}
