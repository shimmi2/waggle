# 09 — Migrating an old project

The main idea: **do not change the logic, change only the way of
delivery.** Migration goes page by page, and the application keeps working
in the meantime.

## Step 1 — the skeleton

Take the existing layout and leave in it only what never changes. Content
that gets redrawn gets an `id` and is emptied.

```html
<div id="left_menu"></div>
<div id="top_frame"></div>
<div id="main"></div>
<script src="fw.js"></script>
<script src="app.js"></script>   <!-- Fw.init({ bff: '/bff/' }); -->
```

Put `Fw.init()` in its own file, not in a `<script>` in the HTML — then a
strict CSP passes too, see [11 — Deployment](11-deployment.md#recommended-headers).

## Step 2 — the API as a wrapper around old files

Do not rewrite pages. Let them print HTML as before and just capture the
output:

```php
if (strncmp($function, 'page_', 5) === 0) {
    if (!is_word($function)) throw_http_error(400, 'Invalid name');
    /* The old router (index.php) verified the login BEFORE including the
       page, and the pages themselves usually check nothing. This line is
       that check — without it every page is reachable by anyone via page_*. */
    if (!$logged_in) throw_http_error(401, 'You are not logged in');
    start_direct_answer(['sel' => 'main']);
    require "$PAGES/$function.inc";        // the original file, unchanged for now
    finish_direct_answer();
    finish_answer();
    exit;
}
```

From this moment every old page is available as `function=page_xxx` and
is delivered into `#main` without a reload.

**Check the login here, not in the pages.** Before deploying the wrapper,
look where the old router verified the session and permissions
(`session_check()`, `acl_check()`), and move it here. That a page "works
unchanged" does not mean it is protected — it was protected by code that
is no longer called.

**The answer counts only when it formally ends.** The wrapper is an API:
whatever the page printed leaves only in `finish_direct_answer()`. A page
that ends with `exit` or `die` earlier delivers nothing, not even a
partial result — the client gets an empty answer. And
`header('Location: …')` has no business in an API: `fetch` silently
follows the redirect and the client then gets HTML instead of NDJSON.
Whoever goes through the pages, a person or an agent, must find both when
rewriting — see [What you will run into](#what-you-will-run-into).

## Step 3 — links

This is the whole refactoring on the HTML side:

```html
<!-- was -->
<a href="/detail.php?id=42">Detail</a>

<!-- is -->
<a href="#?function=page_detail&id=42" data-fw>Detail</a>
```

Forms the same:

```html
<form data-fw action="#?function=save_form" method="post">
```

No `onclick`, no extra function names. The `href` stays meaningful.

## Step 4 — inputs

In every converted endpoint replace direct access to `$_REQUEST`:

```php
// was
$id = addslashes($_REQUEST['id'] ?? '');

// is
$id   = in_int('id');            // a number
$name = in_str('name', 128);     // a string
```

Why not `addslashes()`: it escapes four characters for one context and is
used as if it were universal. In a numeric context (`WHERE id = $id`) it
does nothing, nothing against traversal, nothing against XSS, and on PHP 8
it crashes the endpoint with a `TypeError` when `?id[]=1` arrives. In
detail in [10 — Security](10-security.md).

## Step 5 — the session

Throw away the manual `?session=…` in the URL. The client sends
`X-App-Session` itself, with every request including fragment fetches.

```php
$session = in_header('X-App-Session');
```

The server changes it with a command:

```php
send_answer(['op' => 'session', 'value' => $new]);   // null = logout
```

## Step 6 — gradual refinement

Up to here it was enough to add attributes. Only now is it worth changing
pages so that they redraw less:

```php
// instead of redrawing the whole #main
send_answer([
    ['op' => 'html',  'sel' => '#item_count', 'content' => $n],
    ['op' => 'class', 'sel' => '#row_' . $id, 'add' => ['changed']],
]);
```

Only here does the main benefit show — and it is work that can be done
screen by screen, wherever it hurts most.

## Step 7 — automatic rewriting, but with the tokenizer

For a thousand calls a manual rewrite does not pay off. **But a regex over
PHP source does not work** — it does not see the boundaries of strings and
comments. Use `token_get_all()`:

```php
foreach (token_get_all($src) as $t) {
    if (is_array($t) && $t[0] === T_STRING && strtolower($t[1]) === 'mysql_query')
        { $out .= '$db->tsquery'; continue; }
    $out .= is_array($t) ? $t[1] : $t;
}
```

Three traps that cost the most time:

**Parentheses inside strings.** In interpolated SQL `"… $wh)"` a separate
token with the text `)` arises, which **is not** a parenthesis. When
matching, count only code tokens (non-array tokens), otherwise the
argument gets inserted into the middle of the query.

**The old function's second argument.** `mysql_query($sql, $link)` took
the connection as the second parameter. A plain rename turns it into a
location label. After the rewrite, go through all calls whose second
argument is the connection variable.

**Folding messages into the label.** When the query was followed by
`dberror("label")`, that label belongs to the new function as an argument:

```php
$res = mysql_query($sql);          $res = $db->tsquery($sql, "get category");
dberror("get category");       →
```

But beware: where the new API already had a label, the folded message
becomes the **third** argument — for us the flag "do not report the error
as fatal". After the rewrite verify that the third argument is never a
string.

## Step 8 — PHP 8

Unquoted identifiers were strings with a notice in PHP 7, in PHP 8 they
are fatal. They occur in **three** forms and it is easy to find only the
first two:

```php
$_REQUEST[from]        →  $_REQUEST['from']     array key
case go:               →  case 'go':            switch label
acl_check(admin_accts) →  acl_check('admin_accts')   value
$w = user;             →  $w = 'user';
```

Inside strings you **do not touch** anything — `"$sl[name]"` is legal in
PHP 8. Real project constants and built-in ones must be skipped; likewise
`namespace`, type declarations and class names.

Next look for removed functions. For us it was `money_format()` (gone
since PHP 8.0). A polyfill guarded by `function_exists()` is safer than
rewriting the calls — on an old version nothing changes at all. Pull the
reference behaviour out of an old PHP version and test against it byte by
byte; otherwise two things would have escaped us: rounding **to even**
and the thousands separator U+202F, which `strrev()` broke by reversing
its bytes too.

And beware of `DivisionByZeroError`: `$a/$b` with zero was a warning on
PHP 7, on PHP 8 it is a fatal error. Look for division by a value from the
database.

## Step 9 — security review while porting

Porting is the best opportunity to read the code. Patterns we found that
look like regressions but are fixes:

| finding | why it is a problem |
|---|---|
| ownership check only in the `edit` branch, not in `save` | `save` is called directly by POST, a foreign `id` passes |
| `if ($opw=!$us->password || …)` | assignment instead of comparison cancels the password check |
| `acl_check(admin_acconts)` | a typo in the permission name — the check never passes |
| `stripos(…)!==FALSE` on a ban | an inverted condition; it would show if the result went anywhere |
| a debug `echo` in the middle of validation | it is printed into the page |

Ownership belongs **in the query condition too**, not only in a check
above it:

```php
$own = $supa ? '' : ' AND mu_cust_id=' . intval($sid->uid);
$db->tsquery("UPDATE mail_users SET $set WHERE mu_id=$id$own", 'save');
```

When you fix a bug of the original, **say it out loud**. Silently changed
behaviour looks like a regression in testing.

## Step 10 — how to verify a port

A ported page cannot be verified reliably by looking at it. Save branches
have turns you will not easily reach in the browser, and trying them on
live data means creating invoices and changing customers' states.

So build a harness that renders the page outside HTTP and can forbid it
to write:

- no session is created, `$sid` is assembled from the users table
- the connection is wrapped in an object that for `INSERT`/`UPDATE`/`DELETE`
  only prints the query and returns a substitute for `PDOStatement`
- HTML goes to the output, protocol operations and diagnostics to the
  error output

Then you can read **the generated SQL**. There you see what the browser
does not reveal: that an empty string was saved instead of a value, that
the condition lacks the restriction to the owner, or that a forged field
passed.

The rejecting paths must be walked too: without permission, a foreign
record, a value outside an ENUM. And finally clean up the test presets.

What cannot be verified — say a branch for which no combination of
permissions and records exists in the data — must not be reported as
verified.

## What you will run into

| problem | solution |
|---|---|
| `<script>` inside an old page | `innerHTML` does not run it → the `call` command |
| the page prints `<html>` and `<head>` | trim to the content; the head belongs in the shell |
| a `header('Location:')` redirect | has no business in an API — `fetch` silently follows it and gets HTML; replace with an `html` command or the screen it should go to |
| `exit`/`die` in the middle of a page | the answer does not formally end and leaves empty → replace with a return (`return` from the include) |
| login check only in the old router | the page via `page_*` is unprotected → check in the wrapper, see step 2 |
| relative paths to images | now computed from the application page, not from the script |
| the Back button | add a `history` command to navigations |

### A catalogue of what we really found

Across roughly twenty ported pages, this repeated:

| finding | impact |
|---|---|
| ACL without `return` (`echo "no permission";` and carries on) | anyone logged in could create accounts |
| a page with no permission check at all | invoiced items to anyone |
| restriction to own records only in HTML (`disabled`) | a bank transaction amount could be overwritten by POST |
| `$whlim` used inside a function where it is not global | the restriction did not apply to the items |
| an unsubstituted variable in `WHERE $where id=$id` | the condition restricted nothing |
| a column that is not in the table | the form offered a field that could not be saved |
| a typo in a variable name when saving | the date was never saved |
| a value from the request into `ORDER BY` | sorting could be injected |
| `$count` used before it was filled | paging always returned to the first page |

None of it was visible at first glance and most of it showed only in the
generated SQL. Hence Step 10.

## What not to migrate

Leave endpoints that return files (PDF, CSV, images) alone. They are
ordinary downloads, the framework has nothing to do with them — link to
them directly.
