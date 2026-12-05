#pragma once

// Parses the compiler's __DATE__ / __TIME__ strings. Used to give the clock a
// sensible start time until it can sync over Wi-Fi.

#include <optional>

#include "watch_core/civil_time.hpp"

namespace watch_core {

// date: "Mmm dd yyyy" (day space-padded, e.g. "Dec  5 2026"), time: "hh:mm:ss".
// Returns nullopt for anything malformed.
std::optional<CivilDateTime> parse_build_timestamp(const char* date, const char* time);

}  // namespace watch_core
