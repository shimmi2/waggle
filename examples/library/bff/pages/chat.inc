<?php
/* Chat with the agent. Only HTML here; what each data-fw-chat-… does is
   in docs/en/18-chat.md, the behaviour in fw-chat.js, the look in app/app.css. */
?>
<div data-fw-chat class="lib-chat" data-status="idle">
  <button type="button" class="lib-chat-icon btn btn-primary" data-fw-chat-toggle="open"
          title="Ask the agent" aria-label="Open the chat"><i class="bx bx-bot"></i></button>

  <section class="lib-chat-window card" aria-label="Chat with the agent">
    <header class="card-header">
      <i class="bx bx-bot text-primary"></i>
      <h6 class="mb-0 me-auto">Assistant</h6>
      <span class="small text-muted" data-fw-chat-context title="Conversation memory used"></span>
      <label class="form-check mb-0 small text-muted">
        <input type="checkbox" class="form-check-input" data-fw-chat-toggle="debug"> debug
      </label>
      <button type="button" class="btn btn-sm btn-icon" data-fw-chat-do="new" title="New conversation"><i class="bx bx-plus"></i></button>
      <button type="button" class="btn btn-sm btn-icon lib-chat-size" data-fw-chat-toggle="big" title="Enlarge or shrink">⤢</button>
      <button type="button" class="btn btn-sm btn-icon" data-fw-chat-toggle="open" title="Close"><i class="bx bx-x"></i></button>
    </header>
    <div id="chat_log" data-fw-chat-log class="lib-chat-log" aria-live="polite"></div>
    <div class="lib-chat-working" aria-hidden="true"><span></span><span></span><span></span></div>
    <form data-fw-chat-form class="card-footer">
      <textarea name="message" class="form-control" rows="2" maxlength="4000"
                placeholder="What would you like to ask?" aria-label="Message for the agent"></textarea>
      <button type="submit" class="btn btn-primary lib-chat-send">Send</button>
      <button type="button" class="btn btn-outline-secondary lib-chat-stop" data-fw-chat-do="stop">Stop</button>
    </form>
  </section>
</div>
