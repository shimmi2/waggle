<?php
/* =====================================================================
 *  gen-rentals.inc — generator of sample rentals
 *
 *  It is a FUNCTION, not a script, for a reason. The web installer calls
 *  it directly with its already open connection. Originally it ran it
 *  through exec(PHP_BINARY ...) and that was wrong twice:
 *
 *    1. Under PHP-FPM, PHP_BINARY is /usr/sbin/php-fpm8.4, a process
 *       manager, not a script interpreter. The answer was php-fpm's help
 *       text, which looks like a generator bug, and is not.
 *    2. exec() is commonly in disable_functions on shared hosting.
 *       An installer that needs it simply does not get through there.
 *
 *  The data cannot be written into an .sql file, because they must
 *  respect reality: the library cannot have more copies rented than it
 *  owns, and a reader does not hold endless books. So the generator keeps
 *  state and rents and returns day by day.
 *
 *  Irregularities are deliberate: someone returns late, a few books never
 *  come back, less is rented in summer, popular genres go like hot cakes.
 *  Without that every overview is a flat line and the statistics have
 *  nothing to show.
 * ===================================================================== */

/* Weighted random pick. The weights are not in the database — they are
   only a property of the generator, so the data are not flat. */
function gen_weighted(array $items) {
    $s = 0; foreach ($items as $p) $s += $p['weight'];
    $r = mt_rand(1, max(1, $s));
    foreach ($items as $i => $p) { $r -= $p['weight']; if ($r <= 0) return $i; }
    return array_key_last($items);
}

/* Returns an array with a summary, or throws RuntimeException. */
function gen_rentals(PDO $db, int $days = 730, int $multiplier = 1, int $readers = 0): array {
    $days       = max(30, $days);
    $multiplier = max(1, $multiplier);
    $readers    = max(0, $readers);

    if ($multiplier > 1) $db->exec("UPDATE books SET bo_count = bo_count * $multiplier");

    $books = [];
    foreach ($db->query("SELECT bo_id, bo_count, bo_genre FROM books") as $b) {
        $copies = (int)$b['bo_count'];      /* already multiplied in the database */
        $books[] = ['id' => (int)$b['bo_id'], 'copies' => $copies,
                    'free' => $copies,
                    /* Classics and adventure go most, philosophy gathers dust. */
                    'weight' => [1=>9, 2=>3, 3=>4, 4=>10, 5=>8, 6=>6, 7=>2, 8=>7, 9=>3][(int)$b['bo_genre']] ?? 5];
    }
    /* Generating extra readers. The accounts cannot log in (empty
       password) — they are just names in the rentals, not a way in. */
    if ($readers > 0) {
        $first = ['James','John','Robert','Michael','William','David','Richard','Joseph','Thomas','Charles',
                  'Daniel','Matthew','Anthony','Mark','Paul','Steven','Andrew','Peter','Philip','George',
                  'Mary','Patricia','Jennifer','Linda','Elizabeth','Barbara','Susan','Jessica','Sarah','Karen',
                  'Lisa','Nancy','Betty','Margaret','Sandra','Ashley','Emily','Donna','Michelle','Laura'];
        $last  = ['Smith','Johnson','Williams','Brown','Jones','Miller','Davis','Wilson','Anderson','Taylor',
                  'Thomas','Moore','Martin','Jackson','Thompson','White','Harris','Clark','Lewis','Walker',
                  'Hall','Allen','Young','King','Wright','Scott','Green','Baker','Adams','Nelson'];
        $q = $db->prepare("INSERT INTO users (us_login, us_password, us_name, us_email, us_acl)
                           VALUES (?, '', ?, ?, '')");
        $db->beginTransaction();
        for ($i = 1; $i <= $readers; $i++) {
            $f = $first[($i * 7) % count($first)];
            $l = $last[($i * 11) % count($last)];
            $q->execute(['reader' . $i, "$l $f", 'reader' . $i . '@example.com']);
        }
        $db->commit();
    }

    /* Readers. Staff borrow too, but little. */
    $people = [];
    foreach ($db->query("SELECT us_id, us_acl FROM users") as $u)
        $people[] = ['id' => (int)$u['us_id'],
                     'weight' => $u['us_acl'] === '' ? 10 : 2,
                     /* A cap on books held at once. Libraries have one, and
                        without it the data grow absurdly: after ten years one
                        reader holds seventy volumes and the top bar says
                        "rented: 69", which nobody has ever seen. */
                     'cap' => 8, 'holds' => 0];
    if (!$books || !$people)
        throw new RuntimeException('There are no books or users in the database — 03-books.sql and 04-users.sql must be imported first.');

    /* The 12th user borrows five times as much — so that the data have
       someone who stands out, because filters are tuned on such people. */
    if (isset($people[11])) { $people[11]['weight'] = 40; $people[11]['cap'] = 20; }


    $open  = [];     // open rentals
    $rows  = [];
    /* The generator assigns ids itself, because a return row must know the
       id of the rental it closes — and auto_increment is known only after
       the insert. The table is empty during generation, so it is safe. */
    $seq = 0;
    $today = new DateTimeImmutable('today');

    for ($d = $days; $d >= 0; $d--) {
        $day = $today->sub(new DateInterval("P{$d}D"));
        $weekend = (int)$day->format('N') >= 6;

        /* 1) returns — most on time, some early, some late */
        foreach ($open as $k => $v) {
            /* Without this the data would never have an overdue rental,
               because all latecomers return by today anyway — and the top
               bar and the reminder agenda need exactly those rows.
               Split into two groups on purpose: "very late" eventually
               returns and does not pile up, "never" does. If only one of
               them did not pile up, a ten-year history would have three
               thousand permanently lost books, which no library has. */
            if ($v['never']) continue;
            /* The holding time is a share of the rental period, not a fixed
               number of days. With a fixed jitter a fourteen-day rental came
               back after two days, turnover was three times faster than
               reality and ten years of history produced a million operations
               instead of three hundred thousand. */
            if ($day < $v['returns_on']) continue;
            if ($v['late'] && $day < $v['due']->add(new DateInterval('P' . $v['delay'] . 'D'))) continue;
            $rows[] = [++$seq, $v['us_id'], $books[$v['bo']]['id'], 'return',
                       $day->format('Y-m-d') . ' ' . sprintf('%02d:%02d:00', mt_rand(9, 18), mt_rand(0, 59)),
                       0, null, '', $v['re_id'], 0];
            $books[$v['bo']]['free']++;
            $people[$v['ui']]['holds']--;
            unset($open[$k]);
        }

        /* 2) renting — more on weekdays than at weekends, less in summer */
        $month = (int)$day->format('n');
        $base = ($weekend ? 3 : 9) * $multiplier;
        if ($month === 7 || $month === 8) $base = (int)round($base * 0.6);
        $count = max(0, $base + mt_rand(-2 * $multiplier, 3 * $multiplier));

        for ($i = 0; $i < $count; $i++) {
            $tries = 0;
            do { $bi = gen_weighted($books); } while ($books[$bi]['free'] < 1 && ++$tries < 20);
            if ($books[$bi]['free'] < 1) continue;          // all rented out, nothing today

            /* Whoever is at the cap gets nothing. A few tries and move on —
               fewer rentals today, which is reality too. */
            $tries = 0;
            do { $ui = gen_weighted($people); } while ($people[$ui]['holds'] >= $people[$ui]['cap'] && ++$tries < 15);
            if ($people[$ui]['holds'] >= $people[$ui]['cap']) continue;
            $when   = $day->format('Y-m-d') . ' ' . sprintf('%02d:%02d:00', mt_rand(9, 18), mt_rand(0, 59));
            $period = [14, 21, 30, 30, 30, 60][mt_rand(0, 5)];
            $due    = $day->add(new DateInterval("P{$period}D"));

            $re_id = ++$seq;
            $rows[] = [$re_id, $people[$ui]['id'], $books[$bi]['id'], 'rent', $when,
                       mt_rand(0, 3) ? 20.00 : 0.00,          // sometimes free
                       $due->format('Y-m-d'), '', null, 0];
            $books[$bi]['free']--;
            $people[$ui]['holds']++;
            $open[] = ['re_id' => $re_id, 'bo' => $bi, 'ui' => $ui, 'us_id' => $people[$ui]['id'],
                       'date' => $when, 'due' => $due,
                       /* returns between 55 and 100 % of the rental period */
                       'returns_on' => $day->add(new DateInterval('P' . (int)round($period * mt_rand(55, 100) / 100) . 'D')),
                       'delay' => mt_rand(180, 540),
                       'late'  => mt_rand(1, 1000) <= 6,     /* 0.6 % come back after half a year to a year and a half */
                       'never' => mt_rand(1, 2000) <= 1];    /* 0.05 % never come back */
        }
    }

    /* Write it out in one transaction with a prepared statement. */
    $db->beginTransaction();
    $q = $db->prepare("INSERT INTO rentals
          (re_id, re_user, re_book, re_operation, re_date, re_price, re_allowed_return_date,
           re_note, re_rent_id, re_returned)
          VALUES (?,?,?,?,?,?,?,?,?,?)");
    foreach ($rows as $r) $q->execute($r);
    /* The flag is computed in one query, not in the loop: a rental is
       closed when some return points to it. This also verifies that the
       pairing through re_rent_id holds. */
    $db->exec("UPDATE rentals r SET r.re_returned = 1
               WHERE r.re_operation = 'rent'
                 AND EXISTS (SELECT 1 FROM (SELECT re_rent_id FROM rentals WHERE re_operation='return') z
                             WHERE z.re_rent_id = r.re_id)");
    $db->commit();

    $overdue = 0; $t = $today->format('Y-m-d');
    foreach ($open as $v) if ($v['due']->format('Y-m-d') < $t) $overdue++;

    return ['operations' => count($rows), 'open' => count($open),
            'overdue' => $overdue, 'readers' => count($people),
            'days' => $days, 'multiplier' => $multiplier];
}
