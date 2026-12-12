# 11 — Nasazení a provoz

## Minimální požadavky

PHP 7.4+ (testováno na 7.4 i 8.4), jakýkoli webserver. Push navíc potřebuje
nginx s modulem nchan. Klient potřebuje `fetch`, `Promise` a `URLSearchParams`;
push navíc `EventSource`, synchronizace mezi okny `BroadcastChannel`.

AI (agent, chat, MCP server) má vlastní postup a požadavky:
[19 — AI: nasazení a konfigurace](19-ai-nasazeni.md).

## Rozdělení app / api

Aplikace zná jedinou adresu: `Fw.init({bff: '…'})`. Nic víc. Proto může
`/app` a `/api` ležet kdekoli, i na jiných hostech.

Při rozdělení na hosty je potřeba CORS a ten je ve výchozím stavu
vypnutý. Zapíná se v konfiguraci projektu — `define('FW_CORS', '*')`,
nebo raději seznamem adres. `fw_boot()` pak odbaví preflight a
`fw_cors()` odráží `Origin`. Bez toho prohlížeč volání z jiného hostu
zablokuje a v konzoli ohlásí chybu CORS.

### Adresa je kořen, parametry jsou v dotazu

BFF i datové API mají **jednu základní adresu** a všechno ostatní jde
parametry v dotazu: `https://api.example.cz/?fn=books_list&bk_id=7`.
Cesta za adresou se nečte — žádné `/books/7`, žádný router podle
adresářů, žádný rewrite ve webserveru.

* Instalace je `index.php` v kořeni (nebo v libovolném adresáři) a víc
  nic. Funguje stejně pod Apache, nginx i vestavěným serverem PHP,
  přesun nevyžaduje změnu konfigurace.
* Jméno operace je v `fn`, takže dispatcher je `switch` a v logu je
  na první pohled vidět, co se volalo.
* Verze v cestě (`/v1/`) se nedělá. Nekompatibilní změna dostane nové
  jméno operace; stará zůstává, dokud ji někdo volá.

Výjimkou jsou jen cizí protokoly, které cestu předepisují samy —
třeba klient OpenAI si k základní adrese přidá `/chat/completions`.
Takový obal je samostatný vstupní bod ve vlastním adresáři a
přesměrování do něj je jediný řádek konfigurace webserveru.

**Víc základních adres** dává smysl až u rozsáhlé instalace: moduly
na různých hostech nebo paralelní instance v cloudu. Pak klient
nehádá adresy z cesty, ale dostane je z **manifestu** (mapa modul →
základní adresa). Každá adresa sama dál dodržuje pravidlo výše.

## Produkční checklist

| | |
|---|---|
| `FW_DEBUG = false` | v `api/config.inc`; jinak chybová hláška prozradí cesty |
| `AUTH_SECRET` | změnit a držet mimo webroot |
| `.inc` | ověřit `curl -w '%{http_code}'` na soubor s hesly — musí být **403** |
| `.htaccess` | ověřit, že `pages/`, `bin/`, `data/` vracejí 403; pozor na `AllowOverride None` |
| `.git` | nesmí být ve webrootu |
| session | demo má podepsaný token; reálná aplikace chce úložiště |
| tokeny kanálů | demo má JSON bez zamykání → Redis nebo databáze |
| `STREAM_PHP` | pin na konkrétní binárku |
| HTTPS | silně doporučené; framework ho nevynucuje. Bez něj push chodí, ale podpis dávek se neověří (propadnou na nepodepsanou sadu) |
| hlavičky | doporučené, viz níže — rozhoduje správce nasazení |
| AI | klíče mimo git a prohlížeč, agent jen na 127.0.0.1, adresáře mimo docroot, [19](19-ai-nasazeni.md) |

## Doporučené hlavičky

Framework žádné bezpečnostní hlavičky nevynucuje. Stránka aplikace je
statická, posílá ji webserver, a jen správce ví, jestli se má smět vložit
do jiného portálu nebo odkud se načítají skripty. Tohle je doporučení:

| hlavička | co dělá | proti čemu |
|---|---|---|
| `X-Content-Type-Options: nosniff` | prohlížeč nehádá typ souboru, platí `Content-Type` | nahraný „obrázek", který je ve skutečnosti HTML nebo JS |
| `Content-Security-Policy: frame-ancestors 'self'` | stránku nesmí cizí web vložit do `<iframe>` | clickjacking — průhledná aplikace pod cizím tlačítkem potvrdí `data-confirm` |
| `Content-Security-Policy: script-src 'self'` | spustí se jen skripty ze souborů na vlastním serveru | XSS — vložený `<script>` ani `onerror=` se neprovede; u tokenu v `localStorage` je to nejsilnější ochrana |
| `Referrer-Policy: same-origin` | adresa stránky neodchází na cizí weby | hash s parametry v `Referer` |

Waggle sám přísné `script-src` snese: `data-fw` místo `onclick`, `call`
místo `<script>` ve fragmentu, `Fw.init()` patří do souboru (`app.js`),
ne do `<script>` v HTML. Styly jsou jiná věc — `fw.js` vkládá element
`<style>` pro překryv `busy` a fragmenty běžně nesou `style=`, takže
`style-src` potřebuje `'unsafe-inline'`. Pro bezpečnost to podstatné
není: CSS samo kód nespustí.

`connect-src` musí pustit BFF a nchan, leží-li na jiném hostu.

```apache
# ve VirtualHost aplikace; potřebuje mod_headers (a2enmod headers)
Header always set X-Content-Type-Options "nosniff"
Header always set Referrer-Policy "same-origin"
Header always set Content-Security-Policy "default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; connect-src 'self' https://bff.priklad.cz https://push.priklad.cz:8443; frame-ancestors 'self'"
```

```nginx
# v server bloku aplikace. POZOR: add_header v location {} ruší všechny
# add_header ze server {} — kdo ho v location má, musí je zopakovat.
add_header X-Content-Type-Options "nosniff" always;
add_header Referrer-Policy "same-origin" always;
add_header Content-Security-Policy "default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; connect-src 'self' https://bff.priklad.cz https://push.priklad.cz:8443; frame-ancestors 'self'" always;
```

Než CSP zapneš naostro, pusť ji jako `Content-Security-Policy-Report-Only`:
prohlížeč nic neblokuje, jen do konzole vypíše, co by zablokoval.
Šablony jako AdminLTE nebo Sneat občas vkládají vlastní inline skript —
to se ukáže tady, ne až u uživatele.

## Apache

Funguje bez konfigurace. Jediné omezení se týká **streamovaných** odpovědí:

`mod_proxy_fcgi` drží výstup a uvolňuje ho po blocích, takže progress bar
přes `progress_run` poskakuje po ~4 s. PHP přitom posílá dávky přesně po
0,1 s — ověřeno na vestavěném serveru PHP.

Oprava vyžaduje zásah do konfigurace:

```apache
<Proxy "unix:/var/run/php/php8.4-fpm.sock|fcgi://framework-stream/">
    ProxySet flushpackets=on
</Proxy>
```
```apache
# .htaccess v adresáři, který streamuje
<FilesMatch "\.php$">
    SetHandler "proxy:unix:/var/run/php/php8.4-fpm.sock|fcgi://framework-stream"
</FilesMatch>
```

Pojmenovaný worker (`fcgi://framework-stream`) zajistí, že se `flushpackets`
dotkne jen tohohle adresáře a ne ostatních webů na stroji.

**Jednodušší cesta: nepoužívat stream a jít pushem.** Pak Apache v cestě
streamu vůbec není a problém zmizí.

### nginx jako webserver aplikace

Kdo místo Apache servíruje aplikaci nginxem, má stejný problém
s bufferem a řeší ho takhle:

```nginx
location ~ \.php$ {
    include snippets/fastcgi-php.conf;
    fastcgi_pass unix:/var/run/php/php8.4-fpm.sock;

    # jen pro streamované odpovědi; bez toho drží nginx výstup stejně
    # jako Apache a dávky dorazí naráz až na konci
    fastcgi_buffering off;
    gzip              off;   # gzip si vyrobí vlastní buffer
}
```

Direktivy pro zákaz `.inc` a neveřejných adresářů jsou v
[10 — Bezpečnost](10-bezpecnost.md); patří do každé instalace, ne jen
do té streamované.

I tady platí, že **pushem je to jednodušší** — pak se buffering řešit
nemusí vůbec.

## nginx + nchan

```
apt install libnginx-mod-nchan
cp nginx-nchan.conf.example /etc/nginx/sites-available/fw-nchan
ln -s ../sites-available/fw-nchan /etc/nginx/sites-enabled/
nginx -t && systemctl reload nginx
```

Dva server bloky, každý s jiným úkolem:

**Odběratelé — veřejně, port 8443, povinně TLS.** Aplikace běží na https,
takže `EventSource` na http by prohlížeč zablokoval jako mixed content.
Certifikát klidně ten samý, co má Apache.

```nginx
location /nchan/sub {
    nchan_subscriber                eventsource;
    nchan_channel_id                $arg_token;
    nchan_subscriber_first_message  newest;
    # CORS řeší nchan sám — NEPŘIDÁVAT add_header Access-Control-*
}
```

**Publikace — jen localhost, port 8081, bez TLS.**

```nginx
location /nchan/pub {
    allow 127.0.0.1;
    deny  all;
    nchan_publisher             http;
    nchan_channel_id            $arg_token;
    nchan_message_buffer_length 32;
    nchan_message_timeout       5m;
}
```

Buffer zprávy znamená, že klient, který se na chvíli odpojí, si po návratu
vyzvedne, co mu uteklo — `EventSource` pošle `Last-Event-ID` sám.

Bez TLS schválně: spojení nikdy neopustí stroj a PHP nemusí ověřovat
certifikát.

### Frontend na víc doménách

URL odběru se odvozuje z hostu, na kterém aplikace běží. Jede-li frontend
na dvou doménách, musí je nchan umět obě — jinak prohlížeč spojení odmítne
na certifikátu a v konzoli není nic než neúspěšný `EventSource`.

**Víc certifikátů v jednom server bloku nejde.** Několik direktiv
`ssl_certificate` vedle sebe je jen pro několik typů klíče (RSA + ECDSA)
k témuž jménu. Na různé domény je od toho SNI, a to v nginxu znamená
**samostatný server blok** se svým `server_name` a svým certifikátem.
Společný `location /nchan/sub` patří do snippetu, který oba bloky
includují — viz `nginx-nchan.conf.example`.

Jeden wildcard certifikát často pokryje víc projektů naráz, takže bloků
nemusí být tolik, kolik je domén. Ověř si, co v něm doopravdy je:

```bash
openssl x509 -in fullchain.pem -noout -ext subjectAltName
```

## Posílání do prohlížeče mimo odpověď

Apache drží streamovanou odpověď, ale **pushe se to netýká**.
`fw_publish()` je krátký POST na nchan na localhostu — Apache v té cestě
vůbec není. Uvnitř běžícího requestu tedy stačí:

```php
fw_publish(STREAM_PUB_URL, $tok, [fw_busy('main', 'Kompletuji data…')]);
$data = dlouhy_dotaz();          // prohlížeč už kolečko točí
```

Žádný stream, žádný worker, žádná změna konfigurace Apache.

Pro to, co PHP request udělat neumí, je `examples/async_sender/async_sender.php`:

```bash
php examples/async_sender/async_sender.php --token=TOKEN --busy='Zálohuji…' --pct=40
echo '{"op":"notify","kind":"success","message":"Hotovo"}' \
  | php examples/async_sender/async_sender.php --token=TOKEN
```

Hodí se pro démona, cron nebo shellový skript, který chce něco napsat
do otevřené stránky správce, pro práci pokračující po konci odpovědi,
a pro jazyk, který není PHP — ten pošle JSON na stdin a je hotovo.
Token je klíč kanálu z příkazu `subscribe`, ne přihlašovací údaj.
Návratový kód: 0 odesláno, 1 chyba vstupu, 2 broker neodpověděl.
**Kontroluj ho** — tichý neúspěch je horší než hlasitý.

**Není to knihovna a nepatří do docrootu.** Je to příklad nástroje;
zkopíruj si ho někam, kam webserver nevidí — `/usr/local/bin`, adresář
démona, cokoli mimo web. V `examples/basic_demo/bff/bin/` leží kopie jen
proto, aby demo šlo vyzkoušet celé; ten adresář je zamčený direktivou
`Require all denied`.

A pozor na `--token=` v příkazové řádce: **argumenty procesu vidí v `ps`
každý uživatel stroje.** Je to tentýž důvod, kvůli kterému workery
dostávají parametry dočasným souborem s právy `0600`. U cronu na vlastním
stroji to obvykle nevadí, na sdíleném ano — proto bere token ze tří míst
v tomhle pořadí:

```bash
php async_sender.php --token-file=/run/kanal.tok …   # soubor, klidně 0600
FW_CHANNEL_TOKEN=… php async_sender.php …            # proměnná prostředí
php async_sender.php --token=TOKEN …                 # vidět v ps
```

## Výkon

Naměřeno na demu, 101 kroků po 0,1 s:

| | POST drží | doručení |
|---|---|---|
| `progress_run` (stream) | **10,1 s** | Apache slepuje po ~4 s |
| `progress_push` (nchan) | **0,04 s** | přesně po 0,1 s |

U `mpm_prefork` drží streamovaný požadavek celý Apache proces. Push drží
jen socket v nginxu, což je řádově levnější. **Cokoli delšího než pár
sekund patří na push.**

## Ověření funkčnosti

```bash
# API
curl -s -H "X-App-Serial: t" -d "function=index" https://host/framework/api/

# push kanál — POZOR na hlavičku Accept, bez ní nchan vrátí 403
curl -N -H "Accept: text/event-stream" \
     "https://host:8443/nchan/sub?token=…"

# publikace
curl -X POST -d '{"v":1,"cmds":[]}' "http://127.0.0.1:8081/nchan/pub?token=…"

# neveřejné adresáře musí vracet 403
curl -o /dev/null -w '%{http_code}\n' https://host/pages/lte/sync.inc
```
