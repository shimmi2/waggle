<div class="row"><div class="col-md-8">
<div class="card card-primary card-outline">
  <div class="card-header"><h3 class="card-title"><i class="bi bi-hourglass-split me-1"></i>Processing progress</h3></div>
  <div class="card-body">
    <p class="text-secondary small">
      The server sends <b>one NDJSON batch per percent</b> and sleeps 0.1 s between them.
      One HTTP connection, 101 batches, no polling.</p>

    <div class="progress mb-2" style="height:26px">
      <div id="pb" class="progress-bar progress-bar-striped progress-bar-animated"
           role="progressbar" style="width: 0%"
           aria-valuenow="0" aria-valuemin="0" aria-valuemax="100"><span id="pb_pct">0 %</span></div>
    </div>

    <div id="pb_note" class="small">&nbsp;</div>
  </div>
  <div class="card-footer">
    <a href="#?function=progress_run" data-fw id="run_btn" class="btn btn-outline-primary">
      <i class="bi bi-play-fill me-1"></i>Run as a stream</a>
    <a href="#?function=progress_push" data-fw id="run_push" class="btn btn-primary ms-1">
      <i class="bi bi-broadcast me-1"></i>Run by push</a>
    <span class="text-secondary small ms-2">both take ~10 s</span>
  </div>
</div>

<div class="alert alert-light border mt-2 mb-0 small">
  <i class="bi bi-lightbulb me-1"></i>
  The <code>#main</code> div is <b>not redrawn once</b> during the run. The server touches only
  the <code>style</code> and <code>aria-valuenow</code> attributes of <code>#pb</code> and the
  content of <code>#pb_pct</code>. That is why the smooth CSS transition and the striped animation survive.
</div>

<div class="alert alert-warning border mt-2 mb-0 small">
  <i class="bi bi-exclamation-triangle me-1"></i>
  <b>As a stream</b> the bar on this server jumps in ~4 s blocks. It is not a framework
  bug — PHP sends batches exactly every 0.1 s (verified), but Apache
  <code>mod_proxy_fcgi</code> holds them. PHP also blocks one Apache worker for the
  whole 10 s.
</div>

<div class="alert alert-success border mt-2 mb-0 small">
  <i class="bi bi-broadcast me-1"></i>
  <b>By push</b> it is the opposite: PHP starts a background worker, answers in ~20 ms
  and ends. nginx delivers the percentages over SSE, so Apache is not in the stream's
  path at all and the buffering disappears. Needs nchan — until it runs, the
  endpoint returns <code>503</code> with an explanation.
</div>
</div></div>
