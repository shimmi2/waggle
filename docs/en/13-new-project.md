# 13 — A new project from the example

[09 — Migration](09-migration.md) is for a project that already exists.
This chapter is for a new one, and the main idea is as boring as it is
effective: **do not start with an empty directory.** Take
`examples/library`, which already has three layers, sessions,
permissions, attempt throttling, two installers and a cleanup cron job —
and swap the books for what you really need.

What changes is **the problem domain**. The architecture does not.

This chapter is written for the model too. When you say "add user
editing", it should be clear from it which files and in what order,
without inventing anything again.

## Step 1 — copy it out

```bash
cd examples/library
./install.sh --conf=deployment.conf
```

Three docroots, a runtime database account without DDL,
`UNSAFE_DEMO=false`, `FW_DEBUG=false`, directives for Apache and nginx
printed out. Details in the [library README](../../examples/library/README.md).

Then delete the books: `sql/03-books.sql`, `sql/gen-rentals.*`,
`api/inc/api_books.inc`, `api/inc/api_rentals.inc`, `bff/pages/book*`,
`bff/pages/rentals*`. What remains is a skeleton that can log a person in
and draw a screen — and that is exactly what you do not want to write
again.

## Step 2 — what must not change

| | |
|---|---|
| `io.inc`, `fw.inc`, `fw.js` | **the library**. `tools/fwdeploy.sh` distributes it. Every change belongs in a new Waggle version, not in the project. |
| `api/inc/io.inc` | **the library**, just like `fw.inc`. `fwdeploy.sh` distributes it. |
| `api/inc/boot.inc`, `api_session.inc`, `api_throttle.inc` | the skeleton. It works. Touch it only with a reason you can put into words. |
| `bff/inc/api_client.inc`, `session_cache.inc` | the same. Especially the 401 handling in `api_call()`. |

Your territory: `sql/*`, `api/inc/api_<module>.inc`, `api/index.php` (the
switch only), `bff/index.php` (the switch only), `bff/pages/*`,
`bff/inc/ui.inc`, `app/app.css`.

## Step 3 — the schema

A table per entity, **a column prefix by table**: `bo_` books, `us_`
users, `re_` rentals. It is not a ritual — thanks to it joins read
without aliases and `grep bo_count` finds every place that handles that
column.

Permissions are **rows in the `acls` lookup table** and in `users.us_acl`
a comma-separated list. Primitive on purpose. A new permission = one
`INSERT` into the lookup table and its name in the code.

## Step 4 — an endpoint in the data API

One function `ep_<what>()` per endpoint, one file `api_<module>.inc` per
module, one line in the switch in `api/index.php`. And **always this
order**:

```php
function ep_thing_save(): void {
    /* 1. inputs */      $x = in_str('x', 64); $id = in_int('id');
    /* 2. semantics */   if ($x === '') api_error(400, 'X is required');
    /* 3. session */     $me = session_require();
    /* 4. permission */  acl_require($me, 'manage_things');
    /* 5. work */        q("UPDATE …");
    /* 6. answer */      api_out(['ok' => true, 'id' => $id]);
}
```

It is not a habit, it is **a condition**. The only allowed exception is a
session check shared by the whole module. Why so strict: steps 1 and 2
are cheap and without consequences, so they can come first; everything
from step 5 on already does something. In between stands the question
"who is asking and may they".

Inputs **only** through `in_str/in_int/in_float/in_rows/in_header` — they
have caps, and without a cap a single parameter is a DoS. Errors **only**
through `api_error()` with an HTTP code: 400 filling in, 401 session, 403
permission, 404 does not exist, 429 too many attempts. No `{"ok":false}`
with a 200.

## Step 5 — a screen in the BFF

The same order, only thinner — the data API guards the real permissions,
here it is decided **what gets drawn**.

```php
case 'things':
    $r = api_call('things_list', ['q' => in_str('q', 64)]);
    send_answer(main_only('things', $r));
    send_answer(['op' => 'history', 'url' => '#?function=things']);
    break;
```

`main_only()` sends only `main`. `full_screen()` also sends `left_menu`
and `top_frame` and is used **only** at login, logout and at the start,
when the application state changes. Sending the menu with every screen
means redrawing two thirds of the page because of one table.

The filter and the results belong in **two separate divs**. The filter
then stays put along with the focus and only the table below it is
redrawn, so a person can keep typing right after submitting. The pattern
is `books` → `books_results`.

## Step 6 — the fragment

`esc()` on everything that came from a person or from the database.
State by badge, not by row colour — a coloured row reads badly in a long
table. Filter values are **pre-filled from the request**, otherwise the
table filters and the dropdown claims "all", which is the worst
combination.

**Set the filter's default value in the dispatcher, not in the
fragment.** A fixed `checked` in the HTML is a trap from two sides: on the
first visit it claims a filter is applied while the query runs without
one — and after unchecking it comes back by itself. Build the filter once
and use it twice, for the query and for drawing the controls.

And add the default value **only on arrival at the screen**. When the
form is submitted, a missing checkbox means the person unchecked it — the
default would keep giving it back and unchecking would last only one
click:

```php
case 'rentals':
    $f = rentals_filter(true);                  // true = add defaults
    send_answer(main_only('rentals', ['args' => $f]));
    /* fallthrough */
case 'rentals_results':
    $args = $f ?? rentals_filter(false);        // unchanged, as it came
```

In the library we ran into this trap twice — in the book catalogue and in
the rentals.

## Step 7 — a write screen

This is a recipe where it is enough to rewrite the names. The pattern in
code: `ep_book_save()`, `bff/pages/book_form.inc`, the cases `book_form`
and `do_book_save`.

**In the data API**

1. `$op = in_str('op', 16)` and in step 2 verify that the intent does not
   contradict the data: `op` outside `insert|update` → 400, `update`
   without an id → 400, `insert` **with** an id → 400. Never derive the
   intent from the presence of an id: a lost id then silently creates a
   duplicate and answers `ok`.
2. Verify also what the database cannot guard — say that the number of
   copies may not drop below what is currently lent.
3. Return `['ok' => true, '<table>_id' => $id]`.

**In the BFF two cases, both in the order 1–6**

`<what>_form` draws the dialog:

```php
case 'thing_form':
    /* 1. inputs */     $id = in_int('th_id');
    /* 3. session */    if (me(true) === null) { … 401 … break; }
    /* 4. permission */ if (!may('manage_things')) { … 403 … break; }
    /* 5. + 6. */       $b = $id > 0 ? api_call('thing_detail', …)['thing'] : empty_thing();
                        send_answer(['op' => 'html', 'sel' => 'overlay',
                                     'content' => frag('thing_form', [… 'op' => $id > 0 ? 'update' : 'insert' …])]);
    break;
```

`me(true)` is here **on purpose**: the cached block about the logged-in
user is valid for a minute, and opening a form over a dead session means
the person fills in the whole page and loses it only when saving. One
extra call is cheap compared with that. Read screens trust the cache.

`do_<what>_save` saves, and here the whole point is **where each error
goes**:

| what happened | answer | why |
|---|---|---|
| a filling-in error (400) | **the fragment again into `overlay`** with `err` and everything the person wrote | fixable, and they must not lose what they typed |
| `op` contradicts the id | `error` 400 | a broken form, not a filling-in error — the person cannot fix it, they do not even see the wrong field |
| missing permission (403) | `error` 403 | a redrawn form would lie that it will work after fixing |
| expired session (401) | `cache_forget()` + `session: null` + `error` 401 | otherwise the client keeps carrying a dead token |
| done (200) | `html sel=overlay content=''` + `notify` + redraw the results | close, say so, show the change |

That is why for a write **`api_raw()` is called, not `api_call()`**.
`api_call()` turns every non-200 into `error` and ends — which is right
for a screen and wrong for a form, because the person loses what they
wrote.

**One fragment, two input states.** `$op` controls the title and the
button text, default values live in one function `empty_<what>()`. Two
fragments would drift apart — in a month a field would be added to one
and not the other.

**The filter state travels along.** Links to the dialog carry the current
filter and the form returns it as `f_*`, so that the same list is redrawn
after saving. Those links belong in **the results fragment**, because it
is the only one that knows the current filter — the header with the
dropdowns is not redrawn after a filter change and would carry an invalid
state.

**`data-busy` belongs on the `<form>`, not on the button** (`busyWhile()`
gets the form on submit) with `data-busy-sel="overlay"`, otherwise the
content under the dialog is blurred instead of the dialog.

## Step 8 — verify

```bash
# every screen × every role, with E_ALL — zero warnings is a condition
# the API must work without the BFF too; that shows it, not the BFF, guards permissions
curl -s -X POST "$API/?fn=thing_save" -H "X-App-Session: $S" -d "op=insert&th_id=7"
```

Three things reveal the most: go through all screens for **every role**
(403 must fall exactly where the ACL is missing), try to save the name
`"><script>alert(1)</script>` and call the write endpoint **directly**,
outside the BFF, with a forged `op`.

## Step 9 — the agent (optional)

If the agent should handle the new thing too: an `@waggle … @mcp` comment
above the endpoint, `ai_info` on the screen, the generator, and a test in
the chat with *debug* checked. Rules and a checklist are in
[20 — Endpoints for the agent](20-ai-endpoints.md), skill `waggle-ai`.

## When I tell you "add user editing"

Concretely, because exactly this task should be boring:

1. **API: nothing or eight lines.** `ep_user_save()` already has `op` and
   saves only permissions that are in the lookup table. `ep_users_list()`
   already returns `acls` and whole rows too, so it can be used to
   pre-fill. For a large table add `ep_user_detail()` after
   `ep_book_detail()` and a line in the switch.
2. **`bff/pages/user_form.inc`** after `book_form.inc`: `op` and `us_id`
   as hidden, `us_login`, `us_name`, `us_phone`, `us_email`, `us_note`,
   permission checkboxes from `acls`, the password as `password` with the
   note "empty = unchanged".
3. **`bff/index.php`**: cases `user_form` and `do_user_save` after
   `book_form`/`do_book_save`, ACL `manage_users`, after saving redraw
   `#users_results`.
4. **`bff/pages/users.inc`**: an "Add user" button and "Edit" on the row,
   both behind `may('manage_users')`, both carrying the filter. If there
   is no separate results div yet, split the screen into filter and
   results as with books.
5. Go through step 8.

The password has one habit of its own: **an empty field means "do not
change"**, not "set empty". `ep_user_save()` already does so and the form
must say it out loud, otherwise someone accidentally creates an account
that cannot log in.

## What not to do

* **`api_call()` for a form write.** It swallows what the person wrote.
* **Derive `insert`/`update` from the presence of an id.** A silent
  duplicate.
* **Check `may()` before you know there is a session at all.** Whoever's
  session expired gets a permission message instead of a login — and that
  is a common situation.
* **Trust the static cache in `me()` after a login in the same request.**
  It is memoisation for the whole request; once it returned `null`, it
  will keep returning it.
* **Declare a function between `case` labels.** The switch jumps to the
  label and the declaration never runs. Helper functions belong above
  the switch.
* **Redraw a container that is not on the given screen.**
  `#things_results` exists only where the fragment drew it; from
  elsewhere link to the whole screen.
* **Touch `fw.inc` or `fw.js` in the project.** It drifts from the
  library and the next `fwdeploy.sh` overwrites it.
* **A database in the BFF.** That turns the layer split into decoration.
