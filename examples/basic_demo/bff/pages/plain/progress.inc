<div class="card">
  <h2>Processing progress</h2>
  <p>The server sends <b>one batch per percent</b> and sleeps 0.1 s between them.</p>

  <div class="progress"><div id="pb" class="progress-bar" role="progressbar"
       style="width: 0%" aria-valuenow="0" aria-valuemin="0" aria-valuemax="100"><span id="pb_pct">0 %</span></div></div>
  <div id="pb_note">&nbsp;</div>

  <p>
    <a href="#?function=progress_run"  data-fw id="run_btn">Run as a stream</a> &nbsp;
    <a href="#?function=progress_push" data-fw id="run_push">Run by push</a>
  </p>
  <p><small><b>As a stream</b> PHP holds the connection for 10 s and Apache glues the
     batches together every ~4 s. <b>By push</b> PHP answers in ~20 ms and nginx
     delivers the percentages over SSE. Push needs nchan; without it the endpoint
     returns 503.</small></p>
</div>
