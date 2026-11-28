// SC\Image: images edited the way 1web edits logos with Imagick, by sc-image's sc::image::raster
// (libsc-image's shared library, from its package): read, trimmed, framed, scaled, laid on a canvas
// and written out again, without ImageMagick or Ghostscript.
//
//     $logo = SC\Image::open($upload)->border('white', 10, 10)->trim(5000 / 65535);
//     $logo->resize(776, 300, true);                    // fitted inside, in proportion
//     SC\Image::blank(776, 300, 'white')->composite($logo, 776 - $logo->width(), 0)->save('logo.jpg');
//     header('Content-Type: ' . $image->mimeType()); echo $image;   // in the format it was read in
//
// Edits change the image and return it, so they chain; clone copies it. Colours are CSS text:
// '#rrggbb', '#rrggbbaa', 'rgb()', 'rgba()', a name ('white', 'green', 'transparent'). Sizes and
// offsets may be floats, cut to whole pixels as Imagick does. Every failure is an SC\Exception.

#include <cstddef>
#include "php_glue.h"

#include <zend_interfaces.h>

#include <sc/image/raster.h>

#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>

namespace {
    using sc::image::raster;

    zend_class_entry *image_class = nullptr;
    zend_object_handlers handlers;

    struct image_object {
        raster *picture;
        zend_object std;
    };

    image_object *object_of(zend_object *object) {
        return reinterpret_cast<image_object *>(reinterpret_cast<char *>(object) - offsetof(image_object, std));
    }

    zend_object *create(zend_class_entry *type) {
        auto *self = static_cast<image_object *>(zend_object_alloc(sizeof(image_object), type));
        self->picture = nullptr;
        zend_object_std_init(&self->std, type);
        object_properties_init(&self->std, type);
        self->std.handlers = &handlers;
        return &self->std;
    }

    void free_object(zend_object *object) {
        delete object_of(object)->picture;
        zend_object_std_dtor(object);
    }

    zend_object *clone_object(zend_object *old) {
        zend_object *copy = create(old->ce);
        zend_objects_clone_members(copy, old);
        if (const auto *from = object_of(old)->picture) object_of(copy)->picture = new raster{*from};
        return copy;
    }

    raster &image_of(zval *self) {
        auto *picture = object_of(Z_OBJ_P(self))->picture;
        if (!picture) throw std::logic_error{"SC\\Image: made by open(), fromString() or blank()"};
        return *picture;
    }

    // A new SC\Image holding picture, as the return value.
    void return_image(zval *return_value, raster &&picture) {
        object_init_ex(return_value, image_class);
        object_of(Z_OBJ_P(return_value))->picture = new raster{std::move(picture)};
    }

    // A size or offset, cut to a whole number as Imagick does.
    int whole(const double value, const char *what) {
        if (!std::isfinite(value) || std::abs(value) > 1'000'000)
            throw std::invalid_argument{std::string{"SC\\Image: the "} + what + " is out of range"};
        return static_cast<int>(std::trunc(value));
    }

    int quality_of(const zend_long quality) {
        if (quality < 1 || quality > 100) throw std::invalid_argument{"SC\\Image: the quality is 1 to 100"};
        return static_cast<int>(quality);
    }

    sc::color colour_of(const zend_string *text) { return sc::image::color_of(sc::php::view(text)); }

    // A size from width and height, Imagick's way: 0 follows from the other in proportion; fit
    // makes it the largest that fits inside both, in proportion.
    sc::size_i size_for(const raster &picture, const double width, const double height, const bool fit) {
        const int w = whole(width, "width"), h = whole(height, "height");
        if (w < 0 || h < 0) throw std::invalid_argument{"SC\\Image: the width and height can't be negative"};
        if (w == 0 && h == 0) throw std::invalid_argument{"SC\\Image: a width or height is needed"};
        if (!fit || w == 0 || h == 0) return {w, h};
        const auto now = picture.size();
        const double ratio = std::min(double(w) / now.width(), double(h) / now.height());
        return {std::max(1, static_cast<int>(std::lround(now.width() * ratio))), std::max(1, static_cast<int>(std::lround(now.height() * ratio)))};
    }

    // An edit: body changes the image, which is returned for chaining.
    template<typename Body>
    void edit(zval *self, zval *return_value, Body body) {
        sc::php::guarded([&] { body(image_of(self)); });
        if (EG(exception)) RETURN_THROWS();
        RETURN_OBJ_COPY(Z_OBJ_P(self));
    }

#define SC_IMAGE_RETURNS_STATIC(name, required) ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(name, 0, required, IS_STATIC, 0)
#define SC_IMAGE_NUMBER(name) ZEND_ARG_TYPE_MASK(0, name, MAY_BE_LONG | MAY_BE_DOUBLE, nullptr)
#define SC_IMAGE_NUMBER_DEFAULT(name, value) ZEND_ARG_TYPE_MASK(0, name, MAY_BE_LONG | MAY_BE_DOUBLE, value)

    ZEND_BEGIN_ARG_INFO_EX(arginfo_construct, 0, 0, 0)
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(image_construct) { ZEND_PARSE_PARAMETERS_NONE(); }

    ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_open, 0, 1, SC\\Image, 0)
        ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(image_open) {
        zend_string *path = nullptr;
        ZEND_PARSE_PARAMETERS_START(1, 1)
            Z_PARAM_PATH_STR(path)
        ZEND_PARSE_PARAMETERS_END();
        raster picture;
        sc::php::guarded([&] { picture = raster::open(std::string{sc::php::view(path)}); });
        if (EG(exception)) RETURN_THROWS();
        return_image(return_value, std::move(picture));
    }

    ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_from_string, 0, 1, SC\\Image, 0)
        ZEND_ARG_TYPE_INFO(0, bytes, IS_STRING, 0)
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(image_from_string) {
        zend_string *bytes = nullptr;
        ZEND_PARSE_PARAMETERS_START(1, 1)
            Z_PARAM_STR(bytes)
        ZEND_PARSE_PARAMETERS_END();
        raster picture;
        sc::php::guarded([&] { picture = raster::decode(sc::php::view(bytes)); });
        if (EG(exception)) RETURN_THROWS();
        return_image(return_value, std::move(picture));
    }

    ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_blank, 0, 2, SC\\Image, 0)
        SC_IMAGE_NUMBER(width)
        SC_IMAGE_NUMBER(height)
        ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, colour, IS_STRING, 0, "'white'")
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(image_blank) {
        double width = 0, height = 0;
        zend_string *colour = nullptr;
        ZEND_PARSE_PARAMETERS_START(2, 3)
            Z_PARAM_DOUBLE(width)
            Z_PARAM_DOUBLE(height)
            Z_PARAM_OPTIONAL
            Z_PARAM_STR(colour)
        ZEND_PARSE_PARAMETERS_END();
        raster picture;
        sc::php::guarded([&] {
            picture = raster{{whole(width, "width"), whole(height, "height")}, colour ? colour_of(colour) : sc::color::White};
        });
        if (EG(exception)) RETURN_THROWS();
        return_image(return_value, std::move(picture));
    }

    ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_gradient, 0, 4, SC\\Image, 0)
        SC_IMAGE_NUMBER(width)
        SC_IMAGE_NUMBER(height)
        ZEND_ARG_TYPE_INFO(0, from, IS_STRING, 0)
        ZEND_ARG_TYPE_INFO(0, to, IS_STRING, 0)
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(image_gradient) {
        double width = 0, height = 0;
        zend_string *from = nullptr, *to = nullptr;
        ZEND_PARSE_PARAMETERS_START(4, 4)
            Z_PARAM_DOUBLE(width)
            Z_PARAM_DOUBLE(height)
            Z_PARAM_STR(from)
            Z_PARAM_STR(to)
        ZEND_PARSE_PARAMETERS_END();
        raster picture;
        sc::php::guarded([&] { picture = raster::gradient({whole(width, "width"), whole(height, "height")}, colour_of(from), colour_of(to)); });
        if (EG(exception)) RETURN_THROWS();
        return_image(return_value, std::move(picture));
    }

    ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_long, 0, 0, IS_LONG, 0)
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(image_width) {
        ZEND_PARSE_PARAMETERS_NONE();
        zend_long out = 0;
        sc::php::guarded([&] { out = image_of(ZEND_THIS).size().width(); });
        if (EG(exception)) RETURN_THROWS();
        RETURN_LONG(out);
    }

    ZEND_NAMED_FUNCTION(image_height) {
        ZEND_PARSE_PARAMETERS_NONE();
        zend_long out = 0;
        sc::php::guarded([&] { out = image_of(ZEND_THIS).size().height(); });
        if (EG(exception)) RETURN_THROWS();
        RETURN_LONG(out);
    }

    ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_string, 0, 0, IS_STRING, 0)
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(image_format) {
        ZEND_PARSE_PARAMETERS_NONE();
        sc::php::return_guarded_string(return_value, [&] { return std::string{sc::image::name_of(image_of(ZEND_THIS).format())}; });
    }

    ZEND_NAMED_FUNCTION(image_mime_type) {
        ZEND_PARSE_PARAMETERS_NONE();
        sc::php::return_guarded_string(return_value, [&] { return std::string{sc::image::mime_type_of(image_of(ZEND_THIS).format())}; });
    }

    SC_IMAGE_RETURNS_STATIC(arginfo_set_format, 1)
        ZEND_ARG_TYPE_INFO(0, format, IS_STRING, 0)
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(image_set_format) {
        zend_string *name = nullptr;
        ZEND_PARSE_PARAMETERS_START(1, 1)
            Z_PARAM_STR(name)
        ZEND_PARSE_PARAMETERS_END();
        edit(ZEND_THIS, return_value, [&](raster &picture) {
            const auto type = sc::image::format_of("image." + std::string{sc::php::view(name)});
            if (!type || *type == sc::image::format::gif)
                throw std::invalid_argument{"SC\\Image: the format is png, jpeg, webp, bmp or tiff, not '" + std::string{sc::php::view(name)} + "'"};
            picture.format(*type);
        });
    }

    SC_IMAGE_RETURNS_STATIC(arginfo_trim, 0)
        ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, fuzz, IS_DOUBLE, 0, "0")
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(image_trim) {
        double fuzz = 0;
        ZEND_PARSE_PARAMETERS_START(0, 1)
            Z_PARAM_OPTIONAL
            Z_PARAM_DOUBLE(fuzz)
        ZEND_PARSE_PARAMETERS_END();
        edit(ZEND_THIS, return_value, [&](raster &picture) { picture.trim(fuzz); });
    }

    SC_IMAGE_RETURNS_STATIC(arginfo_border, 3)
        ZEND_ARG_TYPE_INFO(0, colour, IS_STRING, 0)
        SC_IMAGE_NUMBER(x)
        SC_IMAGE_NUMBER(y)
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(image_border) {
        zend_string *colour = nullptr;
        double x = 0, y = 0;
        ZEND_PARSE_PARAMETERS_START(3, 3)
            Z_PARAM_STR(colour)
            Z_PARAM_DOUBLE(x)
            Z_PARAM_DOUBLE(y)
        ZEND_PARSE_PARAMETERS_END();
        edit(ZEND_THIS, return_value, [&](raster &picture) {
            const int across = whole(x, "border"), down = whole(y, "border");
            if (across < 0 || down < 0) throw std::invalid_argument{"SC\\Image: a border can't be negative"};
            picture.border(colour_of(colour), {across, down});
        });
    }

    SC_IMAGE_RETURNS_STATIC(arginfo_resize, 2)
        SC_IMAGE_NUMBER(width)
        SC_IMAGE_NUMBER(height)
        ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, fit, _IS_BOOL, 0, "false")
    ZEND_END_ARG_INFO()

    // resize() and thumbnail() (Imagick's two names) are the same: metadata is never written.
    ZEND_NAMED_FUNCTION(image_resize) {
        double width = 0, height = 0;
        bool fit = false;
        ZEND_PARSE_PARAMETERS_START(2, 3)
            Z_PARAM_DOUBLE(width)
            Z_PARAM_DOUBLE(height)
            Z_PARAM_OPTIONAL
            Z_PARAM_BOOL(fit)
        ZEND_PARSE_PARAMETERS_END();
        edit(ZEND_THIS, return_value, [&](raster &picture) { picture.resize(size_for(picture, width, height, fit)); });
    }

    SC_IMAGE_RETURNS_STATIC(arginfo_crop, 4)
        SC_IMAGE_NUMBER(x)
        SC_IMAGE_NUMBER(y)
        SC_IMAGE_NUMBER(width)
        SC_IMAGE_NUMBER(height)
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(image_crop) {
        double x = 0, y = 0, width = 0, height = 0;
        ZEND_PARSE_PARAMETERS_START(4, 4)
            Z_PARAM_DOUBLE(x)
            Z_PARAM_DOUBLE(y)
            Z_PARAM_DOUBLE(width)
            Z_PARAM_DOUBLE(height)
        ZEND_PARSE_PARAMETERS_END();
        edit(ZEND_THIS, return_value, [&](raster &picture) {
            const int w = whole(width, "width"), h = whole(height, "height");
            if (w <= 0 || h <= 0) throw std::invalid_argument{"SC\\Image: a crop needs a width and height"};
            picture.crop({whole(x, "x"), whole(y, "y"), w, h});
        });
    }

    SC_IMAGE_RETURNS_STATIC(arginfo_extent, 2)
        SC_IMAGE_NUMBER(width)
        SC_IMAGE_NUMBER(height)
        SC_IMAGE_NUMBER_DEFAULT(x, "0")
        SC_IMAGE_NUMBER_DEFAULT(y, "0")
        ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, background, IS_STRING, 0, "'white'")
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(image_extent) {
        double width = 0, height = 0, x = 0, y = 0;
        zend_string *background = nullptr;
        ZEND_PARSE_PARAMETERS_START(2, 5)
            Z_PARAM_DOUBLE(width)
            Z_PARAM_DOUBLE(height)
            Z_PARAM_OPTIONAL
            Z_PARAM_DOUBLE(x)
            Z_PARAM_DOUBLE(y)
            Z_PARAM_STR(background)
        ZEND_PARSE_PARAMETERS_END();
        edit(ZEND_THIS, return_value, [&](raster &picture) {
            picture.extent({whole(width, "width"), whole(height, "height")}, {whole(x, "x"), whole(y, "y")},
                           background ? colour_of(background) : sc::color::White);
        });
    }

    SC_IMAGE_RETURNS_STATIC(arginfo_composite, 1)
        ZEND_ARG_OBJ_INFO(0, image, SC\\Image, 0)
        SC_IMAGE_NUMBER_DEFAULT(x, "0")
        SC_IMAGE_NUMBER_DEFAULT(y, "0")
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(image_composite) {
        zval *over = nullptr;
        double x = 0, y = 0;
        ZEND_PARSE_PARAMETERS_START(1, 3)
            Z_PARAM_OBJECT_OF_CLASS(over, image_class)
            Z_PARAM_OPTIONAL
            Z_PARAM_DOUBLE(x)
            Z_PARAM_DOUBLE(y)
        ZEND_PARSE_PARAMETERS_END();
        edit(ZEND_THIS, return_value, [&](raster &picture) { picture.composite(image_of(over), {whole(x, "x"), whole(y, "y")}); });
    }

    SC_IMAGE_RETURNS_STATIC(arginfo_transparent, 1)
        ZEND_ARG_TYPE_INFO(0, colour, IS_STRING, 0)
        ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, fuzz, IS_DOUBLE, 0, "0")
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(image_transparent) {
        zend_string *colour = nullptr;
        double fuzz = 0;
        ZEND_PARSE_PARAMETERS_START(1, 2)
            Z_PARAM_STR(colour)
            Z_PARAM_OPTIONAL
            Z_PARAM_DOUBLE(fuzz)
        ZEND_PARSE_PARAMETERS_END();
        edit(ZEND_THIS, return_value, [&](raster &picture) { picture.transparent(colour_of(colour), fuzz); });
    }

    SC_IMAGE_RETURNS_STATIC(arginfo_opacity, 1)
        ZEND_ARG_TYPE_INFO(0, opacity, IS_DOUBLE, 0)
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(image_opacity) {
        double opacity = 1;
        ZEND_PARSE_PARAMETERS_START(1, 1)
            Z_PARAM_DOUBLE(opacity)
        ZEND_PARSE_PARAMETERS_END();
        edit(ZEND_THIS, return_value, [&](raster &picture) { picture.opacity(opacity); });
    }

    SC_IMAGE_RETURNS_STATIC(arginfo_none, 0)
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(image_flip) {
        ZEND_PARSE_PARAMETERS_NONE();
        edit(ZEND_THIS, return_value, [](raster &picture) { picture.flip(); });
    }

    ZEND_NAMED_FUNCTION(image_flop) {
        ZEND_PARSE_PARAMETERS_NONE();
        edit(ZEND_THIS, return_value, [](raster &picture) { picture.flop(); });
    }

    SC_IMAGE_RETURNS_STATIC(arginfo_rotate, 1)
        ZEND_ARG_TYPE_INFO(0, degrees, IS_DOUBLE, 0)
        ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, background, IS_STRING, 0, "'white'")
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(image_rotate) {
        double degrees = 0;
        zend_string *background = nullptr;
        ZEND_PARSE_PARAMETERS_START(1, 2)
            Z_PARAM_DOUBLE(degrees)
            Z_PARAM_OPTIONAL
            Z_PARAM_STR(background)
        ZEND_PARSE_PARAMETERS_END();
        edit(ZEND_THIS, return_value, [&](raster &picture) { picture.rotate(degrees, background ? colour_of(background) : sc::color::White); });
    }

    ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_pixel, 0, 2, IS_ARRAY, 0)
        ZEND_ARG_TYPE_INFO(0, x, IS_LONG, 0)
        ZEND_ARG_TYPE_INFO(0, y, IS_LONG, 0)
    ZEND_END_ARG_INFO()

    // ['r' => 0..255, 'g' => .., 'b' => .., 'a' => 0.0..1.0], as Imagick's getColor() gives it.
    ZEND_NAMED_FUNCTION(image_pixel) {
        zend_long x = 0, y = 0;
        ZEND_PARSE_PARAMETERS_START(2, 2)
            Z_PARAM_LONG(x)
            Z_PARAM_LONG(y)
        ZEND_PARSE_PARAMETERS_END();
        sc::color colour;
        sc::php::guarded([&] {
            if (x < INT_MIN || x > INT_MAX || y < INT_MIN || y > INT_MAX) throw std::invalid_argument{"SC\\Image: the point is out of range"};
            colour = image_of(ZEND_THIS).pixel({static_cast<int>(x), static_cast<int>(y)});
        });
        if (EG(exception)) RETURN_THROWS();
        array_init_size(return_value, 4);
        add_assoc_long(return_value, "r", std::lround(colour.red() * 255));
        add_assoc_long(return_value, "g", std::lround(colour.green() * 255));
        add_assoc_long(return_value, "b", std::lround(colour.blue() * 255));
        add_assoc_double(return_value, "a", std::round(colour.alpha() * 255) / 255);
    }

    SC_IMAGE_RETURNS_STATIC(arginfo_set_pixel, 3)
        ZEND_ARG_TYPE_INFO(0, x, IS_LONG, 0)
        ZEND_ARG_TYPE_INFO(0, y, IS_LONG, 0)
        ZEND_ARG_TYPE_INFO(0, colour, IS_STRING, 0)
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(image_set_pixel) {
        zend_long x = 0, y = 0;
        zend_string *colour = nullptr;
        ZEND_PARSE_PARAMETERS_START(3, 3)
            Z_PARAM_LONG(x)
            Z_PARAM_LONG(y)
            Z_PARAM_STR(colour)
        ZEND_PARSE_PARAMETERS_END();
        edit(ZEND_THIS, return_value, [&](raster &picture) {
            if (x < INT_MIN || x > INT_MAX || y < INT_MIN || y > INT_MAX) return;
            picture.pixel({static_cast<int>(x), static_cast<int>(y)}, colour_of(colour));
        });
    }

    SC_IMAGE_RETURNS_STATIC(arginfo_line, 4)
        SC_IMAGE_NUMBER(x1)
        SC_IMAGE_NUMBER(y1)
        SC_IMAGE_NUMBER(x2)
        SC_IMAGE_NUMBER(y2)
        ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, colour, IS_STRING, 0, "'black'")
        ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, width, IS_DOUBLE, 0, "1")
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(image_line) {
        double x1 = 0, y1 = 0, x2 = 0, y2 = 0, width = 1;
        zend_string *colour = nullptr;
        ZEND_PARSE_PARAMETERS_START(4, 6)
            Z_PARAM_DOUBLE(x1)
            Z_PARAM_DOUBLE(y1)
            Z_PARAM_DOUBLE(x2)
            Z_PARAM_DOUBLE(y2)
            Z_PARAM_OPTIONAL
            Z_PARAM_STR(colour)
            Z_PARAM_DOUBLE(width)
        ZEND_PARSE_PARAMETERS_END();
        edit(ZEND_THIS, return_value, [&](raster &picture) {
            for (const double v: {x1, y1, x2, y2, width})
                if (!std::isfinite(v)) throw std::invalid_argument{"SC\\Image: a line's points and width are numbers"};
            if (width <= 0) throw std::invalid_argument{"SC\\Image: a line's width is more than 0"};
            picture.draw(sc::line{{x1, y1}, {x2, y2}}, sc::graphics::stroke{colour ? colour_of(colour) : sc::color::Black, width});
        });
    }

    ZEND_NAMED_FUNCTION(image_png) {
        ZEND_PARSE_PARAMETERS_NONE();
        sc::php::return_guarded_string(return_value, [&] { return image_of(ZEND_THIS).encoded(sc::image::format::png); });
    }

    ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_quality, 0, 0, IS_STRING, 0)
        ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, quality, IS_LONG, 0, "90")
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(image_jpeg) {
        zend_long quality = 90;
        ZEND_PARSE_PARAMETERS_START(0, 1)
            Z_PARAM_OPTIONAL
            Z_PARAM_LONG(quality)
        ZEND_PARSE_PARAMETERS_END();
        sc::php::return_guarded_string(return_value, [&] { return image_of(ZEND_THIS).encoded(sc::image::format::jpeg, quality_of(quality)); });
    }

    ZEND_NAMED_FUNCTION(image_webp) {
        zend_long quality = 90;
        ZEND_PARSE_PARAMETERS_START(0, 1)
            Z_PARAM_OPTIONAL
            Z_PARAM_LONG(quality)
        ZEND_PARSE_PARAMETERS_END();
        sc::php::return_guarded_string(return_value, [&] { return image_of(ZEND_THIS).encoded(sc::image::format::webp, quality_of(quality)); });
    }

    // In format(), as echo $image gives it.
    ZEND_NAMED_FUNCTION(image_to_string) {
        ZEND_PARSE_PARAMETERS_NONE();
        sc::php::return_guarded_string(return_value, [&] { return image_of(ZEND_THIS).encoded(); });
    }

    SC_IMAGE_RETURNS_STATIC(arginfo_save, 1)
        ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
        ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, quality, IS_LONG, 0, "90")
    ZEND_END_ARG_INFO()

    ZEND_NAMED_FUNCTION(image_save) {
        zend_string *path = nullptr;
        zend_long quality = 90;
        ZEND_PARSE_PARAMETERS_START(1, 2)
            Z_PARAM_PATH_STR(path)
            Z_PARAM_OPTIONAL
            Z_PARAM_LONG(quality)
        ZEND_PARSE_PARAMETERS_END();
        edit(ZEND_THIS, return_value, [&](raster &picture) { picture.save(std::string{sc::php::view(path)}, quality_of(quality)); });
    }

    const zend_function_entry methods[] = {
        ZEND_NAMED_ME(__construct, image_construct, arginfo_construct, ZEND_ACC_PRIVATE)
        ZEND_NAMED_ME(open, image_open, arginfo_open, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
        ZEND_NAMED_ME(fromString, image_from_string, arginfo_from_string, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
        ZEND_NAMED_ME(blank, image_blank, arginfo_blank, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
        ZEND_NAMED_ME(gradient, image_gradient, arginfo_gradient, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
        ZEND_NAMED_ME(width, image_width, arginfo_long, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(height, image_height, arginfo_long, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(format, image_format, arginfo_string, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(setFormat, image_set_format, arginfo_set_format, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(mimeType, image_mime_type, arginfo_string, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(trim, image_trim, arginfo_trim, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(border, image_border, arginfo_border, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(resize, image_resize, arginfo_resize, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(thumbnail, image_resize, arginfo_resize, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(crop, image_crop, arginfo_crop, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(extent, image_extent, arginfo_extent, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(composite, image_composite, arginfo_composite, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(transparent, image_transparent, arginfo_transparent, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(opacity, image_opacity, arginfo_opacity, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(flip, image_flip, arginfo_none, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(flop, image_flop, arginfo_none, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(rotate, image_rotate, arginfo_rotate, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(pixel, image_pixel, arginfo_pixel, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(setPixel, image_set_pixel, arginfo_set_pixel, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(line, image_line, arginfo_line, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(png, image_png, arginfo_string, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(jpeg, image_jpeg, arginfo_quality, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(webp, image_webp, arginfo_quality, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(save, image_save, arginfo_save, ZEND_ACC_PUBLIC)
        ZEND_NAMED_ME(__toString, image_to_string, arginfo_string, ZEND_ACC_PUBLIC)
        ZEND_FE_END
    };

    void startup() {
        zend_class_entry type;
        INIT_NS_CLASS_ENTRY(type, "SC", "Image", methods);
        image_class = zend_register_internal_class(&type);
        image_class->ce_flags |= ZEND_ACC_FINAL | ZEND_ACC_NOT_SERIALIZABLE | ZEND_ACC_NO_DYNAMIC_PROPERTIES;
        image_class->create_object = create;
        zend_class_implements(image_class, 1, zend_ce_stringable);
        std::memcpy(&handlers, zend_get_std_object_handlers(), sizeof(handlers));
        handlers.offset = offsetof(image_object, std);
        handlers.free_obj = free_object;
        handlers.clone_obj = clone_object;
    }
}

sc::php::area sc::php::image_area() { return {nullptr, startup}; }
