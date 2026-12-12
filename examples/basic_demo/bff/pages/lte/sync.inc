<div class="row"><div class="col-lg-8">
<div class="card card-primary card-outline">
  <div class="card-header">
    <h3 class="card-title"><i class="bi bi-window-stack me-1"></i>Sync between windows</h3>
    <div class="card-tools"><span id="sync_note" class="badge text-bg-secondary">nothing yet</span></div>
  </div>
  <div class="card-body">
    <div class="alert alert-info py-2 small">
      <i class="bi bi-arrow-left-right me-1"></i>
      Open this page <b>in two tabs</b> and move the sliders.
      The server is not involved at all — batches go through <code>BroadcastChannel</code>,
      but have <b>the same format</b> as an API answer.
    </div>

    <?php foreach ([['s1','Brightness','0','100','50'],['s2','Contrast','0','100','30'],
                    ['s3','Volume','0','11','7']] as [$id,$lbl,$min,$max,$val]): ?>
      <label class="form-label mb-1"><?= esc($lbl) ?>:
        <b id="<?= $id ?>_out"><?= esc($val) ?></b></label>
      <input type="range" class="form-range mb-3" id="<?= $id ?>" data-fw-sync
             min="<?= $min ?>" max="<?= $max ?>" value="<?= $val ?>">
    <?php endforeach; ?>

    <label class="form-label mb-1">Note: <b id="t1_out"></b></label>
    <input type="text" class="form-control" id="t1" data-fw-sync placeholder="type and watch the other tab">
  </div>
  <div class="card-footer small text-secondary">
    One slider move = a batch of two library commands:
    <code>value</code> for the slider and <code>text</code> for the label. On top of that
    the project broadcasts its own <code>sync_note</code> operation, which tells from
    <code>ctx.origin</code> whether the change came from this window or another —
    and which it had to allow in <code>access.broadcast</code>.
  </div>
</div>
</div></div>
