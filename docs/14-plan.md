# 14 — Co je v plánu

## Framework zůstane jednoduchý

To je podmínka, ne ambice. Jádro knihovny jsou tři soubory a nic z toho, co
následuje, se do nich nedostane. I AI z vydání 2.0 stojí vedle nich ve
volitelných souborech: kdo je nenačte, nemá je. Hranice z
[01 — Motivace](01-motivace.md) platí dál: tvrdá závislost je jediná
(HTML, CSS, JavaScript), volitelná jedna (nchan).

Co se rozroste, jsou **příklady**. Z `examples/library` se postupně stane
větší systém — ne proto, aby ho někdo **musel** nasadit celý, ale aby si
z něj šlo brát po částech. Na nic z toho není projekt vázaný: co si
nevezmete, to tam prostě nebude, a cokoli jiného vám tam agent zasadí
podle vašeho zadání.

## Komponenty, ne framework

Plánuje se sada hotových stavebních dílů, které dnes musí každý projekt
napsat znovu: **mapy, statistiky a grafy, platební brány** a podobné
agendy, kde je devadesát procent práce pokaždé stejných.

Pravidlo, které u nich platí od začátku: **všechno musí být
oddělitelné.** Komponenta smí předpokládat protokol a smí předpokládat
konvenci endpointu, ale nesmí předpokládat jinou komponentu. Kdo chce jen
mapy, vezme si mapy a nic dalšího mu do projektu nepřijde.

Rozšiřují se i šablony pro rozjezd, ve dvou variantách podle toho, jak je
projekt postavený:

* **Dvouvrstvý model**, kam obvykle dospěje převod dvacet let starého
  monolitu: frontend a BFF, které sahá rovnou na data. Samostatná datová
  vrstva by u něj byla práce navíc bez užitku.
* **Třívrstvý model**, který je v [13 — Nový projekt](13-novy-projekt.md)
  popsaný jako výchozí: frontend, BFF a pod ním čisté datové API, sdílené
  i s jinými klienty — mobilními aplikacemi a podobně.

## Integrace s AI

Vychází ze zkušeností autora z nasazení u velkého telekomunikačního
operátora. Model je pochopitelně to první, bez čeho se agent nehne — ale
sám o sobě z něj užitečného pomocníka neudělá. Rozdíl mezi hračkou
a nástrojem dělá **přístup k datům a k obrazovce**: k tomu, co firma opravdu
ví, a k možnosti výsledek rovnou ukázat.

### Hotovo ve 2.0

* **MCP server nad API.** Nástroje vznikají z komentářů u endpointů, ne jako
  druhá, ručně udržovaná definice. Agent volá tytéž endpointy jako
  prohlížeč, se sezením toho, kdo se ptá.
* **Miniagent Stanban.** Malý agent s vlastním repem: náš MCP server, cizí
  MCP servery, skilly, konverzace, které běží samy a během čekání na
  uživatele spí.
* **Pomocník v aplikaci.** Chat vpravo dole, výsledky agenta jako hotové
  obrazovky aplikace, změny dat jen po potvrzení v dialogu.
* **Angličtina.** Kód, komentáře, příklady i výchozí texty pro uživatele
  jsou anglicky; ostatní jazyky (zatím čeština) jsou v `fw-texts.js` a `fw-texts.inc`
  a volí se pro každého uživatele zvlášť.
  Dokumentace je v obou jazycích, `docs/` česky a `docs/en/` anglicky.

Začíná se [15 — AI v aplikaci](15-ai-prehled.md).

### Co přijde dál

* **Auditor.** Druhý model, který úkon posoudí dřív, než ho uživatel
  potvrdí; posudek se ukáže v dialogu. Protokol na něj má připravené pole.
* **Agent bez otevřené záložky.** Přihlášení k MCP serveru jinak než
  sezením z prohlížeče, úlohy z cronu, schvalování na jiném zařízení.
* **Částečné schválení.** Z dávky úkonů povolit jen některé; protokol to
  umí, dialog zatím ne.

## Co se tím nemění

* Agent posílá tytéž příkazy jako server; nově přibyl jen `ai_info`. Zprávy
  agenta mají obálku `v2`, podle které klient pozná, že se má nejdřív
  zeptat ([16 — Protokol pro agenta](16-agent-protokol.md)). Všechno
  ostatní zůstává `v1`.
* Oprávnění zůstávají v datovém API. Agent je klient jako každý jiný.
* Knihovna zůstává oddělitelná. Kdo nechce nic z téhle kapitoly, nedostane
  z ní do projektu ani řádek.
