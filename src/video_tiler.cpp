// SC\VideoTiler: several cameras' videos (a vehicle's dashcams) tiled into one MP4, lined up by when
// each was recorded, by sc-image's sc::image::video_tiler. H.264, no sound, its index in front: a
// browser's <video> plays it while it downloads.
//
//     $tiler = new SC\VideoTiler(['fps' => 15]);
//     $tiler->add("$dir/20261209_103000_F.mp4", 'Front')    // start time from the file name
//           ->add("$dir/20261209_103000_R.mp4", 'Rear')
//           ->add("$dir/cabin.mp4", 'Cabin', '2026-12-09 10:30:00');
//     $made = $tiler->write("$dir/tiled.mp4");               // ['width' => 1920, 'height' => 1080, ...]
//
// Times are wall-clock text, 'Y-m-d H:i:s' (with '.v' milliseconds when there are any), as the
// cameras wrote them, without a time zone; a start may also be given as a Unix timestamp. Writing
// runs with PHP's own timer paused and its own limit, the option 'time_limit' (seconds, 0 for
// none), else sc.time_limit (300): tiling takes about a quarter of the footage's length, so give
// long footage a longer limit, and run it outside a web request. Every failure is an SC\Exception.

#include <cstddef>
#include "php_glue.h"

#include <sc/image/video_tiler.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
    using sc::image::video_tiler;
    using time_point = video_tiler::time_point;

    zend_class_entry *tiler_class = nullptr;
    zend_object_handlers handlers;

    struct tiler_object {
        video_tiler *tiler;
        double time_limit; // seconds; 0 for none
        zend_object std;
    };

    tiler_object *object_of(zend_object *object) {
        return reinterpret_cast<tiler_object *>(reinterpret_cast<char *>(object) - offsetof(tiler_object, std));
    }

    zend_object *create(zend_class_entry *type) {
        auto *self = static_cast<tiler_object *>(zend_object_alloc(sizeof(tiler_object), type));
        self->tiler = nullptr;
        self->time_limit = 0;
        zend_object_std_init(&self->std, type);
        object_properties_init(&self->std, type);
        self->std.handlers = &handlers;
        return &self->std;
    }

    void free_object(zend_object *object) {
        delete object_of(object)->tiler;
        zend_object_std_dtor(object);
    }

    video_tiler &tiler_of(zval *self) {
        auto *tiler = object_of(Z_OBJ_P(self))->tiler;
        if (!tiler) throw std::logic_error{"SC\\VideoTiler: not constructed"};
        return *tiler;
    }

    std::string two(const long long v) { return (v < 10 ? "0" : "") + std::to_string(v); }

    // 2026-12-09 10:30:15, or 2026-12-09 10:30:15.250
    std::string text_of_time(const time_point t) {
        const auto day = std::chrono::floor<std::chrono::days>(t);
        const std::chrono::year_month_day date{day};
        const std::chrono::hh_mm_ss clock{t - day};
        std::string out = std::to_string(static_cast<int>(date.year())) + "-" + two(static_cast<unsigned>(date.month())) + "-" +
                          two(static_cast<unsigned>(date.day())) + " " + two(clock.hours().count()) + ":" + two(clock.minutes().count()) + ":" +
                          two(clock.seconds().count());
        if (const auto ms = clock.subseconds().count()) {
            char part[8];
            std::snprintf(part, sizeof part, ".%03lld", static_cast<long long>(ms));
            out += part;
        }
        return out;
    }

    // 'Y-m-d H:i:s' (or with a T), with an optional fraction of a second; or a Unix timestamp.
    time_point time_of(zval *value) {
        if (Z_TYPE_P(value) == IS_LONG || Z_TYPE_P(value) == IS_DOUBLE) {
            const double seconds = zval_get_double(value);
            if (!std::isfinite(seconds) || std::abs(seconds) > 1e11) throw std::invalid_argument{"SC\\VideoTiler: a start time out of range"};
            return time_point{std::chrono::milliseconds{std::llround(seconds * 1000)}};
        }
        if (Z_TYPE_P(value) != IS_STRING) throw std::invalid_argument{"SC\\VideoTiler: a start time is 'Y-m-d H:i:s' or a Unix timestamp"};
        const std::string text{sc::php::view(Z_STR_P(value))};
        int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0, used = 0;
        char between = 0;
        if (std::sscanf(text.c_str(), "%4d-%2d-%2d%c%2d:%2d:%2d%n", &year, &month, &day, &between, &hour, &minute, &second, &used) != 7 ||
            (between != ' ' && between != 'T'))
            throw std::invalid_argument{"SC\\VideoTiler: '" + text + "' isn't a time 'Y-m-d H:i:s'"};
        long long ms = 0;
        if (text[used] == '.') {
            int digits = 0;
            for (++used; used < static_cast<int>(text.size()) && text[used] >= '0' && text[used] <= '9'; ++used, ++digits)
                if (digits < 3) ms = ms * 10 + (text[used] - '0');
            for (; digits < 3; ++digits) ms *= 10;
        }
        const std::chrono::year_month_day date{std::chrono::year{year}, std::chrono::month{static_cast<unsigned>(month)}, std::chrono::day{static_cast<unsigned>(day)}};
        if (used != static_cast<int>(text.size()) || !date.ok() || hour > 23 || minute > 59 || second > 59)
            throw std::invalid_argument{"SC\\VideoTiler: '" + text + "' isn't a time 'Y-m-d H:i:s'"};
        return std::chrono::sys_days{date} + std::chrono::hours{hour} + std::chrono::minutes{minute} + std::chrono::seconds{second} + std::chrono::milliseconds{ms};
    }

    int whole(zval *value, const char *what, const int lowest) {
        if (Z_TYPE_P(value) != IS_LONG && Z_TYPE_P(value) != IS_DOUBLE) throw std::invalid_argument{std::string{"SC\\VideoTiler: '"} + what + "' must be a number"};
        const double v = zval_get_double(value);
        if (!std::isfinite(v) || v < lowest || v > 100'000) throw std::invalid_argument{std::string{"SC\\VideoTiler: '"} + what + "' is out of range"};
        return static_cast<int>(v);
    }

    bool flag(zval *value, const char *what) {
        if (Z_TYPE_P(value) != IS_TRUE && Z_TYPE_P(value) != IS_FALSE) throw std::invalid_argument{std::string{"SC\\VideoTiler: '"} + what + "' must be true or false"};
        return Z_TYPE_P(value) == IS_TRUE;
    }

    // The options array: fps, cell ([width, height]), columns, labels, skip_idle, time_limit.
    video_tiler::options options_of(HashTable *given, double &time_limit) {
        video_tiler::options settings;
        time_limit = sc::php::default_time_limit();
        if (!given) return settings;
        zend_string *key = nullptr;
        zval *value = nullptr;
        ZEND_HASH_FOREACH_STR_KEY_VAL(given, key, value) {
            const std::string name = key ? std::string{sc::php::view(key)} : std::string{};
            if (Z_TYPE_P(value) == IS_NULL) continue;
            if (name == "fps") {
                if (Z_TYPE_P(value) != IS_LONG && Z_TYPE_P(value) != IS_DOUBLE) throw std::invalid_argument{"SC\\VideoTiler: 'fps' must be a number"};
                settings.fps = zval_get_double(value);
                if (!std::isfinite(settings.fps) || settings.fps < 0 || settings.fps > 120) throw std::invalid_argument{"SC\\VideoTiler: 'fps' is 0 to 120"};
            } else if (name == "cell") {
                if (Z_TYPE_P(value) != IS_ARRAY || zend_hash_num_elements(Z_ARRVAL_P(value)) != 2)
                    throw std::invalid_argument{"SC\\VideoTiler: 'cell' is [width, height]"};
                zval *width = zend_hash_index_find(Z_ARRVAL_P(value), 0), *height = zend_hash_index_find(Z_ARRVAL_P(value), 1);
                if (!width || !height) throw std::invalid_argument{"SC\\VideoTiler: 'cell' is [width, height]"};
                settings.cell = {whole(width, "cell", 2), whole(height, "cell", 2)};
            } else if (name == "columns") settings.columns = whole(value, "columns", 0);
            else if (name == "labels") settings.labels = flag(value, "labels");
            else if (name == "skip_idle") settings.skip_idle = flag(value, "skip_idle");
            else if (name == "time_limit") {
                if (Z_TYPE_P(value) != IS_LONG && Z_TYPE_P(value) != IS_DOUBLE) throw std::invalid_argument{"SC\\VideoTiler: 'time_limit' must be a number of seconds"};
                time_limit = zval_get_double(value);
                if (!std::isfinite(time_limit) || time_limit < 0) throw std::invalid_argument{"SC\\VideoTiler: 'time_limit' must be 0 or more"};
            } else throw std::invalid_argument{"SC\\VideoTiler: no option '" + name + "' (fps, cell, columns, labels, skip_idle, time_limit)"};
        }
        ZEND_HASH_FOREACH_END();
        return settings;
    }

    ZEND_BEGIN_ARG_INFO_EX(arginfo_construct, 0, 0, 0)
        ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, options, IS_ARRAY, 0, "[]")
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(tiler_construct) {
        HashTable *given = nullptr;
        ZEND_PARSE_PARAMETERS_START(0, 1)
            Z_PARAM_OPTIONAL
            Z_PARAM_ARRAY_HT(given)
        ZEND_PARSE_PARAMETERS_END();
        auto *self = object_of(Z_OBJ_P(ZEND_THIS));
        sc::php::guarded([&] {
            double limit = 0;
            auto tiler = std::make_unique<video_tiler>(options_of(given, limit));
            delete self->tiler;
            self->tiler = tiler.release();
            self->time_limit = limit;
        });
    }

    ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_add, 0, 1, IS_STATIC, 0)
        ZEND_ARG_TYPE_INFO(0, file, IS_STRING, 0)
        ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, camera, IS_STRING, 0, "''")
        ZEND_ARG_TYPE_MASK(0, start, MAY_BE_STRING | MAY_BE_LONG | MAY_BE_DOUBLE | MAY_BE_NULL, "null")
    ZEND_END_ARG_INFO()

    // Opens the file (to read its size and length), so it runs with PHP's timer paused too.
    ZEND_NAMED_FUNCTION(tiler_add) {
        zend_string *file = nullptr, *camera = nullptr;
        zval *start = nullptr;
        ZEND_PARSE_PARAMETERS_START(1, 3)
            Z_PARAM_PATH_STR(file)
            Z_PARAM_OPTIONAL
            Z_PARAM_STR(camera)
            Z_PARAM_ZVAL(start)
        ZEND_PARSE_PARAMETERS_END();
        sc::php::guarded_native([&] {
            std::optional<time_point> when;
            if (start && Z_TYPE_P(start) != IS_NULL) when = time_of(start);
            tiler_of(ZEND_THIS).add(std::string{sc::php::view(file)}, camera ? std::string{sc::php::view(camera)} : std::string{}, when);
        });
        if (EG(exception)) RETURN_THROWS();
        RETURN_OBJ_COPY(Z_OBJ_P(ZEND_THIS));
    }

    ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_cameras, 0, 0, IS_ARRAY, 0)
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(tiler_cameras) {
        ZEND_PARSE_PARAMETERS_NONE();
        std::vector<std::string> names;
        sc::php::guarded([&] { names = tiler_of(ZEND_THIS).cameras(); });
        if (EG(exception)) RETURN_THROWS();
        array_init_size(return_value, static_cast<uint32_t>(names.size()));
        for (const auto &name : names) add_next_index_stringl(return_value, name.data(), name.size());
    }

    ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_time, 0, 0, IS_STRING, 0)
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(tiler_start) {
        ZEND_PARSE_PARAMETERS_NONE();
        sc::php::return_guarded_string(return_value, [&] { return text_of_time(tiler_of(ZEND_THIS).start()); });
    }

    ZEND_NAMED_FUNCTION(tiler_end) {
        ZEND_PARSE_PARAMETERS_NONE();
        sc::php::return_guarded_string(return_value, [&] { return text_of_time(tiler_of(ZEND_THIS).end()); });
    }

    ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_write, 0, 1, IS_ARRAY, 0)
        ZEND_ARG_TYPE_INFO(0, file, IS_STRING, 0)
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(tiler_write) {
        zend_string *file = nullptr;
        ZEND_PARSE_PARAMETERS_START(1, 1)
            Z_PARAM_PATH_STR(file)
        ZEND_PARSE_PARAMETERS_END();
        auto *self = object_of(Z_OBJ_P(ZEND_THIS));
        video_tiler::result made;
        sc::php::guarded_native([&] {
            const sc::php::time_limit limit{"SC\\VideoTiler", self->time_limit};
            // Checked as the footage goes by (about every ten seconds of it); throwing stops the
            // write and leaves nothing at file.
            made = tiler_of(ZEND_THIS).write(std::string{sc::php::view(file)}, [&](auto, auto) { limit.check(); });
        });
        if (EG(exception)) RETURN_THROWS();
        array_init_size(return_value, 6);
        add_assoc_long(return_value, "width", made.size.width());
        add_assoc_long(return_value, "height", made.size.height());
        add_assoc_long(return_value, "frames", static_cast<zend_long>(made.frames));
        add_assoc_double(return_value, "seconds", static_cast<double>(made.length.count()) / 1000.0);
        const auto start = text_of_time(made.start), end = text_of_time(made.end);
        add_assoc_stringl(return_value, "start", start.data(), start.size());
        add_assoc_stringl(return_value, "end", end.data(), end.size());
    }

    ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_start_of, 0, 1, IS_STRING, 1)
        ZEND_ARG_TYPE_INFO(0, file, IS_STRING, 0)
    ZEND_END_ARG_INFO()

    // When a video was recorded, from its name or the MP4 itself; null when neither says.
    ZEND_NAMED_FUNCTION(tiler_start_of) {
        zend_string *file = nullptr;
        ZEND_PARSE_PARAMETERS_START(1, 1)
            Z_PARAM_PATH_STR(file)
        ZEND_PARSE_PARAMETERS_END();
        std::optional<time_point> when;
        sc::php::guarded([&] { when = video_tiler::start_of(std::string{sc::php::view(file)}); });
        if (EG(exception)) RETURN_THROWS();
        if (!when) RETURN_NULL();
        const auto text = text_of_time(*when);
        RETURN_STRINGL(text.data(), text.size());
    }

    const zend_function_entry methods[] = {
        ZEND_NAMED_ME(__construct, tiler_construct, arginfo_construct, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(add, tiler_add, arginfo_add, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(cameras, tiler_cameras, arginfo_cameras, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(start, tiler_start, arginfo_time, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(end, tiler_end, arginfo_time, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(write, tiler_write, arginfo_write, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(startOf, tiler_start_of, arginfo_start_of, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
        ZEND_FE_END
    };

    void startup() {
        zend_class_entry type;
        INIT_NS_CLASS_ENTRY(type, "SC", "VideoTiler", methods);
        tiler_class = zend_register_internal_class(&type);
        tiler_class->ce_flags |= ZEND_ACC_FINAL | ZEND_ACC_NOT_SERIALIZABLE | ZEND_ACC_NO_DYNAMIC_PROPERTIES;
        tiler_class->create_object = create;
        std::memcpy(&handlers, zend_get_std_object_handlers(), sizeof(handlers));
        handlers.offset = offsetof(tiler_object, std);
        handlers.free_obj = free_object;
        handlers.clone_obj = nullptr; // a tiler isn't copied
    }
}

sc::php::area sc::php::video_tiler_area() { return {nullptr, startup}; }
