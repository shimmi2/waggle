<?php
/* async_sender.php — sends a batch of commands to the browser outside an HTTP response.
 *
 *  CAREFUL not to use it for the wrong problem. Apache holds a streamed
 *  response (mod_proxy_fcgi), but push does not go that way at all:
 *  fw_publish() is a short POST to nchan on localhost and has nothing to
 *  do with Apache. Inside a running request there is therefore NO need
 *  to start anything external — just call fw_publish() directly:
 *
 *      fw_publish(STREAM_PUB_URL, $token, [fw_busy('main', 'Computing…')]);
 *      $data = some_long_query();          // the browser already spins
 *
 *  This script is for what a PHP request cannot do:
 *
 *    - a daemon, cron or shell script that wants to write something into
 *      an admin's open page ("backing up, 40 %")
 *    - work that should continue after the response has ended
 *    - a language that is not PHP (send JSON to stdin and you are done)
 *
 *  DELIBERATELY WITHOUT A SHEBANG. PHP strips it only in CLI; under a web
 *  server it sends it as text, i.e. a byte before the headers. The
 *  protection is the PHP_SAPI check below, not a shebang. Call it with
 *  the interpreter.
 *
 *  Usage:
 *
 *    php async_sender.php --token-file=/run/tok --pub=URL < batch.json
 *    FW_CHANNEL_TOKEN=… php async_sender.php --pub=URL < batch.json
 *    php async_sender.php --token=TOKEN --pub=URL < batch.json   (visible in ps!)
 *    echo '{"op":"notify","kind":"info","message":"Backup done"}' \
 *      | php async_sender.php --token=TOKEN
 *    php async_sender.php --token=TOKEN --busy='Backing up…' --pct=40
 *    php async_sender.php --token=TOKEN --busy-done='Backup done'
 *
 *  stdin takes a whole batch {"v":1,"cmds":[…]}, a bare array of commands
 *  or a single command. The token is the one the browser got with the
 *  subscribe command — it is a channel key, not a login credential.
 *
 *  --pub can be left out when the environment variable FW_STREAM_PUB_URL
 *  is set or when --config points to a file with the STREAM_PUB_URL
 *  constant.
 *
 *  Exit code: 0 sent, 1 input error, 2 the broker did not answer.
 *  The caller should check it — a silent failure is worse than a loud one. */

if (PHP_SAPI !== 'cli') { http_response_code(403); exit('cli only'); }

$o = getopt('', ['token:', 'pub:', 'config:', 'sel:', 'busy:', 'pct:',
                 'busy-done:', 'busy-off', 'notify:', 'kind:', 'help', 'fw:',
                 'token-file:']);

/* The token is taken from three places, in this order. --token is the
   most convenient and the worst: EVERY USER OF THE MACHINE SEES PROCESS
   ARGUMENTS IN `ps`. It is the same reason workers get their parameters
   through a temporary file with mode 0600. On your own machine it
   usually does not matter, on a shared one it does — use --token-file or
   the environment variable there. */
$token = '';
if (isset($o['token-file']) && is_file($o['token-file'])) {
    $token = trim((string)file_get_contents($o['token-file']));
} elseif (getenv('FW_CHANNEL_TOKEN') !== false) {
    $token = trim((string)getenv('FW_CHANNEL_TOKEN'));
} elseif (isset($o['token'])) {
    $token = (string)$o['token'];
}

if (isset($o['help']) || $token === '') {
    fwrite(STDERR, preg_replace('/^.*?\/\* |\*\/.*$/s', '', file_get_contents(__FILE__)) . "\n");
    exit(isset($o['help']) ? 0 : 1);
}
$sel   = (string)($o['sel'] ?? 'main');

if (isset($o['config']) && is_file($o['config'])) require $o['config'];
/* fw.inc is SEARCHED for, not hard-coded: this file is meant to be
   copied outside the docroot, so a relative path would stop working
   after the move. Order: --fw, the environment variable, then a few
   levels up. */
$fw = (string)($o['fw'] ?? getenv('FW_INC') ?: '');
if ($fw === '') {
    for ($d = __DIR__, $i = 0; $i < 6; $i++, $d = dirname($d))
        if (is_file("$d/fw.inc")) { $fw = "$d/fw.inc"; break; }
}
if ($fw === '' || !is_file($fw)) {
    fwrite(STDERR, "fw.inc not found — give --fw=/path/fw.inc or FW_INC\n"); exit(1);
}
require $fw;

$pub = (string)($o['pub'] ?? getenv('FW_STREAM_PUB_URL')
      ?: (defined('STREAM_PUB_URL') ? STREAM_PUB_URL : ''));
if ($pub === '') { fwrite(STDERR, "--pub is missing (and neither FW_STREAM_PUB_URL nor STREAM_PUB_URL is set)\n"); exit(1); }

/* Shortcuts, so one spinner does not need hand-written JSON. */
$cmds = [];
if (isset($o['busy']))      $cmds[] = fw_busy($sel, (string)$o['busy'],
                                        isset($o['pct']) ? (int)$o['pct'] : null);
if (isset($o['busy-done'])) $cmds[] = fw_busy_done($sel, (string)$o['busy-done']);
if (isset($o['busy-off']))  $cmds[] = fw_busy_off($sel);
if (isset($o['notify']))    $cmds[] = ['op' => 'notify', 'kind' => (string)($o['kind'] ?? 'info'),
                                       'message' => (string)$o['notify']];

if (!$cmds) {
    $raw = stream_get_contents(STDIN);
    if (trim((string)$raw) === '') { fwrite(STDERR, "nothing came on stdin and no shortcut was given\n"); exit(1); }
    $in = json_decode($raw, true);
    if (!is_array($in)) { fwrite(STDERR, "the input is not valid JSON\n"); exit(1); }
    if (isset($in['cmds']) && is_array($in['cmds'])) $cmds = $in['cmds'];   // a whole batch
    elseif (isset($in['op']))                        $cmds = [$in];         // one command
    else                                             $cmds = $in;           // an array of commands
}

foreach ($cmds as $c)
    if (!is_array($c) || !isset($c['op'])) { fwrite(STDERR, "a command without 'op'\n"); exit(1); }

if (!fw_publish($pub, $token, $cmds)) {
    fwrite(STDERR, "the broker did not answer: $pub\n");
    exit(2);
}
exit(0);
