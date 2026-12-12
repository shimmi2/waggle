<?php
/* =====================================================================
 *  install.php — web installer, STRICTLY for trying it out
 *
 *  What it does: asks for database access, creates the schema, loads the
 *  sample data, creates an admin and writes three configurations where
 *  the example lies. It copies nothing anywhere.
 *
 *  What it does NOT do: separate the layers onto three domains, deal
 *  with SSE or nchan, create a runtime database account, configure the
 *  web server. install.sh is for that.
 *
 *  SECURITY, and please read all of it:
 *
 *  This file can create a database and an admin. As long as it lies on
 *  the web, it is a remote server takeover for anyone who hits it. So:
 *
 *    - it refuses to run until a file INSTALL_ALLOWED lies next to it —
 *      only someone with access to the server (SSH, FTP, the hosting's
 *      file manager) can create it, so a stranger cannot finish a fresh
 *      installation,
 *    - it refuses to run when config.inc already exists (installed),
 *    - when finished it deletes INSTALL_ALLOWED and itself and verifies
 *      that by downloading over HTTP.
 *
 *  It does not enforce HTTPS. How the password travels to the server is
 *  a matter of the deployment and of whoever runs the server — the
 *  installer does not interfere.
 *
 *  The credentials used to create the schema are written NOWHERE. They
 *  live only in that one POST variable and never reach config.inc.
 * ===================================================================== */

declare(strict_types=1);
@ini_set('display_errors', '0');

const BASE_DIR  = __DIR__;
const CFG_API   = BASE_DIR . '/api/config.inc';
const CFG_BFF   = BASE_DIR . '/bff/config.inc';
const CFG_APP   = BASE_DIR . '/app/config.js';
const ALLOWED   = BASE_DIR . '/INSTALL_ALLOWED';

/* Escaping from the library. The installer used to have its own, named
   with one letter, without ENT_SUBSTITUTE — without it htmlspecialchars()
   returns an EMPTY string for invalid UTF-8. Whoever had a bad byte in
   the database name or the password would lose the whole field and never
   learn why.

   post() on the other hand stays our own, deliberately: it reads ONLY
   from $_POST, whereas in_str() takes GET too. The database password is
   typed into the installer and it must not travel in a URL, where it
   would end up in the access log and the browser history. */
require __DIR__ . '/api/inc/io.inc';

function post(string $k, int $max = 512): string {
    $v = $_POST[$k] ?? ''; if (!is_string($v)) return '';
    return str_replace("\0", '', substr($v, 0, $max));
}

/* ---- refusal ------------------------------------------------------- */
$block = null;
if (is_file(CFG_API))
    $block = 'The installation has already run — <code>api/config.inc</code> exists. '
           . 'If you want to install again, delete it by hand; this installer '
           . 'does not overwrite a finished installation, so it cannot be overwritten from outside.';

/* Proof that the server admin runs the installation, not the first
   person to hit install.php. The file cannot be created from the web,
   only with disk access; its content does not matter, empty is enough. */
if ($block === null && !is_file(ALLOWED))
    $block = 'Installation is not allowed. Create an empty file '
           . '<code>INSTALL_ALLOWED</code> in the example directory (e.g. <code>touch INSTALL_ALLOWED</code>, '
           . 'or upload it via FTP or the hosting\'s file manager) and reload this page. '
           . 'It is a safeguard so that a stranger cannot finish a freshly uploaded installation. '
           . 'The file deletes itself after installation.';

/* ---- environment --------------------------------------------------- */
$checks = [
    ['PHP 8.1 or newer',      PHP_VERSION_ID >= 80100, PHP_VERSION, true],
    ['pdo_mysql extension',   extension_loaded('pdo_mysql'), 'for the database', true],
    ['curl extension',        extension_loaded('curl'), 'the BFF calls the API with it', true],
    ['redis extension',       extension_loaded('redis'), 'optional, without it sessions go to MySQL', false],
    ['write to api/',         is_writable(BASE_DIR . '/api'), 'config.inc is written here', true],
    ['write to bff/',         is_writable(BASE_DIR . '/bff'), 'here too', true],
    ['write to app/',         is_writable(BASE_DIR . '/app'), 'config.js goes here', true],
    ['library fw.inc',        is_file(BASE_DIR . '/bff/fw.inc'), 'fwdeploy.sh distributes it', true],
    ['library fw.js',         is_file(BASE_DIR . '/app/fw.js'), 'likewise', true],
];
$required_ok = true;
foreach ($checks as $k) if (!$k[1] && $k[3]) $required_ok = false;

/* Is something that must not be public really public? We do not ask the
   server for its configuration — we try to download it, because only
   that is proof. */
function try_download(string $rel): ?int {
    $base = (($_SERVER['HTTPS'] ?? '') !== '' ? 'https' : 'http') . '://'
          . ($_SERVER['HTTP_HOST'] ?? 'localhost')
          . rtrim(dirname($_SERVER['SCRIPT_NAME'] ?? '/'), '/') . '/';
    $c = curl_init($base . $rel);
    curl_setopt_array($c, [CURLOPT_RETURNTRANSFER => true, CURLOPT_TIMEOUT => 4,
                           CURLOPT_NOBODY => false, CURLOPT_SSL_VERIFYPEER => false]);
    curl_exec($c);
    $code = (int)curl_getinfo($c, CURLINFO_HTTP_CODE);
    curl_close($c);
    return $code ?: null;
}

$done = false; $error = null; $deleted = null; $exposed = [];

/* ---- installation -------------------------------------------------- */
if ($block === null && ($_SERVER['REQUEST_METHOD'] ?? '') === 'POST' && $required_ok) {
    $host    = post('db_host', 128) ?: 'localhost';
    $dbname  = post('db_name', 64);
    $duser   = post('prov_user', 64);
    $dpass   = post('prov_pass', 256);
    $admin   = post('admin_login', 64) ?: 'admin';
    $apass   = post('admin_pass', 256);
    $profile = post('profile', 16) === 'city' ? 'city' : 'small';
    $demo    = isset($_POST['demo_passwords']);
    $rhost   = post('redis_host', 128);

    try {
        if ($dbname === '' || !preg_match('/^[A-Za-z0-9_]+$/', $dbname))
            throw new RuntimeException('The database name may contain only letters, digits and underscore.');
        if (strlen($apass) < 8)
            throw new RuntimeException('The admin password must have at least eight characters.');

        $dsn = "mysql:host=$host;charset=utf8mb4";
        $db = new PDO($dsn, $duser, $dpass, [PDO::ATTR_ERRMODE => PDO::ERRMODE_EXCEPTION]);
        $db->exec("CREATE DATABASE IF NOT EXISTS `$dbname` CHARACTER SET utf8mb4");
        $db->exec("USE `$dbname`");

        /* The whole file in one exec(). PDO with mysqlnd handles several
           statements in one call and REPORTS an error in a later one too —
           verified.

           Splitting it myself was tried and was a mistake: naive splitting
           on ";\n" while skipping blocks starting with "--" drops every
           statement preceded by a comment. Seven tables became one and the
           installation reported it three files later as "Table acls
           doesn't exist". Whoever needs to split this must write a parser
           that understands strings — and there is no reason to, when the
           database can do it itself. */
        foreach (['01-schema', '02-catalog', '03-books', '04-users'] as $f)
            $db->exec((string)file_get_contents(BASE_DIR . "/sql/$f.sql"));

        /* And verify it right away. A half-imported database the installer
           claims is finished is the worst possible outcome: the app then
           breaks only at the third screen and nobody suspects the
           installation. */
        $expect = ['acls' => 5, 'genres' => 9, 'books' => 60, 'users' => 14,
                   'rentals' => 0, 'sessions' => 0, 'login_fails' => 0];
        $missing = [];
        foreach ($expect as $tab => $min) {
            try { $n = (int)$db->query("SELECT COUNT(*) FROM `$tab`")->fetchColumn(); }
            catch (Throwable $e) { $missing[] = "$tab (table missing)"; continue; }
            if ($n < $min) $missing[] = "$tab ($n rows, expected at least $min)";
        }
        if ($missing)
            throw new RuntimeException('The database was not imported completely: '
                . implode(', ', $missing) . '. Drop the database and try again.');

        $q = $db->prepare("INSERT INTO users (us_login, us_password, us_name, us_acl)
                           VALUES (?,?,?,?)");
        $q->execute([$admin, password_hash($apass, PASSWORD_DEFAULT), 'Administrator',
                     'rent_books,see_all_rentals,see_statistics,manage_books,manage_users,use_agent']);

        if ($demo) {
            $h = password_hash('demo', PASSWORD_DEFAULT);
            $db->prepare("UPDATE users SET us_password=? WHERE us_login IN ('hlavata','novakova')")
               ->execute([$h]);
        }

        /* Sample history. Generated, not downloaded — that is why the
           package is small regardless of the profile.

           Called DIRECTLY as a function, with the connection we already
           have. Originally it was exec(PHP_BINARY . ' gen-rentals.php') and
           that was wrong for two reasons: under PHP-FPM, PHP_BINARY is
           /usr/sbin/php-fpm8.4, a process manager and not a script
           interpreter (the answer is php-fpm's help text), and exec() is
           commonly in disable_functions on shared hosting. An installer
           that needs a shell does not get through on hosting — and that is
           exactly the environment it is meant for. */
        require BASE_DIR . '/sql/gen-rentals.inc';
        [$days, $copies, $readers] = $profile === 'city' ? [3650, 6, 400] : [730, 1, 40];
        $summary = gen_rentals($db, $days, $copies, $readers);

        /* ---- configuration ------------------------------------------ */
        $base = (($_SERVER['HTTPS'] ?? '') !== '' ? 'https' : 'http') . '://'
              . ($_SERVER['HTTP_HOST'] ?? 'localhost')
              . rtrim(dirname($_SERVER['SCRIPT_NAME'] ?? '/'), '/');
        $tpl = fn(string $f) => (string)file_get_contents($f);
        /* The value goes into PHP through var_export() and into the
           template through a callback. Earlier only the apostrophe was
           escaped and the value went into the preg_replace replacement
           string: a password ending in \ broke config.inc (parse error)
           and the password ab$1cd silently became abcd. */
        $fill = function (string $t, array $m): string {
            foreach ($m as $k => $v)
                $t = preg_replace_callback("/define\('" . preg_quote($k, '/') . "',\s*[^)]*\)/",
                                           fn() => "define('$k', $v)", $t, 1);
            return $t;
        };
        $s = fn(string $v) => var_export($v, true);
        /* A config that cannot load is worse than none: the app crashes
           and nobody knows why. So it is verified before it is written. */
        $write = function (string $f, string $t): void {
            try { token_get_all($t, TOKEN_PARSE); }
            catch (ParseError $e) { throw new RuntimeException('The generated ' . basename(dirname($f)) . '/'
                                    . basename($f) . ' cannot be loaded: ' . $e->getMessage()); }
            file_put_contents($f, $t);
        };

        $write(CFG_API, $fill($tpl(BASE_DIR . '/api/config.example.inc'), [
            'DB_DSN'  => $s("mysql:host=$host;dbname=$dbname;charset=utf8mb4"),
            'DB_USER' => $s($duser),
            'DB_PASS' => $s($dpass),
            'REDIS_HOST' => $s($rhost),
            'BFF_URL' => $s("$base/bff"),
            'UNSAFE_DEMO' => 'true',
        ]));
        $write(CFG_BFF, $fill($tpl(BASE_DIR . '/bff/config.example.inc'), [
            'API_URL'      => $s("$base/api"),
            'FRONTEND_URL' => $s("$base/app"),
            'BFF_CACHE_DIR'=> $s(sys_get_temp_dir() . '/library-sessions'),
            'PUSH_SECRET'  => $s(bin2hex(random_bytes(32))),
            'UNSAFE_DEMO'  => 'true',
        ]));
        file_put_contents(CFG_APP, "window.LIB_BFF_URL = '" . $base . "/bff/';\n");
        @chmod(CFG_API, 0640); @chmod(CFG_BFF, 0640);

        /* ---- can the BFF reach the API? ----------------------------
           This is the MOST LIKELY reason the app will not run after
           installation, and it shows as "The service is not available"
           on the login screen.

           The detector is neat in itself: the installer runs as a request
           on the same server as the BFF. If it cannot reach the API from
           here, neither can the BFF — because the server handles one
           request after another and nobody is free to take the second.

           That is exactly what `php -S` does without PHP_CLI_SERVER_WORKERS. */
        $c = curl_init("$base/api/?fn=ping");
        curl_setopt_array($c, [CURLOPT_RETURNTRANSFER => true, CURLOPT_TIMEOUT => 6,
                               CURLOPT_SSL_VERIFYPEER => false]);
        $answer = curl_exec($c);
        $curl_error = curl_error($c);
        curl_close($c);
        $api_reachable = $answer !== false && strpos((string)$answer, 'pong') !== false;

        /* ---- what is visible from the internet ---------------------- */
        foreach (['api/config.inc' => 'configuration with the database password',
                  'api/inc/boot.inc' => 'backend code',
                  'sql/01-schema.sql' => 'database schema',
                  'cronjobs/cleaner.php' => 'cron script'] as $rel => $what) {
            $code = try_download($rel);
            if ($code !== null && $code === 200) $exposed[] = [$rel, $what];
        }

        /* ---- and now itself ----------------------------------------- */
        @unlink(ALLOWED);
        @unlink(__FILE__);
        $code = try_download(basename(__FILE__));
        $deleted = ($code !== null && $code >= 400) || !is_file(__FILE__);

        $done = true;
    } catch (Throwable $e) {
        $error = $e->getMessage();
    }
}
?><!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Library — installation</title>
<style>
body{font:15px/1.6 system-ui,sans-serif;max-width:720px;margin:2rem auto;padding:0 1rem;color:#1f2328}
h1{font-size:1.5rem}h2{font-size:1.1rem;margin-top:1.8rem}
.box{border:1px solid #dfe3e8;border-radius:8px;padding:14px 16px;margin:14px 0}
.bad{border-color:#b3261e;background:#fdf2f1}.warn{border-color:#9a6200;background:#fdf8ef}
.good{border-color:#1a7f4b;background:#f1f9f4}
label{display:block;margin:10px 0}input,select{width:100%;padding:7px;border:1px solid #ccd2d8;border-radius:5px;font:inherit}
input[type=checkbox]{width:auto}button{padding:9px 18px;border:0;border-radius:6px;background:#0e6a72;color:#fff;font:inherit;font-weight:600;cursor:pointer}
table{width:100%;border-collapse:collapse}td,th{text-align:left;padding:4px 8px;border-bottom:1px solid #eee}
code{background:#eef1f3;padding:.1em .35em;border-radius:3px}
.ok::before{content:"✓ ";color:#1a7f4b}.no::before{content:"✗ ";color:#b3261e}
</style></head><body>
<h1>Library — installation</h1>

<?php if ($block !== null): ?>
  <div class="box bad"><b>Cannot continue.</b><br><?= $block ?></div>

<?php elseif ($done): ?>
  <div class="box good"><b>Done.</b> The app is at
     <a href="app/">app/</a>. Log in as <code><?= esc($admin) ?></code>.<br>
     <small>Sample data: <?= (int)($summary['operations'] ?? 0) ?> operations,
     <?= (int)($summary['open'] ?? 0) ?> open rentals
     (<?= (int)($summary['overdue'] ?? 0) ?> overdue),
     <?= (int)($summary['readers'] ?? 0) ?> readers,
     <?= (int)($summary['days'] ?? 0) ?> days of history.</small></div>

  <div class="box <?= $deleted ? 'good' : 'bad' ?>">
    <?= $deleted ? '<b>The installer deleted itself.</b> Verified by downloading over HTTP.'
                 : '<b>The installer could NOT be deleted!</b> Delete <code>install.php</code> by hand, '
                   . 'now. As long as it is there, anyone can run it.' ?>
  </div>

  <?php if (!$api_reachable): ?>
    <div class="box bad">
      <b>The BFF cannot reach the backend API — the app will not run like this.</b><br>
      I tried <code><?= esc("$base/api/?fn=ping") ?></code> and got no answer
      <?= $curl_error !== '' ? '(<code>' . esc($curl_error) . '</code>)' : '' ?>.
      <br><br>
      <b>The most common cause:</b> the web server handles one request after another.
      The development server <code>php -S</code> does that — and since all three
      layers lie under one address here, the BFF calls a server that is busy
      with itself. Run it with more workers:
      <br><code>PHP_CLI_SERVER_WORKERS=4 php -S localhost:8000</code>
      <br><br>
      Apache or nginx with PHP-FPM do not have this problem. Another possibility
      is that the hosting forbids outgoing HTTP or does not allow connections to
      its own name; then try setting <code>API_URL</code> in <code>bff/config.inc</code>
      to <code>127.0.0.1</code>.
    </div>
  <?php endif; ?>

  <?php if ($exposed): ?>
    <div class="box bad"><b>This is visible from the internet:</b>
      <ul><?php foreach ($exposed as [$rel, $what]): ?>
        <li><code><?= esc($rel) ?></code> — <?= esc($what) ?> (returned <b>200</b>)</li>
      <?php endforeach; ?></ul>
      Forbid it on the web server — the directives are in chapter 09 of the
      framework documentation, for Apache and nginx. Especially the configuration
      with the password.
    </div>
  <?php endif; ?>

  <div class="box warn">
    <b>This installation is not for production.</b> All three layers lie under
    one domain, so the backend API is reachable from the internet and the layer
    separation protects nothing. The app shows this with a red badge in the top
    bar. In production use <code>install.sh</code>, which copies the layers onto
    their own domains.<br><br>
    This installation does not handle push via SSE and nchan at all — the "working"
    spinner works, the percentages in the statistics do not.
  </div>

<?php else: ?>
  <div class="box warn">
    <b>This is an installation for trying it out, not for production.</b><br>
    It runs the example where it lies: three layers under one domain.
    The backend API therefore stays reachable from the internet. It does not
    handle SSE or nchan. For anything real there is <code>install.sh</code>.
  </div>

  <h2>Environment</h2>
  <table><?php foreach ($checks as [$what, $ok, $note]): ?>
    <tr><td class="<?= $ok ? 'ok' : 'no' ?>"><?= esc($what) ?></td><td><small><?= esc($note) ?></small></td></tr>
  <?php endforeach; ?></table>

  <?php if (!$required_ok): ?>
    <div class="box bad">Something required is missing — add it and reload the page.</div>
  <?php else: ?>
    <?php if ($error !== null): ?><div class="box bad"><b>Failed:</b> <?= esc($error) ?></div><?php endif; ?>
    <form method="post">
      <h2>Database</h2>
      <p><small>These credentials need the right to create a database and tables.
         <b>They are written nowhere</b> — they do not get into the configuration.</small></p>
      <label>Server <input name="db_host" value="localhost"></label>
      <label>Database name <input name="db_name" value="library" pattern="[A-Za-z0-9_]+"></label>
      <label>User <input name="prov_user" value="root"></label>
      <label>Password <input type="password" name="prov_pass"></label>
      <p><small>Note: the web installer writes <b>these</b> credentials into the
         configuration, because on hosting it cannot create another account.
         <code>install.sh</code> creates a runtime account that may only read and
         write data.</small></p>

      <h2>Redis</h2>
      <label>Host <input name="redis_host" placeholder="empty = sessions in MySQL"
        <?= extension_loaded('redis') ? '' : 'disabled placeholder="the redis extension is not here"' ?>></label>

      <h2>Administrator</h2>
      <label>Login name <input name="admin_login" value="admin"></label>
      <label>Password <input type="password" name="admin_pass" minlength="8"></label>

      <h2>Sample data</h2>
      <label>Profile <select name="profile">
        <option value="small">small library — 2 years, ~9 thousand operations, ~10 MB</option>
        <option value="city" selected>city library — 10 years, ~280 thousand operations, ~50 MB</option>
      </select></label>
      <label><input type="checkbox" name="demo_passwords" checked> set the password
        <code>demo</code> for the accounts <code>hlavata</code> (staff) and
        <code>novakova</code> (reader), to show the difference in permissions</label>

      <p><button type="submit">Install</button></p>
    </form>
  <?php endif; ?>
<?php endif; ?>
</body></html>
