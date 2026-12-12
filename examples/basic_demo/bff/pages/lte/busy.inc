<div class="row"><div class="col-md-9">
<div class="card card-primary card-outline">
  <div class="card-header"><h3 class="card-title">
    <i class="bi bi-hourglass me-1"></i>Busy — one operation, four behaviours</h3></div>

  <div class="card-body">
    <p class="text-secondary small mb-3">
      On the wire it is always <code>{"op":"busy"}</code>. The framework makes
      the overlay itself over any element — the page prepares nothing for it.
      Compare with <a href="#?function=progress" data-fw>Processing progress</a>,
      where the page keeps the bar and the server touches its attributes.</p>

    <div id="busy_zone" class="border rounded p-4 text-center bg-body-tertiary" style="min-height:190px">
      <div class="display-6 text-secondary"><i class="bi bi-table"></i></div>
      <div class="text-secondary">Content the overlay lies over fits here.</div>
      <div id="busy_out" class="mt-2 small">&nbsp;</div>
    </div>
  </div>

  <div class="card-footer d-flex flex-wrap gap-2">
    <a href="#?function=busy_quick"  data-fw class="btn btn-outline-secondary btn-sm">
      <i class="bi bi-lightning me-1"></i>Short operation (150 ms)</a>
    <a href="#?function=busy_phases" data-fw class="btn btn-outline-primary btn-sm">
      <i class="bi bi-three-dots me-1"></i>Three phases, spinner</a>
    <a href="#?function=busy_bar"    data-fw class="btn btn-primary btn-sm">
      <i class="bi bi-bar-chart-steps me-1"></i>Spinner → bar with percentages</a>
    <a href="#?function=busy_clear"  data-fw class="btn btn-outline-danger btn-sm">
      <i class="bi bi-eraser me-1"></i>Redrawing the window removes the overlay</a>
    <a href="#?function=busy_slow"   data-fw class="btn btn-dark btn-sm"
       data-busy="Assembling data…" data-busy-sel="#busy_zone">
      <i class="bi bi-mouse me-1"></i>data-busy — without the server</a>
    <a href="#?function=busy_slow"   data-fw class="btn btn-outline-dark btn-sm"
       data-busy="Find me — I am visible down here too." data-busy-sel="#busy_tall">
      <i class="bi bi-arrows-expand me-1"></i>Tall div (scroll down)</a>
  </div>
</div>

<div class="alert alert-light border mt-2 mb-0 small">
  <i class="bi bi-stopwatch me-1"></i>
  <b>A short operation shows nothing.</b> The first 300 ms are not drawn. If it
  flashed, it would feel slower than it really is — the brain reads a flash as a hitch.
</div>

<div class="alert alert-light border mt-2 mb-0 small">
  <i class="bi bi-arrow-repeat me-1"></i>
  <b>Three phases are three ordinary calls</b> — "preparing", "computing", "finishing".
  One window = one overlay, so they do not pile up and the client remembers nothing.
</div>

<div class="alert alert-light border mt-2 mb-0 small">
  <i class="bi bi-bar-chart-steps me-1"></i>
  <b>Spinner and bar are not two types.</b> Without <code>pct</code> it spins, with
  <code>pct</code> it turns into a bar. So you can start with "searching…" and switch
  to percentages the moment it is finally known how much there is.
</div>

<div class="alert alert-primary border mt-2 mb-0 small">
  <i class="bi bi-mouse me-1"></i>
  <b>The data-busy buttons send no busy.</b> They only have
  <code>data-busy="Assembling data…"</code> and the browser starts the overlay itself —
  it knows it sent a request and is waiting. This covers the most common case
  without a single line on the server side and without nchan. The <code>busy</code>
  operation is for what <b>only</b> the server knows: percentages, phases, counts.
</div>

<div class="alert alert-success border mt-2 mb-0 small">
  <i class="bi bi-broadcast me-1"></i>
  <b>Delivered by push, not a stream.</b> PHP keeps the request and calls
  <code>fw_publish()</code> between steps — a short POST to nchan on localhost.
  Apache is not in that path at all, so its buffering holds nothing. That is why
  neither <code>fw_stream_start()</code> nor a background worker is needed here.
</div>
<div class="card mt-3">
  <div class="card-header"><h3 class="card-title">
    <i class="bi bi-arrows-expand me-1"></i>A div taller than the screen</h3></div>
  <div class="card-body">
    <p class="text-secondary small">
      Click "Tall div", scroll anywhere and the text is still visible. The overlay
      content sits in an inner strip with <code>position:sticky</code>, so the
      browser keeps it in the viewport itself. Without that it would land in the
      geometric centre of this tube — i.e. nowhere.</p>
    <div id="busy_tall" class="border rounded bg-body-tertiary p-3" style="height:2400px">
      <div class="text-secondary">start of the tube</div>
      <div class="text-secondary" style="margin-top:2300px">end of the tube</div>
    </div>
  </div>
</div>
</div></div>
