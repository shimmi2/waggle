# 05 — Klient (`fw.js`)

Jeden soubor, žádné závislosti, žádný build. Tři vrstvy, záměrně oddělené:

```
transport  (fetch | stream | broadcast | push | local)  →  dávky
dispatch   (pořadí, guardy)                             →  příkazy
registr    (Fw.ops)                                     →  DOM
```

Transport se dá vyměnit, aniž by se dotkl dispatcheru. Operace se dá přidat,
aniž by se dotkla jádra.

## Inicializace

```js
Fw.init({
    bff:     '../bff/',            // jediná povinná informace
    debug:   true,                 // logování do konzole
    params:  { skin: 'lte' },      // přidá se ke KAŽDÉMU požadavku
    channel: 'fw:moje-app',        // kanál mezi okny; false = vypnout
    restore:   true,               // po reloadu otevřít poslední obrazovku
    deepLinks: false,              // odkaz zvenku poslat serveru jako fw_route
    lang:    'cs'                  // jazyk textů; jinak <html lang>
});
```

**Po reloadu a s odkazem zvenku.** `init()` posílá vždy `index` — jen ten
kreslí rámec aplikace a ověří přihlášení. Kam se má jít, jen přiloží jako
parametr `fw_route` a rozhodne server:

- s `restore` (výchozí zapnuto) je to adresa z `history.state` po reloadu
  nebo návratu do záložky. Zapsal ji příkaz `history`, tedy server, a je to
  vždy obrazovka. Vypíná se tam, kde má každé otevření začít nanovo,
  typicky bankovnictví;
- s `deepLinks` (výchozí vypnuto) je to hash odkazu zvenku (záložka, odkaz
  od kolegy). Ten napíše kdokoli, a proto o něm rozhoduje server podle
  svého seznamu.

BFF, které `fw_route` nečte, se chová jako dřív a otevře úvodní obrazovku.
Obrazovka otevřená přes `fw_route` přijde na prázdnou stránku, takže musí
nakreslit celý rámec, ne jen `#main` — v knihovně to dělá `main_only()`. Obrazovky, které
smí odkaz otevřít, **musí BFF výslovně vyjmenovat** — `fw_route()` ve
[06 — Server](06-server.md). Akce do seznamu nepatří nikdy: odkaz
`#?function=do_delete&id=42` by ji provedl jménem toho, kdo na něj klikl.

Bez `channel` se kanál jmenuje podle **adresáře** aplikace (`fw:/app/`).
Jiná doména je oddělená sama, protože `BroadcastChannel` nepřekročí origin.
V rámci domény jsou `/app/` a `/app/index.html` tatáž aplikace a jeden
kanál. Dvě stránky v jednom adresáři (`app1.html`, `app2.html`) kanál
**sdílejí** — `value` a `text` míří na prvek podle `id`, takže pole `#q`
v jedné přepíše `#q` ve druhé. Někdy je to žádoucí, jindy ne; kdo je chce
oddělit, dá každé vlastní `channel`.

`init()` vyprázdní a schová `#fw_error`, vyzvedne sériové číslo instalace,
obnoví session z `localStorage`, naváže posluchače a pošle `index`
(nebo obrazovku podle `restore`, viz výše).

## Odesílání

```js
Fw.send('show_user', { id: 42 });            // objekt
Fw.send('save', new FormData(formElement));  // nebo FormData
Fw.send('nav', {}, { history: false });      // bez záznamu do historie
```

## Události

Delegace na `document`, takže se nic nepřevazuje po překreslení.

```html
<a href="#?function=show_user&id=42" data-fw>Detail</a>
<form data-fw action="#?function=save_form" method="post">…</form>
<input type="range" id="s1" data-fw-sync>   <!-- synchronizace mezi okny -->

<a href="#?function=smazat&id=7" data-fw data-confirm="Opravdu smazat?">Smazat</a>
<select name="filtr" data-fw-submit>…</select>   <!-- odešle formulář při změně -->

<a href="#?function=sestava" data-fw data-busy="Kompletuji data…">Sestava</a>

<button data-fw-clear="#overlay">Zavřít</button>  <!-- vyprázdní okno, bez serveru -->
<div data-fw-esc="#overlay">…</div>               <!-- a totéž udělá Escape -->
```

`data-fw-clear` je jediný atribut, který nejde na server: vyprázdní cílové
okno na místě. Zavřít dialog je stav klienta, ne aplikace, a round trip jen
kvůli prázdnému divu by byl zbytečný. Prochází stejnou cestou jako operace
`html`, takže se uklidí i to, co je uvnitř (viz hook `beforeReplace`).
`data-fw-esc` na obalu dělá totéž na klávesu Escape.

`data-confirm` na odkazu nebo formuláři se zeptá před odesláním; prázdná
hodnota použije obecný text.

`data-busy` pustí po dobu požadavku překryv „pracuji" nad `main`, nebo nad
tím, co určí `data-busy-sel`. **Nepotřebuje k tomu server ani push** —
prohlížeč sám ví, že odeslal a čeká. Tímhle se pokryje ten nejčastější
případ, tedy „strpení prosím, kompletuji data", bez jediného řádku navíc
na straně serveru. Překryv zmizí, jakmile dorazí odpověď.

Operace [`busy`](04-protokol.md) je pro to druhé: průběh, který zná **jen**
server — procenta, fáze, počty. Ten se doručit musí, a tedy pushem. Obojí
je tentýž překryv, liší se jen tím, kdo ho ovládá.

Parametry se čtou z `href` / `action` za `?` nebo `#`. `function` je název
endpointu, všechno ostatní jsou parametry — nikde se nedeklarují.

U formulářů se navíc přibalí `new FormData(form)`, takže soubory fungují samy.

Proč `data-fw` a ne `onclick`: parametr s apostrofem nerozbije stránku,
budoucí featury (spinner, hlídání neuložených dat) se přidají na jednom
místě, a funguje to pod přísnou CSP. `Fw.send()` zůstává jako úniková cesta.

## Sériové číslo instalace

`X-App-Serial` se drží v `localStorage` i v cookie. Když neexistuje, vyrobí
se z `crypto.randomUUID()`, případně z `getRandomValues`, v nouzi z času
a náhody. `basic_demo` na něj váže session — volitelná, spíš paranoidní technika,
viz [10 — Bezpečnost](10-bezpecnost.md).

## Historie

Příkaz `history` udělá `pushState` s adresou, kterou poslal server
(`#?function=books&q=x`). Při `popstate` se pošle **tahle adresa**, ne
požadavek, který odpověď vyvolal. Server tím sám určuje, na co se smí
tlačítkem Zpět vracet: `history` patří k obrazovkám, nikdy do ní nedávej
akci (`do_delete`). Akce, která skončí vykreslením obrazovky, se tak do
historie zapíše jako ta obrazovka. Po odeslání formuláře se `history`
ignoruje — přehrávat POST tlačítkem Zpět je vždycky špatně.

## Mezi okny

```js
Fw.broadcast(cmds);         // tohle okno i všechna ostatní
Fw.broadcast(cmds, false);  // jen ostatní okna
Fw.local(cmds);             // jen tohle okno
```

`BroadcastChannel` zprávu nedoručí zpět odesílateli, takže smyčka nemůže
vzniknout. Nastavení `.value` nevyvolá událost `input`, takže se
synchronizace neodrazí zpátky.

## Push (SSE)

Otevírá ho **server** příkazem `subscribe`, aplikace nepotřebuje konfiguraci.

```js
Fw.subscribe('main', 'https://host:8443/nchan/sub', 'token…');
Fw.unsubscribe('main');
```

`name` je lokální klíč, takže lze poslouchat víc kanálů i víc serverů
zároveň. Znovupřipojení po výpadku řeší `EventSource` sám včetně
`Last-Event-ID`. Token jde v URL, protože `EventSource` neumí vlastní
hlavičky — proto musí být jednoúčelový, nikdy session.

## Hooky

```js
Fw.on('beforeReplace', function (el) { /* teardown widgetů uvnitř */ });
Fw.on('afterReplace',  function (el) { /* init widgetů */ });
```

Jediné místo, kde se mění obsah prvku, je `Fw.setHtml()` — proto stačí
navěsit se sem a pokrýt všechny operace. Viz [08 — Integrace](08-integrace.md).

## Guardy

```js
Fw.guards.push(async function (cmd, ctx) {
    if (cmd.sel === '#main' && jsouNeulozenaData())
        return confirm('Opravdu opustit?');   // false = příkaz se zahodí
});
```

Guard běží před každou operací a smí být asynchronní. Kvůli tomu je celý
dispatcher `async` od začátku.

## Hlášení

```js
Fw.notify('success', '…');   // success | info | warning | error
Fw.error('…');               // zkratka pro notify('error', …)
Fw.warn('…');                // konzole, jen při debug
Fw.debug('…', data);         // konzole, jen při debug
```

Výchozí implementace píše do `#fw_error` a přidá třídu `fw-note-<kind>`,
takže barvu řeší CSS. `app2.js` ukazuje, jak `Fw.notify` nahradit
Bootstrap toastem s ikonou a dobou zobrazení podle druhu.

## Jazyk

Texty, které knihovna ukazuje uživateli, jsou v kódu **anglicky** a samy
jsou klíčem překladu. Ostatní jazyky jsou všechny v jednom souboru
`fw-texts.js`, načteném hned za `fw.js`. Jazyk je `Fw.lang`: z
`Fw.init({ lang })`, jinak z `<html lang>`.

```html
<html lang="cs">
<script src="fw.js"></script>
<script src="fw-texts.js"></script>   <!-- bez něj anglicky -->
<script src="fw-agent.js"></script>
```

```js
Fw.t('HTTP {status} while loading {url}', { status: 404, url: u });
Object.assign(Fw.texts.cs, { 'Book saved.': 'Kniha uložena.' });   // texty projektu
```

Klient posílá jazyk s každým požadavkem jako parametr `fw_lang`, takže
hlášky serveru mluví stejně ([06](06-server.md#jazyk)). Jazyk se dá
přepnout za běhu, `Fw.setLang('de')`.

Chybějící překlad se ukáže anglicky. Jiný jazyk: přidej do `fw-texts.js`
blok, třeba `de: { … }`. Texty pro vývojáře (konzole) a pro model
zůstávají anglicky vždycky.

## Přehled API

| | |
|---|---|
| `Fw.init(cfg)` | start |
| `Fw.send(fn, params, opts)` | požadavek na API |
| `Fw.local(cmds)` / `Fw.broadcast(cmds, self)` | lokální / mezi okny |
| `Fw.subscribe(name, url, token, key)` / `Fw.unsubscribe(name)` | push |
| `Fw.register(op, fn)` | vlastní operace |
| `Fw.on(hook, fn)` / `Fw.guards` | lifecycle (`beforeReplace`, `afterReplace`, `beforeSend`) a guardy |
| `Fw.nodes(sel)` | normalizovaný `querySelectorAll` |
| `Fw.t(s, vars)` / `Fw.texts` / `Fw.lang`, `Fw.setLang()` | překlad textů pro uživatele, viz [Jazyk](#jazyk) |
| `Fw.dispatch(batch, ctx)` / `Fw.line(text, ctx)` | ruční vstup do pipeline |
| `Fw.aiInfo()` | co je v oknech vidět, pro agenta (příkaz `ai_info`, [18](18-chat.md)) |
| `Fw.agent` | dialogy agenta, `fw-agent.js` ([16](16-agent-protokol.md)) |
| `Fw.chat` | chat s agentem, `fw-chat.js` ([18](18-chat.md)) |
