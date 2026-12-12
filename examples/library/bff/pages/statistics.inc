<?php /* @var array $monthly @var array $genres @var array $top_books
         @var array $top_readers @var array $duration

         Five overviews, each from its own data API call. The BFF reports
         progress between them, so the API need not know anything about
         the browser. */
$max = fn(array $rows, string $k) => max(1, ...array_map(fn($r) => (float)$r[$k], $rows ?: [[$k => 1]]));
?>
<div class="card mb-4">
  <div class="card-body">
    <h5 class="mb-1">Statistics</h5>
    <p class="text-muted mb-0">Five overviews, five data API calls. The progress bar
       between them is not decoration — every percent means a finished part.</p>
  </div>
</div>

<div class="card mb-4">
  <h5 class="card-header">Rentals by month</h5>
  <div class="card-body">
    <?php $m = array_slice($monthly, 0, 24); $mx = $max($m, 'n'); ?>
    <div class="fw-bars">
      <?php foreach (array_reverse($m) as $r): ?>
        <div class="fw-bar" title="<?= (int)$r['y'] ?>/<?= (int)$r['m'] ?>: <?= (int)$r['n'] ?>">
          <span style="height:<?= (int)round((int)$r['n'] / $mx * 100) ?>%"></span>
          <em><?= (int)$r['m'] ?></em>
        </div>
      <?php endforeach; ?>
    </div>
  </div>
</div>

<div class="row g-4 mb-4">
  <div class="col-lg-6">
    <div class="card h-100">
      <h5 class="card-header">By genre</h5>
      <div class="table-responsive text-nowrap">
        <table class="table table-sm">
          <thead><tr><th>genre</th><th class="fw-num">rentals</th><th class="fw-num">revenue</th></tr></thead>
          <tbody class="table-border-bottom-0">
          <?php foreach ($genres as $r): ?>
            <tr><td><?= esc($r['ge_name']) ?></td>
                <td class="fw-num"><?= (int)$r['n'] ?></td>
                <td class="fw-num"><?= esc(money($r['v'])) ?></td></tr>
          <?php endforeach; ?>
          </tbody>
        </table>
      </div>
    </div>
  </div>
  <div class="col-lg-6">
    <div class="card h-100">
      <h5 class="card-header">Holding time by year</h5>
      <div class="table-responsive text-nowrap">
        <table class="table table-sm">
          <thead><tr><th>year</th><th class="fw-num">average</th><th class="fw-num">longest</th></tr></thead>
          <tbody class="table-border-bottom-0">
          <?php foreach (array_slice($duration, 0, 10) as $r): ?>
            <tr><td><?= (int)$r['y'] ?></td>
                <td class="fw-num"><?= esc($r['days_avg']) ?> days</td>
                <td class="fw-num"><?= (int)$r['days_max'] ?> days</td></tr>
          <?php endforeach; ?>
          </tbody>
        </table>
      </div>
    </div>
  </div>
</div>

<div class="row g-4">
  <div class="col-lg-6">
    <div class="card h-100">
      <h5 class="card-header">Most rented</h5>
      <div class="table-responsive text-nowrap">
        <table class="table table-sm">
          <thead><tr><th>book</th><th class="fw-num">×</th></tr></thead>
          <tbody class="table-border-bottom-0">
          <?php foreach (array_slice($top_books, 0, 10) as $r): ?>
            <tr><td><?= esc($r['bo_name']) ?><br>
                    <small class="text-muted"><?= esc($r['bo_author']) ?></small></td>
                <td class="fw-num"><?= (int)$r['n'] ?></td></tr>
          <?php endforeach; ?>
          </tbody>
        </table>
      </div>
    </div>
  </div>
  <div class="col-lg-6">
    <div class="card h-100">
      <h5 class="card-header">Most active readers</h5>
      <div class="table-responsive text-nowrap">
        <table class="table table-sm">
          <thead><tr><th>reader</th><th class="fw-num">×</th><th class="fw-num">paid</th></tr></thead>
          <tbody class="table-border-bottom-0">
          <?php foreach (array_slice($top_readers, 0, 10) as $r): ?>
            <tr><td><?= esc($r['us_name']) ?></td>
                <td class="fw-num"><?= (int)$r['n'] ?></td>
                <td class="fw-num"><?= esc(money($r['v'])) ?></td></tr>
          <?php endforeach; ?>
          </tbody>
        </table>
      </div>
    </div>
  </div>
</div>
