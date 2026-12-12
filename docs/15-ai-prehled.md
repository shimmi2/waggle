# 15 — AI v aplikaci: přehled

Uživatel napíše do chatu „najdi dvacet nejpůjčovanějších space oper"
a výsledek se objeví **v obrazovce katalogu**, jako by si ho vyfiltroval
sám — se stejnými odkazy, tlačítky a stránkováním. Na „které z nich jsou
volné?" agent odpoví v chatu, protože ví, co má uživatel před sebou. A když
má něco změnit, třeba půjčit knihu, uživatel to potvrdí v dialogu.

Nekreslí to agent. Kreslí to **BFF**, stejným kódem jako vždycky. Agent
jen zavolá jeho endpoint a příkazy, které BFF vrátí, doputují do
prohlížeče pushem. Agent nevyrábí HTML a nikdy ho nevidí, takže kvůli němu
nevznikají druhé obrazovky a nic se nemusí udržovat dvakrát.

Nic z toho není povinné. Projekt bez agenta nenačte `fw-agent.js` ani
`fw-chat.js` a nemá MCP server; aplikace jede jako dřív.

Tahle kapitola je vstupní brána: co je z čeho složené a jak to spolu mluví.

| chci | kapitola |
|---|---|
| zapnout AI v projektu, nastavit, nasadit | [19 — Nasazení a konfigurace](19-ai-nasazeni.md) |
| psát endpointy, které agent použije | [20 — Endpointy pro agenta](20-ai-endpointy.md) |
| přesné znění zpráv, podpisy, dialogy | [16 — Protokol pro agenta](16-agent-protokol.md) |
| jak funguje MCP server | [17 — MCP server](17-mcp.md) |
| okno chatu a `ai_info` | [18 — Chat s agentem](18-chat.md) |
| jak funguje agent | `STANBAN-AGENT.md` v [repu Stanbanu](https://gitlab.starnet.cz:9001/tomas/stanban-agent) |

## Z čeho se to skládá

```
      PROHLÍŽEČ                  BFF                       DATOVÉ API
 ┌───────────────┐        ┌──────────────────┐        ┌──────────────┐
 │ obrazovky     │  klik  │ obrazovky        │  fn=…  │              │
 │ fw.js         │ ─────► │ fw.inc, io.inc   │ ─────► │  endpointy   │
 │               │ ◄───── │                  │ ◄───── │  data_…      │
 │               │  HTML  │                  │  JSON  │              │
 │ chat          │ otázka │ chat             │        │  sezení      │
 │ fw-chat.js    │ ─────► │ fw-chat.inc      │        │  oprávnění   │
 │               │ ◄───── │                  │        │              │
 │ dialogy       │ průběh └──┬───────────▲───┘        │  databáze    │
 │ fw-agent.js   │           │ otázka    │ show_…     │              │
 └───────▲───────┘           ▼ průběh    │            │              │
         ║            ┌───────────┐  ┌───┴──────┐     │              │
         ║            │ Stanban   │─►│   MCP    │────►│              │
         ║            │ (agent)   │◄─│  server  │data_│              │
         ║            └─────┬─────┘  └────┬─────┘     │              │
         ║                  ▼             ║           └──────────────┘
         ║                model           ║
         ║   ┌────────────────────┐       ║
         ╚═══│ nginx + nchan      │◄══════╝
             │ push, zvláštní     │  podepsané obrazovky a dialogy
             │ konfigurace        │
             └────────────────────┘
```

Hlavní osa je stejná jako bez AI: **prohlížeč, BFF, datové API.** Datové
API je základ, ověřuje sezení a oprávnění a o agentovi nic neví. Agent
a MCP server jsou doplněk: kdo je nechce, nemá je, a aplikace jede dál.

| modul | soubory | kde běží | čí je |
|---|---|---|---|
| obrazovky | `fw.js` | prohlížeč | knihovna |
| dialogy agenta | `fw-agent.js` | prohlížeč | knihovna |
| chat | `fw-chat.js` + HTML a CSS projektu | prohlížeč | knihovna + projekt |
| BFF | `fw.inc`, `io.inc`, endpointy projektu | PHP | knihovna + projekt |
| chat v BFF | `fw-chat.inc` | PHP, v BFF | knihovna |
| MCP server | `mcp/fw-mcp.inc` + `setup.inc` | PHP, vedle BFF | knihovna + projekt |
| datové API | projekt | PHP | projekt |
| agent | Stanban, `stanban-agent.php` | démon, systemd | vlastní repo |
| model | cokoli s OpenAI API | jinde | — |
| push | nginx + nchan | webserver | zvláštní konfigurace ([11](11-nasazeni.md)) |

## Kdo s kým mluví

| odkud → kam | čím | co nese |
|---|---|---|
| prohlížeč → BFF | POST, odpověď NDJSON | kliky, otázky; zpátky příkazy a průběh chatu |
| BFF → datové API | POST, JSON | jako bez AI |
| BFF → Stanban | HTTP, `/v1/chats` | otázka, sezení; zpátky průběh (SSE) |
| Stanban → model | OpenAI API | konverzace a popisy nástrojů |
| Stanban → MCP server | MCP přes HTTP | volání nástrojů, se sezením uživatele |
| MCP server → datové API | jako BFF | nástroje `data_…` |
| MCP server → BFF | jako prohlížeč | nástroje `show_…` |
| MCP server → nchan → prohlížeč | push, **podepsaný** | obrazovky a dialogy pro uživatele |
| MCP server → Stanban | `/v1/wake` | probuzení po rozhodnutí v dialogu |

Dvě věci, na kterých stojí celek:

* **Agent volá sezením uživatele.** Smí přesně to, co ten, kdo se ptá.
  Sezení i id záložky jdou hlavičkami mimo model, model je nevidí.
* **Dvě sady nástrojů:** `data_…` (dostane JSON,
  hledá pro sebe, mění data) a `show_…` (ukáže uživateli obrazovku BFF;
  dostane jen „odesláno").

## Cesta jedné otázky

```
 prohlížeč        BFF          agent         MCP server      datové API
     │             │             │                │               │
 1   │── otázka ──>│             │                │               │
     │             │─ + sezení ─>│                │               │
 2   │             │             │─── data_… ────>│               │
     │             │             │                │─── sezení ───>│
     │             │             │<───────────────│──── JSON ─────│
 3   │             │             │─── show_… ────>│               │
     │             │<────────────│───── ids ──────│               │
     │             │── příkazy ──│───────────────>│               │
 4   │<════════════│═════════════│════ push ══════│               │
 5   │──── OK ────>│             │                │               │
     │             │─────────────│─ rozhodnutí ──>│               │
 6   │             │             │<─ probuzení ───│               │
 7   │             │<─ odpověď ──│                │               │
     │<─ průběh ───│             │                │               │
```

1. Chat pošle otázku do BFF. To ověří sezení a oprávnění a předá ji agentovi
   i se sezením a id záložky (`caller`). Průběh teče zpátky stejnou cestou.
2. Agent hledá, klidně několikrát. MCP server předává datovému API
   **sezení uživatele**, takže agent smí přesně to, co ten, kdo se ptá.
3. Agent chce něco ukázat. MCP server zavolá obrazovku BFF jako prohlížeč.
4. Příkazy podepíše a pošle pushem. Reaguje jen záložka, jejíž `caller`
   ve zprávě je.
5. Uživatel rozhodne v dialogu. Když se právě zeptal v chatu, kreslení se
   provede bez ptaní; **změna dat se potvrzuje vždycky**.
6. Agent mezitím spí. Rozhodnutí ho probudí.
7. Agent odpoví a chat odpověď vypíše.

### Když agent mění data

Cesta je stejná, jen místo obrazovky jde do prohlížeče **úkon**:

1. Agent zavolá `data_rental_return`. MCP server ho **neprovede**: uloží si
   ho i s parametry.
2. Umí-li to endpoint, zkusí ho nanečisto (`__check_only`). Co by neprošlo,
   vrátí agentovi hned a uživatele neobtěžuje.
3. Pošle červený dialog. Agent zatím dostane „čeká".
4. Uživatel dá OK a úkon se **v tu chvíli provede** — to, co si server
   uložil, ne to, co přišlo z prohlížeče.
5. Výsledek nebo chyba se uloží, agent se ji dozví od
   `waggle_wait_for_batch_status`.

### `caller` jde celým kolem

Vyrobí ho záložka a vrátí se k ní. Nikde po cestě se nesmí ztratit ani
vymyslet:

| kudy | jak |
|---|---|
| prohlížeč → chat | parametr `waggle_caller` |
| agent → MCP server | hlavička `X-Waggle-Caller` |
| MCP server → prohlížeč | pole `caller` v každé zprávě |

**Model ho nevidí** a nemůže ho změnit; stejně jako sezení jde mimo něj.

## Uspání a probuzení

Uživatel může kliknout v dialogu za vteřinu, nebo za hodinu. Agent na to
nečeká: uloží si rozdělanou práci a skončí, nic nevisí. Klik v prohlížeči
jde do BFF, BFF úkon provede a MCP server zavolá Stanban na `/v1/wake`.
Agent pokračuje a chat se k průběhu sám připojí. Podrobně [17](17-mcp.md).

## Přesměrování do prohlížeče

Celé ho dělá MCP server:

1. Zavolá endpoint BFF **stejně jako prohlížeč** — se sezením uživatele
   a s parametry obrazovky. Navíc přidá jen `__agentic=1`.
2. Příkazy dostane v běžné odpovědi.
3. Vyjme, co agent nesmí, přidá `caller`, číslo zprávy a blok, podepíše
   a pošle do nchanu.

| údaj | odkud | vidí ho model | vidí ho BFF |
|---|---|---|---|
| `ids` a další parametry obrazovky | model | ano | **ano** |
| věta pro uživatele, blok | model | ano | ne, MCP server je vyjme |
| sezení | hlavička od agenta | ne | **ano**, jako od prohlížeče |
| `caller` | hlavička od agenta | ne | ne |
| `mcp_session` | vyrobí MCP server | ano | ne |
| `seq`, podpis | vyrobí MCP server | ne | ne |
| `__agentic=1` | přidá MCP server | ne | **ano** |

**Parametry, které by směl poslat jen MCP server, neexistují.** `__agentic`
může poslat kdokoli, protože nic nepovoluje, jen ubírá. Není co chránit
a projekt kvůli agentovi nepotřebuje žádný nový klíč ani ověření.

Proč nepublikuje rovnou BFF: potřeboval by `caller`, podepisování a důkaz,
že ho volá MCP server — v každém projektu znovu. A agent by se nedozvěděl,
že obrazovka skončila chybou.

### Push během volání od agenta

`fw_publish()` **při `__agentic=1` nic nepošle** a vrátí `true`. Dlouhá
obrazovka totiž často hlásí průběh pushem a ten by skočil do všech záložek
dřív, než uživatel se zobrazením souhlasí; po zamítnutí by tam zůstal viset.

Endpoint to tedy **nemusí řešit** a kvůli agentovi se neupravuje. Výjimka je
push, který má odejít i tak — třeba zpráva jinému uživateli. Ten si řekne
posledním parametrem `$from_agent`:
`fw_publish($url, $token, $cmds, 2.0, $key, true)`, na PHP 8 i
`fw_publish(…, from_agent: true)`.

## Bezpečnost v pěti větách

1. Agent smí jen to, co uživatel, protože volá jeho sezením.
2. Data nezmění bez kliknutí.
3. Obrazovku nepřepíše, když uživatel dělá něco jiného.
4. Sezení neprodlužuje; kdo odejde od počítače, toho to odhlásí jako
   vždycky, a agent skončí s ním.
5. Všechno, co jde do prohlížeče, je podepsané, a klíč nezná agent ani model.

Jedna věc z toho neplyne a je dobré ji vědět: co agent přečte, to vidí
model. Jde-li model do cloudu, jdou tam i jména čtenářů.

Co z toho plyne pro psaní endpointů, je v [20](20-ai-endpointy.md).
