<?php
/* @var array $args  the rentals filter, carried back along
   @var string $q    what is currently in the search

   The filter and the results are two divs even inside the overlay: when
   searching only the table is redrawn and the field keeps the focus. */
$carry = ['open' => $args['open'] ?? '', 'overdue' => $args['overdue'] ?? ''];
?>
<div class="fw-overlay" data-fw-esc="overlay">
  <div class="fw-overlay-box">
    <div class="fw-overlay-head">
      <h5 class="mb-0">Pick a reader</h5>
    </div>
    <div class="fw-overlay-body">
      <form data-fw action="#?function=reader_pick_results" method="post" class="mb-3">
        <?php foreach ($carry as $k => $v): ?>
          <input type="hidden" name="<?= esc($k) ?>" value="<?= esc((string)$v) ?>">
        <?php endforeach; ?>
        <div class="input-group">
          <input type="text" class="form-control" name="q" value="<?= esc($q) ?>"
                 placeholder="name or login name" autofocus>
          <button type="submit" class="btn btn-outline-primary"><i class="bx bx-search"></i></button>
        </div>
      </form>
      <div id="reader_pick_results"></div>
    </div>
    <div class="fw-overlay-foot">
      <button type="button" class="btn btn-outline-secondary" data-fw-clear="overlay">Cancel</button>
    </div>
  </div>
</div>
