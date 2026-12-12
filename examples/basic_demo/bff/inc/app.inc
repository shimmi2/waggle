<?php
/* app.inc — helper functions of the PROJECT, not the framework.
   The framework deliberately handles neither templates nor escaping for
   the target context. */

/* Escaping into HTML. The only right place is here, on output.
   esc() lives in io.inc — both layers escape the same way, and two
   copies of the same thing would drift apart sooner or later. */

/* Renders an .inc file into a string. It gets the variables as locals. */
function render(string $file, array $vars = []): string {
    if (!is_file($file)) return '<p class="err">Missing template ' . esc(basename($file)) . '</p>';
    extract($vars, EXTR_SKIP);
    ob_start();
    require $file;
    return (string)ob_get_clean();
}

/* Progress bar commands. Shared by the streaming endpoint and the push
   worker, and independent of the skin — both fragment sets use the same ids. */

function progress_cmds(int $pct): array {
    return [
        ['op' => 'attr', 'sel' => '#pb', 'name' => 'style',         'value' => "width: $pct%"],
        ['op' => 'attr', 'sel' => '#pb', 'name' => 'aria-valuenow', 'value' => (string)$pct],
        ['op' => 'html', 'sel' => '#pb_pct', 'content' => $pct . ' %'],
    ];
}

function progress_done(string $btn, string $how): array {
    return [
        ['op' => 'class', 'sel' => '#pb', 'remove' => ['progress-bar-animated'], 'add' => ['bg-success']],
        ['op' => 'class', 'sel' => $btn, 'remove' => ['disabled']],
        ['op' => 'html',  'sel' => '#pb_note',
         'content' => 'Done at ' . esc(date('H:i:s')) . ' — delivered ' . esc($how)],
    ];
}
