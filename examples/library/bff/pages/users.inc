<?php
/* @var array $acls  the permission list for the legend
   @var array $args  the filter as the dispatcher built it

   The filter and the results are two divs. The permission legend
   belongs here, not in the results — it describes the screen and does
   not change when searching. */
$f_q = (string)($args['q'] ?? '');
?>
<div class="card mb-4">
  <h5 class="card-header">Users</h5>
  <div class="card-body">
    <p class="text-muted">Staff and readers are <b>the same users</b>. They differ only in
       permissions — no two apps, no two login screens.</p>
    <form data-fw action="#?function=users_results" method="post">
      <input type="hidden" name="offset" value="0">
      <div class="row g-3 align-items-end">
        <div class="col-md-5">
          <label class="form-label" for="u_q">Search</label>
          <input type="text" class="form-control" id="u_q" name="q"
                 placeholder="name, login or e-mail" value="<?= esc($f_q) ?>">
        </div>
        <div class="col-auto">
          <button type="submit" class="btn btn-primary btn-sm">Search</button>
        </div>
      </div>
    </form>
  </div>
</div>
<div id="users_results"></div>
<div class="card mt-4">
  <h5 class="card-header">What the permissions mean</h5>
  <div class="table-responsive text-nowrap">
    <table class="table">
      <thead><tr><th>key</th><th>name</th><th>description</th></tr></thead>
      <tbody class="table-border-bottom-0">
      <?php foreach ($acls as $a): ?>
        <tr><td><code><?= esc($a['ac_key']) ?></code></td>
            <td><?= esc($a['ac_name']) ?></td>
            <td class="text-muted"><small><?= esc($a['ac_description']) ?></small></td></tr>
      <?php endforeach; ?>
      </tbody>
    </table>
  </div>
  <div class="card-body pt-0">
    <p class="text-muted small mb-0">Permissions are <b>rows in a list</b>, not an <code>ENUM</code>.
       A new feature in the app is one <code>INSERT</code>, never an <code>ALTER TABLE</code>.</p>
  </div>
</div>
