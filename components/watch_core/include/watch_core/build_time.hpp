#pragma once

// Parses the compiler's __DATE__ / __TIME__ strings. Used to give the clock a
// sensible start time until it can sync over Wi-Fi.

#include <optional>

namespace watch_core {

struct CivilDateTime {
    int year;    // e.g. 2026
    int month;   // 1..12
    int day;     // 1..31
    int hour;    // 0..23
    int minute;  // 0..59
    int second;  // 0..59
};

// date: "Mmm dd yyyy" (day space-padded, e.g. "Dec  5 2026"), time: "hh:mm:ss".
// Returns nullopt for anything malformed.
std::optional<CivilDateTime> parse_build_timestamp(const char* date, const char* time);

}  // namespace watch_core
