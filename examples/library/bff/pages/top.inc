<?php
/* The top bar: who is logged in and what they have out. Redrawn only
   when one of those numbers changes — typically after a rent or return.

   UNSAFE_DEMO is the red badge set by the installer when it found the
   layers are not separated. Do not turn it off in the configuration —
   that does not make the problem go away, only the information about it. */
$m = me();
if ($m === null): ?>
  <ul class="navbar-nav flex-row align-items-center ms-auto">
    <li class="nav-item text-muted small me-3">not logged in</li>
    <?php if (UNSAFE_DEMO): ?>
      <li class="nav-item"><span class="badge bg-label-danger">UNSAFE DEMO INSTALLATION</span></li>
    <?php endif; ?>
  </ul>
<?php return; endif;

/* One call, and only for the summary — hence limit 1. The rentals screen
   fetches rental data itself. */
$mine = api_call('rentals_list', ['open' => '1', 'limit' => 1])['mine'] ?? [];
$open    = (int)($mine['open_count'] ?? 0);
$overdue = (int)($mine['overdue_count'] ?? 0);
$next    = $mine['next_due'] ?? null;
?>
<ul class="navbar-nav flex-row align-items-center ms-auto gap-3">
  <?php if (UNSAFE_DEMO): ?>
    <li class="nav-item d-none d-md-block">
      <span class="badge bg-label-danger">UNSAFE DEMO INSTALLATION</span></li>
  <?php endif; ?>
  <?php if ($open): ?>
    <li class="nav-item small text-muted">
      rented <span class="fw-semibold text-body"><?= $open ?></span></li>
    <?php if ($next): ?>
      <li class="nav-item small text-muted d-none d-sm-block">
        next due <span class="fw-semibold text-body"><?= fmt_date($next) ?></span></li>
    <?php endif; ?>
    <?php if ($overdue): ?>
      <li class="nav-item"><?= badge($overdue . ' overdue', 'danger') ?></li>
    <?php endif; ?>
  <?php else: ?>
    <li class="nav-item small text-muted">nothing rented</li>
  <?php endif; ?>
  <li class="nav-item d-flex align-items-center">
    <i class="bx bx-user-circle fs-4 me-1 text-muted"></i>
    <span class="fw-semibold"><?= esc($m['us_name']) ?></span>
  </li>
</ul>
