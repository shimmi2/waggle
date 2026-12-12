<div class="card">
    <h2 class="ok">Saved</h2>
    <p>The server received these values from <b><?= esc($user['name']) ?></b>:</p>
    <table class="kv">
        <tr><th>Name</th><td><?= esc($name) ?></td></tr>
        <tr><th>Count</th><td><?= (int)$count ?></td></tr>
        <tr><th>Note</th><td><?= esc($note) ?></td></tr>
    </table>
    <p style="margin-top:16px"><a href="#?function=form_test" data-fw>Back to the form</a></p>
</div>
