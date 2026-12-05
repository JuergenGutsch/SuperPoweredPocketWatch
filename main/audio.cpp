#include "audio.hpp"

#include <algorithm>

#include "bsp/esp-bsp.h"
#include "esp_codec_dev_defaults.h"
#include "esp_log.h"
#include "watch_core/audio_dsp.hpp"

// We set up I2S and the codecs ourselves instead of bsp_audio_codec_*_init():
// the BSP only enables MIC1+MIC2 (no echo reference) and has no TDM option.

namespace {
constexpr const char* kTag = "audio";
constexpr int kDefaultVolume = 80;       // percent: 0..100 % = -50..0 dB, so 80 % = -10 dB
constexpr float kMicGainDb = 30.0f;      // ES7210 analog gain
constexpr std::size_t kPlayChunk = 256;  // mono samples per write
constexpr int kI2sPort = CONFIG_BSP_I2S_NUM;
}  // namespace

bool Audio::begin() {
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(kI2sPort, I2S_ROLE_MASTER);
    chan_cfg.auto_clear = true;  // play silence when we run out of data
    if (i2s_new_channel(&chan_cfg, &tx_, &rx_) != ESP_OK) {
        ESP_LOGE(kTag, "I2S channel create failed");
        return false;
    }
    i2s_std_config_t cfg{};
    cfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(kSampleRate);
    cfg.slot_cfg = I2S_STD_PHILIP_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
    cfg.gpio_cfg.mclk = BSP_I2S_MCLK;
    cfg.gpio_cfg.bclk = BSP_I2S_SCLK;
    cfg.gpio_cfg.ws = BSP_I2S_LCLK;
    cfg.gpio_cfg.dout = BSP_I2S_DOUT;
    cfg.gpio_cfg.din = BSP_I2S_DSIN;
    if (i2s_channel_init_std_mode(tx_, &cfg) != ESP_OK || i2s_channel_init_std_mode(rx_, &cfg) != ESP_OK ||
        i2s_channel_enable(tx_) != ESP_OK || i2s_channel_enable(rx_) != ESP_OK) {
        ESP_LOGE(kTag, "I2S init failed");
        return false;
    }

    audio_codec_i2s_cfg_t i2s_cfg{};
    i2s_cfg.port = kI2sPort;
    i2s_cfg.rx_handle = rx_;
    i2s_cfg.tx_handle = tx_;
    const audio_codec_data_if_t* data_if = audio_codec_new_i2s_data(&i2s_cfg);

    i2c_master_bus_handle_t bus = bsp_i2c_get_handle();

    // Speaker: ES8311 DAC + power amplifier (enable pin GPIO46).
    audio_codec_i2c_cfg_t spk_i2c{};
    spk_i2c.port = BSP_I2C_NUM;
    spk_i2c.addr = ES8311_CODEC_DEFAULT_ADDR;
    spk_i2c.bus_handle = bus;
    es8311_codec_cfg_t es8311{};
    es8311.ctrl_if = audio_codec_new_i2c_ctrl(&spk_i2c);
    es8311.gpio_if = audio_codec_new_gpio();
    es8311.codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC;
    es8311.pa_pin = BSP_POWER_AMP_IO;
    es8311.use_mclk = true;
    es8311.hw_gain.pa_voltage = 5.0;
    es8311.hw_gain.codec_dac_voltage = 3.3;
    esp_codec_dev_cfg_t spk_cfg{};
    spk_cfg.dev_type = ESP_CODEC_DEV_TYPE_OUT;
    spk_cfg.codec_if = es8311_codec_new(&es8311);
    spk_cfg.data_if = data_if;
    speaker_ = esp_codec_dev_new(&spk_cfg);

    // Microphones: ES7210 with all four inputs -> driver switches to TDM.
    audio_codec_i2c_cfg_t mic_i2c{};
    mic_i2c.port = BSP_I2C_NUM;
    mic_i2c.addr = ES7210_CODEC_DEFAULT_ADDR;
    mic_i2c.bus_handle = bus;
    es7210_codec_cfg_t es7210{};
    es7210.ctrl_if = audio_codec_new_i2c_ctrl(&mic_i2c);
    es7210.mic_selected = ES7210_SEL_MIC1 | ES7210_SEL_MIC2 | ES7210_SEL_MIC3 | ES7210_SEL_MIC4;
    esp_codec_dev_cfg_t mic_cfg{};
    mic_cfg.dev_type = ESP_CODEC_DEV_TYPE_IN;
    mic_cfg.codec_if = es7210_codec_new(&es7210);
    mic_cfg.data_if = data_if;
    mic_ = esp_codec_dev_new(&mic_cfg);

    if (speaker_ == nullptr || mic_ == nullptr) {
        ESP_LOGE(kTag, "codec init failed (speaker %p, mic %p)", speaker_, mic_);
        return false;
    }

    // Both sides: 2 x 32-bit slots per frame. For the ES7210 in TDM mode the
    // driver halves this to 4 x 16 bit ("use 2 channels to fetch TDM data").
    esp_codec_dev_sample_info_t fs{};
    fs.bits_per_sample = 32;
    fs.channel = 2;
    fs.sample_rate = kSampleRate;
    if (esp_codec_dev_open(speaker_, &fs) != ESP_CODEC_DEV_OK) {
        ESP_LOGE(kTag, "speaker open failed");
        return false;
    }
    if (esp_codec_dev_open(mic_, &fs) != ESP_CODEC_DEV_OK) {
        ESP_LOGE(kTag, "mic open failed");
        return false;
    }
    stereo_buf_.resize(kPlayChunk * 2);
    esp_codec_dev_set_out_vol(speaker_, kDefaultVolume);
    set_mic_gain(kMicGainDb);
    ESP_LOGI(kTag, "ready: %d Hz, %d input channels (TDM), volume %d%%, mic gain %.0f dB", kSampleRate,
             kInputChannels, kDefaultVolume, kMicGainDb);
    return true;
}

bool Audio::play(std::span<const std::int16_t> mono) {
    if (speaker_ == nullptr) {
        return false;
    }
    while (!mono.empty()) {
        const auto n = std::min(mono.size(), kPlayChunk);
        watch_core::mono_to_stereo32(mono.first(n), stereo_buf_);
        if (esp_codec_dev_write(speaker_, stereo_buf_.data(), static_cast<int>(n * 2 * sizeof(std::int32_t))) !=
            ESP_CODEC_DEV_OK) {
            return false;
        }
        mono = mono.subspan(n);
    }
    return true;
}

bool Audio::record(std::span<std::int16_t> interleaved) {
    return mic_ != nullptr && esp_codec_dev_read(mic_, interleaved.data(), static_cast<int>(interleaved.size_bytes())) ==
                                  ESP_CODEC_DEV_OK;
}

void Audio::set_volume(int percent) {
    if (speaker_ != nullptr) {
        esp_codec_dev_set_out_vol(speaker_, percent);
    }
}

void Audio::set_mic_gain(float db) {
    if (mic_ != nullptr) {
        esp_codec_dev_set_in_gain(mic_, db);
    }
}

void Audio::set_channel_gain(int channel, float db) {
    if (mic_ != nullptr) {
        esp_codec_dev_set_in_channel_gain(mic_, ESP_CODEC_DEV_MAKE_CHANNEL_MASK(channel), db);
    }
}
