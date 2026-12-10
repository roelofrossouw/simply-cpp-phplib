// SC\Xml: XML as JSON by sc-web's sc::web::xml_to_json, the converter sc-pglib's sc_xml_to_jsonb() uses,
// so a SOAP reply converted here and a stored one converted in the database are the same bytes; and
// back, JSON (or a PHP array) as XML by sc::web::json_to_xml:
//
//     $json = SC\Xml::toJson($reply);                      // a SOAP Envelope: its Body's value
//     $data = SC\Xml::toArray($reply, ['root' => 'VehicleValue', 'arrays' => ['Item']]);
//     $rows = SC\Xml::rows($report, 'TxInfAndSts');        // one array per element (1.34)
//     SC\Xml::isXml($text);                                // well-formed? (1.34)
//     $xml = SC\Xml::fromArray(['GetInfo' => ['Id' => '04']], ['soap' => true]);   // (1.34)
//     $vin = SC\Xml::value($reply, 'Result/VinOrChassis', ['trim' => true]);        // one text (1.35)
//     $keys = SC\Xml::keys($reply);         // [['path' => '/R/Id', 'type' => 'string', 'count' => 1], ...] (1.35)
//
// Options, by sc::web::xml_json_options' names: soap, root, arrays, types, prefixes, encoding;
// xml_json_filter's (1.33): strip_empty, drop_keys, drop_values, null_values, trim, nested_xml,
// string_keys, types as a list of keys; xml_json_shape's (1.34): root_fallback, keep_keys, unwrap,
// rename, attribute_prefix, text_key, attributes, date_only, pretty, max_bytes, max_depth;
// xml_json_extra's (1.35): nocase, boolean_values (['Y' => true, ...]), boolean_keys, number_format,
// number_keys, sort_keys; null_result ('json': the text "null"; 'null': PHP null); and on_error,
// 'error' (the default: an SC\Exception), 'null', or 'message' (toJson, toArray and rows, 1.35:
// {"error": "why"} in place of the value, or as the one row). value() takes nocase, trim,
// null_values, encoding and on_error ('error' or 'null'); keys() what toJson does but null_result
// and on_error 'message'. fromArray/fromJson take json_xml_options': root, soap, namespace, declaration, nil,
// attribute_prefix, text_key, pretty. Static methods: nothing is kept between calls.

#include "php_glue.h"

// php_json.h has no extern "C" of its own: without it C++ would look for a mangled php_json_decode_ex.
extern "C" {
#include <ext/json/php_json.h>
#include <zend_smart_str.h>
}

#include <sc/web/xml_json.h>

#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
    enum class kind { xml, rows, json_xml, value, keys };

    struct settings {
        sc::web::xml_json_options options;
        sc::web::xml_json_filter filter;
        sc::web::xml_json_shape shape;
        sc::web::xml_json_extra extra;
        sc::web::json_xml_options to_xml;
        bool null_on_error = false;
        bool message_on_error = false;
        bool null_result = false;
    };

    // The options array as settings; throws std::invalid_argument for a mistake.
    settings read_settings(HashTable *options, const kind what) {
        settings s;
        if (!options) return s;
        const bool xml = what == kind::xml || what == kind::rows || what == kind::keys;
        const bool to_xml = what == kind::json_xml;
        const bool value_options = xml || what == kind::value;
        zend_string *key;
        zval *value;
        ZEND_HASH_FOREACH_STR_KEY_VAL(options, key, value) {
            if (!key) throw std::invalid_argument{"SC\\Xml: options are by name"};
            const std::string name{sc::php::view(key)};
            ZVAL_DEREF(value);
            const auto flag = [&](bool &target) {
                if (Z_TYPE_P(value) != IS_TRUE && Z_TYPE_P(value) != IS_FALSE) throw std::invalid_argument{"SC\\Xml: " + name + " must be true or false"};
                target = Z_TYPE_P(value) == IS_TRUE;
            };
            const auto text = [&](std::string &target) {
                if (Z_TYPE_P(value) == IS_NULL) target.clear();
                else if (Z_TYPE_P(value) == IS_STRING) target = sc::php::view(Z_STR_P(value));
                else throw std::invalid_argument{"SC\\Xml: " + name + " must be a string"};
            };
            const auto count = [&](std::size_t &target) {
                if (Z_TYPE_P(value) != IS_LONG || Z_LVAL_P(value) < 0) throw std::invalid_argument{"SC\\Xml: " + name + " must be a whole number, 0 or more"};
                target = static_cast<std::size_t>(Z_LVAL_P(value));
            };
            // A string or an array of strings
            const auto list = [&](std::vector<std::string> &target) {
                target.clear();
                if (Z_TYPE_P(value) == IS_STRING) {
                    target.emplace_back(sc::php::view(Z_STR_P(value)));
                    return;
                }
                if (Z_TYPE_P(value) != IS_ARRAY) throw std::invalid_argument{"SC\\Xml: " + name + " must be a string or an array of strings"};
                zval *item;
                ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(value), item) {
                    ZVAL_DEREF(item);
                    if (Z_TYPE_P(item) != IS_STRING) throw std::invalid_argument{"SC\\Xml: " + name + " must be a string or an array of strings"};
                    target.emplace_back(sc::php::view(Z_STR_P(item)));
                } ZEND_HASH_FOREACH_END();
            };
            if (name == "on_error") {
                std::string mode;
                text(mode);
                const bool message = what == kind::xml || what == kind::rows;
                if (mode != "error" && mode != "null" && (!message || mode != "message"))
                    throw std::invalid_argument{message ? R"(SC\Xml: on_error must be 'error', 'null' or 'message')" : R"(SC\Xml: on_error must be 'error' or 'null')"};
                s.null_on_error = mode == "null";
                s.message_on_error = mode == "message";
            } else if (value_options && name == "nocase") {
                flag(s.extra.nocase);
            } else if (xml && name == "boolean_values") {
                if (Z_TYPE_P(value) != IS_ARRAY) throw std::invalid_argument{"SC\\Xml: boolean_values must be an array: ['Y' => true, 'N' => false, ...]"};
                s.extra.boolean_values.clear();
                zend_string *written;
                zend_ulong number;
                zval *truth;
                ZEND_HASH_FOREACH_KEY_VAL(Z_ARRVAL_P(value), number, written, truth) {
                    ZVAL_DEREF(truth);
                    if (Z_TYPE_P(truth) != IS_TRUE && Z_TYPE_P(truth) != IS_FALSE) throw std::invalid_argument{"SC\\Xml: boolean_values' values must be true or false"};
                    // PHP keeps a key such as '1' as the number 1
                    s.extra.boolean_values.emplace_back(written ? std::string{sc::php::view(written)} : std::to_string(static_cast<zend_long>(number)), Z_TYPE_P(truth) == IS_TRUE);
                } ZEND_HASH_FOREACH_END();
            } else if (xml && name == "boolean_keys") {
                list(s.extra.boolean_keys);
            } else if (xml && name == "number_format") {
                text(s.extra.number_format);
                if (!s.extra.number_format.empty() && s.extra.number_format != "za" && s.extra.number_format != "en")
                    throw std::invalid_argument{"SC\\Xml: number_format must be 'za' or 'en'"};
            } else if (xml && name == "number_keys") {
                list(s.extra.number_keys);
            } else if (xml && name == "sort_keys") {
                flag(s.extra.sort_keys);
            } else if (what == kind::xml && name == "null_result") {
                std::string mode;
                text(mode);
                if (mode != "json" && mode != "null") throw std::invalid_argument{R"(SC\Xml: null_result must be 'json' or 'null')"};
                s.null_result = mode == "null";
            } else if (xml && name == "soap") {
                flag(s.options.soap);
            } else if (xml && name == "types") {
                if (Z_TYPE_P(value) == IS_TRUE || Z_TYPE_P(value) == IS_FALSE) flag(s.options.types);
                else if (Z_TYPE_P(value) == IS_STRING || Z_TYPE_P(value) == IS_ARRAY) list(s.filter.type_keys); // only these keys
                else throw std::invalid_argument{"SC\\Xml: types must be true, false or a list of keys"};
            } else if (xml && name == "string_keys") {
                list(s.filter.string_keys);
            } else if (xml && name == "strip_empty") {
                flag(s.filter.strip_empty);
            } else if (value_options && name == "trim") {
                flag(s.filter.trim);
            } else if (xml && name == "nested_xml") {
                flag(s.filter.nested_xml);
            } else if (xml && name == "drop_keys") {
                list(s.filter.drop_keys);
            } else if (xml && name == "drop_values") {
                list(s.filter.drop_values);
            } else if (value_options && name == "null_values") {
                list(s.filter.null_values);
            } else if (xml && name == "prefixes") {
                flag(s.options.prefixes);
            } else if (what == kind::xml && name == "root") {
                text(s.options.root);
            } else if (what == kind::xml && name == "root_fallback") {
                flag(s.shape.root_fallback);
            } else if (value_options && name == "encoding") {
                text(s.options.encoding);
            } else if (xml && name == "arrays") {
                list(s.options.arrays);
            } else if (xml && name == "keep_keys") {
                list(s.shape.keep_keys);
            } else if (xml && name == "unwrap") {
                list(s.shape.unwrap);
            } else if (xml && name == "rename") {
                if (Z_TYPE_P(value) != IS_ARRAY) throw std::invalid_argument{"SC\\Xml: rename must be an array: ['pattern' => 'new name', ...]"};
                zend_string *pattern;
                zval *renamed;
                ZEND_HASH_FOREACH_STR_KEY_VAL(Z_ARRVAL_P(value), pattern, renamed) {
                    ZVAL_DEREF(renamed);
                    if (!pattern || Z_TYPE_P(renamed) != IS_STRING) throw std::invalid_argument{"SC\\Xml: rename maps patterns to new names (strings)"};
                    s.shape.rename.emplace_back(sc::php::view(pattern), sc::php::view(Z_STR_P(renamed)));
                } ZEND_HASH_FOREACH_END();
            } else if ((xml || to_xml) && name == "attribute_prefix") {
                text(xml ? s.shape.attribute_prefix : s.to_xml.attribute_prefix);
            } else if ((xml || to_xml) && name == "text_key") {
                text(xml ? s.shape.text_key : s.to_xml.text_key);
                if ((xml ? s.shape.text_key : s.to_xml.text_key).empty()) throw std::invalid_argument{"SC\\Xml: text_key can't be empty"};
            } else if (xml && name == "attributes") {
                flag(s.shape.attributes);
            } else if (xml && name == "date_only") {
                flag(s.shape.date_only);
            } else if ((xml || to_xml) && name == "pretty") {
                flag(xml ? s.shape.pretty : s.to_xml.pretty);
            } else if (xml && name == "max_bytes") {
                count(s.shape.max_bytes);
            } else if (xml && name == "max_depth") {
                count(s.shape.max_depth);
            } else if (to_xml && name == "root") {
                text(s.to_xml.root);
            } else if (to_xml && name == "soap") {
                flag(s.to_xml.soap);
            } else if (to_xml && name == "namespace") {
                text(s.to_xml.ns);
            } else if (to_xml && name == "declaration") {
                flag(s.to_xml.declaration);
            } else if (to_xml && name == "nil") {
                flag(s.to_xml.nil);
            } else {
                throw std::invalid_argument{"SC\\Xml: unknown option " + name};
            }
        } ZEND_HASH_FOREACH_END();
        return s;
    }

    // The JSON text into json; false for what on_error 'null' skips or null_result 'null' makes null. Throws for the rest.
    bool convert(const zend_string *xml, HashTable *options, std::string &json) {
        const settings s = read_settings(options, kind::xml);
        try {
            json = sc::web::xml_to_json(sc::php::view(xml), s.options, s.filter, s.shape, s.extra);
            return !(s.null_result && json == "null");
        } catch (const sc::web::error &problem) {
            if (s.null_on_error) return false;
            if (!s.message_on_error) throw;
            json = sc::web::xml_json_error(problem.what());
            return true;
        }
    }

    // json_decode($json, true) into target; false (an SC\Exception thrown) when it's nested too deeply.
    bool decoded(zval *target, const std::string &json, const char *method) {
        if (php_json_decode_ex(target, json.data(), json.size(), PHP_JSON_OBJECT_AS_ARRAY, 100000) == FAILURE) {
            zval_ptr_dtor(target);
            ZVAL_NULL(target);
            if (EG(exception)) zend_clear_exception();
            zend_throw_exception_ex(sc::php::exception_class, 0, "SC\\Xml::%s(): the document is nested too deeply", method);
            return false;
        }
        return true;
    }

    ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_to_json, 0, 1, IS_STRING, 1)
        ZEND_ARG_TYPE_INFO(0, xml, IS_STRING, 0)
        ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, options, IS_ARRAY, 0, "[]")
    ZEND_END_ARG_INFO()

    ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_to_array, 0, 1, IS_MIXED, 0)
        ZEND_ARG_TYPE_INFO(0, xml, IS_STRING, 0)
        ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, options, IS_ARRAY, 0, "[]")
    ZEND_END_ARG_INFO()

    ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_rows, 0, 2, IS_ARRAY, 1)
        ZEND_ARG_TYPE_INFO(0, xml, IS_STRING, 0)
        ZEND_ARG_TYPE_INFO(0, element, IS_STRING, 0)
        ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, options, IS_ARRAY, 0, "[]")
    ZEND_END_ARG_INFO()

    ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_value, 0, 2, IS_STRING, 1)
        ZEND_ARG_TYPE_INFO(0, xml, IS_STRING, 0)
        ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
        ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, options, IS_ARRAY, 0, "[]")
    ZEND_END_ARG_INFO()

    ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_keys, 0, 1, IS_ARRAY, 1)
        ZEND_ARG_TYPE_INFO(0, xml, IS_STRING, 0)
        ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, options, IS_ARRAY, 0, "[]")
    ZEND_END_ARG_INFO()

    ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_is_xml, 0, 1, _IS_BOOL, 0)
        ZEND_ARG_TYPE_INFO(0, text, IS_STRING, 0)
        ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, encoding, IS_STRING, 0, "''")
    ZEND_END_ARG_INFO()

    ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_from_array, 0, 1, IS_STRING, 1)
        ZEND_ARG_TYPE_INFO(0, data, IS_MIXED, 0)
        ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, options, IS_ARRAY, 0, "[]")
    ZEND_END_ARG_INFO()

    ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_from_json, 0, 1, IS_STRING, 1)
        ZEND_ARG_TYPE_INFO(0, json, IS_STRING, 0)
        ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, options, IS_ARRAY, 0, "[]")
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(xml_to_json) {
        zend_string *xml = nullptr;
        HashTable *options = nullptr;
        ZEND_PARSE_PARAMETERS_START(1, 2)
            Z_PARAM_STR(xml)
            Z_PARAM_OPTIONAL
            Z_PARAM_ARRAY_HT(options)
        ZEND_PARSE_PARAMETERS_END();
        std::string json;
        bool converted = false;
        sc::php::guarded([&] { converted = convert(xml, options, json); });
        if (EG(exception)) RETURN_THROWS();
        if (!converted) RETURN_NULL();
        RETURN_STRINGL(json.data(), json.size());
    }

    // As json_decode(SC\Xml::toJson($xml, $options), true).
    ZEND_NAMED_FUNCTION(xml_to_array) {
        zend_string *xml = nullptr;
        HashTable *options = nullptr;
        ZEND_PARSE_PARAMETERS_START(1, 2)
            Z_PARAM_STR(xml)
            Z_PARAM_OPTIONAL
            Z_PARAM_ARRAY_HT(options)
        ZEND_PARSE_PARAMETERS_END();
        std::string json;
        bool converted = false;
        sc::php::guarded([&] { converted = convert(xml, options, json); });
        if (EG(exception)) RETURN_THROWS();
        if (!converted) RETURN_NULL();
        if (!decoded(return_value, json, "toArray")) RETURN_THROWS();
    }

    // Each element named, as toArray() has its value; null for what on_error 'null' skips.
    ZEND_NAMED_FUNCTION(xml_rows) {
        zend_string *xml = nullptr;
        zend_string *element = nullptr;
        HashTable *options = nullptr;
        ZEND_PARSE_PARAMETERS_START(2, 3)
            Z_PARAM_STR(xml)
            Z_PARAM_STR(element)
            Z_PARAM_OPTIONAL
            Z_PARAM_ARRAY_HT(options)
        ZEND_PARSE_PARAMETERS_END();
        std::vector<std::string> rows;
        bool converted = false;
        sc::php::guarded([&] {
            const settings s = read_settings(options, kind::rows);
            try {
                rows = sc::web::xml_to_json_rows(sc::php::view(xml), sc::php::view(element), s.options, s.filter, s.shape, s.extra);
                converted = true;
            } catch (const sc::web::error &problem) {
                if (!s.null_on_error && !s.message_on_error) throw;
                if (s.message_on_error) {
                    rows.assign(1, sc::web::xml_json_error(problem.what()));
                    converted = true;
                }
            }
        });
        if (EG(exception)) RETURN_THROWS();
        if (!converted) RETURN_NULL();
        array_init_size(return_value, static_cast<uint32_t>(rows.size()));
        for (const auto &row: rows) {
            zval item;
            if (!decoded(&item, row, "rows")) {
                zval_ptr_dtor(return_value);
                RETURN_THROWS();
            }
            add_next_index_zval(return_value, &item);
        }
    }

    // The text of the first element (or attribute) path names; null when it's empty, nil, not there,
    // or what on_error 'null' skips.
    ZEND_NAMED_FUNCTION(xml_value) {
        zend_string *xml = nullptr;
        zend_string *path = nullptr;
        HashTable *options = nullptr;
        ZEND_PARSE_PARAMETERS_START(2, 3)
            Z_PARAM_STR(xml)
            Z_PARAM_STR(path)
            Z_PARAM_OPTIONAL
            Z_PARAM_ARRAY_HT(options)
        ZEND_PARSE_PARAMETERS_END();
        std::optional<std::string> found;
        sc::php::guarded([&] {
            const settings s = read_settings(options, kind::value);
            try {
                found = sc::web::xml_value(sc::php::view(xml), sc::php::view(path), s.options, s.filter, s.extra);
            } catch (const sc::web::error &) {
                if (!s.null_on_error) throw;
            }
        });
        if (EG(exception)) RETURN_THROWS();
        if (!found) RETURN_NULL();
        RETURN_STRINGL(found->data(), found->size());
    }

    // [['path' => '/R/Id', 'type' => 'string', 'count' => 1], ...]; null for what on_error 'null' skips.
    ZEND_NAMED_FUNCTION(xml_keys) {
        zend_string *xml = nullptr;
        HashTable *options = nullptr;
        ZEND_PARSE_PARAMETERS_START(1, 2)
            Z_PARAM_STR(xml)
            Z_PARAM_OPTIONAL
            Z_PARAM_ARRAY_HT(options)
        ZEND_PARSE_PARAMETERS_END();
        std::vector<sc::web::xml_json_key> keys;
        bool converted = false;
        sc::php::guarded([&] {
            const settings s = read_settings(options, kind::keys);
            try {
                keys = sc::web::xml_json_keys(sc::php::view(xml), s.options, s.filter, s.shape, s.extra);
                converted = true;
            } catch (const sc::web::error &) {
                if (!s.null_on_error) throw;
            }
        });
        if (EG(exception)) RETURN_THROWS();
        if (!converted) RETURN_NULL();
        array_init_size(return_value, static_cast<uint32_t>(keys.size()));
        for (const auto &key: keys) {
            zval item;
            array_init_size(&item, 3);
            add_assoc_stringl(&item, "path", key.path.data(), key.path.size());
            add_assoc_stringl(&item, "type", key.type.data(), key.type.size());
            add_assoc_long(&item, "count", static_cast<zend_long>(key.count));
            add_next_index_zval(return_value, &item);
        }
    }

    ZEND_NAMED_FUNCTION(xml_is_xml) {
        zend_string *text = nullptr;
        zend_string *encoding = nullptr;
        ZEND_PARSE_PARAMETERS_START(1, 2)
            Z_PARAM_STR(text)
            Z_PARAM_OPTIONAL
            Z_PARAM_STR(encoding)
        ZEND_PARSE_PARAMETERS_END();
        bool well_formed = false;
        sc::php::guarded([&] { well_formed = sc::web::is_xml(sc::php::view(text), encoding ? std::string{sc::php::view(encoding)} : std::string{}); });
        if (EG(exception)) RETURN_THROWS();
        RETURN_BOOL(well_formed);
    }

    // JSON text as XML; null for what on_error 'null' skips.
    void from_json(zval *return_value, const std::string_view json, HashTable *options) {
        std::string xml;
        bool converted = false;
        sc::php::guarded([&] {
            const settings s = read_settings(options, kind::json_xml);
            try {
                xml = sc::web::json_to_xml(json, s.to_xml);
                converted = true;
            } catch (const sc::web::error &) {
                if (!s.null_on_error) throw;
            }
        });
        if (EG(exception)) return;
        if (!converted) {
            ZVAL_NULL(return_value);
            return;
        }
        ZVAL_STRINGL(return_value, xml.data(), xml.size());
    }

    ZEND_NAMED_FUNCTION(xml_from_json) {
        zend_string *json = nullptr;
        HashTable *options = nullptr;
        ZEND_PARSE_PARAMETERS_START(1, 2)
            Z_PARAM_STR(json)
            Z_PARAM_OPTIONAL
            Z_PARAM_ARRAY_HT(options)
        ZEND_PARSE_PARAMETERS_END();
        from_json(return_value, sc::php::view(json), options);
        if (EG(exception)) RETURN_THROWS();
    }

    // As fromJson(json_encode($data, JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES | JSON_PRESERVE_ZERO_FRACTION)).
    ZEND_NAMED_FUNCTION(xml_from_array) {
        zval *data = nullptr;
        HashTable *options = nullptr;
        ZEND_PARSE_PARAMETERS_START(1, 2)
            Z_PARAM_ZVAL(data)
            Z_PARAM_OPTIONAL
            Z_PARAM_ARRAY_HT(options)
        ZEND_PARSE_PARAMETERS_END();
        smart_str json = {};
        if (php_json_encode(&json, data, PHP_JSON_UNESCAPED_UNICODE | PHP_JSON_UNESCAPED_SLASHES | PHP_JSON_PRESERVE_ZERO_FRACTION) == FAILURE || !json.s) {
            smart_str_free(&json);
            if (!EG(exception)) zend_throw_exception(sc::php::exception_class, "SC\\Xml::fromArray(): the data can't be written as JSON (not UTF-8, or nested too deeply)", 0);
            RETURN_THROWS();
        }
        smart_str_0(&json);
        from_json(return_value, std::string_view{ZSTR_VAL(json.s), ZSTR_LEN(json.s)}, options);
        smart_str_free(&json);
        if (EG(exception)) RETURN_THROWS();
    }

    const zend_function_entry methods[] = {
        ZEND_NAMED_ME(toJson, xml_to_json, arginfo_to_json, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
        ZEND_NAMED_ME(toArray, xml_to_array, arginfo_to_array, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
        ZEND_NAMED_ME(rows, xml_rows, arginfo_rows, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
        ZEND_NAMED_ME(value, xml_value, arginfo_value, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
        ZEND_NAMED_ME(keys, xml_keys, arginfo_keys, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
        ZEND_NAMED_ME(isXml, xml_is_xml, arginfo_is_xml, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
        ZEND_NAMED_ME(fromArray, xml_from_array, arginfo_from_array, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
        ZEND_NAMED_ME(fromJson, xml_from_json, arginfo_from_json, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
        ZEND_FE_END
    };

    void startup() {
        zend_class_entry type;
        INIT_NS_CLASS_ENTRY(type, "SC", "Xml", methods);
        zend_class_entry *registered = zend_register_internal_class(&type);
        registered->ce_flags |= ZEND_ACC_FINAL;
    }
}

sc::php::area sc::php::xml_area() { return {nullptr, startup}; }
