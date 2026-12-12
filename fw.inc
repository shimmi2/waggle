<?php
/* =====================================================================
 *  fw.inc — the server side of Waggle
 *  https://github.com/shimmi2/waggle
 *
 *  Copyright 2026 Tomáš Šimek
 *  SPDX-License-Identifier: Apache-2.0
 *  Full licence text: the LICENSE file, or
 *  http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Protocol: NDJSON, one batch {"v":1,"cmds":[...]} per line.
 *  The framework does NOT deal with the database or escaping for the
 *  target context. It guarantees only input hygiene: a scalar string of
 *  bounded length without NUL.
 * ===================================================================== */

/* Defaults. A project can override them by defining them BEFORE it
   loads fw.inc — see api/config.inc. */
/* FW_RELEASE is the library release, FW_V the protocol version on the
   wire. They change independently: the protocol stays 1 until the batch
   format changes. Without this number there was no way to tell what a
   running project contains. */
/* Input and output hygiene lives next door, in io.inc — a layer that must
   not know about Waggle needs it too, and two copies would drift apart.
   The file must lie NEXT TO this one; tools/fwdeploy.sh ships them
   together. */
require_once __DIR__ . '/io.inc';

defined('FW_RELEASE')    || define('FW_RELEASE', '2.0.0');
defined('FW_V')          || define('FW_V', 1);
/* '' = no CORS, the BFF is on the same origin as the app (default);
   '*' = reflect any Origin; or a comma-separated list of addresses:
   'https://app.example.com,https://admin.example.com'. */
defined('FW_CORS')       || define('FW_CORS', '');
defined('FW_DEBUG')      || define('FW_DEBUG', false);    // true = errors reveal paths
defined('FW_STREAM_PAD') || define('FW_STREAM_PAD', 8192); // see fw_stream_start()

$FW_QUEUE   = [];      // queue of commands waiting to be sent
$FW_STARTED = false;   // have the headers gone out? (decides how an error is reported)
$FW_DIRECT  = null;    // start_direct_answer() in progress
$FW_DONE    = false;   // guard against finishing twice

/* ---------------------------------------------------------------------
 *  OUTPUT
 *  send_answer()   only queues           -> the response is atomic
 *  flush_answer()  sends the queue now   -> only for the async case
 *  finish_answer() sends and ends
 * ------------------------------------------------------------------- */

function send_answer(array $cmds): void {
    global $FW_QUEUE;
    if (isset($cmds['op'])) $cmds = [$cmds];          // allow a single command too
    foreach ($cmds as $c) $FW_QUEUE[] = $c;
}

function fw_start_output(): void {
    global $FW_STARTED;
    if ($FW_STARTED) return;
    $FW_STARTED = true;
    header('Content-Type: application/x-ndjson; charset=utf-8');
    header('Cache-Control: no-store');
    header('X-Accel-Buffering: no');                   // so the proxy does not hold the stream back
    if (function_exists('apache_setenv')) @apache_setenv('no-gzip', '1');
    @ini_set('zlib.output_compression', '0');
    fw_cors();
}

/* CORS — so the BFF can live on a different host than the frontend in
 *  production.
 *
 *  FW_CORS is '' (no CORS), '*' (reflects any Origin), or a
 *  comma-separated list of addresses. The default is '': while the app
 *  and the BFF share an origin, CORS is not needed and should not be
 *  opened. Whoever splits them onto hosts turns CORS on deliberately —
 *  with '*' or a list.
 *
 *  '*' alone is not a hole: the session token travels in a header and is
 *  kept in localStorage, so a foreign page cannot reach it and gets only
 *  the login screen. For an app that relies on a cookie (typically a
 *  migrated monolith) it is a crucial difference — use a list there.
 *
 *  With '' the headers are not touched at all, not even removed: a
 *  project that builds CORS itself does not lose its own. */
function fw_cors(): void {
    if (FW_CORS === '') return;
    $o = in_header('Origin');
    if ($o === '') return;

    if (FW_CORS !== '*') {
        $ok = false;
        foreach (explode(',', FW_CORS) as $p)
            if (rtrim(trim($p), '/') === rtrim($o, '/')) { $ok = true; break; }
        if (!$ok) {
            /* Sending nothing is the right answer: the browser blocks the
               connection itself and the server need not decide between
               403 and silence. */
            header_remove('Access-Control-Allow-Origin');
            header_remove('Access-Control-Allow-Credentials');
            header('Vary: Origin');
            return;
        }
    }
    header('Access-Control-Allow-Origin: ' . $o);
    header('Access-Control-Allow-Credentials: true');
    header('Vary: Origin');
}

function fw_stray(): string {
    return ob_get_level() > 0 ? (string)ob_get_contents() : '';
}

function flush_answer(): void {
    global $FW_QUEUE;
    $stray = fw_stray();
    if (ob_get_level() > 0) ob_clean();
    if ($stray !== '' && FW_DEBUG)
        $FW_QUEUE[] = ['op' => 'debug', 'message' => 'uncaught PHP output', 'data' => $stray];
    if (!$FW_QUEUE) return;
    fw_start_output();
    echo json_text(['v' => FW_V, 'cmds' => array_values($FW_QUEUE)]), "\n";
    $FW_QUEUE = [];
    fw_pump();
}

/* PHP-FPM has its own output_buffering (typically 4096) BELOW our
   buffer. A bare ob_flush() would only pour the batch into it and the
   client would see it after 4 kB fill up. So push through all levels
   and then flush(). */
function fw_pump(): void {
    for ($i = ob_get_level(); $i > 0; $i--) @ob_flush();
    @flush();
}

function finish_answer(): void {
    global $FW_DONE;
    if ($FW_DONE) return;
    $FW_DONE = true;
    flush_answer();
}

/* Error: before the first byte -> HTTP status, after it -> error command. */
function throw_http_error(int $code, string $msg): void {
    global $FW_STARTED, $FW_QUEUE, $FW_DONE;
    if (!$FW_STARTED) {
        if (ob_get_level() > 0) ob_clean();
        http_response_code($code);
        $FW_QUEUE = [['op' => 'error', 'code' => $code, 'message' => $msg]];
    } else {
        $FW_QUEUE[] = ['op' => 'error', 'code' => $code, 'message' => $msg];
    }
    $FW_DONE = false;
    finish_answer();
    exit;
}

/* Starts a stream. Call only from an endpoint that sends batches
   continuously.

   Apache (mod_proxy_fcgi + core output filter) holds the first ~8 kB of
   output regardless of flush(). For a normal response it does not
   matter — it arrives at once — but with a progress bar the first ~40 %
   would appear together, late. The padding fills the buffer and the
   stream starts immediately.

   A line of only spaces is dropped by the client in Fw.line() (trim ->
   empty), so it does not cost a single JSON.parse.

   A cleaner but global alternative: flushpackets=on for proxy_fcgi. */
function fw_stream_start(): void {
    fw_start_output();
    echo str_repeat(' ', FW_STREAM_PAD), "\n";
    fw_pump();
}

/* ---------------------------------------------------------------------
 *  BUSY — a "working" overlay over an element.
 *
 *  On its own this only builds one command. It is useful only when it
 *  reaches the client BEFORE the result — by stream (fw_stream_start +
 *  fw_pump) or by push (fw_publish). Sent in the same batch as the slow
 *  work it solves nothing, because the batch arrives with it.
 * ------------------------------------------------------------------- */

/* Tells the agent what is visible in a window (docs/18). Text or an
 * array; the endpoint's author decides what is in it. Sent AFTER the
 * html of the same window, because redrawing deletes the old info.
 *
 *     send_answer(fw_ai_info('screen books, filtered_by: genre 5, displayed ids: 1,2,3'));
 *
 * Ids, filters and screen names belong here. Texts from other people
 * (notes, reviews) do NOT: the model would read them as part of its
 * instructions. */
function fw_ai_info($info, string $win = 'main'): array {
    return ['op' => 'ai_info', 'win' => $win, 'info' => $info];
}

/* Deep link. A client with deepLinks sends the fw_route parameter to
 * index at start — the content of the address hash, e.g.
 * "function=books&q=x". But anyone who sends the user a link can write
 * the hash, so ONLY a screen the BFF explicitly lists opens. Actions
 * (do_delete…) never belong on the list: an external link would perform
 * them in the name of whoever clicked.
 *
 *     if ($function === 'index' && ($r = fw_route(['books', 'genres']))) {
 *         [$function, $p] = $r;
 *         $_REQUEST += $p;     // the real request wins
 *     }
 *
 * The order matters: parameters from the link are only ADDED. What the
 * client sent itself (Fw.init params — skin, language, tenant) the link
 * does not overwrite.
 *
 * Returns [function, params], or null when the link is missing or
 * points elsewhere. */
function fw_route(array $screens): ?array {
    $r = in_str('fw_route', 2048);
    if ($r === '') return null;
    parse_str($r, $p);
    $fn = $p['function'] ?? '';
    if (!is_string($fn) || !is_word($fn) || !in_array($fn, $screens, true)) return null;
    /* From a foreign link only plain values: nested arrays (a[b]=…) would
       slip data in where the server reads in_rows(). */
    $p = array_filter($p, 'is_string');
    unset($p['function'], $p['fw_route']);
    return [$fn, $p];
}

function fw_busy(string $sel, string $text = '', ?int $pct = null): array {
    $c = ['op' => 'busy', 'sel' => $sel];
    if ($text !== '')     $c['text'] = $text;
    if ($pct !== null)    $c['pct']  = $pct;
    return $c;
}

function fw_busy_done(string $sel, ?string $text = null): array {
    return ['op' => 'busy', 'sel' => $sel, 'state' => 'done', 'text' => $text ?? fw_t('Done')];
}

function fw_busy_off(string $sel): array {
    return ['op' => 'busy', 'sel' => $sel, 'state' => 'off'];
}

/* ---------------------------------------------------------------------
 *  PUSH — publishing a batch to nchan.
 *  A short POST to localhost, no permanently running PHP process.
 *  Returns false when the broker is down; the caller may decide.
 * ------------------------------------------------------------------- */

/* $key signs the batch. The channel token cannot replace it: the token
   is also the channel name, so everyone allowed to publish knows it —
   signing with it would mean writing the key on the door it locks. The
   key reaches the client with the subscribe command, i.e. in a server
   response, and never passes through the channel.
   Without a key the client accepts only commands from Fw.access.push,
   i.e. drawing that cannot run code. With a key anything — html too. */
function fw_publish(string $pub_url, string $token, array $cmds,
                    float $timeout = 2.0, string $key = '', bool $from_agent = false): bool {
    /* When called by the agent (docs/15) nothing is pushed. The screen it
       asked for reaches the user only after their consent — whereas
       progress the endpoint sent by itself would jump into all tabs at
       once and stay there after a rejection. Returns true: for the
       endpoint nothing happened. A push that must go through anyway
       asks for it with the last parameter. */
    if (!$from_agent && in_agentic()) return true;

    if (isset($cmds['op'])) $cmds = [$cmds];

    if ($key !== '') {
        /* EXACTLY the text that is sent is signed, and it is sent as a
           string. If an array were signed and the client serialised it
           again, the json_encode and JSON.stringify implementations
           would drift and the signature would sometimes fail for no
           obvious reason. */
        $inner = json_text(array_values($cmds));
        $body = json_text(['v'   => FW_V,
                           'sig' => hash_hmac('sha256', $inner, $key),
                           'p'   => $inner]);
    } else {
        $body = json_text(['v' => FW_V, 'cmds' => array_values($cmds)]);
    }
    return fw_publish_raw($pub_url, $token, $body, $timeout);
}

/* Agent message (protocol v2, docs/16). ALWAYS signed, in full,
   including metadata — hence the key is mandatory. $msg carries
   mcp_session, seq, caller and one of block / cmds / step / expired. */
function fw_publish_agent(string $pub_url, string $token, array $msg,
                          string $key, float $timeout = 2.0): bool {
    if ($key === '') { error_log('[fw] agent message without a key is not sent'); return false; }
    $inner = json_text(['v' => 2] + $msg);
    return fw_publish_raw($pub_url, $token,
        json_text(['v' => 2, 'sig' => hash_hmac('sha256', $inner, $key), 'p' => $inner]), $timeout);
}

/* The actual POST to the broker. Call fw_publish() or fw_publish_agent(). */
function fw_publish_raw(string $pub_url, string $token, string $body, float $timeout): bool {
    $ctx = stream_context_create(['http' => [
        'method'        => 'POST',
        'header'        => "Content-Type: application/json\r\nContent-Length: " . strlen($body) . "\r\n",
        'content'       => $body,
        'timeout'       => $timeout,
        'ignore_errors' => true,
    ]]);

    $sep = strpos($pub_url, '?') === false ? '?' : '&';
    $r = @file_get_contents($pub_url . $sep . 'token=' . rawurlencode($token), false, $ctx);
    if ($r === false) return false;

    /* nchan answers 201/202 when someone listens, 202 even when nobody does. */
    foreach ($http_response_header ?? [] as $h)
        if (strncmp($h, 'HTTP/', 5) === 0) {
            $status = (int)substr($h, 9, 3);
            if ($status >= 400)
                error_log("[fw] push refused, HTTP $status, " . strlen($body) . ' bytes'
                          . ($status === 413 ? ' - raise client_max_body_size for /nchan/pub' : ''));
            return $status < 400;
        }
    return true;
}

/* ---------------------------------------------------------------------
 *  SERVING PAGES DIRECTLY
 *  The original files are changed only slightly; a buffer captures
 *  their output.
 * ------------------------------------------------------------------- */

function start_direct_answer(array $cmd): void {
    global $FW_DIRECT;
    $FW_DIRECT = $cmd + ['op' => 'html'];
    ob_start();                                        // nested buffer for the content
}

function finish_direct_answer(): void {
    global $FW_DIRECT;
    if ($FW_DIRECT === null) return;
    $c = $FW_DIRECT; $FW_DIRECT = null;
    $c['content'] = (string)ob_get_clean();
    send_answer($c);
}

/* ---------------------------------------------------------------------
 *  BOOTSTRAP — call as the first line of the endpoint.
 * ------------------------------------------------------------------- */

function fw_boot(): void {
    @ini_set('display_errors', '0');                   // a notice must not break NDJSON
    /* BEWARE: there used to be ob_end_flush() here, although the comment
       said "discard". Flushing the implicit buffer sends what is in it —
       and thereby commits the response with PHP's default headers. All
       later header() calls in fw_start_output() and fw_cors() then fail
       with "headers already sent", the response goes out as text/html
       WITHOUT Access-Control-Allow-Origin and the browser reports a CORS
       error. A single stray byte before fw_boot() is enough. We discard,
       as the comment always promised. */
    while (ob_get_level() > 0) @ob_end_clean();        // discard PHP-FPM's implicit buffer
    @ini_set('implicit_flush', '1');
    ob_start();                                        // a single level: our capture buffer
    register_shutdown_function('fw_shutdown');
    /* CORS headers have nothing to do with the HTTP status, so we can send
       them right away — so the client gets them even when the response
       breaks later. fw_start_output() then only repeats them into the
       same set. */
    fw_cors();
    /* The user's language, sent by the client with every request. It only
       chooses the text table; the project may override it after fw_boot(),
       e.g. from the user's profile. */
    if (in_has('fw_lang')) fw_lang(in_str('fw_lang', 16));
    if (($_SERVER['REQUEST_METHOD'] ?? '') === 'OPTIONS') {   // CORS preflight
        fw_cors();
        header('Access-Control-Allow-Methods: GET, POST, OPTIONS');
        header('Access-Control-Allow-Headers: X-App-Session, X-App-Serial, Content-Type');
        header('Access-Control-Max-Age: 86400');
        http_response_code(204);
        exit;
    }
}

function fw_shutdown(): void {
    global $FW_STARTED;
    $e = error_get_last();
    if ($e && in_array($e['type'], [E_ERROR, E_PARSE, E_CORE_ERROR, E_COMPILE_ERROR], true)) {
        $msg = FW_DEBUG ? "{$e['message']} @ {$e['file']}:{$e['line']}" : fw_t('Internal server error');
        if (!$FW_STARTED) { if (ob_get_level() > 0) ob_clean(); http_response_code(500); }
        send_answer(['op' => 'error', 'code' => 500, 'message' => $msg]);
    }
    finish_answer();
}
