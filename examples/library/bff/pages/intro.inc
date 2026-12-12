<?php
$tiles = [
    ['books',   'bx-book',            'Catalogue',  'Search through sixty books, filter by genre and availability.'],
    ['rentals', 'bx-transfer',        'Rentals',    'Who has what, what is overdue, returning with one click.'],
    ['genres',  'bx-collection',      'Genres',     'The list the catalogue filter is built on.'],
];
if (may('see_statistics'))
    $tiles[] = ['statistics', 'bx-bar-chart-alt-2', 'Statistics', 'Five queries, progress through push.'];
if (may('manage_users'))
    $tiles[] = ['users', 'bx-user', 'Users', 'Staff and readers, they differ only in permissions.'];
?>
<div class="row g-4">
  <?php foreach ($tiles as [$fn, $icon, $title, $desc]): ?>
    <div class="col-md-6 col-xl-4">
      <a href="#?function=<?= esc($fn) ?>" data-fw class="card h-100 text-decoration-none">
        <div class="card-body">
          <div class="d-flex align-items-center mb-2">
            <span class="badge bg-label-primary p-2 me-2 rounded"><i class="bx <?= esc($icon) ?> fs-5"></i></span>
            <h5 class="mb-0"><?= esc($title) ?></h5>
          </div>
          <p class="text-muted mb-0 small"><?= esc($desc) ?></p>
        </div>
      </a>
    </div>
  <?php endforeach; ?>
</div>
