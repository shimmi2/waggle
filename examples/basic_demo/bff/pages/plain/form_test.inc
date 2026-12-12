<div class="card">
    <h2>Test form</h2>
    <?php if ($user === null): ?>
        <p class="err">You are not logged in — submitting returns HTTP&nbsp;401.</p>
    <?php endif; ?>
    <form data-fw action="#?function=save_form_test" method="post">
        <label for="n">Name <small>(required, otherwise 400)</small></label>
        <input type="text" id="n" name="name" value="Test record">
        <label for="c">Count <small>(1–99, otherwise 400)</small></label>
        <input type="number" id="c" name="count" value="3">
        <label for="p">Note</label>
        <input type="text" id="p" name="note" value="try putting &lt;script&gt; here">
        <button type="submit">Save</button>
    </form>
</div>
