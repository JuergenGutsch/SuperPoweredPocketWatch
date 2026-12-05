#pragma once

// Display + touch + LVGL start-up for the 1.75C (CO5300 AMOLED over QSPI,
// CST9217 touch). Replaces bsp_display_start() from the Waveshare BSP.
//
// Why our own: the BSP draws into 50-row buffers in PSRAM, and the SPI driver
// copies each band (~47 KB) through a temporary buffer in scarce internal RAM.
// With the speech engine running there is no 47 KB block left and drawing
// fails. Sending straight from PSRAM (`psram_dma_direct`) underflows at
// 40 MHz QSPI [measured]. So we use small permanent draw buffers in internal
// RAM instead. Side benefit: we own the panel handle (needed for panel sleep).
//
// Use bsp_display_lock()/bsp_display_unlock() as before — they only wrap the
// LVGL adapter and work with this display too.

#include "esp_lcd_panel_ops.h"
#include "lvgl.h"

namespace display {

// Initialises SPI bus, panel, touch and the LVGL task. Returns nullptr on error.
lv_display_t* start();

// AMOLED brightness 0..100 % (0 = dark). Safe to call from any task.
void set_brightness(int percent);

esp_lcd_panel_handle_t panel();

}  // namespace display
