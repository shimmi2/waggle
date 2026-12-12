# 12 — Troubleshooting and traps

Everything in this chapter is something we really ran into while
building. Each cost time you do not have to spend again.

Problems with the agent and the chat are in the table at the end of
[19 — AI: deployment and configuration](19-ai-deployment.md).

## The stream is delivered in blocks, not smoothly

**Symptom:** the progress bar jumps every ~4 s instead of growing
smoothly.

**It is not PHP.** On PHP's built-in server (7.4 and 8.4) batches are
delivered exactly every 0.1 s. Apache `mod_proxy_fcgi` holds them.

**What does not help:** padding at the start of the stream. Tried up to
64 kB.

**What helps:** `flushpackets=on` on the proxy worker (see
[11 — Deployment](11-deployment.md)), or using push instead of the
stream.

**By the way:** `flush_answer()` pushes through **all** output buffer
levels. A plain `ob_flush()` would only pour the batch into PHP-FPM's
implicit 4 kB buffer and the client would see it only after it filled.

## The "working" spinner shows only with the result

A `busy` command sent in the **same batch** as the slow work solves
nothing — the batch arrives whole at once, i.e. when it is done. It must
go ahead:

* **by push** — `fw_publish()` before the long operation; it is a POST to
  localhost, Apache is not on the path and nothing holds it. This is the
  easy way;
* **by stream** — `fw_stream_start()` and `flush_answer()`, but then you
  run into the previous point about blocks.

The other possible reason nothing shows: the operation finished within
300 ms. That is not a bug, it is intentional — below that limit the
overlay is not drawn, because a flash feels slower than silence.

## After distributing the library the whole API returns 500

```
PHP Fatal error: Cannot redeclare function in_rows()
(previously declared in lib/fw.inc) in lib/inc/app.inc on line 85
```

A new library version brought a function the project had long since
written itself. PHP crashes on a double declaration with a fatal error
even before the first line of the endpoint, so **not one page returns
500, but everything**.

It happened in release 1.2.2, where `req_rows()` (today `in_rows()`) was
added to `fw.inc` — and both derived applications had it in their
`app.inc`.

Since 1.6.0 `fwdeploy.sh` looks for a collision **per tier**. A tier is a
directory in which one process runs; a library file marks it by lying in
it (and when it lives in `inc/` or `lib/`, the tier is one level up,
where the entry point is). The whole tier is searched, but foreign tiers
are skipped: a three-tier application has `io.inc` in `bff/` and in
`api/inc/`, and those two processes never meet in one include graph.

Narrowing to just the directory of `fw.inc`, as 1.5.0 did, was too
little — it missed a collision one directory over, exactly the case that
brought 1.2.2 down.

**Fix:** delete the project's copy, the library has that function too.
Never the other way round and never through `function_exists()` — that
would mean that depending on the library version, sometimes its
implementation is silently called and sometimes the project's.

**Prevention:** `tools/fwdeploy.sh` has reported it in advance since
1.2.2 and refuses to distribute. So it pays to run `--check` against all
targets before a release; `php -l` alone does not find this class of
error, because each file is fine by itself.

## CORS: "Access-Control-Allow-Origin does not match"

**Symptom:** the browser blocks the SSE connection and the message has
**several origins separated by a comma**.

**Cause:** the header is in the answer **twice**. nchan does CORS itself
and reflects the request's `Origin`; every custom
`add_header Access-Control-*` adds a second one. The browser joins both
with a comma and the result is invalid.

**The fix is to remove, not add.** No `add_header Access-Control-*` in
the nchan location.

**How to tell:**
```bash
curl -s -D - -o /dev/null -H "Origin: https://host" "https://host:8443/nchan/sub?token=x" \
  | grep -ci access-control-allow-origin      # must be 1
```

## Push stops working after the computer sleeps

**Symptom:** after the page loads push works, after a longer idle time or
after the laptop sleeps it no longer does. A reload fixes it. The nginx
access log shows **403** for `/nchan/sub`.

**Cause:** `nchan_subscribe_existing_channels_only on`. nchan cancels a
channel without subscribers after `nchan_message_timeout`, and by this
directive a new subscription may not create it. `EventSource` reconnects
by itself after a connection outage, but after an HTTP 403 it gives up
for good.

**Fix:** turn the directive off. `limit_conn` protects against creating
channels in stock. The example configuration contained it up to release
1.10.

## Push does not arrive when the screen is large

**Symptom:** small messages arrive, a large one does not. The PHP log
says "push rejected, HTTP 413", the nginx error log "client intended to
send too large body".

**Cause:** `client_max_body_size` on `/nchan/pub`, default **1 MB**. In a
signed message the HTML is wrapped in JSON twice, so it grows.

**Fix:** `client_max_body_size 4m;` in `location /nchan/pub`. But a
screen that has over a megabyte more likely needs paging.

## The session cache silently does not work

**Symptom:** the application runs, it just calls `session_check` on every
click.

**Cause:** the `BFF_CACHE_DIR` directory was created by someone other
than the web server, typically root from the command line. Since 2.0.0
it is in the log.

**Fix:** `chown www-data` on that directory.

## nchan returns 403 when testing with curl

**Symptom:** the subscriber endpoint returns 403 even though everything
is right.

**Cause:** `nchan_subscriber eventsource` requires the header
`Accept: text/event-stream`. The browser sends it itself, curl does not.

```bash
curl -N -H "Accept: text/event-stream" "https://host:8443/nchan/sub?token=…"
```

When you see **499** in the access log for a request from the browser,
it means the connection was established and the browser cancelled it
itself — so the error is on the CORS side, not nchan's.

## www versus without www

**Symptom:** CORS does not match even though the origin is allowed.

**Cause:** the subscription URL is hard-coded with `www`, the page runs
without it (or the other way round).

**Fix:** derive the URL from the request host (`stream_sub_url()`).
`Host` is client input, so it belongs through a character check.

## The template reinitialises a hundred times a second

**Symptom:** a reinitialisation message repeats in the console, the
application is jerky and reactions are not immediate.

**Cause:** the `afterReplace` hook calls the template init after
**every** swap. The progress bar changes only the text in one `<span>`.

**Fix:** reinitialise only when the delivered piece really contains
something the template handles — see [08 — Integration](08-integration.md).

## A fragment contains a `<script>` that does not run

`innerHTML` does not run scripts. It is not a framework bug, it is
browser behaviour. Use the `call` command sent after the `html` command.

## Mixed content

From an https page an `EventSource` to http cannot be opened. The browser
blocks it without warning. The subscriber endpoint must have TLS.

## The spinner hangs after a short operation

The overlay was over `#busy_zone`, the result came into `#busy_out`
inside it — and auto-cleanup did not recognise it, because it judged the
hit only **downwards**, on itself and its descendants. The scheduled
drawing then ran at 300 ms into the void and the spinner stayed hanging.

Since 1.7.2 the hit is judged in both directions: redrawing **part** of
the area the overlay hangs over ends it too. The server commonly redraws
only the bit where the result is.

The "done" flash is not interrupted, though. It is an explicit "show the
result for a moment" and an answer arriving right after it should not
swallow it — otherwise `fw_busy_done()` followed by `send_answer()` would
never be visible.

## `?x[]=1` crashes the endpoint

On PHP 8 `addslashes()` and most string functions throw a `TypeError` on
an array, i.e. HTTP 500. It is a DoS with one parameter. `in_str()`
returns an empty string for an array.

## An empty error frame after start

When `#fw_error` has a class the framework draws (say Bootstrap
`.alert`), it hangs empty after start. `Fw.init()` therefore empties and
hides it; keep that in mind when styling it yourself.

## The Back button stopped working

After switching to partial redrawing, history does not fill by itself.
Add a `history` command to navigations — and **never after a form
submit**, replaying a POST with the Back button is always wrong.

## A page calls a method on `null`

**Symptom:** `Call to a member function tsquery() on null` in the middle
of a page.

**Cause:** the dispatcher includes pages **inside a function**, so their
top-level code runs in function scope. The old `mysql_query()`-style API
was a plain function with an implicit connection and needed no variable;
`$db->tsquery()` needs it.

**Fix:** `global $db, $pdb;` in the dispatcher and in every function that
works with the database. It is typically missing in functions that never
declared a global before.

## Lint does not find the bug

`php -l` reveals only parse errors. Not these:

* an undefined function (`db_esc()` missing in a library the project did
  not load)
* an unquoted key `$_REQUEST[from]` — fatal on PHP 8 **only at runtime**
* division by zero — a warning on PHP 7, `DivisionByZeroError` on PHP 8

That is why a checker pays off that loads the same set of libraries as
the production entry point and goes through every function call with the
tokenizer:

```php
$def = array_flip(array_map('strtolower', array_merge(
    get_defined_functions()['internal'], get_defined_functions()['user'])));
// … for each T_STRING followed by '(' check isset($def[$name])
```

It reveals a missing function before the user does.

## The answer is not JSON

When an endpoint prints anything outside `send_answer()` (echo, notice,
BOM), it breaks NDJSON. `fw_boot()` therefore turns off `display_errors`
and opens a catching buffer; stray output is sent as `op:"debug"` with
`FW_DEBUG`.

## A change in `fw.js` does not show

Symptom: a new client feature (an attribute, an operation) does not work,
even though the file on the server is right and `curl` downloads it with
the change. Other things work.

The browser has an older `fw.js` in its cache. The shell loads it without
a version in the URL and Apache sends no `Cache-Control` with it, so a
heuristic is used.

Verifying it is one word in the console:

```js
typeof Fw.clear        // "undefined" -> an old fw.js is running
```

Fix now: a hard reload. Fix for good: revalidate the development files.

```apache
<Directory /var/www/hosting/e/example>
    <FilesMatch "\.(js|html)$">
        Header set Cache-Control "no-cache, must-revalidate"
    </FilesMatch>
</Directory>
```

`no-cache` does not mean "do not store" — the file is stored, but the
browser always asks and gets 304 if nothing changed.

Before you start looking for a bug in the code, rule this out first. It
costs ten seconds and the opposite order costs half an hour.
