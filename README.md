# simply-cpp-phplib

The `sc` PHP extension: simply-cpp's libraries for PHP, in the `SC` namespace. It's a thin
wrapper: the work is done by the modules' shared libraries (sc-html2pdf, sc-pdflite, sc-office, sc-passkey, sc-bootstrap-email, sc-qrencode, sc-http, sc-mime, sc-image (images and video), sc-web, sc-core),
which its package depends on. Apache-2.0, as everything it links is (no AGPL modules).

```php
$pdf = new SC\Html2Pdf($html, [
    'header'   => '<p>#section# - page #Page# of #ToPage#</p>',
    'footer'   => '<p>Confidential</p>',
    'size'     => 'A4',                 // A3, A4, A5, letter, legal, in any case
    'landscape'=> false,
    'margins'  => ['top' => 10, 'right' => 10, 'bottom' => 10, 'left' => 30, 'first_top' => 60], // mm; first_top null: as top
    'css'      => 'body { font-family: Roboto, sans-serif }',
    'base_url' => 'https://www.example.com/',
    'toc_page' => 2,
    'metadata' => ['Title' => 'Invoice', 'Author' => 'Accounts'],
    'user_password' => 'open',          // and 'owner_password'
    'builtin_fonts' => true,            // PDF's built-in Helvetica, Times, Courier: nothing embedded
    'image_resolution' => 150,          // PNGs scaled down to this many pixels an inch (the default; 0 keeps them)
    'time_limit' => 120,                // its own limit, seconds a call (default sc.time_limit, 300; 0: none)
]);
// Long calls pause max_execution_time and give it back afterwards: no set_time_limit(0) needed
$pdf->pageCount();
$pdf->save('/tmp/invoice.pdf');
header('Content-Type: application/pdf');
echo $pdf->output();                    // the PDF as a string
// <img src="qr:,https://example.com/pay/123" style="width: 30mm"> in the HTML is a QR code, drawn sharp

// Existing PDFs written again (sc-pdflite): merged, decorated, protected; any PDF, encrypted or damaged
SC\Pdf::merge(['/tmp/invoice.pdf', $appendix, 'photo.jpg'], '/tmp/invoice.pdf');  // into the first one; a JPEG or PNG a page
SC\Pdf::decorate('/tmp/invoice.pdf', $letterhead, '/tmp/invoice.pdf'); // its pages behind; 'over' for a stamp
SC\Pdf::protect('/tmp/invoice.pdf', '/tmp/invoice.pdf', ['owner_password' => $secret,
                 'permissions' => ['annotate' => true]]);          // print and annotate, nothing else
SC\Pdf::pageCount('/tmp/invoice.pdf');

// Passkeys (sc-passkey, WebAuthn): options for the browser (sc-passkey.js), every check of its answers
$pk = new SC\Passkey('example.com', 'Example', ['https://*.example.com']);
$options = $pk->registrationOptions($userId, 'roelof', 'Roelof', $theirPasskeyIds);   // json_encode() it; keep ['challenge']
$made = $pk->verifyRegistration($answerJson, $challenge);       // id, publicKey, signCount, aaguid, ...: keep it
$used = $pk->verifyAuthentication($answerJson, $challenge, $made['publicKey'], $made['signCount']);
// a failed check: SC\PasskeyException, getReason() 'origin', 'challenge', 'signature', 'counter', ...

// Email HTML (sc-bootstrap-email, bootstrap-email ported): Bootstrap's classes as tables and inlined CSS
$html = SC\BootstrapEmail::format('<body><div class="container"><a class="btn btn-primary" href="...">Open</a></div></body>');

// QR codes (sc-qrencode): SVG or PNG, no image library
$qr = new SC\QrCode('https://example.com/invoice/123');  // correction 'medium'; 'low', 'quartile', 'high'
$svg = $qr->svg(30);                    // 30 mm square; svg() alone has a viewBox only and scales
$png = $qr->png(8);                     // 8 pixels a module, 1 bit a pixel
$qr->version(); $qr->size(); $qr->dark($x, $y);           // and SC\QrCode::binary($bytes)

// Images (sc-image): logos edited as with Imagick, without ImageMagick or Ghostscript; edits chain
$logo = SC\Image::open($upload)->border('white', 10, 10)->trim(5000 / 65535);  // fuzz: Imagick's / 65535
$logo->resize(776, 300, true);          // fitted inside, in proportion; 0 for one side follows the other
SC\Image::blank(776, 300, 'white')->composite($logo, 776 - $logo->width(), 0)->save('logo.jpg');
header('Content-Type: ' . $logo->mimeType()); echo $logo;   // in the format it was read in
// and fromString(), gradient(), crop(), extent(), transparent(), opacity(), flip(), flop(), rotate(),
// pixel(), setPixel(), line(), png(), jpeg(), webp(); JPEG, PNG, GIF, WebP, BMP, TIFF in, metadata never out

// Dashcam videos tiled into one MP4 by when each was recorded (sc-image): H.264, no sound, plays in a browser
$tiler = new SC\VideoTiler(['fps' => 15, 'time_limit' => 1800]);   // also 'cell' => [w, h], 'columns', 'labels', 'skip_idle'
foreach (glob("$dir/*_F.MP4") as $file) $tiler->add($file, 'Front'); // start from the name (20261209_103015_F.MP4); one cell a camera
$tiler->add("$dir/cabin.mp4", 'Cabin', '2026-12-09 10:30:00');      // or given ('Y-m-d H:i:s' or a Unix timestamp)
$made = $tiler->write("$dir/trip.mp4");  // ['width', 'height', 'frames', 'seconds', 'start', 'end']; about a quarter of the footage's length
SC\VideoTiler::startOf($file);           // '2026-12-09 10:30:15', or null

// HTTP (sc-http): REST and SOAP calls, TLS checked, timeouts always, nothing in the logs
$api = new SC\Rest('https://example.com/api/items');
$body = $api->bearer($token)->timeout(10)->post(['name' => 'x'], ['page' => 2]);   // an array as JSON, then ?page=2
if ($api->status() !== 200) error_log($api->status() . ' ' . $api->error());       // 0: no response, error() says why
$api->headers()['content-type']; $api->effectiveUrl(); $api->totalTime();
(new SC\Rest($url))->header('Content-Type', 'application/x-www-form-urlencoded')->post($fields); // a form, as http_build_query()
(new SC\Rest($url))->postMultipart(['note' => 'hi'], ['file' => '/tmp/a.pdf']);   // or ['path' =>, 'filename' =>, 'type' =>]
$xml = (new SC\Rest($location))->header('Content-Type', 'text/xml; charset=utf-8')->header('SOAPAction', '"' . $action . '"')
    ->clientCertificate('/etc/app/client.pem', null, $passphrase)->post($envelope);   // SoapClient's transport
// also get/head/delete($query), put/patch($body), followRedirects(true, 5), connectTimeout(), trust($ca), verifyHost(false), pinnedPublicKey()
(new SC\Rest($url))->timeout(0)->idleTimeout(60)->get();        // no total limit, but not 60 s of silence; errorCode(): curl's number (56: broke while receiving)
// answers come gzip/deflate-compressed when the server offers it, and are undone

// Faces (sc-ai's features, read by the ai-api service on the ai server's GPU; php.ini: sc.ai_url, sc.ai_token_file)
$features = SC\Face::features('/tmp/photo.jpg');         // the largest face's 512 numbers, null without a face
$faces = SC\Face::faces('/tmp/photo.jpg', 5);            // each ['features' => [...], 'box' => ['left', 'top', 'width', 'height']]
$percent = SC\Face::similarity($features, $stored);      // 100 the same face; one person from about 35; no ai-api call
// store json_encode($features) (or a pgvector column) and compare later; the face models are for non-commercial use

// Email (sc-mime): .eml and Outlook .msg read in memory, nothing written
$mail = SC\Mail::open('/var/www/data/in/x.msg');       // or ::fromString($bytes); .eml the same
$mail->subject(); $mail->from()[0]['address']; $mail->to(); $mail->cc(); $mail->date(); // date: unix time or null
$html = $mail->html() ?? nl2br(htmlspecialchars($mail->text() ?? ''));   // a .msg's HTML from its RTF too
foreach ($mail->attachments() as $file)                  // label, type, charset, filename, disposition, content_id, size, ...
    $bytes = $mail->part($file['label']);                // decoded; partText() for text in UTF-8, message() for an attached one
// also parts() (every part, labelled "1", "1.1", "1.2.1" as mailparse), header($name), headers(), SC\Mail::rtfToHtml($rtf)

// Word documents (sc-office): the text, a line a paragraph with its list number as Word shows it ("4.1.2 ...")
$text = SC\Word::text('/tmp/agreement.docx');          // or ::textFromString($bytes); ['headers_footers' => true, 'notes' => true]

// Excel workbooks (sc-office): sheets of cells with their values and formulas, read and written
$book = SC\Excel\Workbook::open('prices.xlsx');        // or ::fromString($bytes)
foreach ($book as $name => $sheet)                       // the sheets, by name
    foreach ($sheet as $r => $row)                       // the rows that have cells (from 0)
        foreach ($row as $c => $cell)                    // the cells that are set
            echo $cell->name, ' ', $cell->value, ' ', $cell->formula;   // B3 18.5 =B2*2
if (isset($book['Prices']['B2'])) $price = $book['Prices']['B2']->value; // or [[1, 1]]
$out = new SC\Excel\Workbook();
$out['Prices']['A1'] = 'Item';          // the sheet added, as with an array
$out['Prices']['B2'] = 18.5;            // null, a number, text or a bool
$out['Prices']['B3']->formula = '=B2*2';
$out['Prices']['B3']->style->font->bold = true;         // or ->style = ['font' => [...], 'background' => '#ddebf7']
$out['Prices']['B3']->style->borders->bottom = 'double'; // or ->borders = 'thin', all four sides
$out['Prices']['B3']->style->numberFormat = '#,##0.00';
$out['Prices']['A1']->style->alignment->horizontal = 'center';
$out['Prices']->width('A', 20);         // in characters, as Excel shows it
unset($out['Prices']['A1']);
$out->save('/tmp/prices.xlsx');         // or $out->output(), the .xlsx as a string

// CSV files (sc-office): read into the same SC\Excel\Sheet, so the code above works on them too
$prices = SC\Csv::open('prices.csv');   // , or ; found; or ::fromString($text), ['delimiter' => ';']
$total = $prices['B2']->value;          // a plain number reads as a number, TRUE/FALSE as a bool
$sheet = SC\Csv::create();              // an empty sheet to fill
SC\Csv::save($out['Prices'], '/tmp/prices.csv');  // any sheet's values; or ::output($sheet)

// XML as JSON (sc-web), byte for byte what sc-pglib's sc_xml_to_jsonb() gives for the same reply
$json = SC\Xml::toJson($reply);         // SOAP: the Body's value; prefixes gone; "04012345" stays a string
// {"GetVehicleInfoResponse":{"GetVehicleInfoResult":{"ApplicationID":"...","ErrorMessage":null,...}}}
$data = SC\Xml::toArray($reply, ['root' => 'VehicleValueInfo', 'arrays' => ['VehicleValue']]);  // as json_decode(..., true)
// options: soap, root, arrays, types (numbers and booleans as JSON's), prefixes, encoding, on_error ('null': null, not an exception)
// cleaning (1.33): strip_empty, drop_keys (['*FieldSpecified', '@type']), drop_values, null_values, trim, nested_xml,
// types as a list of keys, string_keys; as sc-pglib's sc_xml_to_jsonb() options
// shapes (1.34): root as a path ('Result/response'), root_fallback, keep_keys, unwrap, rename, attribute_prefix,
// text_key, attributes, date_only, pretty, max_bytes, max_depth, null_result ('null': null for a JSON null)
// more (1.35): nocase, boolean_values (['Y' => true]), boolean_keys, number_format ('za': 'R 1 500,00'; 'en'),
// number_keys, sort_keys (jsonb's key order), on_error 'message' ({"error": "why"} in its place)
$vin = SC\Xml::value($reply, 'Result/VinOrChassis', ['trim' => true]);  // one text ('V/@n' an attribute); null if missing
$keys = SC\Xml::keys($reply);   // [['path' => '/R/Id', 'type' => 'string', 'count' => 1], ...]
$rows = SC\Xml::rows($report, 'TxInfAndSts', ['strip_empty' => true]);   // one array per element
SC\Xml::isXml($text);                                                    // well-formed XML?
// A UTF-8 byte order mark before <?xml (TransUnion replies before mid-2024) is fine; check with isXml(), not str_starts_with($xml, '<')
$xml = SC\Xml::fromArray(['GetInfo' => ['Id' => '04']], ['soap' => true, 'namespace' => 'http://tempuri.org/']);
// fromJson($json, ...) the same from JSON text; options root, soap, namespace, declaration, nil, attribute_prefix, text_key, pretty, on_error
// attributes are "@name", text beside elements "#text", repeated elements arrays, i:nil and empty ones null

$png = SC\svg_to_png($svg, 800);        // 800 wide; width and height 0 (the default): its own size
SC\base64_encode($bytes);               // SC\base64_decode() throws for text that isn't base64
```

The options are [sc::html2pdf::converter's](https://github.com/roelofrossouw/simply-cpp-html2pdf) by name
(`media`, `toc_title`, `outline`, `split_boxes` and `draw_margins` too); one it doesn't know
throws, so a typo shows. Every failure is an `SC\Exception` (an `Exception`).

**QR codes in the HTML**: an image whose `src` starts with `qr:` is a QR code of what follows,
drawn as vector shapes, so it prints sharp at any size and adds no picture to the PDF. It's
written like a data: URI, `qr:[correction=L|M|Q|H][;margin=N][;base64],<data>`; size it with CSS:

```php
$link = 'https://example.com/pay/' . $invoice;
$html = '<p>Pay online: <img src="qr:,' . htmlspecialchars($link) . '" style="width: 30mm"></p>'
      . '<img src="qr:correction=H;margin=2,' . rawurlencode($ticket) . '" style="width: 20mm">'
      . '<img src="qr:base64,' . base64_encode($bytes) . '" style="width: 25mm">';
$pdf = new SC\Html2Pdf($html, ['footer' => '<img src="qr:,https://example.com" style="width: 12mm">']);
```

- The data is everything after the first comma (without a comma, everything after `qr:`). It's
  percent-decoded as a URL is, so `rawurlencode()` text that has `%`, `"` or other characters
  HTML or URLs give a meaning; `base64` takes it as base64 instead, for bytes.
- `correction` is how much of the code may be damaged and still read: `L` about 7%, `M` (the
  default) 15%, `Q` 25%, `H` 30%; a higher level makes a denser code. `low`, `medium`,
  `quartile` and `high` work too.
- `margin` is the light border around the code in modules, 0 to 100 (4 by default, as the
  standard asks; scanners want some).
- Without a CSS size it's 4 pixels a module. Give it a width (`30mm`); the height follows.
- It works in the header and footer too, and the same code drawn on every page is made once.
- A setting it doesn't know, no data, or more data than a QR code holds (about 2,300 characters
  of text at `M`) throws an `SC\Exception`, so a bad code never reaches the page.

For a QR code outside a PDF (an `<img>` on a web page, a PNG to send), use `SC\QrCode` below.

`SC\Excel\Workbook`, `Sheet` and `Row` are `ArrayAccess`, `IteratorAggregate` and `Countable`, like
sc-office's C++ classes: sheets are found by name ignoring case, cells by name (`"B3"`) or
`[row, column]` from 0, a row's cells by column number or letters (`$row['B']`). A `Cell` has
`row`, `column`, `name`, `value` (numbers are floats; dates are numbers, days since 1899-12-30) and
`formula` (`"=C6"`) and `style`: a `Style` with a `font` (`size` in points, `color`, `bold`,
`italic`, `strike`, `underline`), a `background` and `borders` (`left`, `right`, `top`, `bottom`, `diagonalUp`, `diagonalDown`, each an
`Edge` with a `line` such as `"thin"` or `"double"` and a `color`), an `alignment` (`horizontal`,
`vertical`, `wrap`, `indent`, `rotation`, `stacked`) and a `numberFormat` (Excel's code: `"#,##0.00"`, `"0%"`,
`"yyyy-mm-dd"`), colours as `"#rrggbb"` (set as any CSS colour). `$sheet->height(0, 24)` sets a
row's height in points, `$sheet->merge('A1:D1')` merges cells (`unmerge()`, `$sheet->merged`),
`$sheet->hiddenColumn('E', true)` and `$sheet->hiddenRow(9, true)` hide a column and a row,
`$sheet->freeze('A2')` keeps row 1 in view. `$sheet->width('B', 20)` sets a
column's width in characters, `$sheet->width('B')` reads it. Reading a cell that isn't there gives
a null value and adds nothing; setting its value, formula or style adds it. Sheets, rows, cells and
styles are views into their workbook, which they
keep alive: changing one changes the workbook (`clone $book` makes a separate one). Sheets can't
be removed; cells can (`unset()`).

**Documentation:** the [simply-cpp wiki](https://github.com/roelofrossouw/simply-cpp/wiki)'s
[HTML to PDF guide](https://github.com/roelofrossouw/simply-cpp/wiki/HTML-to-PDF) covers what the
HTML can do.

**IDEs:** `stubs/sc.stub.php`, installed as `/usr/share/doc/simply-cpp-phplib/sc.stub.php`,
describes all of it with types and documentation. Add that folder to PhpStorm's include path
(Settings > PHP > Include Path) or to Intelephense's `intelephense.environment.includePaths`, and
`SC\Html2Pdf`, `SC\Excel\Workbook`, their options and the functions autocomplete. A test checks the stubs against the
extension.

## Install

```bash
curl -fsSL https://apt.roelof.co.za/setup.sh | sudo bash
sudo apt install simply-cpp-phplib
```

The package is built for the PHP its Ubuntu release ships (jammy 8.1, noble 8.3, resolute 8.5)
and depends on that PHP's module API. Installing puts `sc.so` in PHP's extension directory and
`sc.ini` in `/etc/php/<version>/mods-available`, enables it for every SAPI (`phpenmod -s ALL sc`)
and restarts php-fpm when it runs; upgrades restart it again, and removal disables the extension
and restarts it.

### SC\Face's settings

`SC\Face` sends the picture to ai-api's `/faces` route; nothing runs on the web server's CPU. Set where
it is in a php.ini file of your own (system settings: a script can't change them), with the token in a
file only PHP's user can read:

```ini
; /etc/php/8.5/mods-available/sc-ai.ini, enabled with phpenmod sc-ai
sc.ai_url = http://ai.example.com:8092
sc.ai_token_file = /etc/php/sc-ai-token
```

ai-api's firewall must let the web server in. Calls wait at most `sc.time_limit` seconds.

## Adding to it

Each part is one file in `src/` (an "area"): its functions as a `zend_function_entry` table and,
for classes, a `startup()` that registers them, written against PHP's own C API with the helpers
in `src/php_glue.h` (`guarded()` turns C++ exceptions into `SC\Exception`). `src/sc_php.cpp`
lists the areas, so a new one is a file and a line there, plus its module's shared library in
`CMakeLists.txt`. Tests are `tests/*.php`, each run by ctest with only this extension loaded.

## Building

`bash scripts/install.sh` builds, tests and packages it (on Ubuntu it installs `php-dev` and
`php-cli` when missing, and installs the extension; on macOS it builds against Homebrew's PHP
and doesn't install). `-DSC_PHPLIB_PHP_CONFIG=/path/to/php-config` builds for another PHP.
