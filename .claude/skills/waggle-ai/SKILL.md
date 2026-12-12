---
name: waggle-ai
description: AI ve Waggle 2.0 — chat, agent (Stanban), MCP server, endpointy pro agenta. Načti, když se má AI zapnout v projektu, když se píše nebo upravuje endpoint s @mcp nebo @waggle, při 'přidej agenta', 'agent nevidí endpoint', 'agent stahuje všechno', 'chat nejde', 'obrazovka od agenta se neukáže', nebo při práci s fw-agent.js, fw-chat.*, mcp/fw-mcp.inc, ai_info, waggle-describe.
---

# AI ve Waggle

Celek a schéma: `docs/15-ai-prehled.md`. Nasazení a volby: `docs/19-ai-nasazeni.md`.
Endpointy: `docs/20-ai-endpointy.md`. Vzor všeho: `examples/library`.
Anglicky totéž v `docs/en/` (15-ai-overview … 20-ai-endpoints); měň obě verze naráz.

## Jak to drží pohromadě

Hlavní osa je prohlížeč → BFF → datové API, jako bez AI. Agent (Stanban)
a MCP server jsou doplněk vedle. Agent volá **sezením uživatele**, takže
smí jen to co on. Nevyrábí HTML: `data_…` mu vrací JSON, `show_…` ukáže
uživateli obrazovku BFF pushem. Data mění jen přes datové API a jen po
kliknutí uživatele v červeném dialogu.

## Zapnutí v projektu

Po vrstvách, každou ověř, než přejdeš dál (`docs/19`): push s podpisem →
popisy endpointů a generátor → MCP server → Stanban jako služba → chat.
Nepřeskakuj ověření: chyba o vrstvu níž se nahoře hledá hodinu.

## Endpoint pro agenta

- Komentář `@waggle … @mcp read|write|destructive` těsně nad funkcí, v BFF
  nad `case`. Bez `@mcp` pro agenta neexistuje.
- Po změně `php tools/waggle-describe.php --out=P/mcp data:P/api show:P/bff`.
  Nesoulad s kódem je chyba a nic se nezapíše; neobcházej to.
- Seznam filtruje, řadí a sčítá **na serveru** a umí `ids` (`in_ids()`,
  `[]` je 400). Na co nemá parametr, kvůli tomu agent stáhne celou tabulku.
- Výchozí hodnotu, která mění výsledek, napiš do popisu.
- Úprava mění jen poslaná pole (`in_has()`).
- Zápis: `check_only_ok()` až po všech kontrolách; jméno v `CHECK_ONLY_ENDPOINTS`
  a `@mcp_checkable`.
- Obrazovka v BFF je obyčejná: žádný `caller`, podpis ani nchan, `__agentic`
  neřeš. Jen `@mcp read`. Výběr přes `ids` musí být vidět a jít zrušit.
- Za `html` seznamu nebo detailu pošli `fw_ai_info(…)`: id, filtry, jméno
  obrazovky. **Nikdy texty od lidí** (poznámky, recenze) — prompt injection.
- Přihlášení, hesla a práva agentovi nevystavuj. Při pochybnosti se zeptej.

## Pasti

- `__agentic` nic nepovoluje, jen ubírá; poslat ho může kdokoli.
- `__check_only` endpoint, který ho nezná, ignoruje a **zapíše**. Proto
  seznam `CHECK_ONLY_ENDPOINTS` a 501 pro ostatní.
- Sezení ověřuje BFF před každým voláním agenta naostro (`me(true)`),
  ne z cache. Agent sám platnost sezení neověřuje.
- Popisy `@waggle` a hlášky pro model piš anglicky; uživatelské texty
  chatu a dialogů jsou v knihovně anglicky, další jazyky ve `fw-texts.*`.
- Klíče (`SERVER_BEARER`, `PUSH_SECRET`, klíč modelu) nikdy do gitu ani do
  prohlížeče. Stanban poslouchá jen na 127.0.0.1.

## Hotovo znamená

Vyzkoušeno v chatu se zaškrtnutým *debug*: agent volá nástroje, které čekáš,
nestahuje celé seznamy a obrazovka se ukáže. Kontrolní seznam je na konci
`docs/20`.
