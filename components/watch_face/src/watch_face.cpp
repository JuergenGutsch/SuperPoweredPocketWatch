#include "watch_face/watch_face.hpp"

#include <cmath>

#include "watch_core/gear_train.hpp"
#include "watch_face_assets.hpp"

namespace watch_face {

namespace assets = watch_face_assets;

namespace {

// Decorative gear train: the big wheel turns once per minute.
constexpr float kDriverDegreesPerSecond = 6.0f;

lv_color_format_t to_lv_format(assets::Format f) {
    return f == assets::Format::Rgb565 ? LV_COLOR_FORMAT_RGB565 : LV_COLOR_FORMAT_ARGB8888;
}

int bytes_per_pixel(assets::Format f) {
    return f == assets::Format::Rgb565 ? 2 : 4;
}

}  // namespace

lv_obj_t* WatchFace::add_image(lv_obj_t* parent, const assets::Asset& asset, lv_image_dsc_t& dsc,
                               float pivot_screen_x, float pivot_screen_y, bool rotates) {
    const int bpp = bytes_per_pixel(asset.format);
    dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc.header.cf = to_lv_format(asset.format);
    dsc.header.w = asset.width;
    dsc.header.h = asset.height;
    dsc.header.stride = asset.width * bpp;
    dsc.data_size = static_cast<std::uint32_t>(asset.width * asset.height * bpp);
    dsc.data = asset.data;

    lv_obj_t* img = lv_image_create(parent);
    lv_image_set_src(img, &dsc);
    // Place the image so that its pivot lands on the requested screen point.
    lv_obj_set_pos(img, static_cast<int32_t>(std::lround(pivot_screen_x)) - asset.pivot_x,
                   static_cast<int32_t>(std::lround(pivot_screen_y)) - asset.pivot_y);
    if (rotates) {
        lv_image_set_pivot(img, asset.pivot_x, asset.pivot_y);
        lv_image_set_antialias(img, true);
    }
    return img;
}

void WatchFace::rotate(Rotating& r, float degrees) {
    const auto tenths = static_cast<std::int32_t>(std::lround(watch_core::normalize_degrees(degrees) * 10.0f)) % 3600;
    if (tenths != r.tenths) {
        lv_image_set_rotation(r.obj, tenths);
        r.tenths = tenths;
    }
}

WatchFace::WatchFace(lv_obj_t* parent) {
    lv_obj_set_style_bg_color(parent, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(parent, false);

    auto dsc = [this]() -> lv_image_dsc_t& { return dscs_.at(next_dsc_++); };
    const auto c = assets::kCenter;
    const auto sub = assets::kSubDialCenter;
    const auto shadow = assets::kShadowOffset;
    const auto sub_shadow = assets::kSubShadowOffset;

    // Draw order = creation order: dial, gears, the overlay that hides gear
    // parts outside the window, then shadows/hands/caps from bottom to top.
    add_image(parent, assets::kDial, dsc(), 0.0f, 0.0f, false);

    std::size_t g = 0;
    for (const auto& gear : assets::kGears) {
        gears_.at(g++).obj = add_image(parent, *gear.asset, dsc(), gear.center.x, gear.center.y, true);
    }
    add_image(parent, assets::kGearOverlay, dsc(), assets::kGearOverlayOrigin.x, assets::kGearOverlayOrigin.y, false);

    second_shadow_.obj = add_image(parent, assets::kHandSecondShadow, dsc(), sub.x + sub_shadow.x, sub.y + sub_shadow.y, true);
    second_.obj = add_image(parent, assets::kHandSecond, dsc(), sub.x, sub.y, true);
    add_image(parent, assets::kBossSub, dsc(), sub.x, sub.y, false);

    hour_shadow_.obj = add_image(parent, assets::kHandHourShadow, dsc(), c.x + shadow.x, c.y + shadow.y, true);
    hour_.obj = add_image(parent, assets::kHandHour, dsc(), c.x, c.y, true);
    minute_shadow_.obj = add_image(parent, assets::kHandMinuteShadow, dsc(), c.x + shadow.x, c.y + shadow.y, true);
    minute_.obj = add_image(parent, assets::kHandMinute, dsc(), c.x, c.y, true);
    add_image(parent, assets::kBossCenter, dsc(), c.x, c.y, false);
}

void WatchFace::show(const watch_core::TimeOfDay& time) {
    const auto angles = watch_core::hand_angles(time, kBeatsPerSecond);
    rotate(second_shadow_, angles.second);
    rotate(second_, angles.second);
    rotate(hour_shadow_, angles.hour);
    rotate(hour_, angles.hour);
    rotate(minute_shadow_, angles.minute);
    rotate(minute_, angles.minute);

    const double seconds_of_day = time.hour * 3600.0 + time.minute * 60.0 + time.second + time.millisecond / 1000.0;
    const float driver = watch_core::ticking_angle(seconds_of_day, kDriverDegreesPerSecond, kBeatsPerSecond);
    std::size_t g = 0;
    for (const auto& gear : assets::kGears) {
        const float angle = gear.is_driver
                                ? driver
                                : watch_core::driven_gear_angle(driver, assets::kDriverGearTeeth, gear.teeth, gear.phase_deg);
        rotate(gears_.at(g++), angle);
    }
}

}  // namespace watch_face
