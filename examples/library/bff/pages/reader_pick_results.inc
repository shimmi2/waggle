<?php
/* @var array $readers  us_id + us_name, nothing more
   @var int $total @var int $limit @var int $offset
   @var array $args  the rentals filter, so the pick does not drop it
   @var string $q

   The "Pick" link carries the rentals filter along. If it did not, picking
   a reader would drop the "not returned only" tick and the table under
   the overlay would be redrawn differently from how it looked before. */
$carry = http_build_query([
    'open'    => $args['open']    ?? '',
    'overdue' => $args['overdue'] ?? '',
]);
?>
<?php if (!$readers): ?>
  <div class="alert alert-info mb-0">Nobody like that here. Try another name.</div>
<?php else: ?>
<p class="text-muted small"><?= esc(plural((int)$total, 'reader', 'readers')) ?><?php
   if ((int)$total > (int)$limit) echo ', showing ' . count($readers); ?></p>
<div class="table-responsive text-nowrap">
  <table class="table table-sm table-hover">
    <thead><tr><th>name</th><th class="fw-num">id</th><th></th></tr></thead>
    <tbody class="table-border-bottom-0">
    <?php foreach ($readers as $r): ?>
      <tr>
        <td class="fw-semibold"><?= esc($r['us_name']) ?></td>
        <td class="fw-num text-muted"><small><?= (int)$r['us_id'] ?></small></td>
        <td class="fw-num"><a class="btn btn-sm btn-primary"
           href="#?function=reader_choose&us_id=<?= (int)$r['us_id'] ?>&<?= esc($carry) ?>"
           data-fw>Pick</a></td>
      </tr>
    <?php endforeach; ?>
    </tbody>
  </table>
</div>
<?php /* Paging targets reader_pick_results, i.e. the same div inside the
         overlay — the overlay stays open and only the table is redrawn. */ ?>
<?= pager('reader_pick_results', (int)$total, (int)$limit, (int)$offset,
          ['q' => $q, 'open' => $args['open'] ?? '', 'overdue' => $args['overdue'] ?? '']) ?>
<?php endif; ?>
