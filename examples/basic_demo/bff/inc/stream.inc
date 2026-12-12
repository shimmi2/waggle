<?php
/* stream.inc — push channels. A matter of the PROJECT, not the
   framework: the framework only does fw_publish(); where tokens come
   from is up to the app. Settings (ports, URL, TTL) are in config.inc. */


/* The subscribe URL is derived from the host the app runs on. If it
   were hard-coded, example.com and www.example.com would drift apart and
   a needless cross-origin problem would arise. Host is client input ->
   check it. */
function stream_sub_url(): string {
    static $OK = 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-';
    $h = (string)($_SERVER['HTTP_HOST'] ?? '');
    $c = strpos($h, ':');
    if ($c !== false) $h = substr($h, 0, $c);
    if ($h === '' || strspn($h, $OK) !== strlen($h)) $h = 'localhost';
    return 'https://' . $h . ':' . STREAM_SUB_PORT . '/nchan/sub';
}

/* A token for the pair (session, channel). Single-purpose and
   unguessable — the session token would end up in nginx's access log.

   NOTE, this is a DEMO store. Two concurrent requests can overwrite each
   other's file, because there is no locking. In production Redis or a
   database belongs here, not JSON on disk. */
function stream_token(string $session, string $name, string $what = 't'): string {
    if ($session === '' || !is_word($name)) return '';

    $all = json_decode((string)@file_get_contents(STREAM_STORE), true);
    if (!is_array($all)) $all = [];

    $now = time();
    foreach ($all as $k => $v) if (($v['exp'] ?? 0) < $now) unset($all[$k]);

    $key = $name . '|' . $session;
    if (!isset($all[$key])) $all[$key] = ['t' => bin2hex(random_bytes(16)),
                                          'k' => bin2hex(random_bytes(32))];
    if (!isset($all[$key]['k'])) $all[$key]['k'] = bin2hex(random_bytes(32));
    $all[$key]['exp'] = $now + STREAM_TTL;

    file_put_contents(STREAM_STORE, json_encode($all));
    return $all[$key][$what];
}

/* The key for signing a batch. A DIFFERENT value from the channel token,
   on purpose: the token is also the channel name, so everyone allowed to
   publish knows it. The key reaches the client only through the
   subscribe command, i.e. a server response, and never travels through
   the channel. Without it the client lets through from push only drawing
   that cannot run code — html is not among it. */
function stream_key(string $session, string $name = 'main'): string {
    return stream_token($session, $name, 'k');
}

/* The command by which the server tells the client where to listen. */
function stream_subscribe_cmd(string $session, string $name = 'main'): array {
    return ['op' => 'subscribe', 'name' => $name,
            'url'   => stream_sub_url(),
            'token' => stream_token($session, $name),
            'key'   => stream_key($session, $name)];
}

/* Starts a background worker. The token goes through a temporary file,
   NOT argv — argv is visible in `ps` to all users of the machine. */
function stream_spawn(string $worker, array $args): void {
    $tmp = tempnam(sys_get_temp_dir(), 'fwjob');
    chmod($tmp, 0600);
    file_put_contents($tmp, json_encode($args));

    @exec(sprintf('%s %s %s >/dev/null 2>&1 &',
                  escapeshellarg(STREAM_PHP), escapeshellarg($worker), escapeshellarg($tmp)));
}
