/* =====================================================================
 *  fw-agent.js — agent messages and their confirmation (optional)
 *  https://github.com/shimmi2/waggle
 *
 *  Copyright 2026 Tomáš Šimek
 *  SPDX-License-Identifier: Apache-2.0
 *  Full licence text: the LICENSE file, or
 *  http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Loaded after fw.js. The contract is in docs/en/16-agent-protocol.md,
 *  this is only the implementation:
 *
 *    green dialog   the agent wants to DRAW. Queue in the browser.
 *    red dialog     the agent wants to CHANGE DATA. The server decides;
 *                   only the list of ids the user saw and confirmed
 *                   goes from here.
 *
 *  Settings:  Fw.init({ …, agent: { approveMin: 10, denyMin: 10 } })
 *  Look:      override the .fw-agent* classes, or replace Fw.agent.show/hide.
 * ===================================================================== */
(function (global) {
'use strict';

var Fw = global.Fw;
if (!Fw) { console.error('[fw-agent] load fw.js first'); return; }

var A = Fw.agent = {
    unlocked: false,      // the user has just asked; the green dialog is skipped
    caller:   '',         // id of this tab
    blocks:   {}
};

function cfg(k, def) {
    var c = Fw.cfg.agent;
    return c && c[k] !== undefined ? c[k] : def;
}
function minutes(k) { return cfg(k, 10) * 60000; }

/* ------------------------------------------------------------------ TAB */

/* sessionStorage survives a reload, but "Duplicate tab" copies it — two
   tabs would then have the same id. So it is taken over only on reload. */
function store(k, v) {
    try {
        if (v === undefined) return sessionStorage.getItem(k);
        sessionStorage.setItem(k, v);
    } catch (e) {}
    return null;
}
(function () {
    var nav = global.performance && performance.getEntriesByType
            ? performance.getEntriesByType('navigation')[0] : null;
    var id = nav && (nav.type === 'reload' || nav.type === 'back_forward') ? store('fw_agent_caller') : null;
    if (!id && global.crypto && crypto.getRandomValues)
        id = Array.prototype.map.call(crypto.getRandomValues(new Uint8Array(16)), function (b) {
            return ('0' + b.toString(16)).slice(-2);
        }).join('');
    A.caller = id || '';
    store('fw_agent_caller', A.caller);
})();

/* Last seen seq for each mcp_session — a repeated message is dropped. */
var seqs = {};
try { seqs = JSON.parse(store('fw_agent_seq') || '{}') || {}; } catch (e) {}

/* ---------------------------------------------------------------- SENDING */

/* A question for the agent. Adds the tab id so the answer comes back
   here, and unlocks drawing. A link or form with the data-fw-agent
   attribute does the same; data-fw-agent="0" sends the id but does not
   unlock. */
A.ask = function (fn, params, unlock, opts) {
    var body = params instanceof FormData ? params : Fw.toFormData(params || {});
    body.set('waggle_caller', A.caller);
    var p = Fw.send(fn, body, opts || { history: false, agent: true });
    A.unlocked = unlock !== false;
    return p;
};

/* Any other request means the user started doing something else. */
Fw.on('beforeSend', function (i) { if (!i.opts.agent) A.unlocked = false; });

function submitTo(el, ev, t, fd) {
    ev.preventDefault();
    ev.stopImmediatePropagation();       // so that data-fw does not send it again
    for (var k in t.params) if (!fd.has(k)) fd.set(k, t.params[k]);
    A.ask(t.fn, fd, el.getAttribute('data-fw-agent') !== '0');
}
document.addEventListener('click', function (ev) {
    var el = ev.target.closest && ev.target.closest('[data-fw-agent]');
    if (!el || el.tagName === 'FORM' || ev.ctrlKey || ev.metaKey || ev.shiftKey || ev.altKey || ev.button) return;
    submitTo(el, ev, Fw.parseTarget(el.getAttribute('href')), new FormData());
}, true);
document.addEventListener('submit', function (ev) {
    var f = ev.target.closest && ev.target.closest('form[data-fw-agent]');
    if (f) submitTo(f, ev, Fw.parseTarget(f.getAttribute('action')), new FormData(f));
}, true);

/* Report to the server. auto = it showed by itself, the user did
   nothing — such a report must not extend the session. */
function report(what, b, kind, extra) {
    var p = { mcp_session: b.mcp, block: b.id, kind: kind };
    for (var k in extra) p[k] = extra[k];
    if (p.auto) p.__agentic = '1';
    return Fw.send('waggle_agent_batch_' + what, p, { history: false, agent: true });
}

/* Push (re)connected: after F5 or a sleeping laptop, the dialogs that
   were waiting are lost. The server sends them again. Only a tab that
   has already received something from the agent asks. */
Fw.on('pushOpen', function () {
    if (!A.caller || !Object.keys(seqs).length) return;
    Fw.send('waggle_agent_attach', { waggle_caller: A.caller, __agentic: '1' }, { history: false, agent: true });
});

/* --------------------------------------------------------------- RECEIVING */

Fw.onAgent = function (m, ctx) {
    if (m.v !== 2 || typeof m.mcp_session !== 'string' || !m.mcp_session || !(m.seq > 0)) {
        Fw.warn('agent: invalid message'); return;
    }
    /* The session expired. It concerns all tabs, so it comes before the
       caller filter. Push is not trusted — the message only says to ask
       the server, and only its answer logs out. */
    var forAll = m.expired === true;
    if (!forAll && m.caller !== A.caller) { Fw.debug('agent: message for another tab'); return; }

    if (m.seq <= (seqs[m.mcp_session] || 0)) { Fw.warn('agent: repeated message ' + m.seq); return; }
    seqs[m.mcp_session] = m.seq;
    store('fw_agent_seq', JSON.stringify(seqs));

    if (forAll) {
        Fw.send('waggle_agent_session', { mcp_session: m.mcp_session, __agentic: '1' },
                { history: false, agent: true });
        return;
    }
    if (!!m.block + !!m.cmds + !!m.step !== 1) { Fw.warn('agent: expected block, cmds or step'); return; }

    var id = m.block ? m.block.id : m['in'], klic = m.mcp_session + '|' + id, b = A.blocks[klic];

    if (m.block) {
        if (typeof id !== 'string' || !id) { Fw.warn('agent: block without id'); return; }
        if (!b) b = A.blocks[klic] = { key: klic, id: id, mcp: m.mcp_session, queue: [], steps: [],
                                       okUntil: 0, denyUntil: 0 };
        b.name = m.block.name; b.description = m.block.description; b.audit = m.block.audit;
        draw(b);
        return;
    }
    if (!b) { Fw.warn('agent: unknown block ' + id); return; }
    if (m.cmds) onDraw(b, m, ctx); else onStep(b, m);
};

/* ---------------------------------------------------------------- DRAWING */

var chain = Promise.resolve();
function runAll(items) {
    items.forEach(function (x) {
        chain = chain.then(function () { return Fw.dispatch({ cmds: x.cmds }, x.ctx); })
                   .catch(function (e) { Fw.warn('agent: ' + e.message); });
    });
}

function onDraw(b, m, ctx) {
    var now = Date.now(), x = { cmds: m.cmds, ctx: ctx, seq: m.seq, id: m.id };
    if (!Array.isArray(m.cmds)) { Fw.warn('agent: cmds is not an array'); return; }
    /* After a reconnect the server resends what is waiting; what is already here I do not want twice. */
    if (m.id && b.queue.some(function (q) { return q.id === m.id; })) return;
    if (A.unlocked || b.okUntil > now) {
        runAll([x]);
        report('ok', b, 'view', { seq: m.seq, auto: '1' });
        return;
    }
    if (b.denyUntil > now) { report('deny', b, 'view', { seq: m.seq, auto: '1', reason: 'rejected earlier' }); return; }
    if (b.queue.length >= cfg('queueMax', 100)) { Fw.warn('agent: queue full'); return; }
    b.queue.push(x);
    draw(b);
}

function onStep(b, m) {
    var s = m.step;
    if (typeof s.id !== 'string' || !/^[A-Za-z0-9_-]+$/.test(s.id)) { Fw.warn('agent: step without id'); return; }
    if (b.steps.some(function (x) { return x.id === s.id; })) return;
    b.steps.push(s);
    draw(b);
}

/* The user's decision. ids = what was visible in the dialog at the click. */
A.decide = function (b, kind, yes, reason, ids) {
    if (kind === 'view') {
        var queue = b.queue, seq = queue.length ? queue[queue.length - 1].seq : 0;
        b.queue = [];
        b.okUntil   = yes ? Date.now() + minutes('approveMin') : 0;
        b.denyUntil = yes ? 0 : Date.now() + minutes('denyMin');
        if (yes) runAll(queue);
        draw(b);
        return report(yes ? 'ok' : 'deny', b, 'view', { seq: seq, reason: reason || '' }).then(decided);
    }
    b.steps = b.steps.filter(function (s) { return ids.indexOf(s.id) < 0; });
    draw(b);
    return report(yes ? 'ok' : 'deny', b, 'step', { steps: ids.join(','), reason: reason || '' }).then(decided);
};
/* The server knows about the decision now, and if the agent was waiting for it, it woke it up. */
function decided() { Fw.emit('agentDecided'); }

/* Login and logout alike: whatever was waiting belonged to someone else. */
A.reset = function () {
    for (var k in A.blocks) { A.hide(k + '|view'); A.hide(k + '|step'); }
    A.blocks = {};
    A.unlocked = false;
};
Fw.guards.push(function (cmd) { if (cmd.op === 'session') A.reset(); });

/* ----------------------------------------------------------------- DIALOG */

function draw(b) {
    ['view', 'step'].forEach(function (kind) {
        var pending = kind === 'view' ? b.queue : b.steps, k = b.key + '|' + kind;
        if (pending.length) A.show(k, b, kind); else A.hide(k);
    });
}

function h(tag, cls, text) {
    var e = document.createElement(tag);
    if (cls) e.className = cls;
    if (text !== undefined && text !== null) e.textContent = String(text);   // textContent: the model writes this
    return e;
}

/* :where() has zero specificity, so anything from the project wins. */
function addStyle() {
    if (document.getElementById('fw_agent_style')) return;
    var s = h('style', '',
      ':where(#fw_agent){position:fixed;right:1rem;bottom:1rem;z-index:2000;display:flex;flex-direction:column;'
    + 'gap:.75rem;width:min(24rem,calc(100vw - 2rem));max-height:calc(100vh - 2rem);overflow:auto}'
    + ':where(.fw-agent){--fw-agent-c:#198754;background:#fff;color:#212529;border:1px solid #dee2e6;'
    + 'border-left:.35rem solid var(--fw-agent-c);border-radius:.4rem;padding:.8rem 1rem;'
    + 'box-shadow:0 .4rem 1.4rem rgba(0,0,0,.18);font-size:.92rem}'
    + ':where(.fw-agent-step){--fw-agent-c:#dc3545}'
    + ':where(.fw-agent-kind){color:var(--fw-agent-c);font-size:.8rem;font-weight:600}'
    + ':where(.fw-agent-name){font-weight:600;font-size:1rem}'
    + ':where(.fw-agent-audit){border:1px solid currentColor;border-radius:.3rem;padding:.3rem .5rem;margin:.4rem 0}'
    + ':where(.fw-agent ul){margin:.4rem 0;padding-left:1.1rem}'
    + ':where(.fw-agent pre){white-space:pre-wrap;overflow-wrap:anywhere;font-size:.78rem;margin:.3rem 0;max-height:10rem;overflow:auto}'
    + ':where(.fw-agent-check){color:#198754;font-size:.8rem}'
    + ':where(.fw-agent-foot){display:flex;flex-wrap:wrap;gap:.5rem;margin-top:.6rem}'
    + ':where(.fw-agent-reason){flex:1 1 8rem;min-width:0;padding:.3rem .5rem;border:1px solid #ced4da;border-radius:.3rem;font:inherit}'
    + ':where(.fw-agent button){padding:.3rem .8rem;border:1px solid #ced4da;border-radius:.3rem;background:#fff;color:inherit;font:inherit;cursor:pointer}'
    + ':where(.fw-agent button.fw-agent-ok){background:var(--fw-agent-c);border-color:var(--fw-agent-c);color:#fff}'
    + ':where(.fw-agent button:disabled){opacity:.45;cursor:default}');
    s.id = 'fw_agent_style';
    document.head.appendChild(s);
}

var cards = {};       // key -> { el, ids }

A.show = function (k, b, kind) {
    addStyle();
    var corner = document.getElementById('fw_agent');
    if (!corner) { corner = h('div'); corner.id = 'fw_agent'; document.body.appendChild(corner); }

    var T = { ok: Fw.t('OK'), deny: Fw.t('Reject'), reason: Fw.t('Why not? (optional)'),
              detail: Fw.t('Details'), checked: Fw.t('check passed'),
              view: Fw.t('The agent wants to change the screen'),
              step: Fw.t('The agent wants to change data') }, d = cards[k];
    if (!d) {
        d = cards[k] = { el: h('div', 'fw-agent fw-agent-' + kind), body: h('div'), ids: [] };
        d.el.setAttribute('role', 'region');
        d.el.setAttribute('aria-live', kind === 'step' ? 'assertive' : 'polite');
        d.el.setAttribute('aria-label', T[kind]);
        /* The footer is created once. If it were redrawn with every added
           step, the user would lose a half-written reason. */
        var foot = h('div', 'fw-agent-foot');
        d.reason = h('input', 'fw-agent-reason');
        d.reason.placeholder = T.reason;
        d.reason.maxLength = 500;
        d.ok = h('button', 'fw-agent-ok', T.ok);
        var no = h('button', 'fw-agent-deny', T.deny);
        d.ok.type = no.type = 'button';
        d.ok.onclick = function () { A.decide(d.b, kind, true,  d.reason.value, d.ids); };
        no.onclick   = function () { A.decide(d.b, kind, false, d.reason.value, d.ids); };
        d.reason.onkeydown = function (ev) { if (ev.key === 'Enter') no.onclick(); };
        foot.appendChild(d.reason); foot.appendChild(d.ok); foot.appendChild(no);
        d.el.appendChild(d.body); d.el.appendChild(foot);
        corner.appendChild(d.el);
    }
    d.b = b;

    var ids = kind === 'step' ? b.steps.map(function (s) { return s.id; }) : [];
    /* A step was added to a dialog already shown: it cannot be confirmed
       for a moment, so nobody clicks on something that just popped up
       under their finger. */
    if (d.ids.length && ids.length > d.ids.length) {
        d.ok.disabled = true;
        clearTimeout(d.timer);
        d.timer = setTimeout(function () { d.ok.disabled = false; }, 500);
    }
    d.ids = ids;

    var t = d.body, wasOpen = !!t.querySelector('details[open]');
    t.textContent = '';
    t.appendChild(h('div', 'fw-agent-kind', T[kind]));
    t.appendChild(h('div', 'fw-agent-name', b.name || ''));
    if (b.audit) t.appendChild(h('div', 'fw-agent-audit', b.audit));
    if (b.description) t.appendChild(h('div', 'fw-agent-desc', b.description));

    var det = h('details'), pre = h('pre');
    det.open = wasOpen;
    det.appendChild(h('summary', '', T.detail));
    if (kind === 'step') {
        var ul = h('ul');
        b.steps.forEach(function (s) {
            var li = h('li', '', s.description || s.tool);
            if (s.check === 'ok') li.appendChild(h('span', 'fw-agent-check', ' ✓ ' + T.checked));
            if (s.audit) li.appendChild(h('div', 'fw-agent-audit', s.audit));
            ul.appendChild(li);
        });
        t.appendChild(ul);
        pre.textContent = b.steps.map(function (s) { return s.tool + ' ' + JSON.stringify(s.args || {}); }).join('\n');
    } else {
        pre.textContent = b.queue.map(function (x) {
            return x.cmds.map(function (c) { return c.op + (c.sel ? ' → ' + c.sel : ''); }).join('\n');
        }).join('\n');
    }
    det.appendChild(pre);
    t.appendChild(det);
};

A.hide = function (k) {
    var d = cards[k];
    if (!d) return;
    clearTimeout(d.timer);
    d.el.remove();
    delete cards[k];
};

})(window);
