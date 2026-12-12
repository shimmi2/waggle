<?php
/* =====================================================================
 *  gen-rentals.php — running the generator from the command line
 *
 *  gen_rentals() in gen-rentals.inc does the actual work. This file is
 *  only a wrapper: it reads options, opens a connection, calls it and
 *  prints the summary. The web installer calls that function directly,
 *  without a shell.
 *
 *  Usage:
 *    php gen-rentals.php --dsn=... --user=Y --pass=Z [--days=730] [--copies=1] [--readers=0]
 * ===================================================================== */

if (PHP_SAPI !== 'cli') { http_response_code(403); exit("cli only\n"); }

require __DIR__ . '/gen-rentals.inc';

$o = getopt('', ['dsn:', 'user:', 'pass:', 'days::', 'copies::', 'readers::', 'help']);
if (isset($o['help']) || !isset($o['dsn'])) {
    fwrite(STDERR, "php gen-rentals.php --dsn=... --user=Y --pass=Z"
                 . " [--days=730] [--copies=1] [--readers=0]\n");
    exit(isset($o['help']) ? 0 : 1);
}

try {
    $db = new PDO($o['dsn'], $o['user'] ?? '', $o['pass'] ?? '',
                  [PDO::ATTR_ERRMODE => PDO::ERRMODE_EXCEPTION]);
    $db->exec('SET NAMES utf8mb4');
    $s = gen_rentals($db, (int)($o['days'] ?? 730), (int)($o['copies'] ?? 1), (int)($o['readers'] ?? 0));
} catch (Throwable $e) {
    fwrite(STDERR, '  ' . $e->getMessage() . "\n");
    exit(1);
}

printf("  %d operations, %d open (%d overdue), %d readers, %d days, copy multiplier %d\n",
       $s['operations'], $s['open'], $s['overdue'], $s['readers'], $s['days'], $s['multiplier']);
