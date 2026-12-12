<div class="row"><div class="col-md-6">
<div class="card card-info card-outline">
  <div class="card-header"><h3 class="card-title">Server time</h3></div>
  <div class="card-body">
    <p>A generated page <code>page_time.inc</code> — the same shortcut, but the file
       is included, so it can compute.</p>
    <table class="table table-sm mb-0">
      <tr><th style="width:40%">Date and time</th><td><?= esc(date('Y-m-d H:i:s')) ?></td></tr>
      <tr><th>PHP</th><td><?= esc(PHP_VERSION) ?></td></tr>
      <tr><th>Unix time</th><td><?= time() ?></td></tr>
    </table>
  </div>
</div></div></div>
