<?php /* @var array $genres */ ?>
<div class="card">
  <h5 class="card-header">Genres</h5>
  <div class="table-responsive text-nowrap">
    <table class="table table-hover">
      <thead><tr><th>genre</th><th>description</th><th class="fw-num">books</th></tr></thead>
      <tbody class="table-border-bottom-0">
      <?php foreach ($genres as $g): ?>
        <tr>
          <td><a href="#?function=books&genre=<?= (int)$g['ge_id'] ?>" data-fw
                 class="fw-semibold"><?= esc($g['ge_name']) ?></a></td>
          <td class="text-muted"><?= esc($g['ge_description']) ?></td>
          <td class="fw-num"><?= (int)($g['ge_books'] ?? 0) ?></td>
        </tr>
      <?php endforeach; ?>
      </tbody>
    </table>
  </div>
  <div class="card-body pt-0">
    <p class="text-muted small mb-0">Clicking a genre opens the catalogue with the filter set —
       the whole screen, not just the table, because that filter belongs nowhere but the catalogue.</p>
  </div>
</div>
