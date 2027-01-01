// Floating video (Alt+V or the button over a video), ported from Bruma.
// The <video> never leaves its document, so sound, position and the site's own state carry on:
// it goes to the top layer, and this script draws the controls over it. While its tab shows it
// sits in a corner of the page ("dock"); on any other tab the host puts this same page in a
// small window and the video fills it ("fill").
(() => {
    if (window !== top || window.__glFloat) return;
    const WIDTHS = [340, 440, 600], MARGIN = 18, RADIUS = 18;
    let text = null, video = null, panel = null, ui = null, note = null, sheet = null, sheetRoot = null;
    let mode = 'dock', corner = 'br', size = 0, dpi = 1, customW = 0, lastAspect = 0, scroll = null, offered = null, button = null, held = null;
    const videos = document.getElementsByTagName('video');
    const post = (...parts) => window.chrome?.webview?.postMessage(['glfloat', ...parts].join('|'));
    const SVG = 'http://www.w3.org/2000/svg';

    const make = (tag, css, parent) => {
        const e = document.createElement(tag);
        if (css) e.style.cssText = css;
        parent?.appendChild(e);
        return e;
    };
    const icon = (side, paths, parent) => {
        const s = document.createElementNS(SVG, 'svg');
        for (const [k, v] of Object.entries({ viewBox: '0 0 24 24', width: side, height: side, fill: 'none',
            stroke: 'currentColor', 'stroke-width': 1.8, 'stroke-linecap': 'round', 'stroke-linejoin': 'round' }))
            s.setAttribute(k, v);
        for (const [d, solid] of paths) {
            const p = document.createElementNS(SVG, 'path');
            p.setAttribute('d', d);
            if (solid) { p.setAttribute('fill', 'currentColor'); p.setAttribute('stroke', 'none'); }
            s.appendChild(p);
        }
        parent?.appendChild(s);
        return s;
    };
    const PIP = [['M6.5 5h11A3.5 3.5 0 0 1 21 8.5v7a3.5 3.5 0 0 1-3.5 3.5h-11A3.5 3.5 0 0 1 3 15.5v-7A3.5 3.5 0 0 1 6.5 5z'],
        ['M13 11.5h4.5a1 1 0 0 1 1 1V15a1 1 0 0 1-1 1H13a1 1 0 0 1-1-1v-2.500a1 1 0 0 1 1-1z', true]];
    const clock = s => {
        s = Math.max(0, Math.floor(s || 0));
        const two = n => String(n).padStart(2, '0');
        return s >= 3600 ? `${Math.floor(s / 3600)}:${two(Math.floor(s / 60) % 60)}:${two(s % 60)}`
            : `${Math.floor(s / 60)}:${two(s % 60)}`;
    };
    // Acts only on real input, and keeps it away from the page underneath.
    const press = (target, action) => {
        for (const type of ['pointerdown', 'mousedown', 'mouseup', 'dblclick', 'click']) {
            target.addEventListener(type, e => {
                e.preventDefault();
                e.stopPropagation();
                if (type === 'click' && e.isTrusted) action(e);
            });
        }
    };

    const usable = v => v.isConnected && (v.currentSrc || v.src || v.readyState > 0);
    const area = v => { const r = v.getBoundingClientRect(); return r.width * r.height; };
    // The video that is playing, else the largest one that shows.
    const pick = () => {
        const list = Array.from(videos).filter(usable);
        const playing = list.filter(v => !v.paused);
        return (playing.length ? playing : list.filter(v => area(v) > 0)).sort((a, b) => area(b) - area(a))[0];
    };

    // Page CSS and the site's scripts keep writing the video's style; author !important rules win over both.
    const videoRule = box => {
        if (!sheet) sheet = new CSSStyleSheet();
        const geom = mode === 'fill'
            ? 'left:0!important;top:0!important;width:100vw!important;height:100vh!important;'
            : `left:${box.x}px!important;top:${box.y}px!important;width:${box.w}px!important;height:${box.h}px!important;`;
        sheet.replaceSync(`video[data-gl-float]{position:fixed!important;inset:auto!important;${geom}
            min-width:0!important;min-height:0!important;max-width:none!important;max-height:none!important;
            margin:0!important;padding:0!important;border:0!important;transform:none!important;translate:none!important;
            scale:none!important;filter:none!important;clip:auto!important;clip-path:none!important;
            mask:none!important;-webkit-mask:none!important;display:block!important;visibility:visible!important;
            opacity:1!important;z-index:2147483646!important;object-fit:contain!important;background:#000!important;
            overflow:hidden!important;pointer-events:none!important;border-radius:${box.r}px!important;transition:${box.t}!important}
            html[data-gl-float-fill]{overflow:hidden!important;background:#000!important}
            html[data-gl-float-fill] body{visibility:hidden!important;overflow:hidden!important;background:#000!important}
            html[data-gl-float-fill] video[data-gl-float],
            html[data-gl-float-fill] [data-gl-float-panel]{visibility:visible!important}`);
    };
    const ensureTop = () => {
        try {
            if (video && video.getAttribute('popover') !== 'manual') video.setAttribute('popover', 'manual');
            if (video && !video.matches(':popover-open')) video.showPopover();
            if (panel && !panel.matches(':popover-open')) panel.showPopover();
        } catch (_) {}
    };

    const ratio = () => (video && video.videoWidth > 0 && video.videoHeight > 0)
        ? Math.max(0.4, Math.min(3.0, video.videoWidth / video.videoHeight)) : (16 / 9);
    // Size and place of the panel in this page, in its own CSS pixels.
    const boxFor = () => {
        if (mode === 'fill') return { x: 0, y: 0, w: innerWidth, h: innerHeight, k: dpi / devicePixelRatio, r: 0 };
        const k = dpi / devicePixelRatio;
        const ar = ratio();
        const maxW = Math.max(160, Math.min(innerWidth / k - 2 * MARGIN, (innerHeight / k - 2 * MARGIN) * ar));
        const want = customW > 0 ? customW : WIDTHS[size];
        const w = Math.max(160, Math.min(want, maxW)) * k;
        const h = w / ar, m = MARGIN * k;
        return { x: corner[1] === 'l' ? m : document.documentElement.clientWidth - m - w,
            y: corner[0] === 't' ? m : innerHeight - m - h, w, h, k, r: RADIUS * k };
    };

    function place(animate) {
        if (!video) return;
        ensureTop();
        const b = boxFor();
        b.t = animate ? 'left .24s cubic-bezier(.33,1,.68,1),top .24s cubic-bezier(.33,1,.68,1),width .24s cubic-bezier(.33,1,.68,1),height .24s cubic-bezier(.33,1,.68,1)' : 'none';
        videoRule(b);
        const s = panel.style;
        const set = (n, v) => s.setProperty(n, v, 'important');
        set('transition', b.t);
        set('left', b.x + 'px');
        set('top', b.y + 'px');
        set('width', b.w + 'px');
        set('height', b.h + 'px');
        set('border-radius', b.r + 'px');
        set('box-shadow', mode === 'fill' ? 'none' : '0 16px 44px rgba(0,0,0,.5),inset 0 0 0 .5px rgba(255,255,255,.2)');
        ui.root.style.zoom = b.k;
        ui.root.style.width = b.w / b.k + 'px';
        ui.root.style.height = b.h / b.k + 'px';
        const small = b.w / b.k < 300;
        ui.middle.style.zoom = small ? .8 : 1;
        ui.title.style.display = b.w / b.k < 240 ? 'none' : 'block';
    }

    function buildPanel() {
        const host = make('div');
        host.setAttribute('data-gl-float-panel', '');
        host.popover = 'manual';
        host.style.cssText = 'all:initial;position:fixed!important;inset:auto!important;margin:0!important;padding:0!important;'
            + 'border:0!important;background:transparent!important;overflow:hidden!important;display:block!important;z-index:2147483647!important';
        const shadow = host.attachShadow({ mode: 'closed' });
        const css = new CSSStyleSheet();
        css.replaceSync(`
            .root{position:relative;overflow:hidden;cursor:grab;color:#fff;font:12px "Segoe UI",system-ui,sans-serif;user-select:none}
            .root.held{cursor:grabbing}
            .shade{position:absolute;inset:0;background:rgba(0,0,0,.32);opacity:0;transition:opacity .18s}
            .root.show .shade{opacity:1}
            .shade button{all:unset;position:absolute;display:grid;place-items:center;cursor:pointer;border-radius:50%;
                background:rgba(0,0,0,.4);transition:background .12s,scale .08s}
            .shade button:hover{background:rgba(0,0,0,.64)}
            .shade button:active{scale:.9}
            .shade button:focus-visible{outline:2px solid #fff}
            .shade button.corner{width:30px;height:30px;top:10px}
            .title{position:absolute;left:52px;right:52px;top:17px;text-align:center;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
            .middle{position:absolute;inset:0;display:flex;align-items:center;justify-content:center;gap:16px;pointer-events:none}
            .shade .middle button{position:relative;pointer-events:auto;width:38px;height:38px}
            .shade .middle button.play{width:54px;height:54px;background:rgba(255,255,255,.22)}
            .shade .middle button.play:hover{background:rgba(255,255,255,.34)}
            .ten{position:absolute;font-size:8.5px;margin-top:2px}
            .seek{position:absolute;left:14px;right:14px;bottom:5px;height:23px;cursor:pointer}
            .track{position:absolute;left:0;right:0;top:10px;height:5px;border-radius:3px;background:rgba(255,255,255,.28);overflow:hidden}
            .done{height:100%;width:0;background:rgba(255,255,255,.96)}
            .time{position:absolute;left:14px;bottom:24px;font:11px Consolas,monospace;display:none}
            .seek:hover ~ .time,.root.scrub .time{display:block}
            .rz{position:absolute;z-index:20;touch-action:none}
            .rz.n{left:10px;right:10px;top:0;height:6px;cursor:ns-resize}
            .rz.s{left:10px;right:10px;bottom:0;height:6px;cursor:ns-resize}
            .rz.w{top:10px;bottom:10px;left:0;width:6px;cursor:ew-resize}
            .rz.e{top:10px;bottom:10px;right:0;width:6px;cursor:ew-resize}
            .rz.nw{left:0;top:0;width:12px;height:12px;cursor:nwse-resize}
            .rz.ne{right:0;top:0;width:12px;height:12px;cursor:nesw-resize}
            .rz.sw{left:0;bottom:0;width:12px;height:12px;cursor:nesw-resize}
            .rz.se{right:0;bottom:0;width:12px;height:12px;cursor:nwse-resize}
        `);
        shadow.adoptedStyleSheets = [css];
        const root = make('div', '', shadow);
        root.className = 'root';
        const shade = make('div', '', root);
        shade.className = 'shade';
        const add = (parent, cls, label, action) => {
            const b = make('button', '', parent);
            b.className = cls;
            b.type = 'button';
            b.setAttribute('aria-label', label);
            press(b, action);
            return b;
        };
        const close = add(shade, 'corner', text.close, () => end(false, true));
        close.style.left = '10px';
        icon(16, [['M7 7l10 10M17 7L7 17']], close);
        const back = add(shade, 'corner', text.back, () => { post('back'); end(true, false); });
        back.style.right = '10px';
        icon(18, [['M11 5H7a2 2 0 0 0-2 2v10a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2v-4'], ['M19 5l-7 7M12 7.500V12h4.500']], back);
        const title = make('div', '', shade);
        title.className = 'title';
        const middle = make('div', '', shade);
        middle.className = 'middle';
        const skip = (seconds, path, label) => {
            const b = add(middle, '', label, () => {
                const limit = isFinite(video.duration) ? video.duration : Infinity;
                video.currentTime = Math.max(0, Math.min(video.currentTime + seconds, limit));
            });
            icon(28, path, b);
            make('span', '', b).textContent = '10';
            b.lastChild.className = 'ten';
        };
        skip(-10, [['M5.500 8.500A8 8 0 1 0 12 5H8'], ['M10.500 2L7.500 5l3 3']], '-10 s');
        const play = add(middle, 'play', text.play, () => {
            if (video.paused) { window.__glResumeVideo?.(); video.play()?.catch?.(() => {}); } else video.pause();
        });
        skip(10, [['M18.500 8.500A8 8 0 1 1 12 5h4'], ['M13.500 2l3 3-3 3']], '+10 s');
        const seek = make('div', '', shade);
        seek.className = 'seek';
        const track = make('div', '', seek);
        track.className = 'track';
        const done = make('div', '', track);
        done.className = 'done';
        const time = make('div', '', shade);
        time.className = 'time';

        let scrub = null;
        const fraction = e => { const r = seek.getBoundingClientRect(); return Math.max(0, Math.min(1, (e.clientX - r.left) / Math.max(1, r.width))); };
        seek.addEventListener('pointerdown', e => {
            if (!e.isTrusted) return;
            e.preventDefault(); e.stopPropagation();
            seek.setPointerCapture(e.pointerId);
            scrub = fraction(e);
            root.classList.add('scrub');
            report();
        });
        seek.addEventListener('pointermove', e => { if (scrub !== null) { scrub = fraction(e); report(); } });
        seek.addEventListener('pointerup', () => {
            if (scrub !== null && isFinite(video.duration)) video.currentTime = scrub * video.duration;
            scrub = null;
            root.classList.remove('scrub');
        });

        // Dragging the picture moves the panel; a second click soon after the first changes its size.
        let start = null, lastClick = 0, resizing = null;
        const EDGE_BITS = [['n', 4], ['s', 8], ['w', 1], ['e', 2], ['nw', 5], ['ne', 6], ['sw', 9], ['se', 10]];
        for (const [cls, bits] of EDGE_BITS) {
            const handle = make('div', '', root);
            handle.className = 'rz ' + cls;
            handle.addEventListener('pointerdown', e => {
                if (!e.isTrusted || e.button !== 0) return;
                e.preventDefault(); e.stopPropagation();
                if (mode === 'fill') { post('resize', bits); return; }
                const r = panel.getBoundingClientRect();
                resizing = { bits, x: e.clientX, y: e.clientY, rect: r, el: handle };
                handle.setPointerCapture(e.pointerId);
            });
            handle.addEventListener('pointermove', e => {
                if (!resizing || resizing.el !== handle) return;
                const k = dpi / devicePixelRatio;
                const ar = ratio();
                const minW = 160 * k;
                const maxW = Math.max(minW, Math.min(innerWidth - 2 * MARGIN * k, (innerHeight - 2 * MARGIN * k) * ar));
                const dx = e.clientX - resizing.x, dy = e.clientY - resizing.y;
                const b = resizing.bits;
                const hasX = (b & 3) !== 0, hasY = (b & 12) !== 0;
                const dwX = (b & 1) ? -dx : (b & 2) ? dx : 0;
                const dwY = (b & 4) ? -dy * ar : (b & 8) ? dy * ar : 0;
                const dw = (hasX && hasY) ? (Math.abs(dwX) >= Math.abs(dwY) ? dwX : dwY) : (hasX ? dwX : dwY);
                const w = Math.max(minW, Math.min(resizing.rect.width + dw, maxW));
                const h = w / ar;
                const x = (b & 1) ? resizing.rect.right - w : resizing.rect.left;
                const y = (b & 4) ? resizing.rect.bottom - h : resizing.rect.top;
                customW = w / k;
                const box = { x, y, w, h, k, r: RADIUS * k, t: 'none' };
                videoRule(box);
                const s = panel.style;
                s.setProperty('transition', 'none', 'important');
                s.setProperty('left', x + 'px', 'important');
                s.setProperty('top', y + 'px', 'important');
                s.setProperty('width', w + 'px', 'important');
                s.setProperty('height', h + 'px', 'important');
                ui.root.style.width = w / k + 'px';
                ui.root.style.height = h / k + 'px';
                ui.middle.style.zoom = customW < 300 ? .8 : 1;
                ui.title.style.display = customW < 240 ? 'none' : 'block';
            });
            const endResize = () => {
                if (!resizing || resizing.el !== handle) return;
                resizing = null;
                const r = panel.getBoundingClientRect();
                corner = (r.top + r.height / 2 < innerHeight / 2 ? 't' : 'b') + (r.left + r.width / 2 < innerWidth / 2 ? 'l' : 'r');
                post('place', corner, size, Math.round(customW));
                place(true);
            };
            handle.addEventListener('pointerup', endResize);
            handle.addEventListener('pointercancel', endResize);
        }
        root.addEventListener('pointerdown', e => {
            e.preventDefault(); e.stopPropagation();
            if (!e.isTrusted || e.button !== 0 || e.composedPath()[0].closest?.('button,.seek,.rz')) return;
            const b = panel.getBoundingClientRect();
            start = { x: e.clientX, y: e.clientY, dx: e.clientX - b.left, dy: e.clientY - b.top, moved: false };
            root.setPointerCapture(e.pointerId);
        });
        root.addEventListener('pointermove', e => {
            if (!start) return;
            if (!start.moved && Math.hypot(e.clientX - start.x, e.clientY - start.y) < 5) return;
            if (!start.moved) {
                start.moved = true;
                root.classList.add('held');
                if (mode === 'fill') { post('drag'); start = null; root.classList.remove('held'); return; }
            }
            const b = boxFor();
            b.x = e.clientX - start.dx;
            b.y = e.clientY - start.dy;
            b.t = 'none';
            videoRule(b);
            panel.style.setProperty('transition', 'none', 'important');
            panel.style.setProperty('left', b.x + 'px', 'important');
            panel.style.setProperty('top', b.y + 'px', 'important');
        });
        const release = e => {
            if (!start) return;
            const moved = start.moved;
            start = null;
            root.classList.remove('held');
            if (moved) {
                const r = panel.getBoundingClientRect();
                corner = (r.top + r.height / 2 < innerHeight / 2 ? 't' : 'b') + (r.left + r.width / 2 < innerWidth / 2 ? 'l' : 'r');
                post('place', corner, size, Math.round(customW));
                place(true);
            } else if (e.type === 'pointerup') {
                if (performance.now() - lastClick < 420) {
                    lastClick = 0;
                    const curW = customW > 0 ? customW : WIDTHS[size];
                    const nextIdx = WIDTHS.findIndex(w => w > curW + 4);
                    size = nextIdx >= 0 ? nextIdx : 0;
                    customW = 0;
                    post('place', corner, size, 0);
                    place(true);
                } else lastClick = performance.now();
            }
        };
        root.addEventListener('pointerup', release);
        root.addEventListener('pointercancel', release);
        for (const type of ['click', 'dblclick', 'mousedown', 'mouseup', 'wheel', 'contextmenu'])
            host.addEventListener(type, e => { e.stopPropagation(); if (type !== 'wheel') e.preventDefault(); });
        let over = false;
        root.addEventListener('pointerenter', () => { over = true; report(); });
        root.addEventListener('pointerleave', () => { over = false; report(); });

        let icons = null;
        ui = {
            root, middle, title,
            update() {
                const duration = isFinite(video.duration) ? video.duration : 0;
                const now = scrub !== null ? scrub * duration : video.currentTime;
                done.style.width = (duration ? 100 * now / duration : 0) + '%';
                time.textContent = duration ? `${clock(now)} / ${clock(duration)}` : '';
                root.classList.toggle('show', over || video.paused || scrub !== null);
                title.textContent = document.title;
                if (icons !== video.paused) {
                    icons = video.paused;
                    play.textContent = '';
                    icon(26, [[icons ? 'M8.500 5.500l11 6.500-11 6.500z' : 'M7 5h3.500v14H7zM13.500 5H17v14h-3.500z', true]], play);
                }
            },
        };
        return host;
    }

    function report() {
        if (!video) return;
        // A page that removes its video ends the floating panel.
        if (!video.isConnected) { end(false, true); return; }
        const ar = ratio();
        if (Math.abs(ar - lastAspect) > 0.005) {
            lastAspect = ar;
            post('aspect', ar.toFixed(4));
            if (mode === 'dock') place(false);
        }
        ui.update();
    }
    const EVENTS = ['timeupdate', 'play', 'pause', 'seeked', 'durationchange', 'ended', 'emptied', 'loadedmetadata', 'resize'];
    const resized = () => place(false);

    function noteFor(target) {
        const r = target.getBoundingClientRect(), style = getComputedStyle(target);
        const absolute = style.position === 'absolute' || style.position === 'fixed';
        const box = make('div', 'all:initial;box-sizing:border-box;display:flex;flex-direction:column;align-items:center;'
            + 'justify-content:center;gap:12px;background:#111214;color:#f2f2f2;font:500 14px "Segoe UI",system-ui,sans-serif;'
            + 'text-align:center;overflow:hidden;z-index:10;width:' + r.width + 'px;height:' + r.height + 'px;border-radius:'
            + style.borderRadius + ';margin:' + style.margin + ';position:' + (absolute ? style.position : 'relative') + ';'
            + (absolute ? 'top:' + style.top + ';left:' + style.left : ''));
        box.setAttribute('data-gl-float-note', '');
        icon(30, PIP, box).style.opacity = '.6';
        make('div', 'all:initial;font:500 14px "Segoe UI",system-ui,sans-serif;color:#f2f2f2', box).textContent = text.note;
        const here = make('button', 'all:initial;cursor:pointer;padding:7px 16px;border-radius:999px;background:#fff;color:#111;'
            + 'font:600 12.5px "Segoe UI",system-ui,sans-serif', box);
        here.type = 'button';
        here.textContent = text.here;
        press(here, () => end(true, true));
        return box;
    }

    function start(target) {
        if (!text || !target) return;
        hideButton();
        video = target;
        mode = 'dock';
        note = noteFor(video);
        video.before(note);
        panel = buildPanel();
        (document.body || document.documentElement).appendChild(panel);
        const root = video.getRootNode();
        sheetRoot = root.adoptedStyleSheets !== undefined ? root : document;
        if (!sheet) sheet = new CSSStyleSheet();
        sheetRoot.adoptedStyleSheets = [...sheetRoot.adoptedStyleSheets, sheet];
        // The top layer escapes transformed and clipping ancestors without moving the element.
        held = video.getAttribute('popover');
        video.setAttribute('popover', 'manual');
        video.setAttribute('data-gl-float', '');
        try { video.showPopover(); panel.showPopover(); } catch (_) { end(false, false); return; }
        for (const type of EVENTS) video.addEventListener(type, report);
        addEventListener('resize', resized);
        lastAspect = ratio();
        post('on', lastAspect.toFixed(4));
        place(false);
        report();
    }

    // Puts the video back where it was. `reveal` brings it into view.
    function end(reveal, tell) {
        if (!video) return;
        const v = video;
        video = null;
        for (const type of EVENTS) v.removeEventListener(type, report);
        removeEventListener('resize', resized);
        document.documentElement.removeAttribute('data-gl-float-fill');
        try { v.hidePopover(); } catch (_) {}
        v.removeAttribute('data-gl-float');
        if (held === null) v.removeAttribute('popover'); else v.setAttribute('popover', held);
        sheetRoot.adoptedStyleSheets = sheetRoot.adoptedStyleSheets.filter(s => s !== sheet);
        note.remove();
        panel.remove();
        note = panel = ui = null;
        const settle = () => {
            restoreScroll();
            if (reveal && v.isConnected) v.scrollIntoView({ block: 'center', inline: 'nearest' });
        };
        // Out in the small window, the page gets its full size back only after the host moves it.
        if (mode === 'fill') setTimeout(settle, 150);
        else settle();
        if (tell) post('off');
    }
    function restoreScroll() {
        if (!scroll) return;
        const [x, y] = scroll;
        scroll = null;
        scrollTo({ left: x, top: y, behavior: 'instant' });
    }

    // The button over a video under the pointer.
    function hideButton() {
        if (button) button.style.setProperty('display', 'none', 'important');
        offered = null;
    }
    function showButton(v) {
        if (!button) {
            button = make('button');
            button.type = 'button';
            button.setAttribute('data-gl-float-button', '');
            icon(15, PIP, button);
            make('span', 'all:initial;color:#fff;font:600 12px "Segoe UI",system-ui,sans-serif', button).textContent = text.float;
            press(button, () => start(offered));
        }
        (document.body || document.documentElement).appendChild(button);
        const r = v.getBoundingClientRect();
        offered = v;
        button.style.cssText = 'all:initial;position:fixed!important;z-index:2147483647!important;cursor:pointer;color:#fff;'
            + 'display:flex!important;align-items:center;gap:6px;padding:6px 11px;border-radius:999px;'
            + 'background:rgba(20,20,24,.72);box-shadow:0 2px 10px rgba(0,0,0,.35);top:' + (Math.max(r.top, 0) + 12)
            + 'px;right:' + Math.max(12, document.documentElement.clientWidth - r.right + 12) + 'px';
    }
    let frame, pointer = [0, 0];
    addEventListener('pointermove', e => {
        if (!text || !videos.length) return;
        pointer = [e.clientX, e.clientY];
        frame ??= requestAnimationFrame(() => {
            frame = undefined;
            const [x, y] = pointer;
            const over = Array.from(videos).find(v => {
                if (video === v || !usable(v)) return false;
                const r = v.getBoundingClientRect();
                return r.width >= 200 && r.height >= 112 && x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
            });
            if (over) showButton(over);
            else hideButton();
        });
    }, { passive: true, capture: true });
    addEventListener('scroll', () => { if (offered) hideButton(); }, { passive: true, capture: true });
    addEventListener('pagehide', () => end(false, true));
    // Keys and clicks belong to the page, except while the video fills the window.
    window.__glFloat = {
        arm(labels) { text = labels; },
        toggle() {
            if (video) end(false, true);
            else start(offered && usable(offered) ? offered : pick());
        },
        fill(c, s, scale, cw) {
            if (!video) return;
            corner = c; size = s; dpi = scale;
            if (cw !== undefined) customW = cw > 0 ? cw : 0;
            if (mode !== 'fill') scroll = [scrollX, scrollY];
            mode = 'fill';
            document.documentElement.setAttribute('data-gl-float-fill', '');
            ensureTop();
            place(false);
            report();
        },
        dock(c, s, scale, cw) {
            if (!video) return;
            corner = c; size = s; dpi = scale;
            if (cw !== undefined) customW = cw > 0 ? cw : 0;
            const was = mode;
            mode = 'dock';
            document.documentElement.removeAttribute('data-gl-float-fill');
            ensureTop();
            place(false);
            report();
            // The page gets its full size back a moment after the window returns.
            if (was === 'fill') setTimeout(() => { restoreScroll(); place(false); }, 120);
        },
        off(reveal) { end(reveal, false); },
    };
})();
