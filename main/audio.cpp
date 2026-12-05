#include "audio.hpp"

#include "bsp/esp-bsp.h"
#include "driver/i2s_std.h"
#include "esp_log.h"

namespace {
constexpr const char* kTag = "audio";
constexpr int kDefaultVolume = 60;      // percent
constexpr float kMicGainDb = 30.0f;     // ES7210 analog gain
}  // namespace

bool Audio::begin() {
    // The BSP defaults to 22.05 kHz; we need 16 kHz, so pass our own config.
    i2s_std_config_t cfg{};
    cfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(kSampleRate);
    cfg.slot_cfg = I2S_STD_PHILIP_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO);
    cfg.gpio_cfg.mclk = BSP_I2S_MCLK;
    cfg.gpio_cfg.bclk = BSP_I2S_SCLK;
    cfg.gpio_cfg.ws = BSP_I2S_LCLK;
    cfg.gpio_cfg.dout = BSP_I2S_DOUT;
    cfg.gpio_cfg.din = BSP_I2S_DSIN;
    if (bsp_audio_init(&cfg) != ESP_OK) {
        ESP_LOGE(kTag, "I2S init failed");
        return false;
    }

    speaker_ = bsp_audio_codec_speaker_init();
    mic_ = bsp_audio_codec_microphone_init();
    if (speaker_ == nullptr || mic_ == nullptr) {
        ESP_LOGE(kTag, "codec init failed (speaker %p, mic %p)", speaker_, mic_);
        return false;
    }

    esp_codec_dev_sample_info_t fs{};
    fs.bits_per_sample = 16;
    fs.channel = 1;
    fs.sample_rate = kSampleRate;
    if (esp_codec_dev_open(speaker_, &fs) != ESP_CODEC_DEV_OK || esp_codec_dev_open(mic_, &fs) != ESP_CODEC_DEV_OK) {
        ESP_LOGE(kTag, "codec open failed");
        return false;
    }
    esp_codec_dev_set_out_vol(speaker_, kDefaultVolume);
    esp_codec_dev_set_in_gain(mic_, kMicGainDb);
    ESP_LOGI(kTag, "ready: %d Hz, volume %d%%, mic gain %.0f dB", kSampleRate, kDefaultVolume, kMicGainDb);
    return true;
}

bool Audio::play(std::span<const std::int16_t> samples) {
    // The C API takes a non-const pointer but only reads from it.
    auto* data = const_cast<std::int16_t*>(samples.data());
    return speaker_ != nullptr &&
           esp_codec_dev_write(speaker_, data, static_cast<int>(samples.size_bytes())) == ESP_CODEC_DEV_OK;
}

bool Audio::record(std::span<std::int16_t> samples) {
    return mic_ != nullptr &&
           esp_codec_dev_read(mic_, samples.data(), static_cast<int>(samples.size_bytes())) == ESP_CODEC_DEV_OK;
}

void Audio::set_volume(int percent) {
    if (speaker_ != nullptr) {
        esp_codec_dev_set_out_vol(speaker_, percent);
    }
}
