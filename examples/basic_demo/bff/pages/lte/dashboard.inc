<div class="row">
  <div class="col-lg-7">
    <!-- A card with collapse/close buttons = AdminLTE CardWidget.
         Works only when initialize() ran after the content swap. -->
    <div class="card card-primary card-outline">
      <div class="card-header">
        <h3 class="card-title"><i class="bi bi-person-badge me-1"></i>Overview</h3>
        <div class="card-tools">
          <button type="button" class="btn btn-tool" data-lte-toggle="card-collapse"
                  data-bs-toggle="tooltip" title="Collapse card">
            <i data-lte-icon="expand" class="bi bi-plus-lg"></i>
            <i data-lte-icon="collapse" class="bi bi-dash-lg"></i></button>
          <button type="button" class="btn btn-tool" data-lte-toggle="card-remove"
                  data-bs-toggle="tooltip" title="Close card"><i class="bi bi-x-lg"></i></button>
        </div>
      </div>
      <div class="card-body">
        <table class="table table-sm mb-0">
          <tr><th style="width:40%">User</th>
              <td><?= esc($user['name']) ?> (<code><?= esc($user['login']) ?></code>)</td></tr>
          <tr><th>Permissions</th><td><?= esc(implode(', ', $user['acl']) ?: '—') ?></td></tr>
          <tr><th>Installation serial</th><td><code class="small"><?= esc($serial) ?></code></td></tr>
          <tr><th>Server time</th><td><?= esc(date('H:i:s')) ?></td></tr>
        </table>
      </div>
    </div>
  </div>

  <div class="col-lg-5">
    <div class="card" id="ping_card">
      <div class="card-header"><h3 class="card-title">Fine-grained addressing</h3></div>
      <div class="card-body">
        <p class="text-secondary small mb-2">
          The server does not redraw the whole card — it touches only <code>#ping_out</code>,
          adds a class to the card and changes the button's <code>title</code> attribute.</p>
        <a href="#?function=ping" data-fw id="ping_btn" class="btn btn-sm btn-outline-secondary"
           data-bs-toggle="tooltip" title="not run yet">
          <i class="bi bi-arrow-repeat me-1"></i>Ping</a>
        <span id="ping_out" class="ms-2 text-secondary small">—</span>
      </div>
    </div>
  </div>
</div>

<div class="alert alert-light border mt-2 mb-0">
  <i class="bi bi-lightbulb me-1"></i>
  The shell (navbar, sidebar, footer) has <b>not been redrawn once</b> since the page loaded.
  Try collapsing the sidebar, then click through the menu — it stays collapsed. The Back button works too.
</div>
