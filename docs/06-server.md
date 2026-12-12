# 06 — Server (`fw.inc` + `io.inc`)

Dva soubory. Neřeší databázi, šablony ani autentizaci — to je věc projektu.

`io.inc` je hygiena vstupu a výstupu a **o protokolu neví nic**: čtení
z požadavku, escapování do HTML, kódování JSON. `fw.inc` je Waggle a
`io.inc` si načítá sám, takže musí ležet vedle něj.

To rozdělení není úklid. Třívrstvá aplikace má datové API, které
protokol mezi BFF a prohlížečem načítat nemá — ale tutéž hygienu vstupů
potřebuje úplně stejně. Dřív si ji každá vrstva psala znovu a dvě kopie
téhož se dřív nebo později rozejdou. Vstupy jsou to poslední, co se smí
rozejít.

**Nikdy obojí v jednom procesu.** `fw.inc` už `io.inc` obsahuje; načíst
k tomu `io.inc` ještě jednou znamená dvojí deklaraci a fatální chybu
před prvním řádkem endpointu. Hlídá to `tools/fwdeploy.sh`.

AI z vydání 2.0 (agent, MCP server, chat) leží vedle knihovny ve
volitelných souborech, [15 — AI v aplikaci](15-ai-prehled.md). Hotové
stavební díly — šablony pro rozjezd, komponenty — se chystají odděleně,
[14 — Co je v plánu](14-plan.md). Na hranici knihovny to nic nemění: jsou
to příklady a nástroje, ne závislosti.

## Start

```php
require __DIR__ . '/config.inc';   // přebije výchozí hodnoty frameworku
require __DIR__ . '/../fw.inc';    // io.inc si natáhne sám
fw_boot();
```

Vrstva bez protokolu — datové API, cronjob, cokoli, co jen potřebuje
bezpečně přečíst vstup — si načte jen `io.inc` a `fw_boot()` nevolá:

```php
require __DIR__ . '/io.inc';
```

`fw_boot()` vypne `display_errors` (notice uprostřed odpovědi by rozbil
NDJSON), zahodí implicitní buffer PHP-FPM, otevře vlastní záchytný buffer,
zaregistruje shutdown handler a odbaví CORS preflight.

## Vstupy

Framework garantuje **tři věci a nic víc**: skalární string omezené délky
bez NUL bajtu.

```php
$a  = in_str('nazev', 128);     // string, ořezaný, bez NUL
$n  = in_int('pocet');      // int — číslo nejde nikam injektovat
$f  = in_float('cena');
$s  = in_header('X-App-Session');   // token sezení
$i  = in_header('X-App-Serial');    // identifikace instalace v prohlížeči

is_word($function)           // ^[A-Za-z0-9_-]+$ přes strspn (41 ns)
```

**Úmluva o jménech.** `in_*` **čte** z požadavku — `in_str`, `in_int`,
`in_float`, `in_rows`, `in_header`. `is_*` **nečte nic**, jen odpovídá ano/ne
nad hodnotou, kterou už držíš — dnes jediné `is_word()`. Na tom rozdílu se
dá naletět: `is_word('op')` vypadá jako getter a přitom jen potvrdí, že
slovo „op" je slovo.

Stejná jména používá i datové API v `examples/library`, které `fw.inc`
schválně nenačítá — aby se ta sada učila jednou. Pozor ale, že jsou to pak
**dvě definice týchž jmen**: v jednom procesu smí být jen jedna, jinak PHP
spadne na dvojí deklaraci. Hlídá to `fwdeploy.sh`, viz
[12 — Problémy](12-problemy.md).

Původní `req()`, `req_int()`, `req_float()`, `req_rows()` a `req_header()`
zůstávají jako aliasy a v protokolu v1 se neodeberou — visí na nich stovky
volání v existujících projektech. V novém kódu piš `in_*`.

Ořez je na bajty, ale **nikdy doprostřed znaku**. Prosté `substr()` umí
strop trefit mezi dva bajty jednoho „ž"; výsledek pak není platné UTF-8,
`json_encode()` vrátí `false` a klientovi odejde prázdná odpověď s HTTP
200 — ani chyba, ani data. `FW_MAXLEN` je přitom strop tvrdý: kdo si
řekne o víc, dostane `FW_MAXLEN`.

`in_str()` vrátí prázdný string, když přijde pole (`?x[]=1`) — bez toho by
na PHP 8 spadl jakýkoli endpoint na `TypeError`.

Klient posílá dvě hlavičky a je dobré je nezaměňovat. **`X-App-Session`**
je token sezení: server ho mění příkazem `session` a je to ta věc, která
rozhoduje o přihlášení. **`X-App-Serial`** je trvalá identifikace
instalace v prohlížeči — přežije odhlášení i zavření okna a slouží
k tomu, aby šlo poznat, že požadavek přišel z téhož zařízení. Obě jsou
vstup od klienta jako každý jiný, takže žádná z nich sama o sobě nic
nedokazuje; jak se z nich dělá důvěra, je v
[10 — Bezpečnost](10-bezpecnost.md).

Tabulkové formuláře posílají `fd[i][sloupec]`, což skalární getter nepustí.
Na ně je `in_rows()`, který propustí jen dvojúrovňové pole skalárů
s omezením počtu řádků i délky hodnot:

```php
foreach (in_rows('fd', 500) as $i => $row) {
    $id  = intval($row['id'] ?? 0);
    $txt = db_esc($row['name'] ?? '');
}
```

Žádná regulární výrazy, žádné rozšíření, žádná modifikace dat kromě
ořezu délky a odstranění NUL.

## Odpověď

```php
send_answer(['op' => 'html', 'sel' => 'main', 'content' => $html]);
send_answer([ ... , ... ]);     // i pole příkazů
finish_answer();                // odešle; volá se i automaticky na konci
```

`send_answer()` **jen řadí do fronty**. Odpověď je proto atomická: dokud
nedoběhne skript, neodešel ani bajt.

## Chyby

```php
throw_http_error(400, 'Název je povinný');
```

Před prvním bajtem nastaví HTTP status a pošle `op:"error"`. Po prvním
bajtu pošle jen příkaz. Shutdown handler chytí i fatální chyby a promění
je v `op:"error"` s kódem 500 — NDJSON zůstane celistvé.

Při `FW_DEBUG` hláška obsahuje soubor a řádek. **Na produkci vypnout.**

## Přímé servírování stránek

Pro migraci starých souborů, které jen něco vypíšou:

```php
start_direct_answer(['sel' => 'main']);   // od teď se výstup zachytává
require "$PAGES/$function.inc";           // původní soubor beze změny
finish_direct_answer();                   // buffer -> příkaz html
```

## Hluboké odkazy

Klient posílá při startu vždy `index`. Po reloadu (`restore`) nebo s odkazem
zvenku (`deepLinks`) k němu přiloží parametr `fw_route` s adresou obrazovky
(`function=books&q=x`). Odkaz zvenku napíše kdokoli, takže se otevře jen
obrazovka, kterou BFF **výslovně vyjmenuje**:

```php
if ($function === 'index' && ($r = fw_route(['books', 'genres', 'rentals']))) {
    [$function, $p] = $r;
    $_REQUEST += $p;     // skutečný požadavek vyhrává
}
```

Parametry z odkazu se jen **doplní** — co poslal klient sám (`Fw.init`
`params`: skin, jazyk, tenant), odkaz nepřepíše. `fw_route()` z odkazu bere
jen obyčejné hodnoty, žádná vnořená pole.

`fw_route()` vrátí `[funkce, parametry]`, nebo `null`, když odkaz chybí nebo
míří mimo seznam — pak se pokračuje úvodní obrazovkou. Akce (`do_delete`)
do seznamu nepatří nikdy: odkaz zvenku by ji provedl jménem toho, kdo na něj
klikl. Server bez seznamu `fw_route` prostě nečte a chová se jako dřív.

Obrazovka otevřená takhle přichází **místo `index`**, tedy na prázdnou
stránku: musí nakreslit i menu, lištu a přihlásit push, ne jen `#main`.
Knihovna to řeší příznakem, který `main_only()` přepne na celý rámec.

## Stream

```php
fw_stream_start();                 // prorazí buffer webserveru
foreach (...) {
    send_answer($cmds);
    flush_answer();                // odešle frontu hned
    if (connection_aborted()) exit;
    usleep(100000);
}
```

`flush_answer()` protlačí **všechny** úrovně output bufferu. Bez toho by
dávka jen spadla do implicitního 4 kB bufferu PHP-FPM.

`fw_stream_start()` pošle 8 kB mezer, které klient zahodí. Pomáhá u proxy,
které flushují po naplnění bufferu; na Apache s `mod_proxy_fcgi` **nepomůže**
— viz [12 — Problémy](12-problemy.md).

Stream drží proces webserveru po celou dobu. U čehokoli delšího než pár
sekund je lepší push.

## Zaneprázdněno

```php
fw_busy('#seznam', 'Kompletuji data…');        // kolečko
fw_busy('#seznam', 'Zpracovávám…', 40);        // pruh na 40 %
fw_busy_done('#seznam');                       // "Done" zeleně a za 0,7 s pryč
fw_busy_off('#seznam');                        // okamžitě pryč
```

Jsou to jen stavitelé příkazu — samy nic neodesílají. Užitečné jsou
teprve tehdy, když se dostanou ke klientovi **dřív** než výsledek, tedy
poslané asynchronně: streamem, nebo pushem. Ve stejné dávce jako pomalá
práce nedělají nic, protože ta dávka dorazí až s ní.

Psaní to zjednodušuje víc, než se zdá, a to kvůli dvěma věcem, které
hlídá framework:

* **Do jednoho cíle se dá posílat opakovaně.** „Připravuji…",
  „Počítám… 40 %", „Dokončuji…" jsou tři obyčejná volání za sebou.
  Nevzniknou tři překryvy, ten jeden se jen aktualizuje, a volající si
  nemusí pamatovat, jestli už nějaký visí.
* **Uklidí se sám.** Jakmile do téhož okna dorazí výsledek, framework
  překryv sundá. Na šťastné cestě proto `fw_busy_off()` posílat
  netřeba — a hlavně se nemůže stát, že po chybě někde zůstane viset
  kolečko, protože se zapomnělo na úklid.

Chování překryvu do detailu popisuje [04 — Protokol](04-protokol.md).

## Push

```php
fw_publish(STREAM_PUB_URL, $token, $cmds);   // false = broker neběží
```

Krátký POST na localhost, žádný trvale běžící PHP proces. Návratovou
hodnotu má smysl testovat hned na začátku, dokud lze ještě vrátit
poctivý HTTP status.

**Jak se to dostane do prohlížeče.** Klient má otevřené spojení
**SSE** — *Server-Sent Events*, standardní část prohlížeče
(`EventSource`). Je to jednosměrný kanál server → klient přes obyčejné
HTTP, které zůstane otevřené a po kterém server posílá zprávy, kdy se
mu zachce. Proti WebSocketu je jednodušší: nemá vlastní protokol ani
handshake, prochází proxy jako běžný požadavek a **prohlížeč se po
výpadku sám znovu připojí** a přes `Last-Event-ID` si vyzvedne, co mu
uteklo. Oproti pollingu odpadá dotazování naprázdno.

Jednosměrnost nevadí, protože opačný směr už máme: klient se ptá
obyčejným požadavkem. Waggle tak potřebuje jen to, co SSE nabízí.

Ten kanál nedrží PHP, ale nchan v nginxu. PHP do něj jen krátce
publikuje a skončí, takže nedrží žádné spojení a neobsazuje worker
Apache. Nastavení je v [11 — Nasazení](11-nasazeni.md).

## Konfigurace

Framework používá `defined() || define()`, takže projekt přebije výchozí
hodnoty tím, že si je nadefinuje **před** načtením `fw.inc`:

| konstanta | výchozí | význam |
|---|---|---|
| `FW_V` | `1` | verze protokolu |
| `FW_MAXLEN` | `65536` | **tvrdý** strop délky pole; `in_str()` si o víc říct nemůže |
| `FW_CORS` | `''` | `''` žádné CORS (stejný původ), `'*'` odrazí jakýkoli Origin, nebo seznam adres oddělený čárkami |
| `FW_DEBUG` | `false` | chybová hláška prozradí cesty |
| `FW_STREAM_PAD` | `8192` | výplň pro `fw_stream_start()` |

## Jazyk

Hlášky pro uživatele jsou v kódu anglicky a samy jsou klíčem překladu.
`fw_t()` v `io.inc` je přeloží podle `$GLOBALS['FW_TEXTS'][jazyk]`. Všechny
jazyky jsou v jednom souboru `fw-texts.inc`, načteném **za** `fw.inc`:

```php
require __DIR__ . '/fw.inc';
require __DIR__ . '/fw-texts.inc';  // bez něj anglicky
fw_boot();                          // jazyk vezme z parametru fw_lang

fw_busy_done('#seznam');            // "Done" / "Hotovo"
throw_http_error(400, fw_t('Message is too long'));
fw_t('Done, steps: {n}.', ['n' => 3]);
$GLOBALS['FW_TEXTS']['cs']['Book saved.'] = 'Kniha uložena.';   // texty projektu
```

Jazyk vybírá `fw_lang()`. `fw_boot()` ho nastaví z parametru `fw_lang`,
který posílá klient ([05](05-klient.md#jazyk)); `cs-CZ` se zkrátí na `cs`
a cokoli jiného než písmena se zahodí. Projekt ho smí po `fw_boot()`
přepsat, třeba z profilu uživatele: `fw_lang($me['us_lang'])`. To se hodí
i kvůli agentovi — MCP server volá BFF bez `fw_lang`, takže obrazovky od
agenta jinak mluví výchozím jazykem.

Položky projektu vyhrávají nad knihovnou, ať jsou nastavené před
`fw-texts.inc`, nebo po něm. Chybějící překlad zůstane anglicky. Texty
pro model (popisy nástrojů, chyby validace v MCP) se nepřekládají —
model čte anglicky nejlíp.

## Přehled API

| | |
|---|---|
| `fw_boot()` | inicializace, první řádek endpointu |
| `in_str()`, `in_int()`, `in_float()`, `in_rows()`, `in_header()`, `is_word()` | vstupy — **`io.inc`** |
| `esc()`, `json_text()` | výstup — **`io.inc`** |
| `fw_t()`, `fw_lang()` | překlad hlášek pro uživatele, viz [Jazyk](#jazyk) — **`io.inc`** |
| `req()`, `req_int()`, `req_float()`, `req_rows()`, `req_header()` | **zastaralé** aliasy z 1.4.0 a starších |
| `send_answer()`, `flush_answer()`, `finish_answer()` | odpověď |
| `throw_http_error()` | chyba |
| `start_direct_answer()`, `finish_direct_answer()` | zachytávání výstupu |
| `fw_stream_start()` | zahájení streamu |
| `fw_busy()`, `fw_busy_done()`, `fw_busy_off()` | překryv „pracuji" |
| `fw_publish()` | publikace do push kanálu |
| `fw_publish()` od agenta | při `__agentic=1` nic nepošle, pokud poslední parametr není `true` ([15](15-ai-prehled.md)) |
| `fw_publish_agent()` | zpráva agenta, vždy podepsaná ([16](16-agent-protokol.md)) |
| `fw_ai_info($info, $win)` | příkaz `ai_info`: co má uživatel před sebou ([18](18-chat.md)) |
| `in_agentic()`, `in_check_only()` | příznaky od agenta — **`io.inc`** |
| `in_has()`, `in_ids()` | přišel parametr? seznam id „12,5,907" ([15](15-ai-prehled.md)) — **`io.inc`** |
| `fw_route()` | hluboký odkaz jen na vyjmenované obrazovky |
