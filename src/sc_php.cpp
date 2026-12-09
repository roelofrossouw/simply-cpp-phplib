// The sc extension: SC\Exception, the areas' functions and classes, and phpinfo()'s line.

#include "php_glue.h"

#include <ext/standard/info.h>

#include <vector>

namespace sc::php {
    zend_class_entry *exception_class = nullptr;

    namespace {
        // The extension's parts: a new one is a file and a line here.
        const std::vector<area> &areas() {
            static const std::vector<area> all{base64_area(), svg_area(), html2pdf_area(), pdf_area(), excel_area(), passkey_area(), bootstrap_email_area(), qr_code_area(), rest_area(), mail_area(), word_area(), bankserv_area(), face_area(), image_area(), video_tiler_area(), xml_area()};
            return all;
        }

        // Every area's functions in one table, as PHP takes them.
        const zend_function_entry *functions() {
            static const std::vector<zend_function_entry> table = [] {
                std::vector<zend_function_entry> all;
                for (const auto &each: areas()) {
                    for (const auto *entry = each.functions; entry && entry->fname; ++entry) all.push_back(*entry);
                }
                all.push_back(ZEND_FE_END);
                return all;
            }();
            return table.data();
        }
    }
}

// sc.time_limit: a long native call's own limit in seconds (SC\Html2Pdf's 'time_limit' option
// overrides it); 0 for none. See sc::php::time_limit.
// sc.ai_url and sc.ai_token_file: where SC\Face finds ai-api and the file holding its bearer token. System
// settings only (php.ini, a pool's php_admin_value): a script can't send pictures or the token elsewhere.
PHP_INI_BEGIN()
    PHP_INI_ENTRY("sc.time_limit", "300", PHP_INI_ALL, nullptr)
    PHP_INI_ENTRY("sc.ai_url", "", PHP_INI_SYSTEM, nullptr)
    PHP_INI_ENTRY("sc.ai_token_file", "", PHP_INI_SYSTEM, nullptr)
PHP_INI_END()

static PHP_MINIT_FUNCTION(sc) {
    REGISTER_INI_ENTRIES();
    zend_class_entry exception;
    INIT_NS_CLASS_ENTRY(exception, "SC", "Exception", nullptr);
    sc::php::exception_class = zend_register_internal_class_ex(&exception, zend_ce_exception);
    for (const auto &each: sc::php::areas())
        if (each.startup) each.startup();
    return SUCCESS;
}

static PHP_MSHUTDOWN_FUNCTION(sc) {
    UNREGISTER_INI_ENTRIES();
    return SUCCESS;
}

static PHP_MINFO_FUNCTION(sc) {
    php_info_print_table_start();
    php_info_print_table_row(2, "simply-cpp (sc)", "enabled");
    php_info_print_table_row(2, "Version", SC_PHPLIB_VERSION);
    php_info_print_table_row(2, "Provides", "SC\\Html2Pdf, SC\\Pdf, SC\\Rest, SC\\Excel\\Workbook, SC\\Word, SC\\Passkey, SC\\Face, SC\\Image, SC\\VideoTiler, SC\\Xml, SC\\svg_to_png(), SC\\base64_encode(), SC\\base64_decode()");
    php_info_print_table_end();
    DISPLAY_INI_ENTRIES();
}

static zend_module_entry sc_module_entry = {
    STANDARD_MODULE_HEADER,
    "sc",
    nullptr, // the functions, filled in by get_module()
    PHP_MINIT(sc),
    PHP_MSHUTDOWN(sc),
    nullptr,
    nullptr,
    PHP_MINFO(sc),
    SC_PHPLIB_VERSION,
    STANDARD_MODULE_PROPERTIES
};

extern "C" ZEND_DLEXPORT zend_module_entry *get_module() {
    sc_module_entry.functions = sc::php::functions();
    return &sc_module_entry;
}
