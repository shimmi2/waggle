# 16 — Protokol pro agenta (v2)

Přesná pravidla pro zprávy agenta: obálka, podpis, potvrzovací dialogy
a co musí umět MCP server. Celek a proč je takový, je v
[15 — AI v aplikaci](15-ai-prehled.md).

## Verze

Zprávy agenta nesou `"v":2`. **Všechno ostatní zůstává `"v":1`** — odpovědi
na požadavky, obyčejný push i synchronizace oken. Díky tomu se dá 2.0.0
rozvážet po jednom projektu.

Klient 1.10 zprávu v2 neprovede. Tak to má být: neumí se zeptat uživatele,
takže by ji provedl bez potvrzení.

## Obálka

Zpráva v2 je **vždy podepsaná** a jde **vždy pushem**:

```json
{"v":2,"sig":"<hmac-sha256 hex>","p":"<JSON zprávy jako řetězec>"}
```

Podepisuje se stejně jako dávka v1 ([04 — Protokol](04-protokol.md)):
přesně ten text, který se pošle. Rozdíl je v tom, co je uvnitř `p` — u v1
pole příkazů, u v2 **objekt**, takže podpis kryje i metadata.

Čtyři pravidla, která klient musí dodržet:

1. **Rozhoduje vnitřek.** Je-li v `p` objekt, je to zpráva v2, ať je vně
   napsáno jakékoli `v`. Vnější `v` není podepsané, takže se podle něj
   nic nepovoluje.
2. **Nejde ověřit = zahodit.** Dávka v1 bez možnosti ověření propadne na
   nepodepsanou sadu. Zpráva v2 **ne** — zahodí se celá. Platí to pro
   chybějící klíč i pro `http://` bez `crypto.subtle`. Agent tedy
   **vyžaduje HTTPS**.
3. **Jen push.** Zpráva v2 odjinud se zahodí.
4. **Bez `fw-agent.js` zahodit.** Jádro samo v2 neprovede nikdy.

## Zprávy

Společná pole:

| pole | význam |
|---|---|
| `v` | `2` |
| `mcp_session` | session MCP serveru, náhodná, aspoň 128 bitů |
| `seq` | pořadové číslo v rámci `mcp_session`, od 1, roste |
| `caller` | id záložky, která se ptala (níž, Komu se to zobrazí) |

K tomu právě **jedno** z `block`, `cmds`, `step`, `expired`.

`seq` chrání proti zopakování: zprávu s číslem, které už klient z téže
`mcp_session` viděl, zahodí. Server proto přidělí číslo **a odešle** zprávu
pod jedním zámkem — jinak by se dvě souběžné mohly cestou prohodit a ta
druhá by se zahodila.

### `block` — hlavička

Otevírá blok, tedy jednu ucelenou věc, o které uživatel rozhoduje.

```json
{"v":2,"mcp_session":"m-9c1e…","seq":17,"caller":"4be0…",
 "block":{"id":"b-7f3a…","name":"Výsledek hledání",
          "description":"Zobrazím dvacet nejpůjčovanějších space oper",
          "audit":null}}
```

| pole | význam |
|---|---|
| `id` | náhodné, neuhodnutelné |
| `name` | nadpis dialogu |
| `description` | věta pro uživatele, píše ji model |
| `audit` | posudek auditora, zobrazí se **nad** popisem; zatím vždy `null` |

Druhá hlavička se stejným `id` přepíše texty. Na to, co uživatel už
rozhodl, nemá vliv.

### `cmds` — vykreslení (zelený dialog)

```json
{"v":2,"mcp_session":"m-9c1e…","seq":18,"caller":"4be0…","in":"b-7f3a…",
 "cmds":[{"op":"html","sel":"main","content":"…"}]}
```

Příkazy jsou tytéž jako ve v1. Žádný nový `op` nevznikl. Nepovinné `id`
zprávy slouží k rozpoznání zopakované (níž, Neznámý blok).

### `step` — úkon agenta (červený dialog)

Agent chce něco **změnit**. Nic se nekreslí, uživatel rozhoduje, jestli se
to smí stát.

```json
{"v":2,"mcp_session":"m-9c1e…","seq":19,"caller":"4be0…","in":"b-7f3a…",
 "step":{"id":"s-41d0…","tool":"rental_return","args":{"rental":8812},
         "description":"Vrátím knihu Duna, čtenář Novák",
         "check":"ok","audit":null}}
```

| pole | význam |
|---|---|
| `tool`, `args` | co přesně se provede; ukazuje se v detailu |
| `description` | věta pro uživatele, píše ji model |
| `check` | `"ok"` = prošla kontrola nanečisto, `null` = endpoint ji neumí |

Všechny texty jsou od modelu nebo z dat. Vykreslují se **jako text, nikdy
jako HTML**.

### `expired` — sezení vypršelo

```json
{"v":2,"mcp_session":"m-9c1e…","seq":20,"expired":true}
```

Pošle ji MCP server, když mu BFF nebo datové API odpoví 401. Klient podle
ní **neodhlašuje** — push k tomu nemá oprávnění. Zeptá se BFF endpointem
`waggle_agent_session` a odhlásí ho až odpověď. Jediná zpráva, na kterou
reagují všechny záložky, ať je `caller` jakýkoli.

### Neznámý blok

Zprávu, jejíž `in` klient nezná, zahodí. Po reloadu je fronta pryč, proto se
klient po každém připojení pushe ozve endpointem `waggle_agent_attach` a
server nezodpovězené pošle znovu, s novým `seq`. Úkon i kreslení, které
klient ještě má, pozná podle `id` a podruhé ho nezařadí.

## Co smí agent kreslit

Vlastní řádek v tabulkách přístupu, vedle `push`:

```js
Fw.access.agent       = [];        // nepodepsané: nic
Fw.accessSigned.agent = ['html','append','remove','attr','value','text',
                         'class','busy','notify','debug','error','ai_info'];
```

Nejsou tu `session`, `call`, `url`, `history`, `subscribe`. Instalace si
sadu upraví v `config.js` jako kteroukoli jinou
([10 — Bezpečnost](10-bezpecnost.md)).

**Pozor, `html` je v sadě.** Bez něj by agent neuměl nic ukázat. Kdo má
klíč kanálu, umí tedy v prohlížeči uživatele spustit kód. Klíč proto zná
jen BFF a MCP server, nikdy agent ani model.

## Komu se to zobrazí

Kanál je odvozený ze sezení, takže zprávu dostanou **všechny záložky**.
Zareaguje jen ta, **ve které se uživatel zeptal**:

1. Každá záložka má náhodné id (`Fw.agent.caller`). Reload ho zachová,
   duplikovaná karta dostane vlastní.
2. Chat ho pošle s dotazem v parametru `waggle_caller`.
3. Agent ho předá MCP serveru hlavičkou `X-Waggle-Caller`.
4. MCP server ho vloží do každé zprávy jako `caller`.

Není to tajemství ani oprávnění, jen adresa. Když uživatel tu záložku
zavře, zpráva propadne a agent se nedočká odpovědi. Zprávy bez `caller`
klient zahodí; prázdný je vyhrazený pro úlohy bez chatu, které tahle verze
nemá.

## Zelený dialog

Chrání před tím, aby agent po deseti minutách práce přepsal člověku
obrazovku pod rukama.

Zprávy `cmds` se řadí do fronty bloku. S první se v rohu ukáže nenápadný
dialog: nadpis, popis, OK, zamítnout a políčko na důvod.

| co se stane | fronta | další zprávy téhož bloku |
|---|---|---|
| **OK** | provede se v pořadí | provádějí se rovnou, dokud platí |
| **zamítnout** | zahodí se | zahazují se, dokud platí |
| vyprší platnost | — | dialog se ukáže znovu |

Platnost je výchozích 10 minut a nastavuje se v `config.js`. Fronta má
strop 100 zpráv, další se zahazují. Odhlášení zahodí všechno.

### Odemčení

Kdo se agenta právě zeptal, nemusí odpověď potvrzovat. Proměnná
`Fw.agent.unlocked`:

* **nastaví** ji odeslání zprávy z chatu (`Fw.agent.ask()`, nebo odkaz či
  formulář s atributem `data-fw-agent`),
* **zruší** ji jakýkoli jiný požadavek z téhle záložky do BFF — uživatel
  začal dělat něco svého.

Dokud platí, zelený dialog se přeskočí. Schválení bloku se tím nemění.
Požadavky samotné komponenty (schválení, zamítnutí) ji neruší.

## Červený dialog

Chrání data. Přehozenou obrazovku člověk vrátí, smazaný záznam ne. Proto
je přísnější:

* **Odemčení na něj neplatí.** Nikdy.
* **Platnost do budoucna nemá.** Úkony se sbírají a OK potvrdí **přesně ty,
  které jsou v dialogu vypsané**. Klient posílá jejich `id`.
* **Když úkon přibude, OK na půl vteřiny zšedne**, aby člověk nepotvrdil
  něco, co mu naskočilo pod prst.

Protokol dovoluje potvrdit i jen některé: klient pošle `ok` s jejich `id`
a `deny` s `id` zbytku a vzkazem pro agenta. Dialog to zatím nenabízí.

Schválení nesmí stát na prohlížeči. MCP server má úkon i s parametry
uložený a po schválení provede **to, co uložil** — ne to, co přišlo
z klienta. Klient posílá jen `id`.

### Kdy se úkon provede

**V okamžiku schválení**, v požadavku, kterým uživatel klikl. Ne až se
agent příště ozve — to by mohlo být za hodinu, nebo nikdy.

Úkony jdou v pořadí, v jakém přišly. Když jeden selže, zbylé se
neprovedou a dostanou stav `skipped`. Každý se provede **nejvýš jednou**:
stav se přepne na `running` pod zámkem ještě před voláním.

### Stavy

| stav | význam |
|---|---|
| `waiting` | čeká na uživatele |
| `running` | schváleno, provádí se |
| `done` | provedeno, výsledek je uložený |
| `failed` | provedení skončilo chybou |
| `skipped` | předchozí úkon selhal |
| `denied` | uživatel zamítl, případně s důvodem |
| `expired` | nikdo se nevyjádřil včas |

**Stav, výsledek i text chyby se ukládají vždycky**, i když se na ně zrovna
nikdo neptá. Úkon se provede v požadavku uživatele, takže agent u toho není
a dozví se jen to, co je uložené. `done` nese odpověď datového API,
`failed` HTTP kód a hlášku, `skipped` id úkonu, který selhal, `denied`
důvod. Hláška z API jde uživateli i agentovi.

## Odpověď uživatele

Endpointy BFF. Přináší je MCP komponenta, projekt je nepíše:

| `function` | parametry |
|---|---|
| `waggle_agent_batch_ok` | `mcp_session`, `block`, `kind`, `steps`, `seq`, `auto`, `reason` |
| `waggle_agent_batch_deny` | `mcp_session`, `block`, `kind`, `steps`, `seq`, `reason` |
| `waggle_agent_session` | `mcp_session` — žije ještě sezení? |
| `waggle_agent_attach` | `waggle_caller`, nepovinně `mcp_session` — pošli znovu, co čeká |

`kind` je `view` (zelený) nebo `step` (červený). `steps` jsou `id` úkonů
oddělená čárkou, jen u `step`. `seq` je poslední
zpráva, o které se rozhodlo, jen u `view`. `auto=1` hlásí zobrazení bez
ptaní.

Jsou to endpointy jako každý jiný a platí pro ně
[šablona](07-aplikace.md). Podstatný je krok 4: **`mcp_session` musí patřit
sezení, které se ptá.** Jinak by šlo schvalovat cizí úkony.

U zeleného je to jen zpráva pro agenta, prohlížeč už vykreslil. U červeného
se tím úkon provede.

## Co vidí agent

Nástroje z anotací endpointů a dva společné:

| nástroj | co dělá |
|---|---|
| `waggle_block` | otevře blok: `name`, `description` |
| `waggle_wait_for_batch_status` | počká na rozhodnutí: `block`, `timeout` |

Když model blok neotevře, otevře ho server sám se jménem nástroje.

| nástroj vede na | agent dostane hned |
|---|---|
| datové API, čtení | JSON s daty |
| BFF, čtení | „sent", `block`, `mcp_session` |
| jakýkoli zápis | „waiting", `step`, `mcp_session` |

HTML agent nevidí nikdy. Data zná z datového API a obrazovku si z nich
neskládá.

`waggle_wait_for_batch_status` se vrátí, jakmile na uživatele nic nečeká,
nebo po `timeout`. Vrací stav bloku, důvod zamítnutí a u úkonů výsledek.

„Sent" znamená odesláno, ne zobrazeno. Když nikdo nemá otevřenou záložku,
zpráva propadne.

## Co musí umět endpoint

Příznaky `__agentic` a `__check_only`, anotace a doporučení pro návrh jsou
v [20 — Endpointy pro agenta](20-ai-endpointy.md).

## Co dělá MCP server s odpovědí BFF

1. **Chyba není obrazovka.** HTTP status 4xx a 5xx i příkaz `error` vrátí
   agentovi jako chybu nástroje. BFF hlásí vypršené sezení příkazem `error`
   **se statusem 200**, takže nestačí dívat se na status. Je-li to 401,
   pošle navíc zprávu `expired` a do konce `mcp_session` už nevolá nic.
2. **Nepovolené příkazy vyjme** — `session`, `history` a ostatní mimo sadu.
   Hlavně `session`: přeposlaný by uživatele odhlásil.
3. **Zbytek podepíše a pošle** jako jednu zprávu `cmds`.

## Doručení

* **Klíč** se odvodí jako `HMAC(tajemství, sezení)`. Tajemství je v konfiguraci
  BFF a MCP serveru, klient dostane odvozený klíč příkazem `subscribe`.
* **Dvě nastavení nginxu**, `nchan_subscribe_existing_channels_only`
  a `client_max_body_size`, umějí push tiše vypnout. Jak se to pozná, je ve
  [12 — Problémy](12-problemy.md).
* **Nová záložka nedostane nic staršího** (`first_message newest`).

## Stav na serveru

Zdroj pravdy je soubor na `mcp_session`, v adresáři z konfigurace MCP
serveru, **mimo docroot**, práva 0600. Obsahuje otisk sezení (ne sezení
samo), `seq`, bloky, úkony s parametry a výsledky. Přístup pod `flock`.

BFF a MCP server ho sdílejí, musí tedy běžet na témže stroji. Soubory
starší než den maže `cleaner.php`.

## Co tahle verze nedělá

* Přihlášení k MCP serveru jinak než platným sezením Waggle. Heslo, OAuth
  a úlohy z cronu přijdou později.
* Auditora. Pole `audit` je připravené, protokol se kvůli němu měnit
  nebude.
* Schvalování na jiném zařízení, než kde je otevřená záložka.
