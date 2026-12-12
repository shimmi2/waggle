<div class="card">
    <h2>Welcome</h2>
    <p>You are not logged in. Try <code>tomas</code> / <code>password</code>.</p>

    <form data-fw action="#?function=do_login" method="post">
        <label for="u">User</label>
        <input type="text" id="u" name="user" autocomplete="username" value="tomas">
        <label for="p">Password</label>
        <input type="password" id="p" name="password" autocomplete="current-password">
        <button type="submit">Log in</button>
    </form>
</div>
