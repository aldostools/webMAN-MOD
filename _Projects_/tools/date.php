<?php
$now = new DateTime();
$zone = $_GET['zone'] ?? -4;
$hours = (int)$zone + 6;

echo $now->modify($hours . " hour")->format('Y-m-d H:i:s');
# $utc = (int)$hours - 6;
# echo sprintf(" GMT %+03d:00", $utc);
?>