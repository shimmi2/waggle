<?php
/* @var array $books @var int $total @var int $limit @var int $offset @var array $args

   total matches the whole filter, including "available only". */
$only_av = !empty($args['available']);
/* The filter travels with EVERY link that leads to a dialog. This
   fragment is the only place that knows its current form — the header
   with the filter is not redrawn after a change and would carry a state
   that no longer applies. */
$filter = ['q' => $args['q'] ?? '', 'genre' => $args['genre'] ?? 0,
           'available' => $args['available'] ?? '', 'order' => $args['order'] ?? '',
           'offset' => $args['offset'] ?? 0];
if (isset($args['ids'])) $filter['ids'] = $args['ids'];
$qf = http_build_query($filter);
$popular = isset($books[0]['bo_rentals']);
$manages = may('manage_books');
?>
<?php if (isset($args['ids'])) echo agent_pick_field('books_form', $args['ids']); ?>
<div class="card">
  <div class="card-header d-flex justify-content-between align-items-center">
    <h5 class="mb-0"><?= esc(plural((int)$total, 'book', 'books')) ?><?php
        echo isset($args['ids']) ? ' ' . agent_pick('books') : ' in the catalogue';
        if ($only_av && $books) echo ', available only'; ?></h5>
    <?php /* Drawing is not authorisation: whoever forges the button gets
             403 from the data API. */
    if ($manages): ?>
      <a class="btn btn-primary btn-sm" href="#?function=book_form&<?= esc($qf) ?>" data-fw>
        <i class="bx bx-plus me-1"></i>Add a book</a>
    <?php endif; ?>
  </div>

  <?php if (!$books && $only_av): ?>
    <div class="card-body"><div class="alert alert-info mb-0">
      Nothing available here. Try turning off "available only".</div></div>
  <?php elseif (!$books): ?>
    <div class="card-body"><div class="alert alert-info mb-0">
      We have nothing like that. Try another filter.</div></div>
  <?php else: ?>
  <div class="table-responsive text-nowrap">
    <table class="table table-hover">
      <thead><tr><th>title</th><th>author</th><th>genre</th><th class="fw-num">year</th>
                 <?php if ($popular): ?><th class="fw-num">rentals</th><?php endif; ?><th class="fw-num">availability</th><th class="fw-num">price</th>
                 <?php if ($manages): ?><th></th><?php endif; ?></tr></thead>
      <tbody class="table-border-bottom-0">
      <?php foreach ($books as $b):
          $av = (int)$b['bo_available']; $copies = (int)$b['bo_count']; ?>
        <tr>
          <td><a href="#?function=book_detail&bo_id=<?= (int)$b['bo_id'] ?>&<?= esc($qf) ?>"
                 data-fw class="fw-semibold"><?= esc($b['bo_name']) ?></a></td>
          <td><?= esc($b['bo_author']) ?></td>
          <td class="text-muted"><?= esc($b['ge_name'] ?? '—') ?></td>
          <td class="fw-num"><?= $b['bo_year'] ? (int)$b['bo_year'] : '—' ?></td>
          <?php if ($popular): ?><td class="fw-num"><?= (int)$b['bo_rentals'] ?></td><?php endif; ?>
          <td class="fw-num">
            <?php /* State as a badge, not a row colour — a coloured row
                     reads badly in a long table. */
            if ($av <= 0)      echo badge('all rented', 'danger');
            elseif ($av === 1) echo badge('last copy', 'warn');
            else               echo badge($av . ' of ' . $copies, 'ok'); ?>
          </td>
          <td class="fw-num"><?= esc(money($b['bo_price'])) ?></td>
          <?php if ($manages): ?>
            <td class="fw-num"><a class="btn btn-icon btn-sm btn-outline-secondary"
               href="#?function=book_form&bo_id=<?= (int)$b['bo_id'] ?>&<?= esc($qf) ?>"
               data-fw title="Edit"><i class="bx bx-edit"></i></a></td>
          <?php endif; ?>
        </tr>
      <?php endforeach; ?>
      </tbody>
    </table>
  </div>
  <div class="card-body pt-0">
    <?= pager('books_results', (int)$total, (int)$limit, (int)$offset,
              array_diff_key($filter, ['offset' => 1])) ?>
  </div>
  <?php endif; ?>
</div>
