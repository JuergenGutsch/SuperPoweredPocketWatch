#include "watch_face/status_face.hpp"

#include <cstring>
#include <string>

namespace watch_face {

namespace {

constexpr std::uint32_t kBrass = 0xC9A45C;
constexpr std::uint32_t kText = 0xE8E0D0;
constexpr std::uint32_t kDim = 0x8F877A;
constexpr int kTextWidth = 340;  // stays inside the round screen

// A centred line `y` pixels below the top of the screen.
lv_obj_t* make_label(lv_obj_t* parent, const lv_font_t* font, std::uint32_t color, int y) {
    lv_obj_t* label = lv_label_create(parent);
    lv_obj_set_width(label, kTextWidth);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, y);
    lv_label_set_text(label, "");
    return label;
}

void set_text(lv_obj_t* label, const std::string& text) {
    if (std::strcmp(lv_label_get_text(label), text.c_str()) != 0) {
        lv_label_set_text(label, text.c_str());
    }
}

// Battery icon matching the charge level.
const char* battery_symbol(const watch_core::PowerStatus& p) {
    if (p.charge == watch_core::ChargeState::Charging) {
        return LV_SYMBOL_CHARGE;
    }
    if (p.percent < 0 || p.percent > 85) {
        return LV_SYMBOL_BATTERY_FULL;
    }
    if (p.percent > 60) {
        return LV_SYMBOL_BATTERY_3;
    }
    if (p.percent > 35) {
        return LV_SYMBOL_BATTERY_2;
    }
    return p.percent > 10 ? LV_SYMBOL_BATTERY_1 : LV_SYMBOL_BATTERY_EMPTY;
}

}  // namespace

StatusFace::StatusFace() {
    screen_ = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(screen_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(screen_, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(screen_, false);  // otherwise a swipe would scroll instead

    lv_obj_t* title = make_label(screen_, &lv_font_montserrat_20, kBrass, 48);
    lv_label_set_text(title, "STATUS");

    battery_ = make_label(screen_, &lv_font_montserrat_28, kText, 96);
    battery_detail_ = make_label(screen_, &lv_font_montserrat_20, kDim, 134);
    usb_ = make_label(screen_, &lv_font_montserrat_20, kText, 184);
    wifi_ = make_label(screen_, &lv_font_montserrat_28, kText, 250);
    lv_label_set_long_mode(wifi_, LV_LABEL_LONG_MODE_DOTS);  // long network names
    lv_obj_set_height(wifi_, lv_font_montserrat_28.line_height);
    wifi_detail_ = make_label(screen_, &lv_font_montserrat_20, kDim, 292);

    lv_obj_t* hint = make_label(screen_, &lv_font_montserrat_20, kBrass, 392);
    lv_label_set_text(hint, LV_SYMBOL_RIGHT " clock");  // swipe right to go back
}

void StatusFace::show(const watch_core::PowerStatus& power, const watch_core::StatusText& text) {
    set_text(battery_, power.battery ? std::string(battery_symbol(power)) + "  " + text.battery : text.battery);
    set_text(battery_detail_, text.battery_detail);
    set_text(usb_, power.usb ? std::string(LV_SYMBOL_USB "  ") + text.usb : text.usb);
    set_text(wifi_, std::string(LV_SYMBOL_WIFI "  ") + text.wifi);
    set_text(wifi_detail_, text.wifi_detail);
}

}  // namespace watch_face
