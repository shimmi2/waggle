# 06 — Server (`fw.inc` + `io.inc`)

Two files. They handle neither the database, nor templates, nor
authentication — that is the project's business.

`io.inc` is input and output hygiene and **knows nothing about the
protocol**: reading from the request, escaping into HTML, encoding JSON.
`fw.inc` is Waggle and loads `io.inc` itself, so it must lie next to it.

That split is not tidying up. A three-tier application has a data API
that should not load the protocol between the BFF and the browser — but
needs exactly the same input hygiene. Each layer used to write it again,
and two copies of the same thing drift apart sooner or later. Inputs are
the last thing allowed to drift.

**Never both in one process.** `fw.inc` already contains `io.inc`;
loading `io.inc` once more means a double declaration and a fatal error
before the first line of the endpoint. `tools/fwdeploy.sh` watches for it.

AI from release 2.0 (agent, MCP server, chat) lies next to the library in
optional files, [15 — AI in the application](15-ai-overview.md).
Ready-made building blocks — starter templates, components — are being
prepared separately, [14 — Roadmap](14-roadmap.md). Nothing changes about
the library's boundary: they are examples and tools, not dependencies.

## Start

```php
require __DIR__ . '/config.inc';   // overrides the framework defaults
require __DIR__ . '/../fw.inc';    // pulls in io.inc itself
fw_boot();
```

A layer without the protocol — a data API, a cron job, anything that just
needs to read input safely — loads only `io.inc` and does not call
`fw_boot()`:

```php
require __DIR__ . '/io.inc';
```

`fw_boot()` turns off `display_errors` (a notice in the middle of the
answer would break NDJSON), discards PHP-FPM's implicit buffer, opens its
own catching buffer, registers a shutdown handler and answers a CORS
preflight.

## Inputs

The framework guarantees **three things and nothing more**: a scalar
string of limited length without a NUL byte.

```php
$a  = in_str('name', 128);      // string, trimmed, without NUL
$n  = in_int('count');          // int — a number cannot be injected anywhere
$f  = in_float('price');
$s  = in_header('X-App-Session');   // session token
$i  = in_header('X-App-Serial');    // installation identification in the browser

is_word($function)           // ^[A-Za-z0-9_-]+$ via strspn (41 ns)
```

**A naming convention.** `in_*` **reads** from the request — `in_str`,
`in_int`, `in_float`, `in_rows`, `in_header`. `is_*` **reads nothing**, it
only answers yes/no about a value you already hold — today only
`is_word()`. It is easy to be fooled: `is_word('op')` looks like a getter
and yet only confirms that the word "op" is a word.

The data API in `examples/library`, which deliberately does not load
`fw.inc`, uses the same names — so the set is learned once. Note, though,
that these are then **two definitions of the same names**: only one may be
in a process, otherwise PHP crashes on a double declaration.
`fwdeploy.sh` watches for it, see [12 — Troubleshooting](12-troubleshooting.md).

The original `req()`, `req_int()`, `req_float()`, `req_rows()` and
`req_header()` remain as aliases and will not be removed in protocol v1 —
hundreds of calls in existing projects hang on them. In new code write
`in_*`.

Trimming is by bytes, but **never into the middle of a character**. A
plain `substr()` can hit the cap between the two bytes of one "ž"; the
result is then not valid UTF-8, `json_encode()` returns `false` and the
client gets an empty answer with HTTP 200 — neither an error nor data.
`FW_MAXLEN` is a hard cap: whoever asks for more gets `FW_MAXLEN`.

`in_str()` returns an empty string when an array arrives (`?x[]=1`) —
without that any endpoint on PHP 8 would crash with a `TypeError`.

The client sends two headers and it is good not to confuse them.
**`X-App-Session`** is the session token: the server changes it with the
`session` command and it is the thing that decides about the login.
**`X-App-Serial`** is a permanent identification of the installation in
the browser — it survives logout and closing the window and serves to
tell that a request came from the same device. Both are client input like
any other, so neither proves anything by itself; how trust is built from
them is in [10 — Security](10-security.md).

Table forms send `fd[i][column]`, which the scalar getter does not let
through. For them there is `in_rows()`, which lets through only a
two-level array of scalars with limits on the number of rows and the
length of values:

```php
foreach (in_rows('fd', 500) as $i => $row) {
    $id  = intval($row['id'] ?? 0);
    $txt = db_esc($row['name'] ?? '');
}
```

No regular expressions, no extensions, no modification of data except
trimming the length and removing NUL.

## Answer

```php
send_answer(['op' => 'html', 'sel' => 'main', 'content' => $html]);
send_answer([ ... , ... ]);     // an array of commands too
finish_answer();                // sends; also called automatically at the end
```

`send_answer()` **only queues**. The answer is therefore atomic: until the
script finishes, not a byte has left.

## Errors

```php
throw_http_error(400, 'The name is required');
```

Before the first byte it sets the HTTP status and sends `op:"error"`.
After the first byte it sends only the command. The shutdown handler
catches fatal errors too and turns them into `op:"error"` with code 500 —
the NDJSON stays intact.

With `FW_DEBUG` the message contains the file and line. **Turn it off in
production.**

## Serving pages directly

For migrating old files that just print something:

```php
start_direct_answer(['sel' => 'main']);   // from now on output is captured
require "$PAGES/$function.inc";           // the original file unchanged
finish_direct_answer();                   // buffer -> html command
```

## Deep links

At start the client always sends `index`. After a reload (`restore`) or
with a link from outside (`deepLinks`) it attaches the `fw_route`
parameter with the screen address (`function=books&q=x`). Anyone can write
a link from outside, so only a screen the BFF **lists explicitly** opens:

```php
if ($function === 'index' && ($r = fw_route(['books', 'genres', 'rentals']))) {
    [$function, $p] = $r;
    $_REQUEST += $p;     // the real request wins
}
```

Parameters from the link are only **added** — what the client sent itself
(`Fw.init` `params`: skin, language, tenant) the link does not overwrite.
`fw_route()` takes only plain values from the link, no nested arrays.

`fw_route()` returns `[function, parameters]`, or `null` when the link is
missing or points outside the list — then it continues with the start
screen. Actions (`do_delete`) never belong in the list: a link from
outside would perform it in the name of whoever clicked it. A server
without a list simply does not read `fw_route` and behaves as before.

A screen opened this way arrives **instead of `index`**, i.e. on an empty
page: it must draw the menu and the bar too and subscribe to push, not
just `#main`. The library handles it with a flag that switches
`main_only()` to the whole frame.

## Stream

```php
fw_stream_start();                 // breaks through the web server buffer
foreach (...) {
    send_answer($cmds);
    flush_answer();                // sends the queue right away
    if (connection_aborted()) exit;
    usleep(100000);
}
```

`flush_answer()` pushes through **all** output buffer levels. Without that
the batch would just fall into PHP-FPM's implicit 4 kB buffer.

`fw_stream_start()` sends 8 kB of spaces, which the client discards. It
helps with proxies that flush when the buffer fills; on Apache with
`mod_proxy_fcgi` it **does not help** — see
[12 — Troubleshooting](12-troubleshooting.md).

A stream holds a web server process the whole time. For anything longer
than a few seconds, push is better.

## Busy

```php
fw_busy('#list', 'Assembling data…');          // spinner
fw_busy('#list', 'Processing…', 40);           // bar at 40 %
fw_busy_done('#list');                         // "Done" in green, gone after 0.7 s
fw_busy_off('#list');                          // gone immediately
```

They are only command builders — they send nothing themselves. They are
useful only when they reach the client **before** the result, i.e. sent
asynchronously: by stream, or by push. In the same batch as the slow work
they do nothing, because that batch arrives only with it.

It simplifies writing more than it seems, because of two things the
framework watches:

* **One target can be sent to repeatedly.** "Preparing…",
  "Computing… 40 %", "Finishing…" are three ordinary calls in a row. No
  three overlays arise, the one is just updated, and the caller does not
  need to remember whether one is already hanging there.
* **It cleans up by itself.** As soon as the result arrives into the same
  window, the framework removes the overlay. On the happy path there is
  therefore no need to send `fw_busy_off()` — and above all it cannot
  happen that a spinner stays hanging somewhere after an error because
  the cleanup was forgotten.

The overlay's behaviour is described in detail in
[04 — Protocol](04-protocol.md).

## Push

```php
fw_publish(STREAM_PUB_URL, $token, $cmds);   // false = the broker is not running
```

A short POST to localhost, no permanently running PHP process. It makes
sense to test the return value right at the start, while an honest HTTP
status can still be returned.

**How it gets into the browser.** The client has an open **SSE**
connection — *Server-Sent Events*, a standard part of the browser
(`EventSource`). It is a one-way channel server → client over ordinary
HTTP that stays open and through which the server sends messages whenever
it likes. Compared with WebSocket it is simpler: it has no protocol or
handshake of its own, passes through proxies like an ordinary request, and
**the browser reconnects by itself after an outage** and picks up what it
missed through `Last-Event-ID`. Compared with polling there is no
querying in vain.

Being one-way does not matter, because we already have the other
direction: the client asks with an ordinary request. So Waggle needs only
what SSE offers.

That channel is held not by PHP but by nchan in nginx. PHP only publishes
into it briefly and ends, so it holds no connection and does not occupy
an Apache worker. The setup is in [11 — Deployment](11-deployment.md).

## Configuration

The framework uses `defined() || define()`, so a project overrides the
defaults by defining them **before** loading `fw.inc`:

| constant | default | meaning |
|---|---|---|
| `FW_V` | `1` | protocol version |
| `FW_MAXLEN` | `65536` | a **hard** cap on field length; `in_str()` cannot ask for more |
| `FW_CORS` | `''` | `''` no CORS (same origin), `'*'` reflects any Origin, or a comma-separated list of addresses |
| `FW_DEBUG` | `false` | the error message reveals paths |
| `FW_STREAM_PAD` | `8192` | padding for `fw_stream_start()` |

## Language

Messages for the user are in English in the code and are themselves the
translation key. `fw_t()` in `io.inc` translates them by
`$GLOBALS['FW_TEXTS'][language]`. All languages are in one file,
`fw-texts.inc`, loaded **after** `fw.inc`:

```php
require __DIR__ . '/fw.inc';
require __DIR__ . '/fw-texts.inc';  // without it, English
fw_boot();                          // takes the language from the fw_lang parameter

fw_busy_done('#list');              // "Done" / "Hotovo"
throw_http_error(400, fw_t('Message is too long'));
fw_t('Done, steps: {n}.', ['n' => 3]);
$GLOBALS['FW_TEXTS']['cs']['Book saved.'] = 'Kniha uložena.';   // the project's texts
```

`fw_lang()` chooses the language. `fw_boot()` sets it from the `fw_lang`
parameter the client sends ([05](05-client.md#language)); `cs-CZ` is
shortened to `cs` and anything other than letters is discarded. The
project may override it after `fw_boot()`, say from the user's profile:
`fw_lang($me['us_lang'])`. That also helps with the agent — the MCP server
calls the BFF without `fw_lang`, so screens from the agent otherwise speak
the default language.

The project's entries win over the library's, whether set before
`fw-texts.inc` or after it. A missing translation stays in English. Texts
for the model (tool descriptions, validation errors in MCP) are not
translated — the model reads English best.

## API overview

| | |
|---|---|
| `fw_boot()` | initialisation, the first line of an endpoint |
| `in_str()`, `in_int()`, `in_float()`, `in_rows()`, `in_header()`, `is_word()` | inputs — **`io.inc`** |
| `esc()`, `json_text()` | output — **`io.inc`** |
| `fw_t()`, `fw_lang()` | translating user messages, see [Language](#language) — **`io.inc`** |
| `req()`, `req_int()`, `req_float()`, `req_rows()`, `req_header()` | **deprecated** aliases from 1.4.0 and older |
| `send_answer()`, `flush_answer()`, `finish_answer()` | answer |
| `throw_http_error()` | error |
| `start_direct_answer()`, `finish_direct_answer()` | capturing output |
| `fw_stream_start()` | starting a stream |
| `fw_busy()`, `fw_busy_done()`, `fw_busy_off()` | the "working" overlay |
| `fw_publish()` | publishing into a push channel |
| `fw_publish()` from the agent | with `__agentic=1` sends nothing unless the last parameter is `true` ([15](15-ai-overview.md)) |
| `fw_publish_agent()` | an agent message, always signed ([16](16-agent-protocol.md)) |
| `fw_ai_info($info, $win)` | the `ai_info` command: what the user has in front of them ([18](18-chat.md)) |
| `in_agentic()`, `in_check_only()` | flags from the agent — **`io.inc`** |
| `in_has()`, `in_ids()` | did a parameter arrive? a list of ids "12,5,907" ([15](15-ai-overview.md)) — **`io.inc`** |
| `fw_route()` | a deep link only to listed screens |
