<?php /* @var string|null $err @var string|null $login */ ?>
<div class="row justify-content-center">
  <div class="col-md-6 col-lg-5">
    <div class="card">
      <div class="card-body">
        <h4 class="mb-2">Log in to the library</h4>
        <?php if (!empty($err)): ?>
          <div class="alert alert-danger" role="alert"><?= esc($err) ?></div>
        <?php endif; ?>
        <form data-fw action="#?function=do_login" method="post" data-busy="Logging in…">
          <div class="mb-3">
            <label for="l" class="form-label">Name</label>
            <input type="text" class="form-control" id="l" name="login"
                   autocomplete="username" value="<?= esc($login ?? '') ?>" autofocus>
          </div>
          <div class="mb-3">
            <label for="p" class="form-label">Password</label>
            <input type="password" class="form-control" id="p" name="password"
                   autocomplete="current-password">
          </div>
          <button type="submit" class="btn btn-primary w-100">Log in</button>
        </form>
        <?php if (UNSAFE_DEMO): ?>
          <div class="alert alert-warning mt-3 mb-0 small" role="alert">
            Demo installation. Staff <code>hlavata</code>, reader <code>novakova</code>,
            password <code>demo</code> for both. They differ only in permissions.
          </div>
        <?php endif; ?>
      </div>
    </div>
  </div>
</div>
