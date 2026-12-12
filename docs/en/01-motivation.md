# 01 — Motivation and goals

> Let's say adieu to the overlayered, fat and slow balls of dirt called high-level frameworks — and open a new era: agentic coding, top speed, safe and simple apps.

Waggle came out of **two needs that met at the same moment**. Each of
them alone would have led to a different tool; together they led to this.

## Goal 1 — an answer to vibecoding

Today code is written by language models on a large scale. That reverses
the economics high-level frameworks stood on: the historical justification
for abstract layers was *hand-written boilerplate is expensive, so we hide
it.* When generating boilerplate is cheap and reading the result is fast,
the trade reverses — explicit, traceable, greppable code beats a clever
abstraction.

The model alone does not deserve the credit, though. A model generates
**plausible** code, not necessarily **consistent** code. Forty endpoints
written without a specification are forty slightly different endpoints,
and that is worse than a layer, because nobody enforces consistency.

What makes generation a usable strategy is a **written, narrow and
enforced convention**: a fixed protocol, a fixed endpoint skeleton, a
fixed set of input functions, a fixed set of commands. Then generating is
fast filling-in of a known template and the result can be checked at a
glance.

That is why this documentation is also **a brief for the generator**.
[07 — Application](07-application.md) contains the endpoint template,
which can be handed to a person or a model with the same result. The
skills in `.claude/skills/` are part of the repository for the same
reason, not an appendix.

The second consequence is practical: on a single level you work in the
style of **one prompt = one new feature**. Whoever insists on layers hits
the context limit much sooner, because one change touches five files in
four languages.

## Goal 2 — what to do with twenty-year-old applications

The second need is concrete and old: PHP applications where every button
and every link submits a form and triggers a full page reload. It works.
But it is slow, it flickers, the scroll position and half-typed field
content get lost — and with an elaborate template like AdminLTE the whole
layout is needlessly transferred and reinitialised on every click.

The usual answer is "rewrite it in Vue". That means a build step,
`node_modules`, a second language, duplicated logic on both sides and a
year-long rewrite.

Waggle is a different answer: **leave the server logic where it is and
change only the way it is delivered.** An existing page is converted by
adding an attribute, not by rewriting:

```html
<a href="#?function=detail&id=1">Detail</a>
<a href="#?function=detail&id=1" data-fw>Detail</a>
```

Endpoints stay in PHP and generate HTML as before, they only send it as a
command instead of a whole page. The step-by-step procedure is in
[09 — Migration](09-migration.md).

Migration is not the ceiling, though. Streamed responses, push from the
server, sync between windows and fine-grained addressing of elements are
things most SPA frameworks solve in a more complicated and costly way —
so the same foundation carries applications written from scratch too.

## Why "Waggle"

The bees' *waggle dance* is the only way bees tell each other where to
fly. The dance carries the direction, the distance and the quality of the
source — and it is a **command**, not data to interpret. The bee does not
receive it as JSON it has to render itself.

The Waggle protocol plays the same role: the server sends a finished
command, the client carries it out. No schema, no logic duplicated on
both sides, no model that has to be kept in sync.

And the hive has no architect and no high-level framework. It has simple
rules and many workers — today more and more often agents.

## What the framework avoids

| avoids | reason |
|---|---|
| a build step | the source is what runs; debugging needs no source maps |
| `node_modules` | zero dependency maintenance, no supply chain |
| a client-side router | the `history` command handles the URL, the server holds the state |
| templates on the client | the BFF assembles HTML — the middle layer that knows the application logic |
| ORM | see the next section |

## No ORM: what you gain and what it costs

In this architectural style data travel the path
**DB → API → BFF → HTML**:

| layer | what it does |
|---|---|
| **DB** | holds the data |
| **API** | makes them accessible — exactly the role an ORM would otherwise play |
| **BFF** | application logic and assembling HTML |
| **frontend** | renders and reacts to events |

The reference model is `examples/library`, where these layers really are
separated, each on its own domain. A simplified integration, where the BFF
touches the data itself and the API is missing as a separate layer, is
legitimate too — when converting an older monolith, another route usually
does not even make sense.

On this path data never become a domain object. An ORM is a machine for
turning rows into objects that are rendered once and thrown away; in an
application that uses data exactly once and exactly for rendering, that is
extra overhead — hydration, lazy loading with surprises, N+1 queries and
learning a query language instead of SQL. That argument held before
language models and holds after them.

The downsides of that choice are real, though, and it is better to know
them up front.

**The framework does not handle schema evolution.** An ORM usually brings
a database migration tool; there is none here. Few pay as much for that
loss as it seems at first sight: on larger projects automatic evolution
was more theory than practice. A non-trivial change — splitting a column,
recomputing historical data, changing the meaning of a flag — was written
by hand anyway, and the tool served at most as a record of what had
already run.

In the age of agentic coding the remaining part moves too: an agent can
write the migration script from a description of the change and the
schema in front of it. What stays with people is **running it safely** —
with a backup, a trial on a copy and a plan for going back. Neither an ORM
nor an agent solves that for you.

**Security is held not by a layer but by the author.** An ORM
parameterises queries no matter who writes them. Generated and
hand-written code is only as safe as the person reading it is attentive.
The framework's answer is not a layer but **a shorter safe path**:
`in_int()` is shorter than reaching into `$_REQUEST` and casting,
`is_word()` is shorter than checking a path by hand, `esc()` is shorter
than `htmlspecialchars()` with three arguments. Details in
[10 — Security](10-security.md).

**That is not the end of ORM, nor should it be.** An ORM catches a
forgotten `WHERE`; here nothing catches it. Identity map, unit of work and
transaction boundaries are mechanisms an ORM handles well and this style
not at all — and for complex operations over several tables, for exact
transactions and wherever money is involved, it keeps its place. This
section is not an argument against ORM, it is a description of when it
does not pay off.

Because in an application of the "form, list, detail" kind those
mechanisms never come into play. The decision rule is simple: **how many
agendas in the system touch a single table?** When most of them do, you
pay for an ORM and do not use it — and nothing stops you from using it
only where it really fits.

## What the framework deliberately does not handle

The database, a template language, authentication, server-side routing,
validation, localisation of the application. All of that is the project's
business. The framework does one thing: **it delivers a command from the
server into the DOM, over four transports and in one format.**

It is not a gap, it is **a division of labour**. What a technology layer
used to hold, conventions and skills hold now. A convention can be read in
ten minutes, is not held in process memory, adds no round-trip and does
not go stale with the next major version — and it can be handed to an
agent as well as to a person, which cannot be said of a layer.

Ready-made building blocks beyond the library are being prepared
separately, as examples and components. See [14 — Roadmap](14-roadmap.md).
AI (agent, chat, MCP server) is finished as of release 2.0 and just as
optional, [15 — AI in the application](15-ai-overview.md).

## What it stands on and what it must not stand on

This is the boundary of the library and it is held **firmly**. It is easy
to dilute it with one "but that is handy", and then there is no way back.

**There is one hard dependency: HTML, CSS and JavaScript in the
browser.** `fw.js` needs nothing else — no build step, no bundler, no
third-party library.

**There is one optional one: nchan.** For asynchronous delivery in
general — that is, wherever the server needs to speak before anyone asks
it. The progress of a long operation is only the most visible case; live
monitoring, notices about an event someone else triggered, or data that
change by themselves live on it too. Without nchan everything else works,
only these things are delivered by a stream, or not at all.

What **does not belong** in the library **and never will**:

| | why it is not a dependency |
|---|---|
| AdminLTE, Bootstrap, any template | `examples/basic_demo/app-adminlte/` is an **example**, not a part. `examples/basic_demo/app/` proves it works without them. |
| PHP | `fw.inc` and `io.inc` are the **reference implementation** of the server side, not its definition. The definition is [04 — Protocol](04-protocol.md). Rewriting them in Python or Go is a day's work. |
| the author's specific projects | Their libraries stay with them. Nothing that knows what someone else's database looks like ever gets into the repository. |

The rest of the repository content is **examples and tools**, not the
library: `examples/*`, `tools/fwdeploy.sh`,
`examples/async_sender/async_sender.php`. A tool may be in PHP, may assume
nchan, may do as it likes — because nobody has to use it. The library may
not.

The test that settles it: **what stops working if that thing disappears
tomorrow?**

* AdminLTE disappears → only `examples/basic_demo/app-adminlte/`
* PHP disappears → the server side gets rewritten, the protocol still holds
* nchan disappears → only push; fetch and stream keep running

When the answer is "the framework", it is a dependency and does not
belong there.

**One place breaks this purity today**, so it does not come as a
surprise: the default overlay of the `busy` operation has
`z-index: 1050`, which is Bootstrap's number for the modal backdrop. It
works elsewhere too, but it is a value taken from someone else's library.
It should properly be a variable with this default value.
