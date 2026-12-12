<?php
/* =====================================================================
 *  cleaner.php — cleaning up things with a limited lifetime
 *
 *  DELIBERATELY WITHOUT A SHEBANG. PHP strips it only in CLI; when the
 *  file ends up under the web server, it sends it as text — and thereby
 *  sends a byte before the headers, so a later http_response_code() has
 *  nothing to set. The protection is the PHP_SAPI check a few lines
 *  below, not a shebang. So cron calls it with the interpreter:
 *  /usr/bin/php cleaner.php
 *
 *  Run from cron, say every five minutes:
 *      *_/5 * * * *  /usr/bin/php /path/cronjobs/cleaner.php
 *  (without the underscore, it is only here so it does not close the comment)
 *
 *  With Redis it is needed only for points 3 and 4; Redis expires sessions itself.
 *
 *  Cleans up four things:
 *    1. sessions in MySQL nobody has come back to for a long time
 *    2. failed-login counters after the window has passed
 *    3. the BFF's short cache (files older than its lifetime)
 *    4. agent conversations older than a day
 *
 *  None of it is critical for correctness — an expired session is
 *  refused even while its row still lies in the table, because the time
 *  is checked. This script only keeps the tables from growing forever.
 * ===================================================================== */

if (PHP_SAPI !== 'cli') { http_response_code(403); exit("cli only\n"); }

/* TWO configurations, because each layer knows only its own: the API the
   database, the BFF its cache directory. When the layers run on
   different machines, the script runs on each and the other path is
   simply not given. */
$o = getopt('', ['api-config::', 'bff-config::', 'quiet', 'help']);
if (isset($o['help'])) {
    fwrite(STDERR, "php cleaner.php [--api-config=…/api/config.inc] [--bff-config=…/bff/config.inc] [--quiet]\n");
    exit(0);
}
$cfg_api = $o['api-config'] ?? __DIR__ . '/../api/config.inc';
$cfg_bff = $o['bff-config'] ?? __DIR__ . '/../bff/config.inc';

$has_api = is_file($cfg_api); $has_bff = is_file($cfg_bff);
if (!$has_api && !$has_bff) {
    fwrite(STDERR, "found neither configuration ($cfg_api, $cfg_bff)\n");
    exit(1);
}
if ($has_api) require $cfg_api;
if ($has_bff) require $cfg_bff;

$quiet = isset($o['quiet']);
function say(string $s): void { global $quiet; if (!$quiet) echo "  $s\n"; }

$deleted = 0;

/* ---- 1 and 2: database --------------------------------------------- */
if (!$has_api) {
    say('no API configuration here — another machine cleans the database.');
} elseif (REDIS_HOST !== '' && class_exists('Redis')) {
    say('Redis is configured — it expires sessions and counters itself, nothing to do here.');
} else {
    try {
        $db = new PDO(DB_DSN, DB_USER, DB_PASS, [PDO::ATTR_ERRMODE => PDO::ERRMODE_EXCEPTION]);

        $s = $db->prepare("DELETE FROM sessions WHERE se_touched < NOW() - INTERVAL ? SECOND");
        $s->execute([(int)SESSION_TTL]);
        $n = $s->rowCount(); $deleted += $n;
        say("sessions: $n");

        $s = $db->prepare("DELETE FROM login_fails WHERE lf_when < NOW() - INTERVAL ? SECOND");
        $s->execute([(int)LOGIN_FAIL_WINDOW]);
        $n = $s->rowCount(); $deleted += $n;
        say("login counters: $n");
    } catch (Throwable $e) {
        fwrite(STDERR, "database: " . $e->getMessage() . "\n");
        exit(1);
    }
}

/* ---- 4: agent conversations older than a day (docs/17) --------------- */
$fm = __DIR__ . '/../mcp/fw-mcp.inc';
if (defined('MCP_DIR') && is_file($fm)) {
    require $fm;
    $n = mcp_cleanup(MCP_DIR);
    $deleted += $n;
    say("agent conversations: $n");
}

/* ---- 3: BFF cache --------------------------------------------------
   It may run on a different machine than the API; then this directory
   does not exist and that is not an error. */
$dir = defined('BFF_CACHE_DIR') ? rtrim(BFF_CACHE_DIR, '/') : '';
if ($dir !== '' && is_dir($dir)) {
    $ttl = defined('BFF_CACHE_TTL') ? (int)BFF_CACHE_TTL : 60;
    $n = 0;
    /* Delete by mtime, not by name. The name is a hash of the token, so
       nothing can be read from it — and that is intended. */
    foreach (glob($dir . '/*.json') ?: [] as $f)
        if (time() - (int)@filemtime($f) > $ttl && @unlink($f)) $n++;
    /* Forgotten .tmp files after a failed write. */
    foreach (glob($dir . '/*.tmp') ?: [] as $f)
        if (time() - (int)@filemtime($f) > 300 && @unlink($f)) $n++;
    $deleted += $n;
    say("BFF cache files: $n");
} elseif ($dir !== '') {
    say("BFF cache ($dir) is not here — it probably runs on another machine.");
}

say("deleted in total: $deleted");
exit(0);
