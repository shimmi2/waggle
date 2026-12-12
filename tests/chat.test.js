/* Tests of fw-chat.js and the ai_info command (docs/18). Run:
     npm i jsdom && node tests/chat.test.js   */
const fs = require('fs'), path = require('path'), assert = require('assert');
const { webcrypto } = require('crypto');
const { JSDOM } = require('jsdom');
const ROOT = path.join(__dirname, '..');
const settle = (ms = 20) => new Promise(r => setTimeout(r, ms));
const CHAT = '<div data-fw-chat><button id="open" data-fw-chat-toggle="open"></button><input type="checkbox" id="dbg" data-fw-chat-toggle="debug">'
    + '<button id="new" data-fw-chat-do="new"></button><button id="stop" data-fw-chat-do="stop"></button>'
    + '<div id="log" data-fw-chat-log></div><form data-fw-chat-form><textarea name="message"></textarea></form></div>';

/* Server responses: responses[function] = array of batches or a function; empty by default. */
async function page(o = {}) {
    const dom = new JSDOM('<div id="main"></div><div id="overlay"></div><div id="chat"></div>',
        { url: 'https://x.cz/app/', runScripts: 'outside-only' });
    const w = dom.window, t = { w, sent: [], responses: {}, signals: [] };
    Object.defineProperty(w, 'crypto', { value: webcrypto, configurable: true });
    w.TextEncoder = TextEncoder; w.TextDecoder = TextDecoder; w.Uint8Array = Uint8Array; w.AbortController = AbortController;
    w.fetch = (u, i) => {
        const p = Object.fromEntries(i.body); t.sent.push(p); t.signals.push(i.signal);
        const r = t.responses[p.function], d = typeof r === 'function' ? r(p) : r || [];
        if (d === 'fail') return Promise.reject(new Error('network'));
        return Promise.resolve(new Response(d.map(c => JSON.stringify({ v: 1, cmds: c }) + '\n').join(''),
            { headers: { 'Content-Type': 'application/x-ndjson' } }));
    };
    if (o.saved) w.sessionStorage.setItem('fw_chat', JSON.stringify(o.saved));
    for (const f of ['fw.js', 'fw-agent.js', 'fw-chat.js']) w.eval(fs.readFileSync(path.join(ROOT, f), 'utf8'));
    t.Fw = w.Fw; t.messages = []; t.Fw.notify = (k, m) => t.messages.push(k + ': ' + m);
    t.Fw.init({ bff: '/bff/', chat: o.chat || {} });
    await settle(); t.Fw.session = 'S'; t.sent.length = 0;
    t.cmd = (...c) => t.Fw.line(JSON.stringify({ v: 1, cmds: c }));
    t.draw = async () => { await t.cmd({ op: 'html', sel: 'chat', content: CHAT }); await settle(); };
    t.el = id => w.document.getElementById(id);
    t.type = async s => { const a = w.document.querySelector('textarea'); a.value = s;
        a.dispatchEvent(new w.KeyboardEvent('keydown', { key: 'Enter', bubbles: true, cancelable: true })); await settle(); };
    t.fn = name => t.sent.filter(x => x.function === name);
    if (!o.noChat) await t.draw();
    return t;
}
const REPLY = [[{ op: 'chat', id: 'c-1', status: 'running', sent: 1 }], [{ op: 'append', sel: '#log', content: '<p>hello</p>' }, { op: 'chat', n: 2 }], [{ op: 'chat', status: 'idle' }]];

const tests = {
    'question: template, ai_info, only text in the chat, the next one with the second template': async () => {
        const t = await page({ chat: { first_chat_prompt: 'A {user_prompt}|{__ai_info}', next_chat_prompt: 'B {user_prompt}|{__ai_info}' } });
        t.responses.waggle_chat_send = REPLY;
        await t.cmd({ op: 'html', sel: 'main', content: 'x' }, { op: 'ai_info', win: 'main', info: 'screen books' });
        await t.type('how many? {__ai_info}');
        const p = t.fn('waggle_chat_send')[0];
        assert.equal(p.message, 'how many? {__ai_info}'); assert.equal(p.prompt, 'A how many? {__ai_info}|screen books');
        assert.equal(p.waggle_caller, t.Fw.agent.caller); assert(!p.__agentic, 'a human question extends the session');
        assert.equal(t.el('log').innerHTML, '<p>hello</p>'); assert.equal(t.w.document.querySelector('textarea').value, '');
        await t.type('more');
        const q = t.fn('waggle_chat_send')[1];
        assert.equal(q.prompt, 'B more|screen books'); assert.equal(q.chat, 'c-1'); assert.equal(q.from, '2');
    },
    'ai_info: ends when the window is redrawn, an html+info batch holds, logout clears': async () => {
        const t = await page();
        await t.cmd({ op: 'ai_info', win: 'main', info: 'a' }, { op: 'ai_info', win: 'overlay', info: { id: 5 } });
        assert.equal(t.Fw.aiInfo(), 'a\n{"id":5}');
        await t.cmd({ op: 'html', sel: 'overlay', content: '' }); assert.equal(t.Fw.aiInfo(), 'a');
        await t.cmd({ op: 'html', sel: 'main', content: 'x' }, { op: 'ai_info', win: 'main', info: 'b' }); assert.equal(t.Fw.aiInfo(), 'b');
        await t.cmd({ op: 'session', value: null }); assert.equal(t.Fw.aiInfo(), '');
    },
    'F5: an open chat loads by itself and does not extend the session': async () => {
        const t = await page({ saved: { open: true, big: true, id: 'c-9' }, noChat: true });
        await t.draw();
        const p = t.fn('waggle_chat_read')[0];
        assert.equal(p.chat, 'c-9'); assert.equal(p.from, '0'); assert.equal(p.__agentic, '1');
        assert(t.w.document.body.classList.contains('fw-chat-open') && t.w.document.body.classList.contains('fw-chat-big'));
    },
    'a closed chat does not ask, opening loads once': async () => {
        const t = await page(); assert.equal(t.sent.length, 0);
        t.el('open').click(); await settle(); t.el('open').click(); t.el('open').click(); await settle();
        assert.equal(t.fn('waggle_chat_read').length, 1);
    },
    'connection drops during a run: reconnects from the last event': async () => {
        const t = await page();
        t.responses.waggle_chat_send = REPLY.slice(0, 2); t.responses.waggle_chat_read = [REPLY[2]];
        await t.type('x'); await settle(1300);
        assert.equal(t.fn('waggle_chat_read').length, 1); assert.equal(t.fn('waggle_chat_read')[0].from, '2');
        assert.equal(t.Fw.chat.status, 'idle'); assert.equal(t.messages.length, 0);
    },
    'sending fails: a message, and the text stays in the field': async () => {
        const t = await page(); t.responses.waggle_chat_send = 'fail';
        await t.type('long question');
        assert.equal(t.w.document.querySelector('textarea').value, 'long question'); assert.equal(t.messages.length, 1); assert.equal(t.Fw.chat.status, 'idle');
    },
    'decision in a dialog: a waiting chat reconnects, a non-waiting one does not': async () => {
        const t = await page(); t.el('open').click(); await settle(); t.sent.length = 0;
        t.Fw.emit('agentDecided'); await settle(); assert.equal(t.sent.length, 0);
        await t.cmd({ op: 'chat', id: 'c-1', n: 4, status: 'waiting' }); t.Fw.emit('agentDecided'); await settle();
        assert.equal(t.fn('waggle_chat_read')[0].from, '4');
    },
    'while running a second question is not sent, stop works': async () => {
        const t = await page(); await t.cmd({ op: 'chat', id: 'c-1', status: 'running' });
        await t.type('x'); assert.equal(t.sent.length, 0);
        t.el('stop').click(); await settle(); assert.equal(t.fn('waggle_chat_stop')[0].chat, 'c-1');
    },
    'new conversation: clears and does not load the old one even after F5': async () => {
        const t = await page(); t.responses.waggle_chat_send = REPLY; await t.type('x');
        t.el('new').click(); assert.equal(t.el('log').innerHTML, ''); t.sent.length = 0;
        t.Fw.chat.toggle('open', true); await settle(); assert.equal(t.fn('waggle_chat_read').length, 0);
        await t.type('y'); assert.equal(t.fn('waggle_chat_send')[0].chat, ''); assert.equal(t.fn('waggle_chat_send')[0].from, '0');
    },
    'debug: reloads everything with the flag': async () => {
        const t = await page(); t.Fw.chat.toggle('open', true); await settle(); t.sent.length = 0;
        t.el('dbg').click(); await settle();
        assert.equal(t.fn('waggle_chat_read')[0].debug, '1'); assert.equal(t.fn('waggle_chat_read')[0].from, '0');
    },
    'logout: the chat closes and forgets the conversation': async () => {
        const t = await page(); t.responses.waggle_chat_send = REPLY; t.Fw.chat.toggle('open', true); await settle(); await t.type('x');
        await t.cmd({ op: 'session', value: null }, { op: 'html', sel: 'chat', content: '' });
        assert.equal(t.Fw.chat.id, ''); assert(!t.w.document.body.classList.contains('fw-chat-open'));
    },
    'scrolls to the last message, but not for someone reading above': async () => {
        const t = await page(), l = t.el('log'); let height = 1000;
        Object.defineProperty(l, 'scrollHeight', { get: () => height }); Object.defineProperty(l, 'clientHeight', { value: 300 });
        const scrollTo = y => { l.scrollTop = y; l.dispatchEvent(new t.w.Event('scroll')); };
        const message = async (v, extra) => { height = v; await t.cmd({ op: 'append', sel: '#log', content: 'x' }, { op: 'chat', n: 1, ...extra }); };
        scrollTo(700); await message(2000); assert.equal(l.scrollTop, 2000);
        scrollTo(100); await message(3000); assert.equal(l.scrollTop, 100);
        await message(3100, { sent: 1 }); assert.equal(l.scrollTop, 3100);
    },
    'context usage: shown, a new conversation clears it': async () => {
        const t = await page(); const e = t.w.document.createElement('span'); e.setAttribute('data-fw-chat-context', '');
        t.w.document.querySelector('[data-fw-chat]').appendChild(e);
        await t.cmd({ op: 'chat', context: 46000, limit: 262144 }); assert.equal(e.textContent, '45k/256k');
        await t.cmd({ op: 'chat', status: 'idle' }); assert.equal(e.textContent, '45k/256k');
        t.el('new').click(); assert.equal(e.textContent, '');
    },
    'push must not send the chat command': async () => {
        const t = await page();
        await t.Fw.line(JSON.stringify({ v: 1, cmds: [{ op: 'chat', id: 'c-bad', status: 'running' }] }), { origin: 'push', sub: 'main' });
        assert.equal(t.Fw.chat.id, '');
    },
};
(async () => {
    let bad = 0;
    for (const [name, f] of Object.entries(tests)) { try { await f(); } catch (e) { bad++; console.log('FAIL ' + name + '\n     ' + e.message); } }
    console.log(Object.keys(tests).length + ' tests, FAIL ' + bad); process.exit(bad ? 1 : 0);
})();
