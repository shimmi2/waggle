# 18 — Chat with the agent

An icon at the bottom right, a chat window after clicking. The user asks,
the agent works and writes its progress into the window; when it has
something to show, it opens an application screen.

The chat is optional and the agent works without it too. It assumes a
deployed MCP server ([17](17-mcp.md)) and
[stanban-agent](https://gitlab.starnet.cz:9001/tomas/stanban-agent) with
`CHAT_ENABLED` turned on.

## Who does what

```
 browser              BFF                    agent
 fw-chat.js  ──────►  fw-chat.inc  ───────►  /v1/chats
             ◄──────  commands     ◄───────  progress (SSE)
   show_… and dialogs go another way: agent → MCP server → push (docs/15)
```

| file | whose | what is in it |
|---|---|---|
| `fw-chat.js` | library | sending, reading progress, reconnecting |
| `fw-chat.inc` | library | the connection to the agent, Markdown → safe HTML |
| `pages/chat.inc`, `chat_message.inc` | project | the HTML of the window and of one message |
| `app.css` | project | the look |

Progress **does not go by push**. It is the answer to an ordinary request
that flows as long as the agent works. The agent holds the conversation:
after F5 or an outage the chat reconnects and loads all of it. The BFF
does not examine the answer, it only prints it.

## Turning it on

The agent and the MCP server must be running,
[19 — Deployment](19-ai-deployment.md). Then:

1. A permission for who may use the chat; in the library `use_agent`.
2. In `index.html` an empty `<div id="chat"></div>` outside the other
   windows and `<script src="fw-chat.js">` after `fw-agent.js`.
3. When drawing the frame, send the fragment into `chat`; to whoever the
   chat does not belong, send emptiness.
4. Three endpoints into the switch in the BFF:

   ```php
   case 'waggle_chat_send':
   case 'waggle_chat_read':
   case 'waggle_chat_stop':
       if (me(true) === null) { … 401 … break; }          // session, FOR REAL
       if (!may('use_agent')) throw_http_error(403, '…'); // permission
       require __DIR__ . '/fw-chat.inc';
       require __DIR__ . '/../mcp/fw-mcp.inc';
       require __DIR__ . '/../mcp/setup.inc';
       chat_bff([
           'url'     => AGENT_URL,
           'key'     => AGENT_KEY,
           'session' => $SESSION,
           'caller'  => in_str('waggle_caller', 64),
           'sel'     => '#chat_log',
           'frag'    => fn($kind, $v) => frag('chat_message', ['kind' => $kind] + $v),
           'mcp'     => mcp_setup(),
       ], $function);
       break;
   ```

   **The project must verify the session, every time with a query to the
   backend.** The agent does not verify session validity.

## The window's HTML

The code finds elements by attributes, classes do not matter:

| attribute | what it is |
|---|---|
| `data-fw-chat` | the whole chat |
| `data-fw-chat-log` | where messages are written; needs an `id` |
| `form data-fw-chat-form` | the form with `<textarea name="message">` |
| `data-fw-chat-toggle="open"` | open and close |
| `data-fw-chat-toggle="big"` | enlarge and shrink |
| `data-fw-chat-toggle="debug"` | debugging, a checkbox |
| `data-fw-chat-context` | the context fill is written here, "45k/256k" |
| `data-fw-chat-do="new"` / `"stop"` | new conversation / stop the agent |

Back it puts the classes `fw-chat-on`, `fw-chat-open`, `fw-chat-big` on
`<body>` and `data-status` (`idle`, `running`, `waiting`) on the chat.
The rest is CSS.

The fragment of one message gets `$kind`: `user`, `answer`, `tool`,
`waiting`, `error`, `debug`. For `answer` `$html` holds finished safe
HTML, for the others `$text` holds plain text, **which must go through
`esc()`**.

`debug` (the model's reasoning and tool parameters) is not sent to the
browser at all without the checkbox. It is not secret, it just confuses
an ordinary user.

The model itself counts the context fill, the agent sends it after every
step (the `usage` event). Optional; when the upstream does not report
tokens, nothing shows.

## What the model gets

```js
Fw.init({ …, chat: {
    first_chat_prompt: 'You are the library assistant. … User question: {user_prompt}\n\n{__ai_info}',
    next_chat_prompt:  '{user_prompt}\n\n{__ai_info}'
} });
```

The user sees only their question in the chat, the model gets the whole
template.

**The template is not the place for rules.** It is in the browser, the
user can change it. What the agent may do is guarded by the data API and
the dialogs, never by the prompt.

## `ai_info`: what the user has in front of them

For "which of those are available" to work, the agent must know what is
on the screen. The endpoint that draws it tells it:

```php
send_answer(['op' => 'html', 'sel' => 'main', 'content' => …]);
send_answer(fw_ai_info('frontend on screen books, filtered_by: {"genre":5}, displayed ids: 1,2,3'));
```

The command is optional. The info is text or an array, the endpoint's
author decides the shape. The second parameter is the window, `main` by
default. The client remembers the last one for each window and attaches
all of them to the question. Two rules:

* **First `html`, then `ai_info`.** Redrawing a window deletes its info.
* **Only ids, filters and screen names.** Texts from other people (notes,
  reviews) the model would read as instructions.

Whoever asks sends the frame into the "window" `user`. It is only a hint:
the session determines permissions, not this.

## When the agent waits for a dialog

The agent goes to sleep, progress ends with the state `waiting` and
nothing hangs anywhere. A click in the dialog wakes it up (the MCP server
sends the request) and the chat reconnects to the progress by itself.

## What to keep in mind

* While the agent works, every open chat holds **one PHP-FPM process**,
  at most 10 minutes; then the client reconnects. With many users give
  the BFF its own pool.
* Reading progress does not extend the session (`__agentic=1`), a
  question does: a person wrote it.
* Links and images from Markdown are deliberately not rendered. The model
  would write the address, and it could have read it in foreign data.
* Dialogs and messages are at the bottom right too. Rules in the
  library's `app.css` move them aside so they do not overlap the chat.
