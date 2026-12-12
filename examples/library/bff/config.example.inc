<?php
/* =====================================================================
 *  BFF — configuration
 *
 *  The installer turns this into config.inc.
 *
 *  NOTICE WHAT IS NOT HERE: access to the database or Redis. The BFF
 *  does not touch data, so it need not know them — and what it does not
 *  know it cannot leak. If it were here "just in case it comes in
 *  handy", the whole separation of layers would be mere decoration.
 * ===================================================================== */

/* ---- where to get data ---------------------------------------------- */
define('API_URL', 'https://api.example.com');

/* ---- who may come here ----------------------------------------------
   The frontend address, for CORS. One specific address, never '*'. */
define('FRONTEND_URL', 'https://www.example.com');

/* Only the origin of the frontend (scheme, host, port): Origin carries
   no path, and the installer writes a path into FRONTEND_URL (…/app).
   If the frontend lies on the same origin as the BFF, CORS does not
   apply at all. */
define('FW_CORS', preg_replace('~^([a-z][a-z0-9+.-]*://[^/]+).*$~i', '$1', FRONTEND_URL));

/* ---- short memory of who is logged in ------------------------------
   The BFF remembers id, name and permissions for a while, so it does
   not ask the backend on every click. That saves one HTTP call per
   click. The price is that after a permission change the user may see,
   for up to a minute, a menu item they no longer have the right to —
   they click, get 403, and once the memory expires the menu is fixed.
   DATA are never at risk, because the backend verifies permissions
   itself.

   KEEP IT OUTSIDE THE DOCROOT. It holds the id, name and permissions of
   logged-in users. A ramdisk is ideal — it is fast and nothing should
   stay there after a reboot. */
define('BFF_CACHE_DIR', '/dev/shm/library-sessions');
define('BFF_CACHE_TTL', 60);

/* ---- push (optional) -----------------------------------------------
   Empty = no push, and the app copes. The browser shows the "working"
   spinner by itself through data-busy; only the statistics will have
   no percent. When nchan is configured and does not respond, it is
   written to the log.

   Requires nginx with the nchan module — see nginx-nchan.conf.example
   in the framework. Ordinary hosting will not have it, and that is fine. */
define('NCHAN_PUB', '');       // 'http://127.0.0.1:8081/nchan/pub'
define('NCHAN_SUB', '');       // 'https://www.example.com:8443/nchan/sub'

/* Secret for signing push. A key for each session is derived from it.
   Empty = push is not signed; the agent (docs/16) then does not work,
   everything else does.
   The installer generates it; by hand:  php -r 'echo bin2hex(random_bytes(32));' */
define('PUSH_SECRET', '');

/* Agent test screen. Development only. */
define('AGENT_MOCK', false);

/* ---- agent (docs/15, docs/19) --------------------------------------
   MCP_BFF_URL  the address of THIS layer as the MCP server calls it.
                Empty = the agent is off. Also needs PUSH_SECRET and nchan.
   MCP_URL      the MCP server address; only for the test screen.
   MCP_DIR      conversations in progress. OUTSIDE THE DOCROOT, the web
                server writes there.
   AGENT_URL    stanban-agent, 'http://127.0.0.1:8010'. Empty = no chat.
   AGENT_KEY    its SERVER_BEARER. */
define('MCP_BFF_URL', '');
define('MCP_URL', '');
define('MCP_DIR', BFF_CACHE_DIR . '/mcp');
define('AGENT_URL', '');
define('AGENT_KEY', '');

/* ---- unsafe installation flag -------------------------------------- */
define('UNSAFE_DEMO', true);

/* false in production. */
define('FW_DEBUG', true);
