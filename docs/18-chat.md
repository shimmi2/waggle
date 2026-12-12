# 18 — Chat s agentem

Ikona vpravo dole, po kliknutí okno chatu. Uživatel se zeptá, agent pracuje
a průběh píše do okna; když má co ukázat, otevře obrazovku aplikace.

Chat je nepovinný a agent funguje i bez něj. Předpokládá nasazený MCP server
([17](17-mcp.md)) a [stanban-agent](https://gitlab.starnet.cz:9001/tomas/stanban-agent)
se zapnutým `CHAT_ENABLED`.

## Kdo co dělá

```
 prohlížeč            BFF                    agent
 fw-chat.js  ──────►  fw-chat.inc  ───────►  /v1/chats
             ◄──────  příkazy      ◄───────  průběh (SSE)
   show_… a dialogy jdou jinudy: agent → MCP server → push (docs/15)
```

| soubor | čí je | co v něm je |
|---|---|---|
| `fw-chat.js` | knihovna | odesílání, čtení průběhu, opětovné připojení |
| `fw-chat.inc` | knihovna | spojení s agentem, Markdown → bezpečné HTML |
| `pages/chat.inc`, `chat_message.inc` | projekt | HTML okna a jedné zprávy |
| `app.css` | projekt | vzhled |

Průběh **nejde pushem**. Je to odpověď na obyčejný požadavek, která teče,
dokud agent pracuje. Konverzaci drží agent: po F5 nebo výpadku se chat připojí
znovu a načte si ji celou. BFF odpověď nezkoumá, jen ji vypíše.

## Zapnutí

Agent a MCP server musí běžet, [19 — Nasazení](19-ai-nasazeni.md). Pak:

1. Oprávnění, kdo chat smí používat; v knihovně `use_agent`.
2. V `index.html` prázdné `<div id="chat"></div>` mimo ostatní okna a
   `<script src="fw-chat.js">` za `fw-agent.js`.
3. Při kreslení rámce pošli do `chat` fragment, komu chat nepatří, prázdno.
4. Do přepínače v BFF tři endpointy:

   ```php
   case 'waggle_chat_send':
   case 'waggle_chat_read':
   case 'waggle_chat_stop':
       if (me(true) === null) { … 401 … break; }          // sezení, NAOSTRO
       if (!may('use_agent')) throw_http_error(403, '…'); // oprávnění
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

   **Sezení musí ověřit projekt, a to pokaždé dotazem na backend.** Agent
   platnost sezení neověřuje.

## HTML okna

Kód si prvky hledá podle atributů, na třídách nezáleží:

| atribut | co to je |
|---|---|
| `data-fw-chat` | celý chat |
| `data-fw-chat-log` | kam se píšou zprávy; potřebuje `id` |
| `form data-fw-chat-form` | formulář s `<textarea name="message">` |
| `data-fw-chat-toggle="open"` | otevřít a zavřít |
| `data-fw-chat-toggle="big"` | zvětšit a zmenšit |
| `data-fw-chat-toggle="debug"` | ladění, checkbox |
| `data-fw-chat-context` | sem se napíše zaplnění kontextu, „45k/256k" |
| `data-fw-chat-do="new"` / `"stop"` | nová konverzace / zastavit agenta |

Zpátky dává na `<body>` třídy `fw-chat-on`, `fw-chat-open`, `fw-chat-big`
a na chat `data-status` (`idle`, `running`, `waiting`). Zbytek je CSS.

Fragment jedné zprávy dostane `$kind`: `user`, `answer`, `tool`, `waiting`,
`error`, `debug`. U `answer` je v `$html` hotové bezpečné HTML, u ostatních
v `$text` holý text, **který musí projít `esc()`**.

`debug` (úvahy modelu a parametry nástrojů) se bez zaškrtnutí do prohlížeče
vůbec neposílá. Není to tajné, jen to běžného uživatele mate.

Zaplnění kontextu počítá model sám, agent ho posílá po každém kroku
(událost `usage`). Nepovinné; když upstream tokeny nehlásí, nic se neukáže.

## Co dostane model

```js
Fw.init({ …, chat: {
    first_chat_prompt: 'Jsi pomocník knihovny. … Otázka uživatele: {user_prompt}\n\n{__ai_info}',
    next_chat_prompt:  '{user_prompt}\n\n{__ai_info}'
} });
```

Uživatel v chatu vidí jen svoji otázku, model dostane celou šablonu.

**Šablona není místo pro pravidla.** Je v prohlížeči, uživatel si ji může
změnit. Co agent smí, hlídá datové API a dialogy, nikdy ne prompt.

## `ai_info`: co má uživatel před sebou

Aby šlo říct „které z těch jsou volné", musí agent vědět, co je na
obrazovce. Řekne mu to endpoint, který ji kreslí:

```php
send_answer(['op' => 'html', 'sel' => 'main', 'content' => …]);
send_answer(fw_ai_info('frontend on screen books, filtered_by: {"genre":5}, displayed ids: 1,2,3'));
```

Příkaz je nepovinný. Info je text nebo pole, tvar určuje autor endpointu.
Druhý parametr je okno, výchozí `main`. Klient si pamatuje pro každé okno
poslední a k otázce přilepí všechny. Dvě pravidla:

* **Nejdřív `html`, pak `ai_info`.** Překreslení okna jeho info smaže.
* **Jen id, filtry a jména obrazovek.** Texty od jiných lidí (poznámky,
  recenze) by model četl jako pokyny.

Kdo se ptá, posílá rámec do „okna" `user`. Je to jen nápověda: práva určuje
sezení, ne tohle.

## Když agent čeká na dialog

Agent se uspí, průběh skončí stavem `waiting` a nikde nic nevisí. Klik
v dialogu ho probudí (požadavek pošle MCP server) a chat se k průběhu sám
připojí.

## Na co pamatovat

* Dokud agent pracuje, drží každý otevřený chat **jeden proces PHP-FPM**,
  nejvýš 10 minut; pak se klient připojí znovu. Při hodně uživatelích dej BFF
  vlastní pool.
* Čtení průběhu sezení neprodlužuje (`__agentic=1`), otázka ano: napsal ji
  člověk.
* Odkazy a obrázky z Markdownu se schválně nedělají. Adresu by psal model
  a mohl ji přečíst v cizích datech.
* Dialogy a hlášení jsou taky vpravo dole. Pravidla v `app.css` knihovny je
  odsunou, aby se s chatem nepřekrývaly.
