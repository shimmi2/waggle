<?php
/* @var string $kind  user | answer | tool | debug | waiting | error
   @var string $html  only for answer; already safe HTML from chat_md()
   @var string $text  for the others; plain text, hence esc() */
if ($kind === 'answer'): ?>
<div class="lib-chat-msg lib-chat-answer"><?= $html ?></div>
<?php else: ?>
<div class="lib-chat-msg lib-chat-<?= esc($kind) ?>"><?= nl2br(esc($text)) ?></div>
<?php endif; ?>
