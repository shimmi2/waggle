<?php
/* MCP server settings. This is the only thing the project writes itself;
   both the server (index.php) and the BFF, which handles approvals, use it. */
function mcp_setup(): array {
    global $SESSION;
    return [
        'name'    => 'library',
        'session' => $SESSION,
        'dir'     => MCP_DIR,                             // outside the docroot
        'tools'   => __DIR__ . '/mcp-tools.json',         // made by tools/waggle-describe.php
        /* Where the data_… and show_… tools lead, and the parameter carrying the endpoint name. */
        'data'    => ['url' => rtrim(API_URL, '/') . '/',     'param' => 'fn'],
        'show'    => ['url' => rtrim(MCP_BFF_URL, '/') . '/', 'param' => 'function'],
        'session_check' => 'session_check',               // data API endpoint, 401 = not valid
        'pub'     => NCHAN_PUB,
        'channel' => channel(),
        'key'     => push_key(),
        'wait'    => 300,                                 // longest wait of an agent that cannot sleep
        'agent'   => AGENT_URL === '' ? '' : AGENT_URL . '/v1/wake',   // where to call to wake a sleeping agent
        'agent_headers' => ['Authorization: Bearer ' . AGENT_KEY],
    ];
}
