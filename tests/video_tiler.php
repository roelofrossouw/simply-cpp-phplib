<?php
// SC\VideoTiler: dashcam clips tiled into one MP4 by their start times.
require __DIR__ . '/check.inc';

use SC\VideoTiler;

$videos = __DIR__ . '/resource/video';
$scratch = sys_get_temp_dir() . '/sc-phplib-video-' . getmypid();
@mkdir($scratch);

// Start times
check(VideoTiler::startOf("$videos/20261209_103000_F.mp4") === '2026-12-09 10:30:00', "a start time from the file name");
check(VideoTiler::startOf("$videos/cabin.mp4") === null, "no start time in the name or the file");

// Tiled: front 10:30:00-02, rear 10:30:01-03, cabin given 10:30:02.5-03.5
$tiler = new VideoTiler(['fps' => 10, 'cell' => [96, 64]]);
check($tiler->add("$videos/20261209_103000_F.mp4", 'Front') === $tiler, 'add() chains');
$tiler->add("$videos/20261209_103001_R.mp4", 'Rear')->add("$videos/cabin.mp4", 'Cabin', '2026-12-09 10:30:02.500');
check($tiler->cameras() === ['Front', 'Rear', 'Cabin'], 'the cameras in order');
check($tiler->start() === '2026-12-09 10:30:00' && $tiler->end() === '2026-12-09 10:30:03.500', 'the start and end');
$made = $tiler->write("$scratch/tiled.mp4");
check($made['width'] === 192 && $made['height'] === 128, 'two columns, two rows: ' . json_encode($made));
check($made['frames'] === 35 && abs($made['seconds'] - 3.5) < 0.001, '3.5 s at 10 a second');
check($made['start'] === '2026-12-09 10:30:00' && $made['end'] === '2026-12-09 10:30:03.500', "the result's times");
$bytes = file_get_contents("$scratch/tiled.mp4");
check(strpos($bytes, 'ftyp') === 4 && strpos($bytes, 'avc1') !== false, 'an H.264 MP4');
check(strpos($bytes, 'moov') < strpos($bytes, 'mdat'), 'its index in front, for browsers');

// A Unix timestamp as a start, and idle time kept
$kept = new VideoTiler(['fps' => 5, 'skip_idle' => false, 'labels' => false, 'columns' => 1]);
$kept->add("$videos/cabin.mp4", 'Cabin', gmmktime(10, 30, 10, 12, 9, 2026))->add("$videos/20261209_103000_F.mp4");
check($kept->cameras() === ['Cabin', '20261209_103000_F'], "a camera named after its file");
$made = $kept->write("$scratch/kept.mp4");
check($made['frames'] === 55 && $made['width'] === 96, 'idle time kept: 11 s at 5 a second, one column');

// Time limit: none left, nothing written
$late = new VideoTiler(['time_limit' => 0.000001]);
$late->add("$videos/20261209_103000_F.mp4");
usleep(1000);
check(throws(fn() => $late->write("$scratch/late.mp4")), 'past its time limit');
check(!file_exists("$scratch/late.mp4") && !file_exists("$scratch/late.mp4.partial.mp4"), 'nothing left after a stopped write');

// Mistakes
check(throws(fn() => (new VideoTiler())->add("$videos/cabin.mp4")), 'no start time');
check(throws(fn() => (new VideoTiler())->add("$videos/cabin.mp4", 'Cabin', '9 December')), 'a start that is not Y-m-d H:i:s');
check(throws(fn() => (new VideoTiler())->add("$scratch/20261209_103000_missing.mp4")), 'a missing file');
check(throws(fn() => (new VideoTiler())->write("$scratch/none.mp4")), 'nothing added');
check(throws(fn() => new VideoTiler(['speed' => 2])), 'an unknown option');
check(throws(fn() => new VideoTiler(['cell' => [100]])), 'a cell without a height');
check(throws(fn() => new VideoTiler(['labels' => 'yes'])), 'labels not a boolean');

array_map('unlink', glob("$scratch/*"));
rmdir($scratch);
