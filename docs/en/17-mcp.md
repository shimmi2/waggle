# 17 — MCP server

It gives the agent tools over the data API and the BFF. Why it is like
this is explained in [15 — AI in the application](15-ai-overview.md), the
exact wording of messages in [16 — Protocol for the agent](16-agent-protocol.md).
Here is how it works. Deployment and options are in [19](19-ai-deployment.md).

It is one file, `mcp/fw-mcp.inc`. No database and no daemon: the state of
a conversation is one JSON file, deleted after a day.

## What is in the project

Every project has its own copy, just like `fw.inc`:

| file | whose | what is in it |
|---|---|---|
| `mcp/fw-mcp.inc` | library | the whole server, **do not edit** |
| `mcp/mcp-tools.json` | generated | tools from comments on endpoints |
| `mcp/setup.inc` | project | addresses and the channel, twenty lines |
| `mcp/index.php` | project | the entry for the agent, five lines |

The pattern is `examples/library/mcp`. The BFF and the MCP server must
run **on the same machine**: they share the conversation state.

## Turning it on

The procedure and all options are in
[19 — Deployment and configuration](19-ai-deployment.md).

## How the agent talks to it

Plain MCP over HTTP: JSON-RPC, POST, no stream. Plus headers:

| header | what is in it |
|---|---|
| `X-App-Session` | the user's session, 401 without it |
| `X-Waggle-Caller` | the tab id; without it only reading works |
| `Mcp-Session-Id` | returned by `initialize`; a foreign or unknown one is 404 |
| `X-Waggle-Park` | I can sleep, this is my key (below) |

**One conversation in the chat = one `initialize`.** The agent remembers
the id and continues with it even after waking up. On 404 it starts
again.

Tools the user will see additionally have a required
`waggle_description`: the sentence the user decides by. An optional
`waggle_block` groups several actions under one OK; the `waggle_block`
tool gives the id.

```
data_rental_rent { book: 5, user: 1, waggle_description: "I will lend you Dune" }
  → { status: "waiting", block: "b-…", step: "s-…" }

waggle_wait_for_batch_status { block: "b-…" }
  → { status: "done", steps: [ { state: "done", result: { re_id: 281170 } } ] }
```

## Waiting for the user

The user may click in a second, or in an hour. There are two ways:

**The agent goes to sleep.** It calls the wait with the `X-Waggle-Park`
header and a key. If it is decided, it gets the result right away. If
not, it gets `"status":"parked"`, stores the work in progress and
**ends**. Nothing hangs anywhere. When the user decides, the server
sends to `AGENT_URL/v1/wake` (the key is `AGENT_KEY`):

```
POST …   Authorization: Bearer …   X-App-Session: …   X-Waggle-Caller: …
{ "key": "…", "mcp_session": "m-…", "result": { "status": "done", … } }
```

The agent answers 2xx and continues. When it does not answer, it is
tried again as soon as the user clicks another dialog or the browser
connects. Two rules for the agent:

* **It must store itself before it calls the wait.** The user may click
  right away.
* **Do not store the session.** It arrives in a header on wake-up, from
  the request with which the user clicked. So no component holds the
  session longer than the person.

**The agent waits.** Whoever cannot sleep waits at most `wait` seconds
from the settings (300 by default) and may repeat the wait. The limit is
not nginx — the server sends it a space every 15 seconds so the
connection is not cut — but **PHP**: every wait holds one FPM process.

## When the browser disconnects

After F5 or a laptop sleeping, the dialogs are lost. After every push
connection `fw-agent.js` calls `waggle_agent_attach` and the server sends
it the unanswered ones again. Only a tab that has already received
something from the agent does this.

A tab that also sends `mcp_session` **takes over** the conversation:
further questions go to it. That is how a chat opened elsewhere
connects.

## What the server guards

* A foreign conversation is not found even if someone knows its id: the
  file is looked up under a fingerprint of one's own session. The
  session itself is not in it.
* Arguments from the model are verified against the schema. A text
  longer than the endpoint reads is an error — the endpoint would
  silently trim it.
* Only commands from the `MCP_OPS` list pass from the BFF's answer.
* An action is performed at most once, even if three clicks arrive at
  once.
* An action cannot be approved by a request with `__agentic`.
* When performing crashes midway, the state is "result unknown" and the
  agent should verify it by reading. It is not repeated blindly.

## When it does not work

The table is in [19](19-ai-deployment.md), at the end.
