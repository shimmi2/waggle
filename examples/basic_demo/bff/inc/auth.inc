<?php
/* auth.inc — mock login for the demo. Settings are in config.inc.
   The session is a signed token, so no storage is needed. In a real app
   a database, Redis, anything goes here — the framework knows nothing
   about it. */

function auth_users(): array {
    return [
        'tomas' => ['name' => 'Tomáš Šimek', 'pass' => 'password', 'acl' => ['save_form', 'admin']],
        'guest' => ['name' => 'Guest',       'pass' => 'guest',    'acl' => []],
    ];
}

function b64u(string $s): string  { return rtrim(strtr(base64_encode($s), '+/', '-_'), '='); }
function b64ud(string $s): string { return (string)base64_decode(strtr($s, '-_', '+/')); }

function check_password(string $login, string $pass): ?array {
    $u = auth_users()[$login] ?? null;
    if ($u === null) return null;
    if (!hash_equals($u['pass'], $pass)) return null;
    return ['login' => $login, 'name' => $u['name'], 'acl' => $u['acl']];
}

/* The token is bound to the installation's serial number — a stolen
   token does not pass on another device. That is exactly what
   X-App-Serial is for. */
function make_session(array $u, string $serial): string {
    $p = b64u(json_encode(['u' => $u['login'], 's' => $serial, 'exp' => time() + AUTH_TTL],
                          JSON_UNESCAPED_UNICODE));
    return $p . '.' . b64u(hash_hmac('sha256', $p, AUTH_SECRET, true));
}

function session_user(string $token): ?array {
    if ($token === '') return null;
    $dot = strrpos($token, '.');
    if ($dot === false) return null;
    $p   = substr($token, 0, $dot);
    $sig = substr($token, $dot + 1);
    if (!hash_equals(b64u(hash_hmac('sha256', $p, AUTH_SECRET, true)), $sig)) return null;

    $d = json_decode(b64ud($p), true);
    if (!is_array($d) || ($d['exp'] ?? 0) < time())             return null;
    if (!hash_equals((string)($d['s'] ?? ''), in_header('X-App-Serial'))) return null;

    $u = auth_users()[$d['u']] ?? null;
    if ($u === null) return null;
    return ['login' => $d['u'], 'name' => $u['name'], 'acl' => $u['acl']];
}

function acl_check(?array $user, string $priv): bool {
    return $user !== null && in_array($priv, $user['acl'], true);
}
