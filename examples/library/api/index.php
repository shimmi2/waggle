<?php
/* =====================================================================
 *  Library backend API — the single entry point
 *
 *  Returns PLAIN JSON. Nobody here knows about Waggle or HTML; that
 *  protocol is the BFF's business. Thanks to that this layer can be
 *  rewritten in another language and anything can be connected to it —
 *  a mobile app, a third-party system, cron.
 *
 *  One switch, one endpoint per case, the body in a module. The switch
 *  is only a signpost; the security template is held by the function in
 *  the module, because only it knows which permission it needs.
 *
 *  EVERY ENDPOINT VERIFIES THE SESSION ITSELF (except do_login). That is
 *  the one allowed exception from the order — if it were done only up
 *  here, a public endpoint would be impossible without rewriting the
 *  signpost, and above all the check would become invisible over time.
 * ===================================================================== */

require __DIR__ . '/config.inc';        // must come first
require __DIR__ . '/inc/boot.inc';
require __DIR__ . '/inc/api_session.inc';
require __DIR__ . '/inc/api_throttle.inc';
require __DIR__ . '/inc/api_users.inc';
require __DIR__ . '/inc/api_books.inc';
require __DIR__ . '/inc/api_rentals.inc';

/* CORS: the BFF runs on a different name, so the browser sends a
   preflight. ONLY the BFF address from the configuration is allowed,
   not '*' — nobody else has any business calling this API from a browser. */
$origin = in_header('Origin');
if ($origin !== '' && $origin === rtrim(BFF_URL, '/')) {
    header('Access-Control-Allow-Origin: ' . $origin);
    header('Access-Control-Allow-Headers: X-App-Session, Content-Type');
    header('Vary: Origin');
}
if (($_SERVER['REQUEST_METHOD'] ?? '') === 'OPTIONS') { http_response_code(204); exit; }

/* Endpoint name. is_word() because a function name is built from it —
   without the check anything in memory could be called. */
$fn = in_str('fn', 64);
if (!is_word($fn)) api_error(400, 'Invalid operation name');

/* Dry run (docs/20). An endpoint that cannot do it would ignore the
   parameter and WRITE — so it is refused here, before it is reached.
   Only an endpoint that really handles in_check_only() may be listed. */
const CHECK_ONLY_ENDPOINTS = ['book_save', 'genre_save', 'rental_rent', 'rental_return'];
if (in_check_only() && !in_array($fn, CHECK_ONLY_ENDPOINTS, true))
    api_error(501, 'This operation does not support a dry run');

switch ($fn) {

/* ---- public ----------------------------------------------------- */
case 'ping':           api_out(['pong' => true, 'unsafe_demo' => (bool)UNSAFE_DEMO]);
case 'do_login':       ep_do_login();       break;

/* ---- session ---------------------------------------------------- */
case 'session_check':  ep_session_check();  break;
case 'do_logout':      ep_do_logout();      break;

/* ---- books and genres ------------------------------------------- */
case 'books_list':     ep_books_list();     break;
case 'book_detail':    ep_book_detail();    break;
case 'book_save':      ep_book_save();      break;
case 'genres_list':    ep_genres_list();    break;
case 'genre_save':     ep_genre_save();     break;

/* ---- rentals ---------------------------------------------------- */
case 'rentals_list':   ep_rentals_list();   break;
case 'rental_rent':    ep_rental_rent();    break;
case 'rental_return':  ep_rental_return();  break;
case 'statistics':     ep_statistics();     break;

/* ---- users ------------------------------------------------------ */
case 'readers_list':   ep_readers_list();   break;
case 'users_list':     ep_users_list();     break;
case 'acls_list':      ep_acls_list();      break;
case 'user_save':      ep_user_save();      break;

default:
    api_error(404, 'No such operation');
}

/* An endpoint that answered nothing is a bug in the code, not an empty
   response. Without this it would show as an empty body with status
   200 and take a long time to find. */
api_error(500, 'Internal server error', "endpoint $fn did not respond");
