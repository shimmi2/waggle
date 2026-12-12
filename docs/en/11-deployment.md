# 11 — Deployment and operation

## Minimum requirements

PHP 7.4+ (tested on 7.4 and 8.4), any web server. Push additionally needs
nginx with the nchan module. The client needs `fetch`, `Promise` and
`URLSearchParams`; push additionally `EventSource`, sync between windows
`BroadcastChannel`.

AI (agent, chat, MCP server) has its own procedure and requirements:
[19 — AI: deployment and configuration](19-ai-deployment.md).

## Splitting app / api

The application knows a single address: `Fw.init({bff: '…'})`. Nothing
more. That is why `/app` and `/api` can lie anywhere, even on different
hosts.

When split across hosts CORS is needed, and it is off by default. It is
turned on in the project configuration — `define('FW_CORS', '*')`, or
better with a list of addresses. `fw_boot()` then answers the preflight
and `fw_cors()` reflects the `Origin`. Without it the browser blocks a
call from another host and reports a CORS error in the console.

### The address is the root, parameters are in the query

The BFF and the data API have **one base address** and everything else
goes as query parameters: `https://api.example.com/?fn=books_list&bk_id=7`.
The path after the address is not read — no `/books/7`, no router by
directories, no rewrite in the web server.

* The installation is `index.php` in the root (or in any directory) and
  nothing more. It works the same under Apache, nginx and PHP's built-in
  server, moving it requires no configuration change.
* The operation name is in `fn`, so the dispatcher is a `switch` and the
  log shows at first glance what was called.
* No version in the path (`/v1/`). An incompatible change gets a new
  operation name; the old one stays as long as someone calls it.

The only exceptions are foreign protocols that prescribe the path
themselves — for example the OpenAI client appends `/chat/completions` to
the base address. Such a wrapper is a separate entry point in its own
directory, and redirecting to it is a single line of web server
configuration.

**Several base addresses** make sense only for a large installation:
modules on different hosts or parallel instances in the cloud. Then the
client does not guess addresses from the path but gets them from a
**manifest** (a map module → base address). Each address itself keeps
the rule above.

## Production checklist

| | |
|---|---|
| `FW_DEBUG = false` | in `api/config.inc`; otherwise the error message reveals paths |
| `AUTH_SECRET` | change it and keep it outside the webroot |
| `.inc` | verify with `curl -w '%{http_code}'` on the credentials file — it must be **403** |
| `.htaccess` | verify that `pages/`, `bin/`, `data/` return 403; beware of `AllowOverride None` |
| `.git` | must not be in the webroot |
| session | the demo has a signed token; a real application wants a store |
| channel tokens | the demo has JSON without locking → Redis or a database |
| `STREAM_PHP` | pin to a specific binary |
| HTTPS | strongly recommended; the framework does not enforce it. Without it push works, but batch signatures are not verified (they fall back to the unsigned set) |
| headers | recommended, see below — the deployment administrator decides |
| AI | keys outside git and the browser, the agent only on 127.0.0.1, directories outside the docroot, [19](19-ai-deployment.md) |

## Recommended headers

The framework enforces no security headers. The application page is
static, the web server sends it, and only the administrator knows whether
it may be embedded in another portal or where scripts load from. This is
a recommendation:

| header | what it does | against what |
|---|---|---|
| `X-Content-Type-Options: nosniff` | the browser does not guess the file type, `Content-Type` applies | an uploaded "image" that is really HTML or JS |
| `Content-Security-Policy: frame-ancestors 'self'` | a foreign site may not embed the page in an `<iframe>` | clickjacking — a transparent application under a foreign button confirms `data-confirm` |
| `Content-Security-Policy: script-src 'self'` | only scripts from files on your own server run | XSS — an injected `<script>` or `onerror=` does not run; with the token in `localStorage` it is the strongest protection |
| `Referrer-Policy: same-origin` | the page address does not leave for foreign sites | a hash with parameters in `Referer` |

Waggle itself tolerates a strict `script-src`: `data-fw` instead of
`onclick`, `call` instead of `<script>` in a fragment, `Fw.init()` belongs
in a file (`app.js`), not in a `<script>` in the HTML. Styles are another
matter — `fw.js` inserts a `<style>` element for the `busy` overlay and
fragments commonly carry `style=`, so `style-src` needs
`'unsafe-inline'`. For security that is not essential: CSS alone does not
run code.

`connect-src` must allow the BFF and nchan if they lie on another host.

```apache
# in the application's VirtualHost; needs mod_headers (a2enmod headers)
Header always set X-Content-Type-Options "nosniff"
Header always set Referrer-Policy "same-origin"
Header always set Content-Security-Policy "default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; connect-src 'self' https://bff.example.com https://push.example.com:8443; frame-ancestors 'self'"
```

```nginx
# in the application's server block. NOTE: add_header in location {} cancels
# all add_header from server {} — whoever has it in a location must repeat them.
add_header X-Content-Type-Options "nosniff" always;
add_header Referrer-Policy "same-origin" always;
add_header Content-Security-Policy "default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; connect-src 'self' https://bff.example.com https://push.example.com:8443; frame-ancestors 'self'" always;
```

Before turning CSP on for real, run it as
`Content-Security-Policy-Report-Only`: the browser blocks nothing, it only
prints to the console what it would block. Templates like AdminLTE or
Sneat sometimes insert their own inline script — that shows up here, not
at the user.

## Apache

It works without configuration. The only limitation concerns **streamed**
answers:

`mod_proxy_fcgi` holds the output and releases it in blocks, so the
progress bar through `progress_run` jumps every ~4 s. PHP meanwhile sends
batches exactly every 0.1 s — verified on PHP's built-in server.

The fix requires a configuration change:

```apache
<Proxy "unix:/var/run/php/php8.4-fpm.sock|fcgi://framework-stream/">
    ProxySet flushpackets=on
</Proxy>
```
```apache
# .htaccess in the directory that streams
<FilesMatch "\.php$">
    SetHandler "proxy:unix:/var/run/php/php8.4-fpm.sock|fcgi://framework-stream"
</FilesMatch>
```

The named worker (`fcgi://framework-stream`) ensures that `flushpackets`
touches only this directory and not the other sites on the machine.

**The simpler way: do not use the stream and go with push.** Then Apache
is not on the stream's path at all and the problem disappears.

### nginx as the application's web server

Whoever serves the application with nginx instead of Apache has the same
buffer problem and solves it like this:

```nginx
location ~ \.php$ {
    include snippets/fastcgi-php.conf;
    fastcgi_pass unix:/var/run/php/php8.4-fpm.sock;

    # only for streamed answers; without it nginx holds the output just
    # like Apache and the batches arrive all at once at the end
    fastcgi_buffering off;
    gzip              off;   # gzip makes its own buffer
}
```

The directives forbidding `.inc` and non-public directories are in
[10 — Security](10-security.md); they belong in every installation, not
only the streaming one.

Here too, **push is simpler** — then buffering need not be dealt with at
all.

## nginx + nchan

```
apt install libnginx-mod-nchan
cp nginx-nchan.conf.example /etc/nginx/sites-available/fw-nchan
ln -s ../sites-available/fw-nchan /etc/nginx/sites-enabled/
nginx -t && systemctl reload nginx
```

Two server blocks, each with a different task:

**Subscribers — public, port 8443, TLS mandatory.** The application runs
on https, so the browser would block an `EventSource` on http as mixed
content. The certificate can well be the same one Apache has.

```nginx
location /nchan/sub {
    nchan_subscriber                eventsource;
    nchan_channel_id                $arg_token;
    nchan_subscriber_first_message  newest;
    # nchan handles CORS itself — DO NOT ADD add_header Access-Control-*
}
```

**Publishing — localhost only, port 8081, without TLS.**

```nginx
location /nchan/pub {
    allow 127.0.0.1;
    deny  all;
    nchan_publisher             http;
    nchan_channel_id            $arg_token;
    nchan_message_buffer_length 32;
    nchan_message_timeout       5m;
}
```

The message buffer means that a client that disconnects for a while
picks up what it missed after returning — `EventSource` sends
`Last-Event-ID` itself.

Without TLS on purpose: the connection never leaves the machine and PHP
need not verify a certificate.

### Frontend on several domains

The subscription URL is derived from the host the application runs on.
If the frontend runs on two domains, nchan must handle both — otherwise
the browser rejects the connection on the certificate and the console
shows nothing but a failed `EventSource`.

**Several certificates in one server block are not possible.** Several
`ssl_certificate` directives side by side are only for several key types
(RSA + ECDSA) for the same name. For different domains there is SNI, and
in nginx that means **a separate server block** with its own
`server_name` and its own certificate. The shared `location /nchan/sub`
belongs in a snippet both blocks include — see `nginx-nchan.conf.example`.

One wildcard certificate often covers several projects at once, so there
need not be as many blocks as domains. Check what is really in it:

```bash
openssl x509 -in fullchain.pem -noout -ext subjectAltName
```

## Sending to the browser outside the answer

Apache holds a streamed answer, but **push is not affected**.
`fw_publish()` is a short POST to nchan on localhost — Apache is not on
that path at all. Inside a running request it is therefore enough to:

```php
fw_publish(STREAM_PUB_URL, $tok, [fw_busy('main', 'Assembling data…')]);
$data = long_query();          // the browser is already spinning
```

No stream, no worker, no change to the Apache configuration.

For what a PHP request cannot do there is
`examples/async_sender/async_sender.php`:

```bash
php examples/async_sender/async_sender.php --token=TOKEN --busy='Backing up…' --pct=40
echo '{"op":"notify","kind":"success","message":"Done"}' \
  | php examples/async_sender/async_sender.php --token=TOKEN
```

It is useful for a daemon, cron or a shell script that wants to write
something into an administrator's open page, for work continuing after
the answer ends, and for a language that is not PHP — it sends JSON to
stdin and is done. The token is the channel key from the `subscribe`
command, not a login credential. Exit code: 0 sent, 1 input error,
2 the broker did not answer. **Check it** — a silent failure is worse
than a loud one.

**It is not a library and does not belong in the docroot.** It is an
example tool; copy it somewhere the web server cannot see —
`/usr/local/bin`, the daemon's directory, anything outside the web. A
copy lies in `examples/basic_demo/bff/bin/` only so that the demo can be
tried in full; that directory is locked with `Require all denied`.

And beware of `--token=` on the command line: **every user of the
machine sees process arguments in `ps`.** It is the same reason workers
get their parameters through a temporary file with mode `0600`. For cron
on your own machine it usually does not matter, on a shared one it does —
which is why it takes the token from three places in this order:

```bash
php async_sender.php --token-file=/run/channel.tok …  # a file, can be 0600
FW_CHANNEL_TOKEN=… php async_sender.php …             # environment variable
php async_sender.php --token=TOKEN …                  # visible in ps
```

## Performance

Measured on the demo, 101 steps of 0.1 s:

| | POST holds | delivery |
|---|---|---|
| `progress_run` (stream) | **10.1 s** | Apache glues every ~4 s |
| `progress_push` (nchan) | **0.04 s** | exactly every 0.1 s |

With `mpm_prefork` a streamed request holds a whole Apache process. Push
holds only a socket in nginx, which is orders of magnitude cheaper.
**Anything longer than a few seconds belongs on push.**

## Verifying it works

```bash
# API
curl -s -H "X-App-Serial: t" -d "function=index" https://host/framework/api/

# push channel — NOTE the Accept header, without it nchan returns 403
curl -N -H "Accept: text/event-stream" \
     "https://host:8443/nchan/sub?token=…"

# publishing
curl -X POST -d '{"v":1,"cmds":[]}' "http://127.0.0.1:8081/nchan/pub?token=…"

# non-public directories must return 403
curl -o /dev/null -w '%{http_code}\n' https://host/pages/lte/sync.inc
```
