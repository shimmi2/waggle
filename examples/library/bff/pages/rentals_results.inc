<?php /* @var array $rentals @var int $total @var array $mine @var string $scope @var array $args */ ?>
<?php $ids = $args['ids'] ?? null; if ($ids !== null) echo agent_pick_field('rentals_form', $ids); ?>
<div class="card">
  <h5 class="card-header d-flex align-items-center gap-2">
    <?= esc(plural((int)$total, 'rental', 'rentals')) ?>
    <?php if ($ids !== null) echo agent_pick('rentals'); ?>
    <?php if ($scope === 'own') echo badge('mine only', 'neutral'); ?>
  </h5>
  <?php if (!$rentals): ?>
    <div class="card-body"><div class="alert alert-info mb-0">Nothing here.</div></div>
  <?php else: ?>
  <div class="table-responsive text-nowrap">
    <table class="table table-hover">
      <thead><tr><th>book</th><th>reader</th><th>rented</th><th>due</th>
                 <th>status</th><th class="fw-num">price</th>
                 <?php if (may('rent_books')): ?><th></th><?php endif; ?></tr></thead>
      <tbody class="table-border-bottom-0">
      <?php foreach ($rentals as $r): ?>
        <tr>
          <td><span class="fw-semibold"><?= esc($r['bo_name']) ?></span>
              <br><small class="text-muted"><?= esc($r['bo_author']) ?></small></td>
          <td><?= esc($r['us_name']) ?></td>
          <td><?= fmt_date($r['re_date']) ?></td>
          <td><?= fmt_date($r['re_allowed_return_date']) ?></td>
          <td>
            <?php /* State as a badge, not a row colour. */
            if (!empty($r['returned_at']))   echo badge('returned ' . fmt_date($r['returned_at']), 'ok');
            elseif (!empty($r['is_overdue'])) echo badge('overdue', 'danger');
            else                              echo badge('rented', 'warn'); ?>
          </td>
          <td class="fw-num"><?= esc(money($r['re_price'])) ?></td>
          <?php if (may('rent_books')): ?>
            <td class="fw-num">
              <?php if (empty($r['returned_at'])): ?>
                <a href="#?function=do_return&rental=<?= (int)$r['re_id'] ?><?= $ids !== null ? '&ids=' . esc($ids) : '' ?>" data-fw
                   data-confirm="Record the return of this book?"
                   class="btn btn-sm btn-outline-primary">return</a>
              <?php endif; ?>
            </td>
          <?php endif; ?>
        </tr>
      <?php endforeach; ?>
      </tbody>
    </table>
  </div>
  <div class="card-body pt-0">
    <?= pager('rentals_results', (int)$total, (int)($limit ?? 50), (int)($offset ?? 0),
              ['open' => $args['open'] ?? '', 'overdue' => $args['overdue'] ?? '',
               'user' => $args['user'] ?? 0] + ($ids !== null ? ['ids' => $ids] : [])) ?>
  </div>
  <?php endif; ?>
</div>
