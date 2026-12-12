# 04 — Protocol

## Envelope

One batch per line, **NDJSON** format:

```
{"v":1,"cmds":[{"op":"html","sel":"main","content":"…"}]}
{"v":1,"cmds":[{"op":"html","sel":"top_frame","content":"…"}]}
```

`v` is the protocol version. The envelope is an object so that fields
(`req_id`, `trace`, `ts`) can be added without breaking compatibility.

The client **discards** an empty line or a line of only spaces —
`fw_stream_start()` relies on that.

## Transports

| transport | direction | `ctx.origin` |
|---|---|---|
| `fetch` POST, NDJSON answer | client → server → client | `response` |
| NDJSON stream (continuous flush) | server → client | `response` |
| `BroadcastChannel` | window → windows | `broadcast` |
| SSE through nchan | server → client, asynchronously | `push` |
| `Fw.local()` | within the window | `local` |

The client **always** sends POST. The server reads `$_REQUEST`, though,
so it accepts GET too — deliberately, for projects that link to the BFF
with an ordinary link or call it with `curl`. Whatever must not get into
the access log (passwords, tokens) belongs in the POST body or a header,
never in the URL. Push is one-way only, server → client.

## Request

`POST` to `Fw.cfg.bff`, the body is `FormData` (so `<input type=file>`
works for free). The `function` field is required, the rest are
parameters.

| header | meaning |
|---|---|
| `X-App-Session` | the session token; **never** in the URL |
| `X-App-Serial` | a permanent identification of the installation in the browser |

The client adds both headers to fragment fetches (`op: url`) too, so the
server has no `append_session` and never deals with `?` vs `&`.

On top of that `Fw.cfg.params` are added to every request — in the demo
`skin`, in a real project a tenant, a language or the client version.

## Command target

`sel` is a CSS selector. A bare word (`[A-Za-z0-9_-]+`) is normalised to
`#id`, anything else goes straight to `querySelectorAll`. It is applied to
**all** matches; when the selector finds nothing, it is a warning in the
console, not an error.

## Command reference

The whole set is **eighteen commands** and fits on one screen. This is
the table you only need to print; details are below it.

| op | fields | what it does |
|---|---|---|
| `html` | `sel`, `content` | replaces the element's content |
| `text` | `sel`, `content` | replaces the content **as text**, tags are not rendered |
| `append` | `sel`, `content` | appends at the end |
| `remove` | `sel` | removes the element |
| `url` | `sel`, `url` | the client downloads a fragment and inserts it |
| `attr` | `sel`, `name`, `value` | sets an attribute; `null` removes it |
| `value` | `sel`, `value` | the value of a form element |
| `class` | `sel`, `add[]`, `remove[]`, `toggle[]` | the element's classes |
| `busy` | `sel`, `text`, `pct`, `state` | a "working" overlay over the element |
| `notify` | `kind`, `message` | a message to the user |
| `error` | `code`, `message` | the same with `kind: error` and an HTTP code |
| `debug` | `message`, `data` | to the console, only when `cfg.debug` |
| `session` | `value` | sets the token; `null` = logout |
| `history` | `url` | `pushState` |
| `call` | `fn`, `args[]` | calls a function from `Fw.callable` |
| `subscribe` | `name`, `url`, `token`, `key` | opens a push channel; `key` verifies the signature |
| `unsubscribe` | `name` | closes a channel; without `name` all of them |
| `ai_info` | `win`, `info` | what is visible in a window, put for the agent ([18](18-chat.md)) |

What is **not and never will be** in the table: a command that refers to
"the element that triggered the action", a command to evaluate code and a
command that could read the DOM back. The reasons are in
[02 — Principles](02-principles.md).

### DOM content

| op | fields | what it does |
|---|---|---|
| `html` | `sel`, `content` | replaces the element's content |
| `text` | `sel`, `content` | replaces the content **as text**, tags are not rendered |
| `append` | `sel`, `content` | appends at the end |
| `remove` | `sel` | removes the element |
| `url` | `sel`, `url` | the client downloads a fragment and inserts it |

The address can be anything on the same origin — a static file as well as
an endpoint with GET parameters. The session headers are sent with it (see
above), so the server knows who is asking and may answer accordingly.

It pays off only for a **large, public and cacheable** fragment that the
web server can serve directly, though. For session-dependent content
nothing is saved — it cannot be a static file, so you only pay for an
extra round-trip.
**The default is always `html` — the content travels over the wire in the answer.**

## Who may do what: commands by transport

A batch arrives by four routes and each is trusted differently:

| transport | from | who can send into it |
|---|---|---|
| `response` | the answer to our request | only our server |
| `local` | our own `Fw.broadcast(…, includeSelf)` | only our page |
| `push` | nchan | anyone who knows the channel id |
| `broadcast` | `BroadcastChannel` | **any page on the same origin** |

So the client does not let everything through from every route. The
default set is in `Fw.access`, an extension belongs in that installation's
`config.js` and is written as a **difference**, not a full list —
otherwise the next release with a new command would be left out.

```js
Fw.init({ bff: '…', access: { broadcast: ['value', 'text', 'class', 'notify', 'html'] } });
```

The unsigned set deliberately has **no `html`**: `innerHTML` does not run
`<script>`, but `<img src=x onerror=…>` does. `html` through push or
broadcast is therefore running code, not drawing. For the same reason it
has no `attr` (it overwrites a link's `href`), nor `url`, `call`,
`session` and `subscribe`.

### Signed batch

Whoever needs to send `html` by push too signs the batch:

```php
fw_publish(STREAM_PUB_URL, $token, $cmds, 2.0, $key);
```

On the wire a signed string then arrives instead of `cmds`:

```json
{"v":1,"sig":"<hmac-sha256 hex>","p":"[{\"op\":\"html\",…}]"}
```

**Exactly the text that is sent** is signed, and it is sent as a string.
If the array were signed and the client serialised it again,
`json_encode` and `JSON.stringify` would drift apart and the signature
would occasionally not match for no obvious reason.

**The key must be something other than the channel token.** The token is
also the channel name, so everyone allowed to publish into it knows it —
signing with it would mean writing the key on the door it locks. The key
reaches the client only through the `subscribe` command, i.e. a server
answer, and never travels through the channel.

It is verified as HMAC-SHA256 through WebCrypto. Without `crypto.subtle`
(i.e. outside a secure context) it is not verified and the batch falls
back to the unsigned set — it should fail closed. The same when the key
for the channel has not arrived. A batch whose signature can be verified
and **does not match** is discarded entirely.

Even the signed set is **narrower than `response`**: it has no `session`,
`call`, `url` or `subscribe`. Push goes through a broker, so an
intercepted batch can be replayed; for drawing that is harmless, for
`session` it would be a forged session.

### Element properties

| op | fields | what it does |
|---|---|---|
| `attr` | `sel`, `name`, `value` | sets an attribute; `value: null` removes it |
| `value` | `sel`, `value` | the value of a form element |
| `class` | `sel`, `add[]`, `remove[]`, `toggle[]` | classes |

### Busy

| op | fields | what it does |
|---|---|---|
| `busy` | `sel`, `text`, `pct`, `state` | a "working" overlay over the element |

`state` missing = running, `done` = confirms in green and disappears after
0.7 s, `off` = gone immediately. `pct` missing = a spinner, `pct` is a
number 0–100 = a bar.

```json
{"op":"busy","sel":"main","text":"Preparing…"}
{"op":"busy","sel":"main","text":"Computing…","pct":40}
{"op":"busy","sel":"main","state":"done","text":"Done"}
```

Spinner and bar **are not two types**. You can start without `pct` while
it is not known how much there will be, and switch to percentages the
moment it is clear.

Three rules the framework keeps so the server does not have to:

1. **One window = one overlay.** The caller can therefore send
   "preparing / computing / finishing" in a row without any state on the
   client.
2. **Anything else that arrives into that window removes the overlay.**
   So there is no need to send `state: off` on the happy path — the
   overlay disappears the moment the result arrives. It is watched in the
   dispatcher, not in the operation.
3. **Nothing is drawn for the first 300 ms.** An operation that finishes
   sooner shows nothing at all. A flash feels slower than silence.

For an element taller than the screen, the overlay content is **not drawn
in its geometric centre** — that could easily be outside the viewport and
the user would stare at a blurred area without a single piece of
information. The content sits in an inner strip `.fw-busy-in` with
`position: sticky`, so the browser itself keeps it in the visible part
and at the same time does not let it out of the overlay. No scroll
measuring, no resize listener; for a short element nothing changes.

The look is changed by overriding `Fw.busyRender(host, box, state)`, just
as with `notify`. If you write your own rendering, **keep the content
inside `.fw-busy-in`** — otherwise you lose this behaviour. The controller
`Fw.busy()` is not overridden — it contains exactly the bookkeeping from
points 1 to 3.

**Sent in the same batch as the slow work, it is useless**, because the
batch arrives only with the result. It must go ahead: by stream, or by
push. See [11 — Deployment](11-deployment.md).

For a mere "wait, working" you do not need the server at all, though —
that is what the `data-busy` attribute is for, see
[05 — Client](05-client.md). Send the `busy` operation when you have
something to say: percentages, a phase, a count. That is information only
the server knows.

### Messages

| op | fields | what it does |
|---|---|---|
| `notify` | `kind`, `message` | a message to the user; `kind` = `success`, `info`, `warning`, `error` |
| `error` | `code`, `message` | the same with `kind: error` and an HTTP code |
| `debug` | `message`, `data` | to the console, only when `cfg.debug` |

A message about the result of an operation **does not belong in the
page**. A save is announced with `notify` and `main` immediately renders
what the user should see next — typically the list they came from. That
drops the intermediate "saved" page nobody wants to click through anyway:

```json
{"op":"notify","kind":"success","message":"The alias was saved."}
{"op":"html","sel":"main","content":"…list…"}
{"op":"history","url":"#?function=page_hosting_aliases"}
```

### State and control

| op | fields | what it does |
|---|---|---|
| `session` | `value` | sets the token; `null` = logout |
| `history` | `url` | `pushState` of the screen address; Back sends this address; ignored after a form submit |
| `call` | `fn`, `args[]` | calls a function from `Fw.callable` |
| `subscribe` | `name`, `url`, `token`, `key` | opens a push channel; `key` verifies the signature |
| `unsubscribe` | `name` | closes a channel; without `name` all of them |

### Custom operations

A project adds its own through `Fw.register('name', fn)`. The registry is
the only place that decides what each `op` does — the core does not
change.

```js
Fw.register('sync_note', function (cmd, ctx) {
    document.getElementById('sync_note').textContent =
        ctx.origin === 'broadcast' ? 'from another window' : 'here';
});
```

## Order and atomicity

Commands are applied **strictly in array order**, sequentially, with
`await`. That is why `session` must stand before commands that trigger a
request.

## Errors

| when | how |
|---|---|
| before the first byte | HTTP status (400/401/403/404/500) **and** a body with `op:"error"` |
| after the first byte | only an `op:"error"` command |

The client handles both the same way. A failed login **is not a protocol
error** — it is a normal application state, i.e. HTTP 200 and a redrawn
form.

## Fragments must not contain `<script>`

`innerHTML` does not run scripts. To run code there is the `call`
command, sent **after** the `html` command. It is also friendlier to CSP.

## Versioning

A new operation = a backwards-compatible change; an old client reports it
as unknown and carries on. Changing the meaning of an existing operation =
raising `v`.
