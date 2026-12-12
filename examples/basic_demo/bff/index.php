<?php
/* =====================================================================
 *  bff/index.php — demo BFF
 *
 *  One dispatcher, two fragment sets:
 *      pages/plain/   for ../app            (bare HTML)
 *      pages/lte/     for ../app-adminlte   (AdminLTE 4)
 *
 *  The app sends the skin in every request via Fw.init({params:{skin:…}}).
 *  Endpoints, session and protocol are exactly the same for both — only
 *  the markup differs, which is exactly the boundary where a template
 *  belongs.
 *
 *  Endpoint convention, in this order:
 *    1. import inputs    2. semantics   3. session (401)
 *    4. permission (403) 5. work        6. send_answer()
 *
 *  The answer is atomic: until the script finishes not a byte has left,
 *  so an honest HTTP status can be returned until the last moment.
 * ===================================================================== */

require __DIR__ . '/config.inc';       // must be first
require __DIR__ . '/../../../fw.inc';
require __DIR__ . '/inc/app.inc';
require __DIR__ . '/inc/auth.inc';
require __DIR__ . '/inc/stream.inc';
fw_boot();

$skin     = in_str('skin', 8) === 'lte' ? 'lte' : 'plain';
$PAGES    = __DIR__ . '/pages/' . $skin;

$function = in_str('function', 64);
$session  = in_header('X-App-Session');
$serial   = in_header('X-App-Serial');
$user     = session_user($session);

/* A complete screen for the given login state. */
function screen(string $PAGES, ?array $user, string $serial, string $body, array $vars = []): array {
    $menu = $user === null ? 'menu_guest.inc' : 'menu_user.inc';
    return [
        ['op' => 'html', 'sel' => 'left_menu', 'content' => render("$PAGES/$menu",     ['user' => $user])],
        ['op' => 'html', 'sel' => 'top_frame', 'content' => render("$PAGES/top_bar.inc", ['user' => $user])],
        ['op' => 'html', 'sel' => 'main',
         'content' => render("$PAGES/$body", $vars + ['user' => $user, 'serial' => $serial])],
    ];
}

/* Common start: issue a token and verify the broker really runs.
   Until the first byte has left, we can return an honest HTTP status. */
function busy_channel(?array $user, string $session): array {
    if ($user === null) throw_http_error(401, 'You are not logged in');
    $tok = stream_token($session, 'main');
    $sig = stream_key($session, 'main');
    if ($tok === '') throw_http_error(500, 'Could not issue a channel token');
    /* The verification publish carries only debug, which passes unsigned too. */
    if (!fw_publish(STREAM_PUB_URL, $tok, [['op' => 'debug', 'message' => 'busy: channel alive']]))
        throw_http_error(503, 'nchan is not running at ' . STREAM_PUB_URL
                            . ' — see nginx-nchan.conf.example');
    /* BOTH are returned: the token says where, the key what to sign
       with. If only the token were returned, the caller would have to get
       the key again — and that is easy to forget precisely in the branch
       nobody clicks through. */
    return [$tok, $sig];
}

/* ---------------------------------------------------------------------
 *  The page_* shortcut — serving pages directly through the output buffer.
 *  The path is safe by construction: is_word() lets through no '/', '.' or NUL.
 * ------------------------------------------------------------------- */
if (strncmp($function, 'page_', 5) === 0) {
    if (!is_word($function)) throw_http_error(400, 'Invalid page name');
    /* The same as the migration guide advises: pages do not check the
       login themselves, the check belongs in the wrapper. */
    if ($user === null) throw_http_error(401, 'You are not logged in');

    start_direct_answer(['sel' => 'main']);
    if     (is_file("$PAGES/$function.html")) readfile("$PAGES/$function.html");
    elseif (is_file("$PAGES/$function.inc"))  require  "$PAGES/$function.inc";
    else { finish_direct_answer(); throw_http_error(404, "Page $function does not exist"); }
    finish_direct_answer();

    send_answer(['op' => 'history', 'url' => "#?function=$function"]);
    finish_answer();
    exit;
}

switch ($function) {

/* ------------------------------------------------------------------ */
case 'index':
default:
    send_answer(screen($PAGES, $user, $serial,
                       $user === null ? 'welcome.inc' : 'dashboard.inc'));
    if ($user !== null) send_answer(stream_subscribe_cmd($session, 'main'));
    send_answer(['op' => 'history', 'url' => '#?function=index']);
    break;

/* ------------------------------------------------------------------ */
case 'do_login':
    $login = in_str('user', 64);
    $pass  = in_str('password', 256);
    if ($login === '' || $pass === '') throw_http_error(400, 'Fill in both name and password');

    $u = check_password($login, $pass);
    if ($u === null) {
        /* A failure is not a protocol error but a normal app state. */
        send_answer(['op' => 'html', 'sel' => 'main',
                     'content' => render("$PAGES/login_failed.inc", ['login' => $login])]);
        break;
    }

    $new = make_session($u, $serial);
    send_answer(array_merge(
        [['op' => 'session', 'value' => $new]],          // must be FIRST
        screen($PAGES, $u, $serial, 'dashboard.inc'),
        [stream_subscribe_cmd($new, 'main')]
    ));
    break;

/* ------------------------------------------------------------------ */
case 'do_logout':
    send_answer(array_merge(
        [['op' => 'unsubscribe']],                       // without name = all channels
        [['op' => 'session', 'value' => null]],
        screen($PAGES, null, $serial, 'welcome.inc')
    ));
    break;

/* ------------------------------------------------------------------ */
case 'form_test':
case 'sync':
case 'progress':
case 'busy':
    send_answer([
        ['op' => 'html', 'sel' => 'main', 'content' => render("$PAGES/$function.inc", ['user' => $user])],
        ['op' => 'history', 'url' => "#?function=$function"],
    ]);
    break;

/* ------------------------------------------------------------------ */
case 'save_form_test':
    $name  = in_str('name', 128);
    $count = in_int('count');
    $note  = in_str('note', 1024);

    if ($name === '')                   throw_http_error(400, 'The name is required');
    if ($count < 1 || $count > 99)      throw_http_error(400, 'The count must be 1 to 99');
    if ($user === null)                 throw_http_error(401, 'You are not logged in');
    if (!acl_check($user, 'save_form')) throw_http_error(403, 'You do not have permission');

    send_answer(['op' => 'html', 'sel' => 'main',
                 'content' => render("$PAGES/form_done.inc",
                     ['name' => $name, 'count' => $count, 'note' => $note, 'user' => $user])]);
    break;

/* ------------------------------------------------------------------ *
 *  Busy: one operation, four behaviours.
 *
 *  All four deliver by push, and that is the point here. fw_publish()
 *  is a short POST to nchan on localhost — Apache is not in that path,
 *  so its buffering does not hold it. PHP happily keeps the request and
 *  publishes between steps; neither fw_stream_start() nor a worker is
 *  needed.
 * ------------------------------------------------------------------ */

case 'busy_quick':                       // finishes before anything is drawn
    [$tok, $sig] = busy_channel($user, $session);
    fw_publish(STREAM_PUB_URL, $tok, [fw_busy('#busy_zone', 'Nobody will see this…')], 2.0, $sig);
    usleep(150000);                      // 150 ms < the 300 ms delay
    send_answer(['op' => 'html', 'sel' => '#busy_out',
                 'content' => 'Done in 150 ms — the overlay was not even drawn.']);
    break;

case 'busy_phases':                      // three ordinary calls in a row
    [$tok, $sig] = busy_channel($user, $session);
    foreach (['Preparing…', 'Computing…', 'Finishing…'] as $phase) {
        fw_publish(STREAM_PUB_URL, $tok, [fw_busy('#busy_zone', $phase)], 2.0, $sig);
        usleep(900000);
    }
    fw_publish(STREAM_PUB_URL, $tok, [fw_busy_done('#busy_zone')], 2.0, $sig);
    send_answer(['op' => 'html', 'sel' => '#busy_out',
                 'content' => 'Three phases, one overlay, no state on the client.']);
    break;

case 'busy_bar':                         // a spinner that turns into a bar
    [$tok, $sig] = busy_channel($user, $session);
    /* We do not know yet how much there will be — so no pct, so a spinner. */
    fw_publish(STREAM_PUB_URL, $tok, [fw_busy('#busy_zone', 'Searching…')], 2.0, $sig);
    usleep(1200000);
    /* Now we know. Sending pct is enough to turn the spinner into a bar. */
    for ($i = 0; $i <= 100; $i += 4) {
        fw_publish(STREAM_PUB_URL, $tok, [fw_busy('#busy_zone', "Processing 240 items…", $i)], 2.0, $sig);
        usleep(120000);
    }
    fw_publish(STREAM_PUB_URL, $tok, [fw_busy_done('#busy_zone', 'Processed 240 items')], 2.0, $sig);
    send_answer(['op' => 'html', 'sel' => '#busy_out',
                 'content' => 'The spinner turned into a bar the moment the first pct arrived.']);
    break;

case 'busy_slow':                        // publishes nothing: the client controls the overlay
    if ($user === null) throw_http_error(401, 'You are not logged in');
    usleep(2200000);                     // the long query would be here
    send_answer(['op' => 'html', 'sel' => '#busy_out',
                 'content' => 'Done in 2.2 s. The server knew nothing about the overlay — '
                            . 'the link only has data-busy and the browser did the rest.']);
    break;

case 'busy_clear':                       // redrawing the window removes the overlay
    [$tok, $sig] = busy_channel($user, $session);
    fw_publish(STREAM_PUB_URL, $tok, [fw_busy('#busy_zone', 'Nobody will turn this overlay off…')], 2.0, $sig);
    usleep(1800000);
    /* Nobody sends busy state=off. The overlay disappears because html
       arrived into its window — Fw.apply watches that in the dispatcher. */
    send_answer(['op' => 'html', 'sel' => '#busy_zone', 'content' =>
        '<div style="padding:24px;text-align:center">The window was redrawn.'
      . '<div id="busy_out"><small>The overlay disappeared by itself, without state=off.</small></div></div>']);
    break;

/* ------------------------------------------------------------------ *
 *  Progress: the same thing twice, with two technologies.
 * ------------------------------------------------------------------ */
case 'progress_run':                     // stream: PHP holds the connection for 10 s
    if ($user === null) throw_http_error(401, 'You are not logged in');
    set_time_limit(60);
    fw_stream_start();                   // breaks through Apache's buffer

    send_answer([
        ['op' => 'class', 'sel' => '#run_btn', 'add' => ['disabled']],
        ['op' => 'html',  'sel' => '#pb_note', 'content' => 'running as a stream…'],
    ]);
    flush_answer();

    for ($i = 0; $i <= 100; $i++) {
        /* We change ONLY elements inside the card. Redrawing the whole
           #main would kill the CSS transition and reinitialise the
           template 101 times. */
        send_answer(progress_cmds($i));
        flush_answer();
        if (connection_aborted()) exit;  // the user left -> do not hold the worker
        usleep(100000);
    }
    send_answer(progress_done('#run_btn', 'as a stream'));
    break;

case 'progress_push':                    // push: PHP answers in ~20 ms
    if ($user === null) throw_http_error(401, 'You are not logged in');

    $tok = stream_token($session, 'main');
    $sig = stream_key($session, 'main');
    if ($tok === '') throw_http_error(500, 'Could not issue a channel token');

    /* A test publish verifies the broker runs — until the first byte has
       left, we can still return an honest HTTP status. */
    $ok = fw_publish(STREAM_PUB_URL, $tok, [
        ['op' => 'class', 'sel' => '#run_push', 'add' => ['disabled']],
        ['op' => 'html',  'sel' => '#pb_note', 'content' => 'running in the background, delivered by push…'],
    ], 2.0, $sig);
    if (!$ok) throw_http_error(503,
        'nchan is not running at ' . STREAM_PUB_URL . ' — see nginx-nchan.conf.example');

    stream_spawn(__DIR__ . '/bin/worker_progress.php', ['token' => $tok, 'key' => $sig]);
    send_answer(['op' => 'debug', 'message' => 'worker started, percentages arrive through the "main" channel']);
    break;

/* ------------------------------------------------------------------ */
case 'ping':                             // an example of fine-grained addressing
    if ($user === null) throw_http_error(401, 'You are not logged in');
    send_answer([
        ['op' => 'html',  'sel' => '#ping_out', 'content' => date('H:i:s')],
        ['op' => 'class', 'sel' => '#ping_card', 'add' => ['border-success']],
        ['op' => 'attr',  'sel' => '#ping_btn', 'name' => 'title', 'value' => 'last at ' . date('H:i:s')],
    ]);
    break;

case 'boom':                             // an example of a fatal error
    if ($user === null) throw_http_error(401, 'You are not logged in');
    undefined_function();
    break;
}

finish_answer();
