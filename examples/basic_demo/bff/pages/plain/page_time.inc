<div class="card">
    <h2>Server time</h2>
    <p>And this is a <b>generated</b> page <code>page_time.inc</code> — the same
       shortcut, but the file is included, so it can compute.</p>
    <table class="kv">
        <tr><th>Date and time</th><td><?= esc(date('Y-m-d H:i:s')) ?></td></tr>
        <tr><th>PHP</th><td><?= esc(PHP_VERSION) ?></td></tr>
        <tr><th>Unix time</th><td><?= time() ?></td></tr>
    </table>
</div>
