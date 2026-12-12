<div class="card">
  <h2>Busy — one operation, four behaviours</h2>
  <p>On the wire it is always <code>{"op":"busy"}</code>. The framework makes the
     overlay itself over any element — the page prepares nothing for it. Compare
     with <a href="#?function=progress" data-fw>Processing progress</a>, where the
     page keeps the bar and the server touches its attributes.</p>

  <div id="busy_zone" style="border:1px solid #ccc;padding:24px;text-align:center;min-height:150px">
    Content the overlay lies over fits here.
    <div id="busy_out"><small>&nbsp;</small>  <h3>A div taller than the screen</h3>
  <p><small>Click "Tall div", scroll anywhere and the text is still visible.
     The overlay content sits in an inner strip with <code>position:sticky</code>,
     so the browser keeps it in the viewport itself. Without that it would land
     in the geometric centre of this tube — i.e. nowhere.</small></p>
  <div id="busy_tall" style="border:1px solid #ccc;height:2400px;padding:12px">
    start of the tube
    <div style="margin-top:2300px">end of the tube</div>
  </div>
</div>
  </div>

  <p>
    <a href="#?function=busy_quick"  data-fw>Short operation (150 ms)</a> &nbsp;
    <a href="#?function=busy_phases" data-fw>Three phases, spinner</a> &nbsp;
    <a href="#?function=busy_bar"    data-fw>Spinner → bar with percentages</a> &nbsp;
    <a href="#?function=busy_clear"  data-fw>Redrawing the window removes the overlay</a> &nbsp;
    <a href="#?function=busy_slow"   data-fw
       data-busy="Assembling data…" data-busy-sel="#busy_zone">data-busy — without the server</a> &nbsp;
    <a href="#?function=busy_slow"   data-fw
       data-busy="Find me — I am visible down here too." data-busy-sel="#busy_tall">Tall div</a>
  </p>

  <p><small>
    <b>A short operation shows nothing</b> — the first 300 ms are not drawn, because
    a flash feels slower than silence. <b>Three phases</b> are three ordinary calls;
    one window = one overlay, so they do not pile up. <b>Spinner and bar are not two
    types</b> — without <code>pct</code> it spins, with <code>pct</code> it turns into a bar.
  </small></p>

  <p><small><b>The data-busy links send no busy.</b> They only have
     <code>data-busy</code> and the browser starts the overlay itself — it knows it
     sent a request and is waiting. No server, no nchan. The <code>busy</code>
     operation is for what only the server knows: percentages, phases, counts.</small></p>

  <p><small><b>The rest is delivered by push, not a stream.</b> PHP keeps the request
     and calls <code>fw_publish()</code> between steps, a short POST to nchan on
     localhost. Apache is not in that path, so its buffering holds nothing — hence
     neither <code>fw_stream_start()</code> nor a background worker is needed.
     Without nchan the endpoint returns 503.</small></p>
</div>
