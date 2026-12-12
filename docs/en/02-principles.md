# 02 — Principles

Twelve rules. Most of them exist so that a feature can be added later
without rewriting what already runs.

## 1. The server decides, the client executes

The client has no application state, no router, and does not know what
any function means. It can do one thing: take a batch of commands and
apply it. All logic stays on the server — in your favourite language. The
examples in this repository are in PHP; the protocol does not depend on
anything like that.

## 2. The target is always a selector

Every command targets `sel`, which is a CSS selector. A bare word is
normalised to `#id`, anything else is passed to `querySelectorAll` — and
applied to **all** matches.

If the target were "a div id", forms, attributes and individual elements
could not be addressed later. This way a future extension is just **a new
`op`**.

## 3. `sel` means exactly one thing

It is never used for anything but a DOM selector. That is why `subscribe`
has a `name` field, not `sel`, even though it would be tempting.

## 4. No command refers to "the element that triggered the action"

A batch may come from an API response, from another window or by push
from the server. In the last two cases there is no trigger at all.
Anything relative must be translated by the client into an explicit
selector **when sending**.

This is the easiest rule to break, and breaking it breaks push.

## 5. One format, four transports

`fetch`, an NDJSON stream, `BroadcastChannel` between windows, SSE push.
All of them deliver **the same batch** and end in the same dispatcher.
Only `ctx.origin` differs. Adding a fifth transport means writing a
reader, not a protocol.

## 6. Commands are applied in array order

Strictly sequentially, with `await`. `session` must take effect before the
request after it fires.

## 7. The whole chain is asynchronous

The dispatcher, guards and operations return promises. It has been so
since the first line, because of a future feature "you have unsaved data,
really leave?" — that needs to wait for a dialog in the middle of applying
a batch. Adding asynchrony later would mean rewriting everything.

## 8. The answer is atomic

`send_answer()` only queues. Until the script finishes not a byte has
left, so an honest HTTP status can be returned until the last moment.
Either everything succeeds, or nothing is sent.

## 9. Fail on input, not in parts of the output

An endpoint first verifies and does everything, only then sends commands.
It never sends "redraw the menu" and then finds out the user has no
permission.

## 10. The framework guarantees hygiene, not security

`in_str()` guarantees a scalar string of limited length without NUL.
Nothing more. Escaping is a property of the **target**, not of the value
— it belongs where the value is used. See [10 — Security](10-security.md).

## 11. Change elements, not containers

The progress bar touches two attributes and one `<span>`. If it redrew the
whole `#main`, it would kill the CSS transition, reinitialise the template
a hundred times in ten seconds and throw away half-typed field content
elsewhere in the div.

It holds in general: the smallest target that is enough.

## 12. The framework knows nothing about the project or the technology around it

No database, no templates, no authentication. The look, the pages and the
login are in `api/` and in the application. That is why `fw.js` can serve
bare HTML and AdminLTE without changing a single line.

The same goes for technologies. There is **one** hard dependency — HTML,
CSS and JavaScript in the browser. There is **one** optional one — nchan,
and only for asynchronous delivery. AdminLTE is an example, PHP is the
reference implementation of the server, our projects do not belong in the
repository at all. Examples and tools may afford anything, because nobody
has to use them; the library may not.
Expanded in [01 — Motivation](01-motivation.md).
