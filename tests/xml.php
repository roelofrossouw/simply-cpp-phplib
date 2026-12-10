<?php
// SC\Xml: XML as JSON (sc::web::xml_to_json, as sc-pglib's sc_xml_to_jsonb), and as PHP arrays.
require __DIR__ . '/check.inc';

$soap = '<s:Envelope xmlns:s="http://schemas.xmlsoap.org/soap/envelope/"><s:Header><h>1</h></s:Header><s:Body>'
      . '<R xmlns="urn:r" xmlns:a="urn:a" xmlns:i="http://www.w3.org/2001/XMLSchema-instance"><a:Id>04012345</a:Id>'
      . '<a:Nil i:nil="true"/><a:Empty/><a:Ok>true</a:Ok><a:Item>1</a:Item><a:Item>2.50</a:Item><a:Unit u="mm">12</a:Unit>'
      . '</R></s:Body></s:Envelope>';

check(SC\Xml::toJson($soap) === '{"R":{"Id":"04012345","Nil":null,"Empty":null,"Ok":"true","Item":["1","2.50"],"Unit":{"@u":"mm","#text":"12"}}}', 'a SOAP Body, prefixes gone, arrays, nulls, attributes');
check(SC\Xml::ToJson($soap) === SC\Xml::toJson($soap), 'ToJson, as PHP names are in any case');
check(SC\Xml::toJson($soap, ['types' => true, 'root' => 'R']) === '{"Id":"04012345","Nil":null,"Empty":null,"Ok":true,"Item":[1,2.50],"Unit":{"@u":"mm","#text":12}}', 'types and root');
check(SC\Xml::toJson($soap, ['soap' => false, 'arrays' => ['Id']]) === '{"Envelope":{"Header":{"h":"1"},"Body":{"R":{"Id":["04012345"],"Nil":null,"Empty":null,"Ok":"true","Item":["1","2.50"],"Unit":{"@u":"mm","#text":"12"}}}}}', 'soap off, arrays');
check(SC\Xml::toJson($soap, ['arrays' => 'Ok', 'prefixes' => true]) === '{"R":{"a:Id":"04012345","a:Nil":null,"a:Empty":null,"a:Ok":["true"],"a:Item":["1","2.50"],"a:Unit":{"@u":"mm","#text":"12"}}}', 'one array by name, prefixes kept');
check(SC\Xml::toJson($soap, ['root' => 'missing']) === 'null', 'a root that isn\'t there is null');
check(SC\Xml::toJson("<?xml version=\"1.0\" encoding=\"ISO-8859-1\"?><a>caf\xE9</a>") === '{"a":"café"}', 'its declared encoding');
check(SC\Xml::toJson("<?xml version=\"1.0\" encoding=\"ISO-8859-1\"?><a>café</a>", ['encoding' => 'UTF-8']) === '{"a":"café"}', 'an encoding given');

$array = SC\Xml::toArray($soap);
check($array === ['R' => ['Id' => '04012345', 'Nil' => null, 'Empty' => null, 'Ok' => 'true', 'Item' => ['1', '2.50'], 'Unit' => ['@u' => 'mm', '#text' => '12']]], 'as an array');
check($array === json_decode(SC\Xml::toJson($soap), true), 'as json_decode() of toJson()');
check(SC\Xml::toArray($soap, ['root' => 'Ok', 'types' => true]) === true, 'one value');
check(SC\Xml::toArray('<a>x</a>', ['root' => 'a']) === 'x', 'a string');

check(throws(fn() => SC\Xml::toJson('<a><b></a>')), 'malformed XML throws SC\Exception');
check(throws(fn() => SC\Xml::toArray('not xml')), 'and from toArray');
check(SC\Xml::toJson('<a><b></a>', ['on_error' => 'null']) === null, "on_error 'null'");
check(SC\Xml::toArray('<a><b></a>', ['on_error' => 'null']) === null, "on_error 'null' in toArray");
check(throws(fn() => SC\Xml::toJson('<a/>', ['colour' => 1])), 'an unknown option throws');
$clean = '<s:Envelope xmlns:s="http://schemas.xmlsoap.org/soap/envelope/"><s:Body><R xmlns:i="http://www.w3.org/2001/XMLSchema-instance"><Date>0001-01-01T00:00:00</Date><DateFieldSpecified>false</DateFieldSpecified><Make i:type="t"> X </Make><Opt i:nil="true"/><Mass>1500</Mass><Id>0401</Id><Dash>-</Dash><Items><Item><Code/></Item><Item><Code>A</Code></Item></Items><Doc>&lt;v&gt;&lt;p&gt;1&lt;/p&gt;&lt;/v&gt;</Doc></R></s:Body></s:Envelope>';
check(SC\Xml::toJson($clean, ['strip_empty' => true, 'drop_keys' => ['*FieldSpecified', '@xmlns*', '@type'], 'drop_values' => ['0001-01-01T00:00:00'], 'null_values' => '-', 'trim' => true, 'nested_xml' => true, 'types' => true, 'string_keys' => ['Id']])
      === '{"R":{"Make":"X","Mass":1500,"Id":"0401","Items":{"Item":[{"Code":"A"}]},"Doc":{"v":{"p":1}}}}', 'the filter options, as sc-pglib has them');
check(SC\Xml::toJson($clean, ['types' => ['Mass', 'p']])
      === '{"R":{"Date":"0001-01-01T00:00:00","DateFieldSpecified":"false","Make":{"@type":"t","#text":" X "},"Opt":null,"Mass":1500,"Id":"0401","Dash":"-","Items":{"Item":[{"Code":null},{"Code":"A"}]},"Doc":"<v><p>1</p></v>"}}', 'types as a list of keys');
check(SC\Xml::toArray('<a><b/></a>', ['strip_empty' => true]) === null, 'nothing left is null');
check(throws(fn() => SC\Xml::toJson('<a/>', ['drop_keys' => 1])), 'a list must be strings');
// 1.34: shapes, rows, a well-formed check, JSON as XML (the same as sc-pglib's checks)
$shape = '<r><Vehicles><Vehicle n="1"><Make>A</Make><Date>2024-05-01T00:00:00</Date><Id>01</Id></Vehicle><Vehicle n="2"><Make>B</Make></Vehicle></Vehicles><Other><Make>C</Make></Other></r>';
check(SC\Xml::toJson($shape, ['unwrap' => 'Vehicles', 'rename' => ['Vehicles' => 'cars'], 'attribute_prefix' => '_', 'date_only' => true])
      === '{"r":{"cars":[{"_n":"1","Make":"A","Date":"2024-05-01","Id":"01"},{"_n":"2","Make":"B"}],"Other":{"Make":"C"}}}', 'unwrap, rename, attribute_prefix, date_only');
check(SC\Xml::toJson($shape, ['keep_keys' => ['Vehicle/Make']]) === '{"r":{"Vehicles":{"Vehicle":[{"Make":"A"},{"Make":"B"}]}}}', 'keep_keys with a path');
check(SC\Xml::toJson($shape, ['root' => 'r/Other']) === '{"Make":"C"}', 'root as a path');
check(SC\Xml::toJson($shape, ['root' => 'missing', 'root_fallback' => true]) === SC\Xml::toJson($shape), 'root_fallback');
check(SC\Xml::toJson('<a><b/></a>', ['strip_empty' => true, 'null_result' => 'null']) === null, "null_result 'null'");
check(SC\Xml::toJson('<a><b/></a>', ['strip_empty' => true]) === 'null', "null_result 'json'");
check(throws(fn() => SC\Xml::toJson('<a>1</a>', ['max_bytes' => 5])), 'max_bytes');
check(SC\Xml::toJson('<a><b><c/></b></a>', ['max_depth' => 2, 'on_error' => 'null']) === null, 'max_depth');
check(SC\Xml::toJson('<a>1</a>', ['pretty' => true]) === "{\n    \"a\": \"1\"\n}", 'pretty');
check(SC\Xml::toJson('<a x="1"><b>2</b></a>', ['attributes' => false, 'text_key' => 'v']) === '{"a":{"b":"2"}}', 'attributes off');
check(SC\Xml::rows('<Doc><Tx><Id>1</Id><Sts>ACCP</Sts></Tx><Tx><Id>2</Id><Sts/></Tx></Doc>', 'Tx', ['strip_empty' => true]) === [['Id' => '1', 'Sts' => 'ACCP'], ['Id' => '2']], 'rows');
check(SC\Xml::rows('<Doc><Tx/></Doc>', 'Missing') === [], 'no rows');
check(SC\Xml::rows('not xml', 'Tx', ['on_error' => 'null']) === null, "rows on_error 'null'");
check(throws(fn() => SC\Xml::rows('<a/>', 'a', ['root' => 'a'])), 'rows take no root');
check(SC\Xml::isXml('<a/>') && !SC\Xml::isXml('error code: 522') && !SC\Xml::isXml('<html><br></html>') && !SC\Xml::isXml('false'), 'isXml');
check(SC\Xml::fromJson('{"a": {"@x": "1", "b": [2.50, null], "c": "t"}}', ['declaration' => false]) === '<a x="1"><b>2.50</b><b/><c>t</c></a>', 'fromJson');
check(SC\Xml::fromArray(['Get' => ['Id' => '04']], ['soap' => true, 'namespace' => 'urn:x'])
      === '<?xml version="1.0" encoding="UTF-8"?><soap:Envelope xmlns:soap="http://schemas.xmlsoap.org/soap/envelope/"><soap:Body><Get xmlns="urn:x"><Id>04</Id></Get></soap:Body></soap:Envelope>', 'fromArray in SOAP');
check(SC\Xml::fromArray(['a' => ['n' => 2.5, 'm' => 3.0, 'k' => 7, 'y' => true, 's' => 'é/x']], ['declaration' => false]) === '<a><n>2.5</n><m>3.0</m><k>7</k><y>true</y><s>é/x</s></a>', 'fromArray: numbers, booleans, UTF-8');
check(throws(fn() => SC\Xml::fromArray(['a' => 1, 'b' => 2])), 'fromArray: one root');
check(SC\Xml::fromArray(['a' => 1, 'b' => 2], ['on_error' => 'null']) === null, "fromArray on_error 'null'");
check(throws(fn() => SC\Xml::fromArray(['a' => "\xff"])), 'fromArray: not UTF-8');
check(SC\Xml::toArray(SC\Xml::fromArray(['a' => ['b' => ['1', '2']]])) === ['a' => ['b' => ['1', '2']]], 'a round trip');
check(throws(fn() => SC\Xml::toJson('<a/>', ['types' => 1])), 'a flag must be a bool');
check(throws(fn() => SC\Xml::toJson('<a/>', ['arrays' => [1]])), 'arrays must be names');
check(throws(fn() => SC\Xml::toJson('<a/>', ['on_error' => 'skip'])), 'on_error must be error or null');
check(SC\Xml::toJson('<!DOCTYPE a [<!ENTITY x SYSTEM "file:///etc/passwd">]><a>[&x;]</a>') === '{"a":"[]"}', 'external entities are never read');

// 1.35: one value, a key survey, the extra options, on_error 'message'
$doc = '<r><Result><Vin> AB1 </Vin><V n="7"/><Blank/><Flag>Y</Flag><Amount>R 1 500,00</Amount></Result></r>';
check(SC\Xml::value($doc, 'Result/Vin', ['trim' => true]) === 'AB1', 'value: an element');
check(SC\Xml::value($doc, 'V/@n') === '7', 'value: an attribute');
check(SC\Xml::value($doc, 'Blank') === null && SC\Xml::value($doc, 'Missing') === null, 'value: empty or missing is null');
check(SC\Xml::value($doc, 'result/vin', ['nocase' => true]) === ' AB1 ', 'value: nocase');
check(throws(fn() => SC\Xml::value('<a><b></a>', 'c')), 'value: bad XML throws');
check(SC\Xml::value('<a><b></a>', 'c', ['on_error' => 'null']) === null, 'value: on_error null');
check(throws(fn() => SC\Xml::value('<a/>', 'a', ['on_error' => 'message'])), 'value: no on_error message');
check(throws(fn() => SC\Xml::value('<a/>', 'a', ['sort_keys' => true])), 'value: only its options');
check(SC\Xml::keys('<r><i><a>1</a></i><i><a>2</a></i><i><a></a></i></r>') === [
    ['path' => '/r', 'type' => 'object', 'count' => 1],
    ['path' => '/r/i', 'type' => 'array', 'count' => 1],
    ['path' => '/r/i/a', 'type' => 'string', 'count' => 2],
    ['path' => '/r/i/a', 'type' => 'null', 'count' => 1],
], 'keys: paths, types and counts');
check(SC\Xml::toJson($doc, ['keep_keys' => ['Flag', 'Amount'], 'boolean_values' => ['Y' => true, 'N' => false], 'number_format' => 'za', 'number_keys' => 'Amount'])
      === '{"r":{"Result":{"Flag":true,"Amount":1500.00}}}', 'boolean_values and number_format');
check(SC\Xml::toJson('<r><a>1</a></r>', ['boolean_values' => ['1' => true]]) === '{"r":{"a":true}}', "boolean_values: a key PHP keeps as a number");
check(SC\Xml::toJson('<r><aa>2</aa><b>1</b></r>', ['sort_keys' => true]) === '{"r":{"b":"1","aa":"2"}}', 'sort_keys');
check(str_starts_with(SC\Xml::toJson('<a><b></a>', ['on_error' => 'message']), '{"error":"'), 'on_error message');
check(array_keys(SC\Xml::toArray('<a><b></a>', ['on_error' => 'message'])) === ['error'], 'on_error message as an array');
check(count(SC\Xml::rows('<r><i>1</i><b></r>', 'i', ['on_error' => 'message'])) === 1, 'rows: on_error message is one row');
check(throws(fn() => SC\Xml::toJson('<a/>', ['number_format' => 'us'])), 'number_format must be za or en');
check(throws(fn() => SC\Xml::toJson('<a/>', ['boolean_values' => ['Y' => 1]])), 'boolean_values must be booleans');
