#include "display.hpp"

#include <cstdint>

#include "bsp/esp-bsp.h"
#include "bsp/touch.h"
#include "driver/spi_master.h"
#include "esp_lcd_co5300.h"
#include "esp_lcd_panel_io.h"
#include "esp_log.h"
#include "esp_lv_adapter.h"

namespace display {

namespace {
constexpr const char* kTag = "display";
// LVGL draws in bands of 12 rows into two small buffers in internal RAM
// (2 x 466 x 12 x 2 bytes = 22 KB), reserved once at start-up. Internal RAM
// is DMA-capable, so frames go to the panel without any copy.
constexpr int kBufferRows = 12;

esp_lcd_panel_io_handle_t g_io = nullptr;
esp_lcd_panel_handle_t g_panel = nullptr;

// CO5300 init sequence, copied from the Waveshare 1.75C BSP (3.0.1).
const std::uint8_t kCmdFe20[] = {0x20};
const std::uint8_t kCmd1910[] = {0x10};
const std::uint8_t kCmd1cA0[] = {0xA0};
const std::uint8_t kCmdFe00[] = {0x00};
const std::uint8_t kCmdC480[] = {0x80};
const std::uint8_t kCmd3a55[] = {0x55};
const std::uint8_t kCmd3500[] = {0x00};
const std::uint8_t kCmd5320[] = {0x20};
const std::uint8_t kCmd51Ff[] = {0xFF};
const std::uint8_t kCmd63Ff[] = {0xFF};
const std::uint8_t kCmd2a[] = {0x00, 0x06, 0x01, 0xD7};
const std::uint8_t kCmd2b[] = {0x00, 0x00, 0x01, 0xD1};
const co5300_lcd_init_cmd_t kInitCmds[] = {
    {0xFE, kCmdFe20, 1, 0},   {0x19, kCmd1910, 1, 0},   {0x1C, kCmd1cA0, 1, 0}, {0xFE, kCmdFe00, 1, 0},
    {0xC4, kCmdC480, 1, 0},   {0x3A, kCmd3a55, 1, 0},   {0x35, kCmd3500, 1, 0}, {0x53, kCmd5320, 1, 0},
    {0x51, kCmd51Ff, 1, 0},   {0x63, kCmd63Ff, 1, 0},   {0x2A, kCmd2a, 4, 0},   {0x2B, kCmd2b, 4, 600},
    {0x11, nullptr, 0, 600},  {0x29, nullptr, 0, 0},
};

// QSPI command word: 0x02 = "write", register in bits 15..8.
std::uint32_t qspi_cmd(std::uint8_t reg) {
    return (0x02u << 24) | (static_cast<std::uint32_t>(reg) << 8);
}

// The CO5300 needs areas that start on even and end on odd coordinates.
void rounder_cb(lv_event_t* e) {
    auto* area = static_cast<lv_area_t*>(lv_event_get_param(e));
    area->x1 = (area->x1 >> 1) << 1;
    area->y1 = (area->y1 >> 1) << 1;
    area->x2 = ((area->x2 >> 1) << 1) + 1;
    area->y2 = ((area->y2 >> 1) << 1) + 1;
}

bool init_panel() {
    spi_bus_config_t bus = {};
    bus.sclk_io_num = BSP_LCD_PCLK;
    bus.data0_io_num = BSP_LCD_DATA0;
    bus.data1_io_num = BSP_LCD_DATA1;
    bus.data2_io_num = BSP_LCD_DATA2;
    bus.data3_io_num = BSP_LCD_DATA3;
    bus.max_transfer_sz = BSP_LCD_H_RES * BSP_LCD_V_RES * BSP_LCD_BITS_PER_PIXEL / 8;
    if (spi_bus_initialize(BSP_LCD_SPI_NUM, &bus, SPI_DMA_CH_AUTO) != ESP_OK) {
        return false;
    }

    esp_lcd_panel_io_spi_config_t io = {};
    io.cs_gpio_num = BSP_LCD_CS;
    io.dc_gpio_num = GPIO_NUM_NC;
    io.spi_mode = 0;
    io.pclk_hz = 40 * 1000 * 1000;
    io.trans_queue_depth = CONFIG_BSP_LCD_TRANS_QUEUE_DEPTH;
    io.lcd_cmd_bits = 32;
    io.lcd_param_bits = 8;
    io.flags.quad_mode = true;
    if (esp_lcd_new_panel_io_spi(static_cast<esp_lcd_spi_bus_handle_t>(BSP_LCD_SPI_NUM), &io, &g_io) != ESP_OK) {
        return false;
    }

    co5300_vendor_config_t vendor = {};
    vendor.init_cmds = kInitCmds;
    vendor.init_cmds_size = sizeof(kInitCmds) / sizeof(kInitCmds[0]);
    vendor.flags.use_qspi_interface = 1;
    esp_lcd_panel_dev_config_t panel = {};
    panel.reset_gpio_num = BSP_LCD_RST;
    panel.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
    panel.bits_per_pixel = BSP_LCD_BITS_PER_PIXEL;
    panel.vendor_config = &vendor;
    if (esp_lcd_new_panel_co5300(g_io, &panel, &g_panel) != ESP_OK) {
        return false;
    }
    esp_lcd_panel_set_gap(g_panel, 0x06, 0);  // CO5300 column offset on this panel
    esp_lcd_panel_reset(g_panel);
    esp_lcd_panel_init(g_panel);
    esp_lcd_panel_disp_on_off(g_panel, true);
    return true;
}
}  // namespace

lv_display_t* start() {
    // The adapter's C macros leave some fields to zero-initialisation.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
    esp_lv_adapter_config_t adapter = ESP_LV_ADAPTER_DEFAULT_CONFIG();
#pragma GCC diagnostic pop
    if (esp_lv_adapter_init(&adapter) != ESP_OK || !init_panel()) {
        ESP_LOGE(kTag, "panel init failed");
        return nullptr;
    }

    esp_lv_adapter_display_config_t disp_cfg = {};
    disp_cfg.panel = g_panel;
    disp_cfg.panel_io = g_io;
    disp_cfg.profile.interface = ESP_LV_ADAPTER_PANEL_IF_OTHER;
    disp_cfg.profile.rotation = ESP_LV_ADAPTER_ROTATE_0;
    disp_cfg.profile.hor_res = BSP_LCD_H_RES;
    disp_cfg.profile.ver_res = BSP_LCD_V_RES;
    disp_cfg.profile.buffer_height = kBufferRows;
    disp_cfg.profile.use_psram = false;  // see kBufferRows
    disp_cfg.profile.enable_ppa_accel = false;
    disp_cfg.profile.require_double_buffer = true;
    disp_cfg.tear_avoid_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_NONE;
    lv_display_t* disp = esp_lv_adapter_register_display(&disp_cfg);
    if (disp == nullptr) {
        ESP_LOGE(kTag, "LVGL display registration failed");
        return nullptr;
    }
    lv_display_add_event_cb(disp, rounder_cb, LV_EVENT_INVALIDATE_AREA, nullptr);

    // Touch: the BSP's helper is fine to use (it doesn't touch the display).
    bsp_display_cfg_t touch_cfg = {};
    touch_cfg.touch_flags.mirror_x = 1;
    touch_cfg.touch_flags.mirror_y = 1;
    esp_lcd_touch_handle_t tp = nullptr;
    if (bsp_touch_new(&touch_cfg, &tp) == ESP_OK && tp != nullptr) {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
        const esp_lv_adapter_touch_config_t t = ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(disp, tp);
#pragma GCC diagnostic pop
        esp_lv_adapter_register_touch(&t);
    } else {
        ESP_LOGW(kTag, "touch init failed");
    }

    set_brightness(100);
    if (esp_lv_adapter_start() != ESP_OK) {
        ESP_LOGE(kTag, "LVGL task start failed");
        return nullptr;
    }
    ESP_LOGI(kTag, "ready (%d-row draw buffers in internal RAM)", kBufferRows);
    return disp;
}

void set_brightness(int percent) {
    if (g_io == nullptr) {
        return;
    }
    percent = percent < 0 ? 0 : (percent > 100 ? 100 : percent);
    const std::uint8_t level = static_cast<std::uint8_t>(percent * 255 / 100);
    esp_lcd_panel_io_tx_param(g_io, qspi_cmd(0x51), &level, 1);
}

esp_lcd_panel_handle_t panel() {
    return g_panel;
}

}  // namespace display
