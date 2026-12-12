# Waggle 2.0 — agent: rozdělení práce

Každý oddíl je zadání pro jedno sezení. Závazná je
`docs/16-agent-protokol.md`; kdo při práci narazí na to, že protokol
nestačí, **nejdřív opraví kapitolu a řekne to**, pak píše kód.

Společné pro všechny kroky:

- Před začátkem přečti `docs/16`, skill `waggle-page` a tenhle soubor.
- Pracovní adresář není git. Necommitovat, nepushovat a nerozvážet
  (`fwdeploy.sh`) bez výslovného pokynu. Projekty běží na 1.10.x.
- Knihovna (`fw.js`, `fw.inc`, `io.inc`) jen nezbytné minimum, v1 beze změny
  chování. Po úpravě srovnat kopie v `examples/library`.
- Knihovna v pracovním adresáři je **2.0.0** (vydáno 12. 12. 2026, tag
  `v2.0.0`). Projekty zatím na 1.10.x; na jejich opravy `--from v1.10.2`.
- `examples/library` je živá na simek.info, každá úprava se projeví hned.
- Při vydání: viz konec souboru.
- Hotovo znamená vyzkoušeno. Co jsi nezkusil, napiš.

| | krok | stav |
|---|---|---|
| 1 | protokol v2 | hotovo, `docs/16` |
| 2 | klient: `fw.js` + `fw-agent.js` | hotovo, `tests/agent.test.js` |
| 3 | server: podepsaný push v2, mock | hotovo, uživatel vyzkoušel a schválil |
| 4a | datové API library, anotace, generátor, `docs/15` | hotovo |
| 4b | BFF library: `ids`, štítek výběru, nástroje `show_…` | hotovo |
| 5 | MCP server | hotovo, `mcp/fw-mcp.inc`, `docs/17`; čeká na vyzkoušení uživatelem |
| 6 | Stanban | hotovo |
| 7 | chatové okno | hotovo, `docs/18`; čeká na vyzkoušení uživatelem |

## 6 — Stanban — HOTOVO

Repo tomas/stanban-agent, místně `/usr/src/stanban-agent`, popis
`STANBAN-AGENT.md`. Konverzace `/v1/chats` běží samy, uspání a probuzení
vyzkoušené přes živou knihovnu (model hrála napodobenina). Nasazeno: viz krok 7.

## 7 — Chatové okno — HOTOVO

`fw-chat.js`, `fw-chat.inc`, op `ai_info`, `docs/18`, `tests/chat.test.js`.
Průběh nejde pushem (rozhodl uživatel). Agent běží na serveru jako služba
`stanban-agent` (`/opt/stanban-agent`, 127.0.0.1:**8011** — 8010 má jiná,
starší služba `stanban`, nesahat), model Qwen. Chat vidí jen kdo má oprávnění
`use_agent`; zatím `admin`.

Vyzkoušeno v jsdom proti živému serveru a modelu: otázka, obrazovka, dialog,
F5 během čekání, probuzení. Ve skutečném prohlížeči ne (tam vzhled).

## Dokumentace AI — HOTOVO

`docs/15` je přehled se schématem (osa prohlížeč–BFF–API, agent a MCP dole),
`docs/19` nasazení a všechny volby, `docs/20` pravidla pro endpointy, skill
`waggle-ai`. Z 15, 17 a 18 se postup a pravidla přesunuly do 19 a 20.

## Angličtina — HOTOVO (12. 12. 2026)

Výchozí jazyk knihovny je angličtina, ostatní jazyky v jednom souboru na
vrstvu `fw-texts.js` / `fw-texts.inc` (`Fw.t()`, `fw_t()`), jazyk se volí
pro každého uživatele: `<html lang>` / `Fw.init({lang})`, na server jako
`fw_lang`, tam `fw_lang()`; test `tests/lang.test.js`. Kód, komentáře, `examples/library`, `basic_demo`,
`async_sender` a generující SQL anglicky; data v živé DB se nepřekládala.
Dokumentace: `docs/` česky, `docs/en/` anglicky, `doc/build.php` hlídá
shodu kapitol a nadpisů a staví `doc/index.html` (en) a `doc/cs.html`.
README.md anglicky, README.cs.md česky, obojí s oddílem o přechodu z 1.x.
Přejmenováno: `i_od_agenta` → `from_agent`, `@acl přihlášený` →
`@acl logged_in`, `UMI_CHECK_ONLY` → `CHECK_ONLY_ENDPOINTS`, demo heslo
`password`. Skilly zůstávají česky. Stanban zvlášť, později.

## Vydání 2.0 — HOTOVO (12. 12. 2026)

- `fwdeploy.sh` zná `fw-agent.js`, `fw-chat.*`, `fw-texts.*`, `mcp/fw-mcp.inc`
- instalátory: konstanty `AGENT_URL`, `AGENT_KEY`, `AGENT_MOCK` v šabloně
  konfigurace (prázdné, vypnuté); AI zapíná až docs 19, `install.sh` na to
  na konci upozorní
- `FW_RELEASE` 2.0.0, release notes v tagu a v README („Upgrading from 1.x")
- před vydáním audit: PHP 7.4 (`array_is_list`, `str_contains` pryč),
  `esc()` ve fragmentech, pořadí v endpointech, tajemství v repu, 403 na
  `.inc`, dokumentace proti kódu

## Zbývá

- anglické texty nechat projít rodilým mluvčím
