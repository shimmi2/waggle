<div class="row justify-content-center"><div class="col-md-5">
<div class="card card-danger card-outline">
  <div class="card-header"><h3 class="card-title">Login failed</h3></div>
  <form data-fw action="#?function=do_login" method="post">
    <div class="card-body">
      <div class="alert alert-danger py-2 mb-3">
        User <b><?= esc($login) ?></b> — invalid name or password.</div>
      <div class="input-group mb-3">
        <span class="input-group-text"><i class="bi bi-person"></i></span>
        <input type="text" class="form-control" name="user" value="<?= esc($login) ?>"></div>
      <div class="input-group mb-0">
        <span class="input-group-text"><i class="bi bi-key"></i></span>
        <input type="password" class="form-control" name="password" placeholder="Password"></div>
    </div>
    <div class="card-footer"><button type="submit" class="btn btn-primary w-100">Try again</button></div>
  </form>
</div></div></div>
