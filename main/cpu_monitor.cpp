#include "cpu_monitor.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace cpu_monitor {

namespace {

constexpr const char* kTag = "cpu";
constexpr int kPeriodMs = 5000;
constexpr int kMinPercent = 2;  // don't list tasks below this

struct Sample {
    std::string name;
    int core;
    std::uint32_t runtime;
};

std::vector<Sample> take_sample() {
    const UBaseType_t n = uxTaskGetNumberOfTasks();
    std::vector<TaskStatus_t> raw(n + 4);
    std::uint32_t total = 0;
    const UBaseType_t got = uxTaskGetSystemState(raw.data(), static_cast<UBaseType_t>(raw.size()), &total);
    std::vector<Sample> out;
    for (UBaseType_t i = 0; i < got; ++i) {
        out.push_back({raw[i].pcTaskName, static_cast<int>(xTaskGetCoreID(raw[i].xHandle)), raw[i].ulRunTimeCounter});
    }
    return out;
}

void task(void*) {
    auto prev = take_sample();
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(kPeriodMs));
        const auto cur = take_sample();
        // Run-time counter is in microseconds of wall time per core.
        const double window_us = kPeriodMs * 1000.0;
        for (int core = 0; core < 2; ++core) {
            std::vector<std::pair<int, std::string>> rows;
            double busy = 0;
            for (const auto& c : cur) {
                if (c.core != core) {
                    continue;
                }
                std::uint32_t before = 0;
                for (const auto& p : prev) {
                    if (p.name == c.name) {
                        before = p.runtime;
                    }
                }
                const double pct = (c.runtime - before) / window_us * 100.0;
                if (c.name.rfind("IDLE", 0) != 0) {
                    busy += pct;
                }
                if (pct >= kMinPercent) {
                    rows.emplace_back(static_cast<int>(pct + 0.5), c.name);
                }
            }
            std::sort(rows.begin(), rows.end(), [](auto& a, auto& b) { return a.first > b.first; });
            std::string line;
            for (const auto& r : rows) {
                line += r.second + " " + std::to_string(r.first) + "%, ";
            }
            ESP_LOGI(kTag, "core %d busy %d%%: %s", core, static_cast<int>(busy + 0.5), line.c_str());
        }
        prev = cur;
    }
}

}  // namespace

void start() {
    xTaskCreate(task, "cpu_monitor", 4096, nullptr, 1, nullptr);
}

}  // namespace cpu_monitor
