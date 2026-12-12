# Waggle

> Let's say adieu to the overlayered, fat and slow balls of dirt called
> high-level frameworks — and open a new era: agentic coding, top speed,
> safe and simple apps. Apps where data flows in parallel, asynchronous
> motion, like bees in a waggle dance.

Release **2.0.0**, protocol **v1**, agent messages **v2**.

*Česky: [README.cs.md](README.cs.md)*

> **Made in the Czech Republic.** Waggle was developed in Czech and
> translated to English for release 2.0. Code, comments, examples and
> default texts are English, but a Czech word may still turn up here
> and there — in a comment, a sample record or a log line. Your agent
> fixes that easily during deployment. The English documentation is a
> translation; corrections from native speakers are welcome.

## Why it exists

* **I do not like what frameworks like Symfony make of projects.** You
  throw in every bundle you might ever need, and then wait several
  seconds after every click. The frozen browser coughs up five items, the
  one you are looking for is not among them, you click the next page and
  wait again. You adjust the filter and wait once more.

* **I remember the time when a thousand items loaded into the browser in
  half a second.** SQL, Redis and a few other data sources were enough.
  I want that time back.

* **I do not like many layers in code either.** For thirty percent
  better clarity you pay with, say, Twig — an intermediate layer you
  generate from the layers above it anyway. It is silly to let an
  interpreted language, PHP or Python, generate the same page twice:
  today, tomorrow, a thousand times a day, and the same a year from now.
  Then an ORM is added, designed for the situation where all data from
  many sources is in one place. What a great idea. And even if I ignore
  how many times the interpreted language has to copy that data, you
  still pay for that cry of technology with worse query optimisation. On
  a larger project you also find that some operations are unusable and
  you have to bypass the ORM anyway — thereby perfectly bypassing its
  purpose too. And when you decide to swap MySQL for PostgreSQL, it turns
  out it cannot be done, and you give up.

  They have advantages too: more security and resilience against bugs in
  code — it is not so easy to forget a `WHERE`. That is why they still
  belong where money and precise transactions are handled. But in an
  average system eighty percent of the areas work over a single table.

* **Agentic coding puts this in a whole new light.** Rules for team work
  belong in project and company skills; no technology is needed to
  enforce them. Whoever insists on layers hits the token limit ten times
  sooner, while on one level you can work in the style of **one prompt =
  one new feature**. If you do not believe me, open this file again in
  two years.

That is why I present Waggle: a simple asynchronous framework with
practically no dependencies, focused on two things.

* Fast and safe agentic coding in the style of one prompt = one new
  feature.
* Easy conversion of old systems that reloaded the whole page on every
  click — again with an agent.

## Why Waggle

Waggle is a system of asynchronous little bees. They fly independently
from the hive to the pasture, come back and dance their waggle. That dance
**is** the command — direction, distance, target — and together they make
a whole. Bees do not ask each other and do not wait for each other. They
get an instruction and act.

The hive entrance, meanwhile, is firmly guarded and no foreign bee gets
through.

That is exactly what Waggle does between the server and the browser.

## How it works

The thin client has HTML and CSS templates, a JavaScript bootstrap and
its own code. It is not mandatory, but most business applications are
well served by the basic split into **a left menu, a top frame and a main
window**.

The client sends requests. The server sends **commands** and with them
finished pieces of HTML that is as abstract as possible. (I know this
sentence makes some people reach for a knife. Bear with me — what matters
is the purpose, security and function, not ideals.) The client applies
those commands to the DOM.

No build step, no dependencies, no SPA router, no Vue or React.

I include a reference server implementation in PHP, but nothing prevents
rewriting it with one prompt into Python or anything else — the
definition is the [protocol](docs/en/04-protocol.md), not that file. And
that is possible only thanks to the simplicity: a minimum of layers and
independence from a million tools.

## Skills replace the ORM and other layers

It rests on a few rules.

**The frontend** is about choosing a template: AdminLTE, Tabler, CoreUI.
The examples include a variant in plain HTML and CSS too.

**The backend for frontend** is about the application's state model, the
session, first-layer permissions and the code. This applies to it:

* It is one or several API modules on a server or in the cloud, sensibly
  divided — `auth/…`, `user/…`.
* Every module is "one big switch" with endpoints: `auth/login`,
  `auth/change_password`, `my_agenda/dashboard`.
* **Every endpoint must handle security in this order.** It is not a
  recommendation, it is a condition — see
  [07 — Application](docs/en/07-application.md) and
  [10 — Security](docs/en/10-security.md):

    1. **Importing inputs.** The first lines wrap everything that came
       from outside: `in_str()`, `in_int()`, `in_float()`.
    2. **Semantics.** Cheap checks without touching the database:
       `if (!$id) throw_http_error(400, 'Missing id');`
    3. **Session**, i.e. authentication — unless the module handles it
       globally:
       `if ($user === null) throw_http_error(401, 'You are not logged in');`
       This order, by the way, protects better against a primitive DDoS:
       the attacker gets to nothing expensive.
    4. **Permission for the endpoint:**
       `if (!acl_check($user, 'delete_users')) throw_http_error(403, 'You do not have permission');`
    5. **The actual work.** It reads data and does what it should. In the
       three-tier model it calls the data API, which has its own
       permission check. In the two-tier one SQL, Redis, InfluxDB and the
       other places where data lies are enough for you. For lofty ideals
       you have agents, not an ORM.

* In the **three-tier** model the third layer works the same way. It
  differs only in returning atomic clean data, as an API should, and it
  can be shared with other clients too — say apps for Android and iOS. It
  usually has no state model and does not deal with HTML fragments. It
  may well be an existing API. But whoever connects Waggle to lazy
  Symfony endpoints goes from the frying pan into the fire.
* I often get asked about **fine-grained permissions in the answer**. It
  is not a problem:

  ```php
  if (!acl_check($user, 'money_boss')) unset($result['real_expenses']);

  foreach ($items as $p) {
      if (!$p['confirmed'] && !acl_check($user, 'see_unconfirmed')) continue;
      $result[] = $p;
  }
  ```

* Where the data API returns data JSON, the BFF returns
  **a set of Waggle commands**.
* A set of commands is one or more instructions like "put the subwindows
  `goods_filter` and `goods_results` into the main window". It is
  triggered, for example, by a click on a menu item that sends
  `get_goods` to the BFF; the answer is that set.
* The framework supports the [`busy`](docs/en/04-protocol.md) operation,
  so it is trivial to show "analysing… 10 %" and then send the data. The
  framework removes the overlay by itself as soon as the result arrives
  into the same window.

## Three layers

The repository has three layers that behave entirely differently. Before
you start taking anything from it, check which one it belongs to — it
saves a lot of needless questions.

| layer | what it is | how often it is taken |
|---|---|---|
| **library** | `io.inc`, `fw.inc`, `fw.js`; optional AI: `fw-agent.js`, `fw-chat.*`, `mcp/fw-mcp.inc`; optional languages: `fw-texts.*` | **continuously**, with the `tools/fwdeploy.sh` script |
| **skeleton** | `examples/library/*` or `examples/basic_demo/bff/{index.php,config.inc,inc/*}` | **once** when a project is born, then it diverges |
| **demos** | `examples/basic_demo/bff/pages/*`, `examples/basic_demo/app/*`, `examples/basic_demo/app-adminlte/*` | **never** — they are only read |

**The library is three files.** In a real project it is a fraction of
the whole: `fw.inc` (protocol) 16 kB, `io.inc` (input and output hygiene)
11 kB, `fw.js` 48 kB against megabytes of template. They are never edited
in a project — every change belongs in a new Waggle version.

`fw.inc` loads `io.inc` itself and must lie **next to** it; `fwdeploy.sh`
distributes them together. A layer that should know nothing about the
protocol — typically the data API of a three-tier application — loads
only `io.inc`. Never both in one process: they share names and PHP
crashes on a double declaration.

**The skeleton diverges on purpose.** The demo BFF dispatcher has 13 kB,
the library's 33 kB; every project adapts it its own way.

**The demos are reference text, `library` is a starter kit.**
`examples/basic_demo/app` and `examples/basic_demo/app-adminlte` are the
same application once in bare HTML and once in AdminLTE — they are here
to show that the markup is the only thing that differs between them.
`examples/library` is something else: a whole three-tier application with
an installer, from which **a new project starts**.

```
fw.js       library, client
fw.inc      library, server — the Waggle protocol (reference implementation in PHP)
io.inc      library, server — input and output hygiene, knows nothing about the protocol
fw-agent.js optional, client — confirming agent messages (docs/en/16)
fw-chat.js  optional, client — chat with the agent (docs/en/18)
fw-chat.inc optional, BFF — chat with the agent (docs/en/18)
mcp/        optional, MCP server (docs/en/17)
fw-texts.js  optional, client — texts in other languages (docs/en/05)
fw-texts.inc optional, server — texts in other languages (docs/en/06)
tests/      client tests
examples/
  basic_demo/
    bff/          demo BFF — one dispatcher, two fragment sets
    app/          demo WITHOUT AdminLTE — bare HTML and custom CSS
    app-adminlte/ demo WITH AdminLTE 4 — the same code, different markup
  library/        SKELETON: frontend + BFF + data API, MySQL, installer
  async_sender/   sends a batch to the browser outside an HTTP answer (cron, daemon)
docs/en/    documentation in English, 20 chapters; docs/ in Czech
doc/        the generator of the browsable documentation
tools/      distributing the library into projects
.claude/    skills for working with Waggle
LICENSE     Apache License 2.0, full text
NOTICE      copyright and licences of bundled third-party code
nginx-nchan.conf.example
```

The demos need nothing but PHP. `examples/library` needs MySQL and has
its own [README](examples/library/README.md) — start there if you are
building something new.

## Quick start

```html
<div id="left_menu"></div><div id="top_frame"></div><div id="main"></div>
<script src="../fw.js"></script>
<script src="app.js"></script>   <!-- Fw.init({ bff: '../bff/' }); -->
```

`Fw.init()` belongs in a file, not in a `<script>` in the HTML —
otherwise a strict CSP (`script-src 'self'`) will not work, see
[11 — Deployment](docs/en/11-deployment.md).

```php
require __DIR__ . '/config.inc';
require __DIR__ . '/../fw.inc';
fw_boot();

send_answer([
    ['op' => 'html', 'sel' => 'main',      'content' => '<h1>Hello</h1>'],
    ['op' => 'html', 'sel' => 'top_frame', 'content' => 'Logged in'],
]);
finish_answer();
```

A link that calls it without reloading the page:

```html
<a href="#?function=index&id=42" data-fw>Detail</a>
```

## Two examples, one BFF

`examples/basic_demo/app/` and `examples/basic_demo/app-adminlte/` are the
same application. One in bare HTML, the other in AdminLTE 4. They run
through **one** `examples/basic_demo/bff/` and differ **only in the markup
of the fragments** — endpoints, session and protocol do not differ by a
single line.

The application sends the skin in every request:

```js
Fw.init({ bff: '../bff/', params: { skin: 'lte' } });
```

```php
$skin  = in_str('skin', 8) === 'lte' ? 'lte' : 'plain';
$PAGES = __DIR__ . '/pages/' . $skin;
```

That is why a third skin can be added without a single change to the
logic. It is also the answer to the question "do I have to use AdminLTE
because of the framework" — you do not have to use anything at all.

Demo login: `tomas` / `password`. Before a live deployment change
`AUTH_SECRET` in `examples/basic_demo/bff/config.inc` and switch
`FW_DEBUG` to `false` — with `true` the error message reveals paths on
disk.

## Language

Since 2.0 code, comments, examples and the default user texts are in
English. The other languages (Czech so far) are in one file per layer,
`fw-texts.js` after `fw.js` and `fw-texts.inc` after `fw.inc`, and are
chosen per user: by `<html lang>` or `Fw.init({ lang })`, and the client
sends the language to the server with every request — see
[05](docs/en/05-client.md#language) and [06](docs/en/06-server.md#language).
Another language: add a block to both files.

## Upgrading from 1.x

* **The default texts are English.** Whoever wants another language adds
  `fw-texts.js` and `fw-texts.inc` and sets `<html lang>`: copy the files
  into the project once, from then on `fwdeploy.sh` keeps them up to date.
* `fw_publish()`: the named parameter `i_od_agenta` is now `from_agent`.
* `fw_busy_done()` without a text shows "Done" ("Hotovo" in Czech).
* The annotation `@acl přihlášený` is now `@acl logged_in`.
* `fw_route()`: the parameter is named `$screens`.
* The list of endpoints with a dry run is `CHECK_ONLY_ENDPOINTS` (was
  `UMI_CHECK_ONLY`), read by `waggle-describe.php`.
* The demo password is `password`.
* `examples/library` is in English: names in code, CSS classes, installer
  profiles (`city`, `small`) and the default database `library`. Whoever
  has already started a project from it need not change anything — the
  skeleton diverges on purpose.

## Documentation

Browsable version: **[`doc/`](doc/index.html)** — one page, generated
from `docs/en/*.md` with `php doc/build.php`. The Czech version is
[`doc/cs.html`](doc/cs.html) from `docs/*.md`; both have the same
chapters and headings and the generator checks it.

| | |
|---|---|
| [01 — Motivation and goals](docs/en/01-motivation.md) | why it exists, what it avoids, its relation to ORM and generated code |
| [02 — Principles](docs/en/02-principles.md) | twelve rules the whole design rests on |
| [03 — Glossary](docs/en/03-glossary.md) | **frontend, BFF, data API** — one name for one thing |
| [04 — Protocol](docs/en/04-protocol.md) | envelope, transports, full command reference |
| [05 — Client](docs/en/05-client.md) | `fw.js` — API, events, transports, hooks |
| [06 — Server](docs/en/06-server.md) | `fw.inc` + `io.inc` — inputs, answer queue, errors, stream, push |
| [07 — Application](docs/en/07-application.md) | demo BFF structure, **the endpoint template**, skins |
| [08 — Integration](docs/en/08-integration.md) | AdminLTE and the general procedure for any template |
| [09 — Migration](docs/en/09-migration.md) | a cookbook for converting an old project |
| [10 — Security](docs/en/10-security.md) | inputs, escaping, paths, tokens, permissions |
| [11 — Deployment](docs/en/11-deployment.md) | Apache, nginx, nchan, production checklist |
| [12 — Troubleshooting](docs/en/12-troubleshooting.md) | traps we ran into and how to recognise them |
| [13 — New project](docs/en/13-new-project.md) | how to start from `examples/library` — **a cookbook for the model too** |
| [14 — Roadmap](docs/en/14-roadmap.md) | components; what is done in AI and what comes next |
| [15 — AI in the application](docs/en/15-ai-overview.md) | **start here:** overview, diagram, modules, who talks to whom |
| [16 — Protocol for the agent](docs/en/16-agent-protocol.md) | the v2 envelope, confirmations, the contract for the MCP server |
| [17 — MCP server](docs/en/17-mcp.md) | how it works, waiting for the user, what it guards |
| [18 — Chat with the agent](docs/en/18-chat.md) | the chat window, `ai_info`, what the model gets |
| [19 — AI: deployment and configuration](docs/en/19-ai-deployment.md) | step by step, all options, problems |
| [20 — Endpoints for the agent](docs/en/20-ai-endpoints.md) | rules, annotations, checklist |

## Skills

`.claude/skills/` contains three guides written for language models — and
incidentally for people too, because it is simply written-down
experience. They are in Czech for now; a model reads them fine.

* **`waggle-page`** — how to write an endpoint and a fragment, in what
  order, what the framework guarantees and what not, and the most common
  traps
* **`waggle-migrate`** — converting an old project and a catalogue of
  eleven traps of old PHP on version 8, from real findings
* **`waggle-ai`** — chat, agent and MCP server: how to turn them on and
  how to write endpoints the agent will use

A hive has no architect. It has simple rules and many workers — today
more and more often agents. That needs no high-level framework, but a
set of skills that keeps a uniform approach. That is why they are here,
not as an appendix.

## Distributing to projects

Projects carry **their own copy** of `io.inc`, `fw.inc` and `fw.js`, not a
symlink. A bug in `fw.inc` means the project does not run at all; with a
symlink it would go into all projects at once and deploying one at a
time would be impossible. With a copy, each project's git shows which
framework version it runs on.

```bash
./tools/fwdeploy.sh --check            # what runs where
./tools/fwdeploy.sh <path>...          # distribute from this tree
./tools/fwdeploy.sh --from v1.10.2 …   # distribute from a GitHub release
```

Without `--from` this tree is used, so it works offline too. With
`--from` the files are downloaded from a tag or branch — that way you can
distribute even to a server where Waggle has no working copy. A
downloaded file is checked before overwriting: when there is no
`FW_RELEASE` in it, the script ends and touches nothing. A truncated
download has no way to bring down a running project.

No Composer or npm, on purpose. Because of a few files a `vendor/` with
an autoloader or `node_modules` would be added — exactly the snowball the
subtitle sends packing.

The list of projects can be in `tools/targets.local` (outside git, it is
a local matter). The script never creates a file that is not yet in the
target — otherwise a typo in a path would produce a new file instead of
an error.

## Licence

**Apache License 2.0** — the full text in [`LICENSE`](LICENSE), authorship
and bundled third-party code in [`NOTICE`](NOTICE).

It means you may use Waggle for anything including commercial
deployment, change it and distribute it further. There are three
conditions: keep the copyright and `NOTICE`, **mark what you changed**,
and do not take rights to the name — the licence does not grant them.

The second is not a formality. The value of Waggle is that it is a
convention that can be handed to a person or a model with the same
result. A fork that quietly changes the protocol and keeps the name
destroys that value — and that is exactly why it is Apache and not MIT.

The library is **`io.inc`, `fw.inc` and `fw.js`**; all three carry a
licence header, because they are copied into other projects and it must
be clear where they come from. The example
`examples/basic_demo/app-adminlte/` bundles AdminLTE, Bootstrap and
Bootstrap Icons — all MIT, each with its licence in its directory. They
are not part of Waggle.
