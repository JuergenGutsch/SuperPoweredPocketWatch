#include "watch_face/ai_face.hpp"

#include <cmath>

#include "ai_face_assets.hpp"
#include "watch_core/ai_visuals.hpp"

namespace watch_face {

namespace assets = ai_face_assets;

namespace {
// The line objects cover the trace area; points are relative to them.
constexpr int kMargin = 8;
constexpr int kLineW = 2 * assets::kTraceHalfWidth + 2 * kMargin;
constexpr int kLineH = 2 * assets::kTraceAmplitude + 2 * kMargin;

void init_dsc(lv_image_dsc_t& dsc, const std::uint8_t* data, int w, int h, lv_color_format_t cf, int bpp) {
    dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc.header.cf = cf;
    dsc.header.w = w;
    dsc.header.h = h;
    dsc.header.stride = w * bpp;
    dsc.data_size = static_cast<std::uint32_t>(w * h * bpp);
    dsc.data = data;
}

lv_obj_t* make_line(lv_obj_t* parent, int width, lv_opa_t opa) {
    lv_obj_t* line = lv_line_create(parent);
    lv_obj_set_pos(line, static_cast<int32_t>(assets::kScopeCenterX) - kLineW / 2,
                   static_cast<int32_t>(assets::kScopeCenterY) - kLineH / 2);
    lv_obj_set_size(line, kLineW, kLineH);
    lv_obj_set_style_line_width(line, width, 0);
    lv_obj_set_style_line_color(line, lv_color_hex(assets::kTraceColor), 0);
    lv_obj_set_style_line_opa(line, opa, 0);
    lv_obj_set_style_line_rounded(line, true, 0);
    return line;
}
}  // namespace

AiFace::AiFace() {
    screen_ = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(screen_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(screen_, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(screen_, false);

    init_dsc(background_dsc_, scope_background_bin_start, assets::kBackgroundSize, assets::kBackgroundSize,
             LV_COLOR_FORMAT_RGB565, 2);
    lv_obj_t* bg = lv_image_create(screen_);
    lv_image_set_src(bg, &background_dsc_);
    lv_obj_set_pos(bg, 0, 0);

    trace_ = make_line(screen_, 2, LV_OPA_COVER);

    init_dsc(lamp_dsc_, scope_lamp_lit_bin_start, assets::kLampLitSize, assets::kLampLitSize,
             LV_COLOR_FORMAT_ARGB8888, 4);
    lamp_ = lv_image_create(screen_);
    lv_image_set_src(lamp_, &lamp_dsc_);
    lv_obj_set_pos(lamp_, static_cast<int32_t>(assets::kLampCenterX) - assets::kLampLitSize / 2,
                   static_cast<int32_t>(assets::kLampCenterY) - assets::kLampLitSize / 2);

    std::array<float, kTracePoints> flat{};
    set_trace(flat);
    trace_flat_ = true;
}

void AiFace::set_trace(const std::array<float, kTracePoints>& y) {
    for (int i = 0; i < kTracePoints; ++i) {
        points_[i].x = kMargin + static_cast<float>(i) * (2.0f * assets::kTraceHalfWidth) / (kTracePoints - 1);
        points_[i].y = kLineH / 2.0f - y[i];  // screen y grows downwards
    }
    lv_line_set_points(trace_, points_.data(), kTracePoints);
}

void AiFace::show(watch_core::AiState state, std::uint32_t now_ms, std::span<const std::int16_t> recent_audio) {
    if (state == watch_core::AiState::Talking) {
        // Fake oscilloscope: cheap to draw, follows how loud Nova is (fast attack, slower decay).
        const float target = watch_core::scope_level(recent_audio);
        level_ += (target - level_) * (target > level_ ? 0.6f : 0.25f);
        std::array<float, kTracePoints> y{};
        watch_core::make_synthetic_trace(level_, now_ms, y, static_cast<float>(assets::kTraceAmplitude));
        set_trace(y);
        trace_flat_ = false;
    } else if (!trace_flat_) {
        level_ = 0.0f;
        std::array<float, kTracePoints> flat{};
        set_trace(flat);
        trace_flat_ = true;
    }

    const int opa = watch_core::lamp_opacity(state, now_ms);
    if (opa != lamp_opa_) {
        lv_obj_set_style_image_opa(lamp_, static_cast<lv_opa_t>(opa), 0);
        if ((opa == 0) != (lamp_opa_ == 0)) {
            lv_obj_set_hidden(lamp_, opa == 0);
        }
        lamp_opa_ = opa;
    }
}

}  // namespace watch_face
