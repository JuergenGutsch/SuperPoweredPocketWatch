#pragma once

// Calendar date/time without time zones, plus conversions to Unix time.

#include <cstdint>

namespace watch_core {

struct CivilDateTime {
    int year;    // e.g. 2026
    int month;   // 1..12
    int day;     // 1..31
    int hour;    // 0..23
    int minute;  // 0..59
    int second;  // 0..59
};

// 0 = Sunday ... 6 = Saturday (proleptic Gregorian calendar).
int day_of_week(int year, int month, int day);

// Seconds since 1970-01-01 00:00:00, treating `dt` as UTC.
std::int64_t to_unix_seconds(const CivilDateTime& dt);

// Inverse of to_unix_seconds (result is UTC).
CivilDateTime from_unix_seconds(std::int64_t seconds);

}  // namespace watch_core
