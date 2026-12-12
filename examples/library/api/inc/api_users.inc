<?php
/* =====================================================================
 *  api_users.inc — login, session, user management
 *
 *  Every function in this file IS an endpoint and keeps the security
 *  template in this order:
 *
 *    1. inputs       2. semantics      3. session
 *    4. permission   5. work           6. response
 *
 *  Session before permission, because without an identity there is
 *  nothing to verify. Semantics before session, because it is cheap and
 *  a user who is not logged in thus never reaches anything expensive.
 * ===================================================================== */

/* ---------------------------------------------------------------------
 *  do_login — the only endpoint that does NOT require a session
 * ------------------------------------------------------------------- */
function ep_do_login(): void {
    /* 1. inputs */
    $login = in_str('login', 64);
    $pass  = in_str('password', 256);

    /* 2. semantics */
    if ($login === '' || $pass === '') api_error(400, 'Fill in both name and password');

    /* 3. throttle — BEFORE looking up the user, not just before verifying
          the password. Over the limit we answer in a tenth of a
          millisecond and the attack touches neither the database nor
          bcrypt. */
    throttle_check($login);

    /* 4. work */
    $u = q_one("SELECT us_id, us_name, us_acl, us_password, us_pwcrypttype
                FROM users WHERE us_login=? LIMIT 1", [$login]);

    /* A non-existent user is verified against a decoy hash. Without that
       we answer 150 ms sooner and reveal which accounts exist.

       It MUST be a VALID bcrypt hash with the SAME cost PASSWORD_DEFAULT
       uses. password_verify() rejects an invalid string in a tenth of a
       millisecond and the defence is useless — verified by measurement,
       not by guess. The decoys are not secret, they are bait; no
       passwords exist for them.

       The cost differs by PHP version: up to 8.3 the default is 10, from
       8.4 it is 12. A fixed decoy with cost 12 thus took longer on PHP
       8.1–8.3 than verifying a real account, and enumeration worked the
       other way round. Hence the table by PASSWORD_BCRYPT_DEFAULT_COST.
       The hash is deliberately not computed at runtime: a static in
       PHP-FPM lives for one request only, so a non-existent account would
       do both the hash and the verification, i.e. twice the time. */
    $decoys = [
        10 => '$2y$10$jzDrD2bGcB8OZ7/kVgYk.OX72K2LCCdMC6l..d8IhYnVFMMjwDFYW',
        11 => '$2y$11$k6BbG1e1G6hc2hY1qwrBb.jlHovMTXpu5GfWptBLhY.WEojlgrRKW',
        12 => '$2y$12$btztmXl0BmwMMDjaf0yNsuk7jfFde5AYMUTMDFtP0tGd1WPSRnHgC',
        13 => '$2y$13$PN1ijDkL..Y62jHPmS0kpO4QNfyVQblL6pxX2Wv1FrT7sLR3IkHJu',
    ];
    $decoy = $decoys[PASSWORD_BCRYPT_DEFAULT_COST] ?? $decoys[12];
    $ok = false;
    if ($u === null) {
        password_verify($pass, $decoy);
    } elseif ($u['us_pwcrypttype'] === 'plain') {
        /* Only for migrating old databases. After the first successful
           login the password is rehashed and 'plain' disappears from the
           account. */
        $ok = ($u['us_password'] !== '' && hash_equals((string)$u['us_password'], $pass));
        if ($ok) q("UPDATE users SET us_password=?, us_pwcrypttype='bcrypt' WHERE us_id=?",
                   [password_hash($pass, PASSWORD_DEFAULT), (int)$u['us_id']]);
    } else {
        $ok = password_verify($pass, (string)$u['us_password']);
    }

    if (!$ok) {
        throttle_fail($login);
        /* The same message for a wrong password and a non-existent account. */
        api_error(401, 'Invalid name or password');
    }

    throttle_ok($login);

    /* A hash with an older cost (an account from before a PHP upgrade) is
       recomputed. Otherwise it would take less time than the decoy and
       reveal that the account exists. */
    if ($u['us_pwcrypttype'] !== 'plain'
        && password_needs_rehash((string)$u['us_password'], PASSWORD_DEFAULT))
        q("UPDATE users SET us_password=?, us_pwcrypttype='bcrypt' WHERE us_id=?",
          [password_hash($pass, PASSWORD_DEFAULT), (int)$u['us_id']]);

    /* The session is created here, but the BLOCK is built by
       session_block() — the same place that returns it on session_check.
       So they cannot drift apart. */
    $key   = session_new_key();
    $block = session_block($u);
    session_store_put($key, $block);

    /* 5. response */
    api_out(['session' => $key, 'me' => $block]);
}

/* ---------------------------------------------------------------------
 *  session_check — for the BFF, when its short cache expires
 *
 *  Returns THE SAME block as login. The BFF just stores it and stops
 *  calling for another minute.
 * ------------------------------------------------------------------- */
function ep_session_check(): void {
    $me = session_require();
    api_out(['me' => ['us_id'   => $me['us_id'],
                      'us_name' => $me['us_name'],
                      'us_acl'  => $me['us_acl']]]);
}

function ep_do_logout(): void {
    $me = session_require();
    session_store_del($me['session']);
    api_out(['ok' => true]);
}

/* ---------------------------------------------------------------------
 *  User management — admin
 * ------------------------------------------------------------------- */
function ep_users_list(): void {
    /* 1. inputs */
    $search = in_str('q', 64);
    $limit  = max(1, min(500, in_int('limit') ?: 50));
    $offset = max(0, in_int('offset'));

    /* 2. semantics — an empty search means "everyone", that is fine */

    /* 3. session, 4. permission
       These two steps used to stand BEFORE the inputs. It was not a hole,
       but the order in an endpoint is a rule, not a habit: whoever reads
       it should always know where to look for the permission check. */
    $me = session_require();
    acl_require($me, 'manage_users');

    /* 5. work */
    $where = ''; $p = [];
    if ($search !== '') {
        $where = "WHERE us_name LIKE ? OR us_login LIKE ? OR us_email LIKE ?";
        $p = array_fill(0, 3, '%' . $search . '%');
    }
    /* total WITHOUT the limit, otherwise paging would always see one page
       and the "next" button would never be visible. */
    $total = (int)q_val("SELECT COUNT(*) FROM users $where", $p);
    $rows  = q_all("SELECT us_id, us_login, us_name, us_phone, us_email, us_acl, us_note, us_created
                    FROM users $where ORDER BY us_name LIMIT $limit OFFSET $offset", $p);

    /* 6. response */
    api_out(['users' => $rows, 'total' => $total,
             'limit' => $limit, 'offset' => $offset]);
}

/* The permission list. Separate, because it does not change — fetching
   it with every user search is wasted work, and it would tempt redrawing
   the legend on every table redraw. */
function ep_acls_list(): void {
    $me = session_require();
    acl_require($me, 'manage_users');
    api_out(['acls' => q_all("SELECT ac_key, ac_name, ac_description FROM acls ORDER BY ac_sort")]);
}

/* Readers to pick for the rentals filter.
 *
 *  Deliberately NOT ep_users_list(): that one is behind manage_users and
 *  returns phone, e-mail, note and permissions. Whoever manages rentals
 *  needs a name and an id — and nothing more belongs in their hands.
 *  A smaller permission, a smaller response.
 *
 *  The same endpoint can also look one up by id. Thanks to that the BFF
 *  can fill in the name for an id that came in a link, and does not have
 *  to trust a name from the client. */
/**
 * @waggle readers_list
 * Finds readers by name, or one by id. Returns only id and name.
 *
 * @param int    $us_id  Only the reader with this id. min=1
 * @param string $q      Searches in the name and the login name.
 * @param int    $limit  How many readers to return. min=1 max=100 default=30
 * @param int    $offset How many readers to skip. min=0 default=0
 * @return readers: us_id, us_name; total: how many readers match
 * @acl  see_all_rentals
 * @mcp  read
 */
function ep_readers_list(): void {
    /* 1. inputs */
    $id     = in_int('us_id');
    $q      = in_str('q', 64);
    $limit  = max(1, min(100, in_int('limit') ?: 30));
    $offset = max(0, in_int('offset'));

    /* 2. semantics — an empty filter means "the first few", that is fine */

    /* 3. session, 4. permission */
    $me = session_require();
    acl_require($me, 'see_all_rentals');

    /* 5. work
       Looking one up by id needs no paging — it is a different question
       ("who is this"), not a list. */
    if ($id > 0) {
        $rows = q_all("SELECT us_id, us_name FROM users WHERE us_id=?", [$id]);
        api_out(['readers' => $rows, 'total' => count($rows),
                 'limit' => $limit, 'offset' => 0]);
    }

    $where = ''; $p = [];
    if ($q !== '') {
        $where = "WHERE us_name LIKE ? OR us_login LIKE ?";
        $p = ['%' . $q . '%', '%' . $q . '%'];
    }

    /* total is counted WITHOUT the limit, otherwise paging would always
       show one page and the "next" button would never be visible. */
    $total = (int)q_val("SELECT COUNT(*) FROM users $where", $p);
    $rows  = q_all("SELECT us_id, us_name FROM users $where
                    ORDER BY us_name LIMIT $limit OFFSET $offset", $p);

    /* 6. response */
    api_out(['readers' => $rows, 'total' => $total,
             'limit'   => $limit, 'offset' => $offset]);
}

function ep_user_save(): void {
    /* 1. inputs */
    $op     = in_str('op', 16);
    $id     = in_int('us_id');
    $login  = in_str('us_login', 64);
    $name   = in_str('us_name', 128);
    $phone  = in_str('us_phone', 32);
    $email  = in_str('us_email', 128);
    $note   = in_str('us_note', 2000);
    $pass   = in_str('us_password', 256);
    $acl    = in_str('us_acl', 255);

    /* 2. semantics
       The client states the intent explicitly and the server verifies it
       does not contradict the data. Deriving it from the presence of an
       id means that a lost us_id silently creates a second account — and
       answers ok. See ep_book_save(). */
    if ($op !== 'insert' && $op !== 'update')
                       api_error(400, 'Unknown operation', "op='$op'");
    if ($op === 'update' && $id < 1)   api_error(400, 'I do not know which account to change');
    if ($op === 'insert' && $id !== 0) api_error(400, 'A new account cannot have an id', "insert with us_id=$id");
    if ($login === '') api_error(400, 'The login name is required');
    if ($name === '')  api_error(400, 'The name is required');
    if ($email !== '' && !filter_var($email, FILTER_VALIDATE_EMAIL))
        api_error(400, 'The e-mail does not have a valid format');

    /* 3. session, 4. permission */
    $me = session_require();
    acl_require($me, 'manage_users');

    /* Permissions are validated against the list. If whatever came were
       stored, anyone with manage_users could invent a permission that
       never exists in the app — and nobody would ever look for it. */
    $known  = array_column(q_all("SELECT ac_key FROM acls"), 'ac_key');
    $wanted = array_values(array_intersect(array_filter(array_map('trim', explode(',', $acl))), $known));
    $acl = implode(',', $wanted);

    /* 5. work */
    if ($op === 'update') {
        $before = q_one("SELECT us_acl FROM users WHERE us_id=?", [$id]);
        if (!$before) api_error(404, 'No such account');
        $other = q_val("SELECT us_id FROM users WHERE us_login=? AND us_id<>?", [$login, $id]);
        if ($other) api_error(400, 'The login name is already taken');
        q("UPDATE users SET us_login=?, us_name=?, us_phone=?, us_email=?, us_note=?, us_acl=?
           WHERE us_id=? LIMIT 1", [$login, $name, $phone, $email, $note, $acl, $id]);
        if ($pass !== '')
            q("UPDATE users SET us_password=?, us_pwcrypttype='bcrypt' WHERE us_id=? LIMIT 1",
              [password_hash($pass, PASSWORD_DEFAULT), $id]);

        /* Changed permissions or password cancel that user's open
           sessions. The block in the session carries the permissions from
           login time; without this a removed permission would hold until
           the person logs out, and a new password would not throw out
           whoever knew the old one. See docs/10, Session.

           The own session of an admin changing themselves is not
           cancelled, only its block is rewritten — otherwise changing
           one's own password would log one out. */
        if ($pass !== '' || $acl !== (string)$before['us_acl']) {
            $self = ((int)$me['us_id'] === $id);
            session_store_kill_user($id, $self ? $me['session'] : '');
            if ($self) session_store_put($me['session'], session_block(
                q_one("SELECT us_id, us_name, us_acl FROM users WHERE us_id=?", [$id])));
        }
    } else {
        if (q_val("SELECT us_id FROM users WHERE us_login=?", [$login]))
            api_error(400, 'The login name is already taken');
        q("INSERT INTO users (us_login, us_password, us_name, us_phone, us_email, us_note, us_acl)
           VALUES (?,?,?,?,?,?,?)",
          [$login, $pass !== '' ? password_hash($pass, PASSWORD_DEFAULT) : '',
           $name, $phone, $email, $note, $acl]);
        $id = (int)db()->lastInsertId();
    }

    api_out(['ok' => true, 'us_id' => $id]);
}
