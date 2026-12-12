/* app.js — the project's glue. The framework knows neither the look nor the pages. */

/* A custom project operation: proof that the registry can be extended
   from outside, and that ctx.origin tells where the batch came from. */
Fw.register('sync_note', function (c, ctx) {
    var n = document.getElementById('sync_note');
    if (!n) return;
    n.textContent = (ctx && ctx.origin === 'broadcast')
                  ? 'the change came from another window' : 'you are changing it in this window';
});

/* The project broadcasts the note itself — the library knows nothing
   about it. It reaches another window only thanks to the access.broadcast
   extension below; the default table does not let custom operations in
   from broadcast. Fw.broadcast runs it here too (local). */
document.addEventListener('input', function (ev) {
    var el = ev.target;
    if (el.matches && el.matches('[data-fw-sync]')) Fw.broadcast([{ op: 'sync_note' }]);
});

Fw.init({ bff: '../bff/', debug: true, params: { skin: 'plain' },
          access: { broadcast: ['value', 'text', 'class', 'notify', 'sync_note'] } });
