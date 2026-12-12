<?php
/* =====================================================================
 *  boot.inc — backend API bootstrap
 *
 *  The response is ALWAYS JSON and always exactly one. An error goes as
 *  an HTTP code, not a flag in the body: 400 semantics, 401 not logged
 *  in, 403 no permission, 404 not found, 429 too many attempts, 500 our
 *  fault.
 *
 *  Why not an {"ok":false,...} envelope with code 200: this API is called
 *  from places other than our BFF too, and some endpoints may be replaced
 *  by a precomputed file on a CDN. The HTTP status is the one thing
 *  every client and every proxy reads the same way.
 * ===================================================================== */

declare(strict_types=1);

/* Not a single byte of output before the headers. A notice would break
   JSON as reliably as a syntax error. */
@ini_set('display_errors', '0');
while (ob_get_level() > 0) @ob_end_clean();

/* Input and output hygiene from the Waggle library. Loaded DIRECTLY, not
   through fw.inc — the backend API is not supposed to know about the
   protocol between the BFF and the browser. This is the only file it
   takes from there. */
require __DIR__ . '/io.inc';

$GLOBALS['api_done'] = false;

/* ---------------------------------------------------------------------
 *  RESPONSE
 * ------------------------------------------------------------------- */

function api_out(array $data, int $code = 200): void {
    if ($GLOBALS['api_done']) return;          // guard against a double response
    $GLOBALS['api_done'] = true;
    http_response_code($code);
    header('Content-Type: application/json; charset=utf-8');
    header('Cache-Control: no-store');
    echo json_text($data);   // the flags live in io.inc, one place for both layers
    exit;
}

/* Error. The text is meant for the USER — it goes into a red message —
   so it must not contain a table name or a path on disk. Details belong
   in the log, not in the response. */
function api_error(int $code, string $msg, string $log = ''): void {
    if ($log !== '') error_log("[library-api] $code: $log");
    api_out(['error' => $msg, 'code' => $code], $code);
}

/* The dry run (docs/20) got this far, so the operation would pass.
   Called right BEFORE the first write; does nothing on a real call. */
function check_only_ok(): void {
    if (!in_check_only()) return;
    if (db()->inTransaction()) db()->rollBack();
    api_out(['ok' => true, 'check_only' => true]);
}

/* A fatal error must not show as an empty response or as HTML with a
   path on disk. This is the last place where it can be caught. */
register_shutdown_function(function () {
    $e = error_get_last();
    if (!$e || !in_array($e['type'], [E_ERROR, E_PARSE, E_CORE_ERROR, E_COMPILE_ERROR], true)) return;
    error_log("[library-api] fatal: {$e['message']} @ {$e['file']}:{$e['line']}");
    if ($GLOBALS['api_done']) return;
    $GLOBALS['api_done'] = true;
    if (!headers_sent()) { http_response_code(500); header('Content-Type: application/json; charset=utf-8'); }
    echo json_encode(['error' => 'Internal server error', 'code' => 500,
                      'detail' => (defined('FW_DEBUG') && FW_DEBUG)
                                  ? "{$e['message']} @ {$e['file']}:{$e['line']}" : null]);
});

/* ---------------------------------------------------------------------
 *  DATABASE
 * ------------------------------------------------------------------- */

function db(): PDO {
    static $db = null;
    if ($db !== null) return $db;
    try {
        $db = new PDO(DB_DSN, DB_USER, DB_PASS, [
            PDO::ATTR_ERRMODE            => PDO::ERRMODE_EXCEPTION,
            PDO::ATTR_DEFAULT_FETCH_MODE => PDO::FETCH_ASSOC,
            /* Emulation off, so these are real prepared statements.
               Without it the placeholders are assembled in PHP and the
               whole injection protection rests on the quality of that
               assembly. */
            PDO::ATTR_EMULATE_PREPARES   => false,
        ]);
    } catch (Throwable $e) {
        api_error(500, 'The database is not available', 'PDO: ' . $e->getMessage());
    }
    return $db;
}

/* Shortcuts. All take an array of parameters — a value is never pasted
   into SQL directly, not even when "it is just a number". */
function q(string $sql, array $p = []): PDOStatement {
    /* Safety net: a dry run must not write, even when someone forgets
       check_only_ok() in an endpoint. Better an error than a silent write. */
    if (in_check_only() && strncasecmp(ltrim($sql), 'SELECT', 6) !== 0)
        api_error(500, 'Internal server error', 'write during a dry run: ' . $sql);
    try { $s = db()->prepare($sql); $s->execute($p); return $s; }
    catch (Throwable $e) { api_error(500, 'Database error', $e->getMessage() . ' | ' . $sql); }
}
function q_all(string $sql, array $p = []): array  { return q($sql, $p)->fetchAll(); }
function q_one(string $sql, array $p = []): ?array { $r = q($sql, $p)->fetch(); return $r === false ? null : $r; }
function q_val(string $sql, array $p = [])         { $r = q($sql, $p)->fetch(PDO::FETCH_NUM); return $r === false ? null : $r[0]; }

/* ---------------------------------------------------------------------
 *  REDIS (optional)
 *
 *  An empty REDIS_HOST means sessions are kept in MySQL. The caller
 *  cannot tell — it is decided only here and in api_session.inc.
 *
 *  A configured but unavailable Redis is error 503, NOT a switch to
 *  MySQL. It used to switch, and that splits the storage in two: a
 *  logout or a session cancel during the outage deletes the row in
 *  MySQL, but the key in Redis stays — and once Redis comes back, the
 *  logged-out token is valid again. The same goes for login counters:
 *  an outage would reset them. An outage of the session storage is an
 *  outage of logging in, nothing less.
 * ------------------------------------------------------------------- */

function redis(): ?Redis {
    static $r = false;
    if ($r !== false) return $r;
    $r = null;
    if (REDIS_HOST === '') return $r;
    if (!class_exists('Redis'))
        api_error(503, 'The service is temporarily unavailable', 'redis: REDIS_HOST is set but the redis extension is missing');
    try {
        $c = new Redis();
        if ($c->connect(REDIS_HOST, (int)REDIS_PORT, 1.0)) $r = $c;
    } catch (Throwable $e) { error_log('[library-api] redis: ' . $e->getMessage()); }
    if ($r === null) api_error(503, 'The service is temporarily unavailable', 'redis: connection failed');
    return $r;
}
