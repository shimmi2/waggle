# 19 — AI: deployment and configuration

It is turned on layer by layer and **each can be verified separately**.
When something does not work, go one step back, not forward.

| step | what | without it |
|---|---|---|
| 1 | signed push | the agent shows nothing |
| 2 | endpoint descriptions | the agent has no tools |
| 3 | MCP server | the agent has no way to call the application |
| 4 | Stanban | there is nobody to do the work |
| 5 | chat | the user has no way to ask |

## Prerequisites

* HTTPS. Without it the browser does not verify the signature
  (`crypto.subtle`).
* nginx with the **nchan** module: a separate web server configuration,
  [11 — Deployment](11-deployment.md). It will not be on ordinary hosting.
* The BFF with the PHP `curl` extension: the chat talks to the agent with it.
* Stanban: PHP 7.4+ with `pcntl`, `posix`, `curl`, runs as a daemon. So
  not shared hosting.
* A model with the OpenAI API that can call tools. Tried: Qwen 3.8 27B,
  gpt-oss-120b.
* The BFF, the MCP server and Stanban on **one machine**. The BFF and the
  MCP server share the conversation directory and the agent listens only
  on 127.0.0.1.

## 1. Signed push

In the BFF configuration `NCHAN_PUB`, `NCHAN_SUB` and `PUSH_SECRET`
(`php -r 'echo bin2hex(random_bytes(32));'`). `inc/push.inc` computes the
channel and the signing key from the session.

**Verification:** a screen with progress (in the library, statistics)
shows percentages; the browser console with `debug: true` shows
`push "main" connected`.

## 2. Endpoint descriptions

`@waggle … @mcp` comments above the endpoints the agent should see
([20](20-ai-endpoints.md)), and then:

```
php tools/waggle-describe.php --out=PROJECT/mcp data:PROJECT/api show:PROJECT/bff
```

**Verification:** it ends without an error and `mcp/mcp-tools.json`
contains tools. Run it after every endpoint change; `--check` in CI
reports outdated outputs.

## 3. MCP server

1. Copy `examples/library/mcp/` into the project. `fw-mcp.inc` is the
   library (do not edit), adapt `setup.inc` and `index.php`.
2. In the BFF configuration `MCP_BFF_URL` (the BFF address as the MCP
   server calls it) and `MCP_DIR` (**outside the docroot**, the web server
   writes there).
3. Into the BFF switch, the endpoints for the dialogs:

   ```php
   case 'waggle_agent_batch_ok':
   case 'waggle_agent_batch_deny':
   case 'waggle_agent_session':
   case 'waggle_agent_attach':
       require __DIR__ . '/../mcp/fw-mcp.inc';
       require __DIR__ . '/../mcp/setup.inc';
       mcp_bff(mcp_setup(), $function);
       break;
   ```

4. On the client, `fw-agent.js` after `fw.js`.
5. Into cron `mcp_cleanup(MCP_DIR)`; the library has it in
   `cronjobs/cleaner.php`.
6. The data API: an endpoint that verifies the session and answers 401
   when it is invalid (`session_check`), and with `__agentic=1` does not
   extend the session.

**Verification:** JSON-RPC `initialize` on `…/mcp/` without the
`X-App-Session` header returns 401. With a logged-in user's session,
`initialize` and `tools/list` return the tools.

**Beware of PHP-FPM.** One display occupies three processes at once (MCP
server, BFF, data API). A pool with five processes is not enough.

## 4. Stanban

```
git clone https://gitlab.starnet.cz:9001/tomas/stanban-agent.git /usr/src/stanban-agent
cd /usr/src/stanban-agent && php tests/run.php        # must end with FAIL 0
useradd --system --home-dir /var/lib/stanban-agent --shell /usr/sbin/nologin stanban-agent
install -d /opt/stanban-agent
install -m 644 stanban-agent.php stanban-agent.{chat,chatlog,files,mcp,skills,tools}.inc /opt/stanban-agent/
cp stanban-agent.config.example.inc /opt/stanban-agent/stanban-agent.config.inc   # first time only
```


In the configuration fill in the model, `SERVER_BEARER` (made up, long),
`MCP_ENABLED`, `CHAT_ENABLED` and the project's MCP server:

```php
$mcp_servers = array(
    'application' => array(
        'url'     => 'https://example.com/mcp/',
        'forward' => array('x-app-session', 'x-waggle-caller'),
        'park'    => 'waggle_wait_for_batch_status',
    ),
);
```

Then `chown stanban-agent /opt/stanban-agent/stanban-agent.config.inc`
and `chmod 400`. And the service,
`/etc/systemd/system/stanban-agent.service`:

```ini
[Unit]
Description=stanban-agent
After=network-online.target
Wants=network-online.target

[Service]
User=stanban-agent
Group=stanban-agent
ExecStart=/usr/bin/php /opt/stanban-agent/stanban-agent.php
Restart=on-failure
RestartSec=5
StateDirectory=stanban-agent
StateDirectoryMode=0700
UMask=0077
NoNewPrivileges=yes
ProtectSystem=strict
ProtectHome=yes
PrivateTmp=yes
PrivateDevices=yes
# the agent does not need the docroot
InaccessiblePaths=/var/www

[Install]
WantedBy=multi-user.target
```

```
systemctl daemon-reload && systemctl enable --now stanban-agent
journalctl -u stanban-agent -n 5     # listening on 127.0.0.1:8010, model …
```

**Verification:** `curl -H 'Authorization: Bearer KEY' -H 'X-App-Session: x'
http://127.0.0.1:8010/v1/chats` returns `{"chats":[]}`.

Updating: `install` the files again and `systemctl restart stanban-agent`.
A restart cuts off answers in progress; wait until the agent is idle.

## 5. Chat

1. In the BFF configuration `AGENT_URL` (`http://127.0.0.1:8010`) and
   `AGENT_KEY` (`SERVER_BEARER`). The MCP server uses the same to
   identify itself to the agent on wake-up.
2. **A chat permission** in the application, in the library `use_agent`.
   Every question costs model work; a demo account should not have it.
3. Chat endpoints into the BFF, the window and `fw-chat.js` into
   `index.html`, prompt templates into `config.js`. All of it is in
   [18 — Chat](18-chat.md).
4. The chat and dialog texts are in English. Another language:
   `fw-texts.js` right after `fw.js`, `fw-texts.inc` after `fw.inc` and the
   language in `<html lang>`
   ([05](05-client.md#language), [06](06-server.md#language)).

**Verification:** a logged-in user with the permission sees the icon at
the bottom right and gets an answer to "how many books do we have?". With
the *debug* checkbox you can see which tools the agent called.

## All options

### BFF configuration (`bff/config.inc`)

| option | for what | empty means |
|---|---|---|
| `NCHAN_PUB` | where the BFF and the MCP server publish, usually `http://127.0.0.1:…` | no push, the agent does not work |
| `NCHAN_SUB` | where the browser subscribes | no push |
| `PUSH_SECRET` | the secret for signing push | unsigned push, the agent does not work |
| `MCP_BFF_URL` | the BFF address for the MCP server | agent off |
| `MCP_DIR` | conversations in progress, outside the docroot | — |
| `AGENT_URL` | Stanban, 127.0.0.1 only | no chat, the agent cannot sleep |
| `AGENT_KEY` | Stanban's `SERVER_BEARER` | — |
| `AGENT_MOCK` | the agent test screen, development only | off |

### MCP server (`mcp/setup.inc`)

| key | what |
|---|---|
| `name` | the server name for the agent |
| `dir`, `tools` | `MCP_DIR` and the generated `mcp-tools.json` |
| `data`, `show` | the addresses of the data API and the BFF and the name of the function parameter |
| `session_check` | the data API endpoint that verifies the session |
| `pub`, `channel`, `key` | where and with what to publish signed (from `inc/push.inc`) |
| `wait` | the longest wait of an agent that cannot sleep (s) |
| `agent`, `agent_headers` | where and how to wake Stanban |

### Browser (`Fw.init`)

| option | what |
|---|---|
| `agent.approveMin` | how long after OK the agent may draw without asking (min, default 10) |
| `agent.denyMin` | how long after a rejection its drawing is discarded (min, default 10) |
| `chat.first_chat_prompt` | what the model gets with the first question; `{user_prompt}`, `{__ai_info}` |
| `chat.next_chat_prompt` | the same for the following ones |

### Stanban (`stanban-agent.config.inc`)

The full description is in the configuration template; these are the
options that matter:

| option | what |
|---|---|
| `MODEL_URL`, `MODEL_STRING`, `MODEL_BEARER` | the model |
| `MODEL_CONTEXT` | the model's context size; shown in the chat |
| `LISTEN_ADDR`, `LISTEN_PORT` | leave `127.0.0.1` |
| `SERVER_BEARER` | the key the BFF and the MCP server prove themselves with |
| `MCP_ENABLED`, `$mcp_servers` | the application's MCP server |
| `CHAT_ENABLED`, `CHAT_DIR`, `CHAT_KEEP` | conversations; a directory outside the docroot, deletion after idle time (s) |
| `SYSTEM_PROMPT` | short; what the agent can do belongs in the tool descriptions |
| `MAX_TOOL_ITERATIONS` | a cap on tool calls per question |
| `CHAT_LOG_FOLDER` | conversation transcripts for debugging; **they contain user data** |
| `LOG_LEVEL` | `debug` logs call bodies too |

## Deployment security

* `SERVER_BEARER`, `AGENT_KEY`, `PUSH_SECRET`, `MODEL_BEARER` never into
  git or the browser. Configurations with them have mode 400 or 640.
* Stanban only on 127.0.0.1. Whoever knows the key controls all its
  tools.
* `MCP_DIR`, `CHAT_DIR` and the agent's working directory outside the
  docroot.
* What the agent reads, the model sees. If the model runs at a third
  party, the application's data goes there too.

## When it does not work

| what happens | where to look |
|---|---|
| the chat icon is missing | the permission; empty `AGENT_URL` or `MCP_BFF_URL`; the user's permissions are cached in the BFF for a minute |
| "The agent is not available right now" | `systemctl status stanban-agent`, the port, `AGENT_KEY` |
| "The agent could not reach the application tools" | the MCP server address in `$mcp_servers`; `journalctl -u stanban-agent` |
| "The model did not respond" | `MODEL_*`; `journalctl`; 401 = the model key |
| the agent answers, the screen does not show | push: the browser console, `PUSH_SECRET`, another tab; [17](17-mcp.md) |
| after clicking in a dialog the agent does not continue | `AGENT_URL`, `AGENT_KEY`; the MCP server wakes on `AGENT_URL/v1/wake` |
| the agent downloads whole tables | the endpoint lacks a filter, [20](20-ai-endpoints.md) |
| the chat disconnects after a few minutes | FPM `request_terminate_timeout` shorter than 600 s; the client reconnects by itself, though |
| 500 and "cannot create" in the log | `MCP_DIR` is not writable |
