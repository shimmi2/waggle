<?php
/* The left menu. Drawn ONLY at login and logout — its content follows
   from permissions, and those do not change in the middle of work.

   Drawing is not authorisation: whoever forges an item gets 403 from the
   data API. Here we only decide what makes sense to offer. */
$m = me();
$where = in_str('function', 64) ?: 'index';
$item = function (string $fn, string $icon, string $label) use ($where) {
    $act = $where === $fn || strpos($where, $fn . '_') === 0;
    /* data-menu holds the screen name, so the BFF can move the active
       class with one command and need not redraw the whole menu just for
       the highlight. See menu_active() in index.php. */
    printf('<li class="menu-item%s" data-menu="%s">'
         . '<a href="#?function=%s" data-fw class="menu-link">'
         . '<i class="menu-icon tf-icons bx %s"></i><div>%s</div></a></li>',
           $act ? ' active' : '', esc($fn), esc($fn), esc($icon), esc($label));
};
?>
<ul class="menu-inner py-1">
<?php if ($m === null): ?>
  <?php $item('index', 'bx-log-in', 'Log in'); ?>
<?php else: ?>
  <?php
    $item('index',   'bx-home-circle',     'Home');
    $item('books',   'bx-book',            'Catalogue');
    $item('genres',  'bx-collection',      'Genres');
    $item('rentals', 'bx-transfer',        'Rentals');
    if (may('see_statistics')) $item('statistics', 'bx-bar-chart-alt-2', 'Statistics');
    if (may('manage_users'))   $item('users',      'bx-user',            'Users');
    if (defined('AGENT_MOCK') && AGENT_MOCK) $item('agent_mock', 'bx-bot', 'Agent — test');
  ?>
  <li class="menu-header small text-uppercase"><span class="menu-header-text">Account</span></li>
  <li class="menu-item">
    <a href="#?function=do_logout" data-fw class="menu-link">
      <i class="menu-icon tf-icons bx bx-log-out"></i><div>Log out</div>
    </a>
  </li>
<?php endif; ?>
</ul>
