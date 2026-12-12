<?php
/* @var array $book  values to prefill (defaults for a new book)
   @var array $genres
   @var string $op   'insert' or 'update'
   @var string|null $err
   @var array $filter state of the catalogue filter

   ONE fragment for editing and adding. Two would drift apart — in a
   month a field would be added to one and not the other.

   An error from the backend is drawn BACK here, with everything the user
   typed. That is why field values always come from $book, not from the
   database. */
$b     = $book;
$isNew = ($op === 'insert');
$years = (int)date('Y') + 1;
?>
<div class="fw-overlay" data-fw-esc="overlay">
  <!-- The form IS the box. If it were inside, it would become the only
       flex child and the header and footer would stop holding their place.

       data-busy belongs on the FORM, not on the button: on submit
       busyWhile() gets exactly the form. The target must be overlay,
       otherwise the catalogue under the dialog would blur, not the
       dialog itself. -->
  <form data-fw action="#?function=do_book_save" method="post"
        data-busy="Saving…" data-busy-sel="overlay" class="fw-overlay-box">
      <div class="fw-overlay-head">
        <h5 class="mb-0"><?= $isNew ? 'New book' : 'Edit book' ?></h5>
      </div>

      <div class="fw-overlay-body">
        <?php if (!empty($err)): ?>
          <div class="alert alert-danger" role="alert"><?= esc($err) ?></div>
        <?php endif; ?>

        <!-- We state the intent explicitly. If it were decided by the
             presence of bo_id, a lost id would silently create a duplicate. -->
        <input type="hidden" name="op"    value="<?= esc($op) ?>">
        <input type="hidden" name="bo_id" value="<?= $isNew ? 0 : (int)$b['bo_id'] ?>">
        <?php /* The filter state travels with the form, so the same list
                 is redrawn after saving. */
        foreach ($filter as $k => $v): ?>
          <input type="hidden" name="<?= esc($k) ?>" value="<?= esc((string)$v) ?>">
        <?php endforeach; ?>

        <div class="mb-3">
          <label class="form-label" for="bo_name">Title <span class="text-danger">*</span></label>
          <input type="text" class="form-control" id="bo_name" name="bo_name"
                 maxlength="255" required autofocus value="<?= esc($b['bo_name']) ?>">
        </div>
        <div class="mb-3">
          <label class="form-label" for="bo_author">Author</label>
          <input type="text" class="form-control" id="bo_author" name="bo_author"
                 maxlength="128" value="<?= esc($b['bo_author']) ?>">
        </div>
        <div class="row">
          <div class="col-sm-7 mb-3">
            <label class="form-label" for="bo_genre">Genre</label>
            <select class="form-select" id="bo_genre" name="bo_genre">
              <option value="0">— no genre —</option>
              <?php foreach ($genres as $g): ?>
                <option value="<?= (int)$g['ge_id'] ?>"
                  <?= (int)$b['bo_genre'] === (int)$g['ge_id'] ? 'selected' : '' ?>>
                  <?= esc($g['ge_name']) ?></option>
              <?php endforeach; ?>
            </select>
          </div>
          <div class="col-sm-5 mb-3">
            <label class="form-label" for="bo_year">Year published</label>
            <input type="number" class="form-control" id="bo_year" name="bo_year"
                   min="1" max="<?= $years ?>" value="<?= (int)$b['bo_year'] ?: '' ?>">
          </div>
        </div>
        <div class="row">
          <div class="col-sm-6 mb-3">
            <label class="form-label" for="bo_count">Copies in the library</label>
            <input type="number" class="form-control" id="bo_count" name="bo_count"
                   min="0" max="9999" value="<?= (int)$b['bo_count'] ?>">
          </div>
          <div class="col-sm-6 mb-3">
            <label class="form-label" for="bo_price">Price (CZK)</label>
            <input type="number" class="form-control" id="bo_price" name="bo_price"
                   min="0" step="0.01" value="<?= esc(number_format((float)$b['bo_price'], 2, '.', '')) ?>">
          </div>
        </div>
        <div class="mb-0">
          <label class="form-label" for="bo_description">Description</label>
          <textarea class="form-control" id="bo_description" name="bo_description"
                    rows="4" maxlength="4000"><?= esc($b['bo_description']) ?></textarea>
        </div>
    </div>

    <div class="fw-overlay-foot">
      <button type="button" class="btn btn-outline-secondary" data-fw-clear="overlay">Cancel</button>
      <button type="submit" class="btn btn-primary"><?= $isNew ? 'Create' : 'Save' ?></button>
    </div>
  </form>
</div>
