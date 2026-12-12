# 08 — Template integration

## General procedure

It applies to AdminLTE, Bootstrap Admin, Metronic and a custom layout
alike.

### 1. The shell is static and never redrawn

The navbar, sidebar, footer and grid stay in `index.html`. Only the
**insides** of named elements travel over the wire.

The names `left_menu`, `top_frame` and `main` are **a habit, not a
requirement** — `sel` takes any selector and there can be as many windows
as you like. Why it is divided like this and what follows for running the
application is in [07 — Application](07-application.md); here it only
matters that those names must match ids in the template.

```html
<ul class="navbar-nav ms-auto" id="top_frame"></ul>
<ul class="nav sidebar-menu"   id="left_menu"></ul>
<div class="container-fluid"   id="main"></div>
```

The target need not be a div — the protocol addresses by selector, not by
element type.

Sending the whole `<body>` means reinitialising the whole template on
every click, losing the scroll, the collapsed menu state and the focus. It
makes sense only as a rare, deliberate **layout swap**.

### 2. Bring widgets in delivered content to life with hooks

Most templates bind listeners at start to elements that cease to exist
after `innerHTML` is swapped.

```js
Fw.on('beforeReplace', function (el) { /* teardown inside el */ });
Fw.on('afterReplace',  function (el) { /* init inside el */ });
```

### 3. Reinitialise only when there is something to reinitialise

This is easy to overlook and it costs performance. A progress bar changes
only the text in one `<span>` — reinitialising the whole template a
hundred times in ten seconds for that makes no sense.

```js
var LIVE = '[data-lte-toggle],[data-bs-toggle],.nav-treeview,.card-tools';

Fw.on('afterReplace', function (el) {
    if (el.matches(LIVE) || el.querySelector(LIVE)) reinit();
});
```

### 4. Debounce per batch

One batch can swap three elements. Reinitialisation should happen once:

```js
var pending = null;
function reinit() {
    if (pending) return;
    pending = setTimeout(function () { pending = null; /* init */ }, 0);
}
```

### 5. No `<script>` in fragments

`innerHTML` does not run them. To run code there is the `call` command,
sent after the `html` command.

### 6. Your own error reporting

```js
Fw.error = function (msg) { /* toast, modal, anything */ };
```

## AdminLTE 4

It worked out best, because AdminLTE 4 has `initialize()` / `teardown()`
built exactly for this kind of partial redraw (it targets Turbo).
`teardown()` kills listeners through `AbortController`, so the call is
idempotent and nothing gets doubled.

The whole integration is `examples/basic_demo/app-adminlte/app2.js` —
roughly forty lines:

```js
function reinit() { /* debounce */ adminlte.initialize(); /* + tooltips */ }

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
```

`beforeReplace` is there because Bootstrap hangs modal backdrops and
tooltips directly on `<body>` — without cleanup they would stay as
orphans after a swap.

### What version 4 lacks

AdminLTE 4 dropped the bundled pickers version 3 had (tempusdominus,
bootstrap-datepicker). **No datepicker is added** — use the native
`<input type="date">`. The browser draws the calendar itself, the system
one on mobile, and per the specification it always sends ISO
`YYYY-MM-DD` regardless of the browser language. Locale does not need to
be dealt with at all.

### A dialog without Bootstrap JS

An overlay window does not need `bootstrap.Modal`. CSS is enough:

```html
<div class="modal-backdrop fade show"></div>
<div class="modal fade show d-block" tabindex="-1">
  <div class="modal-dialog modal-xl modal-dialog-centered">…</div>
</div>
```

Closing = emptying the window it lies in. The whole Bootstrap life cycle
(instances, backdrops stuck to `<body>`), which gets along badly with
partial redrawing, goes away.

Two things about it:

- `.modal` has `width/height: 100%` and draws **over** the backdrop. A
  click on `.modal-backdrop` therefore never reaches it — closing "by
  clicking outside" must hang on `.modal`, not on the backdrop.
- z-indexes: backdrop 1050, modal 1055, toasts 1090.

### Searching in the menu

One input is enough, AdminLTE does the rest. It filters items that
arrived over the wire too.

```html
<input type="search" data-lte-toggle="sidebar-search">
<div data-lte-search-empty>Nothing found</div>
```

### AdminLTE 3

The principle is the same, but v3 (jQuery + Bootstrap 4) has no
lifecycle API. In `afterReplace` the init of specific widgets must be
called by hand (`$('[data-widget="treeview"]').Treeview('init')` and so
on). The framework does not change.

## What to watch with any template

| | |
|---|---|
| tooltips and popovers | they do not initialise themselves in injected HTML |
| modals | the backdrop on `<body>` survives a content swap |
| select2, DataTables | teardown required, otherwise listeners leak |
| CSS transitions | swapping the element kills them — change an attribute, not the container |
| icon fonts | the font path is relative to the CSS, not the page |
