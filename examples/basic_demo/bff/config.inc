<?php
/* =====================================================================
 *  config.inc — all project settings in one place.
 *  Loaded FIRST, before fw.inc, so it can override its defaults
 *  (fw.inc uses defined() || define()).
 *
 *  IN PRODUCTION: FW_DEBUG to false and secret keys outside the webroot.
 * ===================================================================== */

/* ---- framework ---------------------------------------------------- */
define('FW_DEBUG', true);          // the error message reveals paths on disk

/* ---- login -------------------------------------------------------- */
define('AUTH_SECRET', 'demo-secret-change-me-in-production');
define('AUTH_TTL',    3600);

/* ---- push channels ------------------------------------------------ */
define('STREAM_SUB_PORT', 8443);                              // public, TLS
define('STREAM_PUB_URL',  'http://127.0.0.1:8081/nchan/pub'); // localhost only
define('STREAM_TTL',      3600);
define('STREAM_PHP',      '/usr/bin/php8.4');                 // interpreter for the background worker
define('STREAM_STORE',    __DIR__ . '/data/tokens.json');
