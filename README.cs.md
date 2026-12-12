# Waggle

> Let's say adieu to the overlayered, fat and slow balls of dirt called
> high-level frameworks — and open a new era: agentic coding, top speed,
> safe and simple apps. Apps where data flows in parallel, asynchronous
> motion, like bees in a waggle dance.

Vydání **2.0.0**, protokol **v1**, zprávy agenta **v2**.

*English: [README.md](README.md)*

## Proč vznikl

* **Nemám rád výsledky, které z projektů udělají frameworky typu
  Symfony.** Naházíte do projektu všechny bundly, které byste mohli
  potřebovat, a pak po každém kliknutí několik vteřin čekáte.
  Ze zamrzlého prohlížeče vypadne pět položek, ta hledaná mezi nimi
  není, kliknete na další stránku a čekáte zas. Upravíte filtr
  a čekáte znovu.

* **Pamatuju dobu, kdy se do prohlížeče natáhlo tisíc položek za půl
  vteřiny.** Stačilo k tomu SQL, Redis a pár dalších zdrojů dat. Tu
  dobu chci zpátky.

* **Nemám rád ani mnoho vrstev v kódu.** Za o třicet procent lepší
  přehlednost se platí třeba Twigem — mezivrstvou, kterou stejně
  generujete z vrstev nad ní. Je hloupé nechat interpretovaný jazyk,
  PHP nebo Python, generovat tutéž stránku dvakrát: dnes, zítra,
  tisíckrát denně, stejně tak za rok. Pak se přidá ORM, navržené pro
  situaci, kdy jsou všechna data z mnoha zdrojů na jednom místě. Jaký
  to skvělý nápad. A i když pominu, kolikrát se ta data musí
  interpretovaným jazykem překopírovat, za ten výkřik techniky stejně
  zaplatíte horší optimalizací dotazů. U většího projektu navíc
  zjistíte, že část operací je nepoužitelná a ORM stejně musíte
  obcházet — čímž dokonale obejdete i jeho smysl. A když se rozhodnete
  vyměnit MySQL za PostgreSQL, ukáže se, že to nejde, a vzdáte to.

  Mají i výhody: větší bezpečnost a odolnost proti chybám v kódu —
  nestane se tak snadno, že zapomenete `WHERE`. Proto i nadále patří
  tam, kde se pracuje s penězi a přesnými transakcemi. Jenže
  v průměrném systému je osmdesát procent agend nad jedinou tabulkou.

* **Agentické kódování to staví do úplně jiného světla.** Pravidla pro
  týmovou práci patří do projektových a firemních skillů; technologie
  na jejich vynucení není potřeba. Kdo na vrstvách trvá, narazí na
  limit tokenů desetkrát dřív, zatímco na jedné úrovni se dá pracovat
  stylem **jeden prompt = jedna nová vlastnost**. Kdo mi nevěří, ať si
  tenhle soubor otevře za dva roky.

Proto předkládám Waggle: jednoduchý asynchronní framework prakticky bez
závislostí, zaměřený na dvě věci.

* Rychlé a bezpečné agentické kódování stylem jeden prompt = jedna nová
  vlastnost.
* Snadný převod starých systémů, které při každém kliknutí reloadovaly
  celou stránku — a to zase agentem.

## Proč Waggle

Waggle je systém asynchronních včeliček. Nezávisle na sobě létají z úlu
na pastvu, vracejí se a tančí svůj waggle. Ten tanec **je** ten příkaz
— směr, vzdálenost, cíl — a dohromady z nich vzniká celek. Včely se
neptají jedna druhé a nečekají na sebe. Dostanou instrukci a jednají.

Vstup do úlu je přitom pevně bráněn a žádná cizí včela neprojde.

Přesně tohle dělá Waggle mezi serverem a prohlížečem.

## Jak to funguje

Tenký klient má HTML a CSS šablony, bootstrap v JavaScriptu a svůj kód.
Povinné to není, ale většině firemních aplikací vyhoví základní
rozdělení na **levé menu, horní rám a hlavní okno**.

Klient posílá požadavky. Server posílá **příkazy** a s nimi hotové kusy
co nejabstraktnějšího HTML. (Vím, že se leckomu při téhle větě otevírá
kudla v kapse. Vydržte — důležitý je účel, bezpečnost a funkce, ne
ideály.) Klient ty příkazy aplikuje na DOM.

Žádný build step, žádné závislosti, žádný SPA router, žádný Vue ani
React.

Referenční implementaci serveru přikládám v PHP, ale nic nebrání
přepsat ji jedním promptem do Pythonu nebo čehokoli dalšího — definicí
je [protokol](docs/04-protokol.md), ne ten soubor. A možné je to jen
díky té jednoduchosti: minimu vrstev a nezávislosti na milionu
nástrojů.

## ORM a další vrstvy nahrazují skilly

Stojí to na několika pravidlech.

**Frontend** je o volbě šablony: AdminLTE, Tabler, CoreUI. V příkladech
je i varianta na čistém HTML a CSS.

**Backend for frontend** je o stavovém modelu aplikace, session,
oprávněních první vrstvy a o kódu. Platí pro něj tohle:

* Je to jeden nebo několik API modulů na serveru či v cloudu, vhodně
  rozdělených — `auth/…`, `user/…`.
* Každý modul je „jeden velký switch" s endpointy: `auth/login`,
  `auth/change_password`, `my_agenda/dashboard`.
* **Každý endpoint musí řešit bezpečnost v tomhle pořadí.** Není to
  doporučení, je to podmínka — viz [07 — Aplikace](docs/07-aplikace.md)
  a [10 — Bezpečnost](docs/10-bezpecnost.md):

    1. **Import vstupů.** První řádky obalí všechno, co přišlo zvenčí:
       `in_str()`, `in_int()`, `in_float()`.
    2. **Sémantika.** Levné kontroly bez sahání do databáze:
       `if (!$id) throw_http_error(400, 'Chybí id');`
    3. **Session**, tedy autentizace — pokud ji modul neřeší globálně:
       `if ($user === null) throw_http_error(401, 'Nejste přihlášen');`
       Tohle pořadí mimochodem lépe chrání proti primitivnímu DDoS:
       útočník se nedostane k ničemu drahému.
    4. **Oprávnění k endpointu:**
       `if (!acl_check($user, 'delete_users')) throw_http_error(403, 'Nemáte oprávnění');`
    5. **Vlastní práce.** Přečte data, udělá, co má. V třívrstvém modelu
       volá datové API, které má vlastní kontrolu oprávnění.
       Ve dvouvrstvém vám stačí SQL, Redis, InfluxDB a další místa, kde
       data leží. Na vznosné ideály máte agenty, ne ORM.

* Ve **třívrstvém** modelu pracuje třetí vrstva stejně. Liší se jen
  tím, že vrací atomická čistá data, jak se na API sluší, a může být
  společná i pro jiné klienty — třeba aplikace pro Android a iOS.
  Nemívá stavový model a neřeší HTML fragmenty. Klidně to může být
  existující API. Ale kdo Waggle napojí na líné endpointy od Symfony,
  jde z deště pod okap.
* Často dostávám dotaz na **jemné škálování oprávnění v odpovědi**.
  Není to problém:

  ```php
  if (!acl_check($user, 'money_boss')) unset($result['real_expenses']);

  foreach ($polozky as $p) {
      if (!$p['confirmed'] && !acl_check($user, 'see_unconfirmed')) continue;
      $result[] = $p;
  }
  ```

* Kde datové API vrací datový JSON, tam BFF vrací
  **sadu příkazů Waggle**.
* Sada příkazů je jedna nebo víc instrukcí typu „do hlavního okna dej
  podokna `goods_filter` a `goods_results`". Vyvolá ji třeba kliknutí
  na položku menu, která pošle do BFF `get_goods`; odpovědí je ta sada.
* Na úrovni frameworku je podporovaná operace
  [`busy`](docs/04-protokol.md), takže jde triviálně zobrazit
  „analyzuji… 10 %" a pak poslat data. Překryv framework uklidí sám,
  jakmile do téhož okna dorazí výsledek.

## Tři vrstvy

Repozitář má tři vrstvy, které se chovají úplně jinak. Než z něj začneš
něco brát, koukni, do které patří — ušetří to spoustu zbytečných otázek.

| vrstva | co to je | jak často se bere |
|---|---|---|
| **knihovna** | `io.inc`, `fw.inc`, `fw.js`; volitelně AI: `fw-agent.js`, `fw-chat.*`, `mcp/fw-mcp.inc` | **průběžně**, skriptem `tools/fwdeploy.sh` |
| **kostra** | `examples/library/*` nebo `examples/basic_demo/bff/{index.php,config.inc,inc/*}` | **jednou** při zrodu projektu, pak se rozchází |
| **dema** | `examples/basic_demo/bff/pages/*`, `examples/basic_demo/app/*`, `examples/basic_demo/app-adminlte/*` | **nikdy** — jen se čtou |

**Knihovna jsou tři soubory.** V reálném projektu je to zlomek celku:
`fw.inc` (protokol) 16 kB, `io.inc` (hygiena vstupu a výstupu) 11 kB,
`fw.js` 48 kB proti megabajtům šablony. Nikdy se needitují v projektu —
každá změna patří do nové verze Waggle.

`fw.inc` si `io.inc` načítá sám a musí ležet **vedle** něj; rozváží je
`fwdeploy.sh` společně. Vrstva, která o protokolu vědět nemá — typicky
datové API třívrstvé aplikace — si načte jen `io.inc`. Nikdy obojí
v jednom procesu: sdílejí jména a PHP spadne na dvojí deklaraci.

**Kostra se rozchází schválně.** Dispatcher demo BFF má 13 kB,
dispatcher knihovny 33 kB; každý projekt si ho upraví po svém.

**Dema jsou referenční text, `library` je startovací balík.**
`examples/basic_demo/app` a `examples/basic_demo/app-adminlte` jsou tatáž aplikace jednou na
holém HTML a jednou na AdminLTE — jsou tu, aby bylo vidět, že markup je
jediné, co se mezi nimi liší. `examples/library` je něco jiného: celá
třívrstvá aplikace s instalákem, ze které se **začíná nový projekt**.

```
fw.js       knihovna, klient
fw.inc      knihovna, server — protokol Waggle (referenční implementace v PHP)
io.inc      knihovna, server — hygiena vstupu a výstupu, o protokolu neví
fw-agent.js volitelné, klient — potvrzování zpráv agenta (docs/16)
fw-chat.js  volitelné, klient — chat s agentem (docs/18)
fw-chat.inc volitelné, BFF — chat s agentem (docs/18)
mcp/        volitelné, MCP server (docs/17)
fw-texts.js  volitelné, klient — texty v dalších jazycích (docs/05)
fw-texts.inc volitelné, server — texty v dalších jazycích (docs/06)
tests/      testy klienta
examples/
  basic_demo/
    bff/          demo BFF — jeden dispatcher, dvě sady fragmentů
    app/          demo BEZ AdminLTE — holé HTML a vlastní CSS
    app-adminlte/ demo S AdminLTE 4 — týž kód, jiný markup
  library/        KOSTRA: frontend + BFF + datové API, MySQL, instalák
  async_sender/   odesílač dávky do prohlížeče mimo HTTP odpověď (cron, démon)
docs/       dokumentace česky, 20 kapitol; docs/en/ anglicky
doc/        generátor prohlížitelné dokumentace
tools/      rozvoz knihovny do projektů
.claude/    skilly pro práci s Waggle
LICENSE     Apache License 2.0, plné znění
NOTICE      copyright a licence přibaleného cizího kódu
nginx-nchan.conf.example
```

Dema si vystačí se samotným PHP. `examples/library` potřebuje MySQL a má
vlastní [README](examples/library/README.md) — začni tam, pokud stavíš
něco nového.

## Rychlý start

```html
<div id="left_menu"></div><div id="top_frame"></div><div id="main"></div>
<script src="../fw.js"></script>
<script src="app.js"></script>   <!-- Fw.init({ bff: '../bff/' }); -->
```

`Fw.init()` patří do souboru, ne do `<script>` v HTML — jinak nepůjde
přísná CSP (`script-src 'self'`), viz [11 — Nasazení](docs/11-nasazeni.md).

```php
require __DIR__ . '/config.inc';
require __DIR__ . '/../fw.inc';
fw_boot();

send_answer([
    ['op' => 'html', 'sel' => 'main',      'content' => '<h1>Ahoj</h1>'],
    ['op' => 'html', 'sel' => 'top_frame', 'content' => 'Přihlášen'],
]);
finish_answer();
```

Odkaz, který to zavolá bez reloadu stránky:

```html
<a href="#?function=index&id=42" data-fw>Detail</a>
```

## Dva příklady, jedno BFF

`examples/basic_demo/app/` a `examples/basic_demo/app-adminlte/` jsou tatáž aplikace. Jedna na
holém HTML, druhá na AdminLTE 4. Jedou přes **jedno** `examples/basic_demo/bff/` a
liší se **výhradně markupem fragmentů** — endpointy, session ani protokol se neliší ani o řádek.

Skin posílá aplikace v každém požadavku:

```js
Fw.init({ bff: '../bff/', params: { skin: 'lte' } });
```

```php
$skin  = in_str('skin', 8) === 'lte' ? 'lte' : 'plain';
$PAGES = __DIR__ . '/pages/' . $skin;
```

Proto jde přidat třetí skin bez jediného zásahu do logiky. Je to zároveň
odpověď na otázku „musím kvůli frameworku používat AdminLTE" — nemusí se
používat vůbec nic.

Přihlášení do dem: `tomas` / `password`. Před ostrým nasazením změň
`AUTH_SECRET` v `examples/basic_demo/bff/config.inc` a `FW_DEBUG` přepni na `false` —
s `true` chybová hláška prozradí cesty na disku.

## Dokumentace

Prohlížitelná verze: **[`doc/cs.html`](doc/cs.html)** — jedna stránka, generuje
se z `docs/*.md` příkazem `php doc/build.php`. Anglická verze je
[`doc/index.html`](doc/index.html) z `docs/en/*.md`; obě mají tytéž
kapitoly a nadpisy a generátor to hlídá.

| | |
|---|---|
| [01 — Motivace a cíle](docs/01-motivace.md) | proč vznikl, čemu se vyhýbá, vztah k ORM a generovanému kódu |
| [02 — Principy](docs/02-principy.md) | dvanáct pravidel, na kterých celý návrh stojí |
| [03 — Slovníček](docs/03-slovnicek.md) | **frontend, BFF, datové API** — jedno jméno pro jednu věc |
| [04 — Protokol](docs/04-protokol.md) | obálka, transporty, úplná reference příkazů |
| [05 — Klient](docs/05-klient.md) | `fw.js` — API, události, transporty, hooky |
| [06 — Server](docs/06-server.md) | `fw.inc` + `io.inc` — vstupy, fronta odpovědí, chyby, stream, push |
| [07 — Aplikace](docs/07-aplikace.md) | struktura demo BFF, **šablona endpointu**, skiny |
| [08 — Integrace](docs/08-integrace.md) | AdminLTE a obecný postup pro jakoukoli šablonu |
| [09 — Migrace](docs/09-migrace.md) | kuchařka pro převod starého projektu |
| [10 — Bezpečnost](docs/10-bezpecnost.md) | vstupy, escapování, cesty, tokeny, oprávnění |
| [11 — Nasazení](docs/11-nasazeni.md) | Apache, nginx, nchan, produkční checklist |
| [12 — Problémy](docs/12-problemy.md) | pasti, na které jsme narazili, a jak je poznat |
| [13 — Nový projekt](docs/13-novy-projekt.md) | jak začít z `examples/library` — **kuchařka i pro model** |
| [14 — Co je v plánu](docs/14-plan.md) | komponenty; co je z AI hotové a co přijde |
| [15 — AI v aplikaci](docs/15-ai-prehled.md) | **začni tady:** přehled, schéma, moduly, kdo s kým mluví |
| [16 — Protokol pro agenta](docs/16-agent-protokol.md) | obálka v2, potvrzování, smlouva pro MCP server |
| [17 — MCP server](docs/17-mcp.md) | jak funguje, čekání na uživatele, co hlídá |
| [18 — Chat s agentem](docs/18-chat.md) | okno chatu, `ai_info`, co dostane model |
| [19 — AI: nasazení a konfigurace](docs/19-ai-nasazeni.md) | postup krok za krokem, všechny volby, potíže |
| [20 — Endpointy pro agenta](docs/20-ai-endpointy.md) | pravidla, anotace, kontrolní seznam |

## Jazyk

Kód, komentáře, příklady i výchozí texty pro uživatele jsou od 2.0
anglicky. Ostatní jazyky (zatím čeština) jsou v jednom souboru na vrstvu,
`fw-texts.js` za `fw.js` a `fw-texts.inc` za `fw.inc`, a volí se pro
každého uživatele zvlášť: podle `<html lang>` nebo `Fw.init({ lang })`,
a klient jazyk posílá s každým požadavkem i serveru — viz
[05](docs/05-klient.md#jazyk) a [06](docs/06-server.md#jazyk). Jiný
jazyk: přidej blok do obou souborů.

## Přechod z 1.x

* **Výchozí texty jsou anglicky.** Kdo chce češtinu, přidá `fw-texts.js`
  a `fw-texts.inc` a nastaví `<html lang="cs">`: soubory jednou zkopíruje
  do projektu, dál je aktualizuje `fwdeploy.sh`.
* `fw_publish()`: pojmenovaný parametr `i_od_agenta` je teď `from_agent`.
* `fw_busy_done()` bez textu ukáže „Done" (česky „Hotovo").
* Anotace `@acl přihlášený` je teď `@acl logged_in`.
* `fw_route()`: parametr se jmenuje `$screens`.
* Seznam endpointů s kontrolou nanečisto je `CHECK_ONLY_ENDPOINTS`
  (bylo `UMI_CHECK_ONLY`), čte ho `waggle-describe.php`.
* Demo heslo je `password`.
* `examples/library` je anglicky: jména v kódu, třídy CSS, profily
  instaláku (`city`, `small`) i výchozí databáze `library`. Kdo z ní
  projekt už založil, nic měnit nemusí — kostra se rozchází schválně.

## Skilly

`.claude/skills/` obsahuje tři návody psané pro jazykové modely — a
mimochodem i pro lidi, protože je to prostě sepsaná zkušenost:

* **`waggle-page`** — jak napsat endpoint a fragment, v jakém pořadí, co
  framework garantuje a co ne, a nejčastější pasti
* **`waggle-migrate`** — převod starého projektu a katalog jedenácti pastí
  starého PHP na osmičce, z reálných nálezů
* **`waggle-ai`** — chat, agent a MCP server: jak je zapnout a jak psát
  endpointy, které agent použije

Úl nemá architekta. Má jednoduchá pravidla a hodně dělníků — dnes stále
častěji agentů. K tomu není potřeba vysoký framework, ale sada skillů,
která drží jednotný přístup. Proto jsou tady, ne jako příloha.

## Rozvoz do projektů

Projekty si nesou **vlastní kopii** `io.inc`, `fw.inc` a `fw.js`, ne symlink. Chyba
v `fw.inc` znamená, že projekt nejede vůbec; se symlinkem by šla do všech
projektů naráz a nedalo by se nasazovat po jednom. S kopií je v gitu
každého projektu vidět, na jaké verzi frameworku běží.

```bash
./tools/fwdeploy.sh --check            # co kde běží
./tools/fwdeploy.sh <cesta>...         # rozvoz z tohohle stromu
./tools/fwdeploy.sh --from v1.10.2 …    # rozvoz z vydání na GitHubu
```

Bez `--from` se bere tenhle strom, takže to jede i bez sítě. S `--from`
se stáhnou oba soubory z tagu nebo větve — tím se dá rozvážet i na
server, kde Waggle nemá pracovní kopii. Stažený soubor se před přepsáním
kontroluje: když v něm není `FW_RELEASE`, skript skončí a nesáhne na nic.
Useknutý download nemá jak shodit běžící projekt.

Composer ani npm schválně ne. Kvůli dvěma souborům by přibylo `vendor/`
s autoloadem nebo `node_modules` — tedy přesně ta sněhová koule, kterou
podtitul posílá k šípku.

Seznam projektů může být v `tools/targets.local` (mimo git, je to místní
věc). Skript nikdy nezakládá soubor, který v cíli ještě není — jinak by
překlep v cestě vyrobil nový soubor místo hlášky.

## Licence

**Apache License 2.0** — plné znění v [`LICENSE`](LICENSE), autorství
a přibalený cizí kód v [`NOTICE`](NOTICE).

Znamená to, že Waggle smíš použít k čemukoli včetně komerčního nasazení,
měnit ho a šířit dál. Podmínky jsou tři: nech copyright a `NOTICE`,
**označ, co jsi změnil**, a neber si práva k názvu — ta licence
neposkytuje.

To druhé není formalita. Hodnota Waggle je v tom, že je to konvence,
kterou lze předat člověku i modelu se stejným výsledkem. Fork, který
potichu změní protokol a nechá si jméno, tuhle hodnotu zničí — a přesně
proto je tu Apache a ne MIT.

Knihovnou jsou **`io.inc`, `fw.inc` a `fw.js`**; všechny tři nesou licenční hlavičku,
protože se kopírují do cizích projektů a musí být poznat, odkud jsou.
Příklad `examples/basic_demo/app-adminlte/` přibaluje AdminLTE, Bootstrap a Bootstrap Icons — všechno
MIT, každý se svou licencí ve svém adresáři. Součástí Waggle nejsou.
