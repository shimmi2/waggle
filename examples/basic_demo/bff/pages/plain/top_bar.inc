<?php if ($user === null): ?>
  <b>You are not logged in</b>
<?php else: ?>
  Logged in as <b><?= esc($user['name']) ?></b>
  — <a href="#?function=do_logout" data-fw>log out</a>
<?php endif; ?>
