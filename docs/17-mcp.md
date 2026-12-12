# 17 — MCP server

Dává agentovi nástroje nad datovým API a BFF. Proč to takhle je, vysvětluje
[15 — AI v aplikaci](15-ai-prehled.md), přesné znění zpráv
[16 — Protokol pro agenta](16-agent-protokol.md). Tady je, jak funguje.
Nasazení a volby jsou v [19](19-ai-nasazeni.md).

Je to jeden soubor, `mcp/fw-mcp.inc`. Bez databáze a bez démona: stav
rozhovoru je jeden JSON soubor, smaže se za den.

## Co je v projektu

Každý projekt má vlastní kopii, stejně jako `fw.inc`:

| soubor | čí je | co je v něm |
|---|---|---|
| `mcp/fw-mcp.inc` | knihovna | celý server, **needituj** |
| `mcp/mcp-tools.json` | generovaný | nástroje z komentářů u endpointů |
| `mcp/setup.inc` | projekt | adresy a kanál, dvacet řádků |
| `mcp/index.php` | projekt | vstup pro agenta, pět řádků |

Vzor je `examples/library/mcp`. BFF a MCP server musí běžet **na témže
stroji**: sdílejí stav rozhovorů.

## Zapnutí

Postup a všechny volby jsou v [19 — Nasazení a konfigurace](19-ai-nasazeni.md).

## Jak s ním mluví agent

Obyčejný MCP přes HTTP: JSON-RPC, POST, bez streamu. K tomu hlavičky:

| hlavička | co je v ní |
|---|---|
| `X-App-Session` | sezení uživatele, bez něj 401 |
| `X-Waggle-Caller` | id záložky; bez ní jde jen číst |
| `Mcp-Session-Id` | vrátí ji `initialize`; cizí nebo neznámá je 404 |
| `X-Waggle-Park` | umím se uspat, tohle je můj klíč (níž) |

**Jeden rozhovor v chatu = jedno `initialize`.** Id si agent pamatuje a
pokračuje s ním i po probuzení. Na 404 začne znovu.

Nástroje, které uživatel uvidí, mají navíc povinné `waggle_description`:
větu, podle které se rozhoduje. Nepovinné `waggle_block` spojí víc úkonů pod
jedno OK; id dá nástroj `waggle_block`.

```
data_rental_rent { book: 5, user: 1, waggle_description: "Půjčím vám Dunu" }
  → { status: "waiting", block: "b-…", step: "s-…" }

waggle_wait_for_batch_status { block: "b-…" }
  → { status: "done", steps: [ { state: "done", result: { re_id: 281170 } } ] }
```

## Čekání na uživatele

Uživatel může kliknout za vteřinu, nebo za hodinu. Jsou dvě cesty:

**Agent se uspí.** Zavolá čekání s hlavičkou `X-Waggle-Park` a klíčem. Je-li
rozhodnuto, dostane výsledek rovnou. Není-li, dostane `"status":"parked"`,
uloží si rozdělanou práci a **skončí**. Nikde nic nevisí. Až uživatel
rozhodne, server pošle na `AGENT_URL/v1/wake` (klíč je `AGENT_KEY`):

```
POST …   Authorization: Bearer …   X-App-Session: …   X-Waggle-Caller: …
{ "key": "…", "mcp_session": "m-…", "result": { "status": "done", … } }
```

Agent odpoví 2xx a pokračuje. Když neodpoví, zkusí se to znovu, jakmile
uživatel klikne na další dialog nebo se prohlížeč připojí. Dvě pravidla pro
agenta:

* **Uložit se musí dřív, než čekání zavolá.** Uživatel může kliknout hned.
* **Sezení neukládat.** Přijde v hlavičce při probuzení, z požadavku, kterým
  uživatel klikl. Žádná součást tak nedrží sezení déle než člověk.

**Agent čeká.** Kdo se uspat neumí, čeká nejvýš `wait` vteřin z nastavení
(výchozích 300) a smí čekání zopakovat. Hranicí není nginx — server mu každých
15 vteřin pošle mezeru, aby spojení neutnul — ale **PHP**: každé čekání drží
jeden proces FPM.

## Když se prohlížeč odpojí

Po F5 nebo uspání notebooku se dialogy ztratí. `fw-agent.js` po každém
připojení pushe zavolá `waggle_agent_attach` a server mu nezodpovězené
pošle znovu. Dělá to jen záložka, která už od agenta něco dostala.

Záložka, která pošle i `mcp_session`, si rozhovor **převezme**: další dotazy
už chodí do ní. Tak se napojí chat otevřený jinde.

## Co server hlídá

* Cizí rozhovor se nenajde, ani když někdo zná jeho id: soubor se hledá pod
  otiskem vlastního sezení. Sezení samo v něm není.
* Argumenty od modelu se ověřují proti schématu. Text delší, než endpoint
  čte, je chyba — endpoint by ho tiše ořízl.
* Z odpovědi BFF projdou jen příkazy ze seznamu `MCP_OPS`.
* Úkon se provede nejvýš jednou, i když přijdou tři kliknutí naráz.
* Úkon nejde schválit požadavkem s `__agentic`.
* Když provedení spadne uprostřed, stav je „výsledek není známý" a agent ho
  má ověřit čtením. Naslepo se neopakuje.

## Když to nejde

Tabulka je v [19](19-ai-nasazeni.md), na konci.
