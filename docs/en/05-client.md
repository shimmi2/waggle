# 05 — Client (`fw.js`)

One file, no dependencies, no build. Three layers, deliberately separated:

```
transport  (fetch | stream | broadcast | push | local)  →  batches
dispatch   (order, guards)                              →  commands
registry   (Fw.ops)                                     →  DOM
```

A transport can be swapped without touching the dispatcher. An operation
can be added without touching the core.

## Initialisation

```js
Fw.init({
    bff:     '../bff/',            // the only required information
    debug:   true,                 // logging to the console
    params:  { skin: 'lte' },      // added to EVERY request
    channel: 'fw:my-app',          // channel between windows; false = off
    restore:   true,               // after a reload open the last screen
    deepLinks: false,              // send a link from outside to the server as fw_route
    lang:    'cs'                  // language of the texts; otherwise <html lang>
});
```

**After a reload and with a link from outside.** `init()` always sends
`index` — only that one draws the application frame and verifies the
login. Where to go is only attached as the `fw_route` parameter, and the
server decides:

- with `restore` (on by default) it is the address from `history.state`
  after a reload or returning to the tab. The `history` command wrote it,
  i.e. the server, and it is always a screen. Turn it off where every
  opening should start afresh, typically banking;
- with `deepLinks` (off by default) it is the hash of a link from outside
  (a bookmark, a link from a colleague). Anyone can write that, which is
  why the server decides about it by its own list.

A BFF that does not read `fw_route` behaves as before and opens the start
screen. A screen opened through `fw_route` arrives on an empty page, so it
must draw the whole frame, not just `#main` — in the library `main_only()`
does that. The screens a link may open **must be listed explicitly by the
BFF** — `fw_route()` in [06 — Server](06-server.md). Actions never belong
in the list: the link `#?function=do_delete&id=42` would perform it in the
name of whoever clicked it.

Without `channel` the channel is named after the application's
**directory** (`fw:/app/`). Another domain is separated by itself, because
`BroadcastChannel` does not cross the origin. Within a domain `/app/` and
`/app/index.html` are the same application and one channel. Two pages in
one directory (`app1.html`, `app2.html`) **share** the channel — `value`
and `text` target an element by `id`, so the field `#q` in one overwrites
`#q` in the other. Sometimes that is desirable, sometimes not; whoever
wants them separate gives each its own `channel`.

`init()` empties and hides `#fw_error`, picks up the installation serial,
restores the session from `localStorage`, attaches the listeners and sends
`index` (or a screen according to `restore`, see above).

## Sending

```js
Fw.send('show_user', { id: 42 });            // an object
Fw.send('save', new FormData(formElement));  // or FormData
Fw.send('nav', {}, { history: false });      // without a history entry
```

## Events

Delegation on `document`, so nothing is rebound after a redraw.

```html
<a href="#?function=show_user&id=42" data-fw>Detail</a>
<form data-fw action="#?function=save_form" method="post">…</form>
<input type="range" id="s1" data-fw-sync>   <!-- sync between windows -->

<a href="#?function=delete&id=7" data-fw data-confirm="Really delete?">Delete</a>
<select name="filter" data-fw-submit>…</select>   <!-- submits the form on change -->

<a href="#?function=report" data-fw data-busy="Assembling data…">Report</a>

<button data-fw-clear="#overlay">Close</button>  <!-- empties a window, no server -->
<div data-fw-esc="#overlay">…</div>              <!-- and Escape does the same -->
```

`data-fw-clear` is the only attribute that does not go to the server: it
empties the target window on the spot. Closing a dialog is client state,
not application state, and a round trip just for an empty div would be
pointless. It goes the same path as the `html` operation, so whatever is
inside gets cleaned up too (see the `beforeReplace` hook). `data-fw-esc`
on a wrapper does the same on the Escape key.

`data-confirm` on a link or a form asks before sending; an empty value
uses a generic text.

`data-busy` starts a "working" overlay over `main` for the duration of the
request, or over whatever `data-busy-sel` specifies. **It needs neither
the server nor push for that** — the browser itself knows it sent a
request and is waiting. This covers the most common case, "please wait,
assembling data", without a single extra line on the server side. The
overlay disappears as soon as the answer arrives.

The [`busy`](04-protocol.md) operation is for the other thing: progress
that **only** the server knows — percentages, phases, counts. That must be
delivered, i.e. by push. Both are the same overlay, they differ only in
who controls it.

Parameters are read from `href` / `action` after `?` or `#`. `function`
is the endpoint name, everything else is parameters — they are declared
nowhere.

For forms `new FormData(form)` is attached too, so files work by
themselves.

Why `data-fw` and not `onclick`: a parameter with an apostrophe does not
break the page, future features (a spinner, guarding unsaved data) are
added in one place, and it works under a strict CSP. `Fw.send()` remains
as an escape hatch.

## Installation serial

`X-App-Serial` is kept in `localStorage` and in a cookie. When it does not
exist, it is made from `crypto.randomUUID()`, or from `getRandomValues`,
in an emergency from time and randomness. `basic_demo` binds the session
to it — an optional, rather paranoid technique, see
[10 — Security](10-security.md).

## History

The `history` command does a `pushState` with the address the server sent
(`#?function=books&q=x`). On `popstate` **this address** is sent, not the
request that triggered the answer. The server itself thereby decides what
the Back button may return to: `history` belongs to screens, never put an
action in it (`do_delete`). An action that ends by rendering a screen is
then written into history as that screen. After a form submit `history`
is ignored — replaying a POST with the Back button is always wrong.

## Between windows

```js
Fw.broadcast(cmds);         // this window and all the others
Fw.broadcast(cmds, false);  // only the other windows
Fw.local(cmds);             // only this window
```

`BroadcastChannel` does not deliver a message back to the sender, so no
loop can arise. Setting `.value` does not fire an `input` event, so the
sync does not bounce back.

## Push (SSE)

The **server** opens it with the `subscribe` command; the application
needs no configuration.

```js
Fw.subscribe('main', 'https://host:8443/nchan/sub', 'token…');
Fw.unsubscribe('main');
```

`name` is a local key, so several channels and several servers can be
listened to at once. `EventSource` handles reconnecting after an outage
itself, including `Last-Event-ID`. The token goes in the URL, because
`EventSource` cannot send custom headers — that is why it must be
single-purpose, never the session.

## Hooks

```js
Fw.on('beforeReplace', function (el) { /* teardown of widgets inside */ });
Fw.on('afterReplace',  function (el) { /* init widgets */ });
```

The only place where an element's content changes is `Fw.setHtml()` —
which is why hooking in here is enough to cover all operations. See
[08 — Integration](08-integration.md).

## Guards

```js
Fw.guards.push(async function (cmd, ctx) {
    if (cmd.sel === '#main' && hasUnsavedData())
        return confirm('Really leave?');   // false = the command is dropped
});
```

A guard runs before every operation and may be asynchronous. That is why
the whole dispatcher has been `async` from the start.

## Messages

```js
Fw.notify('success', '…');   // success | info | warning | error
Fw.error('…');               // shortcut for notify('error', …)
Fw.warn('…');                // console, only with debug
Fw.debug('…', data);         // console, only with debug
```

The default implementation writes into `#fw_error` and adds the class
`fw-note-<kind>`, so CSS handles the colour. `app2.js` shows how to
replace `Fw.notify` with a Bootstrap toast with an icon and a display time
by kind.

## Language

The texts the library shows the user are in **English** in the code and
are themselves the translation key. All other languages are in one file,
`fw-texts.js`, loaded right after `fw.js`. The language is `Fw.lang`:
from `Fw.init({ lang })`, otherwise from `<html lang>`.

```html
<html lang="cs">
<script src="fw.js"></script>
<script src="fw-texts.js"></script>   <!-- without it, English -->
<script src="fw-agent.js"></script>
```

```js
Fw.t('HTTP {status} while loading {url}', { status: 404, url: u });
Object.assign(Fw.texts.cs, { 'Book saved.': 'Kniha uložena.' });   // the project's texts
```

The client sends the language with every request as the `fw_lang`
parameter, so the server's messages speak the same language
([06](06-server.md#language)). The language can be switched at runtime,
`Fw.setLang('de')`.

A missing translation is shown in English. Another language: add a block
to `fw-texts.js`, say `de: { … }`. Texts for developers (the console) and
for the model always stay in English.

## API overview

| | |
|---|---|
| `Fw.init(cfg)` | start |
| `Fw.send(fn, params, opts)` | a request to the API |
| `Fw.local(cmds)` / `Fw.broadcast(cmds, self)` | local / between windows |
| `Fw.subscribe(name, url, token, key)` / `Fw.unsubscribe(name)` | push |
| `Fw.register(op, fn)` | custom operations |
| `Fw.on(hook, fn)` / `Fw.guards` | lifecycle (`beforeReplace`, `afterReplace`, `beforeSend`) and guards |
| `Fw.nodes(sel)` | normalised `querySelectorAll` |
| `Fw.t(s, vars)` / `Fw.texts` / `Fw.lang`, `Fw.setLang()` | translating user-facing texts, see [Language](#language) |
| `Fw.dispatch(batch, ctx)` / `Fw.line(text, ctx)` | manual entry into the pipeline |
| `Fw.aiInfo()` | what is visible in the windows, for the agent (the `ai_info` command, [18](18-chat.md)) |
| `Fw.agent` | the agent's dialogs, `fw-agent.js` ([16](16-agent-protocol.md)) |
| `Fw.chat` | the chat with the agent, `fw-chat.js` ([18](18-chat.md)) |
