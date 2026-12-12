<?php
/* =====================================================================
 *  api_books.inc — books and genres
 * ===================================================================== */

/* How many copies are available right now.
 *
 *  Deliberately not kept in a column: two numbers about the same thing
 *  drift apart at the first bug and never get reconciled. It is computed
 *  from the journal — a rent that no return points to.
 *
 *  As a CORRELATED subquery over the already limited result, not as a
 *  derived table over the whole journal. With LIMIT 100 it is a hundred
 *  lookups in the re_rent_id index; a derived table would scan all two
 *  hundred and eighty thousand rows even for one page.
 */
const SQL_AVAILABLE = "(b.bo_count - (
        SELECT COUNT(*) FROM rentals r
        WHERE r.re_book = b.bo_id AND r.re_returned = 0 AND r.re_operation = 'rent'))";

/* Empty, or a real date. 2026-02-31 passes any regular expression. */
function is_date(string $d): bool {
    return $d === '' || (preg_match('/^\d{4}-\d\d-\d\d$/D', $d)
                         && checkdate((int)substr($d, 5, 2), (int)substr($d, 8, 2), (int)substr($d, 0, 4)));
}

/**
 * @waggle books_list
 * Lists and searches books in the catalogue.
 * For "most rented" use order=popular, optionally with the period from and to.
 * Do not add up rentals yourself from rentals_list.
 *
 * @param string $q         Searches in title and author. The whole input as one piece of text.
 * @param int    $genre     Genre id from genres_list, 0 = all. min=0
 * @param bool   $available Only books that are available right now.
 * @param ids    $ids       Only these books (bo_id) in the given order; with order, by that.
 * @param string $order     Sorting, year and price from the highest value. enum=name,name_desc,author,author_desc,year,price,popular
 * @param date   $from      Only with order=popular: count rentals from this day.
 * @param date   $to        Only with order=popular: count rentals up to and including this day.
 * @param int    $limit     How many books to return. min=1 max=500 default=100
 * @param int    $offset    How many books to skip. min=0 default=0
 * @return books: bo_id, bo_name, bo_author, bo_year, bo_count (copies in total), bo_price, bo_genre, ge_name, bo_available (copies available), bo_rentals (number of rentals, only with order=popular); total: how many books match the filter
 * @acl  logged_in
 * @mcp  read
 */
function ep_books_list(): void {
    /* 1. inputs */
    $search  = in_str('q', 64);
    $genre   = in_int('genre');
    $only_av = in_str('available', 1) === '1';
    $ids     = in_ids('ids');
    $from    = in_str('from', 10);
    $to      = in_str('to', 10);
    $limit   = max(1, min(500, in_int('limit') ?: ($ids ? 500 : 100)));
    $offset  = max(0, in_int('offset'));
    $order   = in_str('order', 32);

    /* 2. semantics — the sort order is NOT taken from the request into
          SQL. It is only translated from a list we know; anything else
          is the default. */
    if ($ids === [])                api_error(400, 'The list of books (ids) is empty or invalid');
    if (!is_date($from) || !is_date($to)) api_error(400, 'The date must be in the form YYYY-MM-DD');
    $popular = $order === 'popular';
    if (!$popular && $from . $to !== '') api_error(400, 'A period (from, to) can only be given with order=popular');

    $order = [
        'name'   => 'b.bo_name',        'name_desc'   => 'b.bo_name DESC',
        'author' => 'b.bo_author',      'author_desc' => 'b.bo_author DESC',
        'year'   => 'b.bo_year DESC',   'price'       => 'b.bo_price DESC',
        'popular' => 'bo_rentals DESC, b.bo_name',
        /* in_ids() returns only integers, nothing else reaches SQL. */
    ][$order] ?? ($ids ? 'FIELD(b.bo_id, ' . implode(',', $ids) . ')' : 'b.bo_name');

    /* 3. session — every logged-in user sees books, even a reader without permissions */
    session_require();

    /* 4. work */
    $w = []; $p = [];
    if ($search !== '') {
        $w[] = '(b.bo_name LIKE ? OR b.bo_author LIKE ?)';
        $p[] = '%' . $search . '%'; $p[] = '%' . $search . '%';
    }
    if ($genre > 0) { $w[] = 'b.bo_genre = ?'; $p[] = $genre; }
    if ($ids) {
        $w[] = 'b.bo_id IN (' . implode(',', array_fill(0, count($ids), '?')) . ')';
        $p = array_merge($p, $ids);
    }
    if ($only_av) $w[] = SQL_AVAILABLE . ' > 0';
    $where = $w ? 'WHERE ' . implode(' AND ', $w) : '';

    /* The number of rentals is joined only when sorting by it: scanning
       the whole journal costs 110 ms, an ordinary list takes half that.
       A derived table, not a correlated subquery — that one is two thirds
       slower here. */
    $column = ''; $join = ''; $pj = [];
    if ($popular) {
        $wj = "re_operation = 'rent'";
        if ($from !== '') { $wj .= ' AND re_date >= ?';                          $pj[] = $from; }
        if ($to !== '')   { $wj .= ' AND re_date < DATE_ADD(?, INTERVAL 1 DAY)'; $pj[] = $to; }
        $column = ', COALESCE(n.n, 0) AS bo_rentals';
        $join = "LEFT JOIN (SELECT re_book, COUNT(*) AS n FROM rentals WHERE $wj GROUP BY re_book) n
                        ON n.re_book = b.bo_id";
    }

    $rows = q_all("SELECT b.bo_id, b.bo_name, b.bo_author, b.bo_year, b.bo_count,
                          b.bo_price, b.bo_genre, g.ge_name,
                          " . SQL_AVAILABLE . " AS bo_available$column
                   FROM books b LEFT JOIN genres g ON b.bo_genre = g.ge_id $join
                   $where
                   ORDER BY $order LIMIT $limit OFFSET $offset", array_merge($pj, $p));

    /* The total for paging, with the same filter. A number that ignores
       the filter would be recited to the user by the agent as the truth. */
    $total = (int)q_val("SELECT COUNT(*) FROM books b $where", $p);

    api_out(['books' => $rows, 'total' => $total, 'limit' => $limit, 'offset' => $offset]);
}

/**
 * @waggle book_detail
 * Everything about one book, including the description.
 *
 * @param int $bo_id Book id. required min=1
 * @return book: bo_id, bo_name, bo_author, bo_year, bo_count, bo_price, bo_genre, ge_name, bo_description, bo_available (copies available)
 * @acl  logged_in
 * @mcp  read
 */
function ep_book_detail(): void {
    $id = in_int('bo_id');
    if ($id < 1) api_error(400, 'The book id is missing');
    session_require();

    $b = q_one("SELECT b.*, g.ge_name, " . SQL_AVAILABLE . " AS bo_available
                FROM books b LEFT JOIN genres g ON b.bo_genre = g.ge_id
                WHERE b.bo_id = ?", [$id]);
    if (!$b) api_error(404, 'We do not have such a book');

    api_out(['book' => $b]);
}

/* ---------------------------------------------------------------------
 *  Saving a book — both creates and changes. One endpoint, because the
 *  validation is the same for both, and two copies of validation always
 *  drift apart.
 *
 *  The intent, however, is NOT DERIVED from whether an id came. If it
 *  were, a lost bo_id would mean "create a new book" — the server would
 *  produce a duplicate and answer ok. Such a bug is never reported and
 *  is found in the catalogue half a year later.
 *
 *  So the client says explicitly what it wants, and the server checks
 *  it does not contradict the data. That op comes from an untrusted
 *  side does not matter: op allows nothing, it just has to agree. A
 *  forged op ends with 400.
 *
 *  An update changes ONLY the fields sent. The form sends all of them,
 *  but the agent may send just a new price — and if a missing field
 *  meant empty, it would erase the author, the description and the
 *  number of copies.
 * ------------------------------------------------------------------- */
/**
 * @waggle book_save
 * Creates a book, or changes an existing one.
 * When changing, send only the fields that should change; the rest stay.
 *
 * @param string $op             insert = new book, update = change. required enum=insert,update
 * @param int    $bo_id          Book id, only for update. min=1
 * @param string $bo_name        Title, required for insert.
 * @param string $bo_author      Author.
 * @param int    $bo_genre       Genre id from genres_list, 0 = no genre. min=0
 * @param int    $bo_year        Year of publication, 0 = unknown. min=0
 * @param int    $bo_count       How many copies the library owns; 0 for insert if not given. min=0 max=9999
 * @param float  $bo_price       Price in CZK. min=0
 * @param string $bo_description Description.
 * @return ok, bo_id
 * @acl  manage_books
 * @mcp  write
 * @mcp_checkable
 */
function ep_book_save(): void {
    /* 1. inputs */
    $op = in_str('op', 16);
    $id = in_int('bo_id');
    $b  = [];
    if (in_has('bo_name'))        $b['bo_name']        = in_str('bo_name', 255);
    if (in_has('bo_author'))      $b['bo_author']      = in_str('bo_author', 128);
    if (in_has('bo_genre'))       $b['bo_genre']       = in_int('bo_genre');
    if (in_has('bo_year'))        $b['bo_year']        = in_int('bo_year');
    if (in_has('bo_count'))       $b['bo_count']       = in_int('bo_count');
    if (in_has('bo_price'))       $b['bo_price']       = in_float('bo_price');
    if (in_has('bo_description')) $b['bo_description'] = in_str('bo_description', 4000);

    /* 2. semantics */
    if ($op !== 'insert' && $op !== 'update')
                                        api_error(400, 'Unknown operation', "op='$op'");
    if ($op === 'update' && $id < 1)    api_error(400, 'I do not know which book to change');
    if ($op === 'insert' && $id !== 0)  api_error(400, 'A new book cannot have an id', "insert with bo_id=$id");
    if ($op === 'insert') $b += ['bo_name' => '', 'bo_author' => '', 'bo_genre' => 0, 'bo_year' => 0,
                                 'bo_count' => 0, 'bo_price' => 0.0, 'bo_description' => ''];
    if (!$b)                            api_error(400, 'Nothing came that should change');
    if (($b['bo_name'] ?? '?') === '')  api_error(400, 'The book title is required');
    $copies = $b['bo_count'] ?? 0;
    $year   = $b['bo_year']  ?? 0;
    $genre  = $b['bo_genre'] ?? 0;
    if ($copies < 0 || $copies > 9999)  api_error(400, 'The number of copies must be 0 to 9999');
    if (($b['bo_price'] ?? 0) < 0)      api_error(400, 'The price cannot be negative');
    if ($year !== 0 && ($year < 1 || $year > (int)date('Y') + 1))
                                        api_error(400, 'The year of publication is out of range');

    /* 3. session, 4. permission */
    $me = session_require();
    acl_require($me, 'manage_books');

    if ($genre > 0 && !q_val("SELECT ge_id FROM genres WHERE ge_id=?", [$genre]))
        api_error(400, 'No such genre');

    /* 5. work. Column names are the keys of $b, i.e. only those listed
          above; nothing but values goes from the request into SQL. */
    if ($op === 'update') {
        if (!q_val("SELECT bo_id FROM books WHERE bo_id=?", [$id])) api_error(404, 'We do not have such a book');
        /* The number of copies must not drop below what is rented out
           right now — otherwise availability would turn negative and
           nobody would know why. */
        if (isset($b['bo_count'])) {
            $out = (int)q_val("SELECT COUNT(*) FROM rentals
                               WHERE re_book=? AND re_returned=0 AND re_operation='rent'", [$id]);
            if ($copies < $out)
                api_error(400, "Cannot reduce to $copies copies, $out are rented out right now.");
        }
        check_only_ok();
        q("UPDATE books SET " . implode('=?, ', array_keys($b)) . "=? WHERE bo_id=? LIMIT 1",
          [...array_values($b), $id]);
    } else {
        check_only_ok();
        q("INSERT INTO books (" . implode(', ', array_keys($b)) . ")
           VALUES (" . implode(',', array_fill(0, count($b), '?')) . ")", array_values($b));
        $id = (int)db()->lastInsertId();
    }
    api_out(['ok' => true, 'bo_id' => $id]);
}

/**
 * @waggle genres_list
 * Lists all genres with the number of books.
 *
 * @return genres: ge_id, ge_name, ge_description, ge_books (number of books)
 * @acl  logged_in
 * @mcp  read
 */
function ep_genres_list(): void {
    session_require();
    api_out(['genres' => q_all("SELECT g.ge_id, g.ge_name, g.ge_description,
                                       (SELECT COUNT(*) FROM books WHERE bo_genre=g.ge_id) AS ge_books
                                FROM genres g ORDER BY g.ge_name")]);
}

/**
 * @waggle genre_save
 * Creates a genre, or changes an existing one.
 * When changing, send only the fields that should change; the rest stay.
 *
 * @param string $op             insert = new genre, update = change. required enum=insert,update
 * @param int    $ge_id          Genre id, only for update. min=1
 * @param string $ge_name        Name, required for insert.
 * @param string $ge_description Description.
 * @return ok, ge_id
 * @acl  manage_books
 * @mcp  write
 * @mcp_checkable
 */
function ep_genre_save(): void {
    /* 1. inputs */
    $op = in_str('op', 16);
    $id = in_int('ge_id');
    $g  = [];
    if (in_has('ge_name'))        $g['ge_name']        = in_str('ge_name', 64);
    if (in_has('ge_description')) $g['ge_description'] = in_str('ge_description', 255);

    /* 2. semantics — the same convention as ep_book_save() */
    if ($op !== 'insert' && $op !== 'update')
                                       api_error(400, 'Unknown operation', "op='$op'");
    if ($op === 'update' && $id < 1)   api_error(400, 'I do not know which genre to change');
    if ($op === 'insert' && $id !== 0) api_error(400, 'A new genre cannot have an id', "insert with ge_id=$id");
    if ($op === 'insert') $g += ['ge_name' => '', 'ge_description' => ''];
    if (!$g)                           api_error(400, 'Nothing came that should change');
    if (($g['ge_name'] ?? '?') === '') api_error(400, 'The genre name is required');

    /* 3. session, 4. permission */
    $me = session_require();
    acl_require($me, 'manage_books');

    /* 5. work */
    if (isset($g['ge_name'])
        && q_val("SELECT ge_id FROM genres WHERE ge_name=? AND ge_id<>?", [$g['ge_name'], $id]))
        api_error(400, 'A genre with this name already exists');

    if ($op === 'update') {
        if (!q_val("SELECT ge_id FROM genres WHERE ge_id=?", [$id])) api_error(404, 'No such genre');
        check_only_ok();
        q("UPDATE genres SET " . implode('=?, ', array_keys($g)) . "=? WHERE ge_id=? LIMIT 1",
          [...array_values($g), $id]);
    } else {
        check_only_ok();
        q("INSERT INTO genres (ge_name, ge_description) VALUES (?,?)", [$g['ge_name'], $g['ge_description']]);
        $id = (int)db()->lastInsertId();
    }
    api_out(['ok' => true, 'ge_id' => $id]);
}
