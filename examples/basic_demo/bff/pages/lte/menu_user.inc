<li class="nav-header"><?= esc(mb_strtoupper($user['name'])) ?></li>
<li class="nav-item">
    <a href="#?function=index" data-fw class="nav-link">
        <i class="nav-icon bi bi-speedometer2"></i><p>Overview</p></a></li>

<!-- A collapsible tree: after the menu is redrawn, adminlte.initialize()
     from the afterReplace hook must bring it back to life. If it
     expands, the lifecycle works. -->
<li class="nav-item">
    <a href="#" class="nav-link">
        <i class="nav-icon bi bi-folder2-open"></i>
        <p>Experiments <i class="nav-arrow bi bi-chevron-right"></i></p></a>
    <ul class="nav nav-treeview">
        <li class="nav-item">
            <a href="#?function=form_test" data-fw class="nav-link">
                <i class="nav-icon bi bi-pencil-square"></i><p>Form</p></a></li>
        <li class="nav-item">
            <a href="#?function=page_time" data-fw class="nav-link">
                <i class="nav-icon bi bi-clock"></i><p>Server time</p></a></li>
        <li class="nav-item">
            <a href="#?function=progress" data-fw class="nav-link">
                <i class="nav-icon bi bi-hourglass-split"></i><p>Progress bar</p></a></li>
        <li class="nav-item">
            <a href="#?function=busy" data-fw class="nav-link">
                <i class="nav-icon bi bi-hourglass"></i><p>Busy</p></a></li>
        <li class="nav-item">
            <a href="#?function=sync" data-fw class="nav-link">
                <i class="nav-icon bi bi-window-stack"></i><p>Sync between windows</p></a></li>
        <li class="nav-item">
            <a href="#?function=boom" data-fw class="nav-link">
                <i class="nav-icon bi bi-exclamation-triangle text-danger"></i><p>Error 500</p></a></li>
    </ul>
</li>

<li class="nav-item">
    <a href="#?function=page_about" data-fw class="nav-link">
        <i class="nav-icon bi bi-info-circle"></i><p>About</p></a></li>
<li class="nav-item">
    <a href="#?function=do_logout" data-fw class="nav-link">
        <i class="nav-icon bi bi-box-arrow-right"></i><p>Log out</p></a></li>
