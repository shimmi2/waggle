<?php
/* =====================================================================
 *  api_throttle.inc — limiting login attempts
 *
 *  The main reason it is here is not a guessed password. It is the COST
 *  OF VERIFICATION: password_verify() with bcrypt takes about 150 ms on
 *  an ordinary machine, while an increment in Redis takes 0.07 ms. Six
 *  attackers in parallel saturate a core without guessing anything. The
 *  throttle protects the server from the cost of its own hashing.
 *
 *  That is why it is called BEFORE looking up the user, not just before
 *  verifying the password — flooding thus does not even touch the
 *  database.
 *
 *  Two separate keys:
 *    ip:1.2.3.4         How much one address tries, on any names.
 *                       A higher limit: a whole company network or a
 *                       whole mobile operator sits behind one address.
 *    ipuser:1.2.3.4|nm  How much one address tries on one name.
 *                       It must not be by the name ALONE — an attacker
 *                       would fail five times on 'admin' from anywhere
 *                       and lock the rightful user out, forever. This
 *                       way they only lock their own pair; admin from
 *                       another address logs in.
 *
 *  So an account is NEVER locked permanently, only refused within a
 *  window. After it, it is back by itself, without the admin.
 * ===================================================================== */

/* The client's IP, not the BFF's.

   In a three-tier deployment only the BFF calls this API, so REMOTE_ADDR
   is always the BFF's address. The ip: key would then be one for
   everybody: twenty failures on any names and every login of anyone
   returns 429, forever and without an account. So the BFF sends the
   client's IP in the client_ip parameter next to the name and password.

   The parameter is accepted ONLY from the BFF. Whoever reaches the API
   directly (an installation under one domain) would otherwise set it
   themselves and escape the throttle. The BFF is recognised by its
   address: on the same machine it is loopback or the server's own
   address, otherwise whatever is in BFF_IPS. From anyone else
   REMOTE_ADDR applies. */
function client_ip(): string {
    $remote = (string)($_SERVER['REMOTE_ADDR'] ?? '');
    $bff = (defined('BFF_IPS') && BFF_IPS !== '')
         ? array_map('trim', explode(',', BFF_IPS))
         : ['127.0.0.1', '::1', (string)($_SERVER['SERVER_ADDR'] ?? '')];
    if ($remote !== '' && in_array($remote, $bff, true)) {
        $ip = in_str('client_ip', 45);
        if (filter_var($ip, FILTER_VALIDATE_IP) !== false) return $ip;
    }
    return $remote !== '' ? $remote : '0.0.0.0';
}

function throttle_keys(string $login): array {
    /* The pair is hashed: IPv6 (45 characters) and a name (64) would not
       fit into lf_key VARCHAR(64), and truncated keys would mix up. */
    $ip = client_ip();
    return ['ip:' . $ip,
            'ipuser:' . substr(hash('sha256', $ip . '|' . mb_strtolower($login)), 0, 40)];
}

function throttle_check(string $login): void {
    [$kip, $kuser] = throttle_keys($login);
    $limits = ['ip' => (int)LOGIN_FAIL_PER_IP, 'user' => (int)LOGIN_FAIL_PER_USER];

    if ($r = redis()) {
        $a = (int)$r->get(REDIS_PREFIX . 'fail.' . $kip);
        $b = (int)$r->get(REDIS_PREFIX . 'fail.' . $kuser);
    } else {
        $a = (int)q_val("SELECT COUNT(*) FROM login_fails WHERE lf_key=? AND lf_when > NOW() - INTERVAL ? SECOND",
                        [$kip, (int)LOGIN_FAIL_WINDOW]);
        $b = (int)q_val("SELECT COUNT(*) FROM login_fails WHERE lf_key=? AND lf_when > NOW() - INTERVAL ? SECOND",
                        [$kuser, (int)LOGIN_FAIL_WINDOW]);
    }
    if ($a >= $limits['ip'] || $b >= $limits['user'])
        api_error(429, 'Too many login attempts. Please try again shortly.');
}

function throttle_fail(string $login): void {
    [$kip, $kuser] = throttle_keys($login);

    if ($r = redis()) {
        /* INCR is atomic, so no races. EXPIRE is set only on the first
           increment — otherwise the window could be pushed forward forever
           and the attacker would never get out of it, which is needlessly
           cruel. */
        foreach ([$kip, $kuser] as $k)
            if ($r->incr(REDIS_PREFIX . 'fail.' . $k) === 1)
                $r->expire(REDIS_PREFIX . 'fail.' . $k, (int)LOGIN_FAIL_WINDOW);
        return;
    }

    /* For the MySQL variant this matters: once a key is over the limit,
       we STOP inserting. Without that every failed attempt is a disk
       write and the attacker chokes you with the throttle — the
       protection would become an amplifier. This way the number of
       writes is capped. */
    foreach ([$kip => (int)LOGIN_FAIL_PER_IP, $kuser => (int)LOGIN_FAIL_PER_USER] as $k => $limit) {
        $n = (int)q_val("SELECT COUNT(*) FROM login_fails WHERE lf_key=? AND lf_when > NOW() - INTERVAL ? SECOND",
                        [$k, (int)LOGIN_FAIL_WINDOW]);
        if ($n < $limit) q("INSERT INTO login_fails (lf_key) VALUES (?)", [$k]);
    }
}

function throttle_ok(string $login): void {
    [$kip, $kuser] = throttle_keys($login);
    if ($r = redis()) { $r->del(REDIS_PREFIX . 'fail.' . $kip, REDIS_PREFIX . 'fail.' . $kuser); return; }
    q("DELETE FROM login_fails WHERE lf_key IN (?,?)", [$kip, $kuser]);
}
