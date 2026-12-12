<?php
/* =====================================================================
 *  api_session.inc — sessions
 *
 *  The backend verifies the session ITSELF, on every call except login.
 *  The data is here and so is the main security — anything can be
 *  connected to this API, a mobile app for example, and none of it may
 *  rely on our BFF standing in front of it.
 *
 *  The storage is replaceable: Redis when configured, otherwise the
 *  sessions table. The caller cannot tell. Redis expires keys itself;
 *  for MySQL cronjobs/cleaner.php does it.
 *
 *  Both branches must do THE SAME, including cancelling all sessions of
 *  one user. MySQL gets it for free in the se_us_id column, Redis needs
 *  its own set ses.u.<id> for it. Whoever adds an operation here adds it
 *  to both branches — a branch the developer does not run would
 *  otherwise silently drift apart.
 *
 *  The block returned about the user is built by ONE function
 *  (session_block), used by both login and session_check. If two places
 *  built it, they would drift — and the BFF would get something
 *  different after refreshing its cache than it got at login.
 * ===================================================================== */

/* Session key. 32 bytes from random_bytes, i.e. 64 hex characters. */
function session_new_key(): string { return bin2hex(random_bytes(32)); }

/* --------------------------------------------------------------------- */

function session_store_put(string $key, array $data): void {
    $json = json_encode($data, JSON_UNESCAPED_UNICODE);
    if ($r = redis()) {
        $u = REDIS_PREFIX . 'ses.u.' . (int)$data['us_id'];
        $r->setex(REDIS_PREFIX . 'ses.' . $key, (int)SESSION_TTL, $json);
        $r->sAdd($u, $key);
        $r->expire($u, (int)SESSION_TTL);
        return;
    }
    q("INSERT INTO sessions (se_key, se_us_id, se_data) VALUES (?,?,?)
       ON DUPLICATE KEY UPDATE se_data=VALUES(se_data), se_touched=NOW()",
      [$key, (int)$data['us_id'], $json]);
}

/* $extend = false when the agent asks, not a human (docs/20). The session
   is extended only by the user's activity — otherwise an agent working in
   the background would keep it open forever, even long after the person
   left the computer. */
function session_store_get(string $key, bool $extend = true): ?array {
    if ($r = redis()) {
        $j = $r->get(REDIS_PREFIX . 'ses.' . $key);
        if ($j === false) return null;
        /* Extended on every use. The lifetime is thus measured from the
           last activity, not from the login. */
        if ($extend) $r->expire(REDIS_PREFIX . 'ses.' . $key, (int)SESSION_TTL);
        $d = json_decode((string)$j, true);
        if (!is_array($d)) return null;
        /* The user's set must live at least as long as their session,
           otherwise after an hour of activity the session could not be
           cancelled. */
        if ($extend) $r->expire(REDIS_PREFIX . 'ses.u.' . (int)$d['us_id'], (int)SESSION_TTL);
        return $d;
    }
    $row = q_one("SELECT se_data FROM sessions
                  WHERE se_key=? AND se_touched > NOW() - INTERVAL ? SECOND", [$key, (int)SESSION_TTL]);
    if (!$row) return null;
    if ($extend) q("UPDATE sessions SET se_touched=NOW() WHERE se_key=?", [$key]);
    $d = json_decode((string)$row['se_data'], true);
    return is_array($d) ? $d : null;
}

function session_store_del(string $key): void {
    /* The key stays in the set ses.u.<id>: it points to nothing, cancelling
       the user's sessions deletes it as a no-op, and it expires with the set. */
    if ($r = redis()) { $r->del(REDIS_PREFIX . 'ses.' . $key); return; }
    q("DELETE FROM sessions WHERE se_key=?", [$key]);
}

/* Cancels all sessions of the user except $keep. Called by every endpoint
   that changes permissions or the password — the block in the session
   holds the permissions from login time, and without this open sessions
   would keep them. */
function session_store_kill_user(int $us_id, string $keep = ''): void {
    if ($r = redis()) {
        $u = REDIS_PREFIX . 'ses.u.' . $us_id;
        foreach ((array)$r->sMembers($u) as $k) {
            if ($k === $keep) continue;
            $r->del(REDIS_PREFIX . 'ses.' . $k);
            $r->sRem($u, $k);
        }
        return;
    }
    q("DELETE FROM sessions WHERE se_us_id=? AND se_key<>?", [$us_id, $keep]);
}

/* ---------------------------------------------------------------------
 *  The block about the user. The ONLY place where it is created.
 *
 *  Hygiene applies here: ONLY what the BFF needs to run the app.
 *  Permissions, id, name. Not the number of rentals, not the e-mail, not
 *  the note — that is data, and data is fetched by a query. Once people
 *  start adding "and it would be handy to also…", nobody stops it.
 * ------------------------------------------------------------------- */
function session_block(array $u): array {
    return [
        'us_id'   => (int)$u['us_id'],
        'us_name' => (string)$u['us_name'],
        'us_acl'  => (string)$u['us_acl'],
    ];
}

/* ---------------------------------------------------------------------
 *  Verification. Returns the block, or ends with 401.
 * ------------------------------------------------------------------- */
function session_require(): array {
    $key = in_header('X-App-Session');
    if ($key === '' || !ctype_xdigit($key) || strlen($key) !== 64)
        api_error(401, 'You are not logged in');

    $d = session_store_get($key, !in_agentic() && !in_check_only());
    if ($d === null) api_error(401, 'Session expired, please log in again');

    $d['session'] = $key;
    return $d;
}

/* Permissions. The list in us_acl is comma-separated — the same as in
   the database, the same as in Redis. One representation everywhere. */
function acl_has(array $me, string $priv): bool {
    return in_array($priv, explode(',', (string)($me['us_acl'] ?? '')), true);
}

function acl_require(array $me, string $priv): void {
    if (!acl_has($me, $priv)) api_error(403, 'You do not have permission for this operation');
}
