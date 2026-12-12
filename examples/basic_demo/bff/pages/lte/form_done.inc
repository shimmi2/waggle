<div class="row"><div class="col-md-7">
<div class="card card-success card-outline">
  <div class="card-header"><h3 class="card-title"><i class="bi bi-check-circle me-1"></i>Saved</h3></div>
  <div class="card-body">
    <p>The server received these values from <b><?= esc($user['name']) ?></b>:</p>
    <table class="table table-sm">
      <tr><th style="width:35%">Name</th><td><?= esc($name) ?></td></tr>
      <tr><th>Count</th><td><?= (int)$count ?></td></tr>
      <tr><th>Note</th><td><?= esc($note) ?></td></tr>
    </table>
  </div>
  <div class="card-footer">
    <a href="#?function=form_test" data-fw class="btn btn-outline-secondary btn-sm">Back to the form</a>
  </div>
</div></div></div>
