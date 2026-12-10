// SC\Xml: XML as JSON by sc-web's sc::web::xml_to_json, the converter sc-pglib's sc_xml_to_jsonb() uses,
// so a SOAP reply converted here and a stored one converted in the database are the same bytes:
//
//     $json = SC\Xml::toJson($reply);                      // a SOAP Envelope: its Body's value
//     $data = SC\Xml::toArray($reply, ['root' => 'VehicleValue', 'arrays' => ['Item']]);
//
// Options, by sc::web::xml_json_options' names: soap, root, arrays, types, prefixes, encoding; since
// 1.33 sc::web::xml_json_filter's: strip_empty, drop_keys, drop_values, null_values, trim, nested_xml,
// string_keys, and types as a list of keys (its type_keys); and on_error, 'error' (the default: an
// SC\Exception) or 'null'. Static methods: nothing is kept
// between calls.

#include "php_glue.h"

// php_json.h has no extern "C" of its own: without it C++ would look for a mangled php_json_decode_ex.
extern "C" {
#include <ext/json/php_json.h>
}

#include <sc/web/xml_json.h>

#include <stdexcept>
#include <string>
#include <vector>

namespace {
    struct settings {
        sc::web::xml_json_options options;
        sc::web::xml_json_filter filter;
        bool null_on_error = false;
    };

    // The options array as settings; throws std::invalid_argument for a mistake.
    settings read_settings(HashTable *options) {
        settings s;
        if (!options) return s;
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
            if (name == "soap") {
                flag(s.options.soap);
            } else if (name == "types") {
                if (Z_TYPE_P(value) == IS_TRUE || Z_TYPE_P(value) == IS_FALSE) flag(s.options.types);
                else if (Z_TYPE_P(value) == IS_STRING || Z_TYPE_P(value) == IS_ARRAY) list(s.filter.type_keys); // only these keys
                else throw std::invalid_argument{"SC\\Xml: types must be true, false or a list of keys"};
            } else if (name == "string_keys") {
                list(s.filter.string_keys);
            } else if (name == "strip_empty") {
                flag(s.filter.strip_empty);
            } else if (name == "trim") {
                flag(s.filter.trim);
            } else if (name == "nested_xml") {
                flag(s.filter.nested_xml);
            } else if (name == "drop_keys") {
                list(s.filter.drop_keys);
            } else if (name == "drop_values") {
                list(s.filter.drop_values);
            } else if (name == "null_values") {
                list(s.filter.null_values);
            } else if (name == "prefixes") {
                flag(s.options.prefixes);
            } else if (name == "root") {
                text(s.options.root);
            } else if (name == "encoding") {
                text(s.options.encoding);
            } else if (name == "arrays") {
                list(s.options.arrays);
            } else if (name == "on_error") {
                std::string mode;
                text(mode);
                if (mode != "error" && mode != "null") throw std::invalid_argument{R"(SC\Xml: on_error must be 'error' or 'null')"};
                s.null_on_error = mode == "null";
            } else {
                throw std::invalid_argument{"SC\\Xml: unknown option " + name};
            }
        } ZEND_HASH_FOREACH_END();
        return s;
    }

    // The JSON text into json; false for XML on_error 'null' skips. Throws for the rest.
    bool convert(const zend_string *xml, HashTable *options, std::string &json) {
        const settings s = read_settings(options);
        try {
            json = sc::web::xml_to_json(sc::php::view(xml), s.options, s.filter);
            return true;
        } catch (const sc::web::error &) {
            if (s.null_on_error) return false;
            throw;
        }
    }

    ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_to_json, 0, 1, IS_STRING, 1)
        ZEND_ARG_TYPE_INFO(0, xml, IS_STRING, 0)
        ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, options, IS_ARRAY, 0, "[]")
    ZEND_END_ARG_INFO()

    ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_to_array, 0, 1, IS_MIXED, 0)
        ZEND_ARG_TYPE_INFO(0, xml, IS_STRING, 0)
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
        if (php_json_decode_ex(return_value, json.data(), json.size(), PHP_JSON_OBJECT_AS_ARRAY, 100000) == FAILURE) {
            zval_ptr_dtor(return_value);
            if (EG(exception)) zend_clear_exception();
            zend_throw_exception(sc::php::exception_class, "SC\\Xml::toArray(): the document is nested too deeply", 0);
            RETURN_THROWS();
        }
    }

    const zend_function_entry methods[] = {
        ZEND_NAMED_ME(toJson, xml_to_json, arginfo_to_json, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
        ZEND_NAMED_ME(toArray, xml_to_array, arginfo_to_array, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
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
