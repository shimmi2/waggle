<?php
/* =====================================================================
 *  session_cache.inc — the BFF's short memory of who is logged in
 *
 *  The BFF needs to know three things to run the app: id, name and
 *  permissions. It gets them at login and then remembers them for a
 *  minute, so it does not ask the backend on every click.
 *
 *  It is a DELIBERATE trade-off and worth knowing what it buys and what
 *  it costs:
 *
 *    buys      one HTTP call less per click, i.e. 43 ms
 *    costs     when a user's permissions change, they may see a menu
 *              item for up to a minute that they no longer have the
 *              right to
 *
 *  The latter heals itself: they click, the backend returns 403, they get
 *  a message, and once the cache expires the menu is redrawn correctly.
 *  Data are NEVER at risk — the backend verifies permissions itself on
 *  every call and knows nothing about this cache.
 *
 *  The directory BELONGS OUTSIDE THE DOCROOT. It holds the id, name and
 *  permissions of logged-in users; whoever puts it on the web serves that
 *  to strangers. The file name is a hash of the token, not the token
 *  itself — so no session can be replayed from a directory listing or a
 *  backup.
 * ===================================================================== */

function cache_path(string $session): string {
    return rtrim(BFF_CACHE_DIR, '/') . '/' . hash('sha256', $session) . '.json';
}

function cache_dir_ready(): bool {
    $d = rtrim(BFF_CACHE_DIR, '/');
    if (is_dir($d)) {
        if (is_writable($d)) return true;
        /* Typically root created it once from the command line. The app
           would keep running, only silently going to the backend on every
           click. */
        error_log('[library-bff] cache: ' . $d . ' is not writable, running without it');
        return false;
    }
    /* 0700: no other user on the machine has any business looking in. */
    if (@mkdir($d, 0700, true)) return true;
    error_log('[library-bff] cache: cannot create ' . $d . ', running without it');
    return false;
}

function cache_get(string $session): ?array {
    if ($session === '' || !cache_dir_ready()) return null;
    $f = cache_path($session);
    $s = @stat($f);
    if (!$s) return null;
    /* The CREATION time, not the last access. If access counted, an
       active user would carry an old block for as long as they like — and
       fresh permissions matter most precisely for an active user. */
    if (time() - (int)$s['mtime'] > (int)BFF_CACHE_TTL) { @unlink($f); return null; }
    $d = json_decode((string)@file_get_contents($f), true);
    return is_array($d) ? $d : null;
}

function cache_put(string $session, array $block): void {
    if ($session === '' || !cache_dir_ready()) return;
    $f = cache_path($session);
    /* Write through a temporary file and rename. Without that another
       request could read half-written JSON and get empty permissions. */
    $t = $f . '.' . getmypid() . '.tmp';
    if (@file_put_contents($t, json_encode($block, JSON_UNESCAPED_UNICODE)) === false) return;
    @chmod($t, 0600);
    @rename($t, $f);
}

function cache_forget(string $session): void {
    if ($session === '') return;
    @unlink(cache_path($session));
}

/* ---------------------------------------------------------------------
 *  Who is asking. Returns the block, or null when nobody.
 *
 *  On a cache miss session_check is called once — i.e. THE SAME block
 *  login returns, because one function builds it on the backend.
 * ------------------------------------------------------------------- */
/* $refresh forces a query to the backend and skips the cache.
 *
 *  Reading screens trust the cache: when the block is a minute old, the
 *  menu is drawn with one item more than the person has the right to,
 *  and the backend refuses it anyway. A writing DIALOG is a different
 *  case — opening it over a dead session means the person fills in the
 *  form and loses the work only when saving. One extra call is cheap
 *  compared with that. */
function me(bool $refresh = false): ?array {
    global $SESSION;
    static $me = false;
    if ($me !== false && !$refresh) return $me;
    $me = null;

    if ($SESSION === '') return $me;

    if (!$refresh && ($c = cache_get($SESSION))) { $me = $c; return $me; }

    [$code, $data] = api_raw('session_check', [], $SESSION);
    if ($code !== 200 || !isset($data['me'])) return $me;      // 401 = nobody

    $me = $data['me'];
    cache_put($SESSION, $me);
    return $me;
}

/* Permissions. Used ONLY to decide what to draw — the backend decides
   what is allowed. That is why it does no harm that it rests on
   minute-old information. */
function may(string $priv): bool {
    $m = me();
    return $m !== null && in_array($priv, explode(',', (string)($m['us_acl'] ?? '')), true);
}
