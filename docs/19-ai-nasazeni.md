# 19 — AI: nasazení a konfigurace

Zapíná se po vrstvách a **každá jde ověřit samostatně**. Když něco nejde,
vrať se o krok zpátky, ne dopředu.

| krok | co | bez něj |
|---|---|---|
| 1 | push s podpisem | agent nic neukáže |
| 2 | popisy endpointů | agent nemá nástroje |
| 3 | MCP server | agent nemá jak volat aplikaci |
| 4 | Stanban | není kdo by pracoval |
| 5 | chat | uživatel se nemá jak zeptat |

## Předpoklady

* HTTPS. Bez něj prohlížeč neověří podpis (`crypto.subtle`).
* nginx s modulem **nchan**: zvláštní konfigurace webserveru,
  [11 — Nasazení](11-nasazeni.md). Na běžném hostingu nebude.
* BFF s rozšířením PHP `curl`: chat jím mluví s agentem.
* Stanban: PHP 7.4+ s `pcntl`, `posix`, `curl`, běží jako démon. Sdílený
  hosting tedy ne.
* Model s OpenAI API, který umí volat nástroje. Vyzkoušené: Qwen 3.8 27B,
  gpt-oss-120b.
* BFF, MCP server a Stanban na **jednom stroji**. BFF a MCP server sdílejí
  adresář s rozhovory a agent poslouchá jen na 127.0.0.1.

## 1. Push s podpisem

V konfiguraci BFF `NCHAN_PUB`, `NCHAN_SUB` a `PUSH_SECRET`
(`php -r 'echo bin2hex(random_bytes(32));'`). Kanál a podpisový klíč
počítá `inc/push.inc`, ze sezení.

**Ověření:** obrazovka s průběhem (v knihovně statistika) ukazuje procenta;
v konzoli prohlížeče s `debug: true` je `push "main" connected`.

## 2. Popisy endpointů

Komentáře `@waggle … @mcp` nad endpointy, které má agent vidět
([20](20-ai-endpointy.md)), a pak:

```
php tools/waggle-describe.php --out=PROJEKT/mcp data:PROJEKT/api show:PROJEKT/bff
```

**Ověření:** skončí bez chyby a v `mcp/mcp-tools.json` jsou nástroje. Spouštěj
po každé změně endpointu; `--check` v CI ohlásí zastaralé výstupy.

## 3. MCP server

1. Zkopíruj `examples/library/mcp/` do projektu. `fw-mcp.inc` je knihovna
   (needituj), `setup.inc` a `index.php` přizpůsob.
2. V konfiguraci BFF `MCP_BFF_URL` (adresa BFF, jak ji volá MCP server)
   a `MCP_DIR` (**mimo docroot**, zapisuje webserver).
3. Do přepínače BFF endpointy pro dialogy:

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

4. Na klientovi `fw-agent.js` za `fw.js`.
5. Do cronu `mcp_cleanup(MCP_DIR)`; knihovna ho má v `cronjobs/cleaner.php`.
6. Datové API: endpoint, který ověří sezení a na neplatné odpoví 401
   (`session_check`), a při `__agentic=1` sezení neprodlužovat.

**Ověření:** JSON-RPC `initialize` na `…/mcp/` bez hlavičky `X-App-Session`
vrátí 401. Se sezením přihlášeného uživatele `initialize` a `tools/list`
vrátí nástroje.

**Pozor na PHP-FPM.** Jedno zobrazení zaměstná tři procesy naráz (MCP
server, BFF, datové API). Pool s pěti procesy nestačí.

## 4. Stanban

```
git clone https://gitlab.starnet.cz:9001/tomas/stanban-agent.git /usr/src/stanban-agent
cd /usr/src/stanban-agent && php tests/run.php        # musí skončit FAIL 0
useradd --system --home-dir /var/lib/stanban-agent --shell /usr/sbin/nologin stanban-agent
install -d /opt/stanban-agent
install -m 644 stanban-agent.php stanban-agent.{chat,chatlog,files,mcp,skills,tools}.inc /opt/stanban-agent/
cp stanban-agent.config.example.inc /opt/stanban-agent/stanban-agent.config.inc   # jen poprvé
```


V konfiguraci vyplň model, `SERVER_BEARER` (vymyšlený, dlouhý), `MCP_ENABLED`,
`CHAT_ENABLED` a MCP server projektu:

```php
$mcp_servers = array(
    'aplikace' => array(
        'url'     => 'https://priklad.cz/mcp/',
        'forward' => array('x-app-session', 'x-waggle-caller'),
        'park'    => 'waggle_wait_for_batch_status',
    ),
);
```

Pak `chown stanban-agent /opt/stanban-agent/stanban-agent.config.inc` a
`chmod 400`. A služba, `/etc/systemd/system/stanban-agent.service`:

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
# docroot agent nepotřebuje
InaccessiblePaths=/var/www

[Install]
WantedBy=multi-user.target
```

```
systemctl daemon-reload && systemctl enable --now stanban-agent
journalctl -u stanban-agent -n 5     # "naslouchani na 127.0.0.1:8010, model …"
```

**Ověření:** `curl -H 'Authorization: Bearer KLÍČ' -H 'X-App-Session: x'
http://127.0.0.1:8010/v1/chats` vrátí `{"chats":[]}`.

Aktualizace: znovu `install` souborů a `systemctl restart stanban-agent`.
Restart utne rozpracované odpovědi; počkej, až agent nic nedělá.

## 5. Chat

1. V konfiguraci BFF `AGENT_URL` (`http://127.0.0.1:8010`) a `AGENT_KEY`
   (`SERVER_BEARER`). Tímtéž se MCP server ohlásí agentovi při probuzení.
2. **Oprávnění na chat** v aplikaci, v knihovně `use_agent`. Každá otázka
   stojí práci modelu; demo konto ho mít nemá.
3. Do BFF endpointy chatu, do `index.html` okno a `fw-chat.js`, do
   `config.js` šablony promptu. Všechno je v [18 — Chat](18-chat.md).
4. Texty chatu a dialogů jsou anglicky. Jiný jazyk: `fw-texts.js` hned za
   `fw.js`, `fw-texts.inc` za `fw.inc` a jazyk v `<html lang>`
   ([05](05-klient.md#jazyk), [06](06-server.md#jazyk)).

**Ověření:** přihlášený s oprávněním vidí ikonu vpravo dole a na „kolik máme
knih?" dostane odpověď. S checkboxem *debug* je vidět, které nástroje agent
volal.

## Všechny volby

### Konfigurace BFF (`bff/config.inc`)

| volba | k čemu | prázdné znamená |
|---|---|---|
| `NCHAN_PUB` | kam BFF a MCP server publikují, obvykle `http://127.0.0.1:…` | bez pushe, agent nefunguje |
| `NCHAN_SUB` | odkud prohlížeč odebírá | bez pushe |
| `PUSH_SECRET` | tajemství pro podpis pushe | nepodepsaný push, agent nefunguje |
| `MCP_BFF_URL` | adresa BFF pro MCP server | agent vypnutý |
| `MCP_DIR` | rozdělané rozhovory, mimo docroot | — |
| `AGENT_URL` | Stanban, jen 127.0.0.1 | chat není, agent se neumí uspat |
| `AGENT_KEY` | `SERVER_BEARER` Stanbanu | — |
| `AGENT_MOCK` | zkušební obrazovka agenta, jen vývoj | vypnutá |

### MCP server (`mcp/setup.inc`)

| klíč | co |
|---|---|
| `name` | jméno serveru pro agenta |
| `dir`, `tools` | `MCP_DIR` a vygenerovaný `mcp-tools.json` |
| `data`, `show` | adresy datového API a BFF a jméno parametru s funkcí |
| `session_check` | endpoint datového API, který ověří sezení |
| `pub`, `channel`, `key` | kam a čím podepsané publikovat (z `inc/push.inc`) |
| `wait` | nejdelší čekání agenta, který se neumí uspat (s) |
| `agent`, `agent_headers` | kde a jak budit Stanban |

### Prohlížeč (`Fw.init`)

| volba | co |
|---|---|
| `agent.approveMin` | jak dlouho po OK smí agent kreslit bez ptaní (min, výchozí 10) |
| `agent.denyMin` | jak dlouho po zamítnutí se jeho kreslení zahazuje (min, výchozí 10) |
| `chat.first_chat_prompt` | co dostane model k první otázce; `{user_prompt}`, `{__ai_info}` |
| `chat.next_chat_prompt` | totéž k dalším |

### Stanban (`stanban-agent.config.inc`)

Úplný popis je ve vzoru konfigurace; tohle jsou volby, na kterých záleží:

| volba | co |
|---|---|
| `MODEL_URL`, `MODEL_STRING`, `MODEL_BEARER` | model |
| `MODEL_CONTEXT` | velikost kontextu modelu; ukazuje se v chatu |
| `LISTEN_ADDR`, `LISTEN_PORT` | nech `127.0.0.1` |
| `SERVER_BEARER` | klíč, kterým se mu BFF a MCP server prokazují |
| `MCP_ENABLED`, `$mcp_servers` | MCP server aplikace |
| `CHAT_ENABLED`, `CHAT_DIR`, `CHAT_KEEP` | konverzace; adresář mimo docroot, mazání po klidu (s) |
| `SYSTEM_PROMPT` | krátký; co agent umí, ať je v popisech nástrojů |
| `MAX_TOOL_ITERATIONS` | strop volání nástrojů na jednu otázku |
| `CHAT_LOG_FOLDER` | přepisy konverzací k ladění; **jsou v nich data uživatelů** |
| `LOG_LEVEL` | `debug` loguje i těla volání |

## Bezpečnost nasazení

* `SERVER_BEARER`, `AGENT_KEY`, `PUSH_SECRET`, `MODEL_BEARER` nikdy do gitu
  ani do prohlížeče. Konfigurace s nimi mají práva 400 nebo 640.
* Stanban jen na 127.0.0.1. Kdo zná klíč, ovládá všechny jeho nástroje.
* `MCP_DIR`, `CHAT_DIR` a pracovní adresář agenta mimo docroot.
* Co agent přečte, vidí model. Běží-li model u cizí firmy, jdou tam i data
  z aplikace.

## Když to nejde

| co se děje | kde hledat |
|---|---|
| ikona chatu chybí | oprávnění; prázdné `AGENT_URL` nebo `MCP_BFF_URL`; uživatelova oprávnění jsou minutu v cache BFF |
| „Agent teď není dostupný" | `systemctl status stanban-agent`, port, `AGENT_KEY` |
| „Agent se nedostal k nástrojům aplikace" | adresa MCP serveru v `$mcp_servers`; `journalctl -u stanban-agent` |
| „Model neodpověděl" | `MODEL_*`; `journalctl`; 401 = klíč modelu |
| agent odpoví, obrazovka se neukáže | push: konzole prohlížeče, `PUSH_SECRET`, jiná záložka; [17](17-mcp.md) |
| po kliknutí v dialogu agent nepokračuje | `AGENT_URL`, `AGENT_KEY`; MCP server budí na `AGENT_URL/v1/wake` |
| agent stahuje celé tabulky | endpointu chybí filtr, [20](20-ai-endpointy.md) |
| chat se po pár minutách odpojuje | FPM `request_terminate_timeout` kratší než 600 s; klient se ale připojí sám |
| 500 a v logu „cannot create" | do `MCP_DIR` nejde zapisovat |
