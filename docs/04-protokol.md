# 04 — Protokol

## Obálka

Jedna dávka na řádek, formát **NDJSON**:

```
{"v":1,"cmds":[{"op":"html","sel":"main","content":"…"}]}
{"v":1,"cmds":[{"op":"html","sel":"top_frame","content":"…"}]}
```

`v` je verze protokolu. Obálka je objekt, aby do ní šlo přidat pole
(`req_id`, `trace`, `ts`) bez porušení kompatibility.

Prázdný řádek nebo řádek samých mezer klient **zahodí** — toho využívá
`fw_stream_start()`.

## Transporty

| transport | směr | `ctx.origin` |
|---|---|---|
| `fetch` POST, NDJSON odpověď | klient → server → klient | `response` |
| NDJSON stream (průběžný flush) | server → klient | `response` |
| `BroadcastChannel` | okno → okna | `broadcast` |
| SSE přes nchan | server → klient, asynchronně | `push` |
| `Fw.local()` | v rámci okna | `local` |

Klient posílá **vždy** POST. Server ale čte `$_REQUEST`, takže přijme
i GET — záměrně, kvůli projektům, které na BFF odkazují obyčejným odkazem
nebo ho volají `curl`em. Co nesmí do access logu (hesla, tokeny), patří
do těla POST nebo do hlavičky, nikdy do URL. Push je jen jednosměrný,
server → klient.

## Požadavek

`POST` na `Fw.cfg.bff`, tělo je `FormData` (takže `<input type=file>`
funguje zadarmo). Povinné pole `function`, zbytek jsou parametry.

| hlavička | význam |
|---|---|
| `X-App-Session` | token session; **nikdy** v URL |
| `X-App-Serial` | trvalá identifikace instalace v prohlížeči |

Klient přidává obě hlavičky i k fetchi fragmentů (`op: url`), takže na
serveru neexistuje žádné `append_session` a nikdy se neřeší `?` vs `&`.

Navíc se ke každému požadavku přidají `Fw.cfg.params` — v demu `skin`,
v reálném projektu tenant, jazyk nebo verze klienta.

## Cíl příkazu

`sel` je CSS selektor. Holé slovo (`[A-Za-z0-9_-]+`) se normalizuje na `#id`,
cokoli jiného jde přímo do `querySelectorAll`. Aplikuje se na **všechny**
shody; když selektor nenajde nic, je to varování v konzoli, ne chyba.

## Reference příkazů

Celá sada je **osmnáct příkazů** a vejde se na jednu obrazovku. Tohle
je ta tabulka, kterou si stačí vytisknout; podrobnosti jsou pod ní.

| op | pole | co dělá |
|---|---|---|
| `html` | `sel`, `content` | nahradí obsah prvku |
| `text` | `sel`, `content` | nahradí obsah **jako text**, značky se nevykreslí |
| `append` | `sel`, `content` | přidá na konec |
| `remove` | `sel` | odstraní prvek |
| `url` | `sel`, `url` | klient stáhne fragment a vloží ho |
| `attr` | `sel`, `name`, `value` | nastaví atribut; `null` ho smaže |
| `value` | `sel`, `value` | hodnota formulářového prvku |
| `class` | `sel`, `add[]`, `remove[]`, `toggle[]` | třídy prvku |
| `busy` | `sel`, `text`, `pct`, `state` | překryv „pracuji" nad prvkem |
| `notify` | `kind`, `message` | hlášení uživateli |
| `error` | `code`, `message` | totéž s `kind: error` a HTTP kódem |
| `debug` | `message`, `data` | do konzole, jen když `cfg.debug` |
| `session` | `value` | nastaví token; `null` = odhlášení |
| `history` | `url` | `pushState` |
| `call` | `fn`, `args[]` | zavolá funkci z `Fw.callable` |
| `subscribe` | `name`, `url`, `token`, `key` | otevře push kanál; `key` ověřuje podpis |
| `unsubscribe` | `name` | zavře kanál; bez `name` všechny |
| `ai_info` | `win`, `info` | co je v okně vidět, řečeno pro agenta ([18](18-chat.md)) |

Co v tabulce **není a nikdy nebude**: příkaz, který se odkazuje na
„prvek, který akci vyvolal", příkaz na vyhodnocení kódu a příkaz, který
by uměl číst DOM zpátky. Důvody jsou v [02 — Principy](02-principy.md).

### Obsah DOMu

| op | pole | co dělá |
|---|---|---|
| `html` | `sel`, `content` | nahradí obsah prvku |
| `text` | `sel`, `content` | nahradí obsah **jako text**, značky se nevykreslí |
| `append` | `sel`, `content` | přidá na konec |
| `remove` | `sel` | odstraní prvek |
| `url` | `sel`, `url` | klient stáhne fragment a vloží ho |

Adresa může být cokoli na témže původu — statický soubor i endpoint
s GET parametry. Hlavičky sezení se k ní posílají (viz výš), takže server
ví, kdo se ptá, a smí odpovědět podle toho.

Vyplatí se to ale jen u **velkého, veřejného a cache-ovatelného**
fragmentu, který umí obsloužit rovnou webserver. U obsahu závislého na
sezení se nic neušetří — statickým souborem být nemůže, takže se jen
zaplatí druhý round-trip navíc.
**Výchozí je vždy `html` — obsah jde po drátě v odpovědi.**

## Kdo smí co: příkazy podle transportu

Dávka dorazí čtyřmi cestami a každá je jinak důvěryhodná:

| transport | odkud | kdo do ní umí poslat |
|---|---|---|
| `response` | odpověď na náš požadavek | jen náš server |
| `local` | vlastní `Fw.broadcast(…, includeSelf)` | jen naše stránka |
| `push` | nchan | každý, kdo zná id kanálu |
| `broadcast` | `BroadcastChannel` | **každá stránka na témže originu** |

Klient proto nepustí z každé cesty všechno. Výchozí sada je v `Fw.access`,
rozšíření patří do `config.js` té instalace a píše se jako **rozdíl**, ne
jako celý seznam — jinak by příští vydání s novým příkazem zůstalo mimo.

```js
Fw.init({ bff: '…', access: { broadcast: ['value', 'text', 'class', 'notify', 'html'] } });
```

V nepodepsané sadě schválně **není `html`**: `innerHTML` sice nespustí
`<script>`, ale `<img src=x onerror=…>` ano. `html` přes push nebo
broadcast je tedy spuštění kódu, ne kreslení. Ze stejného důvodu tam není
`attr` (přepíše `href` odkazu) ani `url`, `call`, `session` a `subscribe`.

### Podepsaná dávka

Kdo potřebuje pushem posílat i `html`, dávku podepíše:

```php
fw_publish(STREAM_PUB_URL, $token, $cmds, 2.0, $klic);
```

Na drátě pak místo `cmds` přijde podepsaný řetězec:

```json
{"v":1,"sig":"<hmac-sha256 hex>","p":"[{\"op\":\"html\",…}]"}
```

Podepisuje se **přesně ten text, který se pošle**, a posílá se jako
řetězec. Kdyby se podepisovalo pole a klient si ho serializoval znovu,
rozešly by se `json_encode` a `JSON.stringify` a podpis by občas neseděl
bez zjevné příčiny.

**Klíč musí být něco jiného než token kanálu.** Token je zároveň jméno
kanálu, takže ho zná každý, kdo do něj smí publikovat — podepsat jím by
znamenalo napsat klíč na dveře, které jím zamykáme. Klíč jde ke klientovi
jedině příkazem `subscribe`, tedy odpovědí serveru, a kanálem nikdy
neprojde.

Ověřuje se HMAC-SHA256 přes WebCrypto. Bez `crypto.subtle` (tedy mimo
zabezpečený kontext) se neověřuje a dávka propadne na nepodepsanou sadu —
selhat se má zavřeně. Totéž, když klíč ke kanálu nedorazil.
Dávka, jejíž podpis ověřit jde a **nesedí**, se zahodí celá.

I podepsaná sada je **užší než `response`**: nejsou v ní `session`,
`call`, `url` ani `subscribe`. Push jde přes broker, takže odchycenou
dávku lze přehrát znovu; u kreslení je to neškodné, u `session` by to byla
podvržená session.

### Vlastnosti prvků

| op | pole | co dělá |
|---|---|---|
| `attr` | `sel`, `name`, `value` | nastaví atribut; `value: null` ho smaže |
| `value` | `sel`, `value` | hodnota formulářového prvku |
| `class` | `sel`, `add[]`, `remove[]`, `toggle[]` | třídy |

### Zaneprázdněno

| op | pole | co dělá |
|---|---|---|
| `busy` | `sel`, `text`, `pct`, `state` | překryv „pracuji" nad prvkem |

`state` chybí = běží, `done` = zeleně potvrdí a za 0,7 s zmizí,
`off` = okamžitě pryč. `pct` chybí = kolečko, `pct` je číslo 0–100 = pruh.

```json
{"op":"busy","sel":"main","text":"Připravuji…"}
{"op":"busy","sel":"main","text":"Počítám…","pct":40}
{"op":"busy","sel":"main","state":"done","text":"Hotovo"}
```

Kolečko a pruh **nejsou dva typy**. Jde začít bez `pct`, dokud není známo,
kolik toho bude, a přepnout na procenta ve chvíli, kdy to je jasné.

Tři pravidla, která drží framework, aby je nemusel řešit server:

1. **Jedno okno = jeden překryv.** Volající proto může posílat
   „připravuji / počítám / dokončuji" za sebou bez jakéhokoli stavu
   na klientovi.
2. **Cokoli jiného, co do toho okna přijde, překryv sundá.** Není proto
   nutné posílat `state: off` na šťastné cestě — překryv zmizí ve chvíli,
   kdy dorazí výsledek. Hlídá se to v dispatcheru, ne v operaci.
3. **Prvních 300 ms se nekreslí nic.** Operace, která doběhne dřív,
   neukáže vůbec nic. Záblesk působí pomaleji než ticho.

U prvku vyššího než obrazovka se obsah překryvu **nekreslí do jeho
geometrického středu** — ten by byl klidně mimo výřez a uživatel by koukal
na rozostřenou plochu bez jediné informace. Obsah sedí ve vnitřním pásu
`.fw-busy-in` s `position: sticky`, takže ho prohlížeč sám drží ve viditelné
části a zároveň nepustí mimo překryv. Žádné měření scrollu, žádný listener
na resize; u krátkého prvku se nic nemění.

Vzhled se mění přepsáním `Fw.busyRender(host, box, stav)`, stejně jako
u `notify`. Pokud si vlastní vykreslení napíšeš, **nech obsah uvnitř
`.fw-busy-in`** — jinak o tohle chování přijdeš. Řadič `Fw.busy()` se nepřepisuje — je v něm právě to
účetnictví z bodů 1 až 3.

**Poslaný ve stejné dávce jako pomalá práce je k ničemu**, protože dávka
dorazí až s výsledkem. Musí jít napřed: streamem, nebo pushem. Viz
[11 — Nasazení](11-nasazeni.md).

Pro pouhé „čekej, pracuje se" ale server vůbec nepotřebuješ — na to je
atribut `data-busy`, viz [05 — Klient](05-klient.md). Operaci `busy` posílej
tehdy, když máš co říct: procenta, fázi, počet. To je informace, kterou zná
jen server.

### Hlášení

| op | pole | co dělá |
|---|---|---|
| `notify` | `kind`, `message` | hlášení uživateli; `kind` = `success`, `info`, `warning`, `error` |
| `error` | `code`, `message` | totéž s `kind: error` a HTTP kódem |
| `debug` | `message`, `data` | do konzole, jen když `cfg.debug` |

Hlášení o výsledku operace **nepatří do stránky**. Uložení se ohlásí
`notify` a do `main` se rovnou vykreslí to, co má uživatel vidět dál —
typicky seznam, ze kterého přišel. Odpadne tím mezistránka „uloženo",
na kterou stejně nikdo nechce klikat:

```json
{"op":"notify","kind":"success","message":"Alias byl uložen."}
{"op":"html","sel":"main","content":"…seznam…"}
{"op":"history","url":"#?function=page_hosting_aliases"}
```

### Stav a řízení

| op | pole | co dělá |
|---|---|---|
| `session` | `value` | nastaví token; `null` = odhlášení |
| `history` | `url` | `pushState` adresy obrazovky; Zpět pošle tuhle adresu; po submitu formuláře se ignoruje |
| `call` | `fn`, `args[]` | zavolá funkci z `Fw.callable` |
| `subscribe` | `name`, `url`, `token`, `key` | otevře push kanál; `key` ověřuje podpis |
| `unsubscribe` | `name` | zavře kanál; bez `name` všechny |

### Vlastní operace

Projekt si přidá svoje přes `Fw.register('jmeno', fn)`. Registr je jediné
místo, kde se rozhoduje, co který `op` dělá — jádro se nemění.

```js
Fw.register('sync_note', function (cmd, ctx) {
    document.getElementById('sync_note').textContent =
        ctx.origin === 'broadcast' ? 'z jiného okna' : 'tady';
});
```

## Pořadí a atomicita

Příkazy se aplikují **striktně v pořadí pole**, sekvenčně, s `await`.
Proto musí `session` stát před příkazy, které spouštějí požadavek.

## Chyby

| kdy | jak |
|---|---|
| před prvním bajtem | HTTP status (400/401/403/404/500) **a** tělo s `op:"error"` |
| po prvním bajtu | jen příkaz `op:"error"` |

Klient obojí zpracuje stejnou cestou. Neúspěšné přihlášení **není chyba
protokolu** — je to normální stav aplikace, tedy HTTP 200 a překreslený
formulář.

## Ve fragmentech nesmí být `<script>`

`innerHTML` skripty neprovede. Na spuštění kódu je příkaz `call`, poslaný
**za** příkazem `html`. Je to zároveň přívětivější vůči CSP.

## Verzování

Nová operace = zpětně kompatibilní změna; starý klient ji ohlásí jako
neznámou a pokračuje. Změna významu existující operace = zvýšení `v`.
