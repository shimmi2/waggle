<?php
/* =====================================================================
 *  push.inc — where push goes and what signs it
 *
 *  A separate file because the MCP server (docs/15) must compute the
 *  same: it sends into the same channel and signs with the same key.
 *  Two copies would drift apart, and it would show only as the agent
 *  receiving nothing.
 *
 *  Needs $SESSION and, from config.inc, NCHAN_PUB and PUSH_SECRET.
 * ===================================================================== */

/* The channel. Derived from the session token and stored nowhere — two
   values with their own lifetimes would drift apart, and it would show
   as "push sometimes does not work", which takes a month to debug.

   You can compute the channel from the session, not the session from
   the channel. That is right: a channel id should reveal nothing. */
function channel(): string {
    global $SESSION;
    if ($SESSION === '' || NCHAN_PUB === '') return '';
    return substr(hash('sha256', 'waggle-library|' . $SESSION), 0, 32);
}

/* The key that signs what goes through the channel. A DIFFERENT value
   from the channel name: everyone allowed to publish knows that. Without
   PUSH_SECRET in config.inc push keeps working, only unsigned — and the
   agent does not work. */
function push_key(): string {
    global $SESSION;
    if ($SESSION === '' || !defined('PUSH_SECRET') || PUSH_SECRET === '') return '';
    return hash_hmac('sha256', 'waggle-push|' . $SESSION, PUSH_SECRET);
}
