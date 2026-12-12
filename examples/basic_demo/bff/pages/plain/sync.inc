<div class="card">
  <h2>Sync between windows <span id="sync_note" class="badge">nothing yet</span></h2>
  <p>Open this page <b>in two tabs</b> and move the sliders.
     The server is not involved at all — batches go through <code>BroadcastChannel</code>,
     but have the same format as an API answer.</p>

  <?php foreach ([['s1','Brightness',0,100,50],['s2','Contrast',0,100,30],['s3','Volume',0,11,7]] as [$id,$lbl,$min,$max,$val]): ?>
    <label for="<?= $id ?>"><?= esc($lbl) ?>: <b id="<?= $id ?>_out"><?= $val ?></b></label>
    <input type="range" id="<?= $id ?>" data-fw-sync min="<?= $min ?>" max="<?= $max ?>" value="<?= $val ?>">
  <?php endforeach; ?>

  <label for="t1">Note: <b id="t1_out"></b></label>
  <input type="text" id="t1" data-fw-sync placeholder="type and watch the other tab">
</div>
