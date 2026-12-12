<?php
/* =====================================================================
 *  Backend API — configuration
 *
 *  The installer turns this into config.inc.
 *
 *  This layer is the ONLY one that knows the database and Redis. Neither
 *  the BFF nor the frontend knows about them — and so they cannot reach
 *  them even by mistake. It is not a formality: if the database password
 *  were also in the BFF configuration, a compromised BFF would give it
 *  away even though it never used it.
 * ===================================================================== */

/* ---- database -------------------------------------------------------
   The runtime account should have ONLY SELECT, INSERT, UPDATE, DELETE on
   this one schema. No DDL — the app has no business changing the
   structure while running. The shell installer creates such an account
   itself. */
define('DB_DSN',  'mysql:host=localhost;dbname=library;charset=utf8mb4');
define('DB_USER', 'library');
define('DB_PASS', '');

/* ---- Redis (optional) ----------------------------------------------
   An empty host = sessions and login counters go to MySQL. It works
   the same, only cronjobs/cleaner.php has to take care of cleanup.
   Redis expires keys itself by TTL. A configured but unavailable Redis
   means 503 — the API does not switch to MySQL at runtime, it would
   split sessions into two stores (see docs/10, Session). */
define('REDIS_HOST',   '');          // '127.0.0.1'
define('REDIS_PORT',   6379);
define('REDIS_PREFIX', 'lib.');

/* ---- session --------------------------------------------------------
   The lifetime moves forward on every use, so it is measured from the
   last activity, not from the login. */
define('SESSION_TTL', 3600);

/* ---- login protection ----------------------------------------------
   The main reason is not a guessed password but the cost of
   verification: bcrypt takes about 150 ms, an increment in Redis
   0.07 ms. Without the throttle six attackers are enough to saturate a
   core. Two keys: the address in total (PER_IP) and the address on one
   name (PER_USER). Not by name alone — that would let anyone lock the
   rightful user out from any address. */
define('LOGIN_FAIL_WINDOW',   900);
define('LOGIN_FAIL_PER_IP',    20);
define('LOGIN_FAIL_PER_USER',   5);

/* ---- BFF address ----------------------------------------------------
   Only for CORS: the browser calls this API from a different name, so
   it sends a preflight. ONLY this one address is allowed, never '*' —
   a foreign page has no business calling this API. */
define('BFF_URL', 'https://backend.example.com');

/* ---- where the client IP may come from ----------------------------
   At login the BFF sends the client's IP (client_ip), so the throttle
   counts attempts per client, not per BFF. It is trusted only from the
   BFF. If the BFF runs on the same machine, it is recognised by itself
   (loopback, the server's own address) and this stays commented out.
   Otherwise put here the address the BFF calls from — not its name, but
   the IP you see here in REMOTE_ADDR. */
// define('BFF_IPS', '10.0.0.5');

/* ---- unsafe installation flag -------------------------------------
   Set by the installer when it finds the layers are not separated. The
   app then shows a red badge. Do not turn it off by hand — that does
   not make the problem go away, only the information about it. */
define('UNSAFE_DEMO', true);

/* false in production. With true an error message reveals paths on disk. */
define('FW_DEBUG', true);
