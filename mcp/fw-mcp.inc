<?php
/* =====================================================================
 *  fw-mcp.inc — MCP server for Waggle (optional)
 *  https://github.com/shimmi2/waggle
 *
 *  Copyright 2026 Tomáš Šimek
 *  SPDX-License-Identifier: Apache-2.0
 *  Full licence text: the LICENSE file, or
 *  http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Library, do not edit in a project. Why it is like this is explained
 *  in docs/en/15-ai-overview.md; how it works in docs/en/17-mcp.md.
 *
 *  Two entry points and one shared state:
 *
 *    mcp_serve($cfg)      called by the AGENT, JSON-RPC over POST
 *    mcp_bff($cfg, $fn)   called by the BROWSER through the BFF: approve, reject
 *
 *  The state is one file per conversation (mcp_session). Whoever touches
 *  it holds a flock, and messages to the browser are numbered AND SENT
 *  under it — two concurrent ones would otherwise swap and the client
 *  would drop the second.
 *
 *  The file name starts with a fingerprint of the session. A foreign
 *  conversation cannot be reached even when its id is known: it is
 *  always looked up under one's own fingerprint. The session itself is
 *  not stored anywhere.
 *
 *  Requires fw.inc. The project builds $cfg, see docs/19.
 * ===================================================================== */

defined('FW_MCP_RELEASE') || define('FW_MCP_RELEASE', '2.0.0');

/* What the agent may send to the browser. The client checks the same (Fw.accessSigned.agent). */
const MCP_OPS = ['html', 'append', 'remove', 'attr', 'value', 'text', 'class', 'busy', 'notify', 'debug', 'error', 'ai_info'];

const MCP_DENY_SEC    = 600;   // after a rejection the same window is not drawn for this long
const MCP_RUNNING_SEC = 180;   // a step in progress for longer will never be finished
const MCP_HTTP_SEC    = 120;
const MCP_MAX_VIEWS   = 20;    // this many unconfirmed drawings are remembered in one block

/* =====================================================================
 *  STATE
 * ===================================================================== */

function mcp_file(array $cfg, string $mcp): string {
    return rtrim($cfg['dir'], '/') . '/' . mcp_owner($cfg) . "_$mcp.json";
}
function mcp_owner(array $cfg): string { return substr(hash('sha256', 'waggle-mcp|' . $cfg['session']), 0, 40); }
function mcp_id(string $p): string     { return $p . '-' . bin2hex(random_bytes(16)); }
function mcp_is(string $p, string $id): bool { return (bool)preg_match("/^$p-[0-9a-f]{32}$/D", $id); }

function mcp_create(array $cfg): string {
    if (!is_dir($cfg['dir']) && !@mkdir($cfg['dir'], 0700, true) && !is_dir($cfg['dir']))
        throw new RuntimeException('cannot create ' . $cfg['dir']);
    $mcp = mcp_id('m');
    $f = mcp_file($cfg, $mcp);
    if (file_put_contents($f, json_text(['mcp' => $mcp, 'caller' => '', 'seq' => 0, 'expired' => false,
                                         'blocks' => [], 'steps' => [], 'park' => null])) === false)
        throw new RuntimeException("cannot write $f");
    chmod($f, 0600);
    return $mcp;
}

/* Loads the state under a lock, passes it to the function and saves it.
   null = this session has no such conversation. Do not call HTTP inside
   that would ask for the same state. */
function mcp_tx(array $cfg, string $mcp, callable $fn) {
    if (!mcp_is('m', $mcp)) return null;
    $h = @fopen(mcp_file($cfg, $mcp), 'r+');
    if (!$h) return null;
    try {
        flock($h, LOCK_EX);
        $st = json_decode((string)stream_get_contents($h), true);
        if (!is_array($st)) return null;
        $before = $st;
        $r = $fn($st);
        if ($st !== $before) {
            $text = json_text($st);
            rewind($h);
            if (fwrite($h, $text) !== strlen($text)) throw new RuntimeException('conversation state cannot be saved');
            ftruncate($h, strlen($text));
            fflush($h);
        }
        return $r;
    } finally { flock($h, LOCK_UN); fclose($h); }
}

/* Conversations of this session, newest first. */
function mcp_list(array $cfg): array {
    $f = glob(rtrim($cfg['dir'], '/') . '/' . mcp_owner($cfg) . '_m-*.json') ?: [];
    usort($f, fn($a, $b) => filemtime($b) <=> filemtime($a));
    return array_map(fn($x) => substr(basename($x, '.json'), 41), $f);
}

/* Cleanup, called by the project's cron. Returns the number deleted. */
function mcp_cleanup(string $dir, int $sec = 86400): int {
    $n = 0;
    foreach (glob(rtrim($dir, '/') . '/*_m-*.json') ?: [] as $f)
        if (time() - (int)@filemtime($f) > $sec && @unlink($f)) $n++;
    return $n;
}

/* =====================================================================
 *  THE WAY TO THE BROWSER
 * ===================================================================== */

function mcp_push(array $cfg, array &$st, array $msg): bool {
    $st['seq']++;
    $message = ['mcp_session' => $st['mcp'], 'seq' => $st['seq']] + $msg;
    if (!isset($msg['expired'])) $message['caller'] = $st['caller'];
    return fw_publish_agent($cfg['pub'], $cfg['channel'], $message, $cfg['key']);
}

/* Block header followed by the content. If both do not go out, it is a tool error. */
function mcp_push_in(array $cfg, array &$st, string $block, array $msg): bool {
    $b = $st['blocks'][$block];
    return mcp_push($cfg, $st, ['block' => ['id' => $block, 'name' => $b['name'],
                                            'description' => $b['description'], 'audit' => null]])
        && mcp_push($cfg, $st, ['in' => $block] + $msg);
}

function mcp_step_msg(string $id, array $s): array {
    return ['step' => ['id' => $id, 'tool' => $s['tool'], 'args' => $s['args'], 'audit' => null,
                       'description' => $s['description'], 'check' => $s['check']]];
}

/* The session expired: the browser should ask the server, the agent should stop. */
function mcp_expired(array $cfg, string $mcp): array {
    mcp_tx($cfg, $mcp, function (&$st) use ($cfg) {
        if ($st['expired']) return;
        $st['expired'] = true;
        mcp_push($cfg, $st, ['expired' => true]);
    });
    return mcp_fail('The user session has expired. Stop, nothing can be called any more.');
}

/* =====================================================================
 *  API CALLS
 * ===================================================================== */

/* Returns [HTTP code, body]. Code 0 = could not connect. */
function mcp_http(array $cfg, string $layer, string $endpoint, array $params): array {
    $url = $cfg[$layer]['url'];
    $c = curl_init($url . (strpos($url, '?') === false ? '?' : '&')
                   . http_build_query([$cfg[$layer]['param'] => $endpoint]));
    curl_setopt_array($c, [CURLOPT_RETURNTRANSFER => true, CURLOPT_POST => true,
        CURLOPT_POSTFIELDS => http_build_query($params), CURLOPT_FOLLOWLOCATION => false,
        CURLOPT_TIMEOUT => MCP_HTTP_SEC, CURLOPT_CONNECTTIMEOUT => 5,
        CURLOPT_HTTPHEADER => ['X-App-Session: ' . $cfg['session'], 'Expect:']]);
    $t = curl_exec($c);
    if ($t === false) { error_log("[fw-mcp] $layer $endpoint: " . curl_error($c)); return [0, '']; }
    return [(int)curl_getinfo($c, CURLINFO_HTTP_CODE), $t];
}

/* A data API error as a sentence for both the human and the model. */
function mcp_api_error(int $code, string $body): string {
    $d = json_decode($body, true);
    if ($code === 0 || $code >= 500) return 'The service has problems' . ($code ? " (HTTP $code)" : '');
    return is_array($d) && is_string($d['error'] ?? null) ? $d['error'] : "HTTP error $code";
}

/* Parameters the way the endpoint wants them: a number array as "1,2", yes as 1, no not at all. */
function mcp_wire(array $tool, array $args): array {
    foreach ($args as $k => $v) switch ($tool['waggle']['wire'][$k] ?? '') {
        case 'csv':  $args[$k] = implode(',', $v); break;
        case 'bool': if ($v) $args[$k] = '1'; else unset($args[$k]); break;
    }
    return $args;
}

/* =====================================================================
 *  TOOLS
 * ===================================================================== */

function mcp_ok(array $data): array    { return ['content' => [['type' => 'text', 'text' => json_text($data)]]]; }
function mcp_fail(string $text): array { return ['content' => [['type' => 'text', 'text' => $text]], 'isError' => true]; }

function mcp_tools(array $cfg): array {
    $d = json_decode((string)@file_get_contents($cfg['tools']), true);
    if (!is_array($d['tools'] ?? null)) throw new RuntimeException('cannot read ' . $cfg['tools']);
    $out = [];
    foreach ($d['tools'] as $t) {
        $w = $t['waggle'];
        $t['inputSchema']['properties'] = (array)$t['inputSchema']['properties'];
        if ($w['layer'] === 'show' || $w['kind'] !== 'read') {
            $t['inputSchema']['properties'] += [
                'waggle_description' => ['type' => 'string', 'maxLength' => 300, 'description' => $w['layer'] === 'show'
                    ? 'One sentence for the user: what you are showing.'
                    : 'One sentence for the user: what exactly will happen, with names, not numbers. The user decides on it.'],
                'waggle_block' => ['type' => 'string', 'maxLength' => 64,
                    'description' => 'Id from waggle_block, when the user is to decide on several things at once.']];
            $t['inputSchema']['required'] = array_merge($t['inputSchema']['required'] ?? [], ['waggle_description']);
        }
        $out[$t['name']] = $t;
    }
    $own = ['layer' => 'own', 'kind' => 'read', 'wire' => []];
    $out['waggle_block'] = ['name' => 'waggle_block', 'waggle' => ['title' => fw_t('Prepares a question for the user')] + $own,
        'description' => 'Opens a block the user decides on at once. Use it only when several steps belong together;'
                       . ' pass the returned id to each of them as waggle_block. Do not open a block for a single thing.',
        'inputSchema' => ['type' => 'object', 'additionalProperties' => false, 'required' => ['name', 'description'], 'properties' => [
            'name'        => ['type' => 'string', 'maxLength' => 80,  'description' => 'Short title.'],
            'description' => ['type' => 'string', 'maxLength' => 300, 'description' => 'One sentence for the user: what it is about.']]]];
    $out['waggle_wait_for_batch_status'] = ['name' => 'waggle_wait_for_batch_status', 'waggle' => ['title' => fw_t('Waits for the user\'s decision')] + $own,
        'description' => 'Waits until the user decides on the block and returns the outcome: results, errors, reason for rejection.'
                       . ' Call it after every write. If it returns waiting, the user has not decided yet and you may wait again.',
        'inputSchema' => ['type' => 'object', 'additionalProperties' => false, 'required' => ['block'], 'properties' => [
            'block'   => ['type' => 'string', 'maxLength' => 64, 'description' => 'Id bloku.'],
            'timeout' => ['type' => 'integer', 'minimum' => 1, 'maximum' => $cfg['wait'], 'default' => $cfg['wait'],
                          'description' => 'How many seconds to wait.']]]];
    return $out;
}

/* Checks the arguments against the schema. Returns an error text or ''.
   Length is in BYTES, because that is how in_str() reads it — a longer
   text would be silently cut by the endpoint and nobody would know. */
function mcp_check_args(array $schema, array $args): string {
    $vl = (array)$schema['properties'];
    foreach ($schema['required'] ?? [] as $k)
        if (!isset($args[$k]) || $args[$k] === '') return "Missing parameter $k";
    foreach ($args as $k => $v) {
        $s = $vl[$k] ?? null;
        if ($s === null) return "Unknown parameter $k";
        $ok = ['string' => is_string($v), 'integer' => is_int($v), 'number' => is_int($v) || is_float($v),
               'boolean' => is_bool($v), 'array' => is_array($v) && array_values($v) === $v][$s['type']] ?? false;
        if (!$ok) return "Parameter $k must be {$s['type']}";
        if (isset($s['enum']) && !in_array($v, $s['enum'], true)) return "Parameter $k may only be: " . implode(', ', $s['enum']);
        if (isset($s['maxLength']) && strlen($v) > $s['maxLength'])  return "Parameter $k is longer than {$s['maxLength']} bytes";
        if (isset($s['minimum']) && $v < $s['minimum'])              return "Parameter $k must be at least {$s['minimum']}";
        if (isset($s['maximum']) && $v > $s['maximum'])              return "Parameter $k may be at most {$s['maximum']}";
        if ($s['type'] === 'array') {
            if (count($v) < ($s['minItems'] ?? 0))                   return "Parameter $k must not be empty";
            if (count($v) > ($s['maxItems'] ?? PHP_INT_MAX))         return "Parameter $k may have at most {$s['maxItems']} items";
            foreach ($v as $x) if (!is_int($x) || $x < 1)            return "Parameter $k must be a list of numbers";
        }
    }
    return '';
}

function mcp_call(array $cfg, string $mcp, string $name, array $args): array {
    $tool = mcp_tools($cfg)[$name] ?? null;
    if ($tool === null) return mcp_fail("Tool $name does not exist");
    if (($e = mcp_check_args($tool['inputSchema'], $args)) !== '') return mcp_fail($e);
    $w = $tool['waggle'];

    if ($name === 'waggle_block') return mcp_tool_block($cfg, $mcp, $args);
    if ($name === 'waggle_wait_for_batch_status')
        return mcp_tool_wait($cfg, $mcp, $args['block'], $args['timeout'] ?? $cfg['wait']);

    if (mcp_tx($cfg, $mcp, fn(&$st) => $st['expired']))
        return mcp_fail('The user session has expired. Stop, nothing can be called any more.');

    $sentence  = trim($args['waggle_description'] ?? '');
    $block = $args['waggle_block'] ?? '';
    unset($args['waggle_description'], $args['waggle_block']);

    if ($w['layer'] === 'data' && $w['kind'] === 'read') {
        [$code, $body] = mcp_http($cfg, 'data', $w['endpoint'], mcp_wire($tool, $args) + ['__agentic' => 1]);
        if ($code === 401) return mcp_expired($cfg, $mcp);
        return $code === 200 ? ['content' => [['type' => 'text', 'text' => $body]]] : mcp_fail(mcp_api_error($code, $body));
    }

    /* From here on the user will see it. */
    $cur = mcp_tx($cfg, $mcp, fn(&$st) => ['caller' => $st['caller'], 'block' => $st['blocks'][$block] ?? null]);
    if ($cfg['key'] === '' || $cfg['channel'] === '') return mcp_fail('Push is not configured on the server, nothing can be shown to the user.');
    if ($cur['caller'] === '') return mcp_fail('Tab id (X-Waggle-Caller) is missing, nothing can be shown to the user.');
    if ($block !== '' && $cur['block'] === null) return mcp_fail("Block $block does not exist");

    if ($w['layer'] === 'show') {
        $o = $cur['block'];
        if ($o !== null && $o['view'] === 'denied' && time() - $o['view_at'] < MCP_DENY_SEC)
            return mcp_fail('The user rejected showing this block.' . ($o['reason'] !== '' ? " Reason: {$o['reason']}" : ''));
        return mcp_show($cfg, $mcp, $tool, $args, $sentence, $block);
    }
    return mcp_write($cfg, $mcp, $tool, $args, $sentence, $block);
}

/* Block: an existing one or a new one. Call inside mcp_tx(). */
function mcp_block(array &$st, string $id, string $name, string $sentence): string {
    if ($id !== '') return $id;
    $id = mcp_id('b');
    $st['blocks'][$id] = ['name' => $name, 'description' => $sentence, 'cmds' => [],
                          'view' => '', 'view_at' => 0, 'reason' => ''];
    return $id;
}

function mcp_tool_block(array $cfg, string $mcp, array $a): array {
    $id = mcp_tx($cfg, $mcp, function (&$st) use ($a) { return mcp_block($st, '', $a['name'], $a['description']); });
    return mcp_ok(['block' => $id]);
}

/* Show: the BFF draws as always and its commands go to the browser. */
function mcp_show(array $cfg, string $mcp, array $tool, array $args, string $sentence, string $block): array {
    [$code, $body] = mcp_http($cfg, 'show', $tool['waggle']['endpoint'], mcp_wire($tool, $args) + ['__agentic' => 1]);
    $cmds = []; $err = null; $expired = $code === 401;
    foreach (explode("\n", $body) as $r) {
        if (trim($r) === '') continue;
        $d = json_decode($r, true);
        foreach (is_array($d['cmds'] ?? null) ? $d['cmds'] : [] as $c) {
            $op = $c['op'] ?? '';
            /* The BFF reports an expired session and any other error with status 200. */
            if ($op === 'error') { $err = (string)($c['message'] ?? 'Error'); $expired = $expired || (int)($c['code'] ?? 0) === 401; }
            elseif (in_array($op, MCP_OPS, true)) $cmds[] = $c;
        }
    }
    if ($expired) return mcp_expired($cfg, $mcp);
    if ($err !== null) return mcp_fail($err);
    if ($code !== 200)   return mcp_fail("The screen could not be obtained (HTTP $code)");
    if (!$cmds)          return mcp_fail('The screen drew nothing');

    $id = mcp_tx($cfg, $mcp, function (&$st) use ($cfg, $tool, $sentence, $block, $cmds) {
        $id = mcp_block($st, $block, $sentence, '');
        $cid = mcp_id('c');
        if (!mcp_push_in($cfg, $st, $id, ['id' => $cid, 'cmds' => $cmds])) return null;
        $b = &$st['blocks'][$id];
        $b['cmds'][] = ['id' => $cid, 'seq' => $st['seq'], 'cmds' => $cmds];
        $b['cmds'] = array_slice($b['cmds'], -MCP_MAX_VIEWS);
        return $id;
    });
    return $id === null ? mcp_fail('It could not be sent to the browser')
                        : mcp_ok(['status' => 'sent', 'block' => $id, 'mcp_session' => $mcp,
                                  'note' => 'The user sees it right away, or after allowing it in the dialog. Do not wait for it and do not claim they already see it.']);
}

/* Change data: not performed until the user approves it. */
function mcp_write(array $cfg, string $mcp, array $tool, array $args, string $sentence, string $block): array {
    $w = $tool['waggle'];
    $params = mcp_wire($tool, $args);
    if ($w['checkable']) {
        [$code, $body] = mcp_http($cfg, 'data', $w['endpoint'], $params + ['__agentic' => 1, '__check_only' => 1]);
        if ($code === 401) return mcp_expired($cfg, $mcp);
        if ($code !== 200) return mcp_fail(mcp_api_error($code, $body));
    }
    $r = mcp_tx($cfg, $mcp, function (&$st) use ($cfg, $tool, $w, $args, $params, $sentence, $block) {
        $id = mcp_block($st, $block, $w['title'], '');      // the sentence is on the step
        $s  = ['block' => $id, 'tool' => $tool['name'], 'endpoint' => $w['endpoint'], 'args' => $args, 'params' => $params,
               'description' => $sentence, 'check' => $w['checkable'] ? 'ok' : null,
               'state' => 'waiting', 'at' => time(), 'result' => null, 'error' => null, 'reason' => ''];
        $sid = mcp_id('s');
        if (!mcp_push_in($cfg, $st, $id, mcp_step_msg($sid, $s))) return null;
        $st['steps'][$sid] = $s;
        return [$id, $sid];
    });
    return $r === null ? mcp_fail('It could not be sent to the browser, nothing happened')
                       : mcp_ok(['status' => 'waiting', 'block' => $r[0], 'step' => $r[1], 'mcp_session' => $mcp,
                                'note' => 'Nothing has happened yet, the user must allow it in the dialog. Now call waggle_wait_for_batch_status.']);
}

/* How the block stands. status = waiting while waiting for the human or the execution. */
function mcp_status(array $st, string $block): ?array {
    $b = $st['blocks'][$block] ?? null;
    if ($b === null) return null;
    $out = ['status' => 'done', 'block' => $block];
    if ($b['cmds'] || $b['view'] !== '') {
        $out['view'] = ['state' => $b['cmds'] ? 'waiting' : $b['view']];
        if (!$b['cmds'] && $b['reason'] !== '') $out['view']['reason'] = $b['reason'];
        if ($b['cmds']) $out['status'] = 'waiting';
    }
    foreach ($st['steps'] as $id => $s) {
        if ($s['block'] !== $block) continue;
        /* It broke in the middle. We do not know whether the write succeeded, and repeating it blindly is not possible. */
        if ($s['state'] === 'running' && time() - $s['at'] > MCP_RUNNING_SEC) {
            $s['state'] = 'failed'; $s['error'] = 'Execution was interrupted, the result is unknown. Verify it by reading.';
        }
        if (in_array($s['state'], ['waiting', 'running'], true)) $out['status'] = 'waiting';
        $x = ['step' => $id, 'tool' => $s['tool'], 'state' => $s['state']];
        foreach (['result', 'error'] as $k) if ($s[$k] !== null) $x[$k] = $s[$k];
        if ($s['reason'] !== '') $x['reason'] = $s['reason'];
        $out['steps'][] = $x;
    }
    return $out;
}

/* Wait for the user. An agent that can sleep sends X-Waggle-Park with a
   key and does not wait: it returns at once and mcp_wake() wakes it up.
   Otherwise a PHP process waits here — hence the $cfg['wait'] cap, see
   docs/17. */
function mcp_tool_wait(array $cfg, string $mcp, string $block, int $sec): array {
    $park = in_header('X-Waggle-Park', 64);
    if ($park !== '' && !is_word($park)) $park = '';
    $deadline = time() + min($sec, $cfg['wait']);
    $beat = time();
    @set_time_limit($cfg['wait'] + 60);
    for (;;) {
        $r = mcp_tx($cfg, $mcp, function (&$st) use ($block, $park) {
            $x = mcp_status($st, $block);
            if ($x === null) return false;
            if ($park !== '') {
                /* Under the same lock as reading the state, so nobody clicks in between. */
                if ($x['status'] === 'waiting') { $st['park'] = ['key' => $park, 'block' => $block]; $x['status'] = 'parked'; }
                elseif ($st['park'] !== null && $st['park']['key'] === $park) $st['park'] = null;
            }
            return $x;
        });
        if ($r === false || $r === null) return mcp_fail("Block $block does not exist");
        if ($r['status'] !== 'waiting' || time() >= $deadline) return mcp_ok($r);
        usleep(500000);
        /* A space before the JSON means nothing, but nginx sees the
           connection is alive — otherwise it cuts it after
           fastcgi_read_timeout. And PHP notices from it that the agent
           left, and frees the process. */
        if (time() - $beat >= 15) { $beat = time(); mcp_headers(200); echo ' '; flush(); }
    }
}

/* Wakes a sleeping agent once it no longer waits for the user. The
   session comes from the request the user clicked with; it is stored
   nowhere. If it fails, it is retried on the next click or browser
   reconnect. */
function mcp_wake(array $cfg, string $mcp): void {
    if (($cfg['agent'] ?? '') === '') return;
    $p = mcp_tx($cfg, $mcp, function (&$st) {
        $p = $st['park'];
        if ($p === null) return null;
        $x = mcp_status($st, $p['block']);
        if ($x === null || $x['status'] === 'waiting') return null;
        $st['park'] = null;
        return $p + ['caller' => $st['caller'], 'result' => $x];
    });
    if ($p === null) return;
    $c = curl_init($cfg['agent']);
    curl_setopt_array($c, [CURLOPT_RETURNTRANSFER => true, CURLOPT_POST => true, CURLOPT_TIMEOUT => 5,
        CURLOPT_POSTFIELDS => json_text(['key' => $p['key'], 'mcp_session' => $mcp, 'result' => $p['result']]),
        CURLOPT_HTTPHEADER => array_merge(['Content-Type: application/json', 'X-App-Session: ' . $cfg['session'],
                                           'X-Waggle-Caller: ' . $p['caller'], 'Expect:'], $cfg['agent_headers'] ?? [])]);
    $t = curl_exec($c); $code = (int)curl_getinfo($c, CURLINFO_HTTP_CODE);
    if ($t !== false && $code >= 200 && $code < 300) return;
    error_log("[fw-mcp] could not wake the agent, HTTP $code");
    mcp_tx($cfg, $mcp, function (&$st) use ($p) {
        if ($st['park'] === null) $st['park'] = ['key' => $p['key'], 'block' => $p['block']];
    });
}

/* =====================================================================
 *  ENTRY FOR THE AGENT — JSON-RPC over POST
 * ===================================================================== */

function mcp_json(int $code, ?array $body): void {
    mcp_headers($code);
    if ($body !== null) echo json_text($body);
    exit;
}

function mcp_headers(int $code): void {
    if (headers_sent()) return;
    http_response_code($code);
    header('Cache-Control: no-store');
    header('X-Accel-Buffering: no');
    header('Content-Type: application/json; charset=utf-8');
}

function mcp_serve(array $cfg): void {
    @ini_set('display_errors', '0');
    while (ob_get_level() > 0) @ob_end_clean();
    $id = null;
    $err = function (int $http, int $rpc_code, string $text) use (&$id) {
        mcp_json($http, ['jsonrpc' => '2.0', 'id' => $id, 'error' => ['code' => $rpc_code, 'message' => $text]]);
    };
    try {
        if (($_SERVER['REQUEST_METHOD'] ?? '') !== 'POST') { header('Allow: POST'); mcp_json(405, null); }
        $in = json_decode((string)file_get_contents('php://input'), true, 32);
        if (!is_array($in) || !is_string($in['method'] ?? null)) $err(400, -32600, 'Invalid request');
        $id = is_int($in['id'] ?? null) || is_string($in['id'] ?? null) ? $in['id'] : null;
        $p  = is_array($in['params'] ?? null) ? $in['params'] : [];

        if ($cfg['session'] === '') $err(401, -32001, 'Missing session (X-App-Session)');

        if ($in['method'] === 'initialize') {
            [$code] = mcp_http($cfg, 'data', $cfg['session_check'], ['__agentic' => 1]);
            if ($code !== 200) $err($code === 401 ? 401 : 502, -32001, $code === 401 ? 'Session is not valid' : 'Session cannot be verified');
            $mcp = mcp_create($cfg);
            mcp_caller($cfg, $mcp);
            header('Mcp-Session-Id: ' . $mcp);
            $v = $p['protocolVersion'] ?? '';
            mcp_json(200, ['jsonrpc' => '2.0', 'id' => $id, 'result' => [
                'protocolVersion' => in_array($v, ['2024-11-05', '2025-03-26', '2025-06-18'], true) ? $v : '2025-03-26',
                'capabilities' => ['tools' => new stdClass()],
                'serverInfo'   => ['name' => $cfg['name'], 'version' => FW_MCP_RELEASE]]]);
        }

        $mcp = in_header('Mcp-Session-Id', 64);
        if (!mcp_is('m', $mcp) || !is_file(mcp_file($cfg, $mcp))) $err(404, -32001, 'Conversation does not exist, start again with initialize');
        mcp_caller($cfg, $mcp);

        if ($id === null) mcp_json(202, null);                 // a notification, it has no response
        switch ($in['method']) {
        case 'ping':
            $r = new stdClass(); break;
        case 'tools/list':
            $r = ['tools' => array_values(array_map(function ($t) {
                $t['title'] = $t['waggle']['title'];        // for humans, the model reads description
                unset($t['waggle']);
                return $t;
            }, mcp_tools($cfg)))];
            foreach ($r['tools'] as &$t) if (!$t['inputSchema']['properties']) $t['inputSchema']['properties'] = new stdClass();
            unset($t);
            break;
        case 'tools/call':
            $a = $p['arguments'] ?? [];
            if (!is_string($p['name'] ?? null) || !is_array($a)) $err(200, -32602, 'Invalid params');
            $r = mcp_call($cfg, $mcp, $p['name'], $a); break;
        default:
            $err(200, -32601, 'Method not found');
        }
        mcp_json(200, ['jsonrpc' => '2.0', 'id' => $id, 'result' => $r]);
    } catch (Throwable $e) {
        error_log('[fw-mcp] ' . $e->getMessage() . ' @ ' . $e->getFile() . ':' . $e->getLine());
        $err(200, -32603, 'Internal error');
    }
}

/* Which tab asked. The agent sends the header; the model does not know about it. */
function mcp_caller(array $cfg, string $mcp): void {
    $c = in_header('X-Waggle-Caller', 64);
    if (!is_word($c)) return;
    mcp_tx($cfg, $mcp, function (&$st) use ($c) { $st['caller'] = $c; });
}

/* =====================================================================
 *  ENTRY FOR THE BROWSER — BFF endpoints
 * ===================================================================== */

function mcp_bff(array $cfg, string $fn): void {
    /* 1. inputs */
    $mcp   = in_str('mcp_session', 64);
    $block = in_str('block', 64);
    $kind  = in_str('kind', 8);
    $step_ids = array_filter(explode(',', in_str('steps', 8192)), fn($s) => mcp_is('s', $s));
    $seq   = in_int('seq');
    $reason = in_str('reason', 500);
    $caller = in_str('waggle_caller', 64);

    /* 2. semantics */
    $ok = $fn === 'waggle_agent_batch_ok';
    if ($ok || $fn === 'waggle_agent_batch_deny') {
        if ($kind !== 'view' && $kind !== 'step')             throw_http_error(400, fw_t('Invalid confirmation kind'));
        if (!mcp_is('m', $mcp) || !mcp_is('b', $block))       throw_http_error(400, fw_t('Invalid block'));
        if ($kind === 'step' && !$step_ids)                      throw_http_error(400, fw_t('No steps given'));
        /* A human approves data changes. The flag says a machine is calling. */
        if ($kind === 'step' && in_agentic())                 throw_http_error(403, fw_t('The step must be confirmed by the user'));
    } elseif ($fn === 'waggle_agent_attach') {
        if (!is_word($caller) || ($mcp !== '' && !mcp_is('m', $mcp))) throw_http_error(400, fw_t('Invalid connection'));
    } elseif ($fn !== 'waggle_agent_session')                 throw_http_error(404, fw_t('Unknown operation'));

    /* 3. session — always for real, not from cache: this is how we learn it expired */
    [$code] = mcp_http($cfg, 'data', $cfg['session_check'], in_agentic() ? ['__agentic' => 1] : []);
    if ($code === 401) {
        send_answer([['op' => 'session', 'value' => null],
                     ['op' => 'error', 'code' => 401, 'message' => fw_t('Session expired, please log in again')]]);
        return;
    }
    if ($code !== 200) throw_http_error(502, fw_t('The service has problems, please try again shortly'));
    if ($fn === 'waggle_agent_session') return;

    /* 4. permission: the conversation is looked up under one's own session fingerprint, a foreign one is not found */
    /* 5. work, 6. response */
    if ($fn === 'waggle_agent_attach') { mcp_attach($cfg, $mcp, $caller); return; }

    $found = mcp_tx($cfg, $mcp, function (&$st) use ($block, $kind, $ok, $step_ids, $seq, $reason) {
        if (!isset($st['blocks'][$block])) return null;
        if ($kind === 'view') {
            $b = &$st['blocks'][$block];
            $b['cmds'] = array_values(array_filter($b['cmds'], fn($c) => $c['seq'] > $seq));
            $b['view'] = $ok ? 'shown' : 'denied'; $b['view_at'] = time(); $b['reason'] = $ok ? '' : $reason;
            return [];
        }
        $chosen = [];
        foreach ($st['steps'] as $id => &$s) {
            if ($s['block'] !== $block || $s['state'] !== 'waiting' || !in_array($id, $step_ids, true)) continue;
            $s['at'] = time();
            if ($ok) { $s['state'] = 'running'; $chosen[$id] = $s; }
            else     { $s['state'] = 'denied'; $s['reason'] = $reason; }
        }
        return $chosen;
    });
    if ($found === null) throw_http_error(404, fw_t('This request no longer exists'));
    if ($found) mcp_run($cfg, $mcp, $found);
    mcp_wake($cfg, $mcp);
}

/* Performs approved steps in order; after an error the rest is skipped.
   Each one is already in the running state, so a second click does not
   start it again. */
function mcp_run(array $cfg, string $mcp, array $step_ids): void {
    ignore_user_abort(true);           // a closed tab must not leave the work half done
    @set_time_limit(0);
    $failed = ''; $done = 0;
    foreach ($step_ids as $id => $s) {
        $change = ['at' => time()];
        if ($failed !== '') {
            $change += ['state' => 'skipped', 'error' => "A previous step failed: $failed"];
        } else {
            mcp_tx($cfg, $mcp, function (&$st) use ($id) { $st['steps'][$id]['at'] = time(); });
            [$code, $body] = mcp_http($cfg, 'data', $s['endpoint'], $s['params']);
            if ($code === 200) {
                $done++;
                $change += ['state' => 'done', 'result' => json_decode($body, true)];
            } else {
                $err = $code === 0 ? 'The service did not respond, the result is unknown. Verify it by reading.' : mcp_api_error($code, $body);
                $change += ['state' => 'failed', 'error' => $err, 'code' => $code];
                $failed = $s['description'];
                send_answer(['op' => 'notify', 'kind' => 'error', 'message' => "{$s['description']}: $err"]);
            }
        }
        mcp_tx($cfg, $mcp, function (&$st) use ($id, $change) { $st['steps'][$id] = $change + $st['steps'][$id]; });
    }
    if ($failed === '') send_answer(['op' => 'notify', 'kind' => 'success', 'message' => $done === 1 ? fw_t('Done.') : fw_t('Done, steps: {n}.', ['n' => $done])]);
    elseif (count($step_ids) - $done > 1)
        send_answer(['op' => 'notify', 'kind' => 'warning', 'message' => fw_t('The remaining steps were not performed because of an error.')]);
}

/* The browser (re)connected: it gets the questions not answered yet.
   Without $mcp only those belonging to this tab (F5, sleeping laptop);
   with $mcp the tab takes the conversation over (a chat opened elsewhere). */
function mcp_attach(array $cfg, string $mcp, string $caller): void {
    foreach ($mcp !== '' ? [$mcp] : mcp_list($cfg) as $m) {
        mcp_tx($cfg, $m, function (&$st) use ($cfg, $mcp, $caller) {
            if ($mcp !== '') $st['caller'] = $caller;
            elseif ($st['caller'] !== $caller) return;
            foreach ($st['steps'] as $id => $s)
                if ($s['state'] === 'waiting') mcp_push_in($cfg, $st, $s['block'], mcp_step_msg($id, $s));
            foreach ($st['blocks'] as $bid => $b)
                foreach ($b['cmds'] as $i => $c)
                    if (mcp_push_in($cfg, $st, $bid, ['id' => $c['id'], 'cmds' => $c['cmds']]))
                        $st['blocks'][$bid]['cmds'][$i]['seq'] = $st['seq'];
        });
        mcp_wake($cfg, $m);
    }
}

/* Takes the conversation over to this tab, unless it is there already. Called by the chat. */
function mcp_takeover(array $cfg, string $mcp, string $caller): void {
    if (mcp_tx($cfg, $mcp, fn(&$st) => $st['caller'] !== $caller)) mcp_attach($cfg, $mcp, $caller);
}
