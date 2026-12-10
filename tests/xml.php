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
check(throws(fn() => SC\Xml::toJson('<a/>', ['types' => 1])), 'a flag must be a bool');
check(throws(fn() => SC\Xml::toJson('<a/>', ['arrays' => [1]])), 'arrays must be names');
check(throws(fn() => SC\Xml::toJson('<a/>', ['on_error' => 'skip'])), 'on_error must be error or null');
check(SC\Xml::toJson('<!DOCTYPE a [<!ENTITY x SYSTEM "file:///etc/passwd">]><a>[&x;]</a>') === '{"a":"[]"}', 'external entities are never read');
