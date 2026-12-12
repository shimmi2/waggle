# 14 — Roadmap

## The framework will stay simple

That is a condition, not an ambition. The library core is three files and
nothing of what follows will get into them. Even AI from release 2.0
stands next to them in optional files: whoever does not load them does
not have them. The boundary from [01 — Motivation](01-motivation.md)
still holds: there is one hard dependency (HTML, CSS, JavaScript) and one
optional one (nchan).

What will grow are **the examples**. `examples/library` will gradually
become a larger system — not so that someone **has to** deploy all of it,
but so that parts can be taken from it. No project is bound to any of
it: whatever you do not take simply will not be there, and anything else
the agent plants there for you according to your brief.

## Components, not a framework

A set of ready-made building blocks is planned that every project has to
write again today: **maps, statistics and charts, payment gateways** and
similar areas where ninety percent of the work is the same every time.

A rule that applies to them from the start: **everything must be
separable.** A component may assume the protocol and may assume the
endpoint convention, but it may not assume another component. Whoever
wants only maps takes maps and nothing else comes into their project.

The starter templates are expanding too, in two variants depending on how
the project is built:

* **The two-tier model**, which converting a twenty-year-old monolith
  usually ends up with: a frontend and a BFF that touches the data
  directly. A separate data layer would be extra work without benefit
  there.
* **The three-tier model**, described as the default in
  [13 — New project](13-new-project.md): a frontend, a BFF and below it a
  clean data API, shared with other clients too — mobile apps and the
  like.

## AI integration

It draws on the author's experience from a deployment at a large telecom
operator. The model is of course the first thing without which the agent
does not move — but by itself it does not make a useful assistant. The
difference between a toy and a tool is **access to the data and to the
screen**: to what the company really knows, and to the ability to show
the result right away.

### Done in 2.0

* **An MCP server over the API.** Tools arise from comments on endpoints,
  not as a second, hand-maintained definition. The agent calls the same
  endpoints as the browser, with the session of whoever is asking.
* **The Stanban mini-agent.** A small agent with its own repository: our
  MCP server, foreign MCP servers, skills, conversations that run by
  themselves and sleep while waiting for the user.
* **An assistant in the application.** A chat at the bottom right, the
  agent's results as finished application screens, data changes only
  after confirmation in a dialog.
* **English.** Code, comments, examples and the default user texts are in
  English; the other languages (Czech so far) are in `fw-texts.js` and
  `fw-texts.inc` and are chosen per user. The
  documentation is in both languages, `docs/` in Czech and `docs/en/` in
  English.

Start with [15 — AI in the application](15-ai-overview.md).

### What comes next

* **An auditor.** A second model that assesses an action before the user
  confirms it; the assessment shows in the dialog. The protocol has a
  field ready for it.
* **An agent without an open tab.** Logging in to the MCP server other
  than with a session from the browser, tasks from cron, approval on
  another device.
* **Partial approval.** Allow only some actions from a batch; the
  protocol can do it, the dialog cannot yet.

## What this does not change

* The agent sends the same commands as the server; only `ai_info` is new.
  Agent messages have a `v2` envelope, by which the client knows it should
  ask first ([16 — Protocol for the agent](16-agent-protocol.md)).
  Everything else stays `v1`.
* Permissions stay in the data API. The agent is a client like any other.
* The library stays separable. Whoever wants nothing from this chapter
  does not get a single line of it into their project.
