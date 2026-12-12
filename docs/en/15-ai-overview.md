# 15 — AI in the application: overview

The user types into the chat "find the twenty most borrowed space operas"
and the result appears **in the catalogue screen**, as if they had
filtered it themselves — with the same links, buttons and paging. To
"which of them are available?" the agent answers in the chat, because it
knows what the user has in front of them. And when it should change
something, say lend a book, the user confirms it in a dialog.

The agent does not draw it. **The BFF** draws it, with the same code as
always. The agent only calls its endpoint, and the commands the BFF
returns travel to the browser by push. The agent produces no HTML and
never sees it, so no second screens arise because of it and nothing has
to be maintained twice.

None of this is mandatory. A project without an agent does not load
`fw-agent.js` or `fw-chat.js` and has no MCP server; the application runs
as before.

This chapter is the entry gate: what is made of what and how it talks
together.

| I want to | chapter |
|---|---|
| turn on AI in a project, configure it, deploy it | [19 — Deployment and configuration](19-ai-deployment.md) |
| write endpoints the agent will use | [20 — Endpoints for the agent](20-ai-endpoints.md) |
| the exact wording of messages, signatures, dialogs | [16 — Protocol for the agent](16-agent-protocol.md) |
| how the MCP server works | [17 — MCP server](17-mcp.md) |
| the chat window and `ai_info` | [18 — Chat with the agent](18-chat.md) |
| how the agent works | `STANBAN-AGENT.md` in the [Stanban repository](https://gitlab.starnet.cz:9001/tomas/stanban-agent) |

## What it is made of

```
      BROWSER                    BFF                       DATA API
 ┌───────────────┐        ┌──────────────────┐        ┌──────────────┐
 │ screens       │ click  │ screens          │  fn=…  │              │
 │ fw.js         │ ─────► │ fw.inc, io.inc   │ ─────► │  endpoints   │
 │               │ ◄───── │                  │ ◄───── │  data_…      │
 │               │  HTML  │                  │  JSON  │              │
 │ chat          │question│ chat             │        │  session     │
 │ fw-chat.js    │ ─────► │ fw-chat.inc      │        │  permissions │
 │               │ ◄───── │                  │        │              │
 │ dialogs       │progress└──┬───────────▲───┘        │  database    │
 │ fw-agent.js   │           │ question  │ show_…     │              │
 └───────▲───────┘           ▼ progress  │            │              │
         ║            ┌───────────┐  ┌───┴──────┐     │              │
         ║            │ Stanban   │─►│   MCP    │────►│              │
         ║            │ (agent)   │◄─│  server  │data_│              │
         ║            └─────┬─────┘  └────┬─────┘     │              │
         ║                  ▼             ║           └──────────────┘
         ║                model           ║
         ║   ┌────────────────────┐       ║
         ╚═══│ nginx + nchan      │◄══════╝
             │ push, separate     │  signed screens and dialogs
             │ configuration      │
             └────────────────────┘
```

The main axis is the same as without AI: **browser, BFF, data API.** The
data API is the foundation, it verifies the session and permissions and
knows nothing about the agent. The agent and the MCP server are an
add-on: whoever does not want them does not have them, and the
application runs on.

| module | files | where it runs | whose |
|---|---|---|---|
| screens | `fw.js` | browser | library |
| agent dialogs | `fw-agent.js` | browser | library |
| chat | `fw-chat.js` + the project's HTML and CSS | browser | library + project |
| BFF | `fw.inc`, `io.inc`, the project's endpoints | PHP | library + project |
| chat in the BFF | `fw-chat.inc` | PHP, in the BFF | library |
| MCP server | `mcp/fw-mcp.inc` + `setup.inc` | PHP, next to the BFF | library + project |
| data API | project | PHP | project |
| agent | Stanban, `stanban-agent.php` | daemon, systemd | own repository |
| model | anything with the OpenAI API | elsewhere | — |
| push | nginx + nchan | web server | separate configuration ([11](11-deployment.md)) |

## Who talks to whom

| from → to | with | what it carries |
|---|---|---|
| browser → BFF | POST, NDJSON answer | clicks, questions; back commands and chat progress |
| BFF → data API | POST, JSON | as without AI |
| BFF → Stanban | HTTP, `/v1/chats` | the question, the session; back progress (SSE) |
| Stanban → model | OpenAI API | the conversation and tool descriptions |
| Stanban → MCP server | MCP over HTTP | tool calls, with the user's session |
| MCP server → data API | like the BFF | `data_…` tools |
| MCP server → BFF | like the browser | `show_…` tools |
| MCP server → nchan → browser | push, **signed** | screens and dialogs for the user |
| MCP server → Stanban | `/v1/wake` | wake-up after a decision in a dialog |

Two things the whole rests on:

* **The agent calls with the user's session.** It may do exactly what
  the person asking may. The session and the tab id go in headers outside
  the model, the model does not see them.
* **Two tool sets:** `data_…` (gets JSON, searches for itself, changes
  data) and `show_…` (shows the user a BFF screen; gets only "sent").

## The path of one question

```
  browser          BFF          agent         MCP server       data API
     │             │             │                │               │
 1   │─ question ─>│             │                │               │
     │             │─ + session >│                │               │
 2   │             │             │─── data_… ────>│               │
     │             │             │                │─── session ──>│
     │             │             │<───────────────│──── JSON ─────│
 3   │             │             │─── show_… ────>│               │
     │             │<────────────│───── ids ──────│               │
     │             │── commands ─│───────────────>│               │
 4   │<════════════│═════════════│════ push ══════│               │
 5   │──── OK ────>│             │                │               │
     │             │─────────────│── decision ───>│               │
 6   │             │             │<─── wake-up ───│               │
 7   │             │<── answer ──│                │               │
     │<─ progress ─│             │                │               │
```

1. The chat sends the question to the BFF. It verifies the session and
   permissions and passes it to the agent along with the session and the
   tab id (`caller`). Progress flows back the same way.
2. The agent searches, even several times. The MCP server passes **the
   user's session** to the data API, so the agent may do exactly what the
   person asking may.
3. The agent wants to show something. The MCP server calls a BFF screen
   like the browser.
4. It signs the commands and sends them by push. Only the tab whose
   `caller` is in the message reacts.
5. The user decides in a dialog. When they have just asked in the chat,
   drawing happens without asking; **a data change is always
   confirmed**.
6. Meanwhile the agent sleeps. The decision wakes it up.
7. The agent answers and the chat prints the answer.

### When the agent changes data

The path is the same, only instead of a screen **an action** goes to the
browser:

1. The agent calls `data_rental_return`. The MCP server **does not
   perform it**: it stores it along with its parameters.
2. If the endpoint supports it, it tries it as a dry run
   (`__check_only`). Whatever would not pass, it returns to the agent
   right away and does not bother the user.
3. It sends a red dialog. Meanwhile the agent gets "waiting".
4. The user gives OK and the action **is performed at that moment** — what
   the server stored, not what came from the browser.
5. The result or the error is stored, the agent learns it from
   `waggle_wait_for_batch_status`.

### `caller` goes all the way round

The tab creates it and it returns to it. Nowhere along the way may it be
lost or invented:

| where | how |
|---|---|
| browser → chat | the `waggle_caller` parameter |
| agent → MCP server | the `X-Waggle-Caller` header |
| MCP server → browser | the `caller` field in every message |

**The model does not see it** and cannot change it; like the session, it
goes outside it.

## Sleeping and waking

The user may click in the dialog in a second, or in an hour. The agent
does not wait for it: it stores the work in progress and ends, nothing
hangs. The click in the browser goes to the BFF, the BFF performs the
action and the MCP server calls Stanban on `/v1/wake`. The agent
continues and the chat reconnects to the progress by itself. In detail
[17](17-mcp.md).

## Redirecting to the browser

The MCP server does all of it:

1. It calls the BFF endpoint **just like the browser** — with the user's
   session and the screen parameters. It only adds `__agentic=1`.
2. It gets the commands in an ordinary answer.
3. It removes what the agent may not send, adds `caller`, the message
   number and the block, signs it and sends it to nchan.

| item | from | the model sees it | the BFF sees it |
|---|---|---|---|
| `ids` and other screen parameters | model | yes | **yes** |
| a sentence for the user, a block | model | yes | no, the MCP server removes them |
| session | header from the agent | no | **yes**, as from the browser |
| `caller` | header from the agent | no | no |
| `mcp_session` | made by the MCP server | yes | no |
| `seq`, signature | made by the MCP server | no | no |
| `__agentic=1` | added by the MCP server | no | **yes** |

**Parameters only the MCP server would be allowed to send do not
exist.** Anyone can send `__agentic`, because it allows nothing, it only
takes away. There is nothing to protect, and the project needs no new key
or verification because of the agent.

Why the BFF does not publish directly: it would need `caller`, signing
and proof that the MCP server is calling it — in every project again. And
the agent would not learn that the screen ended with an error.

### Push during a call from the agent

`fw_publish()` **sends nothing with `__agentic=1`** and returns `true`. A
long screen often reports progress by push, and that would jump into all
tabs before the user agrees to the display; after a rejection it would
stay hanging there.

So the endpoint **does not need to deal with it** and is not modified
because of the agent. The exception is a push that should go out anyway —
say a message to another user. It asks for that with the last parameter
`$from_agent`: `fw_publish($url, $token, $cmds, 2.0, $key, true)`, on PHP 8
also `fw_publish(…, from_agent: true)`.

## Security in five sentences

1. The agent may do only what the user may, because it calls with their
   session.
2. It does not change data without a click.
3. It does not overwrite the screen while the user is doing something
   else.
4. It does not extend the session; whoever walks away from the computer
   is logged out as always, and the agent ends with them.
5. Everything that goes to the browser is signed, and neither the agent
   nor the model knows the key.

One thing does not follow from it and is good to know: what the agent
reads, the model sees. If the model is in the cloud, readers' names go
there too.

What follows from it for writing endpoints is in [20](20-ai-endpoints.md).
