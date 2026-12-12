<?php
/* worker_progress.php — runs from CLI in the background, publishes
   percentages to nchan. stream_spawn() starts it; the only argument is
   the path to the input file, which the worker deletes right after
   reading. */

if (PHP_SAPI !== 'cli') { http_response_code(403); exit; }

require __DIR__ . '/../config.inc';
require __DIR__ . '/../../../../fw.inc';
require __DIR__ . '/../inc/app.inc';
require __DIR__ . '/../inc/stream.inc';

$file  = $argv[1] ?? '';
$in    = is_file($file) ? json_decode((string)file_get_contents($file), true) : null;
@unlink($file);

$token = is_array($in) ? (string)($in['token'] ?? '') : '';
$sig   = is_array($in) ? (string)($in['key']   ?? '') : '';   // key for signing
if ($token === '') die('token is null');

for ($i = 0; $i <= 100; $i++) {
    if (!fw_publish(STREAM_PUB_URL, $token, progress_cmds($i), 2.0, $sig)) die('publish failed');
    usleep(100000);
}
fw_publish(STREAM_PUB_URL, $token, progress_done('#run_push', 'by push'), 2.0, $sig);
