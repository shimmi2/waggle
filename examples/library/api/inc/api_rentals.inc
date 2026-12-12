<?php
/* =====================================================================
 *  api_rentals.inc — rentals and statistics
 * ===================================================================== */

/* ---------------------------------------------------------------------
 *  List of rentals
 *
 *  THE KEY SPOT OF THE WHOLE EXAMPLE: whoever lacks see_all_rentals
 *  sees only their own — and the SERVER enforces it, not the client. If
 *  the filter on one's own id were sent from the browser, changing it in
 *  the browser would be enough. That is why the requested filter is
 *  overwritten here, not checked.
 * ------------------------------------------------------------------- */
/**
 * @waggle rentals_list
 * Lists rentals from the newest, both running and returned.
 * Whoever lacks the see_all_rentals permission gets only their own. For
 * counts and rankings use statistics or books_list with order=popular.
 *
 * @param int  $user    Only rentals of the reader with this id (us_id from readers_list). min=1
 * @param int  $book    Only rentals of this book (bo_id). min=1
 * @param bool $open    Only those not returned.
 * @param bool $overdue Only those not returned past the due date.
 * @param ids  $ids     Only these rentals (re_id) in the given order.
 * @param int  $limit   How many rentals to return. min=1 max=500 default=100
 * @param int  $offset  How many rentals to skip. min=0 default=0
 * @return rentals: re_id, re_user, us_name, re_book, bo_name, bo_author, re_date (rented), re_allowed_return_date (due), returned_at (empty = not returned), is_overdue, re_price, re_note; total: how many rentals match the filter; scope: all or own (only one's own); mine: summary for the logged-in user regardless of the filter
 * @acl  logged_in
 * @mcp  read
 */
function ep_rentals_list(): void {
    /* 1. inputs */
    $user     = in_int('user');
    $book     = in_int('book');
    $only_out = in_str('open', 1) === '1';
    $overdue  = in_str('overdue', 1) === '1';
    $ids      = in_ids('ids');
    $limit    = max(1, min(500, in_int('limit') ?: ($ids ? 500 : 100)));
    $offset   = max(0, in_int('offset'));

    /* 2. semantics */
    if ($ids === []) api_error(400, 'The list of rentals (ids) is empty or invalid');

    /* 3. session */
    $me = session_require();

    /* 4. permission — not by refusing, but by narrowing. A reader may see
          the list, just not other people's; so we narrow it to their own. */
    if (!acl_has($me, 'see_all_rentals')) $user = (int)$me['us_id'];

    /* 5. work */
    $w = ["r.re_operation = 'rent'"]; $p = [];
    if ($user > 0) { $w[] = 'r.re_user = ?';  $p[] = $user; }
    if ($book > 0) { $w[] = 'r.re_book = ?';  $p[] = $book; }
    if ($only_out || $overdue) $w[] = 'r.re_returned = 0';
    if ($overdue)              $w[] = 'r.re_allowed_return_date < CURDATE()';
    if ($ids) {
        $w[] = 'r.re_id IN (' . implode(',', array_fill(0, count($ids), '?')) . ')';
        $p = array_merge($p, $ids);
    }
    $where = 'WHERE ' . implode(' AND ', $w);
    /* in_ids() returns only integers, nothing else reaches SQL. */
    $order = $ids ? 'FIELD(r.re_id, ' . implode(',', $ids) . ')' : 'r.re_date DESC';

    $rows = q_all("SELECT r.re_id, r.re_user, r.re_book, r.re_date, r.re_price,
                          r.re_allowed_return_date, r.re_note,
                          u.us_name, b.bo_name, b.bo_author,
                          z.re_date AS returned_at,
                          (r.re_returned = 0 AND r.re_allowed_return_date < CURDATE()) AS is_overdue
                   FROM rentals r
                   LEFT JOIN rentals z ON z.re_rent_id = r.re_id AND r.re_returned = 1
                   LEFT JOIN users u   ON u.us_id = r.re_user
                   LEFT JOIN books b   ON b.bo_id = r.re_book
                   $where
                   ORDER BY $order LIMIT $limit OFFSET $offset", $p);

    $total = (int)q_val("SELECT COUNT(*) FROM rentals r $where", $p);

    /* For the top bar: what I have out and when my nearest return is due.
       It is about the user asking, not about the filter. */
    /* next_due is the nearest FUTURE date. If it were the minimum over
       everything, a date long past due would show — and "next return:
       19 Feb 2017" makes no sense to the user. Overdue ones are reported
       separately as overdue_count. */
    $mine = q_one("SELECT COUNT(*) AS open_count,
                          MIN(CASE WHEN r.re_allowed_return_date >= CURDATE()
                                   THEN r.re_allowed_return_date END) AS next_due,
                          SUM(r.re_allowed_return_date < CURDATE()) AS overdue_count
                   FROM rentals r
                   WHERE r.re_operation='rent' AND r.re_returned = 0 AND r.re_user = ?",
                  [(int)$me['us_id']]);

    api_out(['rentals' => $rows, 'total' => $total, 'mine' => $mine,
             'limit' => $limit, 'offset' => $offset,
             'scope' => acl_has($me, 'see_all_rentals') ? 'all' : 'own']);
}

/* ---------------------------------------------------------------------
 *  Renting
 * ------------------------------------------------------------------- */
/**
 * @waggle rental_rent
 * Rents a book to a reader.
 *
 * @param int    $book  Book id (bo_id). required min=1
 * @param int    $user  Reader id (us_id from readers_list). required min=1
 * @param int    $days  For how many days. min=1 max=365 default=30
 * @param float  $price Rental price in CZK. min=0 default=0
 * @param string $note  Note.
 * @return ok, re_id (id of the new rental)
 * @acl  rent_books
 * @mcp  write
 * @mcp_checkable
 */
function ep_rental_rent(): void {
    /* 1. inputs */
    $book  = in_int('book');
    $user  = in_int('user');
    $days  = in_int('days') ?: 30;
    $price = in_float('price');
    $note  = in_str('note', 255);

    /* 2. semantics */
    if ($book < 1)                 api_error(400, 'The book is missing');
    if ($user < 1)                 api_error(400, 'The reader is missing');
    if ($days < 1 || $days > 365)  api_error(400, 'The rental period must be 1 to 365 days');
    if ($price < 0)                api_error(400, 'The price cannot be negative');

    /* 3. session, 4. permission */
    $me = session_require();
    acl_require($me, 'rent_books');

    /* 5. work */
    if (!q_val("SELECT us_id FROM users WHERE us_id=?", [$user]))   api_error(404, 'No such reader');
    $b = q_one("SELECT bo_id, bo_count, bo_name FROM books WHERE bo_id=?", [$book]);
    if (!$b) api_error(404, 'We do not have such a book');

    /* Availability is checked in a transaction and the book row is
       locked. Without that two clerks at two desks would rent out the
       last copy at the same time — and that race never shows in tests. */
    db()->beginTransaction();
    try {
        q("SELECT bo_id FROM books WHERE bo_id=? FOR UPDATE", [$book]);
        $out = (int)q_val("SELECT COUNT(*) FROM rentals
                           WHERE re_book=? AND re_returned=0 AND re_operation='rent'", [$book]);
        if ($out >= (int)$b['bo_count']) {
            db()->rollBack();
            api_error(400, 'All copies of this book are rented out');
        }
        check_only_ok();
        q("INSERT INTO rentals (re_user, re_book, re_operation, re_date, re_price, re_allowed_return_date, re_note)
           VALUES (?,?,'rent',NOW(),?,DATE_ADD(CURDATE(), INTERVAL ? DAY),?)",
          [$user, $book, $price, $days, $note]);
        $id = (int)db()->lastInsertId();
        db()->commit();
    } catch (Throwable $e) {
        if (db()->inTransaction()) db()->rollBack();
        api_error(500, 'The rental could not be recorded', $e->getMessage());
    }

    api_out(['ok' => true, 're_id' => $id]);
}

/* ---------------------------------------------------------------------
 *  Returning
 * ------------------------------------------------------------------- */
/**
 * @waggle rental_return
 * Records the return of a book. A return cannot be undone.
 *
 * @param int    $rental Rental id (re_id from rentals_list). required min=1
 * @param string $note   Note.
 * @return ok, re_id (id of the return record)
 * @acl  rent_books
 * @mcp  destructive
 * @mcp_checkable
 */
function ep_rental_return(): void {
    $rent = in_int('rental');
    $note = in_str('note', 255);
    if ($rent < 1) api_error(400, 'The rental is missing');

    $me = session_require();
    acl_require($me, 'rent_books');

    $r = q_one("SELECT re_id, re_user, re_book, re_returned FROM rentals WHERE re_id=? AND re_operation='rent'", [$rent]);
    if (!$r) api_error(404, 'No such rental');
    if ((int)$r['re_returned'] === 1) api_error(400, 'This rental has already been returned');
    check_only_ok();

    /* Writing the return and setting the flag belong in ONE transaction.
       If they were split, PHP could die in between and the book would
       stay "rented" forever even though the return row exists. The flag
       is also set conditionally (re_returned=0), so a double return does
       not pass even in a race between two desks. */
    db()->beginTransaction();
    try {
        $n = q("UPDATE rentals SET re_returned=1
                WHERE re_id=? AND re_operation='rent' AND re_returned=0", [$rent])->rowCount();
        if ($n !== 1) { db()->rollBack(); api_error(400, 'This rental has already been returned'); }

        q("INSERT INTO rentals (re_user, re_book, re_operation, re_date, re_price, re_note, re_rent_id)
           VALUES (?,?,'return',NOW(),0,?,?)",
          [(int)$r['re_user'], (int)$r['re_book'], $note, $rent]);
        $id = (int)db()->lastInsertId();
        db()->commit();
    } catch (Throwable $e) {
        if (db()->inTransaction()) db()->rollBack();
        api_error(500, 'The return could not be recorded', $e->getMessage());
    }

    api_out(['ok' => true, 're_id' => $id]);
}

/* ---------------------------------------------------------------------
 *  Statistics — IN PARTS
 *
 *  Each part is a separate call. It looks like extra work, but it is
 *  the reason progress can be shown: the BFF reports percent between
 *  the calls, so the backend need not know anything about the browser
 *  or the push channel. If the loop were here, the backend would have to
 *  publish to nchan — and that would tie the data layer to the client.
 *
 *  The parts can also be cached separately, and extending means adding
 *  another case.
 * ------------------------------------------------------------------- */
/**
 * @waggle statistics
 * Summary numbers about rentals. One call returns one part.
 *
 * @param string $part monthly = by month (y year, m month, n count, v revenue), genres = by genre, top_books = 20 most rented books of all time, top_readers = 20 most active readers, duration = holding time in days by year. required enum=monthly,genres,top_books,top_readers,duration
 * @return rows: n is the number of rentals, v the sum of prices; other columns depend on the part
 * @acl  see_statistics
 * @mcp  read
 */
function ep_statistics(): void {
    $part = in_str('part', 32);

    $me = session_require();
    acl_require($me, 'see_statistics');

    switch ($part) {

    case 'monthly':
        api_out(['part' => $part, 'rows' => q_all(
            "SELECT YEAR(re_date) y, MONTH(re_date) m, COUNT(*) n, SUM(re_price) v
             FROM rentals WHERE re_operation='rent'
             GROUP BY y, m ORDER BY y DESC, m DESC LIMIT 60")]);

    case 'genres':
        api_out(['part' => $part, 'rows' => q_all(
            "SELECT g.ge_id, g.ge_name, COUNT(*) n, SUM(r.re_price) v
             FROM rentals r JOIN books b ON r.re_book=b.bo_id
                            JOIN genres g ON b.bo_genre=g.ge_id
             WHERE r.re_operation='rent' GROUP BY g.ge_id ORDER BY n DESC")]);

    case 'top_books':
        api_out(['part' => $part, 'rows' => q_all(
            "SELECT b.bo_id, b.bo_name, b.bo_author, COUNT(*) n
             FROM rentals r JOIN books b ON r.re_book=b.bo_id
             WHERE r.re_operation='rent' GROUP BY b.bo_id ORDER BY n DESC LIMIT 20")]);

    case 'top_readers':
        api_out(['part' => $part, 'rows' => q_all(
            "SELECT u.us_id, u.us_name, COUNT(*) n, SUM(r.re_price) v
             FROM rentals r JOIN users u ON r.re_user=u.us_id
             WHERE r.re_operation='rent' GROUP BY u.us_id ORDER BY n DESC LIMIT 20")]);

    case 'duration':
        /* Holding time. Paired through re_rent_id, i.e. a join on the
           primary key. Without that column it could only be matched by
           (book, user) and the order of dates — and such a query over a
           quarter of a million rows searches a billion combinations and
           never finishes. */
        api_out(['part' => $part, 'rows' => q_all(
            "SELECT YEAR(r.re_date) y, COUNT(*) n,
                    ROUND(AVG(DATEDIFF(z.re_date, r.re_date)),1) days_avg,
                    MAX(DATEDIFF(z.re_date, r.re_date)) days_max
             FROM rentals z JOIN rentals r ON r.re_id = z.re_rent_id
             WHERE z.re_operation='return' GROUP BY y ORDER BY y DESC LIMIT 20")]);

    default:
        api_error(400, 'Unknown statistics part');
    }
}
