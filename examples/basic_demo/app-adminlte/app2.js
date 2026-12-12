/* =====================================================================
 *  app2.js — the glue between the framework and AdminLTE.
 *
 *  The whole integration is 20 lines, because AdminLTE 4 has
 *  initialize()/teardown() built exactly for this kind of partial redraw.
 *  teardown() removes listeners through an AbortController, so
 *  initialize() is idempotent and nothing is doubled.
 * ===================================================================== */
(function () {
'use strict';

/* One batch may swap three divs — reinitialise only once after it. */
/* What needs bringing to life at all. When the delivered piece has nothing
   like that (and that is most batches — the progress bar changes only text
   in a <span>), there is no point calling initialize(). Without this
   condition AdminLTE was reinitialised 101 times during the progress bar,
   10 times a second. */
var LIVE = '[data-lte-toggle],[data-bs-toggle],.nav-treeview,.card-tools,.direct-chat';

var pending = null;
function reinit() {
    if (pending) return;
    pending = setTimeout(function () {
        pending = null;
        if (window.adminlte && adminlte.initialize) adminlte.initialize();
        document.querySelectorAll('[data-bs-toggle="tooltip"]').forEach(function (el) {
            if (!bootstrap.Tooltip.getInstance(el)) new bootstrap.Tooltip(el);
        });
        Fw.debug('AdminLTE reinitialised');
    }, 0);
}

/* Before the swap, dispose of the Bootstrap instances inside — otherwise
   tooltips and backdrops stay hanging, stuck to <body>. */
Fw.on('beforeReplace', function (el) {
    el.querySelectorAll('[data-bs-toggle="tooltip"]').forEach(function (n) {
        var t = bootstrap.Tooltip.getInstance(n); if (t) t.dispose();
    });
    el.querySelectorAll('.modal').forEach(function (n) {
        var m = bootstrap.Modal.getInstance(n); if (m) m.dispose();
    });
});

Fw.on('afterReplace', function (el) {
    if (el.matches(LIVE) || el.querySelector(LIVE)) reinit();
});

/* ---------------------------------------------------------------------
 *  Notifications through a Bootstrap toast. AdminLTE 4 has no toast of
 *  its own, it builds on BS5. An example that the framework's
 *  notifications can be overridden.
 * ------------------------------------------------------------------- */
var TOAST = {
    success: ['text-bg-success', 'bi-check-circle-fill',      5000],
    info:    ['text-bg-primary', 'bi-info-circle-fill',       5000],
    warning: ['text-bg-warning', 'bi-exclamation-triangle-fill', 7000],
    error:   ['text-bg-danger',  'bi-x-octagon-fill',         9000]
};

Fw.notify = function (kind, msg) {
    (kind === 'error' ? console.error : console.log)('[fw] ' + kind + ': ' + msg);
    var host = document.getElementById('fw_toasts');
    var cfg  = TOAST[kind] || TOAST.info;
    if (!host || !window.bootstrap) { if (kind === 'error') alert(msg); return; }

    var el = document.createElement('div');
    el.className = 'toast align-items-center ' + cfg[0] + ' border-0';
    el.setAttribute('role', 'alert');
    el.innerHTML = '<div class="d-flex"><div class="toast-body"><i class="bi ' + cfg[1]
                 + ' me-2"></i><span></span></div>'
                 + '<button type="button" class="btn-close btn-close-white me-2 m-auto" '
                 + 'data-bs-dismiss="toast" aria-label="Close"></button></div>';
    el.querySelector('span').textContent = msg;     // textContent = no XSS

    host.appendChild(el);
    var t = new bootstrap.Toast(el, { delay: cfg[2] });
    el.addEventListener('hidden.bs.toast', function () { t.dispose(); el.remove(); });
    t.show();
};

Fw.error = function (msg) { Fw.notify('error', msg); };

/* A custom project operation — proof that the registry can be extended
   from outside, and that ctx.origin tells where the batch came from. */
Fw.register('sync_note', function (c, ctx) {
    var n = document.getElementById('sync_note');
    if (!n) return;
    var fromOther = ctx && ctx.origin === 'broadcast';
    n.className = 'badge ' + (fromOther ? 'text-bg-info' : 'text-bg-secondary');
    n.textContent = fromOther ? 'the change came from another window' : 'you are changing it in this window';
});

/* The project broadcasts the note itself — the library knows nothing
   about it. It reaches another window only thanks to the access.broadcast
   extension below; the default table does not let custom operations in
   from broadcast. Fw.broadcast runs it here too (local). */
document.addEventListener('input', function (ev) {
    var el = ev.target;
    if (el.matches && el.matches('[data-fw-sync]')) Fw.broadcast([{ op: 'sync_note' }]);
});

Fw.init({ bff: '../bff/', debug: true, params: { skin: 'lte' },
          access: { broadcast: ['value', 'text', 'class', 'notify', 'sync_note'] } });
})();
