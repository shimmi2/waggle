<?php
/* =====================================================================
 *  Library BFF — the single entry point
 *
 *  This layer runs the app and speaks Waggle. It does NOT TOUCH the
 *  database or Redis; it takes everything from the backend API. If it
 *  touched data, no different permission could be put between it and
 *  the data — and the whole separation would be mere decoration.
 *
 *  One switch, one screen per case. The security template applies here
 *  too, if thinner: real permissions are guarded by the backend, here
 *  we only decide what gets DRAWN.
 *
 *  Drawing is not authorisation. If someone forged anything and saw a
 *  menu item they have no right to, the backend gives them 403.
 * ===================================================================== */

require __DIR__ . '/config.inc';          // must come first
require __DIR__ . '/fw.inc';              // shipped by fwdeploy.sh, do not edit here
require __DIR__ . '/fw-texts.inc';        // the framework's texts in other languages
require __DIR__ . '/inc/api_client.inc';
require __DIR__ . '/inc/session_cache.inc';
require __DIR__ . '/inc/ui.inc';
require __DIR__ . '/inc/push.inc';

fw_boot();

/* CORS is handled by fw_cors() from FW_CORS in config.inc — derived from
   FRONTEND_URL there, so only the frontend may come here. Custom headers
   would not help: fw_boot() already answers the preflight and it never
   gets here. */

$SESSION  = in_header('X-App-Session');
$function = in_str('function', 64);
if ($function === '') $function = 'index';
if (!is_word($function)) throw_http_error(400, 'Invalid screen name');

/* Dry run (docs/20). An endpoint that cannot do it would ignore the
   parameter and do it for real — so it is refused here. */
const CHECK_ONLY_ENDPOINTS = [];
if (in_check_only() && !in_array($function, CHECK_ONLY_ENDPOINTS, true))
    throw_http_error(501, 'This operation does not support a dry run');

/* Deep links: screens an external link may open (a bookmark, a link
   from a colleague). ONLY screens, never actions — do_return on the list
   would mean the link returns a book in the name of whoever clicks it.
   The client sends them only when LIB_FW_DEEPLINKS is on in config.js.
   A user who is not logged in stays on index, i.e. on the login screen —
   otherwise they would get a bare 401 from a screen they cannot see. */
const DEEP_LINKS = ['books', 'genres', 'rentals', 'statistics', 'users'];
$FRAME = false;     // draw the whole frame, not just #main — see main_only()
if ($function === 'index' && ($r = fw_route(DEEP_LINKS)) && me() !== null) {
    [$function, $p] = $r;
    $_REQUEST += $p;     // the link only fills in; what the client sent wins
    $FRAME = true;
}

/* Progress of a long operation. Without nchan nothing happens and that
   is fine — the browser shows the spinner itself through data-busy,
   just without percent. When the agent calls, nothing goes out;
   fw_publish() takes care of that. */
function progress(string $text, ?int $pct = null): void {
    $k = channel();
    if ($k === '') return;
    if (!fw_publish(NCHAN_PUB, $k, [fw_busy('main', $text, $pct)], 2.0, push_key()))
        error_log('[library-bff] nchan does not respond at ' . NCHAN_PUB . ', progress will not be sent');
}

/* The COMPLETE screen — menu, top bar and content. Used ONLY at login,
   logout and on the start screen, i.e. when the app state changes.

   The menu otherwise never changes (its content follows from
   permissions) and the top bar only when the number it shows changes.
   Sending them with every screen would mean redrawing two thirds of the
   page because of one table — and re-initialising the template in
   AdminLTE too. */
function full_screen(string $body, array $vars = []): array {
    $cmds = [
        ['op' => 'html', 'sel' => 'left_menu', 'content' => frag('menu')],
        ['op' => 'html', 'sel' => 'top_frame', 'content' => frag('top')],
        ['op' => 'html', 'sel' => 'main',      'content' => frag($body, $vars)],
    ];

    /* The push subscription belongs HERE, not only to login.

       The session survives in localStorage, so the user typically does
       not log in — they just open the page. While subscribe was sent only
       from do_login, push worked only for whoever had just typed the
       password; after the first reload the progress of long operations
       silently stopped and the statistics looked as if nothing happened
       after the click.

       full_screen() is the right place: it is drawn on every change of
       the app state, i.e. exactly when the channel could have changed
       too. Fw.subscribe() closes the previous subscription itself, so
       repeating does no harm. A user who is not logged in gets nothing —
       they have no channel. */
    if (me() !== null && NCHAN_SUB !== '' && NCHAN_PUB !== '') {
        /* An empty batch creates the channel. With
           nchan_subscribe_existing_channels_only, subscribing to a
           non-existent channel would get 403, and EventSource never
           retries after a 403. */
        fw_publish(NCHAN_PUB, channel(), [], 0.5);
        $cmds[] = ['op' => 'subscribe', 'name' => 'main', 'url' => NCHAN_SUB,
                   'token' => channel()] + (push_key() !== '' ? ['key' => push_key()] : []);
    }

    /* Chat with the agent. Emptied for a user who is not logged in or has no permission. */
    $cmds[] = ['op' => 'html', 'sel' => 'chat', 'content' => chat_enabled() ? frag('chat') : ''];
    if (me() !== null) $cmds[] = fw_ai_info(['user' => me()['us_name'], 'us_id' => (int)me()['us_id']], 'user');
    return $cmds;
}

/* Does this user have the chat? */
function chat_enabled(): bool { return AGENT_URL !== '' && MCP_BFF_URL !== '' && may('use_agent'); }

/* A list on screen, told to the agent: "screen books, filtered_by: {…},
   total 12, displayed ids: 1,2,3". Empty filters are left out. */
function info_list(string $screen, array $filter, array $rows, string $id, int $total): array {
    unset($filter['limit']);
    $filter = array_filter($filter, fn($v) => $v !== '' && $v !== 0 && $v !== null);
    return fw_ai_info("frontend on screen $screen, filtered_by: " . ($filter ? json_text($filter) : 'none')
                      . ", total $total, displayed ids: " . implode(',', array_column($rows, $id)));
}

/* An empty book. One place for the defaults — otherwise they drift from
   what the form expects. */
function empty_book(): array {
    return ['bo_id' => 0, 'bo_name' => '', 'bo_author' => '', 'bo_genre' => 0,
            'bo_year' => 0, 'bo_count' => 1, 'bo_price' => 0.0, 'bo_description' => ''];
}

/* The reader's name for their id. An empty id = no restriction, so an
   empty name. Called only when there is someone to look up, and only for
   someone who can see the rentals list — the data API verifies the same
   itself. */
function reader_name(int $id): string {
    if ($id < 1 || !may('see_all_rentals')) return '';
    $r = api_call('readers_list', ['us_id' => $id]);
    return (string)($r['readers'][0]['us_name'] ?? '');
}

/* State of the users filter. Only the search and the page — the screen
   needs no more, and inventing ahead is worse than adding later. */
function users_filter(): array {
    return ['q' => in_str('q', 64), 'limit' => 50, 'offset' => in_int('offset')];
}

/* State of the rentals filter.
 *
 *  $default applies ONLY when arriving at the screen. When the form is
 *  submitted, a missing 'open' means the person unticked it — and the
 *  default would keep putting it back, so it could be unticked for one
 *  click only.
 *
 *  It is read once and used twice: for the query and for drawing the
 *  filter. If each of them read the request itself, they would drift one
 *  day and the user would see a ticked box above an unfiltered table. */
function rentals_filter(bool $default = false): array {
    $ids  = in_ids('ids');
    $open = in_str('open', 1);
    if ($default && !$ids && !isset($_REQUEST['open'])) $open = '1';
    $f = ['user'    => in_int('user'),   'book'    => in_int('book'),
          'open'    => $open,            'overdue' => in_str('overdue', 1),
          'limit'   => 50,               'offset'  => in_int('offset')];
    if ($ids && !$f['user'] && !$f['book'] && $f['open'] !== '1' && $f['overdue'] !== '1')
        $f['ids'] = implode(',', $ids);
    return $f;
}

/* State of the catalogue filter as it came with the request. It travels
   through the form there and back, so the same list is redrawn after
   saving.

   'ids' is a selection the agent showed (docs/20). It is here ONLY while
   it applies: whoever starts searching searches the whole catalogue, and
   that cancels the selection. Sorting, paging and editing a book leave
   it alone. The same for rentals above. */
function catalog_filter(): array {
    $f = ['q'         => in_str('q', 64),
          'genre'     => in_int('genre'),
          'available' => in_str('available', 1),
          'order'     => in_str('order', 32),
          'offset'    => in_int('offset')];
    $ids = in_ids('ids');
    if ($ids && $f['q'] === '' && !$f['genre'] && $f['available'] !== '1')
        $f['ids'] = implode(',', $ids);
    return $f;
}

/* A selection came but does not apply: empty, invalid, or combined with
   a filter. Only arriving at the screen asks, where the agent sends ids —
   and the agent must learn about the error, otherwise it would show the
   user something other than it meant. */
function pick_invalid(array $filter): bool { return in_has('ids') && !isset($filter['ids']); }

/* An ORDINARY screen — content only. This is the one used all the time. */
function main_only(string $body, array $vars = [], ?string $menu = null): array {
    /* A screen opened after a reload or by an external link (fw_route)
       comes instead of index, i.e. onto an empty page: it must also draw
       the menu and the bar and subscribe to push — full_screen() does all
       of that. */
    global $FRAME;
    $main = $FRAME ? full_screen($body, $vars)
                   : [['op' => 'html', 'sel' => 'main', 'content' => frag($body, $vars)]];
    return array_merge($main, menu_active($menu ?? $body));
}

/* Moving the highlight in the menu.
 *
 *  The menu is redrawn only at login and logout — its CONTENT follows
 *  from permissions and those do not change in the middle of work. The
 *  highlight, however, is not content; it changes with every navigation.
 *  While it was sent only with the whole menu, the marker stayed on a
 *  screen the user had long left.
 *
 *  Two class operations are cheaper than redrawing the menu, and above
 *  all they do not throw away listeners or the computed scrollbar height.
 *
 *  The screen name is taken from the fragment name, because it is the
 *  same for all five menu items. Should they ever differ, main_only() has
 *  a third parameter — rather than guessing it from the fragment. */
function menu_active(string $fn): array {
    return [
        ['op' => 'class', 'sel' => '#left_menu .menu-item', 'remove' => ['active']],
        ['op' => 'class', 'sel' => '#left_menu [data-menu="' . $fn . '"]', 'add' => ['active']],
    ];
}

switch ($function) {

/* ---- login ------------------------------------------------------ */
case 'index':
    send_answer(me() === null ? full_screen('login') : full_screen('intro'));
    send_answer(['op' => 'history', 'url' => '#?function=index']);
    break;

case 'do_login':
    $login = in_str('login', 64);
    $pass  = in_str('password', 256);
    /* The client IP goes along: the API needs it for the throttle,
       otherwise it would count attempts by the BFF's address — one key
       for everybody. If a proxy stands in front of the BFF, REMOTE_ADDR
       is the proxy's address, and what the proxy reliably forwards
       belongs here. */
    [$code, $data] = api_raw('do_login', ['login' => $login, 'password' => $pass,
                                         'client_ip' => (string)($_SERVER['REMOTE_ADDR'] ?? '')]);
    if ($code !== 200) {
        /* The backend's message is passed on as it is — it knows whether
           it is a wrong password (401) or too many attempts (429). */
        send_answer(['op' => 'html', 'sel' => 'main',
                     'content' => frag('login', ['err' => $data['error'] ?? 'Login failed',
                                                 'login' => $login])]);
        break;
    }
    $SESSION = (string)$data['session'];
    cache_put($SESSION, $data['me']);
    send_answer([['op' => 'session', 'value' => $SESSION]]);   // must be FIRST
    send_answer(full_screen('intro'));                           // the push subscription is in it
    break;

case 'do_logout':
    if ($SESSION !== '') { api_raw('do_logout', [], $SESSION); cache_forget($SESSION); }
    $SESSION = '';
    send_answer([['op' => 'session', 'value' => null], ['op' => 'unsubscribe']]);
    send_answer(full_screen('login'));
    break;

/* ---- books ------------------------------------------------------ */
/**
 * @waggle books
 * Shows the user the book catalogue.
 * Show what you found through data_books_list using ids. Use the filters
 * only when the user should see everything that matches them.
 *
 * @param ids    $ids       Only these books (bo_id) in the given order. Cannot be combined with q, genre or available.
 * @param string $q         Searches in title and author.
 * @param int    $genre     Genre id. min=0
 * @param bool   $available Only books that are available right now.
 * @param string $order     Sorting, year and price from the highest value. enum=name,author,year,price,popular
 * @param int    $offset    How many books to skip, a page holds 50. min=0
 * @acl  logged_in
 * @mcp  read
 */
case 'books':
    /* main is split into the filter and the results. The filter then
       stays in place, focus included, and only the table below is
       redrawn. */
    $args = catalog_filter();
    if (pick_invalid($args)) {
        send_answer(['op' => 'error', 'code' => 400,
                     'message' => 'The list of books is empty, invalid, or combined with a filter']);
        break;
    }
    $g = api_call('genres_list');
    send_answer(main_only('books', ['genres' => $g['genres'], 'args' => $args]));
    send_answer(['op' => 'history', 'url' => '#?function=books']);
    /* fall through to the results */
case 'books_results':
    $args = $args ?? catalog_filter();
    $r = api_call('books_list', $args + ['limit' => 50]);
    send_answer(['op' => 'html', 'sel' => '#books_results',
                 'content' => frag('books_results', $r + ['args' => $args])]);
    send_answer(info_list('books', $args, $r['books'], 'bo_id', (int)$r['total']));
    break;

/**
 * @waggle book_detail
 * Shows the user one book in a window over the screen.
 *
 * @param int $bo_id Book id. required min=1
 * @mcp_hidden $q $genre $available $order $offset $ids
 * @acl  logged_in
 * @mcp  read
 */
case 'book_detail':
    $r = api_call('book_detail', ['bo_id' => in_int('bo_id')]);
    send_answer(['op' => 'html', 'sel' => 'overlay',
                 'content' => frag('book_detail', $r + ['filter' => catalog_filter()])]);
    send_answer(fw_ai_info('dialog book_detail is open, bo_id ' . in_int('bo_id'), 'overlay'));
    break;

/* ---------------------------------------------------------------------
 *  Writing a book — editing and adding. This is the pattern for every
 *  further writing screen in this app, so it deserves a description.
 *
 *  1. One fragment, two entry states. book_form with bo_id loads the
 *     values from the backend, without bo_id it takes the empty
 *     defaults. Two fragments would drift apart.
 *
 *  2. The intent is sent explicitly as op. If the server derived it from
 *     the presence of bo_id, a lost id would silently create a duplicate.
 *
 *  3. An error is drawn BACK into the form, not as a notification. That
 *     is why saving goes through api_raw() and not api_call() — the
 *     latter would send an error on the first 400 and stop, so the user
 *     would lose everything they typed. case do_login behaves the same;
 *     it is not an exception, it is the rule for forms.
 *
 *  4. 403 is not drawn into the form. That is not a filling error, it is
 *     "you have no right to this", and a redrawn form would lie that it
 *     can work.
 * ------------------------------------------------------------------- */

case 'book_form':
    /* 1. inputs */
    $id = in_int('bo_id');

    /* 2. semantics — nothing to verify, the id is either positive (edit)
       or zero (new book), and both are valid. */

    /* 3. session. REFRESHED, not from the cache: if the dialog opened
       over a session that expired an hour ago, the person would fill in
       a whole book and get thrown out only when saving. One extra call
       is cheap compared with lost work — and only here, reading screens
       trust the cache. */
    if (me(true) === null) {
        cache_forget($SESSION);
        send_answer([['op' => 'session', 'value' => null],
                     ['op' => 'error', 'code' => 401,
                      'message' => 'Session expired, please log in again']]);
        break;
    }

    /* 4. permission. Drawing is not authorisation — this only decides
       whether to offer the form. The real "you may" falls at book_save,
       and it falls even when someone bypasses this condition. */
    if (!may('manage_books')) {
        send_answer(['op' => 'error', 'code' => 403, 'message' => 'Only the librarian manages the catalogue']);
        break;
    }

    /* 5. work, 6. response */
    $g = api_call('genres_list');
    /* An empty dialog is not a special case, just different content. */
    $b  = $id > 0 ? api_call('book_detail', ['bo_id' => $id])['book'] : empty_book();
    send_answer(['op' => 'html', 'sel' => 'overlay',
                 'content' => frag('book_form', [
                     'book'   => $b,
                     'genres' => $g['genres'],
                     'op'     => $id > 0 ? 'update' : 'insert',
                     'err'    => null,
                     'filter' => catalog_filter(),
                 ])]);
    break;

case 'do_book_save':
    /* 1. inputs
       The values are taken from the request ONCE and used both for the
       call and for possibly redrawing the form. Two reads of the same
       field drift apart exactly when someone edits one of them. */
    $op = in_str('op', 16);
    $b  = ['bo_id'          => in_int('bo_id'),
           'bo_name'        => in_str('bo_name', 255),
           'bo_author'      => in_str('bo_author', 128),
           'bo_genre'       => in_int('bo_genre'),
           'bo_year'        => in_int('bo_year'),
           'bo_count'       => in_int('bo_count'),
           'bo_price'       => in_float('bo_price'),
           'bo_description' => in_str('bo_description', 4000)];
    $filter = catalog_filter();

    /* 2. semantics
       A mismatch between op and bo_id is not a filling error but a broken
       form — this layer's own bug. Drawing it into the dialog would be a
       trap: the user would not fix it, because they do not even see the
       wrong field, and would stay in a form that never saves. Hence an
       error op and not a redraw.

       The backend has the same check. It is not duplication: here the
       BFF guards the contract with its own form, there the backend
       guards the contract with any client. The latter must hold even for
       a client that has never seen this file. */
    if (($op !== 'insert' && $op !== 'update')
        || ($op === 'update' && $b['bo_id'] < 1)
        || ($op === 'insert' && $b['bo_id'] !== 0)) {
        send_answer(['op' => 'error', 'code' => 400,
                     'message' => 'The form sent a nonsensical request. Try opening the dialog again.']);
        break;
    }

    /* 3. session. The cache IS ENOUGH here: the form opened over a
       refreshed block and only a moment passed while the person clicked
       Save. If the session died in the meantime, api_raw below returns
       401 and that is handled there. This condition is therefore only a
       shortcut, so we do not go to the backend with a token we already
       know is dead. */
    if (me() === null) {
        cache_forget($SESSION);
        send_answer([['op' => 'session', 'value' => null],
                     ['op' => 'error', 'code' => 401,
                      'message' => 'Session expired, please log in again']]);
        break;
    }

    /* 4. permission. A shortcut, not authorisation: it saves a round trip
       to the backend and keeps this case readable in the same order as
       book_form. What is allowed is decided by acl_require() in
       api_books.inc, and it decides it even for a client that has never
       seen this file. */
    if (!may('manage_books')) {
        send_answer(['op' => 'error', 'code' => 403, 'message' => 'Only the librarian manages the catalogue']);
        break;
    }

    /* 5. work */
    [$code, $data] = api_raw('book_save', $b + ['op' => $op], $SESSION);

    if ($code !== 200) {
        if ($code === 401) {
            /* An expired session. The same as api_call: drop it and send
               to the login. If only an error went out, the client would
               keep carrying a dead token and every further click would
               end like this. */
            cache_forget($SESSION);
            send_answer([['op' => 'session', 'value' => null],
                         ['op' => 'error', 'code' => 401,
                          'message' => $data['error'] ?? 'You were logged out']]);
            break;
        }
        if ($code === 403) {
            /* The form does not belong here. Drawing it again would claim
               it will work after a fix — it will not, the permission is
               missing. */
            send_answer(['op' => 'error', 'code' => 403,
                         'message' => $data['error'] ?? 'You have no right to do this']);
            break;
        }
        /* The filling is wrong. The form is redrawn with the message and
           with everything the user typed. */
        $g = api_call('genres_list');
        send_answer(['op' => 'html', 'sel' => 'overlay',
                     'content' => frag('book_form', [
                         'book'   => $b,
                         'genres' => $g['genres'],
                         'op'     => $op,
                         'err'    => $data['error'] ?? 'Saving failed',
                         'filter' => $filter,
                     ])]);
        break;
    }

    /* 6. response
       Done: close the dialog, say so and redraw the same list. Empty
       content in overlay is closing — it closes the same way as
       data-fw-clear on the client. */
    send_answer([
        ['op' => 'html',   'sel' => 'overlay', 'content' => ''],
        ['op' => 'notify', 'kind' => 'success',
         'message' => $op === 'insert' ? 'The book was created.' : 'Changes were saved.'],
    ]);
    $r = api_call('books_list', $filter + ['limit' => 50]);
    send_answer(['op' => 'html', 'sel' => '#books_results',
                 'content' => frag('books_results', $r + ['args' => $filter])]);
    break;

/* ---- genres ----------------------------------------------------- */
case 'genres':
    $r = api_call('genres_list');
    send_answer(main_only('genres', $r));
    send_answer(fw_ai_info('frontend on screen genres, displayed ids: ' . implode(',', array_column($r['genres'], 'ge_id'))));
    send_answer(['op' => 'history', 'url' => '#?function=genres']);
    break;

/* ---- rentals ---------------------------------------------------- */
/**
 * @waggle rentals
 * Shows the user rentals, newest first. Whoever lacks the
 * see_all_rentals permission sees only their own.
 * Show what you found through data_rentals_list using ids.
 *
 * @param ids    $ids     Only these rentals (re_id) in the given order. Cannot be combined with user, open=1 or overdue.
 * @param int    $user    Only rentals of the reader with this id. min=1
 * @param string $open    1 = only those not returned (default unless ids), 0 = returned too. enum=0,1
 * @param bool   $overdue Only those not returned past the due date.
 * @param int    $offset  How many rentals to skip, a page holds 50. min=0
 * @mcp_hidden $book
 * @acl  logged_in
 * @mcp  read
 */
case 'rentals':
    /* The default filter is set here, when arriving at the screen, and
       goes straight into the fragment and the query. */
    $vf = rentals_filter(true);
    if (pick_invalid($vf)) {
        send_answer(['op' => 'error', 'code' => 400,
                     'message' => 'The list of rentals is empty, invalid, or combined with a filter']);
        break;
    }
    /* The name is FILLED IN from the id, it does not travel in the link.
       The client could forge it, and the filter would then show one name
       and filter by another id. */
    send_answer(main_only('rentals', ['args' => $vf, 'reader' => reader_name($vf['user'])]));
    send_answer(['op' => 'history', 'url' => '#?function=rentals&open=' . rawurlencode($vf['open'])]);
    /* fall through to the results, with the same filter */
case 'rentals_results':
    $args = $vf ?? rentals_filter(false);
    $r = api_call('rentals_list', $args);
    send_answer(['op' => 'html', 'sel' => '#rentals_results',
                 'content' => frag('rentals_results', $r + ['args' => $args])]);
    send_answer(info_list('rentals', $args, $r['rentals'], 're_id', (int)$r['total']));
    break;

/* ---------------------------------------------------------------------
 *  Picking a reader for the rentals filter.
 *
 *  It reads, it does not write — so the session from the cache is
 *  enough. The forced verification (me(true)) is for writing dialogs,
 *  where the person would lose what they filled in; here nothing is lost.
 * ------------------------------------------------------------------- */
case 'reader_pick':
    /* 1. inputs */
    $pf = rentals_filter();
    /* 2. semantics — nothing */
    /* 4. permission: drawing a picker that leads nowhere is a lie */
    if (!may('see_all_rentals')) {
        send_answer(['op' => 'error', 'code' => 403, 'message' => 'Only staff see other people\'s rentals']);
        break;
    }
    /* 5. + 6. */
    send_answer(['op' => 'html', 'sel' => 'overlay',
                 'content' => frag('reader_pick', ['args' => $pf, 'q' => in_str('q', 64)])]);
    /* fall through to the results, so the overlay does not pop up empty */
case 'reader_pick_results':
    $pf = $pf ?? rentals_filter();
    if (!may('see_all_rentals')) {
        send_answer(['op' => 'error', 'code' => 403, 'message' => 'Only staff see other people\'s rentals']);
        break;
    }
    $q = in_str('q', 64);
    /* Paging in the overlay takes 'offset' under the same name as the
       rentals list below it. That does not matter: the fragment passes on
       only open and overdue, and reader_choose resets paging to the start
       anyway, because the filter changes. */
    $r = api_call('readers_list', ['q' => $q, 'limit' => 20, 'offset' => in_int('offset')]);
    send_answer(['op' => 'html', 'sel' => '#reader_pick_results',
                 'content' => frag('reader_pick_results', $r + ['args' => $pf, 'q' => $q])]);
    break;

case 'reader_choose':
    /* 1. inputs */
    $id = in_int('us_id');
    /* 4. permission */
    if (!may('see_all_rentals')) {
        send_answer(['op' => 'error', 'code' => 403, 'message' => 'Only staff see other people\'s rentals']);
        break;
    }
    /* 5. work: the name comes from the API, not from the link */
    $reader = reader_name($id);
    if ($id > 0 && $reader === '') {
        send_answer(['op' => 'error', 'code' => 404, 'message' => 'No such reader']);
        break;
    }
    /* 6. response: fill in the field, close the overlay, show the change.
       The filter changes, so paging goes back to the start. */
    $args = rentals_filter();
    $args['user']   = $id;
    $args['offset'] = 0;
    send_answer([
        ['op' => 'value', 'sel' => '#f_user',      'value' => $id > 0 ? (string)$id : ''],
        ['op' => 'value', 'sel' => '#f_user_name', 'value' => $reader],
        ['op' => 'html',  'sel' => 'overlay',      'content' => ''],
    ]);
    $r = api_call('rentals_list', $args);
    send_answer(['op' => 'html', 'sel' => '#rentals_results',
                 'content' => frag('rentals_results', $r + ['args' => $args])]);
    send_answer(info_list('rentals', $args, $r['rentals'], 're_id', (int)$r['total']));
    break;

case 'do_return':
    api_call('rental_return', ['rental' => in_int('rental')]);
    send_answer(['op' => 'notify', 'kind' => 'success', 'message' => 'Book returned.']);
    /* The agent's selection stays after the return; otherwise the ones not returned are shown. */
    $ids  = in_ids('ids');
    $args = $ids ? ['ids' => implode(',', $ids)] : ['open' => '1'];
    $r = api_call('rentals_list', $args + ['limit' => 50]);
    send_answer([['op' => 'html', 'sel' => '#rentals_results',
                  'content' => frag('rentals_results', $r + ['args' => $args])],
                 ['op' => 'html', 'sel' => 'top_frame', 'content' => frag('top')]]);
    send_answer(info_list('rentals', $args, $r['rentals'], 're_id', (int)$r['total']));
    break;

/* ---- statistics ------------------------------------------------- */
/**
 * @waggle statistics
 * Shows the user the statistics screen with charts. Takes a few seconds.
 * Take the numbers for yourself from data_statistics.
 *
 * @acl  see_statistics
 * @mcp  read
 */
case 'statistics':
    /* Five parts, five calls, and between them we report where we are.
       The percent is real: the fifth part is done when it is done. */
    $parts = ['monthly' => 'Counting rentals by month…',
              'genres' => 'Adding up by genre…',
              'top_books' => 'Finding the most rented…',
              'top_readers' => 'Finding the most active readers…',
              'duration' => 'Computing holding times…'];
    $data = []; $i = 0; $n = count($parts);
    foreach ($parts as $part => $msg) {
        progress($msg, (int)round($i / $n * 100));
        $data[$part] = api_call('statistics', ['part' => $part])['rows'];
        $i++;
    }
    send_answer(main_only('statistics', $data));
    send_answer(fw_ai_info('frontend on screen statistics'));
    send_answer(['op' => 'history', 'url' => '#?function=statistics']);
    break;

/* ---- users ------------------------------------------------------ */
case 'users':
    /* The filter and the results are two panes, just like the catalogue:
       when searching only the table is redrawn and the field keeps the
       focus. The permission list is fetched separately — it is a legend
       to the screen, not part of the result, and fetching it with every
       search would be wasted. */
    $uf = users_filter();
    $a  = api_call('acls_list');
    send_answer(main_only('users', $a + ['args' => $uf]));
    send_answer(['op' => 'history', 'url' => '#?function=users'
                 . ($uf['q'] !== '' ? '&' . http_build_query(['q' => $uf['q']]) : '')]);
    /* fall through to the results, so the screen does not pop up empty */
case 'users_results':
    $uf = $uf ?? users_filter();
    $r  = api_call('users_list', $uf);
    send_answer(['op' => 'html', 'sel' => '#users_results',
                 'content' => frag('users_results', $r + ['args' => $uf])]);
    send_answer(fw_ai_info('frontend on screen users'));
    break;

/* ---- chat (docs/18) --------------------------------------------- */
case 'waggle_chat_send':
case 'waggle_chat_read':
case 'waggle_chat_stop':
    /* 3. session — for real, not from the cache: the agent does not verify the conversation itself */
    if (me(true) === null) {
        cache_forget($SESSION);
        send_answer([['op' => 'session', 'value' => null],
                     ['op' => 'error', 'code' => 401, 'message' => 'Session expired, please log in again']]);
        break;
    }
    /* 4. permission */
    if (!chat_enabled()) throw_http_error(403, 'You do not have permission to chat with the agent');
    require __DIR__ . '/fw-chat.inc';
    require __DIR__ . '/../mcp/fw-mcp.inc';
    require __DIR__ . '/../mcp/setup.inc';
    chat_bff([
        'url'     => AGENT_URL,
        'key'     => AGENT_KEY,
        'session' => $SESSION,
        'caller'  => in_str('waggle_caller', 64),
        'sel'     => '#chat_log',
        'frag'    => fn(string $kind, array $v): string => frag('chat_message', ['kind' => $kind] + $v),
        'mcp'     => mcp_setup(),
    ], $function);
    break;

/* ---- agent (docs/16) -------------------------------------------- */
case 'waggle_agent_batch_ok':
case 'waggle_agent_batch_deny':
case 'waggle_agent_session':
case 'waggle_agent_attach':
case 'agent_mock':
    if (MCP_BFF_URL === '') throw_http_error(404, 'This app has no such screen');
    require __DIR__ . '/../mcp/fw-mcp.inc';
    require __DIR__ . '/../mcp/setup.inc';
    if ($function !== 'agent_mock') { mcp_bff(mcp_setup(), $function); break; }
    if (!AGENT_MOCK) throw_http_error(404, 'This app has no such screen');
    require __DIR__ . '/inc/agent_mock.inc';
    agent_mock();
    break;

default:
    send_answer(['op' => 'error', 'code' => 404,
                 'message' => 'This app has no such screen']);
}

finish_answer();
