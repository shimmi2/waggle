/* =====================================================================
 *  fw-chat.js — chat with the agent, browser side (optional)
 *  https://github.com/shimmi2/waggle
 *
 *  Copyright 2026 Tomáš Šimek
 *  SPDX-License-Identifier: Apache-2.0
 *  Full licence text: the LICENSE file, or
 *  http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Loaded after fw-agent.js. Described in docs/en/18-chat.md. Neither look
 *  nor HTML is here, the project supplies them; the code finds elements
 *  by attributes:
 *
 *    data-fw-chat                      the whole chat
 *    data-fw-chat-toggle="open|big|debug"   switch (button, checkbox)
 *    data-fw-chat-log                  where messages go; needs an id
 *    form data-fw-chat-form            with <textarea name="message">
 *    data-fw-chat-do="stop|new"        stop, new conversation
 *    data-fw-chat-context              context usage is written here, "45k/256k"
 *
 *  It gives back the classes fw-chat-open and fw-chat-big (on <body>),
 *  fw-chat-debug and data-status="idle|running|waiting" (on the chat).
 *
 *  Settings:  Fw.init({ …, chat: { first_chat_prompt: '…{user_prompt}…{__ai_info}',
 *                                  next_chat_prompt:  '…' } })
 * ===================================================================== */
(function (global) {
'use strict';

var Fw = global.Fw, A = Fw && Fw.agent;
if (!A) { console.error('[fw-chat] load fw.js and fw-agent.js first'); return; }

var KEY = 'fw_chat', DEFAULT_PROMPT = '{user_prompt}\n{__ai_info}';
var C = Fw.chat = { id: '', n: 0, status: 'idle', context: 0, limit: 0 };   // id 'new' = start a new one
var st = { open: false, big: false, debug: false };   // what survives a reload, per tab
var typed = '', ctl = null, attempt = 0, timer = 0, loaded = false;

try {
    var saved = JSON.parse(sessionStorage.getItem(KEY) || '{}') || {};
    for (var k in st) st[k] = !!saved[k];
    C.id = typeof saved.id === 'string' ? saved.id : '';
} catch (e) {}
function save() {
    try { sessionStorage.setItem(KEY, JSON.stringify({ open: st.open, big: st.big, debug: st.debug, id: C.id })); } catch (e) {}
}

function chat() { return document.querySelector('[data-fw-chat]'); }
function log()  { var c = chat(); return c && c.querySelector('[data-fw-chat-log]'); }
function field() { var c = chat(); return c && c.querySelector('[data-fw-chat-form] textarea'); }

/* By 1024, the way model context sizes are stated: 262144 is "256k". */
function kilo(n) { return n < 1024 ? String(n) : Math.round(n / 1024) + 'k'; }

function render() {
    var c = chat(), b = document.body.classList;
    b.toggle('fw-chat-on',   !!c);
    b.toggle('fw-chat-open', !!c && st.open);
    b.toggle('fw-chat-big',  !!c && st.open && st.big);
    if (!c) return;
    c.classList.toggle('fw-chat-debug', st.debug);
    c.setAttribute('data-status', C.status);
    var t = c.querySelector('[data-fw-chat-context]');
    if (t) t.textContent = C.context ? kilo(C.context) + (C.limit ? '/' + kilo(C.limit) : '') : '';
    c.querySelectorAll('[data-fw-chat-toggle]').forEach(function (e) {
        var isOn = st[e.getAttribute('data-fw-chat-toggle')];
        if (e.type === 'checkbox') e.checked = isOn; else e.setAttribute('aria-expanded', isOn ? 'true' : 'false');
    });
}
/* Stays at the last message until the user scrolls up. The position is
   taken from scrolling: after a message is inserted it is too late, the
   log is longer. */
var atBottom = true;
function toBottom() { atBottom = true; var l = log(); if (l) l.scrollTop = l.scrollHeight; }
document.addEventListener('scroll', function (ev) {
    var l = ev.target;
    if (l === log()) atBottom = l.scrollHeight - l.scrollTop - l.clientHeight < 40;
}, true);

/* ---------------------------------------------------------- CONNECTION */

/* At most one read runs. A new one cuts the old one. */
function newRead() {
    clearTimeout(timer);
    if (ctl) ctl.abort();
    ctl = global.AbortController ? new AbortController() : null;
    return { history: false, agent: true, quiet: true, signal: ctl ? ctl.signal : undefined };
}
/* The connection ended but the agent did not? Reconnect, with a growing pause. */
function watch(promise, mine) {
    return promise.then(function () {
        if (mine !== ctl || C.status !== 'running') return;
        if (++attempt > 6) { C.status = 'idle'; render(); Fw.error(Fw.t('Connection to the agent was lost.')); return; }
        timer = setTimeout(function () { C.read(C.n); }, Math.min(15000, 500 * Math.pow(2, attempt)));
    });
}

/* Reads the progress from event `from`. It reads by itself (after F5,
   after a click in a dialog), hence __agentic: it must not extend the
   session. */
C.read = function (from) {
    if (C.id === 'new' || !chat() || !Fw.session) return;
    var o = newRead(), mine = ctl;
    C.n = from;
    loaded = true;
    return watch(Fw.send('waggle_chat_read', { chat: C.id, from: from, debug: st.debug ? '1' : '',
                                                waggle_caller: A.caller, __agentic: '1' }, o), mine);
};

/* The user's question. The chat shows their text; the model gets the
   text from the template. */
C.send = function (text) {
    text = String(text || '').trim();
    if (!text || C.status === 'running') return;
    var id = C.id === 'new' ? '' : C.id, c = Fw.cfg.chat || {};
    var template = (id ? c.next_chat_prompt : c.first_chat_prompt) || DEFAULT_PROMPT;
    var values = { '{user_prompt}': text, '{__ai_info}': Fw.aiInfo() };
    /* In one pass: whatever the user writes is not expanded again. */
    var prompt = template.replace(/\{user_prompt\}|\{__ai_info\}/g, function (x) { return values[x]; });
    var o = newRead(), mine = ctl;
    o.quiet = false;
    attempt = 0;
    loaded = true;
    typed = text;
    return watch(A.ask('waggle_chat_send', { chat: id, message: text, prompt: prompt, from: id ? C.n : 0,
                                              debug: st.debug ? '1' : '' }, true, o), mine);
};

/* Server: where we are. May come only in a response to our request. */
Fw.register('chat', function (c) {
    if (c.id === '') C.context = 0;
    if (c.context) { C.context = c.context; C.limit = c.limit; }
    if (c.id !== undefined) { C.id = c.id; save(); }
    if (c.n  !== undefined) { if (c.n > C.n) attempt = 0; C.n = c.n; }
    if (c.status) C.status = c.status;
    /* The field is cleared only once the server accepted the message. */
    if (c.sent && field() && field().value.trim() === typed) field().value = '';
    render();
    if (atBottom || c.sent) toBottom();
});

/* ------------------------------------------------------------- CONTROLS */

function toggle(what, isOn) {
    st[what] = isOn === undefined ? !st[what] : isOn;
    save();
    render();
    if (what === 'debug') { if (st.open) C.read(0); return; }
    if (what !== 'open' || !st.open) return;
    if (!loaded) C.read(0);
    else if (C.status !== 'idle') C.read(C.n);
    toBottom();
    if (field()) field().focus();
}
C.toggle = toggle;

C.fresh = function () {
    if (C.status === 'running') C.stop();
    newRead();
    C.id = 'new'; C.n = 0; C.status = 'idle'; C.context = 0;
    save();
    var l = log();
    if (l) Fw.setHtml(l, '');
    render();
    if (field()) field().focus();
};
C.stop = function () {
    if (C.id && C.id !== 'new') Fw.send('waggle_chat_stop', { chat: C.id }, { history: false, agent: true });
};

document.addEventListener('click', function (ev) {
    var t = ev.target.closest && ev.target.closest('[data-fw-chat-toggle],[data-fw-chat-do]');
    if (!t || t.type === 'checkbox') return;
    ev.preventDefault();
    if (t.hasAttribute('data-fw-chat-toggle')) toggle(t.getAttribute('data-fw-chat-toggle'));
    else if (t.getAttribute('data-fw-chat-do') === 'new') C.fresh(); else C.stop();
});
document.addEventListener('change', function (ev) {
    var t = ev.target;
    if (t.matches && t.matches('input[type=checkbox][data-fw-chat-toggle]')) toggle(t.getAttribute('data-fw-chat-toggle'), t.checked);
});
document.addEventListener('submit', function (ev) {
    if (!ev.target.matches('[data-fw-chat-form]')) return;
    ev.preventDefault();
    C.send(field().value);
});
/* Enter sends, Shift+Enter is a new line. Not while composing (IME). */
document.addEventListener('keydown', function (ev) {
    if (ev.key !== 'Enter' || ev.shiftKey || ev.isComposing || ev.target !== field()) return;
    ev.preventDefault();
    C.send(field().value);
});

/* The user decided in a dialog, and that woke the sleeping agent. */
Fw.on('agentDecided', function () { if (st.open && C.status === 'waiting') { attempt = 0; C.read(C.n); } });

/* The server drew (or removed) the chat. */
Fw.on('afterReplace', function () {
    var c = chat();
    if (c && !c.fwChat) {
        c.fwChat = true;
        loaded = false;
        if (st.open) C.read(0);
    }
    render();
});
/* Logged in or out: the conversation belonged to someone else. */
Fw.guards.push(function (cmd) {
    if (cmd.op !== 'session' || (cmd.value || null) === Fw.session) return;
    newRead();
    C.id = ''; C.n = 0; C.status = 'idle'; C.context = 0; st.open = false; loaded = false;
    save();
    render();
});

})(window);
