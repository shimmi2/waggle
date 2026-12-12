<div class="card">
    <h2>Overview</h2>
    <p>Logged in as <b><?= esc($user['name']) ?></b> (<code><?= esc($user['login']) ?></code>).</p>
    <table class="kv">
        <tr><th>Permissions</th><td><?= esc(implode(', ', $user['acl']) ?: '—') ?></td></tr>
        <tr><th>Installation serial</th><td><code><?= esc($serial) ?></code></td></tr>
        <tr><th>Server time</th><td><?= esc(date('H:i:s')) ?></td></tr>
    </table>
</div>

<div class="card" id="ping_card" style="margin-top:16px">
    <h2>Fine-grained addressing</h2>
    <p>The server does not redraw the whole card — it touches only <code>#ping_out</code>,
       adds a class to the card and changes the link's <code>title</code> attribute.</p>
    <p><a href="#?function=ping" data-fw id="ping_btn" title="not run yet">Ping</a>
       &nbsp;<b id="ping_out">—</b></p>
</div>

<p><small>Try the browser's <b>Back</b> button — history works.</small></p>
