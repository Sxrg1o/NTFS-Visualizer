#include "logic/format.h"

#include <cstdio>

#include "fs_analyzer/utils/struct_reader.h"

namespace logic::text {

std::string hex(uint64_t value, int width) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "0x%0*llX", width, static_cast<unsigned long long>(value));
    return buf;
}

std::string hex_bytes(const uint8_t* data, size_t size, size_t max_bytes) {
    std::string out;
    char buf[4];
    for (size_t i = 0; i < size && i < max_bytes; i++) {
        std::snprintf(buf, sizeof(buf), "%02X", data[i]);
        if (!out.empty()) out += ' ';
        out += buf;
    }
    if (size > max_bytes) out += " ...";
    return out;
}

std::string group_digits(uint64_t value) {
    std::string digits = std::to_string(value);
    for (int i = static_cast<int>(digits.size()) - 3; i > 0; i -= 3) digits.insert(static_cast<size_t>(i), ",");
    return digits;
}

std::string bytes_str(uint64_t size) {
    return group_digits(size) + " bytes";
}

std::string guid_str(const uint8_t* p) {
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
                  StructReader::u32(p), StructReader::u16(p + 4), StructReader::u16(p + 6),
                  p[8], p[9], p[10], p[11], p[12], p[13], p[14], p[15]);
    return buf;
}

// H. Hinnant's algorithm
void civil_from_days(int64_t z, int64_t& y, unsigned& m, unsigned& d) {
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = static_cast<int64_t>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp < 10 ? mp + 3 : mp - 9;
    y += (m <= 2);
}

std::string datetime_str(int64_t unix_seconds) {
    int64_t days = unix_seconds / 86400;
    int64_t rem = unix_seconds % 86400;
    if (rem < 0) { rem += 86400; days--; }
    int64_t y; unsigned m, d;
    civil_from_days(days, y, m, d);
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%04lld-%02u-%02u %02lld:%02lld:%02lld",
                  static_cast<long long>(y), m, d, static_cast<long long>(rem / 3600),
                  static_cast<long long>((rem / 60) % 60), static_cast<long long>(rem % 60));
    return buf;
}

std::string flag_names(uint64_t flags, const FlagNames& names) {
    std::string decoded;
    for (const auto& [flag, name] : names) {
        if (flags & flag) decoded += (decoded.empty() ? "" : ", ") + std::string(name);
    }
    return decoded;
}

std::string flags_str(uint64_t flags, int width, const FlagNames& names) {
    const std::string decoded = flag_names(flags, names);
    return hex(flags, width) + (decoded.empty() ? "" : " (" + decoded + ")");
}

} // namespace logic::text
