# 10 — Security

The most effective protection is a synergy of measures in writing the
code and in deployment. The overall security of a system is always made
by **a combination of measures** — those in writing, whether by a human
or by vibe coding, and those tied to deployment.

## Fundamental, non-negotiable rules for writing an endpoint — whether you are a human or an agent

These rules apply equally at the BFF level and the data API level. All
security rests on keeping to this procedure. Apart from the split into
layers we have nothing else that would reject a request on an error, or
at least crash.

All endpoints really **must start like this**, otherwise a fundamental
compromise of the whole system threatens. No exception (except a global
session check) is reasonable, even if it made the code a hundred times
clearer. Once again: **runtime security has no other safety nets.**

1. **all** inputs through `in_*()`, never `$_REQUEST` directly, always the first lines of the endpoint
2. semantic checks for all conceivable input combinations, with the care of **unit tests** → 400, the following lines of the endpoint
3. session → 401, only then the session check (unless the module does it globally, before entering the endpoint code). It is a more expensive operation than plain PHP, which is why it stands behind the semantic check. It also partly helps with DDoS: nonsense requests do not lead to an amplification attack on Redis, the database and similar things in the background of the system.
4. permission → 403; the requester must first be authenticated, which is why only now can they be authorised.
5. only then the work
6. output through `esc()`

### The basic rule

**"Safe" is not a property of a value but of the pair value + target.**

It is impossible to write a function after which a string is safe for
everything. Escaping for SQL, HTML, shell and filesystem are mutually
exclusive. Therefore:

> On input **validate and type**. On output **escape for the target**.

If `in_str()` escaped HTML right away, `O&#039;Brien` would be stored in
the database, the comparison `$u === "O'Brien"` would fail, `strlen`
would return 12 instead of 7, and against SQL injection it would still do
nothing — `1 OR 1=1` passes unchanged. That is exactly what
`magic_quotes` were, which PHP threw out in 5.4.

### Input: three guarantees

```php
in_str($name, $max)   // scalar string, limited length, without NUL
in_int($name)     // int
in_float($name)   // float
```

`in_str()` returns an empty string when an array arrives instead of a
value. Without that, `?user[]=x` would crash the endpoint on PHP 8 with a
fatal error — which is a DoS with one parameter.

Numbers need no further checks. After `intval()` there is no string that
could carry an attack.

### Form arrays

A table form sends `fd[i][column]` and checkboxes `selected[]`. The
scalar getters deliberately do not let such arrays through, so there is
`in_rows()` for them — and **the same three guarantees** apply to it:

```php
foreach (in_rows('fd', 500) as $i => $row) {
    $id  = intval($row['id'] ?? 0);
    $txt = db_esc($row['name'] ?? '');
}
```

It lets through only a two-level array of scalars; deeper nesting,
objects or scalars at the first level do not pass. There are two caps, on
the number of rows and on the length of a value — without them a single
request could produce hundreds of thousands of elements, which is a DoS
with one parameter.

Two things people get wrong here:

* **Keys are client input too.** `$row['name']` is a sanitised value, but
  `$i` and the column names came from the attacker just like anything
  else. They do not belong in SQL or HTML without sanitising — the
  framework does not rewrite them, because only the caller knows what
  they mean.
* **A missing key is not an empty value.** A row need not contain all
  columns, so `?? ''` always belongs there.

### Output: escape at the target

| target | with |
|---|---|
| HTML | `esc()` = `htmlspecialchars(…, ENT_QUOTES \| ENT_SUBSTITUTE, 'UTF-8')` |
| SQL — string | `mysqli_real_escape_string()` **and always in quotes** |
| SQL — number | `intval()` / `floatval()`, never in quotes |
| shell | `escapeshellarg()` |
| path | `is_word()`, or `basename()` |

`ENT_SUBSTITUTE` also handles invalid UTF-8 (replaces it with U+FFFD), so
validating the encoding on input does not need to be done at all.

### Why not `addslashes()`

It escapes four characters for one context. It breaks trivially:

* **numeric context** — `WHERE id = $id` with the value `1 OR 1=1`
  passes; there is no apostrophe, so `addslashes()` does nothing
* **`LIKE`** — it does not escape `%` and `_`
* **identifiers** — it does not handle the backtick
* **multibyte charsets** (GBK, Big5, SJIS) — `0xBF` + `'` turns into a
  valid character plus a free apostrophe; that is why
  `mysqli_real_escape_string()` exists, which knows the connection
  charset *(on a UTF-8 connection this particular trick does not work)*
* **other domains** — for HTML, shell, paths or headers it does nothing
* **PHP 8** — on an array it throws a `TypeError`, i.e. a fatal error

### Paths

Traversal is solved not by a check but by construction:

```php
$function = in_str('function', 64);
if (!is_word($function)) throw_http_error(400, 'Invalid name');
// from this moment it is certain there is no '/', '.' or NUL
```

## An insecure deployment can nullify any measure in the code

Why would an attacker bother with the code when they can just download
the configuration with the passwords? This class of blunders is still the
most common.

**Every layer** belongs on **its own site** — its own virtual host, its
own docroot, its own system account, ideally its own container or VM.

| layer | who may reach it | what is in the docroot |
|---|---|---|
| frontend | anyone from the internet | static files; PHP or dynamic pages need not run there at all. It can sit unchanged on any cloud, with added DDoS protection. |
| BFF | only the browser | the dispatcher, fragments, BFF configuration. It can go to the cloud if the shared session cache is solved. With further measures it can be tied to the frontend's DDoS protection. |
| data API | **only the BFF** | the dispatcher, database access; can be hidden in a DMZ |

**The data API need not be reachable from the internet at all.** Let it
listen on localhost or in an internal network or DMZ; the BFF — whether
it is on the same machine or behind a firewall — needs nothing more. A
public address is useful only when something other than your BFF uses
the API — native apps for iOS and Android, a partner integration,
another system. Then, though, such a client handles authentication
itself and goes to the same endpoints with the same permission check.

What you gain cannot be arranged with code:

* Whoever breaks the frontend or the BFF still cannot get to the data
  directly. They must go through the data API endpoints, and those check
  permissions independently of what the BFF thinks of them. A compromised
  BFF of course opens the way to man-in-the-middle attacks and the like —
  which is why we speak of synergy.
* A bug in a fragment does not reach the configuration of the
  **neighbouring** layer, because it lies in another docroot that web
  server cannot see.

The price is three virtual hosts, three configurations and CORS between
the frontend and the BFF. For a new project it is half an hour and it is
worth it.

### What it is not

Separating layers **does not replace** any of what follows. It limits the
damage, it does not prevent it. When the configuration is served as text,
the attacker reads the database credentials of the layer they reached —
and three sites do not stop them.

| measure | what it solves by itself |
|---|---|
| forbidding `.inc` on the web server | **an absolute necessity.** Without it the configuration is publicly readable. |
| separate layers | limits the damage to one layer and cuts the direct way to the data |
| configuration outside the docroot | eliminates a whole class of errors — there is nothing to serve wrongly |
| own account and pool per layer | prevents one layer from reading the files of another |

None of them is enough alone. The order in which it pays to introduce
them is top to bottom.

**The two-tier model lacks this extra layer** — the BFF touches the data
directly, just as the data API would, so everything below it hangs only
on the discipline in writing code described above. (Unless it adopts an
ORM or a similar technology, which goes against our philosophy.)

When converting an older monolith the two-tier model is a legitimate
choice, but it is good to know what you pay for it: besides reduced
security, also the impossibility of building further things on top of an
API — an MCP server for AI, an entirely different application and so on.
**For new projects I therefore strongly recommend the three-tier model.**

In `examples/library` the difference is visible on two installers:
`install.sh` copies the code into three docroots and creates a database
account without DDL, whereas `install.php` leaves everything under one
domain — and the installation then carries a red `UNSAFE_DEMO` badge,
because the data API is reachable from the internet.

## Directories

### Convention: `.inc` is everything, `.php` only an entry point

In the whole tree **only** what someone actually runs has the `.php`
extension:

* `index.php` — the only public entry of the application
* standalone APIs called from outside
* scripts run from cron or from the shell

Everything else — libraries, templates, page fragments, configuration —
is `.inc` and the web server never serves it.

A practical consequence: a library with the `.php` extension in a
directory the web server reaches **can be run directly from a URL**,
outside the dispatcher. It then typically prints a fatal error including
the path on disk, because it lacks context. In the portal, `/cz/user.php`
popped up like this.

Before renaming anything, measure: a file an `include` points to is a
library; a file from cron or with a link from HTML is an entry point.
Done blindly, references break.

### `.inc` is protected only by the web server

Apache **serves `.inc` files as plain text** — PHP does not run them. A
guard like `if (!defined('APP')) exit;` on the first line is therefore
useless for `.inc`: it is printed as an ordinary line along with the rest
of the code.

So the protection stands or falls with a directive on the server. Best
globally, independent of `AllowOverride`:

```apache
# /etc/apache2/conf-available/security-inc.conf, then a2enconf security-inc
<FilesMatch "\.inc$">
    Require all denied
</FilesMatch>
RedirectMatch 404 (?i)/\.(git|svn|hg|bzr)(/|$)
<FilesMatch "\.(bak|old|orig|save|swp|sql|dump|log|tar|tgz|zip)$|~$">
    Require all denied
</FilesMatch>
<FilesMatch "^\.">
    Require all denied
</FilesMatch>

# security headers, needs mod_headers; CSP and why like this
# see 11 — Deployment, Recommended headers
Header always set X-Content-Type-Options "nosniff"
Header always set Referrer-Policy "same-origin"
Header always set Content-Security-Policy "frame-ancestors 'self'"
```

**After deployment always verify** that the credentials file returns 403,
not 200:

```bash
curl -o /dev/null -w '%{http_code}\n' https://host/lib/inc/dbconfig.inc
```

The same for nginx, where it goes into the server block. Mind the order:
a `location` with a regular expression takes precedence over a prefix
one, so this block must stand **before** the one sending `.php` to
PHP-FPM — otherwise `.inc` is first caught as PHP and the directive does
not apply:

```nginx
# .inc is never served nor run
location ~ \.inc$                                   { return 403; }

# fragments, workers and runtime data are read only by index.php
location ~ ^/(pages|bin|data)/                      { return 403; }

# backups, dumps and dot files
location ~ \.(bak|old|orig|save|swp|sql|dump|log|tar|tgz|zip)$|~$ { return 403; }
location ~ /\.                                      { return 403; }

location ~ \.php$ {
    include snippets/fastcgi-php.conf;
    fastcgi_pass unix:/var/run/php/php8.4-fpm.sock;
}

# security headers; CSP and why like this see 11 — Deployment.
# add_header in location {} cancels these from server {} — then repeat them.
add_header X-Content-Type-Options "nosniff" always;
add_header Referrer-Policy "same-origin" always;
add_header Content-Security-Policy "frame-ancestors 'self'" always;
```

Where the directive cannot be deployed (foreign hosting,
`AllowOverride None`), the only working substitute is to give the files
the `.php` extension — the server runs them instead of sending them — and
add a guard that rejects a direct call with 404.

### Configuration outside the docroot

Forbidding `.inc` is a necessity, but it is still **a rule that can be
forgotten** — when moving to a new machine, after an upgrade, in a new
virtual host. For one single file you can get rid of that dependency
entirely: the configuration with database credentials need not lie in the
docroot at all.

```php
require '/etc/waggle/myproject/bff.inc';   // PHP yes, the web server never
```

Whoever does not want to touch the skeleton can leave the file in place
and turn it into a **loader**:

```php
<?php  /* bff/config.inc — a single line, no secret */
require '/etc/waggle/myproject/bff.inc';
```

Even if this file were once served as text, the attacker learns a path,
not a password. That one line is worth it.

Two things to verify: PHP must be able to reach the path (`open_basedir`
is often set on shared hosting and `/etc` will not be in it), and the file
should belong to the account PHP-FPM runs as, with mode `0600`.

### What not to rely on

**A symlink from the docroot outwards is no protection.** It is
tempting — leave `bff/config.inc` as a link to `/etc/waggle/bff.inc` —
but whether the web server follows the link is decided by the
`Options FollowSymLinks` directive. When you have it on — and in many
installations it is on — the server follows the link and **sends the
target's content** as if it lay there. When you have it off, it rejects
the link with 403; but that is then thanks to the directive, and whoever
can set that one can also forbid `.inc`. Either way the server
configuration decides, not the symlink. The worst part is that it looks
like a measure.

**Environment variables** (`env[]` in the PHP-FPM pool) bypass the
docroot, but the password in them is visible in `phpinfo()`, in
`/proc/self/environ` for anyone on the machine, and is inherited by
everything you start through `exec()`. As a substitute for a
configuration file it is no better, only vulnerable differently.

**File permissions** `0600` protect against other accounts on the
machine, not against the web server — it runs as the same user as PHP and
reads the file. It is a supplement, not an alternative.

### What to lock in every docroot

Paths are relative to the docroot of the given layer — the same applies
to the BFF and the data API.

| directory | protection |
|---|---|
| `*.inc` | `<FilesMatch "\.inc$"> Require all denied` |
| `pages/` | `Require all denied` — only `index.php` reads them |
| `bin/` | `Require all denied` + a `PHP_SAPI !== 'cli'` check |
| `data/` | `Require all denied`, owner www-data |

And no `.git` in the webroot — `/.git/config` is otherwise publicly
readable.

## Session

The token goes in the `X-App-Session` header, **never in the URL**. In
the URL it would end up in the access log, in `Referer` when leaving for
a foreign site, in the browser history and in proxy caches.

### Changing permissions and open sessions

A session usually carries the permissions from the time of login — the
reference library does so too, the `us_id`/`us_name`/`us_acl` block is
assembled at login. A revoked permission then keeps applying until the
person logs out themselves or the session expires, and the "four steps in
every endpoint" rule does nothing about it: step 4 asks the session, and
the session lies.

Therefore: **every endpoint that changes permissions or a password must
either cancel that user's open sessions or overwrite their
permissions.** One of these, not nothing. The same applies to blocking
and deleting an account.

| way | when |
|---|---|
| cancel the sessions | the default choice; the person logs in again and gets the new permissions |
| overwrite the block in the session | the administrator's own session when changing themselves — otherwise changing their own password would log them out |
| read permissions from the database on every call | when permissions change often; an extra query on every request |

The library (`ep_user_save()`) cancels sessions on a permission or
password change and only overwrites the administrator's own session. The
store therefore can cancel all sessions of one user
(`session_store_kill_user()`) — in MySQL by the `se_us_id` column, in
Redis by the set `ses.u.<id>`. A store that cannot find sessions by user
cannot meet this obligation; that must be thought of in the design, not
only at the audit.

A short cache in the BFF (sixty seconds) does not matter: the data API
decides and it asks the session on every call. By the cache, the BFF only
draws a menu item the API rejects for a minute longer.

Beware of **switching the store at runtime**. When sessions silently move
to MySQL during a Redis outage, a logout or cancellation during the
outage deletes only the table row and the key in Redis survives. When
Redis comes back, the cancelled token is valid again. The library
therefore answers 503 when Redis is configured and unavailable; it does
not switch.

### Binding the token to the serial

A possible technique for increasing security is to bind the token to
`X-App-Serial`, i.e. to the permanent identification of the installation
in the browser. `basic_demo` shows the principle: the serial is part of
the signed token and the server compares it with the `X-App-Serial`
header, so a token from another browser with another serial does not
pass.

How `basic_demo` does it is only an illustration, though. The serial in
its token lies **readable** — the payload is plain base64
`{"u":…,"s":…,"exp":…}` — so whoever has the token also reads the serial
from it and sends it in the header. Protection against a token copied
from a log or a ticket would require not putting the serial into the
token at all, only including it in the signature.

It is a rather paranoid technique and not commonly used, because it
protects only against a narrow case. It does not help against XSS: the
serial lies in the same `localStorage` (and in a cookie readable from JS)
as the token, so a script in the page takes both. The reference library
(`examples/library`) therefore does not have it.

Trade-off: a token in `localStorage` is not protected against XSS the way
an `HttpOnly` cookie is. The counterweight is consistent `esc()` on output
and the option of having the API on another host without the trouble
with `SameSite`.

## Who may send which command

A batch arrives by four routes and each is trusted differently:

| transport | who can send into it |
|---|---|
| `response` | only our server — the answer to our own request |
| `local` | only our page |
| `push` | anyone who knows the channel id |
| `broadcast` | **any page on the same origin** |

That last row is why this section exists. `BroadcastChannel` works at
the origin level, so another application on the domain, an uploaded HTML
file or an XSS anywhere else can send anything into it. Naming the
channel after the path prevents collisions, not an attacker.

So the client does not let everything through from every route:

```js
Fw.access = {                     // the default, in the framework
    response:  '*',
    local:     '*',
    push:      ['busy','notify','value','text','class','remove','debug','error'],
    broadcast: ['value','text','class','notify'],
    agent:     []                 // agent messages only signed, docs 16
};
```

**The unsigned set deliberately has no `html`.** `innerHTML` does not run
`<script>`, but `<img src=x onerror=…>` does — `html` through push or
broadcast is therefore running code, not drawing. For the same reason it
has no `attr` (it overwrites the `href` of a link the user clicks),
`url`, `call`, `session` or `subscribe`.

### Foreign data into an attribute

`attr` and `text` are safe even with a value from the user, `html` and
`append` are not. `attr` rejects `on*` and `srcdoc` attributes, and for
address attributes (`href`, `src`, `action`, `formaction`, `xlink:href`,
`data`) it lets through only the schemes `http:`, `https:`, `mailto:`,
`tel:` and a relative address. The list cannot be extended.

The browser's parser (`new URL`) decides about the scheme, not a regular
expression. The browser strips tabs and line ends anywhere from an
address, so `java⇥script:` is `javascript:` to it — the earlier regex let
it through.

### Extensions belong in the installation's configuration

The default is in `fw.js` so that a missing configuration does not open
doors. Tightening or allowing is the decision of whoever deploys, though
— they know what else runs on the domain. It is written into `config.js`
and **as a difference**, not a whole list; otherwise the next release with
a new command would be left out:

```js
window.LIB_FW_ACCESS = { broadcast: ['value','text','class','notify','html'] };
```

### Signed batch

Whoever needs to send `html` by push too signs the batch:

```php
fw_publish(STREAM_PUB_URL, $token, $cmds, 2.0, $key);
```

**The key must be something other than the channel token.** The token is
also the channel name (`nchan_channel_id $arg_token`), so everyone allowed
to publish into it knows it — signing with it would mean writing the key
on the door it locks. The key reaches the client only through the
`subscribe` command, i.e. a server answer, and never travels through the
channel.

It is verified as HMAC-SHA256 through WebCrypto. Without `crypto.subtle`,
i.e. outside a secure context, it is not verified and the batch falls
back to the unsigned set — it should fail closed. The same when the key
for the channel has not arrived. A batch whose signature can be verified
and **does not match** is discarded entirely.

Even the signed set is narrower than `response`: without `session`,
`call`, `url` and `subscribe`. Push goes through a broker, so an
intercepted batch can be replayed. For drawing that is harmless, for
`session` it would be a forged session.

The full reference is in [04 — Protocol](04-protocol.md).

## CORS

By default (`FW_CORS = ''`) the framework sends no CORS headers: an
application and a BFF on the same origin do not need them. When split
across hosts, CORS is turned on in the configuration, either with a list
of addresses or with `'*'`:

```php
define('FW_CORS', 'https://app.example.com,https://admin.example.com');
define('FW_CORS', '*');      // reflects any Origin
```

`'*'` also sends `Access-Control-Allow-Credentials: true`, just like the
list. By itself that is not a hole: the session token goes in a header and
lies in `localStorage`, so a foreign page cannot get to it and gets only
the login screen. For an application that relies on a cookie, though —
typically a monolith migrated per [09 — Migration](09-migration.md) — it is
a fundamental difference: a foreign site then reads answers with the
victim's cookie, and `SameSite` does not stop it in some browsers even
between subdomains.

An Origin outside the list gets **no** `Access-Control-Allow-*` header.
The browser blocks the connection itself and the server need not decide
whether to return 403 or stay silent.

## Push channels

Three things, each necessary:

1. **The channel token is single-purpose and random**, never the
   session. `EventSource` cannot send custom headers, so the token must
   go in the URL — and the session does not belong there.
2. **The publishing endpoint only from localhost** (`allow 127.0.0.1;
   deny all`). Whoever can publish can send any command into someone
   else's browser. This is the most sensitive spot of the whole design.
3. **The subscriber over TLS.** From an https page the browser blocks a
   connection to http as mixed content.

And a directive without which the channel is an open DoS:

```nginx
limit_conn  nchan_ip 20;                     # EventSource holds the connection
```

Without it a few hundred tabs are enough, or one script inventing tokens
— nchan creates every channel for it. It is in `nginx-nchan.conf.example`.

Up to release 1.10 `nchan_subscribe_existing_channels_only on` was
recommended here too. Do not turn it on, push stops working after a
connection outage — see [12 — Troubleshooting](12-troubleshooting.md).

## Workers

Arguments are passed through a temporary file with mode 0600, not through
`argv` — every user of the machine sees `argv` in `ps`.

## Error messages

With `FW_DEBUG` they contain the path and line. **In production
`FW_DEBUG = false`.**
