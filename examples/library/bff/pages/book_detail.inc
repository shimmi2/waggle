<?php
/* @var array $book  @var array $filter  state of the catalogue filter

   Drawn into the overlay window. Closing is client state, not app
   state — hence data-fw-clear and no trip to the server.

   It is not a Bootstrap .modal: that needs JavaScript telling it
   show/hide, and the dialog state would move to the client. It looks
   the same, the server controls it. */
$b = $book; $av = (int)$b['bo_available'];
$qf = http_build_query($filter);
?>
<div class="fw-overlay" data-fw-esc="overlay">
  <div class="fw-overlay-box">
    <div class="fw-overlay-head">
      <h5 class="mb-1"><?= esc($b['bo_name']) ?></h5>
      <div class="text-muted small"><?= esc($b['bo_author']) ?><?= $b['bo_year'] ? ', ' . (int)$b['bo_year'] : '' ?>
        &middot; <?= esc($b['ge_name'] ?? 'no genre') ?></div>
    </div>
    <div class="fw-overlay-body">
      <?php if (!empty($b['bo_description'])): ?>
        <p><?= esc($b['bo_description']) ?></p>
      <?php endif; ?>
      <dl class="row mb-0">
        <dt class="col-5 fw-normal text-muted">copies in the library</dt>
        <dd class="col-7"><?= (int)$b['bo_count'] ?></dd>
        <dt class="col-5 fw-normal text-muted">available now</dt>
        <dd class="col-7"><?= $av > 0 ? $av : badge('all rented', 'danger') ?></dd>
        <dt class="col-5 fw-normal text-muted">price</dt>
        <dd class="col-7 mb-0"><?= esc(money($b['bo_price'])) ?></dd>
      </dl>
      <?php if (may('rent_books') && $av > 0): ?>
        <p class="text-muted small mt-3 mb-0">Staff can rent it out on the rentals screen.</p>
      <?php endif; ?>
    </div>
    <div class="fw-overlay-foot">
      <button type="button" class="btn btn-outline-secondary" data-fw-clear="overlay">Close</button>
      <?php /* Editing redraws the same overlay, so dialogs do not stack. */
      if (may('manage_books')): ?>
        <a class="btn btn-primary"
           href="#?function=book_form&bo_id=<?= (int)$b['bo_id'] ?>&<?= esc($qf) ?>" data-fw>Edit</a>
      <?php endif; ?>
    </div>
  </div>
</div>
