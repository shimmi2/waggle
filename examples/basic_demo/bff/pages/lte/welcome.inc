<div class="row justify-content-center">
  <div class="col-md-5">
    <div class="card card-primary card-outline">
      <div class="card-header"><h3 class="card-title">Log in</h3></div>
      <form data-fw action="#?function=do_login" method="post">
        <div class="card-body">
          <p class="text-secondary">Try <code>tomas</code> / <code>password</code>.</p>
          <div class="input-group mb-3">
            <span class="input-group-text"><i class="bi bi-person"></i></span>
            <input type="text" class="form-control" name="user" value="tomas" placeholder="User">
          </div>
          <div class="input-group mb-3">
            <span class="input-group-text"><i class="bi bi-key"></i></span>
            <input type="password" class="form-control" name="password" placeholder="Password">
          </div>
        </div>
        <div class="card-footer">
          <button type="submit" class="btn btn-primary w-100">
            <i class="bi bi-box-arrow-in-right me-1"></i>Log in</button>
        </div>
      </form>
    </div>
  </div>
</div>
