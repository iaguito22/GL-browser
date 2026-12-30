package dev.gl.browser;

/**
 * Scripts that write down how a page was left and put it back, the same ones the desktop uses (desktop/keep.hpp).
 */
final class PageState {
    /** Nothing in it, text being written, or files chosen that may be uploading. */
    static final int HOLD_NONE = 0;

    private PageState() {}

    /** Returns [scrollY, hold, state]. Passwords, card numbers and one-time codes are never read. */
    static final String READ = "(()=>{\n"
            + "const d=document,r={y:Math.max(0,Math.round(scrollY)),x:Math.round(scrollX),f:[]};let hold=0;\n"
            + "try{\n"
            + "d.querySelectorAll('input,textarea,select').forEach((e,i)=>{\n"
            + "if(e.type=='file'){if(e.files.length)hold=2;return}\n"
            + "if(r.f.length>=60||/^(password|hidden|submit|button|image|reset)$/.test(e.type)||/cc-|one-time|password/.test(e.autocomplete))return;\n"
            + "const c=e.type=='checkbox'||e.type=='radio',v=c?e.checked:e.value;\n"
            + "if(e.tagName=='SELECT'?e.selectedIndex>0:v!==(c?e.defaultChecked:e.defaultValue)&&(c||v.length<20000))r.f.push([i,e.name||e.id,v])});\n"
            + "const a=d.activeElement;\n"
            + "if(!hold&&a&&(a.isContentEditable?a.innerText.trim():/^(TEXTAREA|INPUT)$/.test(a.tagName)&&a.value!==a.defaultValue&&\n"
            + "/^(text|textarea|email|url|tel|number)$/.test(a.type)&&!/search|combobox/.test(a.getAttribute('role')||'')&&!a.closest('[role=search]')))hold=1;\n"
            + "let v=null,s=0;\n"
            + "for(const e of d.querySelectorAll('video')){const b=e.clientWidth*e.clientHeight;if(b>s){s=b;v=e}}\n"
            + "if(v&&v.currentTime>1&&isFinite(v.duration))r.v=[v.currentTime,v.duration,v.paused];\n"
            + "let e=d.elementFromPoint(innerWidth/2,innerHeight/2);\n"
            + "while(e&&e!==d.body&&e!==d.documentElement&&!(e.scrollTop>0))e=e.parentElement;\n"
            + "if(e&&e.scrollTop>0&&e!==d.body&&e!==d.documentElement){const p=[],t=Math.round(e.scrollTop);\n"
            + "for(;e&&e!==d.documentElement;e=e.parentElement)p.unshift(':nth-child('+([...e.parentElement.children].indexOf(e)+1)+')');\n"
            + "r.s=[':root>'+p.join('>'),t]}\n"
            + "}catch(_){}\n"
            + "return[r.y,hold,r]})()\n";

    static final String PLAYING = "[].some.call(document.querySelectorAll('video,audio'),"
            + "function(m){return !m.paused&&!m.muted&&m.volume>0;})";

    private static final String RESTORE = "(S=>{\n"
            + "const d=document,w=window;let g=w.__glBack;\n"
            + "if(!g){g=w.__glBack={t:Date.now(),user:0};\n"
            + "for(const k of['wheel','mousedown','keydown','touchstart'])addEventListener(k,()=>g.user=1,{capture:true,passive:true,once:true})}\n"
            + "if(d.readyState=='loading')return 0;\n"
            + "const full=d.readyState=='complete',late=Date.now()-g.t;\n"
            + "if(!g.y){if(g.user||!S.y||scrollY+1>=S.y)g.y=1;\n"
            + "else{scrollTo({left:S.x||0,top:S.y,behavior:'instant'});if(scrollY+1>=S.y)g.y=1}}\n"
            + "if(S.s&&!g.s){const e=d.querySelector(S.s[0]);if(g.user)g.s=1;\n"
            + "else if(e){e.scrollTo({top:S.s[1],behavior:'instant'});if(e.scrollTop+1>=S.s[1])g.s=1}}\n"
            + "if(S.f&&S.f.length&&!g.f&&full){g.f=1;const l=d.querySelectorAll('input,textarea,select');\n"
            + "for(const[i,n,v]of S.f){const e=l[i];if(!e||(e.name||e.id)!==n||e.type=='password'||e.type=='file')continue;\n"
            + "const p=typeof v=='boolean'?'checked':'value';if(e[p]===v)continue;\n"
            + "Object.getOwnPropertyDescriptor(Object.getPrototypeOf(e),p).set.call(e,v);\n"
            + "for(const k of['input','change'])e.dispatchEvent(new Event(k,{bubbles:true}))}}\n"
            + "if(S.v){const[t,D,stop]=S.v;\n"
            + "for(const v of d.querySelectorAll('video')){\n"
            + "if(!v.__glBack){v.__glBack=1;const go=()=>{if(!g.v&&Math.abs(v.duration-D)<1.5){g.v=1;if(v.currentTime<t)v.currentTime=t}};\n"
            + "for(const k of['loadedmetadata','durationchange','playing'])v.addEventListener(k,go);go()}\n"
            + "if(stop&&!g.user&&!v.paused)v.pause()}}\n"
            + "const there=g.y&&(!S.s||g.s);\n"
            + "return(there&&(full||late>600)?1:0)+(full&&(there||late>4000)&&(!S.v||late>8000)?2:0)})(\n";

    /** Runs repeatedly: returns 1 when the page looks like its picture, plus 2 when nothing is left to do. */
    static String restore(String state) {
        return RESTORE + state + ")";
    }
}
