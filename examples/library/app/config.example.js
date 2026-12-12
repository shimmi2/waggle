/* Frontend configuration. The installer turns this into config.js.
 *
 * The frontend is static, so it has no PHP configuration — and that is
 * good: it does not see the database or secret keys, because it has no
 * way to know about them. All it needs is the BFF address.
 *
 * In production use three different host names. Subdirectories of one
 * domain are only for trying it out; the backend API is then reachable
 * from the internet. */
window.LIB_BFF_URL = 'https://backend.example.com/';

/* ---------------------------------------------------------------------
 *  Who may send which command
 *
 *  A batch arrives by four routes and each is trusted differently:
 *
 *    response   the answer to our request   — only our server
 *    local      our own Fw.broadcast        — only our page
 *    push       nchan                       — anyone who knows the channel id
 *    broadcast  BroadcastChannel            — ANY page on the origin
 *
 *  The default set lives in the framework and is safe: through push only
 *  drawing that cannot run code passes, through broadcast almost nothing.
 *  It can be extended here — tightening is the deployer's decision, not
 *  the library's.
 *
 *  Write it as a DIFFERENCE from the default, not a full list: if you
 *  listed all commands, a new release with a new command would silently
 *  leave it off the list.
 *
 *  Beware of html: innerHTML does not run <script>, but
 *  <img src=x onerror=…> does. html through push or broadcast is
 *  therefore running code, not drawing. Whoever needs it through push
 *  should SIGN the batch — fw_publish($url, $token, $cmds, 2.0, $key) —
 *  and leave it to accessSigned.
 *
 *  Commented-out example: allow html between windows too.
 * ------------------------------------------------------------------- */
// window.LIB_FW_ACCESS = { broadcast: ['value', 'text', 'class', 'notify', 'html'] };

/* ---------------------------------------------------------------------
 *  What happens after a reload and with a link from outside
 *
 *  LIB_FW_RESTORE — after F5 or returning to the tab, the screen the user
 *  was on opens. On by default. Turn it off where every opening should
 *  start afresh (banking, kiosk).
 *
 *  LIB_FW_DEEPLINKS — a link sent to a colleague (#?function=books&q=…)
 *  opens that screen. Off by default.
 *
 *  NOTE: both work only for screens the BFF lists EXPLICITLY — the
 *  DEEP_LINKS list in bff/index.php. Anything not there ends up on the
 *  start screen. Actions never belong there: the link would perform them
 *  in the name of whoever clicks it.
 * ------------------------------------------------------------------- */
// window.LIB_FW_RESTORE   = false;
// window.LIB_FW_DEEPLINKS = true;

/* ---------------------------------------------------------------------
 *  Chat with the agent (docs/18)
 *
 *  What the model gets instead of the bare question: first_chat_prompt the
 *  first time, then next_chat_prompt. {user_prompt} is the question,
 *  {__ai_info} is what the user has in front of them. In the chat the
 *  user sees only their question.
 *
 *  Nothing secret belongs here, nor rules that matter: the text is in the
 *  browser and the user can change it. The server guards what is allowed.
 * ------------------------------------------------------------------- */
window.LIB_CHAT = {
    first_chat_prompt: 'You are the library assistant. The user calls you from the frontend, so you have tools '
        + 'to show results directly when that fits; otherwise write in the chat. Be brief and answer in the user\'s '
        + 'language, do not mention ids or tool names. Below the question is a hint of what the user has in front of them.\n\n'
        + 'User question: {user_prompt}\n\n{__ai_info}',
    next_chat_prompt: '{user_prompt}\n\n{__ai_info}'
};
