<div class="row"><div class="col-md-7">
<div class="card card-primary card-outline">
  <div class="card-header"><h3 class="card-title">Test form</h3></div>
  <form data-fw action="#?function=save_form_test" method="post">
    <div class="card-body">
      <?php if ($user === null): ?>
        <div class="alert alert-warning py-2">You are not logged in — submitting returns HTTP&nbsp;401.</div>
      <?php endif; ?>
      <div class="mb-3">
        <label class="form-label">Name <small class="text-secondary">(required, otherwise 400)</small></label>
        <input type="text" class="form-control" name="name" value="Test record"></div>
      <div class="mb-3">
        <label class="form-label">Count <small class="text-secondary">(1–99, otherwise 400)</small></label>
        <input type="number" class="form-control" name="count" value="3"></div>
      <div class="mb-0">
        <label class="form-label">Note</label>
        <input type="text" class="form-control" name="note" value="&lt;script&gt;alert(1)&lt;/script&gt;"></div>
    </div>
    <div class="card-footer">
      <button type="submit" class="btn btn-primary"><i class="bi bi-save me-1"></i>Save</button>
    </div>
  </form>
</div></div></div>
