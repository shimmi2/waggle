<?php
/* @var array $args    the filter as the dispatcher built it
   @var string $reader name of the selected reader, filled in by the server

   The checkboxes are drawn from the FILTER, not hard-coded. A fixed
   `checked` is a trap from two sides: on the first visit it claims to
   filter while the query runs unfiltered — and after unticking it comes
   back by itself. */
$f_open    = ($args['open'] ?? '') === '1';
$f_overdue = !empty($args['overdue']);
$f_user    = (int)($args['user'] ?? 0);
$reader    = $reader ?? '';
$carry = http_build_query(['open' => $args['open'] ?? '', 'overdue' => $args['overdue'] ?? '']);
?>
<div class="card mb-4">
  <h5 class="card-header">Rentals</h5>
  <div class="card-body">
    <?php if (!may('see_all_rentals')): ?>
      <div class="alert alert-info" role="alert">You see only your own rentals. The
        <b>server</b> enforces that, not this filter — sending someone else's <code>user</code>
        does not help, the data API overwrites it.</div>
    <?php endif; ?>
    <form data-fw action="#?function=rentals_results" method="post" id="rentals_form">
      <input type="hidden" name="offset" value="0">
      <div class="row g-3 align-items-end">
        <div class="col-auto">
          <div class="form-check">
            <input class="form-check-input" type="checkbox" id="f_open" name="open" value="1"
                   data-fw-submit <?= $f_open ? 'checked' : '' ?>>
            <label class="form-check-label" for="f_open">not returned only</label>
          </div>
          <div class="form-check">
            <input class="form-check-input" type="checkbox" id="f_overdue" name="overdue" value="1"
                   data-fw-submit <?= $f_overdue ? 'checked' : '' ?>>
            <label class="form-check-label" for="f_overdue">overdue only</label>
          </div>
        </div>
        <?php if (may('see_all_rentals')): ?>
          <div class="col-md-4">
            <label class="form-label" for="f_user_name">Reader</label>
            <?php /* The name is read-only and is NOT submitted with the
                     form — the browser does not send disabled elements,
                     and that is right: we filter by id, not by text. */ ?>
            <div class="input-group">
              <input type="text" class="form-control" id="f_user_name" disabled
                     placeholder="anyone" value="<?= esc($reader) ?>">
              <a class="btn btn-outline-primary" href="#?function=reader_pick&<?= esc($carry) ?>"
                 data-fw><i class="bx bx-search"></i></a>
              <?php if ($f_user): ?>
                <a class="btn btn-outline-secondary" title="clear the selection"
                   href="#?function=reader_choose&us_id=0&<?= esc($carry) ?>" data-fw>
                   <i class="bx bx-x"></i></a>
              <?php endif; ?>
            </div>
            <input type="hidden" name="user" id="f_user" value="<?= $f_user ?: '' ?>">
          </div>
        <?php endif; ?>
        <div class="col-auto">
          <button type="submit" class="btn btn-primary btn-sm">Show</button>
        </div>
      </div>
    </form>
  </div>
</div>
<div id="rentals_results"></div>
