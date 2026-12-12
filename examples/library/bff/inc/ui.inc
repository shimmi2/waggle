<?php
/* =====================================================================
 *  ui.inc — helpers for assembling fragments
 *
 *  HTML is made here, so escaping happens here too. The rule from
 *  chapter 10 applies: validate and type on input, escape on OUTPUT by
 *  target. Nothing goes into HTML without esc().
 * ===================================================================== */

/* esc() lives in io.inc — both layers escape the same way, and two
   copies of the same thing would drift apart sooner or later. */

/* A fragment from a file. The same idea as render() in the framework:
   variables are passed in an array, not through globals, so the template
   shows what it works with. */
function frag(string $name, array $vars = []): string {
    $f = __DIR__ . '/../pages/' . $name . '.inc';
    if (!is_file($f)) return '<p class="err">Missing fragment ' . esc($name) . '</p>';
    extract($vars, EXTR_SKIP);
    ob_start();
    require $f;
    return (string)ob_get_clean();
}

/* Money. The sample data are in Czech crowns. Not money_format() — it
   disappeared in PHP 8. */
function money($v): string {
    return number_format((float)$v, 2, '.', ',') . ' CZK';
}

/* A date without the time, when we do not need it. */
function fmt_date(?string $d): string {
    if (!$d || $d === '0000-00-00') return '—';
    $t = strtotime($d);
    return $t ? date('j M Y', $t) : esc($d);
}

/* A count with the right noun. Without it there is "1 books" everywhere. */
function plural(int $n, string $one, string $many): string {
    return $n === 1 ? "$n $one" : "$n $many";
}

/* A badge. State is shown with a badge, not by colouring the whole row —
   a coloured row reads badly in a longer table, and with two states side
   by side you cannot tell which is which. */
function badge(string $text, string $kind = 'neutral'): string {
    /* Sneat uses "label" variants — muted background, readable text. The
       map is here so fragments write the meaning ("danger"), not the
       class: when the template is swapped again, one place changes. */
    static $map = ['ok' => 'bg-label-success', 'warn' => 'bg-label-warning',
                   'danger' => 'bg-label-danger', 'neutral' => 'bg-label-secondary'];
    $cls = $map[$kind] ?? $map['neutral'];
    return '<span class="badge ' . $cls . '">' . esc($text) . '</span>';
}

/* A selection the agent showed (docs/20). Without the badge a person
   would not understand why the catalogue shows three books; the cross
   leads to the whole screen.

   The second half is a field that carries the selection with the filter
   form. The form is not redrawn, so the field lies by the results and
   joins the form through the form attribute: it disappears by itself as
   soon as results without a selection arrive. */
function agent_pick(string $fn): string {
    return '<span class="badge bg-label-primary">agent selection <a href="#?function=' . rawurlencode($fn)
         . '" data-fw title="Clear the selection and show everything"><i class="bx bx-x"></i></a></span>';
}
function agent_pick_field(string $form, string $ids): string {
    return '<input type="hidden" name="ids" form="' . esc($form) . '" value="' . esc($ids) . '">';
}

/* Paging. Returns nothing when everything fits on one page. */
function pager(string $fn, int $total, int $limit, int $offset, array $params = []): string {
    if ($total <= $limit) return '';
    $pages = (int)ceil($total / $limit);
    $current  = (int)floor($offset / $limit) + 1;
    $q = function (int $off) use ($fn, $params) {
        $p = $params + ['offset' => $off];
        return '#?function=' . rawurlencode($fn) . '&' . http_build_query($p);
    };
    $h = '<nav class="mt-3"><ul class="pagination pagination-sm mb-0 justify-content-center">';
    $h .= $current > 1
        ? '<li class="page-item"><a class="page-link" href="' . esc($q($offset - $limit))
          . '" data-fw><i class="bx bx-chevron-left"></i></a></li>'
        : '<li class="page-item disabled"><span class="page-link"><i class="bx bx-chevron-left"></i></span></li>';
    $h .= '<li class="page-item active"><span class="page-link">' . $current . ' / ' . $pages . '</span></li>';
    $h .= $current < $pages
        ? '<li class="page-item"><a class="page-link" href="' . esc($q($offset + $limit))
          . '" data-fw><i class="bx bx-chevron-right"></i></a></li>'
        : '<li class="page-item disabled"><span class="page-link"><i class="bx bx-chevron-right"></i></span></li>';
    return $h . '</ul></nav>';
}
