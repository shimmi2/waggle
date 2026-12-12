# 16 — Protocol for the agent (v2)

The exact rules for agent messages: the envelope, the signature, the
confirmation dialogs and what the MCP server must be able to do. The
whole picture and why it is like this is in
[15 — AI in the application](15-ai-overview.md).

## Version

Agent messages carry `"v":2`. **Everything else stays `"v":1`** — answers
to requests, ordinary push and window sync. Thanks to that 2.0.0 can be
rolled out one project at a time.

A 1.10 client does not execute a v2 message. That is how it should be: it
cannot ask the user, so it would execute it without confirmation.

## Envelope

A v2 message is **always signed** and goes **always by push**:

```json
{"v":2,"sig":"<hmac-sha256 hex>","p":"<the message JSON as a string>"}
```

It is signed the same way as a v1 batch ([04 — Protocol](04-protocol.md)):
exactly the text that is sent. The difference is in what is inside `p` —
for v1 an array of commands, for v2 **an object**, so the signature covers
the metadata too.

Four rules the client must keep:

1. **The inside decides.** If `p` holds an object, it is a v2 message,
   whatever `v` is written outside. The outer `v` is not signed, so
   nothing is allowed based on it.
2. **Cannot verify = discard.** A v1 batch that cannot be verified falls
   back to the unsigned set. A v2 message does **not** — it is discarded
   entirely. That applies to a missing key as well as to `http://`
   without `crypto.subtle`. The agent therefore **requires HTTPS**.
3. **Push only.** A v2 message from anywhere else is discarded.
4. **Without `fw-agent.js`, discard.** The core never executes v2 by
   itself.

## Messages

Common fields:

| field | meaning |
|---|---|
| `v` | `2` |
| `mcp_session` | the MCP server session, random, at least 128 bits |
| `seq` | a sequence number within `mcp_session`, from 1, increasing |
| `caller` | the id of the tab that asked (below, Who sees it) |

Plus exactly **one** of `block`, `cmds`, `step`, `expired`.

`seq` protects against replay: a message with a number the client has
already seen from the same `mcp_session` is discarded. The server
therefore assigns the number **and sends** the message under one lock —
otherwise two concurrent ones could swap on the way and the second would
be discarded.

### `block` — the header

Opens a block, i.e. one coherent thing the user decides about.

```json
{"v":2,"mcp_session":"m-9c1e…","seq":17,"caller":"4be0…",
 "block":{"id":"b-7f3a…","name":"Search result",
          "description":"I will show the twenty most borrowed space operas",
          "audit":null}}
```

| field | meaning |
|---|---|
| `id` | random, unguessable |
| `name` | the dialog title |
| `description` | a sentence for the user, written by the model |
| `audit` | the auditor's assessment, shown **above** the description; always `null` for now |

A second header with the same `id` overwrites the texts. It has no effect
on what the user has already decided.

### `cmds` — drawing (green dialog)

```json
{"v":2,"mcp_session":"m-9c1e…","seq":18,"caller":"4be0…","in":"b-7f3a…",
 "cmds":[{"op":"html","sel":"main","content":"…"}]}
```

The commands are the same as in v1. No new `op` arose. An optional
message `id` serves to recognise a repeated one (below, Unknown block).

### `step` — an agent action (red dialog)

The agent wants to **change** something. Nothing is drawn, the user
decides whether it may happen.

```json
{"v":2,"mcp_session":"m-9c1e…","seq":19,"caller":"4be0…","in":"b-7f3a…",
 "step":{"id":"s-41d0…","tool":"rental_return","args":{"rental":8812},
         "description":"I will return the book Dune, reader Novák",
         "check":"ok","audit":null}}
```

| field | meaning |
|---|---|
| `tool`, `args` | what exactly will be performed; shown in the detail |
| `description` | a sentence for the user, written by the model |
| `check` | `"ok"` = the dry run passed, `null` = the endpoint does not support it |

All texts come from the model or from data. They are rendered **as
text, never as HTML**.

### `expired` — the session expired

```json
{"v":2,"mcp_session":"m-9c1e…","seq":20,"expired":true}
```

The MCP server sends it when the BFF or the data API answers it with 401.
The client **does not log out** based on it — push has no authority for
that. It asks the BFF with the `waggle_agent_session` endpoint and only
the answer logs it out. The only message all tabs react to, whatever the
`caller`.

### Unknown block

A message whose `in` the client does not know is discarded. After a
reload the queue is gone, so after every push connection the client
reports with the `waggle_agent_attach` endpoint and the server sends the
unanswered ones again, with a new `seq`. An action or drawing the client
still has it recognises by `id` and does not queue a second time.

## What the agent may draw

Its own row in the access tables, next to `push`:

```js
Fw.access.agent       = [];        // unsigned: nothing
Fw.accessSigned.agent = ['html','append','remove','attr','value','text',
                         'class','busy','notify','debug','error','ai_info'];
```

There is no `session`, `call`, `url`, `history`, `subscribe`. An
installation adjusts the set in `config.js` like any other
([10 — Security](10-security.md)).

**Beware, `html` is in the set.** Without it the agent could show
nothing. Whoever has the channel key can therefore run code in the user's
browser. That is why only the BFF and the MCP server know the key, never
the agent or the model.

## Who sees it

The channel is derived from the session, so **all tabs** get the message.
Only the one **in which the user asked** reacts:

1. Every tab has a random id (`Fw.agent.caller`). A reload keeps it, a
   duplicated tab gets its own.
2. The chat sends it with the question in the `waggle_caller` parameter.
3. The agent passes it to the MCP server in the `X-Waggle-Caller` header.
4. The MCP server puts it into every message as `caller`.

It is neither a secret nor a permission, only an address. When the user
closes that tab, the message falls through and the agent never gets an
answer. The client discards messages without `caller`; an empty one is
reserved for tasks without a chat, which this version does not have.

## Green dialog

It protects against the agent overwriting a person's screen under their
hands after ten minutes of work.

`cmds` messages are queued per block. With the first one an unobtrusive
dialog shows in the corner: title, description, OK, reject and a field
for the reason.

| what happens | queue | further messages of the same block |
|---|---|---|
| **OK** | executed in order | executed right away while it is valid |
| **reject** | discarded | discarded while it is valid |
| validity expires | — | the dialog shows again |

The validity is 10 minutes by default and is set in `config.js`. The
queue has a cap of 100 messages, further ones are discarded. A logout
discards everything.

### Unlocking

Whoever has just asked the agent need not confirm the answer. The
`Fw.agent.unlocked` variable:

* is **set** by sending a message from the chat (`Fw.agent.ask()`, or a
  link or form with the `data-fw-agent` attribute),
* is **cleared** by any other request from this tab to the BFF — the user
  started doing something of their own.

While it holds, the green dialog is skipped. Approving the block is not
changed by it. The component's own requests (approval, rejection) do not
clear it.

## Red dialog

It protects data. A person can bring back a swapped screen, not a deleted
record. That is why it is stricter:

* **Unlocking does not apply to it.** Never.
* **It has no validity into the future.** Actions are collected and OK
  confirms **exactly those listed in the dialog**. The client sends their
  `id`.
* **When an action is added, OK greys out for half a second**, so that a
  person does not confirm something that popped up under their finger.

The protocol allows confirming only some: the client sends `ok` with
their `id` and `deny` with the `id` of the rest and a note for the agent.
The dialog does not offer it yet.

Approval must not rest on the browser. The MCP server has the action
stored with its parameters and after approval performs **what it stored**
— not what came from the client. The client sends only the `id`.

### When the action is performed

**At the moment of approval**, in the request with which the user
clicked. Not when the agent next speaks up — that could be in an hour, or
never.

Actions go in the order they came. When one fails, the rest are not
performed and get the state `skipped`. Each is performed **at most
once**: the state switches to `running` under a lock even before the
call.

### States

| state | meaning |
|---|---|
| `waiting` | waits for the user |
| `running` | approved, being performed |
| `done` | performed, the result is stored |
| `failed` | performing ended with an error |
| `skipped` | a previous action failed |
| `denied` | the user rejected, possibly with a reason |
| `expired` | nobody responded in time |

**The state, the result and the error text are always stored**, even if
nobody is asking at the moment. The action is performed in the user's
request, so the agent is not present and learns only what is stored.
`done` carries the data API's answer, `failed` the HTTP code and message,
`skipped` the id of the action that failed, `denied` the reason. The
message from the API goes to the user and to the agent.

## The user's answer

BFF endpoints. The MCP component brings them, the project does not write
them:

| `function` | parameters |
|---|---|
| `waggle_agent_batch_ok` | `mcp_session`, `block`, `kind`, `steps`, `seq`, `auto`, `reason` |
| `waggle_agent_batch_deny` | `mcp_session`, `block`, `kind`, `steps`, `seq`, `reason` |
| `waggle_agent_session` | `mcp_session` — is the session still alive? |
| `waggle_agent_attach` | `waggle_caller`, optionally `mcp_session` — resend what is waiting |

`kind` is `view` (green) or `step` (red). `steps` are action `id`s
separated by commas, only for `step`. `seq` is the last message that was
decided about, only for `view`. `auto=1` reports a display without
asking.

They are endpoints like any other and the [template](07-application.md)
applies to them. Step 4 is essential: **`mcp_session` must belong to the
session that is asking.** Otherwise someone else's actions could be
approved.

For green it is only a message for the agent, the browser has already
drawn. For red it performs the action.

## What the agent sees

Tools from endpoint annotations and two shared ones:

| tool | what it does |
|---|---|
| `waggle_block` | opens a block: `name`, `description` |
| `waggle_wait_for_batch_status` | waits for a decision: `block`, `timeout` |

When the model does not open a block, the server opens it itself with the
tool's name.

| the tool leads to | the agent gets immediately |
|---|---|
| data API, read | JSON with the data |
| BFF, read | "sent", `block`, `mcp_session` |
| any write | "waiting", `step`, `mcp_session` |

The agent never sees HTML. It knows the data from the data API and does
not assemble the screen from them.

`waggle_wait_for_batch_status` returns as soon as nothing waits for the
user, or after `timeout`. It returns the block state, the rejection
reason and for actions the result.

"Sent" means sent, not displayed. When nobody has the tab open, the
message falls through.

## What an endpoint must support

The `__agentic` and `__check_only` flags, annotations and design
recommendations are in [20 — Endpoints for the agent](20-ai-endpoints.md).

## What the MCP server does with the BFF's answer

1. **An error is not a screen.** HTTP status 4xx and 5xx and the `error`
   command are returned to the agent as a tool error. The BFF reports an
   expired session with an `error` command **with status 200**, so
   looking at the status is not enough. If it is 401, it additionally
   sends an `expired` message and calls nothing more until the end of the
   `mcp_session`.
2. **It removes disallowed commands** — `session`, `history` and the
   others outside the set. Above all `session`: forwarded, it would log
   the user out.
3. **It signs the rest and sends it** as one `cmds` message.

## Delivery

* **The key** is derived as `HMAC(secret, session)`. The secret is in the
  configuration of the BFF and the MCP server, the client gets the
  derived key through the `subscribe` command.
* **Two nginx settings**, `nchan_subscribe_existing_channels_only` and
  `client_max_body_size`, can silently turn push off. How to tell is in
  [12 — Troubleshooting](12-troubleshooting.md).
* **A new tab gets nothing older** (`first_message newest`).

## State on the server

The source of truth is a file per `mcp_session`, in a directory from the
MCP server configuration, **outside the docroot**, mode 0600. It contains
a fingerprint of the session (not the session itself), `seq`, blocks,
actions with parameters and results. Access under `flock`.

The BFF and the MCP server share it, so they must run on the same
machine. `cleaner.php` deletes files older than a day.

## What this version does not do

* Logging in to the MCP server other than with a valid Waggle session.
  Password, OAuth and tasks from cron come later.
* The auditor. The `audit` field is ready, the protocol will not change
  because of it.
* Approval on a device other than the one with the open tab.
