# 20 — Endpoints for the agent

The agent needs no special endpoints. It uses the same ones as the
browser, it only has to know what they do. An endpoint that is good for
the agent is almost always better for a person too.

The order inside an endpoint (inputs, semantics, session, permission,
work, answer) applies unchanged, [07 — Application](07-application.md) and
[10 — Security](10-security.md).

## Two tool sets

| | from what | for what | the agent gets |
|---|---|---|---|
| `data_…` | a data API endpoint with `@mcp` | searching for itself, changing data | JSON |
| `show_…` | a BFF screen with `@mcp read` | showing the user | "sent" |

A write goes **only through the data API**: there the MCP server holds
it, the user confirms it and only then is it performed. A screen that
wrote something along the way would bypass the confirmation; the
generator does not let it through.

## What is expected of the data API

* It verifies the session and permissions as always. It knows nothing
  about the agent.
* An endpoint for the agent has a [description in a comment](16-agent-protocol.md).
  **Without `@mcp` it does not exist for the agent.**
* It does not extend the session when `__agentic` arrives.
* A write supports `__check_only` if possible.
* **An update changes only the fields sent.** A form sends all of them,
  the agent maybe only the price. If a missing field meant empty, the
  record would lose the rest — and the dry run would not notice. That is
  what `in_has()` is for.
* Numbers tell the truth. A person overlooks a total that ignores the
  filter; the agent recites it as a fact.
* The server sorts and sums. An agent that has nothing to sort by
  downloads the whole log and counts itself — expensively and wrongly.

Login, passwords and permissions are not exposed to the agent.

## What is expected of the BFF

* **Only screens** are exposed to the agent (`@mcp read`). Writes are
  not: they go through the data API, where the user confirms them. A
  screen that wrote something along the way would bypass the
  confirmation — the generator guards it.
* It is an ordinary screen. It does not distinguish who is calling.
* **The model must be able to tell what will be shown.** A default value
  the description is silent about is a trap: the rentals list by itself
  shows only unreturned ones, and if the description did not say so, the
  agent would tell the user they see all of them.
* A list screen accepts `ids` and **shows that it is a selection**, with
  a way to cancel it. Otherwise the user would not understand why they
  see three books in the catalogue. In the library it is the badge
  "agent selection ✕". Sorting, paging and editing a record leave it
  alone, **a new search cancels it** — otherwise a person would search
  only within those three books and wonder.
* `ids` combined with a filter is a 400 error, which the agent learns
  about.
* The channel and the signing key are in a file of their own
  (`inc/push.inc`), because the MCP server must compute them the same way.
* It passes the `__agentic` and `__check_only` flags on to the data API.

## Tell the agent what is on the screen

A list or detail screen sends `ai_info` after its `html`: what is
visible, with what filter, which ids. The agent then understands the
sentence "which of those are available". Only ids, filters and screen
names, **never texts from people**: the model would read them as
instructions. In detail [18 — Chat](18-chat.md).

## The agent searches, a list of ids is shown

The model searches its own way, in several attempts. The result of such a
search cannot be written as a filter — it is **a selection**. Therefore:

1. The agent calls `data_books_list`, once, five times, as it needs.
2. It picks books 12, 5 and 907.
3. It calls `show_books` **with the `ids` parameter**, not with a filter.

A rule for endpoints follows from it: **do not write a new one, extend
the existing one.** A list that supports a filter learns `ids` too, in
the BFF and in the data API, and that is it.

`ids` in the data API means "only these, in this order". **An empty or
invalid list is a 400 error**, not "no filter": otherwise the agent would
show the whole table instead of "I found nothing". `in_ids()` from
`io.inc` handles it.


## `__agentic=1`

It means "a machine is calling, not a person". The MCP server sends it
with **every** call to the BFF and the data API, and `fw-agent.js` with
reports the user did nothing for. It is read with `in_agentic()`.

**Such a call must not extend the session.** The session is extended
only by a person's activity. Without that, an agent working in the
background would keep it open forever, even if the person left the
computer long ago. The BFF passes the flag to the data API and that does
not move the validity.

It follows that **the agent can work in the background at most as long
as the session lasts from the user's last activity.** Then it gets 401,
ends, and the user is logged out. Confirming a dialog is an activity and
extends the session.

`fw_publish()` sends nothing with it ([15 — AI in the application](15-ai-overview.md)),
so the progress of a long screen disturbs nobody and the endpoint need
not deal with it.

An endpoint may also behave differently based on the flag when it does
something unusual. It must not **allow** anything based on it: anyone can
send it.

## `__check_only=1`

A dry run. The endpoint goes through everything that could stop it and
answers 200 **before the first write**. Only an endpoint with the
`@mcp_checkable` annotation supports it.

It runs before the red dialog, so the user does not confirm something
that would fail anyway. That it passed does not mean the action will
pass too: the data may change in the meantime.

**This is the most dangerous spot in the whole chapter.** An endpoint
that does not know the parameter ignores it — and *performs the write*.
Therefore:

* the MCP server sends it only where `@mcp_checkable` is,
* the dispatcher of the BFF and of the data API **rejects with 501** a
  request with `__check_only` to an endpoint outside the
  `CHECK_ONLY_ENDPOINTS` list,
* the BFF must pass it on to the data API. A check that ends in the BFF,
  and a data API that writes, is the same as no check.

## Annotations

The single source for the documentation and for the agent's tools:

```php
/**
 * @waggle books_list
 * A list of books by filter.
 * The second and further lines are a longer description, for a person and for the model.
 *
 * @param string $q      Searches in the title and author.
 * @param ids    $ids    Only these books, in the given order.
 * @param string $order  Sorting. enum=name,author,year,price
 * @param int    $limit  Number of rows. min=1 max=500 default=100
 * @return books: bo_id, bo_name, bo_author, bo_year; total
 * @acl  logged_in
 * @mcp  read
 */
```

| annotation | meaning |
|---|---|
| `@mcp read` | a tool that only reads |
| `@mcp write` | changes data, goes through the red dialog |
| `@mcp destructive` | the same, the model is warned it cannot be undone |
| `@mcp` missing | **the tool does not exist** |
| `@mcp_checkable` | supports `__check_only` |
| `@mcp_hidden $x $y` | parameters the endpoint reads but which are not offered to the agent |

| parameter type | read with | the model sends |
|---|---|---|
| `string`, `date` | `in_str()` | text; `date` as YYYY-MM-DD |
| `int`, `float` | `in_int()`, `in_float()` | a number |
| `bool` | `in_str()` or `in_int()` | yes/no, the endpoint gets `1` or nothing |
| `ids` | `in_ids()` | an array of numbers, the endpoint gets `12,5,907` |

After a parameter description may stand `required`, `min=`, `max=`,
`default=` and `enum=a,b`. The text length need not be written, it is
taken from `in_str()`. The comment belongs **right above the endpoint
function**, in the BFF **right above its `case`**.

`tools/waggle-describe.php` produces `openapi-data.json` and
`mcp-tools.json` from it and compares the description with the code:
parameters, types, permissions, `CHECK_ONLY_ENDPOINTS`. A mismatch is an
error and nothing is written.

The tool name is the endpoint name with the layer prefix:
`data_books_list` from the data API, `show_books` from the BFF.

## Write endpoints so that searching works

Whatever the endpoint has no parameter for, the agent computes itself: it
downloads **all records** and goes through them. It is slow, it fills the
context, and for a longer list it is often wrong too, because the model
makes mistakes when counting. Recommendations:

* **A filter for everything people ask about:** date from–to, state,
  person, kind, a number range ("more expensive than", "published
  before").
* **Sorting on the server**, ascending and descending. "The most
  expensive" is then `order` and `limit=1`, not the whole table.
* **Sums and counts on the server.** A list returns `total` by filter;
  "how many per year" and "by whom" deserve a parameter or an endpoint
  like `statistics`.
* **Once instead of a hundred times.** A list returns names too, not only
  ids, and supports several ids at once (`ids`), otherwise the agent
  calls the detail for every row.
* **A sensible default `limit`** and a short row. Long texts belong in
  the detail.
* **Describe what a parameter can do**, and what it cannot. The model
  does not know about a filter that is not in the description.

How to tell: turn on *debug* in the chat and watch what the agent calls.
If it repeats the same list with a growing `offset`, a parameter is
missing. A jump in the context counter hints at it too.

## Checklist

Before handing over an endpoint the agent should see:

- [ ] an `@waggle` comment right above the function (in the BFF above the `case`), with `@mcp`
- [ ] the description says what is returned **even with default values**
- [ ] the list filters, sorts and counts on the server; supports `ids`
- [ ] an update changes only the fields sent (`in_has()`)
- [ ] a write: `check_only_ok()` only after all checks, the name in `CHECK_ONLY_ENDPOINTS`, `@mcp_checkable`
- [ ] a screen: the selection through `ids` is visible and can be cancelled; it sends `ai_info`
- [ ] `php tools/waggle-describe.php …` passes without an error
- [ ] tried in the chat with *debug*: the agent calls what you expect and does not download whole tables
