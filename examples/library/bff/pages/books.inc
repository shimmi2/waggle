<?php
/* @var array $genres @var array $args  the filter as the dispatcher built it

   The filter and the results are two separate divs. The filter then
   stays in place, focus included, and only the table below is redrawn.

   The values are prefilled, because this screen can be reached with a
   ready filter too — by clicking a genre, for example, or from the agent. */
$f_q     = $args['q'];
$f_genre = $args['genre'];
$f_order = $args['order'];
$f_avail = $args['available'] === '1';
$orders  = (isset($args['ids']) ? ['' => 'by selection'] : [])
         + ['name' => 'by title', 'author' => 'by author', 'year' => 'newest',
            'price' => 'most expensive', 'popular' => 'most rented'];
?>
<div class="card mb-4">
  <h5 class="card-header">Catalogue</h5>
  <div class="card-body">
    <form data-fw action="#?function=books_results" method="post" id="books_form">
      <input type="hidden" name="offset" value="0">
      <div class="row g-3 align-items-end">
        <div class="col-md-4">
          <label class="form-label" for="f_q">Search</label>
          <input type="text" class="form-control" id="f_q" name="q"
                 placeholder="title or author" value="<?= esc($f_q) ?>">
        </div>
        <div class="col-md-3">
          <label class="form-label" for="f_genre">Genre</label>
          <!-- data-fw-submit submits the form on change. That works because
               only #books_results is redrawn. -->
          <select class="form-select" id="f_genre" name="genre" data-fw-submit>
            <option value="0">— all —</option>
            <?php foreach ($genres as $g): ?>
              <option value="<?= (int)$g['ge_id'] ?>"
                <?= $f_genre === (int)$g['ge_id'] ? 'selected' : '' ?>><?= esc($g['ge_name']) ?></option>
            <?php endforeach; ?>
          </select>
        </div>
        <div class="col-md-3">
          <label class="form-label" for="f_order">Sort</label>
          <select class="form-select" id="f_order" name="order" data-fw-submit>
            <?php foreach ($orders as $k => $v): ?>
              <option value="<?= $k ?>" <?= $f_order === $k ? 'selected' : '' ?>><?= $v ?></option>
            <?php endforeach; ?>
          </select>
        </div>
        <div class="col-md-2">
          <div class="form-check mb-2">
            <input class="form-check-input" type="checkbox" id="f_avail" name="available"
                   value="1" data-fw-submit <?= $f_avail ? 'checked' : '' ?>>
            <label class="form-check-label" for="f_avail">available only</label>
          </div>
          <!-- type="submit" is the default, but Enter in the text field
               relies precisely on a submit button BEING here. -->
          <button type="submit" class="btn btn-primary btn-sm w-100">Search</button>
        </div>
      </div>
    </form>
  </div>
</div>
<div id="books_results"></div>
