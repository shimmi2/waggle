/* =====================================================================
 *  app.js — the client side of the library
 *
 *  Deliberately short. All decisions are on the server; the client only
 *  applies commands and handles three things the server cannot.
 * ===================================================================== */
(function () {
'use strict';

/* ---------------------------------------------------------------------
 *  1) Expired session
 *
 *  The backend returns 401 and the BFF passes it on as an error command
 *  with code 401. The default handler would only show a red message and
 *  the user would be left looking at a screen that is no longer theirs.
 *  So we override it to drop the app back to the login.
 *
 *  This is the operation registry from chapter 04 — no change to the
 *  framework, just different behaviour of one operation.
 * ------------------------------------------------------------------- */
Fw.register('error', function (c) {
    if (c.code === 401) {
        Fw.notify('error', c.message || 'You were logged out.');
        Fw.session = null;
        try { localStorage.removeItem('fw_session'); } catch (e) {}
        /* The overlay must go FIRST. The login screen is drawn into the
           main window, so an open dialog would stay on top of it — with
           its dark backdrop over the whole page. The user would look at a
           form that will never save and could not log in, because the
           login would be underneath.

           It is the price of independent windows: whoever redraws one
           must remember the others. */
        Fw.clear('overlay');
        return Fw.send('index', {}, { history: false });
    }
    Fw.notify('error', (c.code ? c.code + ': ' : '') + c.message);
});

/* ---------------------------------------------------------------------
 *  2) Messages to the user
 *
 *  The default Fw.notify has one box. Here we turn it into short-lived
 *  bubbles, because after returning a book several may come in a row.
 * ------------------------------------------------------------------- */
var box = document.getElementById('fw_error');
Fw.notify = function (kind, msg) {
    (kind === 'error' ? console.error : console.log)('[lib] ' + kind + ': ' + msg);
    if (!box) { if (kind === 'error') alert(msg); return; }
    var el = document.createElement('div');
    el.className = 'fw-note fw-note-' + kind;
    el.textContent = msg;                       // textContent = no XSS
    box.style.display = 'block';
    box.appendChild(el);
    setTimeout(function () {
        el.classList.add('gone');
        setTimeout(function () {
            el.remove();
            if (!box.children.length) box.style.display = 'none';
        }, 300);
    }, kind === 'error' ? 6000 : 3000);
};


/* ---------------------------------------------------------------------
 *  3) Glue for the template
 *
 *  This is the procedure from chapter 08. At start the template walks the
 *  DOM and hooks onto what it finds; when the framework later swaps a
 *  piece of the DOM, it does not know. Two things must be done by hand.
 *
 *  Mind the order: a tooltip must be DISPOSED before the swap, not after.
 *  Bootstrap keeps a reference to an element that will no longer be in
 *  the page, and the bubble would stay hanging over an empty spot.
 * ------------------------------------------------------------------- */
Fw.on('beforeReplace', function (el) {
    if (!window.bootstrap) return;
    el.querySelectorAll('[data-bs-toggle="tooltip"]').forEach(function (n) {
        var t = bootstrap.Tooltip.getInstance(n);
        if (t) t.dispose();
    });
});

Fw.on('afterReplace', function (el) {
    if (window.bootstrap)
        el.querySelectorAll('[data-bs-toggle="tooltip"]').forEach(function (n) {
            if (!bootstrap.Tooltip.getInstance(n)) new bootstrap.Tooltip(n);
        });

    /* The menu has its own scrollbar, which depends on the content
       height. After the items are swapped (i.e. at login and logout) it
       must recalculate. */
    if (el.closest && el.closest('#layout-menu') && window.Helpers) {
        try { window.Helpers.mainMenu && window.Helpers.mainMenu.update(); } catch (e) {}
    }
});

/* ---------------------------------------------------------------------
 *  4) Collapsing the menu
 *
 *  The arrow by the Library title comes from the template and main.js
 *  hooks Helpers.toggleCollapsed() onto it. But on a large screen that
 *  does NOTHING: it leads to _setCollapsed(), whose whole body is inside
 *  `if (this.isSmallScreen())`. Nobody in all of helpers.js writes the
 *  layout-menu-collapsed class — it is only read in isCollapsed(). In
 *  the full template template-customizer.js adds it, their appearance
 *  switcher for the sample pages; we do not want that in the app.
 *
 *  So the click did nothing and printed nothing, which is hard to track
 *  down. The collapse CSS in core.css is ready, only someone to set the
 *  class is missing. Five lines are cheaper than pulling in the whole
 *  customizer.
 * ------------------------------------------------------------------- */
document.addEventListener('click', function (e) {
    if (!e.target.closest || !e.target.closest('.layout-menu-toggle')) return;
    e.preventDefault();
    /* Small screens are left to the template. There toggleCollapsed()
       works (it toggles layout-menu-expanded) and a second handler would
       cancel it — besides, the hamburger in the navbar and the backdrop
       under the slid-out menu carry the .layout-menu-toggle class too. */
    var small = window.Helpers ? Helpers.isSmallScreen() : window.innerWidth < 1200;
    if (small) return;

    document.documentElement.classList.toggle('layout-menu-collapsed');
    /* The menu scrollbar keeps a computed content height; after a width
       change the items wrap differently and it must recalculate. */
    try { window.Helpers && Helpers.mainMenu && Helpers.mainMenu.update(); } catch (er) {}
});

/* The BFF address comes from config.js, made by the installer. If it is
   missing, better say so out loud than silently call our own address
   and get 404. */
if (!window.LIB_BFF_URL) {
    document.getElementById('main').innerHTML =
        '<div class="card"><div class="card-body">' +
        '<h5>Configuration missing</h5><p class="mb-0">I did not find ' +
        '<code>config.js</code> with the BFF address. Copy ' +
        '<code>config.example.js</code> and fill it in, or run the installer.</p></div></div>';
} else {
    Fw.init({ bff: window.LIB_BFF_URL,
              access: window.LIB_FW_ACCESS || undefined,
              restore:   window.LIB_FW_RESTORE !== false,
              deepLinks: window.LIB_FW_DEEPLINKS === true,
              chat: window.LIB_CHAT || {} });
}

})();
