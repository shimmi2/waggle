<?php
/* =====================================================================
 *  io.inc — input and output hygiene. Library, do not edit in a project.
 *  https://github.com/shimmi2/waggle
 *
 *  Copyright 2026 Tomáš Šimek
 *  SPDX-License-Identifier: Apache-2.0
 *  Full licence text: the LICENSE file, or
 *  http://www.apache.org/licenses/LICENSE-2.0
 *
 *  This file knows nothing about Waggle and is not supposed to. Reading
 *  from $_REQUEST, escaping into HTML, encoding JSON — things every PHP
 *  layer talking HTTP needs, whatever protocol sits on top.
 *
 *  That is why it is separate from fw.inc: a three-tier app has a backend
 *  API that should not load the BFF-browser protocol, but needs exactly
 *  the same input hygiene. Two copies of the same thing would drift
 *  apart sooner or later — and inputs are the last thing allowed to drift.
 *
 *  fw.inc loads this file itself. A layer without Waggle loads it
 *  directly. NEVER both in one process: PHP dies on a double declaration
 *  before the first line of the endpoint, so not one page returns 500,
 *  everything does. tools/fwdeploy.sh guards it.
 *
 *  ---------------------------------------------------------------------
 *  INPUT — exactly three guarantees. Nothing more, nothing less.
 *
 *    a scalar string, bounded length, no NUL byte.
 *
 *  No escaping. "Safe" is not a property of a value but of the pair
 *  value + target: what is safe for HTML is not safe for SQL or the
 *  shell. If we escaped here, O&#039;Brien would end up in the database
 *  and nobody would ever find out what the person is called.
 * ------------------------------------------------------------------- */

defined('FW_RELEASE')    || define('FW_RELEASE', '2.0.0');

/* Hard length cap for one field. The caller may ask for less, not more —
   otherwise one forgotten $max would let someone send megabytes. */
defined('FW_MAXLEN')     || define('FW_MAXLEN', 65536);

/* Inputs are taken from both GET and POST. A deliberate concession for
   compatibility with older projects where some endpoints are links. It
   has no effect on security — it is sanitised the same way. */
function in_str(string $name, int $max = 4096): string {
    if ($max > FW_MAXLEN) $max = FW_MAXLEN;
    $v = $_REQUEST[$name] ?? '';
    if (!is_string($v))              return '';   // ?x[]=1 must not crash the endpoint
    if (isset($v[$max]))             $v = utf8_rez($v, $max);
    if (strpos($v, "\0") !== false)  $v = str_replace("\0", '', $v);
    return $v;
}

/* Cut to BYTES, but never in the middle of a character.
 *
 *  Plain substr() can hit the cap between the two bytes of one "ž" and
 *  leave half of it. The result is no longer valid UTF-8, json_encode()
 *  returns false — and since nobody checked, the client got an empty
 *  response with HTTP 200. Neither error nor data; an hour of debugging.
 *
 *  Without mbstring, because it is an optional extension: an unfinished
 *  leading sequence at the end is cut off. A lead byte alone is never a
 *  valid character. */
function utf8_rez(string $v, int $max): string {
    $v = substr($v, 0, $max);
    return (string)preg_replace(
        '/(?:[\xC0-\xDF]|[\xE0-\xEF][\x80-\xBF]?|[\xF0-\xF7][\x80-\xBF]{0,2})$/', '', $v);
}

function in_int(string $name): int     { return intval(in_str($name, 32));   }
/* '1e999' is INF for floatval(), and json_encode() can handle neither INF
   nor NAN — the whole response would go out empty. Nobody means infinity
   seriously in a form, so it is treated as not filled in. */
function in_float(string $name): float {
    $f = floatval(in_str($name, 64));
    return is_finite($f) ? $f : 0.0;
}

/* Two flags sent by the agent (docs/20). They live here, not in fw.inc,
   because the data API needs them too.

   in_check_only()  dry run: write nothing, only say whether it would pass
   in_agentic()     a machine is calling, not a human: must not extend the session

   Both only TAKE AWAY. Anyone can send them, so they must not allow anything. */
function in_check_only(): bool { return !in_array(in_str('__check_only', 8), ['', '0'], true); }
function in_agentic(): bool    { return !in_array(in_str('__agentic', 8),    ['', '0'], true); }

/* Was the parameter sent at all? An update can tell "leave it" from
   "erase it": a form sends all fields, the agent only what it wants to
   change. */
function in_has(string $name): bool { return is_string($_REQUEST[$name] ?? null); }

/* A list of ids: "12,5,907". Returns
     null   not sent — the filter is not applied
     []     sent but empty or invalid — the caller MUST reject with 400
   If an empty list meant "no filter", the agent would show the whole
   table instead of "I found nothing". One bad item fails the whole list,
   so nobody shows a different selection than the one sent. */
function in_ids(string $name, int $max = 500): ?array {
    if (!in_has($name)) return null;
    $out = [];
    foreach (explode(',', in_str($name, FW_MAXLEN)) as $v) {
        $v = trim($v);
        if (!ctype_digit($v) || strlen($v) > 18 || (int)$v < 1) return [];
        $out[(int)$v] = (int)$v;
        if (count($out) > $max) return [];
    }
    return array_values($out);
}

/* "word" — safe for function names and path parts. Pure strspn, 41 ns.
   Mind the name: is_* READS NOTHING, it only answers yes/no about a
   value you already hold. That is why it is not called in_word() — that
   would look like a getter, and is_word('op') could be mistaken for
   "read the op parameter". */
function is_word(string $s): bool {
    static $OK = 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-';
    return $s !== '' && strspn($s, $OK) === strlen($s);
}

/* A tabular form sends fd[i][column]. The scalar getter deliberately
   does not accept such an array, so this one is for it — and the SAME
   three guarantees apply: a bounded string without NUL, nothing more.

   It accepts only a two-level array of scalars. Deeper nesting, objects
   or scalars at the first level do not pass; they do not crash, they
   are skipped. There are two caps, on the number of rows and on the
   value length — without them a single request could create hundreds of
   thousands of elements.

   Row and column keys stay as they came, and they are client input like
   any other: they do not go into SQL or HTML without treatment. The
   library does not rewrite them, because only the caller knows what
   they mean. */
function in_rows(string $name, int $maxRows = 500, int $maxLen = 4096): array {
    $v = $_REQUEST[$name] ?? null;
    if (!is_array($v)) return [];
    $out = [];
    foreach ($v as $i => $row) {
        if (count($out) >= $maxRows) break;
        if (!is_array($row)) continue;
        $r = [];
        foreach ($row as $k => $cv) {
            if (!is_scalar($cv)) continue;
            $cv = (string)$cv;
            if (isset($cv[$maxLen]))         $cv = utf8_rez($cv, $maxLen);
            if (strpos($cv, "\0") !== false) $cv = str_replace("\0", '', $cv);
            $r[(string)$k] = $cv;
        }
        $out[(string)$i] = $r;
    }
    return $out;
}

/* A request header with the same hygiene as $_REQUEST. The session token
   ALWAYS travels in a header, never in the URL — in the URL it would end
   up in the access log, in the Referer when leaving for a foreign site,
   in browser history and in proxy caches. */
function in_header(string $name, int $max = 1024): string {
    $v = $_SERVER['HTTP_' . strtr(strtoupper($name), '-', '_')] ?? '';
    if (!is_string($v))              return '';
    if (isset($v[$max]))             $v = substr($v, 0, $max);
    if (strpos($v, "\0") !== false)  $v = str_replace("\0", '', $v);
    return $v;
}

/* ---------------------------------------------------------------------
 *  Original names from release 1.4.0 and older. They stay and will not
 *  be removed in protocol v1 — hundreds of calls in existing projects
 *  depend on them, and renaming them in bulk in live code is risk
 *  without benefit.
 *
 *  They are deliberately here and not hidden in fw.inc: whoever opens
 *  this file should see both names in one place, and which one is
 *  current. In new code write in_*.
 * ------------------------------------------------------------------- */
function req(string $name, int $max = 4096): string { return in_str($name, $max); }
function req_int(string $name): int                 { return in_int($name); }
function req_float(string $name): float             { return in_float($name); }
function req_rows(string $name, int $maxRows = 500, int $maxLen = 4096): array {
    return in_rows($name, $maxRows, $maxLen);
}
function req_header(string $name, int $max = 1024): string { return in_header($name, $max); }

/* ---------------------------------------------------------------------
 *  OUTPUT — the other half of the pair. Escaping happens only here,
 *  because only here is the TARGET known.
 * ------------------------------------------------------------------- */

/* Translation of user-facing texts. The text in the code is English and
   is itself the key; the other languages are in fw-texts.inc, all in one
   array by language:
       $GLOBALS['FW_TEXTS']['cs']['Done.'] = 'Hotovo.';
   fw_lang() chooses the language for this request (fw_boot() takes it from
   the fw_lang parameter the client sends). A missing translation returns
   the English text. {name} is replaced from $v. */
function fw_lang(?string $lang = null): string {
    if ($lang !== null) {
        $l = strtolower(strtok($lang . '-', '-_'));        // "cs-CZ" -> "cs"
        $GLOBALS['FW_LANG'] = (strlen($l) <= 8 && ctype_alpha($l)) ? $l : '';
    }
    return $GLOBALS['FW_LANG'] ?? '';
}
function fw_t(string $s, array $v = []): string {
    $t = $GLOBALS['FW_TEXTS'][fw_lang()][$s] ?? $s;
    foreach ($v as $k => $x) $t = str_replace('{' . $k . '}', (string)$x, $t);
    return $t;
}

/* Nothing goes into HTML without this. ENT_QUOTES for values in
   attributes, ENT_SUBSTITUTE so that invalid UTF-8 does not return an
   empty string — text silently disappearing is harder to debug than a
   question mark. */
function esc(?string $s): string {
    return htmlspecialchars((string)$s, ENT_QUOTES | ENT_SUBSTITUTE, 'UTF-8');
}

/* The one place that decides what JSON looks like on the wire. The flags
   must not drift between layers: UNESCAPED_UNICODE for diacritics
   (otherwise the response is three times longer and unreadable in logs),
   UNESCAPED_SLASHES for URLs. */
function json_text(array $data): string {
    $t = json_encode($data, JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES);
    if ($t !== false) return $t;
    /* Invalid UTF-8 does not only come from input — a latin1 database or a
       foreign API can serve it too. An empty response is the worst possible
       reaction, so it is retried with U+FFFD as replacement. */
    $t = json_encode($data, JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES
                          | JSON_INVALID_UTF8_SUBSTITUTE);
    if ($t !== false) { error_log('[fw] json_text: invalid UTF-8 replaced'); return $t; }
    /* Last attempt: whatever cannot be encoded (INF, NAN, recursion),
       json_encode replaces with zero and the rest goes out. An incomplete
       response is easier to debug than an empty one. */
    $err = json_last_error_msg();
    $t = json_encode($data, JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES
                          | JSON_INVALID_UTF8_SUBSTITUTE | JSON_PARTIAL_OUTPUT_ON_ERROR);
    error_log('[fw] json_text: ' . $err . ($t !== false ? ' - sent partially' : ''));
    return $t === false ? '' : $t;
}
