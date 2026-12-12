/* Tests of the client part of docs/16. Run:
     npm i jsdom && node tests/agent.test.js
   When jsdom is elsewhere:  NODE_PATH=…/node_modules node tests/agent.test.js  */
const fs = require('fs'), path = require('path'), assert = require('assert');
const { webcrypto, createHmac } = require('crypto');
const { JSDOM } = require('jsdom');
const ROOT = path.join(__dirname, '..'), KEY = 'secret-key', M = 'm-1';

function page(o = {}) {
    const dom = new JSDOM('<div id="main"></div><a id="chat" href="#?function=chat" data-fw data-fw-agent>x</a>'
        + '<a id="chat0" href="#?function=chat" data-fw data-fw-agent="0">x</a><a id="elsewhere" href="#?function=books" data-fw>x</a>',
        { url: 'https://x.cz/app/', runScripts: 'outside-only' });
    const w = dom.window, sent = [];
    Object.defineProperty(w, 'crypto', { value: o.http ? { getRandomValues: a => webcrypto.getRandomValues(a) } : webcrypto, configurable: true });
    w.TextEncoder = TextEncoder; w.TextDecoder = TextDecoder; w.Uint8Array = Uint8Array;
    w.fetch = (u, i) => { sent.push(Object.fromEntries(i.body)); return Promise.resolve({ ok: true, status: 200, headers: { get: () => 'text/plain' }, text: () => Promise.resolve('') }); };
    w.eval(fs.readFileSync(path.join(ROOT, 'fw.js'), 'utf8'));
    if (!o.noAgent) w.eval(fs.readFileSync(path.join(ROOT, 'fw-agent.js'), 'utf8'));
    const Fw = w.Fw; Fw.error = Fw.notify = () => {};
    Fw.init({ bff: '/bff/', agent: o.cfg || {} });
    Fw.subKeys.main = o.noKey ? null : KEY;
    sent.length = 0;
    let seq = 0;
    const t = { w, Fw, sent, main: () => w.document.getElementById('main').innerHTML,
        card: k => w.document.querySelector('.fw-agent-' + k),
        click: (k, b) => t.card(k).querySelector('.fw-agent-' + b).click(),
        wrap: (z, key = KEY, v = 2) => { const p = JSON.stringify({ v: 2, mcp_session: M, seq: ++seq, caller: Fw.agent ? Fw.agent.caller : 'x', ...z });
            return JSON.stringify({ v, sig: createHmac('sha256', key).update(p).digest('hex'), p }); },
        push: async (z, ...r) => { await Fw.line(t.wrap(z, ...r), { origin: 'push', sub: 'main' }); await settle(); } };
    return t;
}
const settle = (ms = 15) => new Promise(r => setTimeout(r, ms));
const BLOCK = { block: { id: 'b1', name: 'N', description: 'D' } };
const DRAW = (s = 'OK', b = 'b1') => ({ in: b, cmds: [{ op: 'html', sel: 'main', content: s }] });
const STEP = id => ({ in: 'b1', step: { id, tool: 'x', args: { a: 1 }, description: 'description ' + id } });

const tests = {
    'green: waits, OK runs in order, next ones directly': async () => {
        const t = page(); await t.push(BLOCK); assert(!t.card('view'));
        await t.push(DRAW('A')); await t.push({ in: 'b1', cmds: [{ op: 'append', sel: 'main', content: 'B' }] });
        assert.equal(t.main(), ''); t.click('view', 'ok'); await settle();
        assert.equal(t.main(), 'AB'); assert(!t.card('view'));
        assert.equal(t.sent.length, 1); assert.equal(t.sent[0].function, 'waggle_agent_batch_ok');
        assert.equal(t.sent[0].seq, '3'); assert(!t.sent[0].__agentic, 'a human click extends the session');
        await t.push(DRAW('C')); assert.equal(t.main(), 'C');
        assert.equal(t.sent[1].auto, '1'); assert.equal(t.sent[1].__agentic, '1');
    },
    'green: rejection drops the next ones too, reason is sent': async () => {
        const t = page(); await t.push(BLOCK); await t.push(DRAW());
        t.card('view').querySelector('input').value = 'no thanks'; t.click('view', 'deny'); await t.push(DRAW());
        assert.equal(t.main(), ''); assert(!t.card('view')); assert.equal(t.sent[0].reason, 'no thanks');
        assert.equal(t.sent[0].function, 'waggle_agent_batch_deny');
    },
    'green: asks again after expiry': async () => {
        const t = page({ cfg: { approveMin: 0.001 } }); await t.push(BLOCK); await t.push(DRAW('A'));
        t.click('view', 'ok'); await settle(100); await t.push(DRAW('B')); assert.equal(t.main(), 'A'); assert(t.card('view'));
    },
    'green: a new block asks again': async () => {
        const t = page(); await t.push(BLOCK); await t.push(DRAW('A')); t.click('view', 'ok'); await settle();
        await t.push({ block: { id: 'b2', name: 'x' } }); await t.push(DRAW('B', 'b2')); assert.equal(t.main(), 'A');
    },
    'unlock: chat sets it, another request clears it': async () => {
        const t = page(), d = t.w.document; await t.push(BLOCK);
        d.getElementById('chat').click(); assert.equal(t.sent.length, 1, 'send only once');
        assert.equal(t.sent[0].waggle_caller, t.Fw.agent.caller); assert(t.Fw.agent.unlocked);
        await t.push(DRAW('A')); assert.equal(t.main(), 'A'); assert(t.Fw.agent.unlocked, 'a report does not lock');
        d.getElementById('elsewhere').click(); assert(!t.Fw.agent.unlocked);
        await t.push(DRAW('B')); assert.equal(t.main(), 'A'); assert(t.card('view'));
        d.getElementById('chat0').click(); assert(!t.Fw.agent.unlocked);
    },
    'red: unlock does not apply, OK confirms all listed': async () => {
        const t = page(); t.Fw.agent.unlocked = true; await t.push(BLOCK); await t.push(STEP('s1')); await t.push(STEP('s2'));
        const ok = t.card('step').querySelector('.fw-agent-ok'); assert(ok.disabled, 'greys out when a step is added');
        ok.click(); assert.equal(t.sent.length, 0); await settle(550); ok.click();
        assert.equal(t.sent[0].steps, 's1,s2'); assert.equal(t.sent[0].kind, 'step'); assert(!t.card('step'));
        await t.push(STEP('s3')); assert(t.card('step'), 'allows nothing for the future');
    },
    'red: a half-written reason survives another step': async () => {
        const t = page(); await t.push(BLOCK); await t.push(STEP('s1')); t.card('step').querySelector('input').value = 'pi';
        await t.push(STEP('s2')); assert.equal(t.card('step').querySelector('input').value, 'pi');
        t.click('step', 'deny'); assert.equal(t.sent[0].steps, 's1,s2'); assert.equal(t.sent[0].reason, 'pi');
    },
    'texts from the model are not HTML': async () => {
        const t = page(), X = '<img src=x onerror=1>'; await t.push({ block: { id: 'b1', name: X, description: X, audit: X } });
        await t.push({ in: 'b1', step: { id: 's1', tool: X, args: { x: X }, description: X, audit: X } });
        assert.equal(t.card('step').querySelectorAll('img').length, 0); assert(t.card('step').textContent.includes(X));
    },
    'forged signature, other key, no key, http, without fw-agent': async () => {
        for (const o of [{}, { noKey: 1 }, { http: 1 }, { noAgent: 1 }]) {
            const t = page(o), k = Object.keys(o).length ? KEY : 'other';
            await t.push(BLOCK, k); await t.push(DRAW(), k); await t.push(STEP('s'), k);
            assert.equal(t.main(), ''); assert(!t.card('view') && !t.card('step'), JSON.stringify(o));
        }
    },
    'outer v:1 bypasses nothing': async () => {
        const t = page(); await t.push(BLOCK, KEY, 1); await t.push(DRAW('A'), KEY, 1); assert.equal(t.main(), ''); assert(t.card('view'));
    },
    'v2 by a way other than push': async () => {
        const t = page(); t.Fw.agent.unlocked = true;
        for (const z of [BLOCK, DRAW()]) await t.Fw.line(t.wrap(z), { origin: 'response', sub: 'main' });
        await settle(); assert.equal(t.main(), '');
    },
    'repeated message': async () => {
        const t = page(); t.Fw.agent.unlocked = true; await t.push(BLOCK); const z = t.wrap({ in: 'b1', cmds: [{ op: 'append', sel: 'main', content: 'x' }] });
        for (let i = 0; i < 3; i++) await t.Fw.line(z, { origin: 'push', sub: 'main' }); await settle(); assert.equal(t.main(), 'x');
    },
    'another tab and a missing caller': async () => {
        const t = page(); t.Fw.agent.unlocked = true;
        for (const c of ['foreign', '', null, undefined]) { await t.push({ ...BLOCK, caller: c }); await t.push({ ...DRAW(), caller: c }); }
        assert.equal(t.main(), '');
    },
    'unknown block': async () => { const t = page(); t.Fw.agent.unlocked = true; await t.push(DRAW()); assert.equal(t.main(), ''); },
    'forbidden commands': async () => {
        const t = page(); t.Fw.agent.unlocked = true; t.Fw.session = 'S'; let called = 0; t.Fw.callable = { f: () => called++ };
        await t.push(BLOCK); await t.push({ in: 'b1', cmds: [{ op: 'session', value: null }, { op: 'call', fn: 'f' }, { op: 'history', url: '#x' }] });
        assert.equal(t.Fw.session, 'S'); assert.equal(called, 0); assert(t.Fw.agent.blocks['m-1|b1'], 'a foreign session must not clear the queue');
    },
    'expired session: all tabs ask the server': async () => {
        const t = page(); t.Fw.session = 'S'; await t.push({ expired: true, caller: 'other' });
        assert.equal(t.sent[0].function, 'waggle_agent_session'); assert.equal(t.sent[0].__agentic, '1'); assert.equal(t.Fw.session, 'S');
    },
    'logout drops what was waiting': async () => {
        const t = page(); await t.push(BLOCK); await t.push(DRAW()); await t.push(STEP('s'));
        await t.Fw.dispatch({ cmds: [{ op: 'session', value: null }] }, { origin: 'response' });
        assert(!t.card('view') && !t.card('step'));
    },
    'a large message does not miss a small one after it': async () => {
        const t = page(); t.Fw.agent.unlocked = true; await t.push(BLOCK); const c = { origin: 'push', sub: 'main' };
        const a = t.wrap(DRAW('x'.repeat(900000))), b = t.wrap({ in: 'b1', cmds: [{ op: 'append', sel: 'main', content: 'END' }] });
        await Promise.all([t.Fw.line(a, c), t.Fw.line(b, c)]); await settle(50); assert.equal(t.main().length, 900003);
    },
    'queue cap': async () => {
        const t = page({ cfg: { queueMax: 2 } }); await t.push(BLOCK); for (let i = 0; i < 5; i++) await t.push({ in: 'b1', cmds: [{ op: 'append', sel: 'main', content: 'x' }] });
        t.click('view', 'ok'); await settle(); assert.equal(t.main(), 'xx');
    },
    'v1 unchanged': async () => {
        const t = page({ noAgent: 1 }), p = JSON.stringify([{ op: 'html', sel: 'main', content: 'P' }]);
        const s = createHmac('sha256', KEY).update(p).digest('hex'), c = { origin: 'push', sub: 'main' };
        await t.Fw.line(JSON.stringify({ v: 1, cmds: [{ op: 'html', sel: 'main', content: 'N' }] }), c); assert.equal(t.main(), '');
        await t.Fw.line(JSON.stringify({ v: 1, sig: s.replace(/./, 'x'), p }), c); assert.equal(t.main(), '');
        await t.Fw.line(JSON.stringify({ v: 1, sig: s, p }), c); assert.equal(t.main(), 'P');
    },
};
(async () => {
    let bad = 0;
    for (const [n, f] of Object.entries(tests)) {
        try { await f(); console.log('ok    ' + n); } catch (e) { bad++; console.log('FAIL  ' + n + '\n      ' + (e.stack || e).split('\n').slice(0, 4).join('\n      ')); }
    }
    console.log(bad ? bad + ' failed' : Object.keys(tests).length + ' tests passed');
    process.exit(bad ? 1 : 0);
})();
