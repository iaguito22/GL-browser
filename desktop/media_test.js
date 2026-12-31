// Local checks for both injected scripts. Run with node media_test.js.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const youtube = fs.readFileSync(path.join(__dirname, '../shared/youtube.js'), 'utf8');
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
