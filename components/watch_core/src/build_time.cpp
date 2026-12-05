#include "watch_core/build_time.hpp"

#include <cstdio>
#include <cstring>

namespace watch_core {

std::optional<CivilDateTime> parse_build_timestamp(const char* date, const char* time) {
    if (date == nullptr || time == nullptr) {
        return std::nullopt;
    }
    static constexpr const char* kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                              "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    char month_name[4] = {};
    CivilDateTime dt{};
    if (std::sscanf(date, "%3s %d %d", month_name, &dt.day, &dt.year) != 3) {
        return std::nullopt;
    }
    dt.month = 0;
    for (int i = 0; i < 12; ++i) {
        if (std::strcmp(month_name, kMonths[i]) == 0) {
            dt.month = i + 1;
        }
    }
    char extra = 0;
    if (std::sscanf(time, "%d:%d:%d%c", &dt.hour, &dt.minute, &dt.second, &extra) != 3) {
        return std::nullopt;
    }
    const bool valid = dt.month != 0 && dt.day >= 1 && dt.day <= 31 && dt.year >= 1970 &&
                       dt.hour >= 0 && dt.hour <= 23 && dt.minute >= 0 && dt.minute <= 59 &&
                       dt.second >= 0 && dt.second <= 60;
    if (!valid) {
        return std::nullopt;
    }
    return dt;
}

}  // namespace watch_core
