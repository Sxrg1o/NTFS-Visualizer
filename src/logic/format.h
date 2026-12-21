#pragma once

// Text formatting for the view models of every file system handler

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace logic::text {

// "0x1F", or "0x001F" with width 4
std::string hex(uint64_t value, int width = 0);
// "EB 52 90" (at most `max_bytes`, then " ...")
std::string hex_bytes(const uint8_t* data, size_t size, size_t max_bytes = 32);
// "1,234,567"
std::string group_digits(uint64_t value);
// "1,234 bytes"
std::string bytes_str(uint64_t size);
// Mixed-endian GUID as Windows writes it: "01234567-89AB-CDEF-0123-456789ABCDEF"
std::string guid_str(const uint8_t* guid);

// Days since 1970-01-01 to a civil date (valid for any year)
void civil_from_days(int64_t days, int64_t& year, unsigned& month, unsigned& day);
// "YYYY-MM-DD HH:MM:SS" of a count of seconds since 1970-01-01 (no time zone)
std::string datetime_str(int64_t unix_seconds);

// Names of the bits set in `flags`, in table order
using FlagNames = std::vector<std::pair<uint64_t, const char*>>;
// "0x00000006 (Hidden, System)"; `width` is the number of hex digits
std::string flags_str(uint64_t flags, int width, const FlagNames& names);
// "Hidden, System" (empty if no known bit is set)
std::string flag_names(uint64_t flags, const FlagNames& names);

} // namespace logic::text
