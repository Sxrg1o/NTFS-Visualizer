#pragma once

#include <cstdint>

// Integer and bit helpers shared by the file system modules
namespace utils {

constexpr bool is_power_of_two(uint64_t value) { return value && !(value & (value - 1)); }

// Number of bits set in a byte (allocation bitmaps)
constexpr uint8_t popcount8(uint8_t value) {
    uint8_t count = 0;
    while (value) { value &= static_cast<uint8_t>(value - 1); count++; }
    return count;
}

// Bit `index` of a little-endian bitmap (bit 0 = lowest bit of byte 0)
inline bool bitmap_bit(const uint8_t* bitmap, uint64_t index) {
    return (bitmap[index / 8] >> (index % 8)) & 1;
}

// a / b rounded up (b > 0)
constexpr uint64_t ceil_div(uint64_t a, uint64_t b) { return (a + b - 1) / b; }

} // namespace utils
