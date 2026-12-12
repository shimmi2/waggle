# 07 — Application

## Structure

```
examples/basic_demo/bff/
  config.inc        ALL settings in one place, loaded first
  index.php         dispatcher
  inc/
    app.inc         esc(), render(), project helper functions
    auth.inc        login and permissions
    stream.inc      push channels and tokens
  bin/              background workers (.htaccess: Require all denied)
  data/             runtime writes       (.htaccess: Require all denied)
  pages/plain/      fragments for examples/basic_demo/app
  pages/lte/        fragments for examples/basic_demo/app-adminlte
```

`pages/` is entirely closed to HTTP. `index.php` reads fragments from the
filesystem, the browser never downloads them.

## The three windows the application is divided into

It is not mandatory, but most business applications naturally fall into
three windows — and once that is accepted, running the application is
trivial:

| window | what is in it | how often it changes |
|---|---|---|
| `left_menu` | navigation | usually **only at login and logout** |
| `top_frame` | status data — the number of things to handle, quick links | occasionally, and only those |
| `main` | the actual work | **all the time** |

It follows that the vast majority of answers touch only `main`. The menu
is redrawn twice per session and the top frame only when the number it
shows changes.

`main` is then worth splitting further into **a filter window and a
results window**. The filter stays put along with the focus and only the
table below it is redrawn, so the user can keep typing. A typical cycle
looks like this:

```json
{"op":"html","sel":"#goods_results","content":"…table…"}
```

And that is all. No state on the client, no model to synchronise — the
server holds the state model and the client only renders what it gets.

## Skins — but only in the example

**This is a choice of the demo, not a recommendation for production.**
Two fragment sets are here to show that the markup can be swapped without
moving anything else. A real project usually has **one template** and its
focus somewhere else entirely: in many simple endpoints and in getting
things done. Whoever really needs skin switching adds it.

The application sends the skin in every request:

```js
Fw.init({ bff: '../bff/', params: { skin: 'lte' } });
```

```php
$skin  = in_str('skin', 8) === 'lte' ? 'lte' : 'plain';
$PAGES = __DIR__ . '/pages/' . $skin;
```

Endpoints, session and protocol do not differ between skins. **Only the
markup** differs — which is exactly the boundary where a template belongs.
That is why a third skin can be added without a single change to the
logic.

## Endpoint template

**This is the most important page of the whole documentation.** The
framework does not guarantee security, only input hygiene — see
[02 — Principles](02-principles.md), rule 10. Everything else rests on
every endpoint looking like this and in this order. It is **a condition,
not a style**.

It can be handed to a person or a language model with the same result,
and that is exactly why there is no extra layer here.

```php
case 'save_form_test':
    /* 1. inputs — always first, never touch $_REQUEST directly */
    $name  = in_str('name', 128);
    $count = in_int('count');

    /* 2. semantics — cheap checks, no database lookups */
    if ($name === '')              throw_http_error(400, 'The name is required');
    if ($count < 1 || $count > 99) throw_http_error(400, 'The count must be 1 to 99');

    /* 3. session */
    if ($user === null)                 throw_http_error(401, 'You are not logged in');

    /* 4. permission */
    if (!acl_check($user, 'save_form')) throw_http_error(403, 'You do not have permission');

    /* 5. work */
    db_save($name, $count);

    /* 6. answer */
    send_answer(['op' => 'html', 'sel' => 'main',
                 'content' => render("$PAGES/form_done.inc", ['name' => $name])]);
    break;
```

The order is not arbitrary:

* **Inputs first.** `$_REQUEST` is touched nowhere else. Once people get
  used to touching it directly, it stops being true that inputs are
  sanitised, and nobody notices.
* **Semantics before the session**, on purpose. It is cheap, costs no
  database lookup, and so an unauthenticated attacker gets to nothing
  expensive.
* **Session before permission**, because without an identity there is
  nothing to verify.
* **Work only after all checks**, so the answer stays atomic. Until the
  script finishes not a byte has left, and an honest HTTP status can
  still be returned.

### The only allowed exception

The session check may be **shared by a whole API module** — once at the
top of the dispatcher instead of in every `case`. It makes sense for a
module where unauthenticated access is ruled out on principle, say
`admin/*`.

Nothing else may be left out. Least of all the permission: that is always
a matter of the specific endpoint, because "logged in" and "may do this"
are two different questions.

### Where it does not end

The template guards **the way in**. There are more ways out, and each has
its own rule:

* no value goes into SQL without parameter binding or escaping, **and
  that includes the quotes around a string** — `WHERE a='$x'` with a
  sanitised `$x` is fine, `WHERE a=$x` for a string is not;
* nothing goes into HTML without `esc()`;
* nothing goes into a file path that did not pass `is_word()`;
* nothing goes into a shell without `escapeshellarg()`.

The framework does none of this for you — it cannot, because it does not
know where the value is headed. All of it is expanded in
[10 — Security](10-security.md).

**The security of the whole application stands or falls on this.** An
endpoint that breaks the template is a hole no matter how well the rest
is written.

## A page as a file

When the dispatcher serves `page_xxx` by looking for `pages/xxx.inc`,
**porting a page means writing one file and nothing else** — no entry in
the `switch`, no registration.

The page gets the globals (session, connection), reads its inputs, checks
the permission, does the work and renders. It **does not report the
result of the operation into the page**:

```php
if ($cmd === 'save') {
    // … validation and write …
    bff_notify('success', 'The alias was saved.');
    bff_goto('hosting_aliases');    // the list is rendered instead of this page
    return;
}
```

The dispatcher handles `bff_goto()`: after the page finishes, it renders
the other one in its place and rewrites history, so the Back button fits.

### Redrawing only part of the page

A listing with a filter is worth splitting into two targets — the filter
and the table — and when filtering, sorting or running a bulk action,
redrawing **only the table**. The main gain is not the amount of data,
but that **the cursor and focus stay in the filter**; redrawing the whole
area while typing into a search field is unusable.

```php
if ($partial) bff_partial('#users_table');   // otherwise the whole #main is rendered
```

The dispatcher then sends `html` to that selector **and does not write
history** — a fragment without the skeleton must not be reachable with
the Back button. Forms never write to history, so the filter is safe by
itself; for links (sorting, bulk actions) `bff_partial()` ensures it.

Returning from editing sends the whole `#main` — that restores the
skeleton.

**Trap:** the target page reads the same `$_REQUEST`. If `cmd=mdel` and
`id` stayed in it, it would perform the action **a second time**. They
must be cleared before rendering the target.

## Templates

The framework has no template system. The demo uses `render()` — a plain
`include` into a buffer:

```php
function render(string $file, array $vars = []): string {
    extract($vars, EXTR_SKIP);
    ob_start();
    require $file;
    return (string)ob_get_clean();
}
```

In the fragment you then write normal PHP and **every variable goes
through `esc()`**:

```php
<tr><th>User</th><td><?= esc($user['name']) ?></td></tr>
```

## The `page_*` shortcut

`function=page_xxx` serves `pages/<skin>/page_xxx.html` (static) or
`.inc` (generated) through the output buffer, without a single line in the
`switch`.

The path is safe by construction — `is_word()` lets through no `/`, `.`
or NUL. It is the main entry gate for migrating old pages.

## The session in the demo

A signed token, no storage:

```php
$payload = base64url({u: login, s: serial, exp: time});
$token   = $payload . '.' . base64url(hmac_sha256($payload, AUTH_SECRET));
```

The token is bound to the installation serial, so a stolen token does not
pass on another device. In a real application a database or Redis belongs
here — the framework knows nothing about the session, it only carries it
in a header.

## Background workers

```php
stream_spawn(__DIR__ . '/bin/worker_progress.php', ['token' => $tok]);
```

It writes the arguments into a temporary file with mode 0600, starts PHP
in the background and ends. The token is not passed through `argv`,
because `argv` is visible in `ps` to all users of the machine.

The worker is in `bin/`, which is closed to HTTP, and starts with a
`PHP_SAPI !== 'cli'` check.

## Demo endpoints

| function | shows |
|---|---|
| `index`, `do_login`, `do_logout` | a complete screen, `session`, `subscribe` |
| `form_test`, `save_form_test` | a form, validation 400/401/403 |
| `page_about`, `page_time` | the `page_*` shortcut, static and generated |
| `ping` | fine-grained addressing — `html` + `class` + `attr` without redrawing the card |
| `sync` | sync between windows, a custom operation |
| `progress_run` | stream, PHP holds the connection for 10 s |
| `progress_push` | push, PHP answers in ~20 ms |
| `boom` | a fatal error → 500 with intact NDJSON |

## Components

A component is an endpoint like any other — it differs only in drawing
into its own window and talking to the host page through the protocol,
not PHP.

A typical case is picking a value into a form (an address from a
register, a customer). In the old application it was `window.open()` on a
separate script that returned the result through
`opener.document.<form>.<field>.value` and closed itself. It thereby knew
someone else's form by name and lived and died with `window.opener`.

Here it goes like this:

1. Next to `#main` the shell has another, empty window `#overlay`. Empty = closed.
2. The host opens the component with a link and sends it **the ids of its fields**:
   `#?function=page_pick_ruian&target=us_contact&dsc=us_contact_dsc`
3. The component draws into `#overlay` (`bff_partial('#overlay')`). It
   searches, pages, filters — all in its own window.
4. On selection it sends the host two `value` operations and prints nothing:

   ```json
   {"op":"value","sel":"#us_contact","value":"40991342"}
   {"op":"value","sel":"#us_contact_dsc","value":"Hrčava, 105"}
   {"op":"html","sel":"#overlay","content":""}
   ```

What follows from it:

- **The host is not redrawn.** A half-filled form stays as it was — that
  is the main reason a component must not draw into `#main`.
- **The component does not know the host.** It got two ids and needs
  nothing more; the same `pick_ruian` serves any page.
- **The label is read from the database**, only the code travels over
  the wire. So the link carries nothing that would have to be trusted.

The only thing to guard is those ids: a CSS selector is built from them,
so they must pass `is_word()` (`bff_pick_id()`). A forged `target` is
discarded and the `value` operation is not sent at all.

It can be closed in two ways and both are fine:

- `data-fw` on `cmd=close` — the component prints nothing and the overlay
  gets empty content. One small extra request; that is how the pickers do
  it today.
- `data-fw-clear="#overlay"` — the same, but without a trip to the server.

## Debugging queries

`bff_sql_note($label, $sql, $t0, $rows)` sends, under `FW_DEBUG`, the
query exactly as it went out, its time and the `EXPLAIN` to the browser
console. It fits exactly cases like "but that query is precise, why does
it take seconds":

```
[fw] SQL [address count] 686.7 ms      {ms, rows, sql, explain: [...]}
[fw] SQL [address list] 2622 ms, 50 rows
```
