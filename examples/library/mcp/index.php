<?php
/* The library MCP server. Called by the agent, not the browser (docs/17). */
require __DIR__ . '/../bff/config.inc';
require __DIR__ . '/../bff/fw.inc';
require __DIR__ . '/../bff/inc/push.inc';
require __DIR__ . '/fw-mcp.inc';
require __DIR__ . '/setup.inc';

$SESSION = in_header('X-App-Session');
if (MCP_BFF_URL === '') { http_response_code(404); exit; }
mcp_serve(mcp_setup());
