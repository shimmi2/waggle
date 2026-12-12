# 03 — Glossary

One name for one thing. If you take only this chapter away from the
documentation, you will understand each other.

## Layers

Layers are told apart **by what they speak**. That is the only criterion
that holds in a two-tier as well as a three-tier application — and it can
be verified with grep.

| term | what it does | speaks | in the examples |
|---|---|---|---|
| **frontend** | the browser side, written in JavaScript: renders and reacts to events. Has no application state and no router. | Waggle, the client side | `examples/library/app/` |
| **BFF** | *Backend For Frontend*. Application logic and assembling HTML; **the only server layer that speaks Waggle**. | Waggle | `examples/library/bff/`, `examples/basic_demo/bff/` |
| **data API** | owns the data, enforces permissions; knows nothing about the protocol | JSON over HTTP | `examples/library/api/` |

**BFF** is *Backend For Frontend*: a layer whose shape is determined by
the needs of the screen, not by the shape of the database. That is why it
assembles HTML — it knows what should be drawn.

Yes, it means HTML is generated on the server, and it even gets a little
dirty with the needs of a particular frontend: a fragment for AdminLTE
knows about `card` and `card-body`, a fragment for bare HTML does not. But
it is kept **to the necessary extent** — CSS, JavaScript and other clutter
stay on the browser side and do not creep into the fragment. In
`examples/` this is visible on one application in two coats: bare HTML and
AdminLTE differ **only in the markup of the fragments**, the endpoints and
the protocol not by a single line.

In the age of agentic coding this duplication no longer hurts the way it
used to. Writing a second set of fragments from the first one is work a
single prompt does today — and the result is checked at a glance, because
it is HTML and not the configuration of a template engine.

**The data API** is the ordinary thing almost every project has today and
which is commonly called REST: a request over HTTP, an answer in JSON,
errors by status code. In `examples/library` it is built after the data
APIs of the author's business projects, so it is deliberately boring and
you will recognise it at first sight. It is not strict REST — an endpoint
is called by name (`?fn=books_list`), not by a path to a resource; that
changes nothing about how you work with it. Why, and what goes with it, is
in [11 — Deployment](11-deployment.md#the-address-is-the-root-parameters-are-in-the-query).

**"Backend" is not the name of a layer.** As a loose label for
"everything on the server" it passes, but never as the name of a tier: in
a two-tier application it would mean the BFF, in a three-tier one the data
API. Say either BFF or data API.

## Two models

| model | layers | when |
|---|---|---|
| **two-tier** | frontend + a BFF that touches the data directly | converting an older monolith; a separate data layer would be extra work without benefit |
| **three-tier** | frontend + BFF + data API | a new project, or when another client uses the data too — a mobile app, an integration, an agent |

Waggle is the same in both cases and the protocol does not differ. Only
where the BFF gets its data from changes: in the first case from the
database, in the second from the data API over HTTP.

## The library and what is around it

| term | what it is |
|---|---|
| **library** | `fw.js`, `fw.inc`, `io.inc`. Copied into the project, never edited there. |
| **skeleton** | the dispatcher, configuration, helper files. Copied once when the project is born, and from then on it is **your** code — changed as needed and no longer synchronised with the library. |
| **example** | `examples/*`. Reference text, not a dependency. |
| **fragment** | a piece of HTML inserted into a window. Usually the BFF assembles it and sends it right in the response as the content of an `html` command. With the `url` command the browser can also download it itself — from its own address, even with GET parameters and with the session headers, so that address may answer according to who is asking too. |
| **window** | a named area of the page that commands target — `left_menu`, `top_frame`, `main`, `overlay`. Usually a `<div>` with that `id`. A convention, not a rule: the target is always a CSS selector, so a command can also target a single element — say one form field or a table row. |
| **command** | one item of the answer: `op` plus its parameters. The full list is in [04 — Protocol](04-protocol.md). |

## AI (since release 2.0)

| term | what it is |
|---|---|
| **agent** | a program that holds a conversation with the model and calls tools. In Waggle, Stanban. |
| **model** | a language model behind the OpenAI API; the agent calls it, the application never does. |
| **MCP server** | offers the agent tools over the application, `mcp/fw-mcp.inc`. |
| **tool** `data_…` | a data API endpoint; the agent gets JSON. |
| **tool** `show_…` | a BFF screen; it is shown to the user, the agent gets "sent". |
| **green dialog** | the agent wants to show something; the user allows or rejects. |
| **red dialog** | the agent wants to change data; without OK nothing happens. |
| **`caller`** | the id of the tab the agent's answers belong to. The model does not see it. |
| **`ai_info`** | a command: what the user has in front of them in a window, put for the agent. |
| **sleeping** | the agent waits for the user's decision by ending; a click wakes it up. |

## Names in the code

| | |
|---|---|
| `Fw.init({ bff: … })` | the BFF address. Up to 1.6.1 the key was called `api`, which was confusing — the browser never calls the data API. The old key still works. |
| `BFF_URL`, `BFF_CACHE_DIR` | BFF configuration in `examples/library` |
| `API_URL` | the address of the **data** API the BFF calls |
| `in_*` | input readers from `io.inc` |
| `is_word()` | a predicate, not a reader — it reads nothing |
| `bff_*` | BFF helper functions in the author's projects |
