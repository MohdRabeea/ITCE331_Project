<?php
// Status page (UC-11 / UC-12, administrator): live robot status and stop / resume / cancel / unlock.
require 'auth.php'; require 'layout.php'; need('admin');
$msg = '';
if ($_SERVER['REQUEST_METHOD'] === 'POST') {
    $c = $_POST['cmd'] ?? '';
    if (in_array($c, ['stop', 'resume', 'cancel', 'unlock', 'at_station'], true)) {   // FR-13, FR-32, FR-33; at_station: robot carried back
        $r = robot_cmd(['type' => $c]);
        log_event("Admin command: $c (" . (!empty($r['ok']) ? 'ok' : 'failed') . ')');
        $msg = result_msg($r);
    }
}
page_head('Robot status');
if ($msg) flash($msg);
?>
<div class="card"><iframe class="frame" src="status_panel.php"></iframe></div>
<div class="card"><h3>Robot controls</h3>
  <form method="post" class="actions">
    <button class="red" name="cmd" value="stop">Stop robot</button>
    <button name="cmd" value="resume">Resume</button>
    <button class="red" name="cmd" value="cancel">Cancel delivery</button>
    <button class="grey" name="cmd" value="unlock">Unlock compartment (override)</button>
    <button class="grey" name="cmd" value="at_station">Robot back at station</button>
  </form>
  <p class="note">Stop holds the robot where it is; Resume continues the same trip. A cancelled trip stops the robot with the item locked inside. The robot does not drive back by itself: after a delivery or a cancel, carry it to the station and click "Robot back at station".</p>
</div>
<?php page_foot();
