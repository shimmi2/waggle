/* =====================================================================
 *  fw.js — the client side of Waggle
 *  https://github.com/shimmi2/waggle
 *
 *  Copyright 2026 Tomáš Šimek
 *  SPDX-License-Identifier: Apache-2.0
 *  Full licence text: the LICENSE file, or
 *  http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Three layers, deliberately separate:
 *    transport  (fetch / WebSocket in the future / local)  ->  batches
 *    dispatch   (ordering, guards)                         ->  commands
 *    ops        (operation registry)                       ->  DOM
 *
 *  The whole path is async so that a guard with a dialog ("you have
 *  unsaved data") can be added later without rewriting the dispatcher.
 * ===================================================================== */
(function (global) {
'use strict';

var RE_WORD  = /^[A-Za-z0-9_-]+$/;
var FW_V     = 1;          // protocol version on the wire
var RELEASE  = '2.0.0';    // library release, changes independently of the protocol

var Fw = {
    release: RELEASE,
    cfg:     { bff: '../bff/', debug: false, channel: null, params: null,
               restore: true, deepLinks: false },
    session: null,        // token; the server changes it with {"op":"session"}
    serial:  null,        // persistent identification of the installation in the browser
    ops:     {},          // operation registry

    /* ------------------------------------------------------------------
     *  WHO MAY DO WHAT. The dispatcher gets batches four ways and each
     *  has a different level of trust:
     *
     *    response  the answer to our own request — full trust
     *    local     our own call Fw.broadcast(…, includeSelf)
     *    push      nchan; anyone who knows the channel id can publish
     *    broadcast BroadcastChannel; ANY page on the origin can send
     *
     *  This used to be one level, so a batch from a foreign page had the
     *  same power as a server response. Hence these two tables.
     *
     *  html is deliberately NOT in the unsigned set: innerHTML does not
     *  run <script>, but <img src=x onerror=…> does. html over push or
     *  broadcast is therefore running code, not drawing.
     *
     *  Extend with Fw.init({access:…, accessSigned:…}); the default lives
     *  here so that a missing configuration does not open the door.
     * ---------------------------------------------------------------- */
    access: {
        response:  '*',
        local:     '*',
        push:      ['busy', 'notify', 'value', 'text', 'class', 'remove', 'debug', 'error'],
        broadcast: ['value', 'text', 'class', 'notify'],
        agent:     []        // v2 messages are always signed, nothing may come this way
    },
    /* A valid signature proves the batch was made by the key holder, i.e.
       the server. Still there is NO '*' here: push goes through a broker,
       so a captured batch can be replayed. Replaying drawing is harmless;
       replaying session would be a forged session — exactly what we close
       for broadcast. Whoever ruled out replay otherwise can extend this
       to '*' in config.js. */
    accessSigned: {
        push:      ['html', 'append', 'remove', 'attr', 'value', 'text',
                    'class', 'busy', 'notify', 'debug', 'error'],
        broadcast: ['html', 'append', 'remove', 'attr', 'value', 'text',
                    'class', 'busy', 'notify'],
        agent:     ['html', 'append', 'remove', 'attr', 'value', 'text',
                    'class', 'busy', 'notify', 'debug', 'error', 'ai_info']
    },
    /* Receiver of agent messages (protocol v2, docs/16). Set by fw-agent.js;
       without it agent messages are dropped. */
    onAgent: null,
    guards:  [],          // async(cmd, ctx) -> false cancels the command (future feature)
    hooks:   { beforeReplace: [], afterReplace: [], beforeSend: [], pushOpen: [] },
    _seq:    0
};

/* ---------------------------------------------------------------- DOM */

/* Target normalisation: a bare word = id, anything else = CSS selector.
   We always work with ALL matches, not just the first one. */
Fw.nodes = function (sel) {
    if (!sel) return [];
    var q = RE_WORD.test(sel) ? '#' + sel : sel, list;
    try { list = document.querySelectorAll(q); }
    catch (e) { Fw.warn('invalid selector: ' + sel); return []; }
    if (!list.length) Fw.warn('selector matched nothing: ' + sel);
    return Array.prototype.slice.call(list);
};

Fw.on = function (hook, fn) { (Fw.hooks[hook] || (Fw.hooks[hook] = [])).push(fn); };
Fw.emit = function (hook, el) {
    var h = Fw.hooks[hook] || [];
    for (var i = 0; i < h.length; i++) { try { h[i](el); } catch (e) { Fw.warn(e.message); } }
};

/* The only place where element content changes — this is where
   teardown/init of third-party widgets (AdminLTE) hooks in. */
Fw.setHtml = function (el, html) {
    Fw.emit('beforeReplace', el);
    el.innerHTML = html;
    Fw.emit('afterReplace', el);
};

/* ------------------------------------------------------- OPS REGISTRY */

Fw.register = function (op, fn) { Fw.ops[op] = fn; };

Fw.register('html', function (c) {
    Fw.nodes(c.sel).forEach(function (el) { Fw.setHtml(el, c.content || ''); });
});

Fw.register('url', function (c) {
    return Fw.fragment(c.url).then(function (html) {
        Fw.nodes(c.sel).forEach(function (el) { Fw.setHtml(el, html); });
    });
});

Fw.register('append', function (c) {
    Fw.nodes(c.sel).forEach(function (el) { el.insertAdjacentHTML('beforeend', c.content || ''); });
});

Fw.register('remove', function (c) {
    Fw.nodes(c.sel).forEach(function (el) { el.parentNode && el.parentNode.removeChild(el); });
});

/* Attributes that can run code. attr is drawing, not running — whoever
   wants to run a function has call and its registration. This applies
   to ALL transports including the server response, because the value
   often comes from a user (a website in a profile, into href). attr and
   text are therefore safe even with foreign data; html and append are
   not and never were.

   For URLs the scheme is ALLOWED, not forbidden, and the browser's
   parser decides, not our regex. There used to be a regex for
   javascript:, but the browser strips tabs and newlines anywhere in a
   URL, so "java\tscript:" passed the regex and the browser ran it. A
   custom regex always drifts from the parser; the parser never drifts
   from itself. The list deliberately cannot be extended — in practice
   nothing else goes into an attribute. */
var ATTR_FORBIDDEN = /^on/i;                              // onclick, onerror, …
var ATTR_URL      = /^(href|src|action|formaction|xlink:href|data)$/i;
var URL_SCHEMES  = ['http:', 'https:', 'mailto:', 'tel:'];

/* A relative address (/x, ./x, #f, ?a=1) gets the page's scheme and
   passes. An unparsable URL is refused — fail closed. */
function urlAllowed(v) {
    try { return URL_SCHEMES.indexOf(new URL(String(v), location.href).protocol) >= 0; }
    catch (e) { return false; }
}

Fw.register('attr', function (c) {
    var nm = String(c.name || '');
    if (ATTR_FORBIDDEN.test(nm) || nm.toLowerCase() === 'srcdoc') {
        Fw.warn('attr: attribute ' + nm + ' is not allowed'); return;
    }
    if (c.value !== null && ATTR_URL.test(nm) && !urlAllowed(c.value)) {
        Fw.warn('attr: scheme not allowed in ' + nm); return;
    }
    Fw.nodes(c.sel).forEach(function (el) {
        if (c.value === null) el.removeAttribute(nm); else el.setAttribute(nm, c.value);
    });
});

/* Text without HTML. It was missing, so whoever wanted to print a value
   safely reached for html — and let markup into the page. */
Fw.register('text', function (c) {
    Fw.nodes(c.sel).forEach(function (el) { el.textContent = c.content == null ? '' : String(c.content); });
});

Fw.register('value', function (c) {
    Fw.nodes(c.sel).forEach(function (el) { el.value = c.value; });
});

Fw.register('class', function (c) {
    Fw.nodes(c.sel).forEach(function (el) {
        (c.add    || []).forEach(function (x) { el.classList.add(x); });
        (c.remove || []).forEach(function (x) { el.classList.remove(x); });
        (c.toggle || []).forEach(function (x) { el.classList.toggle(x); });
    });
});

/* Storage key for the session. Named after the BFF ADDRESS, not the app
   path: two apps on the same BFF should share the login (desired), two
   apps on different BFFs should not — otherwise one's token goes to the
   other's API. The address is resolved to absolute, so that '../bff/'
   from two different paths gives the same key only when it really
   points to the same place. */
Fw.storeKey = function () {
    var u;
    try { u = new URL(Fw.cfg.bff, location.href).href; }
    catch (e) { u = String(Fw.cfg.bff || ''); }
    return 'fw_session:' + u.replace(/[?#].*$/, '');
};

Fw.register('session', function (c) {
    Fw.session = c.value || null;
    Fw.aiInfos = {};
    try {
        var k = Fw.storeKey();
        if (Fw.session) localStorage.setItem(k, Fw.session);
        else            localStorage.removeItem(k);
    } catch (e) {}
    Fw.debug('session ' + (Fw.session ? 'set' : 'cleared'));
});

/* History gets the ADDRESS the server sent, not the request that caused
   the response. It used to store ctx.fn: an action that ended by drawing
   a screen (do_delete falls through into case 'books') recorded itself,
   and the Back button sent it again — without data-confirm. Now only
   the server decides where one may return. */
Fw.register('history', function (c, ctx) {
    if (!ctx || ctx.history === false) { Fw.debug('history skipped'); return; }
    var t = Fw.parseTarget(c.url);
    if (!t.fn) { Fw.warn('history: url without function — ' + c.url); return; }
    var st = { fw: { fn: t.fn, params: t.params } };
    /* The first screen after init() does not add an entry, it replaces the
       one the page stands on — otherwise Back would be a step longer after
       a reload. */
    if (ctx.history === 'replace') history.replaceState(st, '', c.url);
    else                           history.pushState(st, '', c.url);
});

/* What is visible in which window, told to the agent (docs/18). The user
   does not see it; the chat appends it to the question. The info belongs
   to what is drawn in the window, so it ends when the window is redrawn —
   otherwise the agent would read about a screen that is no longer there.
   Hence the order: html first, then ai_info. */
Fw.aiInfos = {};
Fw.register('ai_info', function (c) {
    var t = c.info === null || c.info === undefined ? '' : typeof c.info === 'string' ? c.info : JSON.stringify(c.info);
    if (t) Fw.aiInfos[c.win || 'main'] = t.slice(0, 4000); else delete Fw.aiInfos[c.win || 'main'];
});
Fw.aiInfo = function () {
    return Object.keys(Fw.aiInfos).map(function (k) { return Fw.aiInfos[k]; }).join('\n');
};
Fw.on('beforeReplace', function (el) { if (el.id) delete Fw.aiInfos[el.id]; });

/* call calls ONLY what the application registered itself. The name used
   to be looked up through window, so {"op":"call","fn":"eval"} ran
   anything — and fn:"Fw.register" could even overwrite the registry. */
Fw.callable = {};

Fw.register('call', function (c) {
    var fn = Fw.callable[c.fn];
    if (typeof fn !== 'function') { Fw.warn('call: function not allowed ' + c.fn); return; }
    return fn.apply(null, c.args || []);
});

/* Message to the user. kind: success | info | warning | error */
Fw.register('notify', function (c) { Fw.notify(c.kind || 'info', c.message); });

/* error is a notify of kind 'error' with an optional HTTP code. */
Fw.register('error', function (c) { Fw.notify('error', (c.code ? c.code + ': ' : '') + c.message); });
Fw.register('debug', function (c) { Fw.debug(c.message, c.data); });

/* ------------------------------------------------- BUSY

   A "working" overlay over any element. One operation on the wire:

       {"op":"busy","sel":"main","text":"Preparing…"}
       {"op":"busy","sel":"main","text":"Computing…","pct":40}
       {"op":"busy","sel":"main","state":"done","text":"Done"}
       {"op":"busy","sel":"main","state":"off"}

   A missing state means "running". A missing pct means a spinner; once
   pct arrives, the spinner turns into a bar — that is why these are not
   two types but one with an optional number.

   Split in two halves for the same reason as notify: Fw.busy is the
   controller (bookkeeping, delays, cleanup) and is not overridden,
   Fw.busyRender is the drawing and is meant to be overridden. A project
   can thus bring its own look without solving again when what appears
   and disappears.

   Three things this does that would be done badly from outside:

   1. One window = one overlay. The caller can therefore send
      "preparing / computing / finishing" in a row without any state
      on the client.
   2. Anything else that arrives into that window removes the overlay.
      It is watched in Fw.apply, i.e. in the dispatcher — and that is
      exactly why it belongs inside the framework, not the project.
   3. Nothing is drawn for the first BUSY_DELAY ms. When an operation
      finishes in an eighth of a second, a flash looks worse than nothing. */

var BUSY_DELAY = 300;    // before the overlay shows at all
var BUSY_DONE  = 700;    // how long "done" stays before it disappears

Fw._busy = [];

function busyRec(host)  { for (var i=0;i<Fw._busy.length;i++) if (Fw._busy[i].host===host) return Fw._busy[i]; return null; }
function busyDrop(r) {
    clearTimeout(r.timer); clearTimeout(r.doneTimer);
    if (r.box && r.box.parentNode) r.box.parentNode.removeChild(r.box);
    if (r.prevPos !== null && r.host) r.host.style.position = r.prevPos;
    var i = Fw._busy.indexOf(r); if (i >= 0) Fw._busy.splice(i, 1);
}

/* Removes the overlay over the element and anything inside it. Called
   from the dispatcher and from beforeReplace, so the overlay disappears
   even when someone redraws the whole window. */
/* Cancels an overlay touched by redrawing the node `node`.
 *
 *  The hit is judged in BOTH directions. It used to look only down, at
 *  itself and its children — and that is not enough: the server often
 *  redraws only PART of the area the overlay hangs over. In the demo the
 *  spinner stayed after an operation that finished in 150 ms: the overlay
 *  was over #busy_zone, the result went into #busy_out inside it, the hit
 *  was not recognised and the scheduled drawing ran into nothing at 300 ms.
 *
 *  The "done" flash is not interrupted. It explicitly says "show the
 *  result for a moment", and a response right after it must not eat it. */
Fw.busyClear = function (node) {
    for (var i = Fw._busy.length - 1; i >= 0; i--) {
        var r = Fw._busy[i];
        if (!r.host || !document.contains(r.host)) { busyDrop(r); continue; }
        if (!node) continue;
        var hit = r.host === node || node.contains(r.host) || r.host.contains(node);
        if (hit && !r.doneTimer) busyDrop(r);
    }
};

/* Drawing. Overridable — gets the host, its own box and the state.
   The box is empty only on the first call; after that it is updated. */
Fw.busyRender = function (host, box, st) {
    var bar = box.querySelector('.fw-busy-bar'), spin = box.querySelector('.fw-busy-spin'),
        txt = box.querySelector('.fw-busy-text');
    if (!txt) {
        /* The content sits in an inner strip, not directly in the overlay —
           see .fw-busy-in in busyStyle(). The strip stays in the visible
           part even for a div taller than the screen. */
        box.innerHTML = '<div class="fw-busy-in">'
                      + '<div class="fw-busy-spin"></div>'
                      + '<div class="fw-busy-track"><div class="fw-busy-bar"></div></div>'
                      + '<div class="fw-busy-text"></div>'
                      + '</div>';
        bar  = box.querySelector('.fw-busy-bar');
        spin = box.querySelector('.fw-busy-spin');
        txt  = box.querySelector('.fw-busy-text');
    }
    var hasPct = typeof st.pct === 'number';
    spin.style.display = hasPct ? 'none' : 'block';
    box.querySelector('.fw-busy-track').style.display = hasPct ? 'block' : 'none';
    if (hasPct) bar.style.width = Math.max(0, Math.min(100, st.pct)) + '%';
    txt.textContent = st.text || '';
    box.className = 'fw-busy' + (st.state === 'done' ? ' fw-busy-done' : '');
};

/* Controller. sel = target, st = {text, pct, state}. */
Fw.busy = function (sel, st) {
    st = st || {};
    var hosts = Fw.nodes(sel || 'main');
    if (!hosts.length) return;

    hosts.forEach(function (host) {
        var r = busyRec(host);

        if (st.state === 'off') { if (r) busyDrop(r); return; }

        if (st.state === 'done') {
            /* Nothing had time to show -> nothing flashes. */
            if (!r || !r.box) { if (r) busyDrop(r); return; }
            clearTimeout(r.timer);
            Fw.busyRender(host, r.box, { text: st.text, pct: st.pct, state: 'done' });
            clearTimeout(r.doneTimer);
            r.doneTimer = setTimeout(function () { busyDrop(r); }, BUSY_DONE);
            return;
        }

        if (!r) {
            r = { host: host, box: null, timer: null, doneTimer: null, prevPos: null, st: {} };
            Fw._busy.push(r);
        }
        /* Text and percent are merged, so that only a new pct can be sent
           and the text stays. */
        if (st.text !== undefined) r.st.text = st.text;
        if (st.pct  !== undefined) r.st.pct  = st.pct;

        if (r.box) { Fw.busyRender(host, r.box, r.st); return; }
        if (r.timer) return;                       // waiting for the delay

        r.timer = setTimeout(function () {
            r.timer = null;
            if (!document.contains(host)) { busyDrop(r); return; }
            /* The overlay is anchored to the host, so the host must not be static. */
            var pos = getComputedStyle(host).position;
            if (pos === 'static') { r.prevPos = host.style.position; host.style.position = 'relative'; }
            r.box = document.createElement('div');
            r.box.className = 'fw-busy';
            host.appendChild(r.box);
            Fw.busyRender(host, r.box, r.st);
        }, BUSY_DELAY);
    });
};

Fw.register('busy', function (c) { Fw.busy(c.sel, c); });

/* Redrawing the element's content cancels the overlay. Covers both html
   and url, because both go through Fw.setHtml. */
Fw.on('beforeReplace', function (el) { Fw.busyClear(el); });

/* Default look. Inserted once and the project can override it with its
   own CSS — the classes are a stable part of the interface. */
Fw.busyStyle = function () {
    if (document.getElementById('fw_busy_css')) return;
    var st = document.createElement('style');
    st.id = 'fw_busy_css';
    st.textContent =
      /* The overlay covers the whole element, BUT the content sits in an
         inner strip that is position:sticky. For a div taller than the
         screen the text would otherwise land in its geometric centre,
         possibly outside the viewport — the user would look at a blurred
         area without a single piece of information.

         Sticky solves it without the framework measuring anything: the
         browser keeps the strip at the top of the viewport and does not
         let it leave the overlay. When the div is shorter than the screen,
         min() returns 100 % and it behaves as before — centred in the div.
         When it is taller, it returns the screen height and centres in
         what is visible. No scroll maths, no resize listener. */
      '.fw-busy{position:absolute;inset:0;z-index:1050;'
    + 'background:rgba(255,255,255,.72);backdrop-filter:blur(1px);'
    + 'font:500 14px/1.4 system-ui,sans-serif;color:#333}'
    + '.fw-busy-in{position:sticky;top:0;height:min(100%,100vh);'
    + 'display:flex;flex-direction:column;align-items:center;justify-content:center;gap:.6rem}'
    + '@supports (height:100dvh){.fw-busy-in{height:min(100%,100dvh)}}'
    + '@media (prefers-color-scheme:dark){.fw-busy{background:rgba(24,24,27,.72);color:#eee}}'
    + '.fw-busy-spin{width:34px;height:34px;border:3px solid currentColor;border-top-color:transparent;'
    + 'border-radius:50%;opacity:.55;animation:fw-busy-rot .8s linear infinite}'
    + '@keyframes fw-busy-rot{to{transform:rotate(360deg)}}'
    + '.fw-busy-track{width:min(260px,70%);height:8px;border-radius:4px;'
    + 'background:currentColor;opacity:.25;overflow:hidden}'
    + '.fw-busy-bar{height:100%;width:0;border-radius:4px;background:#0e6a72;'
    + 'transition:width .25s ease}'
    + '.fw-busy-done .fw-busy-spin{animation:none;border-top-color:currentColor;color:#198754}'
    + '.fw-busy-done .fw-busy-bar{background:#198754;width:100%}'
    + '.fw-busy-done .fw-busy-text{color:#198754}'
    + '@media (prefers-reduced-motion:reduce){.fw-busy-spin{animation:none}'
    + '.fw-busy-bar{transition:none}}';
    document.head.appendChild(st);
};


/* ----------------------------------------------------------- DISPATCH */

/* May this command come this way? */
Fw.allowed = function (op, ctx) {
    var t = (ctx && ctx.origin) || 'response';
    var list = (ctx && ctx.signed && Fw.accessSigned[t] !== undefined)
             ? Fw.accessSigned[t] : Fw.access[t];
    if (list === '*') return true;
    return !!list && list.indexOf(op) >= 0;
};

Fw.apply = function (cmd, ctx) {
    var fn = Fw.ops[cmd.op];
    if (!fn) { Fw.warn('unknown operation: ' + cmd.op); return Promise.resolve(); }
    if (!Fw.allowed(cmd.op, ctx)) {
        Fw.warn('operation ' + cmd.op + ' not allowed from ' + ((ctx && ctx.origin) || '?'));
        return Promise.resolve();
    }
    var chain = Promise.resolve(true);
    Fw.guards.forEach(function (g) {
        chain = chain.then(function (ok) { return ok === false ? false : g(cmd, ctx); });
    });
    return chain.then(function (ok) {
        if (ok === false) { Fw.debug('guard cancelled ' + cmd.op); return; }
        /* If anything other than busy arrives into the window, the overlay
           ends. This is why busy belongs in the framework: from outside
           it could only be done by monkey-patching Fw.ops.*. */
        if (cmd.op !== 'busy' && cmd.sel && Fw._busy.length)
            Fw.nodes(cmd.sel).forEach(function (el) { Fw.busyClear(el); });
        return fn(cmd, ctx);
    });
};

/* Commands are applied STRICTLY in array order — the session must be
   valid before the fragment fetch after it fires. */
Fw.dispatch = function (batch, ctx) {
    if (!batch || !Array.isArray(batch.cmds)) { Fw.warn('batch without a cmds array'); return Promise.resolve(); }
    /* The protocol version is read. Until it was, versioning existed only
       on paper and a batch from a future version would run half-way
       silently. */
    if (batch.v !== undefined && batch.v !== FW_V) {
        Fw.error(Fw.t('Unknown protocol version: {v}', { v: batch.v }));
        return Promise.resolve();
    }
    var cmds = batch.cmds;
    return cmds.reduce(function (p, cmd) {
        return p.then(function () { return Fw.apply(cmd, ctx); });
    }, Promise.resolve());
};

/* A locally generated batch — the same path as from the network. */
Fw.local = function (cmds) {
    return Fw.dispatch({ v: FW_V, cmds: cmds }, { origin: 'local', seq: ++Fw._seq });
};

/* ---------------------------------------------------- BETWEEN WINDOWS */

/* The third transport next to fetch and (future) push. Same batches,
   same dispatcher — only ctx.origin differs. The browser does not
   deliver the message back to the sender, so no loop can arise. */

Fw.channel = null;

Fw.openChannel = function (name) {
    if (Fw.channel) { Fw.channel.close(); Fw.channel = null; }
    if (!name || typeof BroadcastChannel === 'undefined') return;
    Fw.channel = new BroadcastChannel(name);
    Fw.channel.onmessage = function (ev) {
        Fw.dispatch(ev.data, { origin: 'broadcast', seq: ++Fw._seq });
    };
    Fw.debug('window channel: ' + name);
};

/* Sends the batch to the other windows. includeSelf=false = others only. */
Fw.broadcast = function (cmds, includeSelf) {
    var batch = { v: FW_V, cmds: cmds };
    if (Fw.channel) Fw.channel.postMessage(batch);
    else Fw.warn('broadcast without an open channel');
    return includeSelf === false ? Promise.resolve()
                                 : Fw.dispatch(batch, { origin: 'local', seq: ++Fw._seq });
};

/* ------------------------------------------------------ PUSH (SSE) */

/* The fourth transport. The server decides on it with the subscribe
   command, so the app needs no configuration — login turns the
   subscription on, logout turns it off.

   EventSource cannot send custom headers, so the token goes in the URL.
   It must be a single-purpose token, never the session. Reconnecting
   after an outage is handled by EventSource itself, including
   Last-Event-ID. */

Fw.subs = {};                      // name -> EventSource

Fw.subscribe = function (name, url, token, key) {
    if (!name || !url) { Fw.warn('subscribe without name/url'); return; }
    Fw.unsubscribe(name);
    /* The key is SOMETHING ELSE than the channel token. The token is the
       channel name, known to anyone allowed to publish into it. The key
       comes only this way, i.e. in a server response, and never passes
       through the channel — so even someone who knows the channel id
       cannot forge a signed batch. */
    Fw.subKeys[name] = key || null;
    if (typeof EventSource === 'undefined') { Fw.warn('EventSource is not available'); return; }

    var u = url + (url.indexOf('?') < 0 ? '?' : '&') + 'token=' + encodeURIComponent(token || '');
    var es;
    try { es = new EventSource(u); }
    catch (e) { Fw.warn('subscribe "' + name + '" failed: ' + e.message); return; }

    es.onmessage = function (ev) { Fw.line(ev.data, { origin: 'push', sub: name, seq: ++Fw._seq }); };
    /* note: signature verification is done by Fw.line, based on ctx.sub */
    es.onopen    = function () { Fw.debug('push "' + name + '" connected'); Fw.emit('pushOpen', name); };
    es.onerror   = function () { Fw.debug('push "' + name + '" interrupted, EventSource reconnects by itself'); };
    Fw.subs[name] = es;
};

Fw.subKeys = {};        // subscription name -> key for signature verification

Fw.unsubscribe = function (name) {
    delete Fw.subKeys[name];
    var es = Fw.subs[name];
    if (!es) return;
    es.close();
    delete Fw.subs[name];
    Fw.debug('push "' + name + '" disconnected');
};

Fw.register('subscribe', function (c) { Fw.subscribe(c.name, c.url, c.token, c.key); });

Fw.register('unsubscribe', function (c) {
    if (c.name) { Fw.unsubscribe(c.name); return; }
    Object.keys(Fw.subs).forEach(function (n) { Fw.unsubscribe(n); });   // without name = all
});

/* ---------------------------------------------------------- TRANSPORT */

Fw.headers = function () {
    var h = {};
    if (Fw.session) h['X-App-Session'] = Fw.session;
    if (Fw.serial)  h['X-App-Serial']  = Fw.serial;
    return h;
};

Fw.send = function (fn, params, opts) {
    opts = opts || {};
    var body = (params instanceof FormData) ? params : Fw.toFormData(params);
    body.set('function', fn);
    Fw.emit('beforeSend', { fn: fn, params: body, opts: opts });
    /* Application parameters are added to every request (skin, tenant, language). */
    for (var pk in Fw.cfg.params) if (!body.has(pk)) body.set(pk, Fw.cfg.params[pk]);
    if (Fw.lang && !body.has('fw_lang')) body.set('fw_lang', Fw.lang);
    var ctx = { origin: 'response', seq: ++Fw._seq, fn: fn,
                params: Fw.fromFormData(body),
                history: opts.history === undefined ? true : opts.history };
    Fw.debug('-> ' + fn, ctx.params);
    return fetch(Fw.cfg.bff, { method: 'POST', body: body, headers: Fw.headers(),
                               credentials: 'same-origin', signal: opts.signal })
        .then(function (res) {
            var ct = res.headers.get('content-type') || '';
            /* An error status with an NDJSON body carries an error command -> read it
               normally. Anything else (500 from the web server, an HTML error
               page) is reported as text. */
            if (ct.indexOf('ndjson') < 0 || !res.body)
                return res.text().then(function (t) {
                    if (!res.ok) throw new Error('HTTP ' + res.status + ' ' + t.slice(0, 300));
                    return Fw.text(t, ctx);
                });
            return Fw.readStream(res.body, ctx);
        })
        .catch(function (e) {
            /* Cut on purpose (opts.signal), or the caller handles it (opts.quiet). */
            if (e.name === 'AbortError' || opts.quiet) { Fw.debug('connection ended: ' + e.message); return; }
            Fw.error(Fw.t('Connection to the server failed: {error}', { error: e.message }));
        });
};

/* NDJSON reader. The same for an HTTP response and a future WebSocket —
   the transport changes, the dispatcher does not. */
Fw.readStream = function (stream, ctx) {
    var reader = stream.getReader(), dec = new TextDecoder(), buf = '';
    function step() {
        return reader.read().then(function (r) {
            if (r.value) buf += dec.decode(r.value, { stream: true });
            var chain = Promise.resolve(), nl;
            while ((nl = buf.indexOf('\n')) >= 0) {
                var line = buf.slice(0, nl); buf = buf.slice(nl + 1);
                chain = chain.then(Fw.line.bind(null, line, ctx));
            }
            if (r.done) return chain.then(function () { return buf.trim() ? Fw.line(buf, ctx) : null; });
            return chain.then(step);
        });
    }
    return step();
};

/* Non-streamed text -> split into lines and run the same way. */
Fw.text = function (txt, ctx) {
    return String(txt).split('\n').reduce(function (p, l) {
        return p.then(function () { return Fw.line(l, ctx); });
    }, Promise.resolve());
};

/* Can this browser verify a signature at all? crypto.subtle exists only
   in a secure context (https, localhost) — it is missing on http://. */
Fw.canVerify = function () {
    return typeof crypto !== 'undefined' && !!crypto.subtle && typeof TextEncoder !== 'undefined';
};

/* Batch signature verification. Returns a promise, WebCrypto is async. */
Fw.verify = function (key, data, sigHex) {
    var c = Fw.canVerify() && crypto.subtle;
    if (!key || !sigHex || !c) return Promise.resolve(false);
    var enc = new TextEncoder();
    return c.importKey('raw', enc.encode(key), { name: 'HMAC', hash: 'SHA-256' }, false, ['sign'])
        .then(function (k) { return c.sign('HMAC', k, enc.encode(data)); })
        .then(function (buf) {
            var hex = Array.prototype.map.call(new Uint8Array(buf), function (b) {
                return ('0' + b.toString(16)).slice(-2);
            }).join('');
            if (hex.length !== sigHex.length) return false;
            var r = 0;                                   // comparison without an early exit
            for (var i = 0; i < hex.length; i++) r |= hex.charCodeAt(i) ^ sigHex.charCodeAt(i);
            return r === 0;
        })
        .catch(function () { return false; });
};

Fw.line = function (line, ctx) {
    line = line.trim();
    if (!line) return Promise.resolve();
    var batch;
    try { batch = JSON.parse(line); }
    catch (e) { Fw.error(Fw.t('Invalid server response')); Fw.debug('parse fail', line); return Promise.resolve(); }

    /* Signed batch: cmds arrived as a string in p, and that string is what
       is signed.

       Two different failures, two different responses:
         - the signature CANNOT be verified (http:// without crypto.subtle,
           or the key did not arrive) — the batch falls back to the UNSIGNED
           set. Nothing is opened by that: anyone gets the same set without
           a signature.
         - the signature DOES NOT MATCH — the batch is forged or broken and
           is dropped.
       Both used to be dropped, so on http:// every signed push vanished
       without a trace, although the docs promised the fallback. */
    if (batch && typeof batch.p === 'string') {
        var subKey = (ctx && ctx.sub) ? Fw.subKeys[ctx.sub] : null;
        /* An array in p is a v1 batch, an object is an agent message (v2). The
           INSIDE decides: the outer v is not signed, so nothing is allowed
           based on it. */
        var inner;
        try { inner = JSON.parse(batch.p); } catch (e) {}
        if (inner && typeof inner === 'object' && !Array.isArray(inner))
            return Fw.agentLine(subKey, batch, inner, ctx);
        if (!subKey || !Fw.canVerify()) {
            var nc;
            try { nc = JSON.parse(batch.p); }
            catch (e) { Fw.error(Fw.t('Invalid server response')); return Promise.resolve(); }
            Fw.debug('<- signed batch without verification, treated as unsigned (' + nc.length + ' commands)', nc);
            return Fw.dispatch({ v: batch.v, cmds: nc }, ctx);
        }
        return Fw.verify(subKey, batch.p, batch.sig).then(function (ok) {
            if (!ok) { Fw.warn('batch with an invalid signature dropped'); return; }
            var cmds;
            try { cmds = JSON.parse(batch.p); }
            catch (e) { Fw.error(Fw.t('Invalid server response')); return; }
            var c2 = {}; for (var k in ctx) c2[k] = ctx[k];
            c2.signed = true;
            Fw.debug('<- signed batch (' + cmds.length + ' commands)', cmds);
            return Fw.dispatch({ v: batch.v, cmds: cmds }, c2);
        });
    }

    Fw.debug('<- batch (' + (batch.cmds || []).length + ' commands)', batch);
    return Fw.dispatch(batch, ctx);
};

/* Agent message. Unlike a v1 batch there is no fallback to the unsigned
   set: if the signature cannot be verified, the whole message is dropped.

   Messages wait for each other. Signing a large message takes longer
   than a small one, so in parallel the second could overtake the first. */
Fw._agentChain = Promise.resolve();
Fw.agentLine = function (subKey, batch, msg, ctx) {
    if (!Fw.onAgent || !subKey || !Fw.canVerify() || !ctx || ctx.origin !== 'push') {
        Fw.warn('agent message dropped: ' + (!Fw.onAgent ? 'fw-agent.js missing' :
                !subKey ? 'channel has no key' : !Fw.canVerify() ? 'signature cannot be verified without HTTPS' : 'did not arrive by push'));
        return Promise.resolve();
    }
    return Fw._agentChain = Fw._agentChain.then(function () {
        return Fw.verify(subKey, batch.p, batch.sig);
    }).then(function (ok) {
        if (!ok) { Fw.warn('agent message with an invalid signature dropped'); return; }
        Fw.debug('<- agent message', msg);
        Fw.onAgent(msg, { origin: 'agent', signed: true, sub: ctx.sub, seq: ctx.seq });
    }).catch(function (e) { Fw.warn('agent message: ' + e.message); });
};

/* A fragment fetched directly (op:url). The client sends the session
   itself — that is why the server has no append_session. */
/* Fragments are fetched ONLY from our own origin. The X-App-Session and
   X-App-Serial headers used to go to any address, so a foreign server
   only had to allow the preflight to get the token. And the foreign
   response was inserted with innerHTML on top. If I am told to load
   something, it is from our own server. */
Fw.fragment = function (url) {
    var abs;
    try { abs = new URL(url, location.href); }
    catch (e) { Fw.error(Fw.t('Invalid fragment address')); return Promise.resolve(''); }
    if (abs.origin !== location.origin) {
        Fw.error(Fw.t('Fragment from a foreign origin refused ({origin})', { origin: abs.origin }));
        return Promise.resolve('');
    }
    return fetch(abs.href, { headers: Fw.headers(), credentials: 'same-origin' })
        .then(function (r) {
            if (!r.ok) throw new Error(Fw.t('HTTP {status} while loading {url}', { status: r.status, url: url }));
            return r.text();
        })
        .catch(function (e) { Fw.error(e.message); return ''; });
};

/* Empties a window. The same as the html operation with empty content,
   just without a trip to the server — for purely client-side closing
   of a component. */
Fw.clear = function (sel) {
    Fw.nodes(sel).forEach(function (el) { Fw.setHtml(el, ''); });
};

/* ---------------------------------------------------------- EVENTS */

/* Parses "#?function=aaa&x=1" as well as "function=aaa&x=1". */
Fw.parseTarget = function (s) {
    s = String(s || '');
    var i = s.indexOf('?');
    s = (i >= 0) ? s.slice(i + 1) : s.replace(/^#/, '');
    var p = new URLSearchParams(s), out = { fn: p.get('function') || '', params: {} };
    p.forEach(function (v, k) { if (k !== 'function') out.params[k] = v; });
    return out;
};

/* data-busy="text" — an overlay for the duration of the request. This
   needs NEITHER the server NOR push: the browser itself knows it sent
   something and is waiting. It covers the most common case ("please
   wait, assembling data") without a single extra line in the BFF and
   without any infrastructure.

   The busy operation is for the other case: progress that ONLY the
   server knows — percent, phases, counts. That has to be pushed.

   The target is data-busy-sel, otherwise main. Cleanup happens in the
   dispatcher when the response reaches the window; state=off after the
   promise is only a safety net for when the response targets elsewhere
   or the request fails. */
function busyWhile(el, promise) {
    if (!el.hasAttribute('data-busy')) return promise;
    var sel = el.getAttribute('data-busy-sel') || 'main';
    Fw.busy(sel, { text: el.getAttribute('data-busy') || 'Pracuji…' });
    var off = function () { Fw.busy(sel, { state: 'off' }); };
    if (promise && promise.then) promise.then(off, off);
    return promise;
}

Fw.bind = function () {
    /* Delegation on document: survives any redraw, nothing is rebound. */
    document.addEventListener('click', function (ev) {
        var el = ev.target.closest && ev.target.closest('[data-fw]');
        if (!el || el.tagName === 'FORM') return;
        /* Ctrl/Cmd/Shift/Alt or a button other than left: the user wants a
           new tab or window, let the browser do it. The new tab opens as
           an external link — it opens a screen from the fw_route() list,
           never performs an action. */
        if (ev.ctrlKey || ev.metaKey || ev.shiftKey || ev.altKey || ev.button) return;
        ev.preventDefault();
        /* data-confirm="text" — a question before sending. An empty value
           uses a generic text. */
        if (el.hasAttribute('data-confirm')
            && !confirm(el.getAttribute('data-confirm') || Fw.t('Really perform this action?'))) return;
        var t = Fw.parseTarget(el.getAttribute('href') || el.getAttribute('data-fw'));
        if (!t.fn) { Fw.warn('data-fw without function'); return; }
        busyWhile(el, Fw.send(t.fn, t.params, { history: true }));
    });

    document.addEventListener('submit', function (ev) {
        var f = ev.target.closest && ev.target.closest('form[data-fw]');
        if (!f) return;
        ev.preventDefault();
        if (f.hasAttribute('data-confirm')
            && !confirm(f.getAttribute('data-confirm') || 'Opravdu odeslat?')) return;
        var t  = Fw.parseTarget(f.getAttribute('action') || f.getAttribute('data-fw'));
        var fd = new FormData(f);                       // zadarmo funguje i <input type=file>
        for (var k in t.params) if (!fd.has(k)) fd.set(k, t.params[k]);
        busyWhile(f, Fw.send(t.fn, fd, { history: false }));   // POST does not go into history
    });

    /* An element with data-fw-sync sends its value to the other windows.
       It is transport, not application logic, so it belongs here.
       Only value and text: both are in the default access.broadcast.
       Whatever else a project wants to send, it sends with its own
       listener. */
    document.addEventListener('input', function (ev) {
        var el = ev.target;
        if (!el.id || !el.matches || !el.matches('[data-fw-sync]')) return;
        Fw.broadcast([
            { op: 'value', sel: '#' + el.id,          value: el.value },
            { op: 'text',  sel: '#' + el.id + '_out', content: el.value }
        ]);
    });

    /* An element with data-fw-submit submits its form on change.
       Beware: form.submit() does NOT fire the submit event, and the
       delegated listener would not see it — hence requestSubmit(). */
    document.addEventListener('change', function (ev) {
        var el = ev.target;
        if (!el.matches || !el.matches('[data-fw-submit]')) return;
        var f = el.closest('form[data-fw]');
        if (!f) return;
        if (f.requestSubmit) f.requestSubmit();
        else f.dispatchEvent(new Event('submit', { bubbles: true, cancelable: true }));
    });

    /* An element with data-fw-clear="selector" empties the target window
       without a trip to the server. That is how a component in the
       overlay is closed: closing a dialog is client state, not
       application state, and a round trip just for an empty div would be
       pointless. It goes the same way as the html operation, so tooltips
       inside are cleaned up as well (see beforeReplace). */
    document.addEventListener('click', function (ev) {
        var el = ev.target.closest && ev.target.closest('[data-fw-clear]');
        if (!el) return;
        ev.preventDefault();
        Fw.clear(el.getAttribute('data-fw-clear'));
    });

    /* Escape closes a window that registered for it. */
    document.addEventListener('keydown', function (ev) {
        if (ev.key !== 'Escape') return;
        var el = document.querySelector('[data-fw-esc]');
        if (el) Fw.clear(el.getAttribute('data-fw-esc'));
    });

    global.addEventListener('popstate', function (ev) {
        var s = ev.state && ev.state.fw;
        if (s) Fw.send(s.fn, s.params, { history: false });
    });
};

/* ---------------------------------------------------------- SERIAL */

/* Persistent identification of the installation. localStorage -> cookie -> generate. */
Fw.getSerial = function () {
    var K = 'fw_serial', v = null;
    try { v = localStorage.getItem(K); } catch (e) {}
    if (!v) v = Fw.cookie(K);
    if (!v) {
        if (global.crypto && crypto.randomUUID) v = crypto.randomUUID();
        else if (global.crypto && crypto.getRandomValues) {
            var a = new Uint8Array(16); crypto.getRandomValues(a);
            v = Array.prototype.map.call(a, function (b) { return ('0' + b.toString(16)).slice(-2); }).join('');
        } else v = 'r' + Date.now().toString(36) + Math.random().toString(36).slice(2);
    }
    try { localStorage.setItem(K, v); } catch (e) {}
    Fw.cookie(K, v, 3650);
    return v;
};

Fw.cookie = function (k, v, days) {
    if (v === undefined) {
        var m = ('; ' + document.cookie).split('; ' + k + '=');
        return m.length === 2 ? decodeURIComponent(m.pop().split(';').shift()) : null;
    }
    var d = new Date(Date.now() + days * 864e5);
    document.cookie = k + '=' + encodeURIComponent(v) + '; expires=' + d.toUTCString() +
                      '; path=/; SameSite=Lax';
};

/* --------------------------------------------------------- MESSAGES */

/* The only place that reports to the user. A project can override it
   (see app2.js and Bootstrap toasts). */
Fw.notify = function (kind, msg) {
    (kind === 'error' ? console.error : console.log)('[fw] ' + kind + ': ' + msg);
    var box = document.getElementById('fw_error');
    if (!box) { if (kind === 'error') alert(msg); return; }
    box.className = 'fw-note fw-note-' + kind;
    box.textContent = msg;
    box.style.display = 'block';
    clearTimeout(Fw._et);
    Fw._et = setTimeout(function () { box.style.display = 'none'; }, kind === 'error' ? 8000 : 4000);
};

Fw.error = function (msg) { Fw.notify('error', msg); };

/* ------------------------------------------------------- TRANSLATION */

/* User-facing texts are in English in the code and are themselves the
   translation key. The other languages are in fw-texts.js, by language:
       Fw.texts.cs['Invalid server response'] = 'Neplatná odpověď serveru';
   Fw.lang is the language: Fw.init({ lang }) or <html lang>. It goes to
   the server with every request as fw_lang, so the server's messages speak
   the same language. A missing translation is shown in English. {name} is
   replaced from v. */
Fw.texts = Fw.texts || {};
Fw.lang  = '';
Fw.setLang = function (l) { Fw.lang = String(l || '').toLowerCase().split(/[-_]/)[0]; };
Fw.t = function (s, v) {
    var tab = Fw.texts[Fw.lang] || {};
    var t = Object.prototype.hasOwnProperty.call(tab, s) ? tab[s] : s;
    return v ? t.replace(/\{(\w+)\}/g, function (m, k) { return v[k] !== undefined ? String(v[k]) : m; }) : t;
};

Fw.warn  = function (msg)       { if (Fw.cfg.debug) console.warn('[fw] ' + msg); };
Fw.debug = function (msg, data) {
    if (!Fw.cfg.debug) return;
    if (data === undefined) console.log('[fw] ' + msg); else console.log('[fw] ' + msg, data);
};

/* ---------------------------------------------------------- HELPERS */

Fw.toFormData = function (o) {
    var fd = new FormData();
    for (var k in o) if (Object.prototype.hasOwnProperty.call(o, k)) fd.set(k, o[k]);
    return fd;
};
Fw.fromFormData = function (fd) {
    var o = {};
    fd.forEach(function (v, k) { if (typeof v === 'string' && k !== 'function') o[k] = v; });
    return o;
};

/* ------------------------------------------------------------- INIT */

Fw.init = function (cfg) {
    for (var k in cfg) Fw.cfg[k] = cfg[k];

    /* Up to 1.6.1 the BFF address was passed as cfg.api. That was confusing:
       in a three-tier app, api is the data layer the browser never calls.
       The old key is still accepted so existing frontends need not be
       rewritten; in new code write bff. */
    if (cfg && cfg.api && !cfg.bff) Fw.cfg.bff = cfg.api;

    /* Language: explicitly, or the page's <html lang>. */
    Fw.setLang(Fw.cfg.lang || document.documentElement.lang);

    /* Extending the access table. Written as a DIFFERENCE from the default,
       not as a full list: if an installation listed all commands, the
       next release with a new command would silently leave it out.
       Belongs in that installation's config.js — tightening is the
       deployer's decision. The safe default lives in the framework so
       that a missing configuration does not open the door. */
    ['access', 'accessSigned'].forEach(function (nm) {
        var d = cfg && cfg[nm];
        if (!d) return;
        Object.keys(d).forEach(function (t) { Fw[nm][t] = d[t]; });
        delete Fw.cfg[nm];
    });

    Fw.serial = Fw.getSerial();

    /* The error frame must not hang empty after start. */
    var box = document.getElementById('fw_error');
    if (box) { box.textContent = ''; box.style.display = 'none'; }

    /* Window channel: by default per application DIRECTORY. Another domain
       is separate by itself (BroadcastChannel does not cross origins);
       within a domain the directory decides — /app/ and /app/index.html
       are the same app and one channel. Two pages in one directory
       (app1.html, app2.html) share the channel, even with the same
       element ids; whoever does not want that gives them cfg.channel.
       cfg.channel=false turns the channel off. */
    if (Fw.cfg.channel !== false)
        Fw.openChannel(Fw.cfg.channel || ('fw:' + location.pathname.replace(/[^\/]*$/, '')));
    try {
        var k = Fw.storeKey();
        Fw.session = localStorage.getItem(k) || null;
        /* Migration from releases up to 1.6.3, where the key was global. It is
           taken over once and the old one discarded, so the rename does not
           log everyone out. Once it has served, remove the whole block. */
        if (!Fw.session) {
            var oldSession = localStorage.getItem('fw_session');
            if (oldSession) { Fw.session = oldSession; localStorage.setItem(k, oldSession); }
        }
        localStorage.removeItem('fw_session');
    } catch (e) {}
    Fw.busyStyle();
    Fw.bind();
    Fw.debug('init, serial=' + Fw.serial + ', session=' + (Fw.session ? 'ano' : 'ne'));

    /* Where to return after start.

       Start is ALWAYS index: only it draws the app frame (menu, bar),
       verifies the login and subscribes to push. A screen alone draws
       only #main — sent directly after a reload, the menu would stay
       empty and a logged-out user would get 401 instead of the login.

       Where to go is therefore only ATTACHED as the fw_route parameter
       and the server decides (fw_route() in fw.inc, screens listed in
       the BFF). A BFF that does not read fw_route behaves as before —
       the start screen.

       restore — after a reload or returning to the tab, the address from
       history.state. The server wrote it with the history command, it is
       always a screen.
       deepLinks — an external link has no state, only a hash; anyone can
       write it, but since the server decides from its list, no action
       is performed. */
    var st = Fw.cfg.restore && history.state && history.state.fw, route = '';
    if (st && st.fn) {
        var q = new URLSearchParams(); q.set('function', st.fn);
        for (var pk2 in (st.params || {})) q.set(pk2, st.params[pk2]);
        route = q.toString();
    } else if (Fw.cfg.deepLinks && Fw.parseTarget(location.hash).fn) {
        route = location.hash.replace(/^#\??/, '');
    }
    return Fw.send('index', route ? { fw_route: route } : {}, { history: 'replace' });
};

global.Fw = Fw;
})(window);
