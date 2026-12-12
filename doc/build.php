<?php
/* build.php — generates doc/index.html (English, from docs/en/*.md) and
   doc/cs.html (Czech, from docs/*.md).
   Run:  php doc/build.php

   Both language versions must have the same chapters and, in each
   chapter, the same sequence of heading levels. If not, nothing is
   written and the script exits with 1 — a change belongs in both
   languages in one step.
   Supports the subset of Markdown the docs actually use: headings,
   paragraphs, lists, tables, code blocks, inline code, bold, italics
   and links. No library. */

if (PHP_SAPI !== 'cli') { http_response_code(404); exit; }

$root = dirname(__DIR__);
define('ROOT', $root);

/* Escaping comes from the library, so the repository has a single
   implementation. Otherwise the generator has nothing to do with
   Waggle — io.inc is exactly the part that knows nothing about the
   protocol. */
require_once dirname(__DIR__) . '/io.inc';

/* inline: `code`, **bold**, *italics*, [text](link) */
function inline(string $t): string {
    /* Beware: we walk byte by byte, but only the whole segment may be
       escaped. htmlspecialchars() over one byte of a multibyte character
       replaces it with U+FFFD under ENT_SUBSTITUTE and scatters the
       diacritics. */
    $out = ''; $plain = ''; $i = 0; $n = strlen($t);
    $flush = function () use (&$out, &$plain) { $out .= esc($plain); $plain = ''; };
    while ($i < $n) {
        if ($t[$i] === '`') {                          // code takes precedence
            $e = strpos($t, '`', $i + 1);
            if ($e !== false) {
                $flush();
                $out .= '<code>' . esc(substr($t, $i + 1, $e - $i - 1)) . '</code>';
                $i = $e + 1; continue;
            }
        }
        if (substr($t, $i, 2) === '**') {
            $e = strpos($t, '**', $i + 2);
            if ($e !== false) {
                $flush();
                $out .= '<strong>' . inline(substr($t, $i + 2, $e - $i - 2)) . '</strong>';
                $i = $e + 2; continue;
            }
        }
        if ($t[$i] === '*' && $i + 1 < $n && $t[$i + 1] !== ' ') {
            $e = strpos($t, '*', $i + 1);
            if ($e !== false) {
                $flush();
                $out .= '<em>' . inline(substr($t, $i + 1, $e - $i - 1)) . '</em>';
                $i = $e + 1; continue;
            }
        }
        if ($t[$i] === '[') {
            $c = strpos($t, ']', $i);
            if ($c !== false && ($t[$c + 1] ?? '') === '(') {
                $p = strpos($t, ')', $c);
                if ($p !== false) {
                    $label = substr($t, $i + 1, $c - $i - 1);
                    $href  = substr($t, $c + 2, $p - $c - 2);
                    /* a link to another chapter -> an anchor on the same page; another
                       relative link -> recomputed from the source directory to doc/ */
                    if (preg_match('/^(\d\d)-[a-z0-9-]+\.md(?:#(.*))?$/', $href, $m))
                        $href = '#k' . $m[1] . (isset($m[2]) ? '-' . $m[2] : '');
                    elseif ($href[0] === '#')
                        $href = '#' . $GLOBALS['MD_ANCHOR'] . '-' . substr($href, 1);
                    elseif (!preg_match('~^[a-z]+:~', $href))
                        $href = rel_to_doc($GLOBALS['MD_DIR'] . '/' . $href);
                    $flush();
                    $out .= '<a href="' . esc($href) . '">' . inline($label) . '</a>';
                    $i = $p + 1; continue;
                }
            }
        }
        $plain .= $t[$i]; $i++;
    }
    $flush();
    return $out;
}

/* GitHub's heading slug: lower case, without punctuation, spaces to dashes. */
function slug(string $h): string {
    $h = mb_strtolower(trim($h), 'UTF-8');
    return str_replace(' ', '-', preg_replace('/[^\p{L}\p{N} _-]/u', '', $h));
}

/* A path relative to the repository, as seen from doc/. */
function rel_to_doc(string $path): string {
    $parts = [];
    foreach (explode('/', $path) as $p) {
        if ($p === '..') array_pop($parts);
        elseif ($p !== '.' && $p !== '') $parts[] = $p;
    }
    return '../' . implode('/', array_slice($parts, count(explode('/', trim(ROOT, '/')))));
}

function table_row(string $line, string $cell): string {
    $cells = array_map('trim', explode('|', trim($line, "| \t")));
    $h = '<tr>';
    foreach ($cells as $c) $h .= "<$cell>" . inline($c) . "</$cell>";
    return $h . "</tr>\n";
}

function render_md(string $md, string $anchor): string {
    $lines = explode("\n", $md);
    $out = ''; $i = 0; $n = count($lines); $first_h1 = true;

    while ($i < $n) {
        $l = $lines[$i];

        if (substr($l, 0, 3) === '```') {              // code block
            $i++; $buf = [];
            while ($i < $n && substr($lines[$i], 0, 3) !== '```') $buf[] = $lines[$i++];
            $i++;
            $out .= '<pre><code>' . esc(implode("\n", $buf)) . "</code></pre>\n";
            continue;
        }
        if (preg_match('/^(#{1,4})\s+(.*)$/', $l, $m)) {
            $lvl = strlen($m[1]); $txt = inline($m[2]);
            if ($lvl === 1 && $first_h1) {
                $first_h1 = false;
                $out .= "<h2 id=\"$anchor\">$txt</h2>\n";
            } else {
                $h = min($lvl + 1, 5);
                $out .= "<h$h id=\"$anchor-" . esc(slug($m[2])) . "\">$txt</h$h>\n";
            }
            $i++; continue;
        }
        if (strpos($l, '|') !== false && isset($lines[$i + 1])
            && preg_match('/^\s*\|?[\s:|-]+\|[\s:|-]*$/', $lines[$i + 1])) {
            $head = table_row($l, 'th'); $i += 2; $body = '';
            while ($i < $n && strpos($lines[$i], '|') !== false && trim($lines[$i]) !== '')
                $body .= table_row($lines[$i++], 'td');
            $out .= "<div class=\"tw\"><table><thead>$head</thead><tbody>$body</tbody></table></div>\n";
            continue;
        }
        if (preg_match('/^\s*[*-]\s+(.*)$/', $l)) {
            $out .= "<ul>\n";
            while ($i < $n && preg_match('/^\s*[*-]\s+(.*)$/', $lines[$i], $m)) {
                $item = $m[1]; $i++;
                while ($i < $n && preg_match('/^\s{2,}\S/', $lines[$i])
                       && !preg_match('/^\s*[*-]\s/', $lines[$i])) $item .= ' ' . trim($lines[$i++]);
                $out .= '  <li>' . inline($item) . "</li>\n";
            }
            $out .= "</ul>\n"; continue;
        }
        if (preg_match('/^\d+\.\s+(.*)$/', $l)) {
            $out .= "<ol>\n";
            while ($i < $n && preg_match('/^\d+\.\s+(.*)$/', $lines[$i], $m)) {
                $item = $m[1]; $i++;
                while ($i < $n && preg_match('/^\s{3,}\S/', $lines[$i])) $item .= ' ' . trim($lines[$i++]);
                $out .= '  <li>' . inline($item) . "</li>\n";
            }
            $out .= "</ol>\n"; continue;
        }
        if (substr(ltrim($l), 0, 2) === '> ') {
            $buf = [];
            while ($i < $n && substr(ltrim($lines[$i]), 0, 1) === '>')
                $buf[] = ltrim(ltrim($lines[$i++]), '> ');
            $out .= '<blockquote>' . inline(implode(' ', $buf)) . "</blockquote>\n";
            continue;
        }
        if (trim($l) === '') { $i++; continue; }

        $buf = [];                                     // paragraph
        while ($i < $n && trim($lines[$i]) !== ''
               && !preg_match('/^(#{1,4}\s|```|\s*[*-]\s|\d+\.\s|>\s)/', $lines[$i])
               && !(strpos($lines[$i], '|') !== false && isset($lines[$i + 1])
                    && preg_match('/^\s*\|?[\s:|-]+\|[\s:|-]*$/', $lines[$i + 1])))
            $buf[] = $lines[$i++];
        $out .= '<p>' . inline(implode(' ', $buf)) . "</p>\n";
    }
    return $out;
}

/* ---- languages ---- */
$LANGS = [
    'en' => ['dir' => "$root/docs/en", 'out' => 'index.html', 'other' => '<a href="cs.html">Česky</a>',
             'TITLE' => 'Waggle — commands over the wire', 'TOC' => 'Contents',
             'EYEBROW' => 'Documentation · v1 · generated ' . date('Y-m-d'),
             'THESIS' => 'A thin client over PHP. The server sends <strong>commands</strong> and finished pieces of HTML, '
                       . 'the client applies them to the DOM. No build step, no dependencies, no SPA router.',
             'CAP' => 'One batch, NDJSON, one line', 'SAVED' => 'Saved.', 'OVERVIEW' => 'Overview',
             'FOOTER' => 'Generated from <code>docs/en/*.md</code> by <code>php doc/build.php</code>. '
                       . 'The source is markdown, this page is only output — do not edit it by hand.'],
    'cs' => ['dir' => "$root/docs", 'out' => 'cs.html', 'other' => '<a href="index.html">English</a>',
             'TITLE' => 'Waggle — příkazy po drátě', 'TOC' => 'Obsah',
             'EYEBROW' => 'Dokumentace · v1 · generováno ' . date('j. n. Y'),
             'THESIS' => 'Tenký klient nad PHP. Server posílá <strong>příkazy</strong> a hotové kusy HTML, '
                       . 'klient je aplikuje na DOM. Žádný build step, žádné závislosti, žádný SPA router.',
             'CAP' => 'Jedna dávka, NDJSON, jeden řádek', 'SAVED' => 'Uloženo.', 'OVERVIEW' => 'Přehled',
             'FOOTER' => 'Generováno z <code>docs/*.md</code> příkazem <code>php doc/build.php</code>. '
                       . 'Zdroj je markdown, tahle stránka je jen výstup — needituj ji ručně.'],
];

/* Chapter number => file, and the outline of a chapter: heading levels
   outside code blocks, e.g. "1 2 2 3 2". */
function chapters(string $dir): array {
    $out = [];
    foreach (glob("$dir/*.md") as $f)
        if (preg_match('/^(\d\d)-[a-z0-9-]+\.md$/', basename($f), $m)) $out[$m[1]] = $f;
    ksort($out);
    return $out;
}
function outline(string $md): string {
    $lv = []; $code = false;
    foreach (explode("\n", $md) as $l) {
        if (substr($l, 0, 3) === '```') { $code = !$code; continue; }
        if (!$code && preg_match('/^(#{1,4})\s/', $l, $m)) $lv[] = strlen($m[1]);
    }
    return implode(' ', $lv);
}

/* ---- parity check ---- */
$en = chapters($LANGS['en']['dir']); $cs = chapters($LANGS['cs']['dir']);
$errors = [];
foreach (array_diff_key($cs, $en) as $n => $f) $errors[] = "chapter $n has no English version";
foreach (array_diff_key($en, $cs) as $n => $f) $errors[] = "chapter $n has no Czech version";
foreach (array_intersect_key($en, $cs) as $n => $f) {
    $a = outline(file_get_contents($f)); $b = outline(file_get_contents($cs[$n]));
    if ($a !== $b) $errors[] = "chapter $n: headings differ\n    en: $a\n    cs: $b";
}
if ($errors) {
    fwrite(STDERR, "The language versions differ, nothing written:\n  " . implode("\n  ", $errors) . "\n");
    exit(1);
}

/* ---- page assembly ---- */
$tpl = file_get_contents(__DIR__ . '/template.html');
foreach ($LANGS as $lang => $L) {
    $nav = ''; $body = '';
    foreach (chapters($L['dir']) as $n => $f) {
        $md = file_get_contents($f);
        $GLOBALS['MD_DIR'] = dirname($f); $GLOBALS['MD_ANCHOR'] = 'k' . $n;
        preg_match('/^#\s+(.*)$/m', $md, $t);
        $title = trim(preg_replace('/^\d+\s*—\s*/u', '', $t[1] ?? basename($f)));
        $nav  .= '    <li><a href="#k' . $n . '"><span class="n">' . $n . '</span> '
               . esc($title) . "</a></li>\n";
        $body .= '<section id="k' . $n . "\">\n" . render_md($md, 'k' . $n) . "</section>\n";
    }
    $rep = ['{{NAV}}' => $nav, '{{BODY}}' => $body, '{{LANG}}' => $lang, '{{OTHER}}' => $L['other']];
    foreach (['TITLE', 'TOC', 'EYEBROW', 'THESIS', 'CAP', 'SAVED', 'OVERVIEW', 'FOOTER'] as $k) $rep["{{{$k}}}"] = $L[$k];
    $html = strtr($tpl, $rep);
    file_put_contents(__DIR__ . '/' . $L['out'], $html);
    printf("doc/%s: %d chapters, %d kB\n", $L['out'], count(chapters($L['dir'])), round(strlen($html) / 1024));
}
