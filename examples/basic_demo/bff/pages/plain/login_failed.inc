<div class="card">
    <h2>Login failed</h2>
    <p class="err">User <b><?= esc($login) ?></b> — invalid name or password.</p>
    <form data-fw action="#?function=do_login" method="post">
        <label for="u">User</label>
        <input type="text" id="u" name="user" value="<?= esc($login) ?>">
        <label for="p">Password</label>
        <input type="password" id="p" name="password">
        <button type="submit">Try again</button>
    </form>
</div>
