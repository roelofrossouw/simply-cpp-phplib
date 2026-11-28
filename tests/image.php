<?php
// SC\Image: reading and writing every format, the edits, and 1web's Imagick logo recipes done with it.
require __DIR__ . '/check.inc';

use SC\Image;

function rgba(Image $image, int $x, int $y): array { return array_values($image->pixel($x, $y)); }
function near(array $pixel, array $want, int $slack = 0): bool {
    foreach ([0, 1, 2] as $c) if (abs($pixel[$c] - $want[$c]) > $slack) return false;
    return abs($pixel[3] - ($want[3] ?? 1.0)) <= max($slack, 1) / 255;
}
function size(Image $image): string { return $image->width() . 'x' . $image->height(); }

$scratch = sys_get_temp_dir() . '/sc-phplib-image-' . getmypid();
@mkdir($scratch);

// Making and reading
$blank = Image::blank(30, 20, 'transparent');
check(size($blank) === '30x20' && $blank->format() === 'PNG' && $blank->mimeType() === 'image/png', 'a blank image');
check(rgba($blank, 3, 3) === [0, 0, 0, 0.0], 'transparent');
check(near(rgba(Image::blank(2, 2, '#ff800080'), 0, 0), [255, 128, 0, 128 / 255]), '#rrggbbaa');
check(near(rgba(Image::blank(2, 2, 'rgba(10, 20, 30, 0.5)'), 0, 0), [10, 20, 30, 128 / 255]), 'rgba()');
check(near(rgba(Image::blank(2, 2, 'green'), 0, 0), [0, 128, 0]), 'a CSS name');
check(size(Image::blank(10.7, 5.2)) === '10x5', 'float sizes cut, as Imagick does');
check(throws(fn() => Image::blank(5, 5, 'whit')), "text that isn't a colour");
check(throws(fn() => Image::blank(0, 5)), 'a blank image of no size');
check(throws(fn() => new Image(), Error::class), 'made by open(), fromString() or blank()');

$picture = Image::blank(40, 30, 'white')->composite(Image::blank(20, 10, 'rgba(255, 0, 0, 0.5)'), 5, 5);
foreach (['png' => 'PNG', 'jpg' => 'JPEG', 'webp' => 'WEBP', 'bmp' => 'BMP', 'tiff' => 'TIFF'] as $extension => $name) {
    $picture->save("$scratch/picture.$extension", 100);
    $read = Image::open("$scratch/picture.$extension");
    check($read->format() === $name && size($read) === '40x30', "$name read back");
    check(near(rgba($read, 10, 10), [255, 128, 128], 6), "$name keeps its pixels");
    check((string) $read === $read->setFormat($extension)->__toString(), "$name written in its own format by echo");
}
$gif = Image::open(__DIR__ . '/resource/tiny.gif');
check(size($gif) === '4x2' && $gif->format() === 'PNG', "a GIF, written as PNG");
check(rgba($gif, 0, 0) === [255, 0, 0, 1.0] && rgba($gif, 3, 0)[3] === 0.0, "a GIF's colours and transparency");
check(Image::fromString(file_get_contents(__DIR__ . '/resource/tiny.gif'))->width() === 4, 'a GIF from bytes');
check(throws(fn() => Image::fromString('not an image')), 'bytes that are no image');
check(throws(fn() => Image::open("$scratch/no-such.png")), 'a file that is not there');
check(throws(fn() => $picture->setFormat('gif')) && throws(fn() => $picture->setFormat('pdf')), "formats it doesn't write");

// Output: PNG keeps alpha, JPEG is laid on white, no metadata
$half = Image::blank(8, 8, 'rgba(0, 0, 255, 0.5)');
check(str_starts_with($half->png(), "\x89PNG") && near(rgba(Image::fromString($half->png()), 1, 1), [0, 0, 255, 128 / 255], 1), 'PNG with alpha');
check(str_starts_with($half->jpeg(), "\xFF\xD8\xFF") && near(rgba(Image::fromString($half->jpeg(100)), 1, 1), [127, 127, 255], 4), 'JPEG on white');
check(str_starts_with($half->webp(), 'RIFF'), 'WebP');
check(throws(fn() => $half->jpeg(0)) && throws(fn() => $half->webp(101)), 'a quality outside 1 to 100');

// A JPEG with EXIF orientation 6 (turned clockwise): read upright, written without EXIF
$tall = Image::blank(20, 10, 'white')->composite(Image::blank(5, 10, 'black'))->jpeg(95);
$exif = "Exif\0\0II*\0\x08\0\0\0\x01\0\x12\x01\x03\0\x01\0\0\0\x06\0\0\0\0\0\0\0";
$turned = substr($tall, 0, 2) . "\xFF\xE1" . pack('n', strlen($exif) + 2) . $exif . substr($tall, 2);
$upright = Image::fromString($turned);
check(size($upright) === '10x20' && near(rgba($upright, 5, 1), [0, 0, 0], 30), 'EXIF orientation applied');
check(!str_contains($upright->jpeg(), 'Exif') && !str_contains((string) $upright, 'Exif'), 'metadata stripped');

// The edits
$logo = Image::blank(50, 40, 'white')->composite(Image::blank(10, 6, 'black'), 20, 15)->setPixel(2, 2, 'rgb(252,252,252)');
check(size((clone $logo)->trim()) === '28x19', 'trim, exactly');
check(size($logo->trim(1000 / 65535)) === '10x6', 'trim with fuzz 1000 (on 65535)');
check(size(Image::blank(9, 9)->trim(0.1)) === '9x9', 'one colour stays');
check(throws(fn() => $logo->trim(2)), 'a fuzz above 1');
$framed = Image::blank(10, 4, 'black')->border('white', 23, 6);
check(size($framed) === '56x16' && rgba($framed, 22, 6) === [255, 255, 255, 1.0] && rgba($framed, 23, 6) === [0, 0, 0, 1.0], 'border');
check(size((clone $framed)->crop(20, 5, 100, 100)) === '36x11', 'crop, kept to the image');
check(throws(fn() => (clone $framed)->crop(200, 0, 5, 5)), 'a crop missing the image');
$wide = Image::blank(400, 100, 'red');
check(size((clone $wide)->resize(200, 0)) === '200x50' && size((clone $wide)->thumbnail(0, 25)) === '100x25', 'resize and thumbnail in proportion');
check(size((clone $wide)->resize(33, 77)) === '33x77', 'resize to both');
check(size((clone $wide)->resize(100, 100, true)) === '100x25', 'resize fitted inside');
check(size((clone $wide)->resize(776.9, 194.4)) === '776x194', 'float sizes cut');
check(throws(fn() => $wide->resize(0, 0)) && throws(fn() => $wide->resize(-5, 0)), 'resize to nothing');
$shifted = Image::blank(20, 60, 'black')->extent(20, 110, 0, 95 - 60);
check(size($shifted) === '20x110' && rgba($shifted, 0, 34)[0] === 255 && rgba($shifted, 0, 35)[0] === 0 && rgba($shifted, 0, 95)[0] === 255, 'extent: the image at the offset');
check(rgba((clone $shifted)->extent(20, 110, -2, 0), 18, 50)[0] === 255, 'extent: a negative offset');
check(near(rgba(Image::blank(4, 4, 'transparent')->extent(6, 6, 1, 1, 'green'), 2, 2), [0, 128, 0]), 'extent over a background');
check(near(rgba(Image::blank(10, 10)->composite(Image::blank(4, 4, 'rgba(255,0,0,0.5)'), -2, -2), 1, 1), [255, 127, 127], 1), 'composite blends');
check(throws(fn() => Image::blank(2, 2)->composite('x'), TypeError::class), 'composite takes an SC\\Image');
$see_through = Image::blank(10, 10, 'rgb(250,250,250)')->setPixel(5, 5, 'black')->transparent('white', 6500 / 65535);
check(rgba($see_through, 0, 0)[3] === 0.0 && rgba($see_through, 5, 5)[3] === 1.0, 'transparent with fuzz 6500');
check(rgba(Image::blank(3, 3, 'rgb(250,250,250)')->transparent('white'), 0, 0)[3] === 1.0, 'transparent, exactly');
check(abs(rgba($see_through->opacity(0.3), 5, 5)[3] - 0.3) < 0.01, 'opacity');
check(throws(fn() => $see_through->opacity(1.5)), 'opacity above 1');
$fade = Image::gradient(5, 11, 'transparent', 'white');
check(rgba($fade, 0, 0)[3] === 0.0 && near(rgba($fade, 0, 5), [255, 255, 255, 128 / 255], 1) && rgba($fade, 0, 10) === [255, 255, 255, 1.0], 'gradient: white fading in');
$marks = Image::blank(3, 2)->setPixel(0, 0, 'black');
check(rgba($marks->flip(), 0, 1)[0] === 0 && rgba($marks->flop(), 2, 1)[0] === 0, 'flip and flop');
$bar = Image::blank(20, 10, 'black')->setPixel(0, 0, 'red');
check(size($bar->rotate(90)) === '10x20' && rgba($bar, 9, 0) === [255, 0, 0, 1.0], 'rotate clockwise');
check(size(Image::blank(10, 10, 'black')->rotate(45, 'white')) === '15x15', 'rotate: the canvas grows');
check(rgba(Image::blank(10, 10, 'black')->rotate(45, 'white'), 0, 0) === [255, 255, 255, 1.0], 'rotate: corners in the background');
$lined = Image::blank(300, 110)->line(2, 95, 2000, 95, 'green');
check(near(rgba($lined, 100, 95), [0, 128, 0], 2) && rgba($lined, 100, 94) === [255, 255, 255, 1.0], 'a line, one row');
check(rgba(Image::blank(2, 2), 9, 9) === [0, 0, 0, 0.0], 'a pixel outside: transparent');
check(throws(fn() => $lined->line(0, 0, 1, 1, 'black', 0)), 'a line of no width');

// 1web's recipes, as they were with Imagick
// images/contactlogo.php ?x&y: trim, thumbnail in proportion, border, echoed in its format
$upload = Image::blank(600, 400, 'white')->composite(Image::blank(300, 100, '#123456'), 150, 150)->jpeg(95);
file_put_contents("$scratch/logo.jpg", $upload);
$image = Image::open("$scratch/logo.jpg")->trim(1000 / 65535);
check(abs($image->width() - 305) <= 6 && abs($image->height() - 105) <= 6, 'contactlogo: trimmed to the logo (JPEG ringing kept, as Imagick keeps it)');
$image->thumbnail(150, 0)->border('white', 23, 6);
check($image->width() === 196 && abs($image->height() - (int) round(150 * 105 / 305) - 12) <= 3 && $image->mimeType() === 'image/jpeg', 'contactlogo: thumbnail and border');
check(str_starts_with((string) $image, "\xFF\xD8\xFF"), 'contactlogo: echo gives the JPEG');

// images/contactlogo.php ?line: moved on a canvas, a pixel nudged, the guide line drawn
$image = Image::open("$scratch/logo.jpg");
if ($image->height() <= 95) $image->extent($image->width(), 110, 0, 95 - $image->height());
$image->extent($image->width(), min(150, $image->height()) + 5, 0, 5); // move down
$color = $image->pixel(5, 5);
if ($color['r'] == $color['g'] && $color['r'] == $color['b']) {
    array_pop($color);
    $color['r'] = $color['r'] >= 5 ? $color['r'] - 5 : $color['r'] + 5;
    $image->setPixel(5, 5, 'rgb(' . implode(',', $color) . ')');
}
check(rgba($image, 5, 5)[0] === 250, 'contactlogo: the pixel nudged');
$image->line(2, 95, 2000, 95, 'green')->trim(1000 / 65535)->border('white', 10, 10);
check($image->width() > 300 && $image->height() > 20, 'contactlogo: line, trim, border');

// contact/correspondence/letterhead.php: white made transparent, framed, trimmed, fitted, placed right
(clone Image::fromString($upload))->transparent('white', 6500 / 65535)->save("$scratch/logo.png");
check(Image::open("$scratch/logo.png")->pixel(0, 0)['a'] === 0.0, 'letterhead: the PNG is transparent');
$image = Image::fromString($upload)->save("$scratch/logo.png");
$image->border('white', 10, 10)->trim(5000 / 65535);
[$neww, $newh, $oldw, $oldh] = [776, 300, $image->width(), $image->height()];
$ratio = min($neww / $oldw, $newh / $oldh);
$image->resize($oldw * $ratio, $oldh * $ratio)->save("$scratch/logol.jpg");
$canvas = Image::blank($neww, $newh, 'white')->composite($image, $neww - ($oldw * $ratio), ($newh - ($oldh * $ratio)) / 2)->save("$scratch/logo-canvas.jpg");
check(size(Image::open("$scratch/logo-canvas.jpg")) === '776x300', 'letterhead: the canvas');
check(near(rgba($canvas, 770, 150), [0x12, 0x34, 0x56], 12) && near(rgba($canvas, 400, 5), [255, 255, 255], 2), 'letterhead: the logo fitted, centred down');

// images/productlogo2.php: a reflection under the logo
$image = Image::fromString($upload)->trim(1000 / 65535)->thumbnail(200, 0);
$reflection = (clone $image)->flip();
$reflection->crop(0, 0, $reflection->width(), $reflection->height() * 0.9);
$reflection->composite(Image::gradient($reflection->width(), $reflection->height(), 'transparent', 'white'));
$reflection->resize($reflection->width(), $reflection->height() / 3)->opacity(0.3);
$canvas = Image::blank($image->width(), $image->height() * 1.3, 'white')->setFormat('png')
    ->composite($image)->composite($reflection, 0, $image->height());
check(size($canvas) === $image->width() . 'x' . (int) ($image->height() * 1.3) && $canvas->format() === 'PNG', 'productlogo: logo and reflection');
$under = rgba($canvas, 100, $image->height() + 1);
check($under[0] > 0x12 && $under[0] < 255, 'productlogo: the reflection is faint');

// scripts/getanefile.php: a preview turned and written as JPEG, alpha on white
$preview = Image::fromString(Image::blank(30, 10, 'transparent')->png())->rotate(360 - 90, 'white')->jpeg();
check(size(Image::fromString($preview)) === '10x30' && near(rgba(Image::fromString($preview), 5, 5), [255, 255, 255], 2), 'getanefile: turned, on white');

array_map('unlink', glob("$scratch/*"));
rmdir($scratch);
