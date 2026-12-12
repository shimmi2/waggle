<?php
/* Agent test, development only — see inc/agent_mock.inc. */
$r = function (string $what, string $unlock, string $label, string $expect) {
    printf('<tr><td><a href="#?function=agent_mock&amp;what=%s" data-fw-agent="%s" class="btn btn-sm btn-primary text-nowrap">%s</a></td><td>%s</td></tr>',
           esc($what), esc($unlock), esc($label), esc($expect));
};
?>
<div class="card mb-4"><div class="card-body">
<h5>Agent — test</h5>
<p>The buttons play the model, everything else is real: the MCP server, push,
confirmation and writes. <b>What you approve in the red dialog really happens.</b></p>
<table class="table">
<thead><tr><th>Try</th><th>What should happen</th></tr></thead><tbody>
<?php
$r('draw',   '0', 'Drawing with a question', 'A green dialog at the bottom right. OK shows five books in the catalogue with the "agent selection" badge.');
$r('draw',   '1', 'Drawing from the chat',   'The user has just asked in the chat, so they asked for the drawing themselves: the catalogue shows right away.');
$r('later',  '1', 'From the chat, in 6 seconds', 'The 6 seconds are deliberate, instead of the agent thinking. Click nothing: it shows without a question. Click elsewhere in the menu meanwhile: it asks, so it does not redraw your work in progress.');
$r('steps',  '1', 'Two steps',               'A red dialog, even though drawing is unlocked. One OK really rents you two books; return them under Rentals.');
$r('fail',   '1', 'A step that does not pass', 'No dialog: the dry run rejects it and only the agent gets the error.');
$r('html',   '1', 'HTML in the text',        'The tags show as text, no alert pops up. Choose Reject, OK would rent a book.');
$r('status', '0', 'What the agent knows',    'Shows below how the last requests ended: results, errors, reasons for rejection.');
?>
</tbody></table>
<p class="mb-0">Also try <b>F5 with a dialog open</b>: it should appear again. And a second tab:
the dialog may only show in the one where you clicked.</p>
</div></div>
<div class="card"><div class="card-body" id="agent_status"><span class="text-muted">What the agent knows</span></div></div>
