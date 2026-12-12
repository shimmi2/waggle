/* Language of the user-facing texts: Fw.lang from <html lang> or Fw.init({ lang }),
   fw-texts.js, and the fw_lang parameter sent to the server. Run: node tests/lang.test.js */
const { JSDOM } = require('jsdom'), fs = require('fs'), assert = require('assert');
const dir = require('path').join(__dirname, '..');
async function run(htmlLang, cfgLang) {
  const dom = new JSDOM(`<!doctype html><html lang="${htmlLang}"><body><div id="main"></div><div id="fw_error"></div></body></html>`, { runScripts: 'outside-only', url: 'https://x.test/app/' });
  const w = dom.window; let sent = null;
  w.fetch = (u, o) => { sent = o.body; return Promise.resolve({ ok: true, status: 200, headers: { get: () => 'application/x-ndjson' }, body: null, text: () => Promise.resolve('') }); };
  w.eval(fs.readFileSync(dir + '/fw.js', 'utf8')); w.eval(fs.readFileSync(dir + '/fw-texts.js', 'utf8'));
  w.Fw.init(Object.assign({ bff: '/bff/', restore: false }, cfgLang ? { lang: cfgLang } : {}));
  await new Promise(r => setTimeout(r, 20));
  return { lang: w.Fw.lang, t: w.Fw.t('Details'), sent: sent && sent.get('fw_lang') };
}
(async () => {
  let r = await run('cs', null);       assert.deepStrictEqual(r, { lang: 'cs', t: 'Podrobnosti', sent: 'cs' });
  r = await run('en', null);           assert.deepStrictEqual(r, { lang: 'en', t: 'Details', sent: 'en' });
  r = await run('en', 'cs-CZ');        assert.deepStrictEqual(r, { lang: 'cs', t: 'Podrobnosti', sent: 'cs' });
  r = await run('', null);             assert.deepStrictEqual(r, { lang: '', t: 'Details', sent: null });
  console.log('lang: 4 tests passed');
})().catch(e => { console.error(e); process.exit(1); });
