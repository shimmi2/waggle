<?php
/* =====================================================================
 *  fw-chat.inc — chat with the agent, BFF side (optional)
 *  https://github.com/shimmi2/waggle
 *
 *  Copyright 2026 Tomáš Šimek
 *  SPDX-License-Identifier: Apache-2.0
 *  Full licence text: the LICENSE file, or
 *  http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Library, do not edit in a project. Described in docs/en/18-chat.md.
 *
 *  Sits between the browser (fw-chat.js) and the agent (stanban-agent).
 *  It turns the progress the agent sends into ordinary framework
 *  commands; HOW each message looks is decided by the project's
 *  $cfg['frag'] function.
 *
 *  The content of the answer is not inspected, Markdown is only turned
 *  into safe HTML. The agent draws screens another way: with show_…
 *  tools through the MCP server.
 *
 *  THE PROJECT VERIFIES SESSION AND PERMISSION before it calls chat_bff().
 *
 *  Requires fw.inc, and fw-mcp.inc for handing a conversation over to
 *  another tab.
 * ===================================================================== */

const CHAT_MAX_MESSAGE = 16384;   // bytes
const CHAT_MAX_PROMPT  = 32768;
const CHAT_STREAM_SEC  = 600;     // then the client reconnects

function chat_bff(array $cfg, string $fn): void {
    /* 1. inputs — one byte more, so we can tell what would be cut */
    $id     = in_str('chat', 40);
    $text   = trim(in_str('message', CHAT_MAX_MESSAGE + 1));
    $prompt = trim(in_str('prompt', CHAT_MAX_PROMPT + 1));
    $from   = max(0, in_int('from'));
    $debug  = in_str('debug', 1) === '1';

    /* 2. semantics */
    if ($id !== '' && !preg_match('/^c-[0-9a-f]{32}$/D', $id)) throw_http_error(400, fw_t('Invalid conversation'));

    switch ($fn) {
    case 'waggle_chat_stop':
        if ($id !== '') chat_http($cfg, 'POST', "/v1/chats/$id/stop", []);
        return;

    case 'waggle_chat_read':
        [$code, $d] = chat_http($cfg, 'GET', '/v1/chats');
        if ($code !== 200) chat_unavailable($code);
        $mine = null;
        foreach ($d['chats'] ?? [] as $c) if ($id === '' || $c['id'] === $id) { $mine = $c; break; }
        if ($mine === null) {
            send_answer([['op' => 'html', 'sel' => $cfg['sel'], 'content' => ''],
                         ['op' => 'chat', 'id' => '', 'n' => 0, 'status' => 'idle']]);
            return;
        }
        /* The conversation belongs to the tab looking at it: dialogs go there. */
        if (isset($cfg['mcp']) && is_word($cfg['caller']))
            foreach ($mine['mcp'] ?? [] as $m) mcp_takeover($cfg['mcp'], $m, $cfg['caller']);
        chat_stream($cfg, $mine['id'], $from, $debug);
        return;

    case 'waggle_chat_send':
        if ($text === '') throw_http_error(400, fw_t('Empty message'));
        if (strlen($text) > CHAT_MAX_MESSAGE || strlen($prompt) > CHAT_MAX_PROMPT)
            throw_http_error(400, fw_t('Message is too long'));
        [$code, $d] = chat_http($cfg, 'POST', '/v1/chats' . ($id !== '' ? "/$id" : ''),
                                ['message' => $text] + ($prompt !== '' ? ['prompt' => $prompt] : []));
        if ($code === 404) {
            send_answer([['op' => 'html', 'sel' => $cfg['sel'], 'content' => ''],
                         ['op' => 'chat', 'id' => '', 'n' => 0, 'status' => 'idle'],
                         ['op' => 'notify', 'kind' => 'warning', 'message' => fw_t('The conversation has ended. Send the message again to start a new one.')]]);
            return;
        }
        if ($code !== 202) chat_unavailable($code);
        send_answer(['op' => 'chat', 'id' => $d['id'], 'status' => 'running', 'sent' => 1]);
        chat_stream($cfg, $d['id'], $id === '' ? 0 : $from, $debug);
        return;
    }
    throw_http_error(404, fw_t('Unknown operation'));
}

function chat_unavailable(int $code): void {
    if ($code === 409) throw_http_error(409, fw_t('The agent is still working'));
    throw_http_error(502, fw_t('The agent is not available right now, please try again shortly'));
}

/* Returns [HTTP code, data]. With $cteni the body is not returned but passed on in pieces. */
function chat_http(array $cfg, string $method, string $path, ?array $body = null, ?callable $reader = null): array {
    $c = curl_init(rtrim($cfg['url'], '/') . $path);
    curl_setopt_array($c, [CURLOPT_CUSTOMREQUEST => $method, CURLOPT_RETURNTRANSFER => true, CURLOPT_CONNECTTIMEOUT => 3,
        CURLOPT_TIMEOUT => $reader ? CHAT_STREAM_SEC : 20, CURLOPT_FOLLOWLOCATION => false,
        CURLOPT_HTTPHEADER => ['Authorization: Bearer ' . $cfg['key'], 'X-App-Session: ' . $cfg['session'],
                               'X-Waggle-Caller: ' . (is_word($cfg['caller']) ? $cfg['caller'] : ''),
                               'Content-Type: application/json', 'Expect:']]);
    if ($body !== null) curl_setopt($c, CURLOPT_POSTFIELDS, json_encode((object)$body, JSON_UNESCAPED_UNICODE | JSON_INVALID_UTF8_SUBSTITUTE));
    if ($reader) curl_setopt($c, CURLOPT_WRITEFUNCTION, function ($c, $chunk) use ($reader) { $reader($chunk); return strlen($chunk); });
    $t = curl_exec($c);
    $code = (int)curl_getinfo($c, CURLINFO_HTTP_CODE);
    if ($t === false && !$reader) error_log("[fw-chat] $path: " . curl_error($c));
    $d = is_string($t) ? json_decode($t, true) : null;
    return [$code, is_array($d) ? $d : []];
}

/* Progress from event $from until the end of the run. */
function chat_stream(array $cfg, string $id, int $from, bool $debug): void {
    @set_time_limit(0);
    if ($from === 0) send_answer(['op' => 'html', 'sel' => $cfg['sel'], 'content' => '']);
    send_answer(['op' => 'chat', 'id' => $id, 'n' => $from, 'status' => 'running']);
    fw_stream_start();
    flush_answer();

    $buf = ''; $n = $from; $ended = false;
    chat_http($cfg, 'GET', "/v1/chats/$id?from=$from", null, function (string $chunk) use (&$buf, &$n, &$ended, $cfg, $debug) {
        $buf .= $chunk;
        while (($p = strpos($buf, "\n\n")) !== false) {
            $ev = substr($buf, 0, $p);
            $buf = substr($buf, $p + 2);
            if (!preg_match('/^data: (.*)$/m', $ev, $m)) {
                /* Agent ping. Passed on so a proxy does not cut the connection
                   and so we notice the browser has left — PHP then ends
                   by itself. */
                send_answer(['op' => 'chat', 'status' => 'running']);
                flush_answer();
                continue;
            }
            $d = (array)json_decode($m[1], true);
            if (strpos($ev, "event: end\n") === 0) {
                $ended = true;
                $status = (string)($d['status'] ?? 'idle');
                if ($status === 'interrupted') chat_show($cfg, 'error', ['text' => fw_t('The agent was interrupted. You can continue with another message.')]);
                send_answer(['op' => 'chat', 'status' => $status]);
                flush_answer();
                continue;
            }
            if (preg_match('/^id: (\d+)$/m', $ev, $i)) $n = (int)$i[1];
            chat_event($cfg, $d, $debug);
            send_answer(['op' => 'chat', 'n' => $n]);
            flush_answer();
        }
    });
    /* Without an end ($ended) the client notices the status is still running and reconnects. */
}

function chat_show(array $cfg, string $kind, array $vars): void {
    send_answer(['op' => 'append', 'sel' => $cfg['sel'], 'content' => $cfg['frag']($kind, $vars)]);
}

/* One agent event. What is only for debugging is not sent to the browser without it. */
function chat_event(array $cfg, array $d, bool $debug): void {
    $text = (string)($d['text'] ?? '');
    switch ($d['type'] ?? '') {
    case 'user':      chat_show($cfg, 'user', ['text' => $text]); break;
    case 'narration':
    case 'answer':    if (trim($text) !== '') chat_show($cfg, 'answer', ['html' => chat_md($text)]); break;
    case 'reasoning': if ($debug) chat_show($cfg, 'debug', ['text' => $text]); break;
    case 'tool':
        $title = (string)($d['title'] ?? '');
        chat_show($cfg, 'tool', ['text' => $title !== '' ? $title : (string)($d['name'] ?? '')]);
        if ($debug) chat_show($cfg, 'debug', ['text' => (string)($d['label'] ?? '')]);
        break;
    case 'usage':     send_answer(['op' => 'chat', 'context' => (int)($d['context'] ?? 0), 'limit' => (int)($d['limit'] ?? 0)]); break;
    case 'waiting':   chat_show($cfg, 'waiting', ['text' => fw_t('Waiting for your decision in the dialog.')]); break;
    case 'stopped':   chat_show($cfg, 'waiting', ['text' => fw_t('Stopped.')]); break;
    case 'error':
        if (($d['code'] ?? '') === 'session')
            send_answer([['op' => 'session', 'value' => null],
                         ['op' => 'error', 'code' => 401, 'message' => fw_t('Session expired, please log in again')]]);
        else chat_show($cfg, 'error', ['text' => ['busy' => fw_t('The model is overloaded right now, please try again shortly.'),
            'mcp' => fw_t('The agent could not reach the application tools.')][$d['code'] ?? ''] ?? fw_t('The model did not respond, please try again.')]);
    }
}

/* ---------------------------------------------------------------------
 *  Markdown from the model -> HTML. Only what models really write.
 *
 *  The WHOLE text is escaped first and markup is added only afterwards,
 *  so no HTML can get through from the model. Links and images are
 *  deliberately not supported: the model writes the address, and it may
 *  have read it in foreign data.
 * ------------------------------------------------------------------- */
function chat_md(string $s): string {
    $lines = explode("\n", esc(str_replace("\r", '', trim($s))));
    $out = ''; $para = []; $list = ''; $i = 0; $n = count($lines);
    $close_open = function () use (&$out, &$para, &$list) {
        if ($para) { $out .= '<p>' . implode('<br>', array_map('chat_md_line', $para)) . '</p>'; $para = []; }
        if ($list !== '') { $out .= "</$list>"; $list = ''; }
    };
    $cells = fn(string $r): array => array_map('trim', explode('|', trim(trim($r), '|')));
    for (; $i < $n; $i++) {
        $r = $lines[$i];
        if (preg_match('/^\s*```/', $r)) {
            $close_open();
            $code_lines = [];
            while (++$i < $n && !preg_match('/^\s*```/', $lines[$i])) $code_lines[] = $lines[$i];
            $out .= '<pre>' . implode("\n", $code_lines) . '</pre>';
        } elseif (trim($r) === '') {
            /* An empty line between items does not end the list. */
            if ($para || $list === '' || !preg_match('/^\s*([-*+•]|\d+[.)])\s+/u', $lines[$i + 1] ?? '')) $close_open();
        } elseif (preg_match('/^\s*([-*+•]|\d+[.)])\s+(.*)$/u', $r, $m)) {
            $tag = ctype_digit($m[1][0]) ? 'ol' : 'ul';
            if ($list !== $tag) {
                $close_open();
                $start = $tag === 'ol' && (int)$m[1] > 1 ? ' start="' . (int)$m[1] . '"' : '';
                $out .= "<$tag$start>";
                $list = $tag;
            }
            $out .= '<li>' . chat_md_line($m[2]) . '</li>';
        } elseif (preg_match('/^#{1,6}\s+(.*)$/', $r, $m)) {
            $close_open();
            $out .= '<p><b>' . chat_md_line($m[1]) . '</b></p>';
        } elseif (strpos($r, '|') !== false && preg_match('/^[\s|:-]*-[\s|:-]*$/', $lines[$i + 1] ?? '') && strpos($lines[$i + 1], '|') !== false) {
            $close_open();
            $out .= '<table><thead><tr><th>' . implode('</th><th>', array_map('chat_md_line', $cells($r))) . '</th></tr></thead><tbody>';
            for ($i += 2; $i < $n && strpos($lines[$i], '|') !== false; $i++)
                $out .= '<tr><td>' . implode('</td><td>', array_map('chat_md_line', $cells($lines[$i]))) . '</td></tr>';
            $i--;
            $out .= '</tbody></table>';
        } else {
            if ($list !== '') $close_open();
            $para[] = $r;
        }
    }
    $close_open();
    return $out;
}
function chat_md_line(string $r): string {
    $r = preg_replace('/`([^`]+)`/', '<code>$1</code>', $r);
    return preg_replace('/\*\*(?=\S)(.+?)(?<=\S)\*\*/', '<b>$1</b>', $r);
}
