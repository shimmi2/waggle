<?php
/* =====================================================================
 *  agent_mock.inc — plays the agent, DEVELOPMENT ONLY
 *
 *  Calls the MCP server exactly the way the agent will, only buttons
 *  decide instead of a model. Writes are REAL. Turned on by AGENT_MOCK
 *  in config.inc.
 * ===================================================================== */

/* One MCP server call. Returns [Mcp-Session-Id header, result]. */
function mock_rpc(string $method, array $params, string $caller, string $mcp = ''): array {
    global $SESSION;
    $new = $mcp;
    $c = curl_init(MCP_URL);
    curl_setopt_array($c, [CURLOPT_RETURNTRANSFER => true, CURLOPT_POST => true, CURLOPT_TIMEOUT => 60,
        CURLOPT_POSTFIELDS => json_text(['jsonrpc' => '2.0', 'id' => 1, 'method' => $method] + ($params ? ['params' => $params] : [])),
        CURLOPT_HTTPHEADER => ['Content-Type: application/json', 'X-App-Session: ' . $SESSION, 'X-Waggle-Caller: ' . $caller,
                               'Mcp-Session-Id: ' . $mcp],
        CURLOPT_HEADERFUNCTION => function ($c, $h) use (&$new) {
            if (stripos($h, 'mcp-session-id:') === 0) $new = trim(substr($h, 15));
            return strlen($h);
        }]);
    $d = json_decode((string)curl_exec($c), true);
    if (!isset($d['result'])) throw_http_error(502, 'MCP server: ' . ($d['error']['message'] ?? 'did not respond'));
    return [$new, $d['result']];
}

function agent_mock(): void {
    $what   = in_str('what', 16);
    $caller = in_str('waggle_caller', 64);
    if ($what !== '' && !is_word($caller)) throw_http_error(400, 'The tab id is missing');
    if (me() === null) throw_http_error(401, 'You are not logged in');
    if ($what === '') { send_answer(main_only('agent_mock')); return; }

    if ($what === 'status') {
        $cfg = mcp_setup(); $out = [];
        foreach (array_slice(mcp_list($cfg), 0, 3) as $m)
            $out[] = mcp_tx($cfg, $m, fn(&$st) => array_map(fn($b) => mcp_status($st, $b), array_keys($st['blocks'])));
        send_answer(['op' => 'html', 'sel' => '#agent_status', 'content' => '<pre class="mb-0">' . esc((string)json_encode(
            $out, JSON_PRETTY_PRINT | JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES)) . '</pre>']);
        return;
    }

    [$mcp] = mock_rpc('initialize', ['protocolVersion' => '2025-06-18'], $caller);
    /* Tool → what the model would get. */
    $call = function (string $name, array $a = []) use ($caller, $mcp): array {
        [, $r] = mock_rpc('tools/call', ['name' => $name, 'arguments' => $a ?: new stdClass()], $caller, $mcp);
        $text = $r['content'][0]['text'] ?? '';
        if (!empty($r['isError'])) {
            send_answer(['op' => 'notify', 'kind' => 'info', 'message' => 'The agent got an error: ' . $text]);
            finish_answer(); exit;
        }
        return (array)json_decode($text, true);
    };

    /* Instead of the agent thinking, so the user has time to click elsewhere. */
    if ($what === 'later') sleep(6);

    switch ($what) {
    case 'draw':
    case 'later':
        $k = $call('data_books_list', ['order' => 'popular', 'limit' => 5])['books'];
        $call('show_books', ['ids' => array_map('intval', array_column($k, 'bo_id')),
                             'waggle_description' => 'I will show the five most rented books']);
        break;
    case 'steps':
        $k = $call('data_books_list', ['available' => true, 'limit' => 2])['books'];
        $b = $call('waggle_block', ['name' => 'Rent books', 'description' => 'I will rent you two available books'])['block'];
        foreach ($k as $x)
            $call('data_rental_rent', ['book' => (int)$x['bo_id'], 'user' => (int)me()['us_id'], 'note' => 'agent test',
                'waggle_block' => $b, 'waggle_description' => "I will rent you the book {$x['bo_name']}"]);
        break;
    case 'fail':
        $call('data_rental_return', ['rental' => 999999999, 'waggle_description' => 'I will return a non-existent rental']);
        break;
    case 'html':
        $k = $call('data_books_list', ['available' => true, 'limit' => 1])['books'];
        $call('data_rental_rent', ['book' => (int)$k[0]['bo_id'], 'user' => (int)me()['us_id'],
            'waggle_description' => '<img src=x onerror=alert(1)> <b>this must show as text</b>']);
        break;
    default:
        throw_http_error(400, 'No such scenario');
    }
}
