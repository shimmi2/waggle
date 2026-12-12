<?php
/* =====================================================================
 *  waggle-describe.php — builds the agent's description from endpoint comments
 *
 *    php tools/waggle-describe.php [--check] --out=DIRECTORY LAYER:PATH …
 *
 *    php tools/waggle-describe.php --out=examples/library/mcp \
 *        data:examples/library/api show:examples/library/bff
 *
 *  LAYER   data = data API, the description sits above the function (the agent gets JSON)
 *          show = BFF, the description sits above the `case` (the user is shown it).
 *          It is also the tool name prefix: book_detail → data_book_detail.
 *  PATH    a directory with index.php and inc/*.inc.
 *  --check writes nothing; fails also when the outputs are out of date.
 *
 *  Output: mcp-tools.json (tools for the MCP server)
 *          openapi-data.json (the same for people and third-party tools)
 *
 *  The comment convention is in docs/20. A description that disagrees
 *  with the code is worse than none — the model trusts it. That is why
 *  it is compared with what the endpoint really reads, and a mismatch is
 *  an ERROR: nothing is written, exit code 1.
 *
 *  It looks into the endpoint body and into functions of the same layer
 *  it calls. It does not see into fragments or anything where the
 *  parameter name is in a variable.
 * ===================================================================== */

if (PHP_SAPI !== 'cli') { http_response_code(404); exit; }

const KINDS = ['read', 'write', 'destructive'];

/* type in the comment => [matching readers, schema for the model, how to send it to the endpoint] */
const TYPES = [
    'string' => [['in_str'],             ['type' => 'string'],                     ''],
    'date'   => [['in_str'],             ['type' => 'string', 'format' => 'date'], ''],
    'bool'   => [['in_str', 'in_int'],   ['type' => 'boolean'],                    'bool'],   // true → 1, false → neposlat
    'int'    => [['in_int'],             ['type' => 'integer'],                    ''],
    'float'  => [['in_float'],           ['type' => 'number'],                     ''],
    'ids'    => [['in_ids'],             ['type' => 'array', 'items' => ['type' => 'integer', 'minimum' => 1],
                                          'minItems' => 1, 'maxItems' => 500],     'csv'],    // [1,2] → "1,2"
];
const READERS = ['in_str', 'in_int', 'in_float', 'in_ids', 'in_rows', 'in_has',
                'req' => 'in_str', 'req_int' => 'in_int', 'req_float' => 'in_float', 'req_rows' => 'in_rows'];

$ERRORS = 0; $FUNCS = [];       // functions of the layer being read: name → body
function error(string $where, string $what): void { global $ERRORS; $ERRORS++; fwrite(STDERR, "ERROR  $where: $what\n"); }

/* -------------------------------------------------------------- COMMENT */

function read_comment(string $doc, string $where): ?array {
    $lines = preg_split('/\R/', preg_replace('~^/\*\*|\*/$~', '', $doc));
    $ep = null; $tag = null; $tags = [];
    foreach ($lines as $r) {
        $r = trim(preg_replace('/^\s*\*\s?/', '', $r));
        if (preg_match('/^@(\w+)\s*(.*)$/u', $r, $m)) {
            $tags[] = ['tag' => $m[1], 'text' => trim($m[2])];
            $tag = count($tags) - 1;
        } elseif ($tag !== null && $r !== '') {
            $tags[$tag]['text'] = trim($tags[$tag]['text'] . "\n" . $r);
        }
    }
    foreach ($tags as $t) {
        if ($t['tag'] === 'waggle') {
            [$fname, $desc] = array_pad(explode("\n", $t['text'], 2), 2, '');
            $ep = ['name' => trim($fname), 'desc' => trim($desc), 'params' => [], 'return' => '',
                   'acl' => '', 'mcp' => '', 'checkable' => false, 'hidden' => [], 'where' => $where];
        }
    }
    if ($ep === null) return null;
    $where = "$where {$ep['name']}";
    if (!preg_match('/^[A-Za-z0-9_-]+$/', $ep['name'])) error($where, 'invalid endpoint name');

    foreach ($tags as $t) switch ($t['tag']) {
        case 'waggle':        break;
        case 'return':        $ep['return'] = one_line($t['text']); break;
        case 'acl':           $ep['acl']    = one_line($t['text']); break;
        case 'mcp':           $ep['mcp']    = $t['text']; break;
        case 'mcp_checkable': $ep['checkable'] = true; break;
        case 'mcp_hidden':     // read, but not offered to the agent
            preg_match_all('/\$(\w+)/', $t['text'], $m); $ep['hidden'] = $m[1]; break;
        case 'param':
            $p = read_param(one_line($t['text']), $where);
            if ($p === null) break;
            if (isset($ep['params'][$p['name']])) error($where, "parameter \${$p['name']} is described twice");
            $ep['params'][$p['name']] = $p;
            break;
        default: error($where, "unknown annotation @{$t['tag']}");
    }
    if ($ep['mcp'] !== '' && !in_array($ep['mcp'], KINDS, true)) error($where, "invalid @mcp {$ep['mcp']}");
    if ($ep['desc'] === '') error($where, 'missing description');
    if ($ep['acl'] === '')   error($where, 'missing @acl');
    return $ep;
}

function one_line(string $t): string { return trim(preg_replace('/\s+/u', ' ', $t)); }

/* „string $q Text popisu. required enum=a,b min=1" */
function read_param(string $t, string $where): ?array {
    if (!preg_match('/^(\S+)\s+\$(\w+)\s*(.*)$/u', $t, $m)) { error($where, "unreadable @param: $t"); return null; }
    if (!isset(TYPES[$m[1]])) { error($where, "\${$m[2]}: unknown type {$m[1]}"); return null; }
    $p = ['name' => $m[2], 'type_' => $m[1], 'required' => false, 'limits' => []];
    /* Constraints come at the end; as soon as I hit a plain word, it is the description. */
    $words = $m[3] === '' ? [] : explode(' ', $m[3]);
    while ($words) {
        $s = end($words);
        if ($s === 'required') $p['required'] = true;
        elseif (preg_match('/^(min|max|maxLength|default|enum)=(.+)$/u', $s, $o)) $p['limits'][$o[1]] = $o[2];
        else break;
        array_pop($words);
    }
    $p['desc'] = implode(' ', $words);
    if ($p['desc'] === '') error($where, "\${$p['name']}: missing description");
    foreach (['min', 'max', 'maxLength'] as $k)
        if (isset($p['limits'][$k]) && !is_numeric($p['limits'][$k])) error($where, "\${$p['name']}: $k is not a number");
    return $p;
}

/* ------------------------------------------------------------------ KÓD */

/* Endpoints in one file, with what their body reads and calls. */
function read_file(string $file): array {
    $tok = token_get_all(file_get_contents($file));
    $n = count($tok); $out = [];
    for ($i = 0; $i < $n; $i++) {
        if (!is_array($tok[$i]) || $tok[$i][0] !== T_DOC_COMMENT) continue;
        $where = basename($file) . ':' . $tok[$i][2];
        $ep = read_comment($tok[$i][1], $where);
        if ($ep === null) continue;

        for ($j = $i + 1; $j < $n && is_array($tok[$j]) && in_array($tok[$j][0], [T_WHITESPACE, T_COMMENT], true); $j++);
        $what = $j < $n && is_array($tok[$j]) ? $tok[$j][0] : 0;
        if ($what !== T_FUNCTION && $what !== T_CASE) {
            error("$where {$ep['name']}", 'the description is followed by neither a function nor a case');
            continue;
        }
        if ($what === T_CASE) {
            for ($k = $j + 1; is_array($tok[$k]) && $tok[$k][0] === T_WHITESPACE; $k++);
            if (trim(is_array($tok[$k]) ? $tok[$k][1] : '', '\'"') !== $ep['name']) error("$where {$ep['name']}", 'the description sits above a different case');
        }
        $out[] = $ep + read_body(body($tok, $j, $what === T_CASE), "$where {$ep['name']}");
    }
    return $out;
}

/* Function body up to the brace, case body up to break — including branches it falls into. */
function body(array $tok, int $j, bool $case): array {
        /* Opening braces in strings are separate tokens, closed by a plain one. */
        $depth = 0; $body = [];
        for ($k = $j, $n = count($tok); $k < $n; $k++) {
            $t = $tok[$k];
            if ($case && $depth === 0 && is_array($t) && $t[0] === T_BREAK) break;
            if ($t === '{' || (is_array($t) && in_array($t[0], [T_CURLY_OPEN, T_DOLLAR_OPEN_CURLY_BRACES], true))) $depth++;
            if ($t === '}' && --$depth <= 0 && !($case && $depth === 0)) break;
            if (!is_array($t) || !in_array($t[0], [T_WHITESPACE, T_COMMENT, T_DOC_COMMENT], true)) $body[] = $t;
        }
    return $body;
}

function read_functions(string $file): array {
    $tok = token_get_all(file_get_contents($file)); $out = [];
    foreach ($tok as $i => $t)
        if (is_array($t) && $t[0] === T_FUNCTION && is_array($tok[$i + 2] ?? 0) && $tok[$i + 2][0] === T_STRING)
            $out[$tok[$i + 2][1]] = body($tok, $i, false);
    return $out;
}

function read_body(array $body, string $where, array &$seen = []): array {
    global $FUNCS;
    $reads = []; $acl = []; $api = []; $check = false; $writes = '';
    foreach ($body as $i => $t) {
        if (!is_array($t)) continue;
        if (in_array($t[0], [T_CONSTANT_ENCAPSED_STRING, T_ENCAPSED_AND_WHITESPACE], true)
            && preg_match('/^["\']?\s*(INSERT|UPDATE|DELETE|REPLACE)\s/i', $t[1], $m)) $writes = strtoupper($m[1]);
        if ($t[0] !== T_STRING || ($body[$i + 1] ?? '') !== '(') continue;
        $prev = $body[$i - 1] ?? '';
        if (is_array($prev) && in_array($prev[0], [T_FUNCTION, T_OBJECT_OPERATOR, T_DOUBLE_COLON], true)) continue;
        $f = $t[1];
        if ($f === 'check_only_ok' || $f === 'in_check_only') $check = true;
        $arg = $body[$i + 2] ?? null;
        $text = is_array($arg) && $arg[0] === T_CONSTANT_ENCAPSED_STRING ? trim($arg[1], '\'"') : null;

        if (in_array($f, READERS, true) || (isset(READERS[$f]) && is_string($f))) {
            $f = READERS[$f] ?? $f;
            if ($text === null) { error($where, "$f() does not have the parameter name written literally"); continue; }
            if ($f === 'in_has') continue;
            $len = ($body[$i + 3] ?? '') === ',' && is_array($body[$i + 4] ?? 0) && $body[$i + 4][0] === T_LNUMBER
                   ? (int)$body[$i + 4][1] : null;
            if (isset($reads[$text]) && $reads[$text]['f'] !== $f) error($where, "\$$text is read by two different readers");
            $reads[$text] = ['f' => $f, 'len' => $f === 'in_str' ? $len : null];
        }
        if (($f === 'api_call' || $f === 'api_raw') && $text !== null) $api[] = $text;
        /* A helper function: we care what it reads and which permission it
           wants. Dry run and writes are NOT taken from it — they must be
           visible in the endpoint. */
        if (isset($FUNCS[$f]) && !isset($seen[$f])) {
            $seen[$f] = true;
            $x = read_body($FUNCS[$f], "$where → $f()", $seen);
            $reads += $x['reads']; $api = array_merge($api, $x['api']); $acl = array_merge($acl, $x['requires']);
        }
        if ($f === 'acl_require') {
            $perm = is_array($body[$i + 4] ?? 0) && $body[$i + 4][0] === T_CONSTANT_ENCAPSED_STRING
                   ? trim($body[$i + 4][1], '\'"') : null;
            if ($perm === null) error($where, 'acl_require() does not have the permission written literally'); else $acl[] = $perm;
        }
    }
    return ['reads' => $reads, 'requires' => $acl, 'api' => $api, 'check' => $check, 'writes' => $writes];
}

/* -------------------------------------------------------------- CHECK */

function verify(array &$ep, array $branches, array $can_check): void {
    $where = "{$ep['where']} {$ep['name']}";
    if (!in_array($ep['name'], $branches, true)) error($where, 'index.php has no case ' . $ep['name']);

    foreach ($ep['reads'] as $j => $c)
        if (!isset($ep['params'][$j]) && !in_array($j, $ep['hidden'], true)) error($where, "reads \$$j but does not describe it");
    foreach ($ep['hidden'] as $j)
        if (!isset($ep['reads'][$j])) error($where, "@mcp_hidden \$$j, but does not read it");
    foreach ($ep['params'] as $j => &$p) {
        $c = $ep['reads'][$j] ?? null;
        if ($c === null) { error($where, "describes \$$j but does not read it"); continue; }
        if (!in_array($c['f'], TYPES[$p['type_']][0], true))
            error($where, "\$$j is described as {$p['type_']} but read with {$c['f']}()");
        /* No reason to write the string length twice, it is taken from the code. */
        if ($p['type_'] === 'string' && $c['len'] !== null) {
            if (isset($p['limits']['maxLength']) && (int)$p['limits']['maxLength'] !== $c['len'])
                error($where, "\$$j: maxLength={$p['limits']['maxLength']}, but the code reads {$c['len']}");
            $p['limits']['maxLength'] = $c['len'];
        }
        foreach (explode(',', $p['limits']['enum'] ?? '') as $e)
            if ($c['len'] !== null && strlen($e) > $c['len']) error($where, "\$$j: value $e does not fit into {$c['len']} bytes");
    }
    unset($p);

    $words = preg_split('/[^A-Za-z0-9_]+/', $ep['acl'], -1, PREG_SPLIT_NO_EMPTY);
    foreach ($ep['requires'] as $perm)
        if (!in_array($perm, $words, true)) error($where, "the code requires permission $perm, @acl says '{$ep['acl']}'");

    if ($ep['mcp'] === 'read' && $ep['writes'] !== '') error($where, "@mcp read, but the body contains {$ep['writes']}");
    if ($ep['mcp'] === 'read' && $ep['checkable'])    error($where, '@mcp_checkable makes no sense for a read');
    $listed = in_array($ep['name'], $can_check, true);
    if ($ep['checkable'] && !$ep['check'])  error($where, '@mcp_checkable, but the body does not call check_only_ok()');
    if ($ep['checkable'] !== $listed)
        error($where, $listed ? 'is in CHECK_ONLY_ENDPOINTS but has no @mcp_checkable' : 'has @mcp_checkable but is not in CHECK_ONLY_ENDPOINTS');
}

/* --------------------------------------------------------------- OUTPUT */

function schema_param(array $p): array {
    $s = TYPES[$p['type_']][1] + ['description' => $p['desc']];
    foreach ($p['limits'] as $k => $v) switch ($k) {
        case 'min':       $s['minimum']   = $v + 0; break;
        case 'max':       $s['maximum']   = $v + 0; break;
        case 'maxLength': $s['maxLength'] = (int)$v; break;
        case 'default':   $s['default']   = is_numeric($v) ? $v + 0 : $v; break;
        case 'enum':      $s['enum']      = explode(',', $v); break;
    }
    return $s;
}
function schema(array $ep): array {
    $vl = array_map('schema_param', $ep['params']);
    $s = ['type' => 'object', 'properties' => $vl ?: new stdClass(), 'additionalProperties' => false];
    $req = array_keys(array_filter($ep['params'], fn($p) => $p['required']));
    if ($req) $s['required'] = $req;
    return $s;
}
function model_description(array $ep, string $layer): string {
    $t = one_line($ep['desc']);
    if ($ep['return'] !== '') $t .= ' Returns: ' . rtrim($ep['return'], '.') . '.';
    if ($ep['acl'] !== 'logged_in') $t .= " Required user permission: {$ep['acl']}.";
    if ($layer === 'show') $t .= ' The user sees the result on screen; you only get a confirmation that it was sent.';
    if ($ep['mcp'] === 'destructive') $t .= ' WARNING: cannot be undone.';
    if ($ep['mcp'] !== 'read')        $t .= ' The user must confirm it first.';
    return $t;
}
function tool(string $layer, array $ep): array {
    $conv = [];
    foreach ($ep['params'] as $j => $p) if (TYPES[$p['type_']][2] !== '') $conv[$j] = TYPES[$p['type_']][2];
    return ['name' => $layer . '_' . $ep['name'], 'description' => model_description($ep, $layer), 'inputSchema' => schema($ep),
            /* Only for the MCP server, not sent to the model. */
            'waggle' => ['layer' => $layer, 'endpoint' => $ep['name'], 'kind' => $ep['mcp'],
                         'title' => rtrim(strtok($ep['desc'], "\n"), '.'),
                         'checkable' => $ep['checkable'], 'wire' => $conv ?: new stdClass()]];
}
function openapi(string $layer, array $eps): array {
    $paths = [];
    foreach ($eps as $ep) {
        $op = ['operationId' => $ep['name'], 'summary' => strtok($ep['desc'], "\n"),
               'description' => one_line($ep['desc']) . " Permission: {$ep['acl']}.",
               'responses' => ['200' => ['description' => $ep['return'] ?: 'OK'],
                               'default' => ['description' => 'Error: {"error": text for the user, "code": HTTP code}']]];
        if ($ep['params']) {
            $s = schema($ep);
            foreach ($ep['params'] as $j => $p) {      // everything goes over the wire as a form
                if (TYPES[$p['type_']][2] === 'bool') $s['properties'][$j] = ['type' => 'string', 'enum' => ['1'], 'description' => $p['desc']];
                if (TYPES[$p['type_']][2] === 'csv')  $s['properties'][$j] = ['type' => 'string', 'pattern' => '^\d+(,\d+)*$', 'description' => $p['desc']];
            }
            $op['requestBody'] = ['required' => isset($s['required']),
                                  'content' => ['application/x-www-form-urlencoded' => ['schema' => $s]]];
        }
        $paths['/?fn=' . $ep['name']] = ['post' => $op];
    }
    return ['openapi' => '3.0.3', 'info' => ['title' => "Waggle — $layer", 'version' => '1'],
            'security' => [['session' => []]], 'paths' => $paths ?: new stdClass(),
            'components' => ['securitySchemes' => ['session' => ['type' => 'apiKey', 'in' => 'header', 'name' => 'X-App-Session']]]];
}

/* -------------------------------------------------------------------------- */

$out_dir = ''; $check_only = false; $layers = [];
foreach (array_slice($argv, 1) as $a) {
    if ($a === '--check') $check_only = true;
    elseif (strncmp($a, '--out=', 6) === 0) $out_dir = rtrim(substr($a, 6), '/');
    elseif (preg_match('/^(data|show):(.+)$/', $a, $m)) $layers[$m[1]] = rtrim($m[2], '/');
    else { fwrite(STDERR, "Unknown argument: $a\n"); exit(2); }
}
if (!$layers || $out_dir === '') { fwrite(STDERR, "Usage: php waggle-describe.php [--check] --out=DIRECTORY data:PATH [show:PATH]\n"); exit(2); }

ksort($layers);      // data first: show is checked against it
$tools = []; $output = []; $readable = []; $unexposed = [];
foreach ($layers as $layer => $path) {
    if (!is_file("$path/index.php")) { fwrite(STDERR, "Missing $path/index.php\n"); exit(2); }
    $index = file_get_contents("$path/index.php");
    preg_match_all('/^\s*case\s+\'([A-Za-z0-9_-]+)\'\s*:/m', $index, $m);
    $branches = $m[1];
    $can_check = [];
    if (preg_match('/const\s+CHECK_ONLY_ENDPOINTS\s*=\s*\[(.*?)\]/s', $index, $m)) {
        preg_match_all('/[\'"]([^\'"]+)[\'"]/', $m[1], $mm);
        $can_check = $mm[1];
    }
    $eps = []; $FUNCS = [];
    $files = array_merge(["$path/index.php"], glob("$path/inc/*.inc"), glob("$path/inc/*.php"));
    /* The library itself is not read: in_str() would find in_str() without a name in it. */
    $files = array_filter($files, fn($f) => !in_array(basename($f), ['io.inc', 'fw.inc'], true));
    foreach ($files as $f) $FUNCS += read_functions($f);
    foreach ($files as $f)
        foreach (read_file($f) as $ep) {
            if (isset($eps[$ep['name']])) error($ep['where'], "endpoint {$ep['name']} is described twice");
            verify($ep, $branches, $can_check);
            $eps[$ep['name']] = $ep;
            if ($layer === 'show' && $ep['mcp'] !== '') {
                /* Writes go only through the data API, where the user confirms them.
                   A screen that wrote something on the way would bypass
                   that confirmation. */
                if ($ep['mcp'] !== 'read') error("{$ep['where']} {$ep['name']}", 'the BFF may only have @mcp read');
                foreach ($ep['api'] as $a)
                    if (isset($layers['data']) && !isset($readable[$a]) && $a !== 'session_check') error("{$ep['where']} {$ep['name']}", "calls $a, which is not @mcp read in the data API");
            }
        }
    foreach (array_diff($can_check, array_keys($eps)) as $j) error('index.php', "$j is in CHECK_ONLY_ENDPOINTS but has no description");
    ksort($eps);
    /* In comments endpoints are named as they are; the model knows them with the prefix. */
    $for_model = array_filter($eps, fn($e) => $e['mcp'] !== '');
    if ($layer === 'data') foreach ($eps as $j => $e) if ($e['mcp'] === 'read') $readable[$j] = true;
    /* For show plain words (books) would be rewritten too; there tools are written with their full name. */
    $prefix  = fn(string $t) => $for_model && $layer === 'data' ? preg_replace('/\b(' . implode('|', array_keys($for_model)) . ')\b/', $layer . '_$1', $t) : $t;
    foreach ($for_model as $ep) {
        $ep['desc']  = $prefix($ep['desc']);
        $ep['return'] = $prefix($ep['return']);
        foreach ($ep['params'] as &$p) $p['desc'] = $prefix($p['desc']);
        unset($p);
        $tools[] = tool($layer, $ep);
    }
    foreach ($branches as $v) if (($eps[$v]['mcp'] ?? '') === '') $unexposed[] = "$layer:$v";
    if ($layer === 'data') $output["openapi-$layer.json"] = openapi($layer, $eps);
}
$output['mcp-tools.json'] = ['tools' => $tools];

if ($ERRORS) { fwrite(STDERR, "\n$ERRORS errors, nothing written.\n"); exit(1); }

$outdated = 0;
foreach ($output as $fname => $data) {
    $text = json_encode($data, JSON_PRETTY_PRINT | JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES) . "\n";
    if ($check_only) {
        if (@file_get_contents("$out_dir/$fname") !== $text) { fwrite(STDERR, "OUTDATED  $out_dir/$fname\n"); $outdated = 1; }
        continue;
    }
    if (!is_dir($out_dir)) mkdir($out_dir, 0755, true);
    if (file_put_contents("$out_dir/$fname", $text) === false) exit(1);
}
foreach ($tools as $t) printf("%-12s %s%s\n", $t['waggle']['kind'], $t['name'], $t['waggle']['checkable'] ? '  (dry run)' : '');
echo "Not available to the agent: ", implode(', ', $unexposed), "\n";
exit($outdated);
