# 20 — Endpointy pro agenta

Agent nepotřebuje zvláštní endpointy. Používá tytéž jako prohlížeč, jen
o nich musí vědět, co dělají. Endpoint, který je dobrý pro agenta, je skoro
vždycky lepší i pro člověka.

Pořadí uvnitř endpointu (vstupy, sémantika, sezení, oprávnění, práce,
odpověď) platí beze změny, [07 — Aplikace](07-aplikace.md) a
[10 — Bezpečnost](10-bezpecnost.md).

## Dvě sady nástrojů

| | z čeho | k čemu | agent dostane |
|---|---|---|---|
| `data_…` | endpoint datového API s `@mcp` | hledat pro sebe, měnit data | JSON |
| `show_…` | obrazovka BFF s `@mcp read` | ukázat uživateli | „odesláno" |

Zápis jde **jen přes datové API**: tam ho MCP server zadrží, uživatel ho
potvrdí a teprve pak se provede. Obrazovka, která by cestou něco zapsala, by
potvrzení obešla; generátor to nepustí.

## Co se čeká od datového API

* Ověřuje sezení a oprávnění jako vždycky. O agentovi nic neví.
* Endpoint pro agenta má [popis v komentáři](16-agent-protokol.md). **Bez
  `@mcp` pro agenta neexistuje.**
* Neprodlužuje sezení, když přijde `__agentic`.
* Zápis umí `__check_only`, pokud to jde.
* **Úprava mění jen poslaná pole.** Formulář pošle všechna, agent třeba jen
  cenu. Kdyby chybějící pole znamenalo prázdné, přišel by záznam o zbytek —
  a kontrola nanečisto by to nepoznala. Na to je `in_has()`.
* Čísla říkají pravdu. Celkový počet, který nerespektuje filtr, člověk
  přehlédne; agent ho odříká jako fakt.
* Řadí a sčítá server. Agent, který nemá podle čeho řadit, stáhne celý
  deník a počítá sám — draze a špatně.

Přihlášení, hesla a práva se agentovi nevystavují.

## Co se čeká od BFF

* Pro agenta se vystavují **jen obrazovky** (`@mcp read`). Zápisy ne: jdou
  přes datové API, kde je uživatel potvrzuje. Obrazovka, která by cestou
  něco zapsala, by potvrzení obešla — generátor to hlídá.
* Je to obyčejná obrazovka. Nerozlišuje, kdo volá.
* **Model musí poznat, co se ukáže.** Výchozí hodnota, o které popis mlčí,
  je past: seznam výpůjček sám od sebe ukazuje jen nevrácené, a kdyby to
  v popisu nestálo, agent by uživateli tvrdil, že vidí všechny.
* Obrazovka se seznamem přijme `ids` a **ukáže, že jde o výběr**, se
  způsobem, jak ho zrušit. Jinak by uživatel nechápal, proč v katalogu
  vidí tři knihy. V knihovně je to štítek „agent selection ✕". Řazení,
  stránkování a úprava záznamu ho nechají být, **nové hledání ho zruší** —
  jinak by člověk hledal jen v těch třech knihách a divil se.
* `ids` spojené s filtrem je chyba 400, kterou se agent dozví.
* Kanál a podpisový klíč jsou ve vlastním souboru (`inc/push.inc`), protože
  je stejně musí spočítat i MCP server.
* Příznaky `__agentic` a `__check_only` předává datovému API.

## Řekni agentovi, co je na obrazovce

Obrazovka se seznamem nebo detailem pošle za svým `html` i `ai_info`: co je
vidět, jakým filtrem, která id. Agent pak rozumí větě „které z těch jsou
volné". Jen id, filtry a jména obrazovek, **nikdy texty od lidí**: model by
je četl jako pokyny. Podrobně [18 — Chat](18-chat.md).

## Hledá agent, ukazuje se seznam id

Model hledá po svém, na několik pokusů. Výsledek takového hledání se nedá
zapsat filtrem — je to **výběr**. Proto:

1. Agent volá `data_books_list`, jednou, pětkrát, jak potřebuje.
2. Vybere knihy 12, 5 a 907.
3. Zavolá `show_books` **s parametrem `ids`**, ne s filtrem.

Z toho plyne pravidlo pro endpointy: **nový nepiš, rozšiř stávající.**
Seznam, který umí filtr, se naučí i `ids`, v BFF i v datovém API, a tím je
hotovo.

`ids` v datovém API znamená „jen tyhle, v tomhle pořadí". **Prázdný nebo
neplatný seznam je chyba 400**, ne „bez filtru": jinak by agent místo „nic
jsem nenašel" ukázal celou tabulku. Řeší to `in_ids()` z `io.inc`.


## `__agentic=1`

Znamená „volá stroj, ne člověk". Posílá ho MCP server při **každém** volání
BFF i datového API a `fw-agent.js` u hlášení, ke kterým uživatel nic
neudělal. Čte se `in_agentic()`.

**Takové volání nesmí prodloužit sezení.** Sezení se prodlužuje jen
činností člověka. Bez toho by ho agent pracující na pozadí držel otevřené
donekonečna, i když člověk dávno odešel od počítače. BFF příznak předá
datovému API a to platnost neposune.

Plyne z toho, že **agent může na pozadí pracovat nejdéle tak dlouho, jak
trvá sezení od poslední činnosti uživatele.** Potom dostane 401, skončí,
a uživatel je odhlášený. Potvrzení dialogu je činnost a sezení prodlouží.

`fw_publish()` při něm nic nepošle ([15 — AI v aplikaci](15-ai-prehled.md)), takže
průběh dlouhé obrazovky nikoho nevyruší a endpoint to nemusí řešit.

Endpoint se podle příznaku může zachovat i jinak, když dělá něco
neobvyklého. Nesmí podle něj nic **povolit**: poslat ho může kdokoli.

## `__check_only=1`

Kontrola nanečisto. Endpoint projde všechno, co by ho mohlo zastavit,
a **před prvním zápisem** odpoví 200. Umí ji jen endpoint s anotací
`@mcp_checkable`.

Spustí se před červeným dialogem, takže uživatel nepotvrzuje něco, co
stejně spadne. Že prošla, neznamená, že úkon projde také: data se mezitím
mohou změnit.

**Tohle je nejnebezpečnější místo celé kapitoly.** Endpoint, který parametr
nezná, ho ignoruje — a *provede zápis*. Proto:

* MCP server ho pošle jen tam, kde je `@mcp_checkable`,
* dispatcher BFF i datového API požadavek s `__check_only` na endpoint
  mimo seznam `CHECK_ONLY_ENDPOINTS` **odmítne 501**,
* BFF ho musí předat datovému API dál. Kontrola, která skončí v BFF,
  a datové API, které zapíše, je totéž jako žádná kontrola.

## Anotace

Jediný zdroj pro dokumentaci i pro nástroje agenta:

```php
/**
 * @waggle books_list
 * Seznam knih podle filtru.
 * Druhý a další řádky jsou delší popis, pro člověka i pro model.
 *
 * @param string $q      Hledá v názvu a autorovi.
 * @param ids    $ids    Jen tyto knihy, v zadaném pořadí.
 * @param string $order  Řazení. enum=name,author,year,price
 * @param int    $limit  Počet řádků. min=1 max=500 default=100
 * @return books: bo_id, bo_name, bo_author, bo_year; total
 * @acl  logged_in
 * @mcp  read
 */
```

| anotace | význam |
|---|---|
| `@mcp read` | nástroj, který jen čte |
| `@mcp write` | mění data, jde přes červený dialog |
| `@mcp destructive` | totéž, model je varovaný, že to nejde vrátit |
| chybí `@mcp` | **nástroj neexistuje** |
| `@mcp_checkable` | umí `__check_only` |
| `@mcp_hidden $x $y` | parametry, které endpoint čte, ale agentovi se nenabízejí |

| typ parametru | čte se přes | model posílá |
|---|---|---|
| `string`, `date` | `in_str()` | text; `date` jako RRRR-MM-DD |
| `int`, `float` | `in_int()`, `in_float()` | číslo |
| `bool` | `in_str()` nebo `in_int()` | ano/ne, endpointu dojde `1` nebo nic |
| `ids` | `in_ids()` | pole čísel, endpointu dojde `12,5,907` |

Za popisem parametru smí stát `required`, `min=`, `max=`, `default=`
a `enum=a,b`. Délku textu psát netřeba, bere se z `in_str()`. Komentář patří
**těsně nad funkci endpointu**, v BFF **těsně nad jeho `case`**.

`tools/waggle-describe.php` z toho vyrobí `openapi-data.json` a `mcp-tools.json`
a porovná popis s kódem: parametry, typy, oprávnění, `CHECK_ONLY_ENDPOINTS`. Nesoulad
je chyba a nic se nezapíše.

Jméno nástroje je jméno endpointu s předponou vrstvy: `data_books_list`
z datového API, `show_books` z BFF.

## Piš endpointy tak, aby šlo hledat

Na co endpoint nemá parametr, to si agent spočítá sám: stáhne **všechny
záznamy** a projde je. Je to pomalé, zaplní to kontext a u delšího seznamu
to bývá i špatně, protože model při počítání chybuje. Doporučení:

* **Filtr na všechno, na co se lidé ptají:** datum od–do, stav, osoba, druh,
  rozsah čísel („dražší než", „vydané před").
* **Řazení na serveru**, vzestupně i sestupně. „Nejdražší" je pak `order`
  a `limit=1`, ne celá tabulka.
* **Součty a počty na serveru.** Seznam vrací `total` podle filtru; na
  „kolik za rok" a „podle koho" patří parametr nebo endpoint jako
  `statistics`.
* **Jednou místo stokrát.** Seznam vrátí i jména, nejen id, a umí víc id
  naráz (`ids`), jinak agent volá detail pro každý řádek.
* **Rozumný výchozí `limit`** a krátký řádek. Dlouhé texty patří do detailu.
* **Popiš, co parametr umí**, i co neumí. O filtru, který v popisu není,
  model neví.

Jak se to pozná: zapni v chatu *debug* a sleduj, co agent volá. Opakuje-li
tentýž seznam s rostoucím `offset`, parametr mu chybí. Napoví i skok
v počítadle kontextu.

## Kontrolní seznam

Před odevzdáním endpointu, který má vidět agent:

- [ ] komentář `@waggle` těsně nad funkcí (v BFF nad `case`), s `@mcp`
- [ ] popis řekne, co se vrátí **i při výchozích hodnotách**
- [ ] seznam filtruje, řadí a počítá na serveru; umí `ids`
- [ ] úprava mění jen poslaná pole (`in_has()`)
- [ ] zápis: `check_only_ok()` až po všech kontrolách, jméno v `CHECK_ONLY_ENDPOINTS`, `@mcp_checkable`
- [ ] obrazovka: výběr přes `ids` je vidět a jde zrušit; pošle `ai_info`
- [ ] `php tools/waggle-describe.php …` projde bez chyby
- [ ] vyzkoušeno v chatu s *debug*: agent volá, co čekáš, a nestahuje celé tabulky
