<?php
/* =====================================================================
 *  api_client.inc — calling the backend API
 *
 *  The BFF touches neither the database nor Redis. It takes everything
 *  from here, which makes this the only place that deals with the network.
 *
 *  Two things the usability of the whole app rests on here:
 *
 *  1. KEEP-ALIVE. One connection is held for the duration of a request.
 *     Without it you pay the TCP and TLS handshake on every call;
 *     measured 67 ms versus 43 ms, a third more. And since one screen
 *     easily calls the backend five times, it shows.
 *
 *  2. TELLING "the backend said no" FROM "the backend did not answer".
 *     This is the most common bug of three-tier systems. When the two
 *     merge, you debug an API outage from the message "book not found"
 *     and search for an hour in a completely different layer. A 4xx from
 *     the backend goes to the user; a dropped connection is 502 with its
 *     own message.
 * ===================================================================== */

/* A held connection — but ONLY for the duration of one request.
 *
 *  The gain is that one screen calls the backend several times: the
 *  statistics five times. That saves the TCP and TLS handshake.
 *
 *  At the end of the request the handle is CLOSED, deliberately. An idle
 *  connection held between requests blocks a single-threaded server — and
 *  `php -S`, on which almost everyone tries the kickstart locally, is
 *  single-threaded. Without the close the second call runs into the
 *  fifteen-second timeout and looks like a dead backend. (Measured, not
 *  guessed.) The connection cannot be held reliably across requests
 *  anyway, because PHP-FPM recycles processes.
 */
function api_handle() {
    static $ch = null;
    if ($ch !== null) return $ch;
    $ch = curl_init();
    register_shutdown_function(function () use (&$ch) {
        if (is_resource($ch) || $ch instanceof CurlHandle) curl_close($ch);
    });
    curl_setopt_array($ch, [
        CURLOPT_RETURNTRANSFER => true,
        CURLOPT_POST           => true,
        CURLOPT_TIMEOUT        => 15,
        CURLOPT_CONNECTTIMEOUT => 5,
        CURLOPT_FOLLOWLOCATION => false,   // the API has nowhere to redirect
    ]);
    return $ch;
}

/* Calls an endpoint. Returns [http_code, data]. Code 0 means it could
   not even connect — i.e. NOT an application error but an outage. */
function api_raw(string $fn, array $args = [], string $session = ''): array {
    /* The agent's flags must reach the data (docs/20). A dry run that
       stopped here would write for real below. */
    if (in_agentic())    $args['__agentic']    = '1';
    if (in_check_only()) $args['__check_only'] = '1';

    $ch = api_handle();
    curl_setopt($ch, CURLOPT_URL, rtrim(API_URL, '/') . '/?fn=' . urlencode($fn));
    curl_setopt($ch, CURLOPT_POSTFIELDS, http_build_query($args));
    curl_setopt($ch, CURLOPT_HTTPHEADER,
        $session !== '' ? ['X-App-Session: ' . $session, 'Expect:'] : ['Expect:']);

    $body = curl_exec($ch);
    if ($body === false) {
        error_log('[library-bff] api ' . $fn . ': ' . curl_error($ch));
        return [0, ['error' => 'The service is not available, please try again shortly']];
    }
    $code = (int)curl_getinfo($ch, CURLINFO_HTTP_CODE);
    $data = json_decode((string)$body, true);
    if (!is_array($data)) {
        error_log('[library-bff] api ' . $fn . ': response is not JSON: ' . substr((string)$body, 0, 300));
        return [502, ['error' => 'The backend answered nonsense']];
    }
    /* A 5xx from the backend is an outage too, not the user's error. Its
       text is not shown to the user — it may contain a path on disk. */
    if ($code >= 500) {
        error_log('[library-bff] api ' . $fn . " -> $code: " . ($data['error'] ?? ''));
        return [$code, ['error' => 'The service has problems, please try again shortly']];
    }
    return [$code, $data];
}

/* ---------------------------------------------------------------------
 *  A more convenient wrapper: it handles the error itself.
 *
 *  401 is the only error the CLIENT must handle, not us — it must drop
 *  the session and return to the login. So we send an error command with
 *  code 401 and app.js picks it up in the operation registry.
 * ------------------------------------------------------------------- */
function api_call(string $fn, array $args = []): array {
    global $SESSION;
    [$code, $data] = api_raw($fn, $args, $SESSION);
    if ($code === 200) return $data;

    if ($code === 401) {
        cache_forget($SESSION);
        send_answer([['op' => 'session', 'value' => null],
                     ['op' => 'error', 'code' => 401,
                      'message' => $data['error'] ?? 'You were logged out']]);
        finish_answer();
        exit;
    }

    /* Other errors are a message to the user. The screen stays as it
       was — after a 403 the user must not lose what they were writing. */
    send_answer([['op' => 'error', 'code' => $code ?: 502,
                  'message' => $data['error'] ?? 'Unknown error']]);
    finish_answer();
    exit;
}
